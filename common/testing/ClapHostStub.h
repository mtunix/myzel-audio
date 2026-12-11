#pragma once

#include <clap/ext/track-info.h>
#include <clap/host.h>
#include <clap/version.h>

#include <cstdint>
#include <cstring>

namespace myzel::testing
{

/** A CLAP host that serves only track info (`clap.track-info/1`, or the draft ID alone), with the flags a test sets. */
struct ClapHostStub
{
    enum class Offers
    {
        final,
        draftOnly,
        nothing
    };

    explicit ClapHostStub (uint64_t trackFlags = 0, Offers offered = Offers::final)
        : flags (trackFlags), offers (offered)
    {
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "Track info stub";
        host.vendor = "Myzel Audio tests";
        host.url = "";
        host.version = "1";
        host.get_extension = [] (const clap_host* h, const char* id) -> const void*
        {
            auto& self = *static_cast<ClapHostStub*> (h->host_data);
            const auto isFinal = std::strcmp (id, CLAP_EXT_TRACK_INFO) == 0;
            const auto isDraft = std::strcmp (id, CLAP_EXT_TRACK_INFO_COMPAT) == 0;

            if ((isFinal && self.offers == Offers::final) || (isDraft && self.offers == Offers::draftOnly))
                return &self.trackInfo;

            return nullptr;
        };
        host.request_restart = [] (const clap_host*) {};
        host.request_process = [] (const clap_host*) {};
        host.request_callback = [] (const clap_host*) {};

        trackInfo.get = [] (const clap_host* h, clap_track_info* info)
        {
            auto& self = *static_cast<ClapHostStub*> (h->host_data);
            ++self.queries;
            *info = {};
            info->flags = self.flags;
            std::strncpy (info->name, "FX 1", sizeof (info->name) - 1);
            return true;
        };
    }

    clap_host host {};
    clap_host_track_info trackInfo {};
    uint64_t flags;
    Offers offers;
    int queries = 0;

    ClapHostStub (const ClapHostStub&) = delete;
    ClapHostStub& operator= (const ClapHostStub&) = delete;
};

} // namespace myzel::testing
