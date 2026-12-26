#include "common/plugin/SessionSnapshot.h"

#include "common/plugin/SessionState.h"

#include <utility>

namespace myzel::plugin
{

namespace
{
    const juce::Identifier parameterType { "PARAM" }, idProperty { "id" }, valueProperty { "value" };   // the APVTS's own
}

SessionSnapshot::SessionSnapshot (juce::AudioProcessorValueTreeState& state, juce::UndoManager* um)
    : apvts (state),
      undoManager (um),
      type (state.state.getType()),
      parameters (state.processor.getParameters()),
      overruled ((size_t) parameters.size()),
      held ((size_t) parameters.size()),
      late ((size_t) parameters.size()),
      lateValue ((size_t) parameters.size())
{
    // On the APVTS's own handle, not a copy: a restored session redirects it, and this follows.
    apvts.state.addListener (this);
    for (auto* p : parameters)
        p->addListener (this);
    publish();
}

SessionSnapshot::~SessionSnapshot()
{
    cancelPendingUpdate();
    for (auto* p : parameters)
        p->removeListener (this);
    apvts.state.removeListener (this);
}

juce::ValueTree SessionSnapshot::copy() const
{
    juce::ValueTree session;
    {
        const juce::ScopedLock sl (lock);
        session = latest;
    }
    return session.createCopy();
}

juce::ValueTree SessionSnapshot::copyWithParameters() const
{
    for (;;)
    {
        juce::ValueTree session;
        std::uint64_t seen = 0;
        auto whole = false;
        {
            const juce::ScopedLock sl (lock);
            session = latest;
            seen = generation;
            whole = applying != 0;
        }

        auto state = session.createCopy();
        if (whole)
            return state;

        takeCurrentValues (state);

        // A restore that began meanwhile has set some of those values: read again, its session.
        const juce::ScopedLock sl (lock);
        if (seen == generation)
            return state;
    }
}

void SessionSnapshot::takeCurrentValues (juce::ValueTree& state) const
{
    // As the APVTS's own flush: a value the tree holds already keeps its type and text.
    for (auto child : state)
        if (const auto* p = apvts.getParameter (child[idProperty].toString()); p != nullptr && ! overruled[(size_t) p->getParameterIndex()].load())
            if (const auto now = p->convertFrom0to1 (p->getValue());
                ! child.hasProperty (valueProperty) || ! juce::approximatelyEqual ((float) child[valueProperty], now))
                child.setProperty (valueProperty, now, nullptr);
}

//==============================================================================
juce::ValueTree SessionSnapshot::completed (const juce::ValueTree& saved) const
{
    auto session = saved.createCopy();

    // A parameter the session lacks loads at its default, in the place the APVTS gives it.
    juce::StringArray missing;
    for (auto* p : parameters)
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ! session.getChildWithProperty (idProperty, ranged->getParameterID()).isValid())
            missing.add (ranged->getParameterID());
    missing.sort (false);

    for (const auto& id : missing)
    {
        const auto* p = apvts.getParameter (id);
        session.appendChild (juce::ValueTree (parameterType, { { idProperty, id }, { valueProperty, p->convertFrom0to1 (p->getDefaultValue()) } }), nullptr);
    }
    return session;
}

void SessionSnapshot::restore (const juce::ValueTree& saved)
{
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    const auto here = messages == nullptr || messages->isThisTheMessageThread();
    const auto session = completed (sessionState::withFiniteValues (apvts, saved));
    const auto wasReplacing = here && replacing.exchange (true);
    std::uint64_t mine = 0;

    {
        const juce::ScopedLock sl (lock);
        latest = session;
        waiting = here ? juce::ValueTree() : session;
        for (auto& o : overruled)
            o.store (false);
        pending.store (! here);
        // The message thread may write once more over this session's values: those of one it is taking in just now, or
        // the one an Edit has begun to set. After pending, which a gesture reads once it has said that it is held.
        if (! here)
            for (size_t i = 0; i < overruled.size(); ++i)
                if (replacing.load() || held[i].load())
                    overruled[i].store (true);
        applying = mine = ++generation;
    }

    if (here)
    {
        sessionState::restore (apvts, saved);
        replacing.store (wasReplacing);
    }
    else
    {
        restorer.store (juce::Thread::getCurrentThreadId());
        applyParameters (session, mine);
        auto self = juce::Thread::getCurrentThreadId();
        restorer.compare_exchange_strong (self, {});
    }

    {
        const juce::ScopedLock sl (lock);
        if (applying != mine)
            return;     // a newer restore has taken over
        applying = 0;
    }

    if (here)
        publish();
    else
        triggerAsyncUpdate();
}

void SessionSnapshot::applyParameters (const juce::ValueTree& session, std::uint64_t mine)
{
    for (const auto& child : session)
        if (const auto id = child[idProperty].toString(); auto* p = apvts.getParameter (id))
        {
            {
                const juce::ScopedLock sl (lock);
                if (generation != mine)
                    return;
            }

            // The conditions of replaceState() and of sessionState::restore()'s second pass.
            const auto value = (float) child[valueProperty];
            const auto target = p->convertTo0to1 (value);
            if (! juce::approximatelyEqual (value, apvts.getRawParameterValue (id)->load()) || std::abs (p->getValue() - target) > 1.0e-6f)
                p->setValueNotifyingHost (target);
            giveWay (*p, target, mine);
        }
}

