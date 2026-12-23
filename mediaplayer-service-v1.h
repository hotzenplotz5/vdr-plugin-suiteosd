#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vdr/plugin.h>

struct SuiteMediaPlayerV1 {
    uint32_t size{sizeof(SuiteMediaPlayerV1)};
    uint32_t command{0};
    int64_t value{0};
    std::array<char,64> returnPlugin{};
    uint32_t result{0};
    uint32_t state{0};
    uint32_t kind{0};
    uint32_t session{0};
    uint32_t entry{0};
    uint32_t entries{0};
    int32_t positionMs{0};
    int32_t durationMs{0};
    int32_t audioTrack{-1};
    uint32_t audioTracks{0};
    int32_t subtitleTrack{-1};
    uint32_t subtitleTracks{0};
    std::array<char,256> title{};
    std::array<char,4096> uri{};
};

static_assert(sizeof(SuiteMediaPlayerV1)==4480);
static_assert(std::is_trivially_copyable_v<SuiteMediaPlayerV1>);

namespace suiteosd {
inline bool MediaPlayerCall(SuiteMediaPlayerV1 &request)
{
    return cPluginManager::CallFirstService(
        "MediaPlayer-Control-v1.0", &request);
}

inline bool MediaPlayerStart(const char *uri,
                            SuiteMediaPlayerV1 &request)
{
    request = SuiteMediaPlayerV1{};
    if (!uri || !*uri ||
        std::strlen(uri)>=request.uri.size())
        return false;

    request.command=1;
    std::memcpy(request.uri.data(),
                uri,std::strlen(uri)+1);

    std::strcpy(request.returnPlugin.data(),"suiteosd");

    return MediaPlayerCall(request) &&
           request.result==0;
}
}
