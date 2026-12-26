#include "../mediaplayer-service-v1.h"
#include "../video_browser.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

static int mode=0;            // 0 none, 1 upstream, 2 legacy
static MediaplayerServiceV1 seen{};
bool cPluginManager::CallFirstService(const char *id,void *data)
{
    const std::string name=id;
    if(mode==1&&name=="Mediaplayer-Control-v1.0"){
        auto &s=*static_cast<MediaplayerServiceV1*>(data);
        seen=s; s.session=7; s.result=0; s.endReason=1; s.endPositionMs=123; return true;
    }
    if(mode==2&&name=="MediaPlayer-Control-v1.0"){
        static_cast<SuiteMediaPlayerV1*>(data)->session=3; return true;
    }
    return false;
}

int main()
{
    SuiteMediaPlayerV1 r; bool up=true;
    assert(!suiteosd::MediaPlayerCall(r,&up)&&!up);
    r.command=1;
    std::snprintf(r.uri.data(),r.uri.size(),"/v/a.mkv");
    std::snprintf(r.title.data(),r.title.size(),"Film");
    std::snprintf(r.returnPlugin.data(),r.returnPlugin.size(),"suiteosd");
    mode=2; auto old=r;
    assert(suiteosd::MediaPlayerCall(old,&up)&&!up&&old.session==3);
    mode=1;
    assert(suiteosd::MediaPlayerCall(r,&up)&&up&&r.session==7);
    assert(std::string(seen.source)=="/v/a.mkv"&&std::string(seen.label)=="Film");
    assert(std::string(seen.returnPlugin)=="suiteosd"&&seen.startPositionMs==0);
    r.value=-1; assert(suiteosd::MediaPlayerCall(r)&&seen.startPositionMs==-1);
    r.command=2; assert(suiteosd::MediaPlayerCall(r)&&seen.onlySession==7);
    MediaplayerServiceV1 native{};
    r.command=0;
    assert(suiteosd::MediaPlayerCall(r,&up,&native)&&up);
    assert(native.session==7&&native.endReason==1&&native.endPositionMs==123);
    mode=2;
    assert(suiteosd::MediaPlayerCall(r,&up,&native)&&!up);
    assert(native.session==0&&native.endReason==0);

    suiteosd::VideoPosition p;
    auto at=[&]{p.position=5000;p.duration=60000;};
    at(); p.finish(false,false,20000); assert(p.position==20000&&p.duration==60000);
    at(); p.finish(true,false,0);      assert(p.position==0);
    at(); p.finish(false,false,0);     assert(p.position==0);
    at(); p.finish(false,true,0);      assert(p.position==5000);
    at(); p.finish(false,false,90000); assert(p.position==60000);
    // Two native bookmarks, not just the last SuiteOSD playback return.
    struct Bookmark { int positionMs; std::string uri; int durationMs; };
    std::vector<Bookmark> bookmarks{{40000,"/v/a.mkv",60000},{32000,"/v/b.mkv",0}};
    MediaplayerBookmarksV1 wire{}; wire.size=sizeof(wire);
    assert(CopyMediaplayerBookmarks(&wire,bookmarks));
    suiteosd::VideoBookmarkSnapshot snapshot;
    snapshot.replace(true,wire);
    suiteosd::VideoEntry a{"/v/a.mkv","A",false,{},"key-a"};
    suiteosd::VideoEntry b{"/v/b.mkv","B",false,{},"key-b"};
    assert(snapshot.position(a).label()=="0:40 / 1:00");
    assert(snapshot.position(b).label()=="Fortsetzen bei 0:32");
    assert(std::string(suiteosd::VideoPlaybackHint(false,true))=="OK: Fortsetzen · Rot: Von Anfang an");
    // Core SSE revision changes and artwork replaces the selection model.
    suiteosd::VideoPlaybackReturnKey key{"key-a",5,8};
    assert(!key.matches(a,5,9)&&key.matchesLocal(a,5));
    assert(!key.matchesLocal(a,6));
    a.metadata.title="New compact metadata";
    std::set<std::string> changed{"key-a"};
    assert(suiteosd::VideoGridNeedsPaint(a,&changed));
    assert(snapshot.position(a).position==40000);
    a.directory=true; assert(snapshot.position(a).position==0); a.directory=false;
    // Confirmed native deletion/EOF removes only the removed bookmark.
    bookmarks.erase(bookmarks.begin());
    assert(CopyMediaplayerBookmarks(&wire,bookmarks));
    snapshot.replace(true,wire);
    assert(snapshot.position(a).position==0&&snapshot.position(b).position==32000);
    assert(std::string(suiteosd::VideoPlaybackHint(false,false))=="OK: Abspielen");
    wire.count=6; snapshot.replace(true,wire); assert(!snapshot.available());
    snapshot.replace(false,wire); assert(!snapshot.available());
    std::cout<<"MP7_BOOKMARK_REFRESH=PASS\n";
    std::cout<<"MP7_UPSTREAM_API=PASS\n";
}
