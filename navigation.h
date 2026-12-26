#ifndef VDR_SUITEOSD_NAVIGATION_H
#define VDR_SUITEOSD_NAVIGATION_H

#include <algorithm>
#include <array>
#include <cstddef>
#include "home_layout.h"

namespace suiteosd {

// Headless model: the VDR adapter translates remote keys into Direction.
enum class Direction { Up, Down, Left, Right, Select, Back };
enum class Activation { None, Close, Hero, ChannelNow, ChannelNext, Recording, Module, HomeCard };

struct Navigation {
    static constexpr int kHomeVisibleCards = HomeLayout::columns;
    static constexpr int kSections = 20; // existing rows, native music, native photo discovery
    static constexpr int kContinue = 3, kNew = 4, kRecommendation=5, kMovies=6, kSeries=7, kGenres = 8, kFolders = 9, kRandomFolder = 10, kRecent = 11;
    static constexpr int kVideoNew=12, kMusicAlbums=13, kMusicGenres=14, kMusicFavorites=15, kMusicPlaylists=16, kMusicHistory=17, kPhotos=18;
    static constexpr int kWeather=19, kWeatherItem=14;
    static constexpr int kSidebarItems = 14;
    static constexpr int kVideosItem = 13;
    static constexpr int SidebarItemAt(int position)
    {
        return position == 4 ? kVideosItem :
               position > 4 ? position - 1 : position;
    }
    static constexpr int SidebarPosition(int item)
    {
        return item == kVideosItem ? 4 :
               item >= 4 ? item + 1 : item;
    }
    static constexpr int kClassicMenuItem = 12;
    static constexpr int kSearchItem = 11;
    static constexpr int kMusicItem = 10;
    static constexpr int kSettingsItem = 9;
    static constexpr int kPicturesItem = 8;
    static constexpr int kSidebarStep = 50; // all thirteen entries fit in both 900-unit layouts
    bool weatherRail=false,weatherSidebar=false;
    int Sections() const {return weatherRail?kSections:kWeather;}
    bool sideFocused = false;
    bool sideExpanded = false;
    bool ExpandedSidebar() const { return sideFocused&&sideExpanded; }
    bool IconSidebar() const { return sideFocused&&!sideExpanded; }
    int SidebarState() const { return ExpandedSidebar()?2:IconSidebar()?1:0; }
    int sideIndex = 0;
    int section = 0;
    std::array<int, kSections> card = {{0, 0, 0, 0}};
    std::array<int, kSections> firstCard = {{0, 0, 0, 0}};
    int firstVisibleSection = 0; // Live-TV is the first scrollable rail

    void KeepVisible(int visibleCards, int sectionCount)
    {
        const int count = std::max(0, sectionCount);
        if (count == 0) {
            card[section] = 0;
            firstCard[section] = 0;
            return;
        }
        card[section] = std::clamp(card[section], 0, count - 1);
        if(section==0){firstCard[0]=0;return;} // centered circular hero, not a paged poster rail
        const int columns = std::max(1, visibleCards);
        if (card[section] < firstCard[section])
            firstCard[section] = card[section];
        if (card[section] >= firstCard[section] + columns)
            firstCard[section] = card[section] - columns + 1;
    }

    Activation Move(Direction key, int sectionCount, int visibleCards, bool allowWeatherSidebar=true)
    {
        if (key == Direction::Back) {
            if(!sideFocused)return Activation::Close;
            if(sideExpanded)sideExpanded=false;else sideFocused=false;
            return Activation::None;
        }
        if (sideFocused) {
            if (key == Direction::Up)
                sideIndex = sideIndex==kWeatherItem?kWeatherItem:sideIndex==0&&weatherSidebar&&allowWeatherSidebar?kWeatherItem:SidebarItemAt(std::max(0, SidebarPosition(sideIndex) - 1));
            else if (key == Direction::Down)
                sideIndex = sideIndex==kWeatherItem?0:SidebarItemAt(std::min(kSidebarItems - 1, SidebarPosition(sideIndex) + 1));
            else if (key == Direction::Left)
                sideExpanded = true;
            else if (key == Direction::Right) {
                if(sideExpanded)sideExpanded=false;else sideFocused=false;
            }
            else if (key == Direction::Select) {
                sideFocused = false;sideExpanded=false;
                switch (sideIndex) {
                case 0: section = 0; break; // Home stays in the approved Suite dashboard
                default: return Activation::Module; // VDR menus or installed plugins
                }
                KeepVisible(visibleCards, sectionCount);
                firstVisibleSection = HomeLayout::firstRow(section,Sections(),firstVisibleSection);
            }
            return Activation::None;
        }
        if(section==0){
            if(key==Direction::Left||key==Direction::Right){
                card[0]=HomeLayout::channelIndex(card[0],key==Direction::Left?-1:1,sectionCount);
                firstCard[0]=0;
                return Activation::None;
            }
            if(key==Direction::Up){sideFocused=true;sideExpanded=false;sideIndex=0;return Activation::None;}
        }
        if (key == Direction::Left) {
            if (card[section] == 0) {
                sideFocused = true;sideExpanded=false;
            }
            else
                --card[section];
        } else if (key == Direction::Right) {
            card[section] = std::min(std::max(0, sectionCount - 1), card[section] + 1);
        } else if (key == Direction::Up) {
            section = std::max(0, section - 1);
        } else if (key == Direction::Down) {
            section = std::min(Sections() - 1, section + 1);
        } else if (key == Direction::Select) {
            switch (section) {
            case 0: return Activation::Hero;
            case 1: return Activation::ChannelNow;
            case 2: return Activation::ChannelNext;
            case kNew: return Activation::Recording;
            default: return Activation::HomeCard;
            }
        }
        KeepVisible(visibleCards, sectionCount);
        // All rows including the Live-TV hero share one scrollable viewport.
        firstVisibleSection = HomeLayout::firstRow(section,Sections(),firstVisibleSection);
        return Activation::None;
    }
};

} // namespace suiteosd
#endif
