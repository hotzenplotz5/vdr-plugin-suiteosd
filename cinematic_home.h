#ifndef SUITEOSD_CINEMATIC_HOME_H
#define SUITEOSD_CINEMATIC_HOME_H

#include "artwork_decode.h"
#include "web_palette.h"
#include <cmath>

namespace suiteosd {
// Shared native ARGB raster primitives. All chrome is precomposited onto
// the opaque Home background: no accidental holes into the video plane.
inline uint32_t CinemaMix(uint32_t a,uint32_t b,double t) {
    if(t<=0.0)return a|0xFF000000u;
    if(t>=1.0)return b|0xFF000000u;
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
    // The signed distance is linear outside the rounded corner quadrant.
    if(dx<=0.0||dy<=0.0)return std::max(dx,dy)-r;
    return std::hypot(dx,dy)-r;
}
// Native pixel-coverage corners, not scaled logical pixel steps.
inline Artwork SmoothCorner(int radius,uint32_t foreground,uint32_t background,int corner) {
    if(radius<=0)return {};
    Artwork art{radius,radius,std::vector<uint32_t>(size_t(radius)*radius)};
    for(int y=0;y<radius;++y)for(int x=0;x<radius;++x){
        const double dx=(corner&1)?x+.5:radius-x-.5;
        const double dy=(corner&2)?y+.5:radius-y-.5;
        art.argb[size_t(y)*radius+x]=CinemaMix(background,foreground,
            std::clamp(radius+.5-std::hypot(dx,dy),0.0,1.0));
    }
    return art;
}
inline Artwork CinematicBackground(int w,int h,int sideRight,
                                   const Artwork *common=nullptr,int commonSideRight=0) {
    if(w<=0||h<=0)return {};
    const bool reuse=common&&common->valid()&&common->width==w&&common->height==h;
    Artwork out=reuse?*common:Artwork{w,h,std::vector<uint32_t>(size_t(w)*h)};
    // The Webfrontend uses a quiet slate surface and a near-black header.
    // Reuse every pixel outside the changed sidebar band.
    int begin=0,end=w;
    if(reuse){
        const double lo=std::min(sideRight,commonSideRight)-1.0;
        const double hi=std::max(sideRight,commonSideRight)+1.0;
        while(begin<end&&(begin+.5)*1600/w<lo)++begin;
        while(end>begin&&(end-.5)*1600/w>hi)--end;
    }
    for(int y=0;y<h;++y){
        const double v=(y+.5)*900/h;
        if(reuse&&v<71)continue;
        for(int x=begin;x<end;++x){
            const double u=(x+.5)*1600/w;
            uint32_t c=v<71?0xFF020617u:u<sideRight?webSurface:webBackground;
            const double lx=u-46,ly=v-16;
            if(lx>=-10&&lx<=40&&ly>=-10&&ly<=55){
                const double stem=CinemaRoundDistance(lx,ly,10,39,5);
                const double arrow=std::min(
                    std::hypot(std::max(0.0,std::abs(lx-20)-8),ly-(9+.48*(lx-12))),
                    std::hypot(std::max(0.0,std::abs(lx-20)-8),ly-(30-.48*(lx-12))));
                const double mark=std::max(std::clamp(.5-stem,0.0,1.0),std::clamp(4.5-arrow,0.0,1.0));
                c=CinemaMix(c,webProgress,mark);
            }
            out.argb[size_t(y)*w+x]=c;
        }
    }
    return out;
}
// 4K frames contain four times as many pixels as Full HD; a fixed 16 MiB
// repeatedly evicted visible geometry. Keep the existing small-resolution
// budget and a bounded 32 MiB geometry-only working set at larger sizes.
inline constexpr std::size_t CinematicFrameBudget(int w,int h) {
    return (w>0&&h>0&&std::size_t(w)*h>1920U*1080U?32U:16U)*1024U*1024U;
}
enum class CinemaStyle { Poster, Focus, Panel, Sidebar, Pill };
struct CinemaPatch { int x=0,y=0; Artwork image; };
// Soft shadows and a crisp focus outline; no exterior cyan halo.
// The output is cached by geometry.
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
    const double interior=std::max(radius,border+1.0);
    for(int j=0;j<ph;++j){
      const int gy=out.y+j;const double ly=gy+.5-y;
      const uint32_t rim=focus||sidebar?webFocus:0xFF242E40u;
      const uint32_t inside=sidebar?webCardAlt:pill?webCardAlt:
          style==CinemaStyle::Panel?webSurface:webCard;
      for(int i=0;i<pw;++i) {
        const int gx=out.x+i;const double lx=gx+.5-x;
        // The final inside blend is exactly opaque here, so all shadow,
        // halo and rim computation would be overwritten.
        if(lx>=interior&&lx<=w-interior&&ly>=interior&&ly<=h-interior){
            out.image.argb[size_t(j)*pw+i]=inside;continue;
        }
        const double d=CinemaRoundDistance(lx,ly,w,h,radius);
        if(d<=-.5-border){out.image.argb[size_t(j)*pw+i]=inside;continue;}
        const double sh=CinemaRoundDistance(lx,ly-3*scale,w,h,radius);
        uint32_t c=bg.argb[size_t(gy)*bg.width+gx];
        // Fade to the exact background at the patch boundary. Adjacent
        // opaque patches therefore never leave a hard rectangular edge.
        const double edge=std::clamp(double(std::min({i,j,pw-1-i,ph-1-j}))/std::max(1.0,2.5*scale),0.0,1.0);
        c=CinemaMix(c,0xFF00040Bu,edge*.25*CinemaGaussian(std::max(0.0,sh),3.6*scale));
        c=CinemaMix(c,rim,std::clamp(.5-d,0.0,1.0));
        c=CinemaMix(c,inside,std::clamp(.5-d-border,0.0,1.0));
        out.image.argb[size_t(j)*pw+i]=c;
      }
    }
    return out;
}
// Place artwork inside a frame, preserving its antialiased border.
// Art is already decoded/cropped/faded by the existing artwork cache.
inline void CinematicArtwork(CinemaPatch &patch,const Artwork &art,int x,int y,
                            int frameX,int frameY,int frameW,int frameH,
                            double radius,double inset) {
    if(!patch.image.valid()||!art.valid())return;
    for(int j=0;j<art.height;++j)for(int i=0;i<art.width;++i) {
        const int gx=x+i,gy=y+j,px=gx-patch.x,py=gy-patch.y;
        if(px<0||py<0||px>=patch.image.width||py>=patch.image.height)continue;
        const double d=CinemaRoundDistance(gx+.5-frameX,gy+.5-frameY,frameW,frameH,radius);
        const uint32_t src=art.argb[size_t(j)*art.width+i];
        auto &dst=patch.image.argb[size_t(py)*patch.image.width+px];
        dst=CinemaMix(dst,src,std::clamp(.5-d-inset,0.0,1.0)*(src>>24)/255.0);
    }
}
// Match the guide artwork badge: lower left above the card's text area,
// or centered on a neutral poster when there is no programme artwork.
inline void CinematicLogo(Artwork &poster,const Artwork &logo,int pad,bool centered=false) {
    if(!poster.valid()||!logo.valid())return;
    pad=std::max(2,pad);
    const int inset=std::max(2,pad/2);
    const int bw=logo.width+2*inset,bh=logo.height+2*inset;
    if(bw+2*pad>poster.width||bh+2*pad>poster.height)return;
    const int left=centered?(poster.width-bw)/2:pad;
    const int top=centered?(poster.height-bh)/2:
        std::max(pad,poster.height-bh-pad);
    const double radius=std::max(3,inset+1);
    for(int y=0;y<bh;++y)for(int x=0;x<bw;++x){
        auto &dst=poster.argb[size_t(top+y)*poster.width+left+x];
        const double d=CinemaRoundDistance(x+.5,y+.5,bw,bh,radius);
        dst=CinemaMix(dst,0xFFB8C6D3u,std::clamp(.5-d,0.0,1.0));
        dst=CinemaMix(dst,0xFFF4F6F8u,std::clamp(-.5-d,0.0,1.0));
    }
    for(int y=0;y<logo.height;++y)for(int x=0;x<logo.width;++x){
        const auto src=logo.argb[size_t(y)*logo.width+x];
        auto &dst=poster.argb[size_t(top+inset+y)*poster.width+left+inset+x];
        dst=CinemaMix(dst,src,(src>>24)/255.0);
    }
}

