#pragma once

// Private native replay evidence carried by the existing SuiteBridge socket.
// This is not a Device credential, grant, or public playback session.
#include <cstddef>
#include <cstdint>
#include <charconv>
#include <chrono>
#include <utility>
#include <mutex>
#include <string>
#include <string_view>

namespace vdrsuite::agent::native_replay
{
inline constexpr const char* ServiceId = "SuiteBridge-NativeReplayEvidence-v1";
inline constexpr std::size_t MaximumPayloadBytes = 8192;
struct Observation {
    std::string deviceId, backendId, recordingId, nativeId, operationId;
    int positionSeconds = -1, durationSeconds = -1;
    std::int64_t expectedRevision = -1, playbackAccountRevision = -1;
};
// Borrowed bytes for the synchronous VDR Service call; the receiver copies.
struct ServiceData {
    std::size_t structSize = sizeof(ServiceData);
    const char* payload = nullptr;
    std::size_t payloadBytes = 0;
};

inline bool token(std::string_view value)
{
    if (value.empty() || value.size() > 128) return false;
    for (unsigned char c : value) if (c < 0x21 || c > 0x7e) return false;
    return true;
}
inline bool valid(const Observation& o)
{
    if (!token(o.deviceId) || !token(o.backendId) || !token(o.operationId) ||
        o.recordingId.size() != 36 || o.recordingId.compare(0,4,"rec_") != 0 ||
        o.nativeId.empty() || o.nativeId.size() > 4096 ||
        o.positionSeconds < 0 || o.durationSeconds <= 0 ||
        o.positionSeconds > o.durationSeconds ||
        o.expectedRevision < 0 || o.playbackAccountRevision < 0) return false;
    for (std::size_t i=4; i<o.recordingId.size(); ++i) {
        const auto c=o.recordingId[i];
        if (!((c>='0'&&c<='9') || (c>='a'&&c<='f'))) return false;
    }
    for (char c : o.nativeId) if (c=='\0'||c=='\r'||c=='\n') return false;
    return true;
}
inline bool encode(const Observation& o, std::string& payload)
{
    payload.clear();
    if (!valid(o)) return false;
    payload=o.deviceId+"\n"+o.backendId+"\n"+o.recordingId+"\n"+o.nativeId+
        "\n"+o.operationId+"\n"+std::to_string(o.positionSeconds)+"\n"+
        std::to_string(o.durationSeconds)+"\n"+std::to_string(o.expectedRevision)+
        "\n"+std::to_string(o.playbackAccountRevision);
    return payload.size() <= MaximumPayloadBytes;
}
template<class T> inline bool number(std::string_view value,T& out)
{
    if (value.empty()) return false;
    const auto parsed=std::from_chars(value.data(),value.data()+value.size(),out);
    return parsed.ec==std::errc{} && parsed.ptr==value.data()+value.size();
}
inline bool decode(std::string_view payload, Observation& out)
{
    out={};
    if (payload.empty() || payload.size()>MaximumPayloadBytes) return false;
    std::string_view f[9];
    for (std::size_t i=0;i<9;++i) {
        const auto end=payload.find('\n');
        if ((i==8)!=(end==std::string_view::npos)) return false;
        f[i]=payload.substr(0,end);
        if (i<8) payload.remove_prefix(end+1);
    }
    Observation o;
    o.deviceId=f[0];o.backendId=f[1];o.recordingId=f[2];o.nativeId=f[3];o.operationId=f[4];
    if (!number(f[5],o.positionSeconds)||!number(f[6],o.durationSeconds)||
        !number(f[7],o.expectedRevision)||!number(f[8],o.playbackAccountRevision)||
        !valid(o)) return false;
    out=std::move(o);
    return true;
}

// One local native player, one pending sample. The socket caller cannot
// publish samples; it can only consume a previously published exact match.
// No persistent history, network I/O, or authorization decision here.
class EvidenceStore final {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto Lifetime = std::chrono::seconds(15);
    // Injected monotonic time only for deterministic tests; never client time.
    bool publish(const ServiceData& data, Clock::time_point now = Clock::now())
    {
        if (data.structSize!=sizeof(data)||!data.payload||
            data.payloadBytes>MaximumPayloadBytes) return false;
        Observation o;
        if (!decode(std::string_view(data.payload,data.payloadBytes),o)) return false;
        std::string canonical;
        if (!encode(o,canonical)) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        pending_=std::move(canonical);
        expiresAt_=now+Lifetime;
        return true;
    }
    bool consume(const std::string& payload, Clock::time_point now = Clock::now())
    {
        Observation o;
        std::string canonical;
        if (!decode(payload,o)||!encode(o,canonical)||canonical!=payload) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (now>=expiresAt_) pending_.clear();
        if (pending_.empty()||pending_!=canonical) return false;
        pending_.clear();
        return true;
    }
    void clear()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.clear();
    }
private:
    std::mutex mutex_;
    std::string pending_;
    Clock::time_point expiresAt_{};
};
} // namespace vdrsuite::agent::native_replay
