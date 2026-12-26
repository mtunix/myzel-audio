/*
    MyzelLv2Bypass <bundle's .so>: hosts a built LV2 plugin and checks that a bypass set through the
    parameter sticks while lv2:enabled still bypasses and resumes (cmake/patches/juce-lv2.patch).
    Exits 0 pass, 1 fail, 77 when the plugin has no bypass parameter.

    MyzelLv2Bypass --lifecycle <bundle's .so>: creates and deletes instances, as a host closing and opening songs does,
    while the plugin's message thread is at work on them: a changed parameter on its way into the state tree, and a
    session restored just before (the same patch). A crash fails it; so does a create or a delete that hangs (2 minutes in all).
*/

#include <lv2/atom/atom.h>
#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/buf-size/buf-size.h>
#include <lv2/core/lv2.h>
#include <lv2/options/options.h>
#include <lv2/parameters/parameters.h>
#include <lv2/patch/patch.h>
#include <lv2/urid/urid.h>

#include <lv2/state/state.h>

#include <dlfcn.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace
{
constexpr int blockSize = 512;
constexpr int numBlocks = 188;   // about 2 s: a delay's first echo and a reverb's tail arrive after resuming
constexpr int hostBypassBlocks = 8;
constexpr double sampleRate = 48000.0;
constexpr size_t atomCapacity = 65536;
constexpr double tolerance = 1.0e-6;

std::vector<std::string> uris;

LV2_URID mapUri (LV2_URID_Map_Handle, const char* uri)
{
    for (size_t i = 0; i < uris.size(); ++i)
        if (uris[i] == uri)
            return (LV2_URID) i + 1;

    uris.emplace_back (uri);
    return (LV2_URID) uris.size();
}

const char* unmapUri (LV2_URID_Unmap_Handle, LV2_URID urid)
{
    return urid >= 1 && urid <= uris.size() ? uris[urid - 1].c_str() : nullptr;
}

std::string readFile (const std::filesystem::path& path)
{
    std::ifstream in (path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

enum class PortKind { audioIn, audioOut, controlIn, controlOut, latency, freeWheeling, enabled };

struct Port
{
    PortKind kind;
    uint32_t index;
};

std::vector<Port> parsePorts (const std::string& ttl)
{
    std::vector<Port> ports;
    const std::regex separator { R"(\]\s*,\s*\[|lv2:port\s*\[)" };
    const std::regex indexPattern { R"(lv2:index (\d+))" };
    std::sregex_token_iterator it { ttl.begin(), ttl.end(), separator, -1 }, end;

    for (++it; it != end; ++it)
    {
        const std::string block = *it;
        std::smatch m;
        if (! std::regex_search (block, m, indexPattern))
            continue;

        const auto index = (uint32_t) std::stoul (m[1]);
        const bool input = block.find ("lv2:InputPort") != std::string::npos;
        const auto has = [&] (const char* s) { return block.find (s) != std::string::npos; };

        if (has ("lv2:AudioPort"))
            ports.push_back ({ input ? PortKind::audioIn : PortKind::audioOut, index });
        else if (has ("atom:AtomPort"))
            ports.push_back ({ input ? PortKind::controlIn : PortKind::controlOut, index });
        else if (has ("lv2:designation lv2:latency"))
            ports.push_back ({ PortKind::latency, index });
        else if (has ("lv2:designation lv2:freeWheeling"))
            ports.push_back ({ PortKind::freeWheeling, index });
        else if (has ("lv2:designation lv2:enabled"))
            ports.push_back ({ PortKind::enabled, index });
    }

    return ports;
}

enum class Mode
{
    hostBypass,         // lv2:enabled = 0 throughout: the reference
    processing,         // lv2:enabled = 1, nothing sent
    paramUnconnected,   // lv2:enabled left unconnected, patch:Set bypass = 1
    paramEnabled,       // lv2:enabled = 1, patch:Set bypass = 1
    hostResume          // lv2:enabled = 0 for hostBypassBlocks, then 1
};

struct Render
{
    std::vector<float> lastBlock;
    int bypassOffReports = 0;
};

struct Plugin
{
    const LV2_Descriptor* descriptor = nullptr;
    std::string bundle;
    std::string bypassUri;
    std::vector<Port> ports;
    std::vector<std::string> parameterUris;
};

/** Creates an instance; null if the plugin refuses. */
LV2_Handle instantiate (const Plugin& plugin)
{
    static LV2_URID_Map map { nullptr, mapUri };
    static LV2_URID_Unmap unmap { nullptr, unmapUri };
    int32_t maxBlock = blockSize, minBlock = 1;
    float rate = (float) sampleRate;
    const auto intType = mapUri (nullptr, LV2_ATOM__Int);

    LV2_Options_Option options[] {
        { LV2_OPTIONS_INSTANCE, 0, mapUri (nullptr, LV2_BUF_SIZE__maxBlockLength), sizeof (int32_t), intType, &maxBlock },
        { LV2_OPTIONS_INSTANCE, 0, mapUri (nullptr, LV2_BUF_SIZE__minBlockLength), sizeof (int32_t), intType, &minBlock },
        { LV2_OPTIONS_INSTANCE, 0, mapUri (nullptr, LV2_BUF_SIZE__nominalBlockLength), sizeof (int32_t), intType, &maxBlock },
        { LV2_OPTIONS_INSTANCE, 0, mapUri (nullptr, LV2_PARAMETERS__sampleRate), sizeof (float), mapUri (nullptr, LV2_ATOM__Float), &rate },
        { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr },
    };

    LV2_Feature mapFeature { LV2_URID__map, &map }, unmapFeature { LV2_URID__unmap, &unmap },
        optionsFeature { LV2_OPTIONS__options, options }, boundedFeature { LV2_BUF_SIZE__boundedBlockLength, nullptr };
    const LV2_Feature* features[] { &mapFeature, &unmapFeature, &optionsFeature, &boundedFeature, nullptr };

    return plugin.descriptor->instantiate (plugin.descriptor, sampleRate, plugin.bundle.c_str(), features);
}

std::optional<Render> render (const Plugin& plugin, Mode mode)
{
    LV2_URID_Map map { nullptr, mapUri };
    const auto* d = plugin.descriptor;
    auto* handle = instantiate (plugin);
    if (handle == nullptr)
        return std::nullopt;

    std::vector<std::vector<float>> ins, outs;
    std::vector<uint64_t> atomIn (atomCapacity / sizeof (uint64_t)), atomOut (atomCapacity / sizeof (uint64_t));
    float latency = 0.0f, freeWheeling = 0.0f, enabled = 1.0f;

    for (const auto& port : plugin.ports)
    {
        switch (port.kind)
        {
            case PortKind::audioIn:      ins.emplace_back (blockSize); break;
            case PortKind::audioOut:     outs.emplace_back (blockSize); break;
            case PortKind::controlIn:    d->connect_port (handle, port.index, atomIn.data()); break;
            case PortKind::controlOut:   d->connect_port (handle, port.index, atomOut.data()); break;
            case PortKind::latency:      d->connect_port (handle, port.index, &latency); break;
            case PortKind::freeWheeling: d->connect_port (handle, port.index, &freeWheeling); break;
            case PortKind::enabled:
                if (mode != Mode::paramUnconnected)
                    d->connect_port (handle, port.index, &enabled);
                break;
        }
    }

    size_t in = 0, out = 0;
    for (const auto& port : plugin.ports)
    {
        if (port.kind == PortKind::audioIn)
            d->connect_port (handle, port.index, ins[in++].data());
        else if (port.kind == PortKind::audioOut)
            d->connect_port (handle, port.index, outs[out++].data());
    }

    if (outs.empty())
        return std::nullopt;

    if (d->activate != nullptr)
        d->activate (handle);

    LV2_Atom_Forge forge;
    lv2_atom_forge_init (&forge, &map);
    const auto chunk = mapUri (nullptr, LV2_ATOM__Chunk), set = mapUri (nullptr, LV2_PATCH__Set),
               property = mapUri (nullptr, LV2_PATCH__property), value = mapUri (nullptr, LV2_PATCH__value),
               bypass = mapUri (nullptr, plugin.bypassUri.c_str());

    Render result;
    long sample = 0;

    for (int b = 0; b < numBlocks; ++b)
    {
        for (auto& channel : ins)
            for (int s = 0; s < blockSize; ++s)
                channel[(size_t) s] = 0.5f * (float) std::sin (2.0 * std::numbers::pi * 997.0 * (double) (sample + s) / sampleRate);
        sample += blockSize;

        if (mode == Mode::hostBypass)
            enabled = 0.0f;
        else if (mode == Mode::hostResume)
            enabled = b < hostBypassBlocks ? 0.0f : 1.0f;

        lv2_atom_forge_set_buffer (&forge, reinterpret_cast<uint8_t*> (atomIn.data()), atomCapacity);
        LV2_Atom_Forge_Frame sequence;
        lv2_atom_forge_sequence_head (&forge, &sequence, 0);

        if (b == 0 && (mode == Mode::paramUnconnected || mode == Mode::paramEnabled))
        {
            LV2_Atom_Forge_Frame object;
            lv2_atom_forge_frame_time (&forge, 0);
            lv2_atom_forge_object (&forge, &object, 0, set);
            lv2_atom_forge_key (&forge, property);
            lv2_atom_forge_urid (&forge, bypass);
            lv2_atom_forge_key (&forge, value);
            lv2_atom_forge_float (&forge, 1.0f);
            lv2_atom_forge_pop (&forge, &object);
        }

        lv2_atom_forge_pop (&forge, &sequence);

        auto* outAtom = reinterpret_cast<LV2_Atom*> (atomOut.data());
        outAtom->size = (uint32_t) (atomCapacity - sizeof (LV2_Atom));
        outAtom->type = chunk;

        d->run (handle, blockSize);

        const auto* events = reinterpret_cast<const LV2_Atom_Sequence*> (atomOut.data());
        LV2_ATOM_SEQUENCE_FOREACH (events, event)
        {
            const auto* obj = reinterpret_cast<const LV2_Atom_Object*> (&event->body);
            if (obj->body.otype != set)
                continue;

            const LV2_Atom* p = nullptr;
            const LV2_Atom* v = nullptr;
            lv2_atom_object_get (obj, property, &p, value, &v, 0);

            if (p != nullptr && v != nullptr && reinterpret_cast<const LV2_Atom_URID*> (p)->body == bypass
                && reinterpret_cast<const LV2_Atom_Float*> (v)->body < 0.5f)
                ++result.bypassOffReports;
        }
    }

    result.lastBlock = outs.front();

    if (d->deactivate != nullptr)
        d->deactivate (handle);
    d->cleanup (handle);
    return result;
}

//==============================================================================
struct Stored
{
    std::string bytes;
    uint32_t type = 0, flags = 0;
};
using Session = std::map<LV2_URID, Stored>;

LV2_State_Status storeInto (LV2_State_Handle handle, uint32_t key, const void* value, size_t size, uint32_t type, uint32_t flags)
{
    (*static_cast<Session*> (handle))[key] = { std::string (static_cast<const char*> (value), size), type, flags };
    return LV2_STATE_SUCCESS;
}

const void* retrieveFrom (LV2_State_Handle handle, uint32_t key, size_t* size, uint32_t* type, uint32_t* flags)
{
    const auto& session = *static_cast<const Session*> (handle);
    const auto it = session.find (key);
    if (it == session.end())
        return nullptr;

    *size = it->second.bytes.size();
    *type = it->second.type;
    *flags = it->second.flags;
    return it->second.bytes.data();
}

/** An instance that plays blocks in place on buffers of its own. */
struct Instance
{
    explicit Instance (const Plugin& p)
        : plugin (p), handle (instantiate (p)), atomIn (atomCapacity / sizeof (uint64_t)), atomOut (atomCapacity / sizeof (uint64_t))
    {
        for (const auto& port : plugin.ports)
        {
            void* data = nullptr;
            switch (port.kind)
            {
                case PortKind::audioIn:
                case PortKind::audioOut:     data = audio.emplace_back (blockSize).data(); break;
                case PortKind::controlIn:    data = atomIn.data(); break;
                case PortKind::controlOut:   data = atomOut.data(); break;
                case PortKind::latency:      data = &latency; break;
                case PortKind::freeWheeling: data = &freeWheeling; break;
                case PortKind::enabled:      data = &enabled; break;
            }
            if (handle != nullptr)
                plugin.descriptor->connect_port (handle, port.index, data);
        }
        if (handle != nullptr && plugin.descriptor->activate != nullptr)
            plugin.descriptor->activate (handle);
    }

    ~Instance()
    {
        if (handle == nullptr)
            return;
        if (plugin.descriptor->deactivate != nullptr)
            plugin.descriptor->deactivate (handle);
        plugin.descriptor->cleanup (handle);
    }

    /** One block that sets every parameter to `value`. */
    void play (float newValue)
    {
        LV2_URID_Map map { nullptr, mapUri };
        LV2_Atom_Forge forge;
        lv2_atom_forge_init (&forge, &map);
        lv2_atom_forge_set_buffer (&forge, reinterpret_cast<uint8_t*> (atomIn.data()), atomCapacity);
        LV2_Atom_Forge_Frame sequence;
        lv2_atom_forge_sequence_head (&forge, &sequence, 0);
        for (const auto& uri : plugin.parameterUris)
        {
            LV2_Atom_Forge_Frame object;
            lv2_atom_forge_frame_time (&forge, 0);
            lv2_atom_forge_object (&forge, &object, 0, mapUri (nullptr, LV2_PATCH__Set));
            lv2_atom_forge_key (&forge, mapUri (nullptr, LV2_PATCH__property));
            lv2_atom_forge_urid (&forge, mapUri (nullptr, uri.c_str()));
            lv2_atom_forge_key (&forge, mapUri (nullptr, LV2_PATCH__value));
            lv2_atom_forge_float (&forge, newValue);
            lv2_atom_forge_pop (&forge, &object);
        }
        lv2_atom_forge_pop (&forge, &sequence);

        auto* out = reinterpret_cast<LV2_Atom*> (atomOut.data());
        out->size = (uint32_t) (atomCapacity - sizeof (LV2_Atom));
        out->type = mapUri (nullptr, LV2_ATOM__Chunk);
        plugin.descriptor->run (handle, blockSize);
    }

    const LV2_State_Interface* state() const
    {
        return plugin.descriptor->extension_data != nullptr
                 ? static_cast<const LV2_State_Interface*> (plugin.descriptor->extension_data (LV2_STATE__interface))
                 : nullptr;
    }

    const Plugin& plugin;
    LV2_Handle const handle;
    std::vector<std::vector<float>> audio;
    std::vector<uint64_t> atomIn, atomOut;
    float latency = 0.0f, freeWheeling = 0.0f, enabled = 1.0f;
};

void sleepFor (int microseconds)
{
    std::this_thread::sleep_for (std::chrono::microseconds (microseconds));
}

int lifecycle (const Plugin& plugin)
{
    using Clock = std::chrono::steady_clock;
    alarm (120);     // a hang ends as a failure, whoever runs it

    Session session;
    {
        Instance i (plugin);
        const auto* state = i.handle != nullptr ? i.state() : nullptr;
        if (state == nullptr)
        {
            std::fprintf (stderr, "no instance, or one without a state\n");
            return 2;
        }
        i.play (0.25f);
        state->save (i.handle, storeInto, &session, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, nullptr);
    }

    // A restore reaches the message thread within the next millisecond, one instance after another, down to none: the
    // plugin's message thread ends with the last.
    constexpr int restores = 80;
    for (int round = 0; round < restores; ++round)
    {
        std::vector<std::unique_ptr<Instance>> open;
        for (int k = 0; k < 1 + round % 3; ++k)
            open.push_back (std::make_unique<Instance> (plugin));
        for (auto& i : open)
        {
            i->play (0.1f * (float) (round % 10));
            i->state()->restore (i->handle, retrieveFrom, &session, 0, nullptr);
            sleepFor (round * 7 % 1000);
            i.reset();
        }
    }
    std::printf ("  %d rounds of create, set, restore and delete\n", restores);

    // A changed parameter goes into the state tree on a timer, a tenth of a second after the instance was created.
    constexpr int waits = 4, together = 12;
    for (int round = 0; round < waits; ++round)
    {
        std::vector<std::pair<Clock::time_point, std::unique_ptr<Instance>>> open;
        for (int k = 0; k < together; ++k)
        {
            const auto created = Clock::now();
            open.emplace_back (created, std::make_unique<Instance> (plugin));
            open.back().second->play (0.1f * (float) (round % 10));
        }
        for (auto& [created, i] : open)
        {
            std::this_thread::sleep_until (created + std::chrono::milliseconds (98 + 2 * round));
            i.reset();
        }
    }
    std::printf ("  %d rounds of %d instances deleted as their parameters reach the state\n", waits, together);
    return 0;
}

double rmsDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    double sum = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        sum += (double) (a[i] - b[i]) * (double) (a[i] - b[i]);
    return std::sqrt (sum / (double) a.size());
}
} // namespace

int main (int argc, char** argv)
{
    const auto cycling = argc == 3 && std::strcmp (argv[1], "--lifecycle") == 0;
    if (argc != 2 && ! cycling)
    {
        std::fprintf (stderr, "usage: %s [--lifecycle] <path to the LV2 bundle's .so>\n", argv[0]);
        return 2;
    }

    const std::filesystem::path binary { argv[argc - 1] };
    const auto bundleDir = binary.parent_path();
    const auto dsp = readFile (bundleDir / "dsp.ttl");
    const auto manifest = readFile (bundleDir / "manifest.ttl");

    std::smatch m;
    if (! std::regex_search (manifest, m, std::regex { R"(<([^>]+)>\s*a lv2:Plugin)" }))
    {
        std::fprintf (stderr, "no lv2:Plugin in %s\n", (bundleDir / "manifest.ttl").c_str());
        return 2;
    }
    const std::string uri = m[1];

    if (! cycling && dsp.find ("plug:bypass\n\ta lv2:Parameter") == std::string::npos)
    {
        std::printf ("%s has no bypass parameter\n", uri.c_str());
        return 77;
    }

    std::regex_search (dsp, m, std::regex { R"(@prefix plug:\s*<([^>]+)>)" });

    Plugin plugin;
    plugin.bundle = bundleDir.string() + "/";
    plugin.bypassUri = std::string (m[1]) + "bypass";
    plugin.ports = parsePorts (dsp);
    const std::regex parameter { R"(plug:(\S+)\n\ta lv2:Parameter)" };
    for (std::sregex_iterator it { dsp.begin(), dsp.end(), parameter }, end; it != end; ++it)
        plugin.parameterUris.push_back (std::string (m[1]) + std::string ((*it)[1]));

    // JUCE's plugin must not be unloaded while its statics live; the process exit cleans up.
    auto* lib = dlopen (binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr)
    {
        std::fprintf (stderr, "dlopen: %s\n", dlerror());
        return 2;
    }

    const auto descriptorFn = reinterpret_cast<LV2_Descriptor_Function> (dlsym (lib, "lv2_descriptor"));
    for (uint32_t i = 0; descriptorFn != nullptr && (plugin.descriptor = descriptorFn (i)) != nullptr; ++i)
        if (uri == plugin.descriptor->URI)
            break;

    if (plugin.descriptor == nullptr)
    {
        std::fprintf (stderr, "%s not in %s\n", uri.c_str(), binary.c_str());
        return 2;
    }

    if (cycling)
        return lifecycle (plugin);

    const auto reference = render (plugin, Mode::hostBypass);
    const auto processing = render (plugin, Mode::processing);
    if (! reference || ! processing)
    {
        std::fprintf (stderr, "could not instantiate %s\n", uri.c_str());
        return 2;
    }

    const auto processingDifference = rmsDifference (processing->lastBlock, reference->lastBlock);
    std::printf ("%s: processing differs from host bypass by %.2e RMS\n", uri.c_str(), processingDifference);

    bool pass = true;
    const auto check = [&] (const char* what, bool ok, double difference, int offReports)
    {
        std::printf ("  %-48s %s  (%.2e RMS, %d bypass=0 reports)\n", what, ok ? "pass" : "FAIL", difference, offReports);
        pass = pass && ok;
    };

    for (const auto& [mode, what] : { std::pair { Mode::paramUnconnected, "bypass parameter, lv2:enabled unconnected" },
                                      std::pair { Mode::paramEnabled, "bypass parameter, lv2:enabled = 1" } })
    {
        const auto r = render (plugin, mode);
        const auto difference = r ? rmsDifference (r->lastBlock, reference->lastBlock) : INFINITY;
        check (what, r && difference < tolerance && r->bypassOffReports == 0, difference, r ? r->bypassOffReports : 0);
    }

    // A delay or reverb resumed later holds other tails than one that never stopped, so resuming only
    // has to move the output most of the way from bypassed to processed.
    const auto resumed = render (plugin, Mode::hostResume);
    const auto difference = resumed ? rmsDifference (resumed->lastBlock, reference->lastBlock) : 0.0;
    if (processingDifference < 1.0e-4)
        std::printf ("  %-48s not measurable: processing leaves the sine as it is\n", "lv2:enabled 0 then 1 resumes processing");
    else
        check ("lv2:enabled 0 then 1 resumes processing", resumed && difference > 0.5 * processingDifference, difference, 0);

    return pass ? 0 : 1;
}
