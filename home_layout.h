#ifndef SUITEOSD_HOME_LAYOUT_H
#define SUITEOSD_HOME_LAYOUT_H
#include <algorithm>
#include <cstdint>
namespace suiteosd {
struct PreviewRect { int x,y,w,h; };
// The Suite dashboard is a full-screen OSD owner, not a normal VDR
// menu inset. Never change VDR's global menu geometry to achieve this.
constexpr PreviewRect FullscreenOsdRect(int outputW,int outputH,PreviewRect configured) {
    return outputW>0&&outputH>0?PreviewRect{0,0,outputW,outputH}:configured;
}
constexpr int InclusiveOsdEnd(int logical,int logicalExtent,int pixels) {
    return logical>=logicalExtent-1?pixels-1:logical*pixels/logicalExtent;
}
// Fit an even-pixel video rectangle strictly inside the reserved screen slot.
// NV12/P010 providers can align down; requesting even coordinates avoids
// rejecting a valid preview merely because the OSD origin is odd.
constexpr PreviewRect AlignPreviewRect(int x,int y,int w,int h) {
    const int ax=x+(x&1), ay=y+(y&1);
    return {ax,ay,std::max(0,(w-(ax-x))&~1),std::max(0,(h-(ay-y))&~1)};
}
struct HomeLayout {
    static constexpr int columns=7, rows=2;
    static constexpr int cardWidth=184, cardHeight=326, gap=40, iconGap=27, expandedGap=37;
    static constexpr int sidebarWidth=102, expandedSidebarWidth=262;
    static constexpr int left=32, iconLeft=sidebarWidth+10, top=82, viewportBottom=818, rowStep=(viewportBottom-top)/rows, titleHeight=38;
    static constexpr int frameMargin=4, headingFont=29;
    static constexpr int expandedLeft=expandedSidebarWidth+10;
    static constexpr int radius=16;
    static constexpr int posterW=cardWidth-2, posterH=posterW*3/2;
    // EPG artwork and opaque metadata share the existing card dimensions.
    static constexpr int programmeArtworkH=244;
    static constexpr int rightWidth=426, railRight=1582;
    static constexpr int visibleColumns(bool expanded){return expanded?6:columns;}
    static constexpr int railLeft(bool expanded,bool icons=false){return expanded?expandedLeft:icons?iconLeft:left;}
    static constexpr int liveY=top+titleHeight, liveH=280;
    static constexpr int heroRight=railRight-18,heroGap=14;
    static constexpr int videoW=400, videoH=225, videoY=liveY+8;
    static constexpr int neighborW(bool expanded){return expanded?148:180;}
    static constexpr int heroX(bool expanded,bool icons=false){return railLeft(expanded,icons)+neighborW(expanded)+heroGap;}
    static constexpr int nextX(bool expanded){return heroRight-neighborW(expanded);}
    static constexpr int heroW(bool expanded,bool icons=false){return nextX(expanded)-heroGap-heroX(expanded,icons);}
    static constexpr int videoX(bool expanded,bool icons=false){return heroX(expanded,icons)+12;}
    static constexpr int detailY=94, detailBottom=850;
    static constexpr int cardX(int column,bool expanded=false,bool icons=false){return railLeft(expanded,icons)+column*(cardWidth+(expanded?expandedGap:icons?iconGap:gap));}
    static constexpr int headingY(int row){return top+row*rowStep;}
    static constexpr int firstRow(int section,int sections,int first=0){
        const int last=std::max(0,sections-rows);
        first=std::clamp(first,0,last);
        if(section<first)return std::clamp(section,0,last);
        if(section>=first+rows)return std::clamp(section-rows+1,0,last);
        return first;
    }
    static constexpr int channelIndex(int selected,int delta,int count){
        if(count<=0)return 0;
        const auto offset=(static_cast<std::int64_t>(std::clamp(selected,0,count-1))+delta)%count;
        return int(offset<0?offset+count:offset);
    }
    static constexpr int heroScrollDurationMs=160;
    static constexpr int scrollDurationMs=240;
    static constexpr int scrollOffset(int from,int to,int elapsedMs){
        const double t=double(std::clamp(elapsedMs,0,scrollDurationMs))/scrollDurationMs;
        const double eased=t*t*(3.0-2.0*t);
        return from+int((to-from)*eased);
    }
    static constexpr int progressPercent(std::int64_t start,std::int64_t end,std::int64_t now){
        return end<=start||now<=start?0:now>=end?100:int(100.0*(now-start)/(end-start));
    }
    static constexpr int remainingMinutes(std::int64_t start,std::int64_t end,std::int64_t now){
        return start<=now&&now<end?int((end-now+59)/60):-1;
    }
};
static_assert(HomeLayout::posterW*3==HomeLayout::posterH*2);
static_assert(HomeLayout::posterH+2+50<=HomeLayout::cardHeight);
static_assert(HomeLayout::programmeArtworkH+80<=HomeLayout::cardHeight);
static_assert(HomeLayout::cardX(HomeLayout::columns-1)+HomeLayout::cardWidth<HomeLayout::railRight);
static_assert(HomeLayout::cardX(HomeLayout::visibleColumns(true)-1,true)+HomeLayout::cardWidth<HomeLayout::railRight);
static_assert(HomeLayout::headingY(HomeLayout::rows-1)+HomeLayout::titleHeight+HomeLayout::cardHeight+HomeLayout::frameMargin<=HomeLayout::viewportBottom);
static_assert(HomeLayout::headingY(HomeLayout::rows)==HomeLayout::viewportBottom);
static_assert(HomeLayout::rowStep>=HomeLayout::titleHeight+HomeLayout::cardHeight+HomeLayout::frameMargin);
static_assert(HomeLayout::cardX(HomeLayout::visibleColumns(true)-1,true)+HomeLayout::cardWidth+7<=HomeLayout::railRight-9);
static_assert(HomeLayout::titleHeight-HomeLayout::frameMargin>HomeLayout::headingFont);
static_assert(HomeLayout::gap>=18 && HomeLayout::expandedGap>=14);
static_assert(HomeLayout::cardX(HomeLayout::columns-1,false,true)+HomeLayout::cardWidth+7<=HomeLayout::railRight-9);
static_assert(HomeLayout::heroW(false,true)>HomeLayout::videoW+180);
static_assert(HomeLayout::videoY+HomeLayout::videoH<=HomeLayout::liveY+HomeLayout::liveH-32);
static_assert(HomeLayout::videoW*9==HomeLayout::videoH*16);
static_assert(HomeLayout::heroX(false)+HomeLayout::heroW(false)+HomeLayout::heroGap==HomeLayout::nextX(false));
static_assert(HomeLayout::heroX(true)+HomeLayout::heroW(true)+HomeLayout::heroGap==HomeLayout::nextX(true));
static_assert(HomeLayout::heroRight+7<HomeLayout::railRight);
static_assert(HomeLayout::heroW(true)>HomeLayout::videoW+180);
}
#endif
