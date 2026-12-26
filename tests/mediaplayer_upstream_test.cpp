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
    std::cout<<"MP7_UPSTREAM_API=PASS\n";
}
