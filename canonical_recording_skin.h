#pragma once
#include "artwork_decode.h"
#include "detail_model.h"
#include "home_perf.h"
#include <string>
#include <tuple>

class cRecording;

namespace suiteosd {
// Caller copies native values while the VDR recording is valid. No native
// object or OSD handle crosses into the canonical HTTP/decode worker.
struct SkinRecordingIdentity {
    std::string fileName, title, subtitle, description;
    bool operator==(const SkinRecordingIdentity &other) const {
        return std::tie(fileName,title,subtitle,description)==
            std::tie(other.fileName,other.title,other.subtitle,other.description);
    }
};
SkinRecordingIdentity CopySkinRecording(const cRecording *recording);

struct SkinRecordingReadback {
    DetailMetadata metadata;
    Artwork poster, fanart;
    std::string status;
    bool canonical=false;
};

// Passive native skins do not own VDR input. Consume ready results only
// during the existing Flush callback; do not synthesize keys or poll HTTP.
// No-store detail data lives only in the selected display instance.
class SkinRecordingReader {
    SkinRecordingIdentity identity;
    int pw=0,ph=0,fw=0,fh=0;
    bool preview=false;
    unsigned long profileRevision=0,recordingRevision=0;
    DispatchFuture<SkinRecordingReadback> job;
    std::shared_ptr<std::atomic<bool>> cancel;
    SkinRecordingReadback result;
public:
    ~SkinRecordingReader();
    void clear();
    const SkinRecordingReadback &read(const SkinRecordingIdentity &recording,
        int posterW,int posterH,int fanartW,int fanartH,bool homePreview);
    const SkinRecordingReadback &value() const {return result;}
};
// A passive display has at most one local decode in flight per image slot.
// A changed selection discards stale pixels immediately; only the newest
// requested image can be published. VDR retains drawing/Flush ownership.
class SkinLocalArtworkReader {
    using Key=std::tuple<std::string,std::string,int,int,bool,bool>;
    Key requested{},submitted{};
    DispatchFuture<Artwork> job;
    Artwork result;
    bool resolved=false;
public:
    ~SkinLocalArtworkReader();
    const Artwork &read(const std::string &pathOrName,int w,int h,
        bool detail=false,bool logo=false,const std::string &shortName={});
};
} // namespace suiteosd
