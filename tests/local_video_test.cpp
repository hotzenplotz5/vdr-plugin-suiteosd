#include "../video_browser.h"
#include <cassert>
#include <cstdlib>
#include <sys/stat.h>

namespace sv = suitevideo;
namespace mp = VaapiMediaplayer;
namespace fs = std::filesystem;
struct Mock {
    bool status = true;
    mp::State state = mp::State::Opening;
    bool stale = false;
    bool Service(const std::string &name, void *data) {
        if (name == mp::StartId) {
            if (!data) return true;
            auto &r = *static_cast<mp::Start *>(data);
            assert(std::string(r.title) == "Film.MKV");
            r.id = 42;
            r.result = mp::Result::Accepted;
            return true;
        }
        if (name != mp::StatusId || !status) return false;
        if (!data) return true;
        auto &q = *static_cast<mp::Status *>(data);
        assert(q.id == 42);
        if (stale) ++q.id;
        q.state = state;
        return true;
    }
};

int main() {
    char dir[] = "/tmp/suitevideo-XXXXXX";
    const auto temp = mkdtemp(dir);
    assert(temp);
    const fs::path base(temp), root = base/"Meine Filme", config = base/"videosources.conf";
    fs::create_directories(root/"Serie");
    std::ofstream(config) << "/\nrelative\n" << root.string() << '\n';
    for (auto file : {"Film.MKV", "Musik.mp3", "list.m3u8", ".hidden.mp4"})
        std::ofstream(root/file) << "fixture";
    fs::create_directory_symlink(base, root/"outside");
    fs::create_symlink(root/"Film.MKV", root/"alias.mp4");
    assert(mkfifo((root/"pipe.mp4").c_str(),0600)==0);
    assert(sv::scan(config, {}).rows.size()==1);
    sv::View view{root,root,root/"Film.MKV"};
    auto page = sv::scan(config, view);
    assert(page.rows.size()==2 && page.rows[0].folder && page.rows[1].path==view.selected);
    assert(sv::scan(config, view,true).message.empty());
    assert(!sv::scan(config,{root,root,root/"alias.mp4"},true).message.empty());
    assert(!sv::scan(config,{root,root/"outside",{} }).message.empty());
    assert(!sv::scan(config,{root,base,{} }).message.empty());
    assert(!sv::scan(config,{root,root,root/"pipe.mp4"},true).message.empty());
    std::ofstream(config,std::ios::trunc).close();
    assert(!sv::scan(config,view,true).message.empty());
    Mock p;
    sv::Replay replay;
    assert(!sv::available<Mock>(nullptr));
    p.status=false;
    assert(replay.start(&p,view)==mp::Result::Unavailable);
    p.status=true;
    for (auto terminal : {mp::State::Failed,mp::State::Stopped,mp::State::Ended}) {
        assert(replay.start(&p,view)==mp::Result::Accepted);
        assert(replay.start(&p,view)==mp::Result::Busy);
        for (auto state : {mp::State::Opening,mp::State::Playing,mp::State::Paused,terminal}) {
            p.state=state;
            assert(replay.poll(&p)==state);
        }
        assert(!replay.id && replay.saved.selected==view.selected);
        assert(replay.poll(&p)==mp::State::Unknown);
    }
    assert(replay.start(&p,view)==mp::Result::Accepted);
    p.stale=true;
    assert(replay.poll(&p)==mp::State::Unknown && !replay.id);
    fs::remove_all(base);
}
