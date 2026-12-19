#include "plugin/Browser.h"

#include "common/plugin/SettingsFile.h"
#include "formats/Import.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Presets.h"

#include <juce_data_structures/juce_data_structures.h>

#include <functional>
#include <mutex>

namespace agate
{

namespace
{
    namespace fb = formats::browser;

    const juce::String pluginName = "Agate";
    const juce::String placesKey = "browserPlaces";
    const juce::String settingsKey = "browserSettings";

    /** The browser's pitch jobs: one worker, the disk cache behind it, shared by every instance. */
    std::shared_ptr<analysis::Service> browserAnalysis()
    {
        static std::mutex lock;
        static std::weak_ptr<analysis::Service> shared;

        const std::lock_guard<std::mutex> guard (lock);
        if (auto s = shared.lock())
            return s;

        analysis::Stages stages;
        analysis::addPitchStages (stages);
        auto s = std::make_shared<analysis::Service> (std::move (stages), 1, fb::sharedAnalysisCache());
        shared = s;
        return s;
    }

    juce::String settingsToString (const Browser::Settings& s)
    {
        juce::XmlElement x ("BrowserSettings");
        x.setAttribute ("autoPreview", s.autoPreview);
        x.setAttribute ("pitch", s.pitch == PreviewOptions::Pitch::lastKey ? "lastKey" : "original");
        x.setAttribute ("followTempo", s.followTempo);
        x.setAttribute ("levelDb", (double) s.levelDb);
        x.setAttribute ("middleC", s.middleCIsC3 ? "C3" : "C4");
        return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
    }

