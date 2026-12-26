#pragma once
#include <algorithm>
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

// vaapivideo >= 1.13.0: Mediaplayer-Control-v1.0 / Mediaplayer-Event-v1.0.
// Wire copy of MediaplayerServiceV1 (9388 bytes), see the provider README.
struct MediaplayerServiceV1 {
    uint32_t size;
    uint32_t command, onlySession;
    int32_t value;
    char label[256];
    char returnPlugin[64];
    uint32_t singleFile;
    char source[4096];
    uint32_t startEntry;
    int32_t startPositionMs;
    uint32_t entryError;
    char message[256];
    uint32_t result, allowedCommands;
    int32_t endPositionMs;
    uint32_t endReason, session, state;
    int32_t trickSpeed;
    char album[128], artist[128];
    int32_t durationMs;
    uint32_t entry, entryCount;
    char entryUri[4096];
    uint32_t kind;
    int32_t positionMs;
    char title[256];
    int32_t audioTrack;
    uint32_t audioTrackCount;
    int32_t subtitleTrack;
    uint32_t subtitleTrackCount, videoHeight, videoRateMilliHz, videoWidth;
};
static_assert(sizeof(MediaplayerServiceV1)==9388);
static_assert(std::is_trivially_copyable_v<MediaplayerServiceV1>);

namespace suiteosd {
// MediaplayerServiceV1::endReason
inline constexpr uint32_t kMediaEndFinished=1,kMediaEndFailed=5;

template<size_t N,size_t M>
inline void MediaPlayerText(std::array<char,N> &to,const char (&from)[M])
{
    const size_t n=std::min(N-1,strnlen(from,M));
    std::memcpy(to.data(),from,n);
    to[n]=0;
}

inline void MediaPlayerFromUpstream(const MediaplayerServiceV1 &from,
                                    SuiteMediaPlayerV1 &to)
{
    to.result=from.result;
    to.state=from.state;
    to.kind=from.kind;
    to.session=from.session;
    to.entry=from.entry;
    to.entries=from.entryCount;
    to.positionMs=from.positionMs;
    to.durationMs=from.durationMs;
    to.audioTrack=from.audioTrack;
    to.audioTracks=from.audioTrackCount;
    to.subtitleTrack=from.subtitleTrack;
    to.subtitleTracks=from.subtitleTrackCount;
    MediaPlayerText(to.title,from.title);
    MediaPlayerText(to.uri,from.source);
}

// Prefers the upstream service; 1.12.x and the old fork keep working.
// Only Status (0), Play (1) and Stop (2) share their numbers in both APIs.
inline bool MediaPlayerCall(SuiteMediaPlayerV1 &request,bool *upstream=nullptr,
                            MediaplayerServiceV1 *native=nullptr)
{
    if(upstream)*upstream=false;
    if(native)*native={};
    if(request.command<=2){
        MediaplayerServiceV1 next{};
        next.size=sizeof(next);
        next.command=request.command;
        if(request.command==1){
            std::memcpy(next.label,request.title.data(),sizeof(next.label)-1);
            std::memcpy(next.returnPlugin,request.returnPlugin.data(),sizeof(next.returnPlugin)-1);
            std::memcpy(next.source,request.uri.data(),sizeof(next.source)-1);
        }
        // value<0: start at the beginning instead of the provider bookmark.
        if(request.command==1&&request.value<0)next.startPositionMs=-1;
        if(request.command==2)next.onlySession=request.session;
        if(cPluginManager::CallFirstService("Mediaplayer-Control-v1.0",&next)){
            MediaPlayerFromUpstream(next,request);
            if(upstream)*upstream=true;
            if(native)*native=next;
            return true;
        }
    }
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
