// SpinelAlign: aligns one WAV to another with the plugin's own analysis, matcher and planner, offline.
//
//     SpinelAlign <lead.wav> <double.wav> <out.wav> [--tightness 0…100] [--range MS] [--share]
//                 [--points FILE] [--plan FILE] [--stretch] [--use-points FILE]
//
// Both files start at the same moment of the song. --share: Tightness as a share of the lateness (M0's
// other candidate). --stretch: the same points through Bungee instead of splices (M0's comparison).
// --use-points: these points instead of the matcher's (the test pairs are made this way).

#include "Wav.h"

#include "dsp/analysis/Analysis.h"
#include "dsp/edit/Plan.h"
#include "dsp/edit/Render.h"
#include "dsp/match/Matcher.h"

#if SPINEL_WITH_BUNGEE
 #include <bungee/Bungee.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace spinel;

namespace
{
    std::vector<float> monoOf (const tools::Wav& wav)
    {
        std::vector<float> mono (static_cast<std::size_t> (wav.frames()), 0.0f);
        for (const auto& c : wav.channels)
            for (std::size_t i = 0; i < mono.size(); ++i)
                mono[i] += c[i] / static_cast<float> (wav.channels.size());
        return mono;
    }

#if SPINEL_WITH_BUNGEE
    void stretch (const std::vector<match::Point>& points, const edit::PlanOptions& options, const std::vector<float>& in, std::vector<float>& out, int rate)
    {
        // Song time to source time, straight lines between the points.
        std::vector<std::pair<double, double>> map { { 0.0, 0.0 } };
        for (const auto& p : points)
        {
            const auto c = options.proportional ? p.late() * options.tightness : edit::correction (p.late(), options.tightness);
            if (p.dbl - c > map.back().first + 0.005 && p.dbl > map.back().second + 0.005)
                map.push_back ({ p.dbl - c, p.dbl });
        }
        const auto length = static_cast<double> (in.size()) / rate;
        map.push_back ({ length + 1.0, length + 1.0 });
        std::size_t segment = 1;
        const auto sourceAt = [&] (double t)
        {
            while (segment + 1 < map.size() && t > map[segment].first)
                ++segment;
            const auto& a = map[segment - 1];
            const auto& b = map[segment];
            return a.second + (t - a.first) * (b.second - a.second) / (b.first - a.first);
        };

        Bungee::Stretcher<Bungee::Basic> stretcher ({ rate, rate }, 1, -1);
        const auto pad = stretcher.maxInputFrameCount();
        const auto frames = static_cast<int> (in.size());
        std::vector<float> padded (in.size() + 2 * static_cast<std::size_t> (pad), 0.0f);
        std::copy (in.begin(), in.end(), padded.begin() + pad);
        out.clear();

        Bungee::Request request {};
        request.speed = request.pitch = 1.0;
        request.reset = true;
        request.resampleMode = resampleMode_autoOut;
        stretcher.preroll (request);
        double produced = 0.0;
        while (static_cast<int> (out.size()) < frames)
        {
            const auto chunk = stretcher.specifyGrain (request);
            const auto count = chunk.end - chunk.begin;
            const auto usable = chunk.begin >= -pad && chunk.end <= frames + pad;
            stretcher.analyseGrain (padded.data() + (usable ? pad + chunk.begin : 0), static_cast<std::intptr_t> (padded.size()),
                                    usable ? std::clamp (-chunk.begin, 0, count) : count, usable ? std::clamp (chunk.end - frames, 0, count) : 0);
            Bungee::OutputChunk chunkOut {};
            stretcher.synthesiseGrain (chunkOut);
            if (chunkOut.request[0] != nullptr && chunkOut.request[0]->position >= 0.0)
                out.insert (out.end(), chunkOut.data, chunkOut.data + chunkOut.frameCount);
            const auto before = request.position;
            stretcher.next (request);
            const auto hop = request.position - before;
            if (before >= -0.5)
            {
                produced += hop / std::max (1.0e-3, request.speed);
                const auto wanted = sourceAt (produced / rate) * rate;
                request.position = wanted;
            }
        }
        out.resize (in.size());
    }
#endif
}

int main (int argc, char** argv)
{
    std::vector<std::string> files;
    std::string pointsFile, planFile, usePoints;
    edit::PlanOptions options;
    options.tightness = 1.0;
    [[maybe_unused]] auto useStretch = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto value = [&] { return i + 1 < argc ? std::string (argv[++i]) : std::string(); };
        if (a == "--tightness") options.tightness = std::atof (value().c_str()) / 100.0;
        else if (a == "--range") options.range = std::atof (value().c_str()) / 1000.0;
        else if (a == "--share") options.proportional = true;
        else if (a == "--points") pointsFile = value();
        else if (a == "--plan") planFile = value();
        else if (a == "--stretch") useStretch = true;
        else if (a == "--use-points") usePoints = value();
        else files.push_back (a);
    }
    if (files.size() != 3)
    {
        std::fprintf (stderr, "usage: SpinelAlign <lead.wav> <double.wav> <out.wav> [--tightness 0..100] [--range MS] [--share] [--points FILE] [--plan FILE] [--stretch] [--use-points FILE]\n");
        return 2;
    }

    const auto lead = tools::readWav (files[0]);
    const auto dbl = tools::readWav (files[1]);
    if (! lead || ! dbl || lead->sampleRate != dbl->sampleRate)
    {
        std::fprintf (stderr, "cannot read both files, or their sample rates differ\n");
        return 1;
    }
    const auto rate = static_cast<double> (dbl->sampleRate);
    const auto leadMono = monoOf (*lead), dblMono = monoOf (*dbl);
    const auto leadFeatures = analysis::computeFeatures (leadMono.data(), lead->frames(), rate);
    std::vector<analysis::Features> perVoice;
    for (const auto voice : match::voices)
        perVoice.push_back (analysis::computeFeatures (dblMono.data(), dbl->frames(), rate, voice));
    const auto& dblFeatures = perVoice[match::closestVoice (leadFeatures, perVoice, { options.range, {} })];
    auto points = usePoints.empty() ? match::matchPoints (leadFeatures, dblFeatures, { options.range, {} }) : std::vector<match::Point>();
    if (std::ifstream f (usePoints); ! usePoints.empty())
        for (match::Point p; f >> p.lead >> p.dbl;)
            points.push_back (p);
    const auto frames = analysis::computeSpliceFrames (dblMono.data(), dbl->frames(), rate);
    const auto plan = edit::makePlan (points, frames, {}, rate, options);

    if (! pointsFile.empty())
    {
        std::ofstream f (pointsFile);
        for (const auto& p : points)
            f << p.lead << '\t' << p.dbl << '\n';
    }
    if (! planFile.empty())
    {
        std::ofstream f (planFile);
        for (const auto& s : plan)
            f << s.at << '\t' << s.before << '\t' << s.after << '\t' << s.fade << '\t' << s.equalPower << '\n';
    }

    auto out = *dbl;
    for (std::size_t c = 0; c < out.channels.size(); ++c)
    {
#if SPINEL_WITH_BUNGEE
        if (useStretch)
        {
            stretch (points, options, dbl->channels[c], out.channels[c], dbl->sampleRate);
            continue;
        }
#endif
        edit::renderPlan (plan, dbl->channels[c].data(), out.channels[c].data(), dbl->frames());
    }
    return tools::writeWav (files[2], out) ? 0 : 1;
}
