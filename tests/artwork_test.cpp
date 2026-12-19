#include "../home_cache.h"
#include <future>
#include "../artwork_decode.h"
#include "../genre_home_artwork.h"
#include "../cinematic_home.h"
#include "../weather_artwork.h"
#include "../home_layout.h"
#include "../screenshot.h"

#include <cassert>
#include <cstdio>
#include <cstdint>
#include <jpeglib.h>
#include <png.h>
#include <webp/encode.h>
#include <string>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <set>

// Independent scalar raster reference for the approved quiet Home design.
// Cached and optimized output must match for all frame styles and sidebar layouts.
namespace raster_reference {
using suiteosd::Artwork;
inline uint32_t CinemaMix(uint32_t a,uint32_t b,double t) {
    t=std::clamp(t,0.0,1.0);
    uint32_t c=0xFF000000u;
    for(unsigned s:{0u,8u,16u})
        c|=uint32_t(((a>>s)&255u)*(1-t)+((b>>s)&255u)*t+.5)<<s;
    return c;
}
inline double CinemaGaussian(double d,double sigma) {
    const double v=d/sigma;
    return std::exp(-.5*v*v);
}
inline double CinemaRoundDistance(double x,double y,double w,double h,double r) {
    r=std::clamp(r,0.0,std::min(w,h)*.5);
    const double dx=std::abs(x-w*.5)-w*.5+r;
    const double dy=std::abs(y-h*.5)-h*.5+r;
    return std::hypot(std::max(dx,0.0),std::max(dy,0.0))+std::min(std::max(dx,dy),0.0)-r;
}
inline Artwork CinematicBackground(int w,int h,int sideRight) {
    if(w<=0||h<=0)return {};
    Artwork out{w,h,std::vector<uint32_t>(size_t(w)*h)};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        const double u=(x+.5)*1600/w,v=(y+.5)*900/h;
        uint32_t c=v<71?0xFF020617u:u<sideRight?suiteosd::webSurface:suiteosd::webBackground;
        // Original play-mark, rasterized with the same antialiased edges.
        const double lx=u-46,ly=v-16;
        const double stem=CinemaRoundDistance(lx,ly,10,39,5);
        const double arrow=std::min(
            std::hypot(std::max(0.0,std::abs(lx-20)-8),ly-(9+.48*(lx-12))),
            std::hypot(std::max(0.0,std::abs(lx-20)-8),ly-(30-.48*(lx-12))));
        const double mark=std::max(std::clamp(.5-stem,0.0,1.0),std::clamp(4.5-arrow,0.0,1.0));
        c=CinemaMix(c,suiteosd::webProgress,mark);
        out.argb[size_t(y)*w+x]=c;
    }
    return out;
}
using suiteosd::CinemaStyle;
using suiteosd::CinemaPatch;
// Frame shadow and halo are continuous signed-distance fields, rather
// than concentric opaque rectangles. The output is cached by geometry.
inline CinemaPatch CinematicFrame(const Artwork &bg,int x,int y,int w,int h,
                                 double radius,CinemaStyle style,double scale,int marginLogical=9) {
    if(!bg.valid()||w<=0||h<=0)return {};
    const bool focus=style==CinemaStyle::Focus;
    const bool sidebar=style==CinemaStyle::Sidebar;
    const bool pill=style==CinemaStyle::Pill;
    const int margin=std::max(2,int(std::ceil(marginLogical*scale)));
    CinemaPatch out;
    out.x=std::max(0,x-margin);out.y=std::max(0,y-margin);
    const int pw=std::min(bg.width,x+w+margin)-out.x;
    const int ph=std::min(bg.height,y+h+margin)-out.y;
    if(pw<=0||ph<=0)return {};
    out.image={pw,ph,std::vector<uint32_t>(size_t(pw)*ph)};
    const double border=(focus?2.0:sidebar?1.5:0.65)*scale;
    for(int j=0;j<ph;++j)for(int i=0;i<pw;++i) {
        const int gx=out.x+i,gy=out.y+j;
        const double lx=gx+.5-x,ly=gy+.5-y;
        const double d=CinemaRoundDistance(lx,ly,w,h,radius);
        const double sh=CinemaRoundDistance(lx,ly-3*scale,w,h,radius);
        uint32_t c=bg.argb[size_t(gy)*bg.width+gx];
        // Fade to the exact background at the patch boundary. Adjacent
        // opaque patches therefore never leave a hard rectangular edge.
        const double edge=std::clamp(double(std::min({i,j,pw-1-i,ph-1-j}))/std::max(1.0,2.5*scale),0.0,1.0);
        c=CinemaMix(c,0xFF00040Bu,edge*.25*CinemaGaussian(std::max(0.0,sh),3.6*scale));
        const uint32_t rim=focus||sidebar?suiteosd::webFocus:0xFF242E40u;
        const uint32_t inside=sidebar?suiteosd::webCardAlt:pill?suiteosd::webCardAlt:
            style==CinemaStyle::Panel?suiteosd::webSurface:suiteosd::webCard;
        c=CinemaMix(c,rim,std::clamp(.5-d,0.0,1.0));
        c=CinemaMix(c,inside,std::clamp(.5-d-border,0.0,1.0));
        out.image.argb[size_t(j)*pw+i]=c;
    }
    return out;
}

}
int main()
{
    for(int r:{6,10,19}){
        auto a=suiteosd::SmoothCorner(r,suiteosd::webFocus,suiteosd::webBackground,0);
        auto b=suiteosd::SmoothCorner(r,suiteosd::webFocus,suiteosd::webBackground,3);
        bool intermediate=false;
        for(int y=0;y<r;++y)for(int x=0;x<r;++x){
            const auto pixel=a.argb[size_t(y)*r+x];
            assert(pixel==b.argb[size_t(r-1-y)*r+r-1-x]);
            if(pixel!=suiteosd::webFocus&&pixel!=suiteosd::webBackground)intermediate=true;
        }
        assert(intermediate);
    }
    static_assert(suiteosd::tvBackground==suiteosd::webBackground&&suiteosd::tvCard==suiteosd::webCard);

    // Repeated native rail redraws must not keep the first visible card at
    // the back of a LIFO queue or allow lookahead to evict visible work.
    {
        struct Work {std::string key;bool visible=false;int generation=0;};
        std::deque<Work> pending;
        auto queue=[&](const char *key,bool visible,int generation=1){
            suiteosd::QueueNativeHomeWork(pending,Work{key,false,generation},visible,4);
        };
        queue("prefetch",false);
        queue("now-1",true);queue("now-2",true);queue("next-1",true);
        for(int i=0;i<20;++i){queue("now-1",true);queue("now-2",true);queue("next-1",true);}
        assert(pending[0].key=="now-1"&&pending[1].key=="now-2"&&
            pending[2].key=="next-1"&&pending[3].key=="prefetch");
        queue("prefetch",true,2);
        assert(pending.back().key=="prefetch"&&pending.back().visible&&pending.back().generation==1);
        queue("background",false);
        assert(pending.size()==4&&pending.back().key=="prefetch");
        queue("now-3",true);
        assert(pending.size()==4&&pending.front().key=="now-1"&&pending.back().key=="now-3");
        pending.pop_front();queue("background",false);
        assert(pending.back().key=="background"&&!pending.back().visible);
        queue("now-4",true);
        assert(pending.size()==4&&pending.back().key=="now-4"&&pending.back().visible);
        // Rapid viewport changes demote obsolete visible work without
        // throwing away already queued work or reversing current FIFO.
        suiteosd::RefreshNativeHomeVisibility(pending,
            [](const Work &w){return w.key!="next-1";},
            [](const Work &w){return w.key=="now-4";});
        assert(pending.front().visible&&pending.front().key=="next-1");
        assert(pending[1].visible&&pending[1].key=="now-4");
        assert(!pending[2].visible&&!pending[3].visible);
        queue("new-visible",true);
        assert(pending[2].visible&&pending[2].key=="new-visible"&&!pending.back().visible);
    }
    // Close discards obsolete synchronous scraper requests, not logo
    // preparation. Opening still permits native programme/focus reads.
    {
        struct Work {std::string key;bool visible;bool logoOnly;};
        std::deque<Work> pending{{"epg",true,false},{"logo-a",true,true},
            {"focus",false,false},{"landscape",true,false},{"logo-b",false,true}};
        suiteosd::CloseNativeHomeWork(pending);
        assert(pending.size()==2&&pending[0].key=="logo-a"&&pending[1].key=="logo-b");
        assert(!pending[0].visible&&!pending[1].visible);
        suiteosd::CloseNativeHomeWork(pending);
        assert(pending.size()==2);
        assert(!suiteosd::NativeHomeWorkAllowed(false,false));
        assert(suiteosd::NativeHomeWorkAllowed(false,true));
        assert(suiteosd::NativeHomeWorkAllowed(true,false));
        assert(suiteosd::NativeHomeWorkAllowed(true,true));
    }
    // Closed-menu priming takes at most one bounded group of copied logo
    // requests per idle dispatch. No event/focus work enters that worker.
    {
        struct Work {std::string key;bool visible;bool logoOnly;unsigned long generation;};
        std::deque<Work> pending;
        for(unsigned i=0;i<15;++i)
            suiteosd::QueueNativeHomeWork(pending,Work{"logo-"+std::to_string(i),false,true,7},false,64);
        auto first=suiteosd::TakeClosedNativeLogoBatch(pending);
        assert(first.size()==15&&pending.empty());
        for(unsigned i=0;i<first.size();++i)
            assert(first[i].key=="logo-"+std::to_string(i)&&first[i].generation==7);
        for(unsigned i=0;i<20;++i)
            pending.push_back({"logo-"+std::to_string(i),false,true,8});
        pending.push_back({"epg",true,false,8});
        pending.push_back({"logo-last",false,true,8});
        auto bounded=suiteosd::TakeClosedNativeLogoBatch(pending);
        assert(bounded.size()==suiteosd::kClosedNativeLogoBatch&&bounded.back().key=="logo-15");
        auto remainder=suiteosd::TakeClosedNativeLogoBatch(pending);
        assert(remainder.size()==4&&remainder.front().key=="logo-16");
        assert(pending.size()==2&&pending.front().key=="epg");
        assert(suiteosd::TakeClosedNativeLogoBatch(pending).empty());
        suiteosd::CloseNativeHomeWork(pending);
        auto last=suiteosd::TakeClosedNativeLogoBatch(pending);
        assert(last.size()==1&&last.front().key=="logo-last"&&pending.empty());
        assert(suiteosd::TakeClosedNativeLogoBatch(pending).empty());
    }
    assert(suiteosd::RetryNativeMusicPoster(false,"Musikbibliothek beschäftigt",0));
    assert(suiteosd::RetryNativeMusicPoster(false,"MP3-Artwork abgebrochen",0));
    assert(!suiteosd::RetryNativeMusicPoster(false,"Musikbibliothek beschäftigt",1));
    assert(!suiteosd::RetryNativeMusicPoster(false,"MP3-Titel ohne Cover",0));
    assert(!suiteosd::RetryNativeMusicPoster(false,"MP3-Cover konnte nicht dekodiert werden",0));
    assert(!suiteosd::RetryNativeMusicPoster(true,"Musikbibliothek beschäftigt",0));
    // The production history merge must retain pixels on a transient refresh
    // without treating the failure as success or crossing a scope generation.
    {
        struct Status {bool ok;long http;std::string message;};
        struct Pixels {int token;bool valid()const{return token!=0;}};
        struct Poster {Pixels poster;unsigned long generation,revision;unsigned retries;Status artStatus;};
        Poster old{{42},7,1,0,{true,200,""}};
        Poster failure{{0},7,2,0,{false,502,""}};
        assert(suiteosd::RetainMusicHistoryPoster(old,failure));
        assert(old.poster.token==42&&old.revision==2&&!old.artStatus.ok&&old.retries==0);
        assert(suiteosd::RetryHomePoster(old.artStatus.ok,old.artStatus.http,old.artStatus.message,old.retries));
        failure.retries=1;
        assert(suiteosd::RetainMusicHistoryPoster(old,failure));
        assert(old.poster.token==42&&old.retries==1);
        assert(!suiteosd::RetryHomePoster(old.artStatus.ok,old.artStatus.http,old.artStatus.message,old.retries));
        for(long code:{401L,403L,404L,500L}){
            failure.artStatus={false,code,""};
            assert(!suiteosd::RetainMusicHistoryPoster(old,failure));
        }
        failure.artStatus={false,502,""};failure.generation=8;
        assert(!suiteosd::RetainMusicHistoryPoster(old,failure));
        failure.generation=7;failure.artStatus={true,200,""};
        assert(!suiteosd::RetainMusicHistoryPoster(old,failure));
    }
    static_assert(suiteosd::AnimateHomeRowsForKey(false,false));
    static_assert(!suiteosd::AnimateHomeRowsForKey(true,false));
    static_assert(!suiteosd::AnimateHomeRowsForKey(false,true));
    static_assert(!suiteosd::AnimateHomeRowsForKey(true,true));
    static_assert(suiteosd::AllowHomePosterLookahead(false,0));
    static_assert(!suiteosd::AllowHomePosterLookahead(true,0));
    static_assert(!suiteosd::AllowHomePosterLookahead(false,1));
    // A visible recommendation promotes its offscreen Genre prerequisite.
    // Foreground work never preempts foreground work or waits behind lookahead.
    assert(suiteosd::HomeRailReadPriority(9,3,3,4,4)==1);
    assert(suiteosd::HomeRailReadPriority(9,3,3,4,5)==2);
    assert(suiteosd::HomeRailReadPriority(9,3,3,4,8)==3);
    assert(suiteosd::HomeRailReadPriority(-1,3,3,4)==0);
    static_assert(suiteosd::PreemptHomeRailRead(3,0));
    static_assert(suiteosd::PreemptHomeRailRead(3,1));
    static_assert(suiteosd::PreemptHomeRailRead(3,2));
    static_assert(!suiteosd::PreemptHomeRailRead(3,3));
    static_assert(!suiteosd::PreemptHomeRailRead(2,1));
    static_assert(!suiteosd::PreemptHomeRailRead(0,1));
    // A changed offscreen item must not repaint the visible native rail.
    const std::vector<int> oldRange{1,2,3,4,5},offscreenChanged{1,2,3,8,5};
    const auto same=[](int a,int b){return a==b;};
    assert(suiteosd::SameHomeVisibleRange(oldRange,offscreenChanged,0,3,same));
    assert(!suiteosd::SameHomeVisibleRange(oldRange,offscreenChanged,1,3,same));
    assert(!suiteosd::SameHomeVisibleRange(oldRange,std::vector<int>{1,2},0,3,same));
    assert(suiteosd::SameHomeVisibleRange(oldRange,std::vector<int>{1,2,3,4,5,6},0,5,same));
    using suiteosd::HomeLayout;
    static_assert(suiteosd::HomeFallbackNeedsRefresh(true,false));
    static_assert(!suiteosd::HomeFallbackNeedsRefresh(true,true));
    static_assert(!suiteosd::HomeFallbackNeedsRefresh(false,false));
    static_assert(!suiteosd::HomeLogoAccept(true,true,false));
    static_assert(suiteosd::HomeLogoAccept(true,false,true));
    static_assert(suiteosd::HomeLogoAccept(false,false,true));
    static_assert(suiteosd::CinematicFrameBudget(1280,720)==16U*1024U*1024U);
    static_assert(suiteosd::CinematicFrameBudget(1920,1080)==16U*1024U*1024U);
    static_assert(suiteosd::CinematicFrameBudget(3840,2160)==32U*1024U*1024U);
    // The full opaque patch, not merely the card rectangle, must leave
    // the Home heading unobscured at TV output resolutions.
    for(int width:{1280,1920,3840}){
        const int height=width*9/16;
        const auto home=suiteosd::CinematicBackground(width,height,HomeLayout::sidebarWidth);
        for(int row=0;row<HomeLayout::rows;++row){
            const int heading=HomeLayout::headingY(row), cardTop=heading+HomeLayout::titleHeight;
            const auto frame=suiteosd::CinematicFrame(home,HomeLayout::left*width/1600,cardTop*height/900,
                HomeLayout::cardWidth*width/1600,HomeLayout::cardHeight*height/900,HomeLayout::radius*width/1600,
                suiteosd::CinemaStyle::Focus,double(width)/1600,HomeLayout::frameMargin);
            assert(frame.y>= (heading+HomeLayout::headingFont)*height/900);
            assert(frame.y+frame.image.height<=HomeLayout::headingY(row+1)*height/900+1);
        }
    }
    const auto normalBg=suiteosd::CinematicBackground(800,450,112);
    const auto expandedBg=suiteosd::CinematicBackground(800,450,272,&normalBg,112);
    assert(expandedBg.argb==raster_reference::CinematicBackground(800,450,272).argb);
    assert(suiteosd::CinematicBackground(800,450,112,&expandedBg,272).argb==normalBg.argb);
    for(int side:{112,272}){
        const auto old=raster_reference::CinematicBackground(800,450,side);
        const auto now=suiteosd::CinematicBackground(800,450,side);
        assert(old.argb==now.argb);
        for(auto style:{suiteosd::CinemaStyle::Poster,suiteosd::CinemaStyle::Focus,
                        suiteosd::CinemaStyle::Panel,suiteosd::CinemaStyle::Sidebar,suiteosd::CinemaStyle::Pill}){
            for(double scale:{.5,1.2,2.4}){
                const auto a=raster_reference::CinematicFrame(old,37,48,300,170,16*scale,style,scale);
                const auto b=suiteosd::CinematicFrame(now,37,48,300,170,16*scale,style,scale);
                assert(a.x==b.x&&a.y==b.y&&a.image.argb==b.image.argb);
            }
        }
    }
    const auto bg=suiteosd::CinematicBackground(800,450,272);
    assert(bg.valid()&&bg.argb[0]==0xFF020617u&&bg.argb[400]==0xFF020617u);
    assert(bg.argb[100*800+200]==suiteosd::webBackground);
    assert(bg.argb[350*800+40]==suiteosd::webSurface); // no sidebar ribbon
    for(auto px:bg.argb)assert((px>>24)==255);
    const int cx=HomeLayout::cardX(0,true)/2,cy=(HomeLayout::top+HomeLayout::titleHeight)/2;
    auto normal=suiteosd::CinematicFrame(bg,cx,cy,66,99,8,suiteosd::CinemaStyle::Poster,.5);
    auto focused=suiteosd::CinematicFrame(bg,cx,cy,66,99,8,suiteosd::CinemaStyle::Focus,.5);
    assert(normal.x==focused.x&&normal.y==focused.y);
    assert(normal.image.width==focused.image.width&&normal.image.height==focused.image.height);
    assert(normal.image.argb!=focused.image.argb);
    const auto sample=focused.image.argb[size_t(cy+20-focused.y)*focused.image.width+cx-focused.x];
    assert((sample&255u)>200u);
    // A selected card has no additional light outside its edge.
    assert(focused.image.argb[size_t(cy+20-focused.y)*focused.image.width+cx-focused.x-2]==
           normal.image.argb[size_t(cy+20-normal.y)*normal.image.width+cx-normal.x-2]);
    suiteosd::Artwork fixture{64,97,std::vector<uint32_t>(64*97,0xFFFF0000u)};
    suiteosd::CinematicArtwork(focused,fixture,cx+1,cy+1,cx,cy,66,99,8,2);
    assert(focused.image.argb[size_t(cy+30-focused.y)*focused.image.width+cx+30-focused.x]==0xFFFF0000u);
    for(auto px:focused.image.argb)assert((px>>24)==255);
    const auto musicGlyph=suiteosd::CinematicSidebarGlyph(10,30);
    const auto searchGlyph=suiteosd::CinematicSidebarGlyph(11,30);
    const auto settingsGlyph=suiteosd::CinematicSidebarGlyph(9,30);
    const auto recordingsGlyph=suiteosd::CinematicSidebarGlyph(3,30);
    const auto menuGlyph=suiteosd::CinematicSidebarGlyph(12,30);
    assert(settingsGlyph.argb!=recordingsGlyph.argb&&menuGlyph.argb!=searchGlyph.argb);
    // Search lens at upper left, diagonal handle near bottom right.
    const auto search24=suiteosd::CinematicSidebarGlyph(11,24);
    assert((search24.argb[2*24+9]>>24)>0);
    assert((search24.argb[20*24+20]>>24)>0);
    assert(musicGlyph.valid()&&searchGlyph.valid()&&musicGlyph.argb!=searchGlyph.argb);
    const auto glyph=suiteosd::CinematicSidebarGlyph(0,30);
    assert(glyph.valid()&&std::any_of(glyph.argb.begin(),glyph.argb.end(),[](uint32_t p){return (p>>24)>0&&(p>>24)<255;}));
    const auto glyphPatch=suiteosd::CinematicGlyphPatch(bg,nullptr,20,60,30,0);
    assert(glyphPatch.image.valid());
    for(auto px:glyphPatch.image.argb)assert((px>>24)==255);
    const std::string pngPath = "suiteosd-artwork-test.png";
    const std::string jpegPath = "suiteosd-artwork-test.jpg";
    const std::string invalidPath = "suiteosd-artwork-broken.png";
    const unsigned char rgba[16] = {
        255,0,0,255, 0,255,0,255,
        0,0,255,255, 255,255,255,128
    };
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = 2;
    image.height = 2;
    image.format = PNG_FORMAT_RGBA;
    assert(png_image_write_to_file(&image, pngPath.c_str(), 0, rgba, 0, nullptr));
    auto png = suiteosd::LoadArtwork(pngPath, 2, 2);
    auto readBytes=[](const std::string &path){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    auto pngBytes=suiteosd::LoadArtworkBytes(readBytes(pngPath),2,2);
    assert(pngBytes.valid()&&pngBytes.argb==png.argb);
    assert(suiteosd::LoadArtworkBytes(readBytes(pngPath),1,1).width==1);
    // Match the native owner's 512px PNG, not just a 2px fixture. The
    // production memory decoder must also work without loader modules.
    png_image cover{};cover.version=PNG_IMAGE_VERSION;
    cover.width=512;cover.height=512;cover.format=PNG_FORMAT_RGBA;
    std::vector<unsigned char> coverPixels(512u*512u*4u);
    for(size_t i=0;i<coverPixels.size();i+=4){
        coverPixels[i]=static_cast<unsigned char>(i/4%251);
        coverPixels[i+1]=static_cast<unsigned char>(i/2048%253);
        coverPixels[i+2]=73;coverPixels[i+3]=255;
    }
    png_alloc_size_t coverBytes=0;
    assert(png_image_write_to_memory(&cover,nullptr,&coverBytes,0,coverPixels.data(),0,nullptr));
    std::string nativeCover(coverBytes,'\0');
    assert(png_image_write_to_memory(&cover,nativeCover.data(),&coverBytes,0,coverPixels.data(),0,nullptr));
    nativeCover.resize(coverBytes);
    auto nativeDecoded=suiteosd::LoadArtworkBytes(nativeCover,218,218);
    assert(nativeDecoded.valid()&&nativeDecoded.width==218&&nativeDecoded.height==218);
    assert(nativeDecoded.argb.front()==0xFF000049u);
    assert(!suiteosd::LoadArtworkBytes(nativeCover.substr(0,nativeCover.size()/2),218,218).valid());
    std::printf("Native 512px PNG memory decode PASS\n");
    assert(!suiteosd::LoadArtworkBytes("invalid image bytes",2,2).valid());
    uint8_t *webp=nullptr;
    const size_t webpSize=WebPEncodeLosslessRGBA(rgba,2,2,8,&webp);
    assert(webpSize>0&&webp);
    const std::string webpBytes(reinterpret_cast<const char*>(webp),webpSize);
    WebPFree(webp);
    auto decodedWebp=suiteosd::LoadArtworkBytes(webpBytes,2,2);
    assert(decodedWebp.valid()&&decodedWebp.argb==png.argb);
    assert(suiteosd::LoadArtworkBytes(webpBytes,1,1).valid());
    assert(png.valid() && png.width == 2 && png.height == 2);
    assert(png.argb[0] == 0xFFFF0000u);
    assert(png.argb[3] == 0x80FFFFFFu);
    auto opaque = png;
    suiteosd::OpaqueArtwork(opaque, 0xFF102030u);
    assert(opaque.argb[0] == 0xFFFF0000u);
    assert(opaque.argb[3] == 0xFF889098u);
    suiteosd::Artwork transparent{1, 1, {0x00010203u}};
    suiteosd::OpaqueArtwork(transparent, 0xFF102030u);
    assert(transparent.argb[0] == 0xFF102030u);
    suiteosd::Artwork large{1,1,{0xFFFFFFFFu}};
    suiteosd::ExpandArtwork(large,4,4);
    assert(large.valid() && large.width==4 && large.height==4 && large.argb[5]==0xFFFFFFFFu);
    suiteosd::FadeArtwork(large,0xFF090B0Fu);
    assert(large.argb[0]==0xFF090B0Fu && large.argb[3]==0xFFFFFFFFu && large.argb[15]==0xFF090B0Fu);
    suiteosd::Artwork wide{6,2,std::vector<uint32_t>(12,0xFFFF0000u)};
    wide.argb[2]=wide.argb[3]=0xFF00FF00u;
    auto poster=suiteosd::CoverHomePoster(wide,4,6,1);
    assert(poster.valid()&&poster.width==4&&poster.height==6);
    assert(poster.argb.front()==0xFF091B30u&&poster.argb.back()==0xFF091B30u);
    assert(poster.argb[2]==0xFF00FF00u); // center crop, not stretched wide source
    assert(poster.argb[5*4+2]==0xFF091B30u); // opaque text gradient
    assert(!suiteosd::CoverHomePoster({},4,6,1).valid());
    // Distinct poster and logo pixels, light matte and lower-left placement.
    suiteosd::Artwork epgPoster{134,202,std::vector<uint32_t>(134*202,0xFF205080u)};
    suiteosd::Artwork logo{49,30,std::vector<uint32_t>(49*30,0)};
    logo.argb[15*49+24]=0xFFED3010u;
    suiteosd::CinematicLogo(epgPoster,logo,8);
    assert(epgPoster.argb[175*134+36]==0xFFED3010u);
    assert(epgPoster.argb[175*134+20]==0xFFF4F6F8u);
    assert(epgPoster.argb[175*134+100]==0xFF205080u);
    assert(epgPoster.argb[10*134+110]==0xFF205080u); // no duplicate top-right logo
    suiteosd::Artwork logoOnly{134,202,std::vector<uint32_t>(134*202,0xFF061626u)};
    suiteosd::Artwork largeLogo{88,50,std::vector<uint32_t>(88*50,0xFFED3010u)};
    suiteosd::CinematicLogo(logoOnly,largeLogo,8,true);
    assert(logoOnly.argb[101*134+67]==0xFFED3010u);
    assert(logoOnly.argb[101*134+10]==0xFF061626u);
    auto smaller = suiteosd::LoadArtwork(pngPath, 1, 1);
    assert(smaller.valid() && smaller.width == 1 && smaller.height == 1);

    FILE *f = fopen(jpegPath.c_str(), "wb");
    assert(f);
    jpeg_compress_struct cinfo{};
    jpeg_error_mgr err{};
    cinfo.err = jpeg_std_error(&err);
    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, f);
    cinfo.image_width = 2;
    cinfo.image_height = 2;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, 95, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    unsigned char pixels[12] = {
        255,0,0, 255,0,0,
        255,0,0, 255,0,0
    };
    while (cinfo.next_scanline < cinfo.image_height) {
        JSAMPROW row = pixels + size_t(cinfo.next_scanline) * 6;
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    fclose(f);

    auto jpeg = suiteosd::LoadArtwork(jpegPath, 2, 2);
    auto jpegBytes=suiteosd::LoadArtworkBytes(readBytes(jpegPath),2,2);
    assert(jpegBytes.valid()&&jpegBytes.width==2&&jpegBytes.height==2);
    assert((jpegBytes.argb[0]>>24)==255);
    assert(jpegBytes.argb==jpeg.argb);
    const auto jpegPayload=readBytes(jpegPath);
    assert(suiteosd::LoadArtworkBytes(jpegPayload,1,1).valid());
    assert(!suiteosd::LoadArtworkBytes(jpegPayload.substr(0,jpegPayload.size()-2),2,2).valid());
    assert(!suiteosd::LoadArtworkBytes(jpegPayload.substr(0,20),2,2).valid());
    // Concurrent memory reads use independent native decoder state.
    std::vector<std::future<bool>> jpegJobs;
    for(int i=0;i<4;++i) jpegJobs.push_back(std::async(std::launch::async,[&]{
        return suiteosd::LoadArtworkBytes(jpegPayload,2,2).argb==jpeg.argb;
    }));
    for(auto &job:jpegJobs) assert(job.get());
    assert(jpeg.valid() && jpeg.width == 2 && jpeg.height == 2);
    assert((jpeg.argb[0] & 0xFF000000u) == 0xFF000000u);
    assert(!suiteosd::LoadArtwork("/nonexistent/suiteosd-artwork.jpg", 3, 3).valid());
    assert(!suiteosd::LoadArtwork(pngPath, 2000, 2000).valid());

    f = fopen(invalidPath.c_str(), "wb");
    assert(f);
    const unsigned char malformedJpeg[] = {0xff, 0xd8, 0x00, 0x00};
    fwrite(malformedJpeg, 1, sizeof(malformedJpeg), f);
    fclose(f);
    assert(!suiteosd::LoadArtwork(invalidPath, 10, 10).valid());

    // The exact Web sprite cells and canonical genre IDs.
    assert(suiteosd::GenreHomeMotif("science-fiction").slug=="scifi");
    assert(suiteosd::GenreHomeMotif("comedy").slug=="comedy");
    assert(suiteosd::GenreHomeMotif("unknown-fantasy","Fantasy").slug=="fantasy");
    assert(suiteosd::GenreHomeMotif("crime").slug=="crime");
    assert(suiteosd::GenreHomeMotif("unknown","unknown").slug=="unclassified");
    assert(suiteosd::MusicGenreHomeMotif("Dance Hall").slug=="dancehall");
    assert(suiteosd::MusicGenreHomeMotif("Ska").slug=="ska");
    assert(suiteosd::MusicGenreHomeMotif("Reggae").slug=="reggae");
    assert(suiteosd::MusicGenreHomeMotif("unknown").slug=="generic");
    assert(suiteosd::MusicGenreHomeMotif("Ska").music);
    suiteosd::Artwork sprite{6,4,std::vector<uint32_t>(24)};
    for(int y=0;y<4;++y)for(int x=0;x<6;++x)sprite.argb[y*6+x]=0xff000000u+uint32_t((y/2)*3+x/2+1);
    for(int i=0;i<6;++i){
        auto cell=suiteosd::GenreSpriteCell(sprite,i);
        assert(cell.width==2&&cell.height==2);
        for(auto px:cell.argb)assert(px==0xff000000u+uint32_t(i+1));
    }
    assert(!suiteosd::GenreSpriteCell(sprite,6).valid());
    const auto fallback=suiteosd::ReadGenreHomeArtwork(suiteosd::GenreHomeMotif("crime"),12,18,{});
    assert(!fallback.valid());
    // CI stages the actual immutable Core vector assets in the installed
    // brand-directory layout. Check real librsvg output, not synthetic fixtures.
    if(const char *root=std::getenv("SUITEOSD_GENRE_ARTWORK_ROOT")){
        std::set<std::vector<uint32_t>> filmPixels,musicPixels;
        auto check=[&](const suiteosd::GenreHomeAsset &asset,int w,int h,auto &pixels){
            const std::string path=std::string(root)+"/vdr-suite-brand/"+
                (asset.music?"music-genre-":"recording-genre-")+asset.slug+".svg";
            const auto xml=readBytes(path);
            assert(xml.find("<svg")!=std::string::npos);
            assert(xml.find("<image")==std::string::npos&&xml.find("data:image")==std::string::npos);
            auto decoded=suiteosd::LoadArtwork(path,w,h);
            assert(decoded.valid()&&decoded.width==w&&decoded.height==h);
            auto projected=suiteosd::ReadGenreHomeArtwork(asset,w,h,{root});
            assert(projected.valid()&&projected.width==w&&projected.height==h);
            suiteosd::OpaqueArtwork(decoded,asset.matte);
            assert(projected.argb==decoded.argb);
            assert(std::any_of(projected.argb.begin(),projected.argb.end(),
                [&](uint32_t p){return p!=projected.argb.front();}));
            assert(pixels.insert(projected.argb).second);
        };
        for(const auto &g:CanonicalGenreRegistry{}.allKnown())
            check(suiteosd::GenreHomeMotif(g.id,g.labelDe),80,120,filmPixels);
        const char *music[]={"ska","dancehall","reggae","dub","rock","alternative","punk","pop",
            "jazz","blues","classical","country","hip-hop","electronic","dance","soul","funk",
            "metal","folk","arbeiterlieder","disco","ambient","rnb","soundtrack","audiobook",
            "podcast","indie","singer","generic"};
        for(const auto *name:music)check(suiteosd::MusicGenreHomeMotif(name),80,80,musicPixels);
        assert(filmPixels.size()==28&&musicPixels.size()==29);
        std::printf("Shared native genre SVG decode PASS: film=%zu music=%zu\n",filmPixels.size(),musicPixels.size());
    }
    const std::string svgPath = "suiteosd-artwork-test.svg";
    f = fopen(svgPath.c_str(), "wb");
    assert(f);
    fputs(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 20 10"><rect width="10" height="10" fill="#ff0000" fill-opacity="0.5"/></svg>)", f);
    fclose(f);
    auto svg = suiteosd::LoadArtwork(svgPath, 20, 20);
    assert(svg.valid() && svg.width == 20 && svg.height == 10);
    assert((svg.argb[0] & 0x00FFFFFFu) == 0x00FF0000u);
    assert((svg.argb[0] >> 24) >= 127 && (svg.argb[0] >> 24) <= 128);
    assert(svg.argb[19] == 0);
    f = fopen(svgPath.c_str(), "wb");
    assert(f);
    fputs("not an SVG", f);
    fclose(f);
    assert(!suiteosd::LoadArtwork(svgPath, 20, 20).valid());
    // Original local weather vectors, rendered through the actual native SVG decoder.
    using suiteosd::WeatherIcon;using suiteosd::WeatherArtSlot;
    std::set<std::vector<uint32_t>> distinct;
    for(int i=0;i<int(WeatherIcon::Count);++i){
        auto icon=suiteosd::RenderLocalSvg(suiteosd::WeatherSvg(WeatherIcon(i)),112,112);
        assert(icon.valid()&&icon.width==112&&icon.height==112);
        assert(std::any_of(icon.argb.begin(),icon.argb.end(),[](auto p){return (p>>24)==0;}));
        assert(std::any_of(icon.argb.begin(),icon.argb.end(),[](auto p){return (p>>24)>0&&(p>>24)<255;}));
        assert(std::any_of(icon.argb.begin(),icon.argb.end(),[](auto p){return (p>>24)==255;}));
        assert(distinct.insert(icon.argb).second);
    }
    auto icons=suiteosd::PrepareWeatherArtwork(1920,1080);
    assert(icons.matches(1920,1080)&&!icons.matches(3840,2160));
    const auto &sun=icons.get(WeatherArtSlot::Rail,WeatherIcon::Sun);
    assert(sun.valid()&&sun.width==134);
    assert(sun.argb.front()==suiteosd::webCard);
    assert(std::any_of(sun.argb.begin(),sun.argb.end(),[](uint32_t p){return ((p>>16)&255)>220&&((p>>8)&255)>130&&(p&255)<100;}));
    assert(std::all_of(sun.argb.begin(),sun.argb.end(),[](uint32_t p){return p>>24==255;}));
    const auto &drop=icons.get(WeatherArtSlot::Drop,WeatherIcon::Drop);
    assert(drop.valid()&&drop.argb.front()==suiteosd::webCard);
    assert(icons.bytes()<4U*1024U*1024U);
    assert(!suiteosd::RenderLocalSvg("not an SVG",32,32).valid());
    // The production device screenshot uses exact P6 pixels, including
    // whitespace-valued first pixels and a configured directory with spaces.
    const std::string header="P6\n# fixture\n2 1\n255\n";
    std::vector<unsigned char> ppm(header.begin(),header.end());
    ppm.insert(ppm.end(),{10,32,255,255,0,0});
    const auto rgb=suiteosd::ParseScreenshotPnm(ppm.data(),ppm.size());
    assert(rgb.width==2&&rgb.height==1&&rgb.pixels[0]==10&&rgb.pixels[1]==32);
    assert(!suiteosd::ParseScreenshotPnm(ppm.data(),ppm.size()-1).pixels);
    assert(!suiteosd::ParseScreenshotPnm(nullptr,0).pixels);
    char temp[]="/tmp/suiteosd-screenshot-test.XXXXXX";
    assert(mkdtemp(temp));
    const auto dir=std::string(temp)+"/pictures with spaces";
    std::string error;
    const auto capture1=suiteosd::SaveScreenshotPng(dir,rgb,error);
    const auto capture2=suiteosd::SaveScreenshotPng(dir,rgb,error);
    assert(!capture1.empty()&&!capture2.empty()&&capture1!=capture2);
    png_image saved{};
    saved.version=PNG_IMAGE_VERSION;
    assert(png_image_begin_read_from_file(&saved,capture1.c_str()));
    assert(saved.width==2&&saved.height==1);
    saved.format=PNG_FORMAT_RGB;
    std::vector<unsigned char> out(PNG_IMAGE_SIZE(saved));
    assert(png_image_finish_read(&saved,nullptr,out.data(),0,nullptr));
    png_image_free(&saved);
    assert(out==std::vector<unsigned char>({10,32,255,255,0,0}));
    assert(suiteosd::SaveScreenshotPng(capture1,rgb,error).empty());
    std::filesystem::remove(capture1);std::filesystem::remove(capture2);
    std::filesystem::remove(dir);std::filesystem::remove(temp);
    remove(svgPath.c_str());
    remove(pngPath.c_str());
    remove(jpegPath.c_str());
    remove(invalidPath.c_str());
    return 0;
}