// Antialiased native line glyphs in the existing sidebar's exact order.
inline Artwork CinematicSidebarGlyph(int id,int size) {
    struct Segment {double x,y,X,Y;};
    struct Ring {double x,y,r;};
    std::vector<Segment> lines;
    std::vector<Ring> rings;
    auto line=[&](double x,double y,double X,double Y){lines.push_back({x,y,X,Y});};
    auto rect=[&](double x,double y,double X,double Y){line(x,y,X,y);line(X,y,X,Y);line(X,Y,x,Y);line(x,Y,x,y);};
    auto circle=[&](double x,double y,double r){rings.push_back({x,y,r});};
    auto list=[&](){for(int y:{5,12,19}){line(3,y,4,y);line(8,y,21,y);}};
    switch(id) {
    case 0: line(2,11,12,2);line(12,2,22,11);line(5,9,5,21);line(19,9,19,21);line(5,21,19,21);rect(10,14,14,21);break;
    case 1: rect(2,3,22,17);line(12,17,12,22);line(7,22,17,22);break;
    case 2: list();break;
    case 3: rect(2,3,22,21);line(7,3,7,21);line(17,3,17,21);for(int y:{7,12,17}){line(2,y,7,y);line(17,y,22,y);}break;
    case 4: circle(12,12,9);line(12,6,12,12);line(12,12,17,15);break;
    case 5: circle(9,9,6);line(13,13,21,21);line(6,9,12,9);line(9,6,9,12);break;
    case 6: rect(2,5,22,19);line(8,8,8,16);line(16,8,16,16);line(8,12,16,12);break;
    case 7: rect(3,3,21,21);line(6,7,18,7);line(6,12,18,12);line(6,17,15,17);break;
    case 8: rect(2,3,22,21);circle(7,8,2);line(3,18,10,11);line(10,11,14,16);line(14,16,18,12);line(18,12,22,17);break;
    case 9: circle(12,12,7.5);circle(12,12,3);
        for(int i=0;i<8;++i){double a=i*3.141592653589793/4;line(12+8*std::cos(a),12+8*std::sin(a),12+10.5*std::cos(a),12+10.5*std::sin(a));}break;
    case 10: circle(7,18,3);circle(18,15,3);line(10,18,10,5);line(21,15,21,2);line(10,5,21,2);line(10,9,21,6);break;
    case 11: circle(9,9,7);line(14,14,22,22);break;
    case 12: rect(3,3,21,21);for(int y:{8,12,16})line(7,y,17,y);break;
    case 13: rect(2,4,22,20);line(9,8,16,12);line(16,12,9,16);line(9,16,9,8);break;
    default: list();break;
    }
    if(size<=0)return {};
    Artwork icon{size,size,std::vector<uint32_t>(size_t(size)*size)};
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        const double u=(x+.5)*24/size,v=(y+.5)*24/size;
        double d=100;
        for(const auto &l:lines){
            const double dx=l.X-l.x,dy=l.Y-l.y;
            const double len=dx*dx+dy*dy;
            const double t=len?std::clamp(((u-l.x)*dx+(v-l.y)*dy)/len,0.0,1.0):0;
            d=std::min(d,std::hypot(u-l.x-t*dx,v-l.y-t*dy));
        }
        for(const auto &r:rings)d=std::min(d,std::abs(std::hypot(u-r.x,v-r.y)-r.r));
        const unsigned a=unsigned(255*std::clamp(.5+(.78-d)*size/24,0.0,1.0)+.5);
        icon.argb[size_t(y)*size+x]=(a<<24)|0x00F3FAFFu;
    }
    return icon;
}
inline CinemaPatch CinematicGlyphPatch(const Artwork &bg,const CinemaPatch *parent,
                                      int x,int y,int size,int id) {
    if(!bg.valid()||size<=0||x<0||y<0||x+size>bg.width||y+size>bg.height)return {};
    auto icon=CinematicSidebarGlyph(id,size);
    CinemaPatch out{x,y,std::move(icon)};
    for(int j=0;j<size;++j)for(int i=0;i<size;++i){
        const int gx=x+i,gy=y+j;
        uint32_t under=bg.argb[size_t(gy)*bg.width+gx];
        if(parent&&parent->image.valid()&&gx>=parent->x&&gy>=parent->y&&
           gx-parent->x<parent->image.width&&gy-parent->y<parent->image.height)
            under=parent->image.argb[size_t(gy-parent->y)*parent->image.width+gx-parent->x];
        auto &src=out.image.argb[size_t(j)*size+i];
        src=CinemaMix(under,src,(src>>24)/255.0);
    }
    return out;
}
}
#endif
