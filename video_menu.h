#pragma once
#include "video_browser.h"
#include <vdr/osd.h>
#include <vdr/osdbase.h>
#include <vdr/player.h>
#include <vdr/plugin.h>
#include <vdr/remote.h>
#include <vdr/skins.h>
#include <chrono>
#include <future>
#include <utility>

namespace suitevideo {
inline bool enabled = false;
inline Replay replay;
inline View resume;
inline bool queued = false;
inline std::string warning;
inline std::future<Page> task;

inline cPlugin *provider() { return cPluginManager::GetPlugin("vaapivideo"); }

inline bool open(View view = {})
{
    if (queued || replay.id || !cRemote::CallPlugin("suiteosd")) return false;
    resume = std::move(view);
    queued = true;
    return true;
}

inline void tick()
{
    if (!replay.id) return;
    auto state = replay.poll(provider());
    if (!mp::terminal(state)) return;
    // A user-opened menu or replacement replay takes precedence over returning.
    if (cOsd::IsOpen() || cRemote::HasKeys()) return;
    {
        cMutexLock lock;
        if (cControl::Control(lock)) return;
    }
    if (open(replay.saved) && state == mp::State::Failed)
        warning = "Video konnte nicht abgespielt werden";
}

inline void shutdown()
{
    replay = {};
    queued = false;
    if (task.valid()) task.wait();
}

class Browser final : public cOsdMenu {
    View view;
    Page page;
    bool pending = false;
    bool checking = false;

    void load(bool check = false)
    {
        if (task.valid() && task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            retry = true;
            SetNeedsFastResponse(true);
            return;
        }
        retry = false;
        const char *base = cPlugin::ConfigDirectory("suiteosd");
        const auto config = base && *base ? fs::path(base) / "videosources.conf" : fs::path{};
        checking = check;
        pending = true;
        SetNeedsFastResponse(true);
        Clear();
        Add(new cOsdItem(check ? "Video wird geprüft …" : "Videoordner werden geladen …", osUnknown, false));
        task = std::async(std::launch::async, [config, copy = view, check] {
            try { return scan(config, copy, check); }
            catch (...) { return Page{{}, "Videoordner nicht lesbar"}; }
        });
    }

    bool retry = false;

    eOSState finish()
    {
        if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return osContinue;
        page = task.get();
        pending = false;
        SetNeedsFastResponse(false);
        if (checking) {
            if (page.message.empty()) {
                auto result = replay.start(provider(), view);
                if (result == mp::Result::Accepted) return osEnd;
                warning = result == mp::Result::Busy ? "Eine Wiedergabe läuft bereits" :
                          result == mp::Result::Invalid ? "Videoformat nicht unterstützt" :
                          "Videoplayer nicht verfügbar";
            } else warning = page.message;
            load();
            Display();
            return osContinue;
        }
        Clear();
        SetTitle(view.dir.empty() ? "Videos" : view.dir.filename().c_str());
        if (!warning.empty()) {
            Add(new cOsdItem(warning.c_str(), osUnknown, false));
            warning.clear();
        }
        offset = Count();
        if (!page.message.empty()) Add(new cOsdItem(page.message.c_str(), osUnknown, false));
        for (const auto &row : page.rows) {
            auto *item = new cOsdItem(row.label.c_str());
            Add(item);
            if (row.path == view.selected) SetCurrent(item);
        }
        Display();
        return osContinue;
    }

    int offset = 0;
public:
    explicit Browser(View from) : cOsdMenu("Videos"), view(std::move(from)) { load(); }
    eOSState ProcessKey(eKeys key) override
    {
        if (key == kBack) {
            if (pending || retry || view.root.empty()) return osEnd;
            const auto child = view.dir;
            if (view.dir == view.root) view = {};
            else view.dir = view.dir.parent_path();
            view.selected = child;
            load();
            Display();
            return osContinue;
        }
        if (retry) { load(); return osContinue; }
        if (pending) return finish();
        if (key == kOk || key == kPlay) {
            const int index = Current() - offset;
            if (index < 0 || size_t(index) >= page.rows.size()) return osContinue;
            const auto &row = page.rows[size_t(index)];
            if (row.folder) {
                if (view.root.empty()) view.root = row.path;
                view.dir = row.path;
                view.selected.clear();
            } else view.selected = row.path;
            load(!row.folder);
            Display();
            return osContinue;
        }
        return cOsdMenu::ProcessKey(key);
    }
};
} // namespace suitevideo