    Browser::Settings settingsFromString (const juce::String& text)
    {
        Browser::Settings s;
        const auto x = juce::parseXML (text);
        if (x == nullptr || ! x->hasTagName ("BrowserSettings"))
            return s;
        s.autoPreview = x->getBoolAttribute ("autoPreview", s.autoPreview);
        s.pitch = x->getStringAttribute ("pitch") == "lastKey" ? PreviewOptions::Pitch::lastKey : PreviewOptions::Pitch::original;
        s.followTempo = x->getBoolAttribute ("followTempo", s.followTempo);
        s.levelDb = juce::jlimit (-60.0f, 0.0f, (float) x->getDoubleAttribute ("levelDb", s.levelDb));
        s.middleCIsC3 = x->getStringAttribute ("middleC", "C3") != "C4";
        return s;
    }
}

Browser::Browser (AgateProcessor& p)
    : processor (p),
      cache (fb::sharedAnalysisCache()),
      infoReader (std::make_unique<fb::InfoReader> (cache)),
      analysisClient (browserAnalysis())
{
    reloadSettings();
    startTimer (16);
}

Browser::~Browser()
{
    stopTimer();
    listing.cancel();
    flushPlaces();
}

void Browser::reloadSettings()
{
    const auto file = myzel::plugin::settingsFile::get (pluginName);
    if (file.existsAsFile())
    {
        juce::PropertiesFile props (file, myzel::plugin::settingsFile::options());
        placeList = fb::Places::fromXmlString (props.getValue (placesKey));
        userSettings = settingsFromString (props.getValue (settingsKey));
    }
    else
    {
        placeList = {};
        userSettings = {};
    }

    if (placeList.factory == juce::File())
        placeList.factory = presets::factoryDirectory();
    infoReader = std::make_unique<fb::InfoReader> (cache, userSettings.middleCIsC3);
    processor.getPreview().setLevelDb (userSettings.levelDb);
}

void Browser::writeSettingsFile (const std::function<void (juce::PropertiesFile&)>& change)
{
    // Another instance, or another host's process, may have written since this one read: change the file as it is now.
    // The file lock excludes other processes only; the mutex, this process's other threads (Preload writes off the message thread).
    static std::mutex threads;
    static juce::InterProcessLock lock ("MyzelAudioAgateBrowserSettings");
    const std::lock_guard<std::mutex> inProcess (threads);
    const juce::InterProcessLock::ScopedLockType guard (lock);
    const auto file = myzel::plugin::settingsFile::get (pluginName);
    file.getParentDirectory().createDirectory();
    juce::PropertiesFile props (file, myzel::plugin::settingsFile::options());
    change (props);
    props.saveIfNeeded();
}

void Browser::changePlaces (const std::function<void (formats::browser::Places&)>& change)
{
    writeSettings ([&] (juce::PropertiesFile& props)
    {
        auto places = fb::Places::fromXmlString (props.getValue (placesKey));
        if (places.factory == juce::File())
            places.factory = placeList.factory;
        for (const auto& f : pendingUsed)
            places.noteUsed (f);
        change (places);
        props.setValue (placesKey, places.toXmlString());
        placeList = std::move (places);
    });
    pendingUsed.clear();
}

void Browser::noteUsed (const std::vector<juce::File>& files)
{
    // Shown at once, written at most once a second: arrowing through a list with Auto-preview writes no file per row.
    for (const auto& f : files)
    {
        placeList.noteUsed (f);
        pendingUsed.push_back (f);
    }
    if (pendingSince == 0)
        pendingSince = juce::Time::getMillisecondCounter();
}

void Browser::flushPlaces()
{
    if (! pendingUsed.empty())
        changePlaces ([] (formats::browser::Places&) {});
    pendingSince = 0;
}

void Browser::addFavourite (const juce::File& folder)
{
    changePlaces ([&] (formats::browser::Places& p) { p.addFavourite (folder); });
}

void Browser::removeFavourite (const juce::File& folder)
{
    changePlaces ([&] (formats::browser::Places& p) { p.removeFavourite (folder); });
}

void Browser::setFactoryFolder (const juce::File& folder)
{
    changePlaces ([&] (formats::browser::Places& p) { p.factory = folder; });
}

void Browser::setSettings (const Settings& s)
{
    const auto conventionChanged = s.middleCIsC3 != userSettings.middleCIsC3;
    userSettings = s;
    processor.getPreview().setLevelDb (s.levelDb);
    if (conventionChanged)
    {
        // Names read as keys change meaning: the info lines already read are stale.
        infoReader = std::make_unique<fb::InfoReader> (cache, s.middleCIsC3);
        infos.clear();
    }
    writeSettings ([&] (juce::PropertiesFile& props) { props.setValue (settingsKey, settingsToString (userSettings)); });
}

void Browser::open (const juce::File& folder)
{
    currentFolder = folder;
    list.clear();
    infoReader->clearQueue();
    listedGeneration = listing.list (folder);
    reportedFinished = false;
}

std::map<juce::String, int> Browser::knownRoots() const
{
    std::map<juce::String, int> roots;
    for (const auto& [path, i] : infos)
        if (i.rootKey && i.rootSource == fb::Source::header)
            roots[path] = *i.rootKey;
    return roots;
}

void Browser::search (const juce::String& text)
{
    currentFolder = juce::File();
    list.clear();
    infoReader->clearQueue();
    listedGeneration = listing.search (placeList.searchRoots(), fb::parseQuery (text, userSettings.middleCIsC3), userSettings.middleCIsC3, knownRoots());
    reportedFinished = false;
}

void Browser::setVisibleRows (int first, int count)
{
    visibleFirst = std::max (0, first);
    visibleCount = std::max (0, count);

    std::vector<juce::File> files;
    for (int i = visibleFirst; i < std::min ((int) list.size(), visibleFirst + visibleCount); ++i)
        if (list[(size_t) i].kind != fb::FileKind::folder && infos.count (list[(size_t) i].file.getFullPathName()) == 0)
            files.push_back (list[(size_t) i].file);
    if (! files.empty())
        infoReader->prioritise (files);
}

std::optional<fb::Info> Browser::info (const juce::File& f) const
{
    if (const auto it = infos.find (f.getFullPathName()); it != infos.end())
        return it->second;
    return std::nullopt;
}

bool Browser::usedByInstrument (const juce::File& f) const
{
    for (const auto& l : processor.getInstrumentHost().sampleLocations())
        if (l.status != formats::SampleStatus::missing && l.file == f)
            return true;
    return false;
}

PreviewOptions Browser::optionsFor (const juce::File& f) const
{
    PreviewOptions o;
    o.pitch = userSettings.pitch;
    o.followTempo = userSettings.followTempo;
    if (const auto i = info (f); i && i->ok)
    {
        o.rootKey = i->rootKey;
        o.tempo = i->tempo;
        o.fingerprint = i->fingerprint;
        if (fb::isAudio (i->kind) && i->frames > 0 && i->rate > 0.0)
        {
            engine::SampleInfo s;
            s.frames = i->frames;
            s.rate = i->rate;
            s.channels = i->channels;
            s.bits = i->bits;
            s.format = i->format;
            o.info = s;
        }
    }
    return o;
}

void Browser::select (const juce::File& f)
{
    const auto kind = fb::kindOfName (f.getFileName());

    // A selected audio file with no root key from header or name gets the pitch job (urgent, cached on disk).
    if (fb::isAudio (kind))
        if (const auto i = info (f); i && i->ok && ! i->rootKey)
        {
            analysis::JobRequest request;
            request.sample.absolutePath = f.getFullPathName();
            request.sample.name = f.getFileName();
            if (i->fingerprint)
                request.sample.fingerprint = *i->fingerprint;
            request.kinds = analysis::JobKind::pitch;
            request.urgent = true;
            analysisClient.submit (std::move (request), [this, f] (const analysis::JobResult& r)
                                   {
                                       if (r.status != analysis::JobResult::Status::done || ! r.pitch || ! r.pitch->voiced)
                                           return;
                                       auto& known = infos[f.getFullPathName()];
                                       known.rootKey = r.pitch->rootKey;
                                       known.fineTune = r.pitch->fineTune;
                                       known.rootSource = fb::Source::analysis;
                                       if (listener != nullptr)
                                           listener->infoRead (known);
                                   });
        }

    if (userSettings.autoPreview && (fb::isAudio (kind) || fb::isInstrument (kind)))
        preview (f);
}

void Browser::preview (const juce::File& f, const juce::String& item)
{
    const auto kind = fb::kindOfName (f.getFileName());
    auto& p = processor.getPreview();
    if (fb::isInstrument (kind))
    {
        auto options = optionsFor (f);
        options.item = item;
        p.previewInstrument (f, options);
    }
    else if (fb::isAudio (kind))
        p.previewFile (f, optionsFor (f));
    else
        return;

    noteUsed ({ f });
}

void Browser::stopPreview()
{
    processor.getPreview().stop();
}

juce::Result Browser::load (const juce::File& f, const juce::String& item, const juce::String& name)
{
    // Told by its name, as a drop is: the message thread opens no file; the worker's import refuses a misnamed one with a report.
    const auto isInstrument = f.isDirectory() ? f.getChildFile ("multisample.xml").existsAsFile()
                                              : formats::instrumentFormatOfName (f.getFileName()).has_value();
    if (! isInstrument)
        return juce::Result::fail ("\"" + f.getFileName() + "\" is no instrument Agate opens");

    processor.openInstrument (f, item, name);
    noteUsed ({ f });
    return juce::Result::ok();
}

std::shared_ptr<build::Operation> Browser::addToGroup (const juce::File& f, const juce::String& groupId)
{
    build::DropSettings settings;
    settings.target = build::DropTarget::optimized;
    settings.intoGroup = groupId;
    noteUsed ({ f });
    return processor.getBuilder().drop ({ f }, settings);
}

std::shared_ptr<build::Operation> Browser::sendTo (std::vector<juce::File> files, build::DropTarget target)
{
    build::DropSettings settings;
    settings.target = target;
    noteUsed (files);
    return processor.getBuilder().drop (std::move (files), settings);
}

void Browser::service()
{
    // Batches until the budget is spent, the rest next time: a slow machine lists more slowly, never in long frames.
    const auto started = juce::Time::getMillisecondCounterHiRes();
    auto merged = false;
    for (;;)
    {
        auto batch = listing.takeBatch();
        if (batch.empty())
            break;

        // Sorted by the listing's thread on keys it made: the merge compares keys and moves entries, nothing more.
        const auto mid = list.insert (list.end(), batch.begin(), batch.end());
        std::inplace_merge (list.begin(), mid, list.end(), fb::Listing::listOrder);
        merged = true;
        if (listener != nullptr)
            listener->entriesAdded (batch);
        if (juce::Time::getMillisecondCounterHiRes() - started >= serviceBudgetMs)
            break;
    }
    if (merged)
        // The rows on screen may have changed under a merge; read theirs first.
        setVisibleRows (visibleFirst, visibleCount > 0 ? visibleCount : 64);

    for (auto& i : infoReader->takeResults())
    {
        const auto path = i.file.getFullPathName();
        auto& slot = infos[path];
        slot = std::move (i);
        if (listener != nullptr)
            listener->infoRead (slot);
    }

    if (! reportedFinished && listing.finished())
    {
        reportedFinished = true;
        if (listener != nullptr)
            listener->listingFinished (listing.truncated());
    }

    analysisClient.deliver();

    if (pendingSince != 0 && juce::Time::getMillisecondCounter() - pendingSince >= 1000)
        flushPlaces();
}

} // namespace agate
