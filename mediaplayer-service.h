// SPDX-License-Identifier: MIT
#ifndef VAAPIVIDEO_MEDIAPLAYER_SERVICE_H
#define VAAPIVIDEO_MEDIAPLAYER_SERVICE_H

#include <cstdint>
#include <type_traits>

// Draft native VDR contract. Same process, architecture and C++ ABI.
// Probe each ID with nullptr. True means recognized, inspect the payload for success.
// Reject unknown IDs and incompatible size/version without modifying the payload.
namespace VaapiMediaplayer {
inline constexpr char StartId[] = "VaapiVideo-MediaplayerStart-v1.0";
inline constexpr char StatusId[] = "VaapiVideo-MediaplayerStatus-v1.0";
inline constexpr std::uint32_t Version = 0x00010000u;

enum class Result : std::uint32_t { Unavailable = 0, Accepted = 1, Invalid = 2, Busy = 3 };
enum class State : std::uint32_t {
    Unknown = 0, Opening = 1, Playing = 2, Paused = 3, Ended = 4, Stopped = 5, Failed = 6
};
enum class Error : std::uint32_t {
    None = 0, Open = 1, Unsupported = 2, Decode = 3, Device = 4, Busy = 5
};

constexpr bool terminal(State s) noexcept {
    return s == State::Ended || s == State::Stopped || s == State::Failed;
}

// Main thread only. Caller owns the strings until Service returns.
// Accept only authorized absolute local video paths. No playlist expansion.
// Service launches never reopen the provider's browser. The caller owns its UI.
struct Start {
    std::uint32_t size{sizeof(Start)};
    std::uint32_t version{Version};
    const char *path{nullptr};
    const char *title{nullptr}; // optional UTF-8
    Result result{Result::Unavailable};
    std::uint32_t reserved{0};
    std::uint64_t id{0}; // output, nonzero only for Accepted
};

// Snapshot only. Keep id unchanged and overwrite all output fields on each query.
// Unknown covers zero, expired and foreign IDs. Never resume a menu on Unknown.
struct Status {
    std::uint32_t size{sizeof(Status)};
    std::uint32_t version{Version};
    std::uint64_t id{0}; // input, scoped to this provider lifetime
    State state{State::Unknown};
    Error error{Error::None};
    std::int64_t positionMs{-1};
    std::int64_t durationMs{-1};
};

static_assert(std::is_standard_layout_v<Start> && std::is_trivially_copyable_v<Start>);
static_assert(std::is_standard_layout_v<Status> && std::is_trivially_copyable_v<Status>);
} // namespace VaapiMediaplayer
#endif
