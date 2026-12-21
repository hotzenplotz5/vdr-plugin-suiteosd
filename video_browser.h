// Optional, local-only video playback. No import or recording mutations.
#pragma once
#include "mediaplayer-service.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace suitevideo {
namespace fs = std::filesystem;
namespace mp = VaapiMediaplayer;

struct Row {
    fs::path path;
    std::string label;
    bool folder;
};
struct View {
    fs::path root, dir, selected;
};
struct Page {
    std::vector<Row> rows;
    std::string message;
};

inline bool video(const fs::path &path)
{
    auto ext = path.extension().string();
    for (char &c : ext) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    for (auto e : {".mkv", ".mp4", ".mov", ".m4v", ".webm", ".avi", ".ts", ".mpg", ".mpeg"})
        if (ext == e) return true;
    return false;
}

inline bool safeName(const std::string &s)
{
    return !s.empty() && s.front() != '.' && s.find_first_of("\t\r\n") == std::string::npos;
}

// Run only in the directory worker. Re-read grants on descent and before launch.
inline Page scan(const fs::path &config, const View &view, bool verify = false)
{
    Page page;
    std::ifstream in(config);
    std::string line;
    bool granted = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] != '/') continue;
        std::error_code ec;
        auto root = fs::canonical(line, ec);
        if (ec || root == root.root_path() || !fs::is_directory(root, ec)) continue;
        if (view.root.empty()) page.rows.push_back({root, root.string(), true});
        else if (root == view.root) granted = true;
    }
    if (view.root.empty()) {
        if (page.rows.empty()) page.message = "Keine Videoordner in videosources.conf verfügbar";
        return page;
    }
    std::error_code ec;
    auto rel = view.dir.lexically_relative(view.root);
    if (!granted || rel.empty() || *rel.begin() == ".." ||
        fs::canonical(view.dir, ec) != view.dir || ec)
        return {{}, "Videoordner nicht mehr verfügbar"};
    if (verify) {
        const auto &p = view.selected;
        if (p.parent_path() != view.dir || !safeName(p.filename().string()) || !video(p) ||
            !fs::is_regular_file(fs::symlink_status(p, ec)) || ec)
            return {{}, "Video nicht mehr verfügbar"};
        return page;
    }
    for (fs::directory_iterator it(view.dir, ec), end; !ec && it != end; it.increment(ec)) {
        auto p = it->path();
        auto label = p.filename().string();
        if (!safeName(label)) continue;
        std::error_code err;
        auto type = it->symlink_status(err);
        if (err) continue;
        if (fs::is_directory(type)) page.rows.push_back({p, label + "/", true});
        else if (fs::is_regular_file(type) && video(p)) page.rows.push_back({p, label, false});
    }
    if (ec) return {{}, "Videoordner nicht lesbar"};
    std::sort(page.rows.begin(), page.rows.end(), [](const Row &a, const Row &b) {
        return a.folder != b.folder ? a.folder : a.label < b.label;
    });
    if (page.rows.empty()) page.message = "Keine Videos in diesem Ordner";
    return page;
}

template<class Plugin> bool available(Plugin *p)
{
    return p && p->Service(mp::StartId, nullptr) && p->Service(mp::StatusId, nullptr);
}

struct Replay {
    std::uint64_t id = 0;
    View saved;
    template<class Plugin> mp::Result start(Plugin *p, const View &v)
    {
        if (id) return mp::Result::Busy;
        if (!available(p)) return mp::Result::Unavailable;
        mp::Start r;
        auto title = v.selected.filename().string();
        r.path = v.selected.c_str();
        r.title = title.c_str();
        if (!p->Service(mp::StartId, &r)) return mp::Result::Unavailable;
        if (r.result != mp::Result::Accepted) return r.result;
        if (!r.id) return mp::Result::Unavailable;
        saved = v;
        id = r.id;
        return r.result;
    }
    template<class Plugin> mp::State poll(Plugin *p)
    {
        mp::Status q;
        q.id = id;
        if (!id || !p || !p->Service(mp::StatusId, &q) || q.id != id) q.state = mp::State::Unknown;
        if (q.state == mp::State::Unknown || mp::terminal(q.state)) id = 0;
        return q.state;
    }
};
} // namespace suitevideo
