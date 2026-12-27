#pragma once

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

// The least of WAV the align tool needs: PCM 16/24/32 bit and float 32, any channel count.

namespace spinel::tools
{

struct Wav
{
    int sampleRate = 0;
    std::vector<std::vector<float>> channels;
    int frames() const { return channels.empty() ? 0 : static_cast<int> (channels.front().size()); }
};

inline std::optional<Wav> readWav (const std::string& path)
{
    std::ifstream file (path, std::ios::binary);
    const std::vector<unsigned char> d ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    const auto u16 = [&] (std::size_t i) { return static_cast<std::uint32_t> (d[i] | (d[i + 1] << 8)); };
    const auto u32 = [&] (std::size_t i) { return u16 (i) | (u16 (i + 2) << 16); };
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) != 0 || std::memcmp (d.data() + 8, "WAVE", 4) != 0)
        return {};

    Wav wav;
    std::uint32_t format = 0, count = 0, bits = 0;
    for (std::size_t at = 12; at + 8 <= d.size();)
    {
        const auto size = static_cast<std::size_t> (u32 (at + 4));
        const auto body = at + 8;
        if (std::memcmp (&d[at], "fmt ", 4) == 0 && body + 16 <= d.size())
        {
            format = u16 (body);
            count = u16 (body + 2);
            wav.sampleRate = static_cast<int> (u32 (body + 4));
            bits = u16 (body + 14);
            if (format == 0xfffe && size >= 26)
                format = u16 (body + 24);
        }
        else if (std::memcmp (&d[at], "data", 4) == 0 && count > 0 && bits >= 16)
        {
            const auto bytes = static_cast<std::size_t> (bits / 8);
            const auto frames = std::min (size, d.size() - body) / (bytes * count);
            wav.channels.assign (count, std::vector<float> (frames));
            for (std::size_t f = 0; f < frames; ++f)
                for (std::size_t c = 0; c < count; ++c)
                {
                    const auto i = body + (f * count + c) * bytes;
                    float v = 0.0f;
                    if (format == 3 && bits == 32)
                    {
                        const auto raw = u32 (i);
                        std::memcpy (&v, &raw, 4);
                    }
                    else
                    {
                        std::uint32_t raw = 0;
                        for (std::size_t b = 0; b < bytes; ++b)
                            raw |= static_cast<std::uint32_t> (d[i + b]) << (8 * (4 - bytes + b));
                        v = static_cast<float> (static_cast<double> (static_cast<std::int32_t> (raw)) / 2147483648.0);
                    }
                    wav.channels[c][f] = v;
                }
            return wav;
        }
        at = body + size + (size & 1u);
    }
    return {};
}

inline bool writeWav (const std::string& path, const Wav& wav)
{
    std::ofstream file (path, std::ios::binary);
    const auto put = [&] (std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) file.put (static_cast<char> ((v >> (8 * i)) & 0xff)); };
    const auto count = static_cast<std::uint32_t> (wav.channels.size()), rate = static_cast<std::uint32_t> (wav.sampleRate);
    const auto size = static_cast<std::uint32_t> (wav.frames()) * count * 4;
    file.write ("RIFF", 4); put (36 + size, 4); file.write ("WAVEfmt ", 8);
    put (16, 4); put (3, 2); put (count, 2); put (rate, 4); put (rate * count * 4, 4); put (count * 4, 2); put (32, 2);
    file.write ("data", 4); put (size, 4);
    for (int f = 0; f < wav.frames(); ++f)
        for (const auto& c : wav.channels)
        {
            std::uint32_t raw;
            std::memcpy (&raw, &c[static_cast<std::size_t> (f)], 4);
            put (raw, 4);
        }
    return file.good();
}

} // namespace spinel::tools
