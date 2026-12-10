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

// epgsearch menu_conflictcheck.c: the native menu declares these exact
// column layouts and supplies the rows. Unknown layouts stay generic.
enum class NativeConflictKind { None, List, Details };
inline NativeConflictKind NativeConflictMenu(const std::array<int,5> &tabs)
{
    if(tabs==std::array<int,5>{{4,12,4,5,30}})return NativeConflictKind::List;
    if(tabs==std::array<int,5>{{2,4,13,3,2}})return NativeConflictKind::Details;
    return NativeConflictKind::None;
}
inline bool ConflictNumber(const std::string &value)
{
    const auto first=value.find_first_not_of(' ');
    const auto last=value.find_last_not_of(' ');
    return first!=std::string::npos&&value.substr(first,last-first+1).find_first_not_of("0123456789")==std::string::npos;
}
inline bool NativeConflictCells(NativeConflictKind kind,const std::string &row,TimerMenuCells &cells)
{
    if(kind==NativeConflictKind::None)return false;
    cells={};
    const int count=kind==NativeConflictKind::List?5:6;
    size_t from=0;
    for(int i=0;i<count-1;++i){
        const auto tab=row.find('\t',from);
        if(tab==std::string::npos)return false;
        cells[i]=row.substr(from,tab-from);from=tab+1;
    }
    cells[count-1]=row.substr(from);
    if(cells[count-1].empty()||cells[count-1].find('\t')!=std::string::npos)return false;
    if(kind==NativeConflictKind::List)
        return ConflictNumber(cells[0])&&!cells[1].empty()&&ConflictNumber(cells[2])&&
            !cells[3].empty()&&cells[3].back()=='%'&&ConflictNumber(cells[3].substr(0,cells[3].size()-1));
    return (cells[0].empty()||cells[0]==">")&&ConflictNumber(cells[1])&&
        cells[2].find(" - ")!=std::string::npos&&ConflictNumber(cells[3]);
}
inline constexpr std::array<int,6> conflictListColumns{{0,70,230,340,500,935}};
inline constexpr std::array<int,7> conflictDetailColumns{{0,70,145,375,470,555,935}};
inline constexpr std::array<const char *,5> conflictListHeadings{{"Kanal","Sender","Priorität","Aufnahmeanteil","Aufnahme"}};
inline constexpr std::array<const char *,6> conflictDetailHeadings{{"Aktiv","Kanal","Zeit","Priorität","Gerät","Aufnahme"}};
} // namespace suiteosd
#endif