void SessionSnapshot::giveWay (juce::RangedAudioParameter& p, float written, std::uint64_t mine)
{
    // A newer restore on another thread may have come between the look at `generation` and the value: its value then.
    for (;;)
    {
        juce::ValueTree newer;
        {
            const juce::ScopedLock sl (lock);
            if (generation == mine)
                return;
            mine = generation;
            newer = latest;
        }

        if (std::abs (p.getValue() - written) > 1.0e-6f)
            return;     // set since

        written = p.convertTo0to1 ((float) newer.getChildWithProperty (idProperty, p.getParameterID())[valueProperty]);
        p.setValueNotifyingHost (written);
    }
}

//==============================================================================
juce::ValueTree& SessionSnapshot::tree()
{
    adoptRestored();
    return apvts.state;
}

bool SessionSnapshot::isUndoing() const
{
    return undoManager != nullptr && undoManager->isPerformingUndoRedo();
}

void SessionSnapshot::adoptRestored()
{
    if (! pending.load() || ! juce::MessageManager::existsAndIsCurrentThread() || edits > 0 || replacing.load() || isUndoing())
        return;

    for (auto& l : late)
        l.store (false);

    // Before the lock, so that a restore from here on knows it.
    replacing.store (true);
    juce::ValueTree session;
    std::uint64_t mine = 0;
    {
        const juce::ScopedLock sl (lock);
        if (applying != 0)
        {
            replacing.store (false);
            return;     // its own message follows
        }
        session = std::exchange (waiting, {});
        pending.store (false);
        mine = generation;
    }

    adoptingNow = true;

    // The values as they are now, so what the host has automated since the restore stays.
    session = session.createCopy();
    takeCurrentValues (session);
    apvts.replaceState (session);

    for (size_t i = 0; i < overruled.size() && ! pending.load(); ++i)
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (parameters[(int) i]); p != nullptr && overruled[i].load())
            if (const auto target = p->convertTo0to1 ((float) session.getChildWithProperty (idProperty, p->getParameterID())[valueProperty]);
                std::abs (p->getValue() - target) > 1.0e-6f)
                p->setValueNotifyingHost (target);
    sendAgain (session);

    {
        const juce::ScopedLock sl (lock);
        if (generation == mine)
            for (auto& o : overruled)
                o.store (false);
    }

    replacing.store (false);
    adoptingNow = false;

    if (undoManager != nullptr)
        undoManager->clearUndoHistory();
    if (const auto replaced = std::exchange (editReplaced, false); onAdopted != nullptr)
        onAdopted (replaced);
}

void SessionSnapshot::sendAgain (const juce::ValueTree& session)
{
    // What the host set after the session's values were read, and the adoption has set back since.
    for (size_t i = 0; i < late.size(); ++i)
        while (late[i].exchange (false))
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (parameters[(int) i]); p != nullptr && ! overruled[i].load())
            {
                const auto adopted = p->convertTo0to1 ((float) session.getChildWithProperty (idProperty, p->getParameterID())[valueProperty]);
                const auto wanted = lateValue[i].load();
                if (std::abs (p->getValue() - adopted) <= 1.0e-6f && std::abs (wanted - adopted) > 1.0e-6f)
                    p->setValueNotifyingHost (wanted);
            }
}

SessionSnapshot::Edit::Edit (SessionSnapshot* s)
    : session (juce::MessageManager::existsAndIsCurrentThread() ? s : nullptr)
{
    if (session == nullptr)
        return;

    session->adoptRestored();
    ++session->edits;
}

SessionSnapshot::Edit::~Edit()
{
    if (session == nullptr || --session->edits > 0)
        return;

    session->editReplaced = session->editReplaced || session->pending.load();
    session->adoptRestored();
}

//==============================================================================
void SessionSnapshot::parameterValueChanged (int index, float value)
{
    // Perhaps the audio thread: atomics only. JUCE calls this before the APVTS hears of the value, so a value the
    // adoption can set back has been noted by then.
    if (juce::MessageManager::existsAndIsCurrentThread())
        return;

    const auto i = (size_t) index;
    if (restorer.load() != juce::Thread::getCurrentThreadId())
        overruled[i].store (false);     // set after the restore, so newer than the session

    if (replacing.load())
    {
        lateValue[i].store (value);
        late[i].store (true);
    }
}

void SessionSnapshot::parameterGestureChanged (int index, bool isStarting)
{
    // The undo history is the replaced session's, so its steps lose to the restore as a running Edit does. Any other
    // edit keeps its value, as automation does. Nothing is adopted here: JUCE holds the parameter's listener lock.
    if (! juce::MessageManager::existsAndIsCurrentThread() || (edits == 0 && ! isUndoing()))
        return;

    held[(size_t) index].store (isStarting);
    if (pending.load())
        overruled[(size_t) index].store (true);
}

void SessionSnapshot::changed (const juce::ValueTree& tree)
{
    // The APVTS's timer goes on writing the parameters' values into the tree about to be replaced.
    if (pending.load() && ! replacing.load() && edits == 0 && ! isUndoing() && ! tree.hasType (parameterType))
        ++lost;

    publish();
}

void SessionSnapshot::publish()
{
    if (pending.load())
        return;

    auto fresh = apvts.state.createCopy();
    {
        const juce::ScopedLock sl (lock);
        if (pending.load() || applying != 0)
            return;
        std::swap (latest, fresh);
    }
    published.fetch_add (1);
    // The copy it replaced is released here, outside the lock.
}

} // namespace myzel::plugin
