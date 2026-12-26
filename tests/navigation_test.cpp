#include "../zapcache_selection.h"
#include <cstring>
#include "../navigation.h"
#include "../home_cache.h"
#include <cassert>
#include <string>
#include <vector>

int main()
{
    // Exact optional ZapCache ABI, no VDR or tuner required in this unit test.
    {
        suiteosd::ZapSelection selection;
        std::vector<int> calls;
        bool present=false;
        ZapCacheChannels_v1_0 readback{};
        auto service=[&](const char *id,void *data){
            if(std::strcmp(id,ZAPCACHE_SELECT_V1_0)==0){
                calls.push_back(*static_cast<int *>(data));return present;
            }
            assert(std::strcmp(id,ZAPCACHE_CHANNELS_V1_0)==0);
            *static_cast<ZapCacheChannels_v1_0 *>(data)=readback;return present;
        };
        selection.Select(2,service);
        assert(!selection.available()&&selection.state()==suiteosd::ZapSelection::State::None);
        selection.Select(2,service);assert(calls.size()==1);
        selection.Select(0,service);assert(calls.size()==1);
        present=true;
        selection.Select(3,service);assert(selection.available());
        readback.count=2;readback.channels[0]={2,1,true,false};readback.channels[1]={3,2,false,false};
        assert(selection.Refresh(service)&&selection.state()==suiteosd::ZapSelection::State::Tuned);
        readback.channels[1].ready=true;
        assert(selection.Refresh(service)&&selection.state()==suiteosd::ZapSelection::State::Buffered);
        assert(!selection.Refresh(service));
        readback.channels[1].device=0;
        assert(selection.Refresh(service)&&selection.state()==suiteosd::ZapSelection::State::None);
        selection.Select(4,service);
        assert(selection.state()==suiteosd::ZapSelection::State::None);
        selection.Select(0,service);
        assert((calls==std::vector<int>{2,3,4,0}));
    }
    {
        using Zap = suiteosd::HeroZap;
        Zap zap;
        const auto now=Zap::Clock::time_point{};
        zap.Select(2,1,now);
        assert(zap.pending()&&zap.Take(2,1,true,now)==0);
        zap.Select(3,1,now+std::chrono::milliseconds(100));
        assert(zap.Take(3,1,true,now+Zap::dwell)==0);
        assert(zap.Take(3,1,true,now+Zap::dwell+std::chrono::milliseconds(100))==3);
        assert(!zap.pending()&&zap.Take(3,1,true,now+Zap::dwell)==0);
        zap.Select(2,1,now);zap.Select(1,1,now);assert(!zap.pending());
        zap.Select(2,1,now);assert(zap.Take(2,1,false,now+Zap::dwell)==0&&!zap.pending());
        zap.Select(2,1,now);assert(zap.Take(3,1,true,now+Zap::dwell)==0&&!zap.pending());
        zap.Select(2,1,now);assert(zap.Take(2,4,true,now+Zap::dwell)==0&&!zap.pending());
        zap.Select(2,1,now);zap.Cancel();assert(!zap.pending());
    }
    {
        bool upstream=true,legacy=true;
        std::uint64_t current=5;
        std::vector<std::string> calls;
        auto service=[&](const char *id,void *data){
            calls.emplace_back(id);
            if(std::strcmp(id,"VaapiVideo-FirstPicture-v1.0")==0&&upstream){
                *static_cast<std::uint64_t *>(data)=current;return true;
            }
            if(std::strcmp(id,"VaapiVideo-FrameState-v1.0")==0&&legacy){
                *static_cast<std::uint64_t *>(data)=7;return true;
            }
            return false;
        };
        assert(suiteosd::ReadHeroFrameState(service)==5&&calls.size()==1);
        assert(calls[0]=="VaapiVideo-FirstPicture-v1.0");
        calls.clear();current=0;
        assert(suiteosd::ReadHeroFrameState(service)==0&&calls.size()==1);
        calls.clear();upstream=false;
        assert(suiteosd::ReadHeroFrameState(service)==7&&calls.size()==2);
        assert(calls[1]=="VaapiVideo-FrameState-v1.0");
        calls.clear();legacy=false;
        assert(suiteosd::ReadHeroFrameState(service)==0&&calls.size()==2);
    }
    {
        using Gate=suiteosd::HeroFrameGate;
        Gate gate;
        const auto now=Gate::Clock::time_point{};
        gate.Arm(2,0,now);assert(!gate.Blocked(2)); // old/other provider
        gate.Arm(2,3,now);assert(gate.Blocked(2)&&gate.Fast(2,now));
        assert(!gate.Refresh(2,3)&&gate.Blocked(2)); // old picture
        assert(!gate.Refresh(2,4)&&gate.Blocked(2)); // new generation, no frame
        assert(!gate.Refresh(2,0)&&gate.Blocked(2)); // temporary unavailable
        assert(!gate.Fast(2,now+std::chrono::seconds(3))&&gate.Blocked(2));
        assert(gate.Refresh(2,5)&&!gate.Blocked(2)); // fresh new commit
        gate.Arm(3,5,now);gate.Arm(4,6,now); // superseded switch
        assert(!gate.Blocked(3)&&gate.Blocked(4));
        assert(!gate.Refresh(4,7)&&gate.Blocked(4)); // previous generation
        assert(gate.Refresh(4,9)&&!gate.Blocked(4));
        gate.Arm(3,9,now);assert(gate.Refresh(1,9)&&!gate.Blocked(3)); // external switch
    }
    using namespace suiteosd;
    {
        HomeRailRetry retry;
        for(long code:{401,403,404,429,500,200,0}){
            retry.finish(false,code,"",1);
            assert(!retry.take(true,9000000000LL));
        }
        retry.finish(false,503,"",1);
        assert(!retry.take(true,250000000));
        assert(!retry.take(false,250000001));
        assert(retry.take(true,250000001));
        assert(!retry.take(true,250000001));
        retry.finish(false,0,"Core-HTTP-Verbindung fehlgeschlagen",300000000);
        assert(!retry.take(true,1299999999));
        assert(retry.take(true,1300000000));
        retry.finish(false,504,"",1400000000);
        assert(!retry.take(true,9000000000LL));
        retry.finish(true,200,"",0);
        retry.finish(false,502,"",1);
        assert(retry.take(true,250000001));
        retry.finish(false,503,"",1);
        retry={}; // SSE/profile invalidation
        assert(!retry.take(true,9000000000LL));
    }
    struct Pixels {std::vector<uint32_t> argb;bool valid()const{return !argb.empty();}};
    // Real cache invalidation must retain the exact visible fallback node
    // and pixels, and schedule one retry only after a snapshot changes.
    HomeLru<std::string,Pixels> epgFallback;
    epgFallback.emplace("epg:logo",Pixels{{0xff123456u}});
    epgFallback.emplace("epg:empty",Pixels{});
    bool attempted=true,emptyAttempted=true;
    const auto *before=&epgFallback.find("epg:logo")->second;
    int evictions=0;
    auto evict=[&](const Pixels &){++evictions;};
    assert(InvalidateHomeFallback(epgFallback,"epg:logo",attempted,evict));
    assert(&epgFallback.find("epg:logo")->second==before);
    assert(before->argb==std::vector<uint32_t>{0xff123456u}&&evictions==0);
    assert(HomeFallbackNeedsRefresh(true,attempted));
    attempted=true;
    assert(!HomeFallbackNeedsRefresh(true,attempted));
    assert(!InvalidateHomeFallback(epgFallback,"epg:empty",emptyAttempted,evict));
    assert(epgFallback.find("epg:empty")==epgFallback.end()&&evictions==1);
    PrivateArtworkCache<std::string,Pixels> privateImages(8);
    const auto now=decltype(privateImages)::Clock::now();
    privateImages.put("scope-a",{"asset",{{1,2}},now+std::chrono::seconds(1)},now);
    assert(privateImages.get("scope-a",now).asset=="asset"&&privateImages.get("scope-b",now).asset.empty());
    assert(privateImages.get("scope-a",now+std::chrono::seconds(1)).asset.empty());
    privateImages.put("scope-a",{"asset",{{1,2}},now},now);assert(privateImages.pixelBytes()==0);
    privateImages.put("scope-a",{"asset",{{1,2}},now+std::chrono::seconds(1)},now);
    privateImages.put("scope-b",{"asset",{{3,4}},now+std::chrono::seconds(1)},now);
    assert(privateImages.get("scope-a",now).asset.empty()&&privateImages.pixelBytes()==8);
    static_assert(kHomePosterWorkers==4);
    assert(!AllowNativeFallbackCardRead(false,false)); // not requested yet
    assert(!AllowNativeFallbackCardRead(true,true)); // authoritative rail in flight
    assert(!AllowNativeFallbackCardRead(false,true)); // invalidated in flight
    assert(AllowNativeFallbackCardRead(true,false)); // settled failure: native fallback
    std::vector<int> focusedOrder;
    auto visit=[&](int i){focusedOrder.push_back(i);};
    HomeFocusedFirst(3,3,5,visit);
    assert((focusedOrder==std::vector<int>{5,3,4}));
    focusedOrder.clear();HomeFocusedFirst(3,3,9,visit);
    assert((focusedOrder==std::vector<int>{3,4,5}));
    focusedOrder.clear();HomeFocusedFirst(0,6,3,visit);
    assert((focusedOrder==std::vector<int>{3,0,1,2,4,5}));
    focusedOrder.clear();HomeFocusedFirst(3,0,3,visit);
    assert(focusedOrder.empty());
    assert(RetryHomePoster(false,0,"Core-HTTP-Verbindung fehlgeschlagen",0));
    assert(RetryHomePoster(false,502,"",0));
    assert(RetryHomePoster(false,504,"",0));
    assert(!RetryHomePoster(false,0,"Core-HTTP-Verbindung fehlgeschlagen",1));
    for(long code:{400L,401L,403L,404L,503L})
        assert(!RetryHomePoster(false,code,"",0));
    assert(!RetryHomePoster(true,200,"",0));
    assert(!RetryHomePoster(false,0,"Ungültige Artwork-ID",0));
    HomeLru<int,int> cache;
    cache.emplace(1,10);cache.emplace(2,20);cache.emplace(3,30);
    const auto *retained=&cache.find(1)->second;
    cache.evictOldest();assert(cache.size()==2&&cache.find(2)==cache.end());
    assert(&cache.find(1)->second==retained&&*retained==10);
    cache.insertOrAssign(1,11);assert(&cache.find(1)->second==retained&&*retained==11);
    cache.eraseIf([](int k,int){return k==3;});assert(cache.size()==1);
    cache.clear();assert(cache.size()==0);
    for(auto size:{PreviewRect{0,0,1280,720},PreviewRect{0,0,1920,1080},PreviewRect{0,0,3840,2160}}){
        const auto full=FullscreenOsdRect(size.w,size.h,{96,54,1728,972});
        assert(full.x==0&&full.y==0&&full.w==size.w&&full.h==size.h);
        assert(InclusiveOsdEnd(1599,1600,full.w)==full.w-1);
        assert(InclusiveOsdEnd(899,900,full.h)==full.h-1);
        for(bool expanded:{false,true}){
            const auto video=AlignPreviewRect(HomeLayout::videoX(expanded)*full.w/1600,HomeLayout::videoY*full.h/900,
                HomeLayout::videoW*full.w/1600,HomeLayout::videoH*full.h/900);
            assert(video.x>=0&&video.y>=0&&video.x+video.w<=full.w&&video.y+video.h<=full.h);
        }
    }
    const auto fallback=FullscreenOsdRect(0,0,{96,54,1728,972});
    assert(fallback.x==96&&fallback.y==54&&fallback.w==1728&&fallback.h==972);
    Navigation n;
    assert(n.section == 0 && !n.sideFocused);
    n.card[0]=0;
    n.Move(Direction::Up, 3, 6);
    assert(n.IconSidebar());
    n.Move(Direction::Left,3,7);assert(n.ExpandedSidebar());
    n.Move(Direction::Right,3,7);assert(n.IconSidebar());
    n.Move(Direction::Left,3,7);assert(n.ExpandedSidebar());
    assert(n.Move(Direction::Back,3,7)==Activation::None&&n.IconSidebar());
    n.Move(Direction::Down, 1, 5);
    assert(n.sideIndex == 1);
    n.Move(Direction::Right, 1, 5);
    assert(!n.sideFocused); // exit sidebar without activating
    n.Move(Direction::Down, 9, 4);
    assert(n.section == 1);
    for (int i = 0; i < 7; ++i)
        n.Move(Direction::Right, 9, 4);
    assert(n.card[1] == 7 && n.firstCard[1] == 4);
    n.Move(Direction::Down, 3, 4);
    assert(n.section == 2);
    assert(n.firstCard[1] == 4);
    n.Move(Direction::Down, 6, 4);
    assert(n.section == Navigation::kContinue && n.firstVisibleSection == 2);
    assert(n.Move(Direction::Select, 6, 4) == Activation::HomeCard);
    n.Move(Direction::Down,6,4);
    assert(n.section==Navigation::kNew && n.firstVisibleSection==3 && n.Move(Direction::Select,6,4)==Activation::Recording);
    static_assert(Navigation::kRecommendation==Navigation::kNew+1);
    static_assert(Navigation::kMovies==Navigation::kRecommendation+1&&Navigation::kSeries==Navigation::kMovies+1&&Navigation::kGenres==Navigation::kSeries+1);
    n.Move(Direction::Left, 6, 4);
    assert(n.sideFocused);
    n.Move(Direction::Up, 6, 4);
    assert(n.sideIndex == 0);
    // Visual sidebar order differs from semantic module IDs.
    for (int i=0;i<20;++i)
        n.Move(Direction::Down,6,4);

    assert(n.sideIndex==Navigation::kClassicMenuItem);

    n.Move(Direction::Up,6,4);
    assert(n.sideIndex==Navigation::kSearchItem);

    for(int i=0;i<20;++i)
        n.Move(Direction::Up,6,4);

    assert(n.sideIndex==0);

    // Videothek directly follows Aufnahmen.
    for(int i=0;i<4;++i)
        n.Move(Direction::Down,6,4);

    assert(n.sideIndex==Navigation::kVideosItem);

    auto videoNavigation=n;

    assert(videoNavigation.Move(Direction::Select,6,4)
           ==Activation::Module);

    assert(videoNavigation.sideIndex==Navigation::kVideosItem);
    assert(!videoNavigation.sideFocused);

    n.Move(Direction::Up,6,4);
    assert(n.sideIndex==Navigation::SidebarItemAt(3));

    n.Move(Direction::Down,6,4);
    assert(n.sideIndex==Navigation::kVideosItem);

    n.Move(Direction::Down,6,4);
    assert(n.sideIndex==Navigation::SidebarItemAt(5));

    // Every semantic module must appear exactly once.
    for(int i=0;i<Navigation::kSidebarItems;++i)
        assert(Navigation::SidebarPosition(
            Navigation::SidebarItemAt(i))==i);

    for(int i=0;i<20;++i)
        n.Move(Direction::Up,6,4);

    assert(n.sideIndex == 0);
    assert(n.Move(Direction::Select, 1, 4) == Activation::None);
    assert(n.section == 0 && !n.sideFocused);
    assert(n.Move(Direction::Back, 1, 4) == Activation::Close);

    Navigation posterRails;
    posterRails.Move(Direction::Down, 12, Navigation::kHomeVisibleCards);
    for(int i=0;i<7;++i)posterRails.Move(Direction::Right,12,Navigation::kHomeVisibleCards);
    assert(posterRails.card[1]==7 && posterRails.firstCard[1]==1);
    static_assert(HomeLayout::columns==7 && HomeLayout::rows==2);
    static_assert(HomeLayout::cardWidth==184 && HomeLayout::cardHeight==326);
    static_assert(HomeLayout::posterW*3==HomeLayout::posterH*2);
    static_assert(HomeLayout::titleHeight-HomeLayout::frameMargin>HomeLayout::headingFont);
    static_assert(HomeLayout::left<HomeLayout::sidebarWidth&&HomeLayout::iconLeft>HomeLayout::sidebarWidth);
    static_assert(HomeLayout::expandedLeft>HomeLayout::expandedSidebarWidth);
    for(bool expanded:{false,true}){
        for(int i=1;i<HomeLayout::visibleColumns(expanded);++i)
            assert(HomeLayout::cardX(i,expanded)-HomeLayout::cardX(i-1,expanded)-HomeLayout::cardWidth==(expanded?HomeLayout::expandedGap:HomeLayout::gap));
        assert(HomeLayout::cardX(HomeLayout::visibleColumns(expanded)-1,expanded)+HomeLayout::cardWidth+7<=HomeLayout::railRight-9);
    }
    posterRails.Move(Direction::Down,12,Navigation::kHomeVisibleCards);
    posterRails.Move(Direction::Down,12,Navigation::kHomeVisibleCards);
    assert(posterRails.section==Navigation::kContinue && posterRails.firstVisibleSection==2);
    posterRails.Move(Direction::Down,12,Navigation::kHomeVisibleCards);
    assert(posterRails.section==Navigation::kNew && posterRails.firstVisibleSection==3);
    posterRails.Move(Direction::Up,12,Navigation::kHomeVisibleCards);
    assert(posterRails.firstVisibleSection==3); // focus stays inside the viewport
    posterRails.Move(Direction::Up,12,Navigation::kHomeVisibleCards);
    assert(posterRails.firstVisibleSection==2);
    posterRails.Move(Direction::Up,12,Navigation::kHomeVisibleCards);
    assert(posterRails.firstVisibleSection==1);
    assert(posterRails.card[1]==7 && posterRails.firstCard[1]==1);
    static_assert(HomeLayout::videoY+HomeLayout::videoH<=HomeLayout::liveY+HomeLayout::liveH-32);
    static_assert(HomeLayout::videoW*9==HomeLayout::videoH*16);
    // Sidebar slot moves on one device must not restore fullscreen first.
    int firstDevice=0,secondDevice=0;
    assert(!RestoreBeforePreview<int>(nullptr,&firstDevice));
    assert(!RestoreBeforePreview(&firstDevice,&firstDevice));
    assert(RestoreBeforePreview(&firstDevice,&secondDevice));
    assert(RestoreBeforePreview<int>(&firstDevice,nullptr));
    // An odd OSD origin must not cause the output provider's chroma
    // alignment to reject the whole live preview.
    for(int x:{1209,1210})for(int y:{99,100})for(int w:{319,320})for(int h:{179,180}){
        const auto r=AlignPreviewRect(x,y,w,h);
        assert((r.x|r.y|r.w|r.h)%2==0);
        assert(r.x>=x&&r.y>=y&&r.x+r.w<=x+w&&r.y+r.h<=y+h);
        assert(r.w>=w-2&&r.h>=h-2);
    }
    assert(HomeLayout::firstRow(0,10)==0);
    assert(HomeLayout::firstRow(2,10)==1);
    assert(HomeLayout::firstRow(3,10)==2);
    assert(HomeLayout::firstRow(4,10)==3);
    assert(HomeLayout::firstRow(9,10)==8);
    assert(HomeLayout::firstRow(7,10,7)==7);
    assert(HomeLayout::firstRow(6,10,7)==6);
    assert(HomeLayout::firstRow(0,10,7)==0);
    assert(HomeLayout::headingY(2)==HomeLayout::viewportBottom);
    for(int from:{0,256}){
        const int to=256-from;
        assert(HomeLayout::scrollOffset(from,to,0)==from);
        assert(HomeLayout::scrollOffset(from,to,120)==128);
        assert(HomeLayout::scrollOffset(from,to,240)==to);
        assert(HomeLayout::scrollOffset(from,to,999)==to);
        int previous=from;
        for(int ms=1;ms<=240;++ms){
            int current=HomeLayout::scrollOffset(from,to,ms);
            assert(from<to?current>=previous:current<=previous);
            previous=current;
        }
    }
    Navigation all;
    all.weatherRail=true;
    for(int section=1;section<Navigation::kSections;++section){
        all.Move(Direction::Down,12,5);
        assert(all.section==section);
        assert(section>=all.firstVisibleSection&&section<all.firstVisibleSection+HomeLayout::rows);
    }
    assert(all.firstVisibleSection==Navigation::kSections-HomeLayout::rows);
    for(int section=Navigation::kSections-2;section>=1;--section){
        all.Move(Direction::Up,12,5);
        assert(all.section==section);
        assert(section>=all.firstVisibleSection&&section<all.firstVisibleSection+HomeLayout::rows);
    }
    assert(all.firstVisibleSection==1);
    Navigation weather;weather.weatherSidebar=true;weather.weatherRail=true;
    weather.Move(Direction::Up,7,7);
    weather.Move(Direction::Up,7,7);assert(weather.sideIndex==Navigation::kWeatherItem);
    assert(weather.Move(Direction::Select,7,7)==Activation::Module);
    weather.sideFocused=true;weather.sideIndex=0;
    weather.Move(Direction::Up,7,7,false);assert(weather.sideIndex==0);
    Navigation localVideo;localVideo.section=Navigation::kVideoNew;
    assert(localVideo.Move(Direction::Select,2,7)==Activation::HomeCard);
    localVideo.Move(Direction::Down,2,7);assert(localVideo.section==Navigation::kMusicAlbums);
    Navigation without;without.section=Navigation::kPhotos;
    without.Move(Direction::Down,5,7);assert(without.section==Navigation::kPhotos);
    assert(HomeLayout::remainingMinutes(100,5500,2800)==45);
    assert(HomeLayout::remainingMinutes(100,5500,5500)==-1);
    assert(HomeLayout::remainingMinutes(100,5500,99)==-1);
    assert(HomeLayout::progressPercent(100,5500,2800)==50);
    assert(HomeLayout::progressPercent(100,5500,5500)==100);
    assert(HomeLayout::progressPercent(100,5500,99)==0);
    assert(HomeLayout::progressPercent(0,0,99)==0);

    for(bool expanded:{false,true}){
        assert(HomeLayout::heroX(expanded)-HomeLayout::cardX(0,expanded)-HomeLayout::heroGap==HomeLayout::neighborW(expanded));
        assert(HomeLayout::heroRight-HomeLayout::nextX(expanded)==HomeLayout::neighborW(expanded));
        assert(HomeLayout::videoX(expanded)+HomeLayout::videoW<HomeLayout::nextX(expanded));
    }
    Navigation hero;
    assert(hero.card[0]==0&&hero.firstVisibleSection==0);
    hero.Move(Direction::Left,123,6);assert(hero.card[0]==122&&!hero.sideFocused);
    hero.Move(Direction::Right,123,6);assert(hero.card[0]==0);
    for(int i=0;i<250;++i)hero.Move(Direction::Right,123,6);
    assert(hero.card[0]==4&&!hero.sideFocused&&hero.firstCard[0]==0);
    for(int i=0;i<250;++i)hero.Move(Direction::Left,123,6);
    assert(hero.card[0]==0&&!hero.sideFocused);
    hero.Move(Direction::Right,0,6);assert(hero.card[0]==0);
    hero.Move(Direction::Left,1,6);assert(hero.card[0]==0);
    hero.Move(Direction::Right,123,6);
    hero.Move(Direction::Down,12,6);hero.Move(Direction::Up,123,6);
    assert(hero.card[0]==1);
    assert(hero.Move(Direction::Select,123,6)==Activation::Hero);
    hero.Move(Direction::Up,123,6);assert(hero.sideFocused);
    hero.Move(Direction::Right,123,6);assert(!hero.sideFocused&&hero.card[0]==1);
    assert(HomeLayout::channelIndex(0,-1,123)==122);
    assert(HomeLayout::channelIndex(122,1,123)==0);
    Navigation sidebar;sidebar.Move(Direction::Down,12,7);
    sidebar.Move(Direction::Left,12,7);assert(sidebar.IconSidebar());
    const auto selection=sidebar.card,scroll=sidebar.firstCard;const int row=sidebar.firstVisibleSection;
    sidebar.Move(Direction::Left,12,7);assert(sidebar.ExpandedSidebar());
    sidebar.Move(Direction::Down,12,7);assert(sidebar.sideIndex==1);
    sidebar.Move(Direction::Right,12,7);assert(sidebar.IconSidebar());
    sidebar.Move(Direction::Right,12,7);assert(!sidebar.sideFocused&&sidebar.card==selection&&sidebar.firstCard==scroll&&sidebar.firstVisibleSection==row);
    assert(HomeLayout::cardX(6,false,true)+HomeLayout::cardWidth+7<=HomeLayout::railRight-9);
    Navigation direct;
    direct.card[0]=0;
    direct.Move(Direction::Up, 3, 6);
    direct.Move(Direction::Down, 1, 4);
    direct.Move(Direction::Down, 1, 4);
    direct.Move(Direction::Down, 1, 4);
    assert(direct.sideIndex == 3);
    assert(direct.Move(Direction::Select, 6, 4) == Activation::Module);
    assert(direct.sideIndex == 3); // recordings native VDR menu
    assert(!direct.sideFocused);
    assert(direct.section == 0); // Suite Home stays unchanged

    static_assert(Navigation::kMusicItem!=Navigation::kPicturesItem&&Navigation::kMusicItem+1==Navigation::kSearchItem);
    static_assert(98+(Navigation::kSidebarItems-1)*Navigation::kSidebarStep+48<=816);
    static_assert(112+(Navigation::kSidebarItems-1)*Navigation::kSidebarStep+48<=850);
    // Every non-Home icon calls its own native menu/plug-in adapter,
    // not another location of the Home carousel.
    for (int index = 1; index < Navigation::kSidebarItems; ++index) {
        Navigation menu;
        menu.card[0]=0;
        menu.Move(Direction::Up, 3, 6);
        for (int j = 0; j < index; ++j)
            menu.Move(Direction::Down, 1, 4);
        assert(menu.sideIndex ==
               Navigation::SidebarItemAt(index));
        assert(menu.Move(Direction::Select, 1, 4) == Activation::Module);
    }
    suiteosd::HomeLru<int,std::string> weighted;
    weighted.emplace(1,std::string("abc"));weighted.emplace(2,std::string("defgh"));
    const auto weight=[](const std::string &v){return v.size();};
    assert(weighted.totalWeight(weight)==8);
    weighted.find(1);weighted.evictOldest();assert(weighted.totalWeight(weight)==3);
    weighted.clear();assert(weighted.totalWeight(weight)==0);
    return 0;
}
