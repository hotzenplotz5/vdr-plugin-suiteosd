#ifndef SUITEOSD_ZAPCACHE_SELECTION_H
#define SUITEOSD_ZAPCACHE_SELECTION_H

#include "vendor/zapcache/zapcache_service.h"
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace suiteosd {

// A single latest-wins intent, owned by the native menu event loop.
class HeroZap {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto dwell = std::chrono::milliseconds(220);
private:
    int target_ = 0, source_ = 0;
    Clock::time_point due_{};
public:
    bool pending() const { return target_ > 0; }
    void Cancel() { target_ = source_ = 0; }
    void Select(int target, int current, Clock::time_point now) {
        Cancel();
        if (target > 0 && target != current) {
            target_ = target;
            source_ = current;
            due_ = now + dwell;
        }
    }
    int Take(int selected, int current, bool active, Clock::time_point now) {
        if (!pending()) return 0;
        if (!active || selected != target_ || current != source_) {
            Cancel();
            return 0;
        }
        if (now < due_) return 0;
        const int result = target_;
        Cancel();
        return result;
    }
};

// Prefer the upstream API; zero is a valid response, not an absent service.
template<class Service>
std::uint64_t ReadHeroFrameState(Service service) {
    std::uint64_t state=0;
    if(service("VaapiVideo-FirstPicture-v1.0",&state))return state;
    state=0;
    if(service("VaapiVideo-FrameState-v1.0",&state))return state;
    return 0;
}

// Optional output-provider evidence. The low bit marks a fresh accepted video
// commit; all other bits identify the stream generation. No guessed delay.
class HeroFrameGate {
public:
    using Clock = std::chrono::steady_clock;
private:
    int channel_ = 0;
    std::uint64_t before_ = 0;
    Clock::time_point fastUntil_{};
public:
    void Cancel() { channel_=0;before_=0; }
    void Arm(int channel,std::uint64_t before,Clock::time_point now) {
        Cancel();
        if(channel>0&&before>=2){
            channel_=channel;before_=before>>1;
            fastUntil_=now+std::chrono::seconds(2);
        }
    }
    bool Blocked(int channel) const { return channel_>0&&channel_==channel; }
    bool Fast(int channel,Clock::time_point now) const { return Blocked(channel)&&now<fastUntil_; }
    bool Refresh(int current,std::uint64_t state) {
        if(!channel_)return false;
        if(current!=channel_){Cancel();return true;}
        if((state&1)&&((state>>1)!=before_)&&(state>>1)>0){
            Cancel();return true;
        }
        // Missing/old/unready readback never proves a new video frame.
        return false;
    }
};

// UI selection only. ZapCache owns tuner allocation, debounce, buffers and
// priority. Never request a receiver or change a channel here.
class ZapSelection {
public:
    enum class State { None, Tuned, Buffered };
private:
    int channel_ = 0;
    bool accepted_ = false;
    State state_ = State::None;
public:
    int channel() const { return channel_; }
    State state() const { return state_; }
    bool available() const { return accepted_; }

    template<class Service>
    bool Refresh(Service service) {
        State next = State::None;
        if (accepted_ && channel_ > 0) {
            ZapCacheChannels_v1_0 result{};
            if (service(ZAPCACHE_CHANNELS_V1_0, &result)) {
                for (int i = 0; i < std::clamp(result.count, 0, ZAPCACHE_MAX_CHANNELS); ++i) {
                    const auto &entry = result.channels[i];
                    if (entry.number == channel_ && entry.device > 0) {
                        next = entry.ready ? State::Buffered : State::Tuned;
                        break;
                    }
                }
            }
        }
        const bool changed = next != state_;
        state_ = next;
        return changed;
    }

    template<class Service>
    void Select(int number, Service service) {
        if (number == channel_) return;
        const bool previouslyAccepted = accepted_;
        channel_ = number;
        state_ = State::None;
        accepted_ = false;
        if (number > 0 || previouslyAccepted) {
            const bool handled = service(ZAPCACHE_SELECT_V1_0, &number);
            accepted_ = number > 0 && handled;
        }
        if (accepted_) Refresh(service);
    }
};
}
#endif
