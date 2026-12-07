#ifndef SUITEOSD_TIMER_MENU_VIEW_H
#define SUITEOSD_TIMER_MENU_VIEW_H
#include <array>
#include <string>

namespace suiteosd {
// VDR 2.8.x cMenuTimerItem::Set() supplies six tab-delimited fields.
// Keep the original day, channel, remote owner and pattern title intact.
using TimerMenuCells = std::array<std::string,6>;
inline bool NativeTimerMenuCells(const std::string &row, TimerMenuCells &cells)
{
    size_t from=0;
    for(size_t i=0;i<5;++i){
        const auto tab=row.find('\t',from);
        if(tab==std::string::npos)return false;
        cells[i]=row.substr(from,tab-from);
        from=tab+1;
    }
    cells[5]=row.substr(from);
    if(cells[0]==" ")cells[0]="Aus";
    else if(cells[0]==">")cells[0]="Aktiv";
    else if(cells[0]=="!")cells[0]="Wartet";
    else if(cells[0]=="#")cells[0]="REC";
    else return false;
    return !cells[1].empty()&&!cells[2].empty()&&!cells[3].empty()&&!cells[4].empty();
}
inline constexpr std::array<int,7> timerMenuColumns{{0,102,174,355,455,555,935}};
inline constexpr std::array<const char *,6> timerMenuHeadings{{"Status","Kanal","Tag","Start","Ende","Aufnahme"}};
static_assert(timerMenuColumns.back()==935);
} // namespace suiteosd
#endif
