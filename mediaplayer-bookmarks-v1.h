// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>

// Optional read-only service. Fixed wire layout, existing setup.conf unchanged.
inline constexpr char MediaplayerBookmarksService[] = "Mediaplayer-Bookmarks-v1.0";
// Same wire layout; optional worker-only readback for legacy unknown durations.
inline constexpr char MediaplayerBookmarkDurationsService[] = "Mediaplayer-BookmarkDurations-v1.0";
struct MediaplayerBookmarksV1 {
    uint32_t size;
    uint32_t count;
    struct Entry {
        int32_t positionMs, durationMs; // duration 0 = unknown
        char uri[4096];
    } entries[5];
};
static_assert(sizeof(MediaplayerBookmarksV1)==20528);
static_assert(std::is_trivially_copyable_v<MediaplayerBookmarksV1>);

// Only the native bookmark owner writes this snapshot. No filesystem or setup writes.
template<class Bookmarks>
bool CopyMediaplayerBookmarks(void *data, const Bookmarks &bookmarks) {
    if (!data) return true;
    uint32_t size=0;
    std::memcpy(&size,data,sizeof(size));
    if(size!=sizeof(MediaplayerBookmarksV1)) return false;
    MediaplayerBookmarksV1 reply{};
    reply.size=sizeof(reply);
    for(const auto &bookmark:bookmarks) {
        if(reply.count==5) break;
        if(bookmark.positionMs<=0 || bookmark.uri.empty() ||
           bookmark.uri.front()!='/' || bookmark.uri.size()>=sizeof(reply.entries[0].uri) ||
           bookmark.uri.find('\0')!=bookmark.uri.npos) continue;
        auto &entry=reply.entries[reply.count++];
        entry.positionMs=bookmark.positionMs;
        entry.durationMs=bookmark.durationMs>=bookmark.positionMs?bookmark.durationMs:0;
        std::memcpy(entry.uri,bookmark.uri.data(),bookmark.uri.size());
    }
    std::memcpy(data,&reply,sizeof(reply));
    return true;
}
