#include "dsp/build/SliceMidi.h"

#include "dsp/build/Quick.h"

#include <cmath>

namespace agate::build
{

juce::MidiFile sliceMidi (const engine::Instrument& instrument, double hostTempo)
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote (sliceMidiTicksPerQuarter);

    const auto view = quickView (instrument);
    if (! view.has_value() || view->slices.empty())
        return file;

    const auto rate = sampleRateOf (instrument, view->sampleId);
    if (rate <= 0.0)
        return file;

    const auto& zones = instrument.groups.front().zones;
    const auto& first = zones[view->slices.front()];
    const auto setTempo = first.flex.has_value() && first.flex->tempo > 0.0 ? first.flex->tempo : 120.0;
    const auto tempo = hostTempo > 0.0 ? hostTempo : setTempo;
    const auto origin = first.start;

    const auto* sample = instrument.findSample (view->sampleId);
    const auto frames = sample != nullptr && sample->info.has_value() ? sample->info->frames : std::int64_t (0);

    const auto ticks = [&] (const engine::Zone& z, std::int64_t length)
    {
        const auto follows = z.flex.has_value() && z.flex->enabled && z.flex->mode == engine::FlexMode::followTempo && z.flex->tempo > 0.0;
        const auto bpm = follows ? z.flex->tempo : tempo;
        return (double) length / rate * bpm / 60.0 * sliceMidiTicksPerQuarter;
    };

    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60.0e6 / tempo)), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);

    double last = 0.0;
    for (size_t n = 0; n < view->slices.size(); ++n)
    {
        const auto& z = zones[view->slices[n]];
        const auto end = n + 1 < view->slices.size() ? zones[view->slices[n + 1]].start
                                                     : (z.end == engine::endOfSample ? frames : z.end);

        const auto on = std::round (ticks (z, z.start - origin));
        const auto off = std::max (on + 1.0, std::round (ticks (z, end - origin)));
        const auto key = juce::jlimit (0, 127, z.keyLo);

        track.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) sliceMidiVelocity), on);
        track.addEvent (juce::MidiMessage::noteOff (1, key), off);
        last = std::max (last, off);
    }

    track.addEvent (juce::MidiMessage::endOfTrack(), last);
    track.updateMatchedPairs();
    file.addTrack (track);
    return file;
}

juce::File writeSliceMidi (const engine::Instrument& instrument, double hostTempo, const juce::File& folder)
{
    const auto midi = sliceMidi (instrument, hostTempo);
    if (midi.getNumTracks() == 0 || ! folder.createDirectory())
        return {};

    const auto view = quickView (instrument);
    juce::String name = "Slices";
    if (const auto* s = instrument.findSample (view->sampleId))
        name = s->name.upToLastOccurrenceOf (".", false, false) + " slices";

    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".mid");
    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk() || ! midi.writeTo (out, 0))
            return {};
    }

    return temp.overwriteTargetFileWithTemporary() ? file : juce::File();
}

} // namespace agate::build
