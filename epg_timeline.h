#ifndef VDR_SUITEOSD_EPG_TIMELINE_H
#define VDR_SUITEOSD_EPG_TIMELINE_H

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>
#include <utility>

namespace suiteosd {

// Native VDR EPG snapshots. No VDR pointers, HTTP requests or duplicated
// programme database are retained between key events.
struct TimelineEvent {
    uint32_t id = 0;
    time_t start = 0;
    time_t end = 0;
    std::string title;
    std::string subtitle;
    std::string description;
    bool timerScheduled = false;
};
struct TimelineChannel {
    int number = 0;
    std::string name;
    std::string shortName;
    std::string group;
    std::vector<TimelineEvent> events;
    std::string nativeId;
};

struct Timeline {
    // Webfrontend's 24h page model, 30min anchoring, now context and
    // chronological proportional tiles. The TV viewport shows a zoomed
    // four-hour portion, because a 24h-wide timeline is not legible at 10ft.
    static constexpr int kPageSeconds = 24 * 3600;
    static constexpr int kWindowSeconds = 4 * 3600;
    static constexpr int kTickSeconds = 30 * 60;
    static constexpr int kRows = 7;
    enum class View { Horizontal, Vertical, Live, Now, Next, Channel };

    std::vector<TimelineChannel> channels;
    std::vector<TimelineChannel> allChannels;
    std::vector<std::string> groups;
    int groupIndex = 0;
    time_t now = 0;
    time_t baseStart = 0;
    time_t visibleStart = 0;
    time_t focusTime = 0;
    int dayPage = 0;
    int channel = 0;
    int firstChannel = 0;
    int event = -1;
    View view = View::Horizontal;
    bool listNext = false;

    void Reset(time_t currentTime, int tunedChannel)
    {
        now = currentTime;
        baseStart = ((currentTime - 3600) / kTickSeconds) * kTickSeconds;
        visibleStart = ((currentTime - 1800) / kTickSeconds) * kTickSeconds;
        focusTime = currentTime;
        dayPage = 0;
        channel = 0;
        firstChannel = 0;
        view = View::Horizontal;
        listNext = false;
        for (size_t i = 0; i < channels.size(); ++i)
            if (channels[i].number == tunedChannel) {
                channel = int(i);
                break;
            }
        PickAt(focusTime);
        KeepVisible();
    }

    void InitializeGroups()
    {
        allChannels = channels;
        groups.clear();
        groups.push_back("Alle Sender");
        for (const TimelineChannel &ch : allChannels) {
            const std::string group = ch.group.empty() ? "Weitere Sender" : ch.group;
            if (std::find(groups.begin(), groups.end(), group) == groups.end())
                groups.push_back(group);
        }
        groupIndex = 0;
    }

    void AdoptSnapshot(Timeline fresh)
    {
        const auto group=GroupLabel();
        const int oldChannel=channel,oldFirst=firstChannel;
        const int number=channel>=0&&channel<int(channels.size())?channels[channel].number:0;
        const auto nativeId=channel>=0&&channel<int(channels.size())?channels[channel].nativeId:std::string{};
        const auto *selected=Selected();
        const bool hadEvent=selected!=nullptr;
        const uint32_t id=selected?selected->id:0;
        const time_t start=selected?selected->start:0;
        allChannels=std::move(fresh.allChannels);
        groups=std::move(fresh.groups);
        const auto it=std::find(groups.begin(),groups.end(),group);
        groupIndex=it==groups.end()?0:int(it-groups.begin());
        channels.clear();
        for(const auto &ch:allChannels){
            const auto name=ch.group.empty()?"Weitere Sender":ch.group;
            if(groupIndex==0||name==groups[groupIndex])channels.push_back(ch);
        }
        channel=std::clamp(oldChannel,0,std::max(0,int(channels.size())-1));
        firstChannel=oldFirst;
        bool sameChannel=false;
        for(int i=0;i<int(channels.size());++i){
            if(nativeId.empty()?channels[i].number==number:channels[i].nativeId==nativeId){
                channel=i;sameChannel=true;break;
            }
        }
        PickAt(focusTime);
        if(hadEvent&&sameChannel){
            const auto &events=channels[channel].events;
            for(int i=0;i<int(events.size());++i)
                if(events[i].id==id&&events[i].start==start){event=i;break;}
        }
        KeepVisible();
    }

    void MarkTimer(uint32_t id,time_t start)
    {
        if(channel<0||channel>=int(channels.size()))return;
        const int number=channels[channel].number;
        for(auto *rows:{&channels,&allChannels})
            for(auto &row:*rows)if(row.number==number)
                for(auto &e:row.events)if(e.id==id&&e.start==start)e.timerScheduled=true;
    }

    bool InGroup(const TimelineChannel &ch,int index) const
    {
        return index>=0&&index<int(groups.size())&&(index==0||
            (ch.group.empty()?"Weitere Sender":ch.group)==groups[index]);
    }

    void SelectGroup(int index)
    {
        if(index<0||index>=int(groups.size())||index==groupIndex)return;
        const int previouslyTuned = channel >= 0 && channel < int(channels.size())
                                    ? channels[channel].number : 0;
        const auto nativeId=channel>=0&&channel<int(channels.size())?channels[channel].nativeId:std::string{};
        groupIndex=index;
        channels.clear();
        for(const auto &ch:allChannels)
            if(InGroup(ch,groupIndex))channels.push_back(ch);
        channel = 0;
        firstChannel = 0;
        for (int i = 0; i < int(channels.size()); ++i)
            if (nativeId.empty()?channels[i].number==previouslyTuned:channels[i].nativeId==nativeId) {
                channel = i;
                break;
            }
        PickAt(focusTime);
        KeepVisible();
    }

    void CycleGroup()
    {
        if(!groups.empty())SelectGroup((groupIndex+1)%int(groups.size()));
    }

    std::string GroupLabel() const
    {
        return groupIndex >= 0 && groupIndex < int(groups.size())
               ? groups[groupIndex] : "Alle Sender";
    }

    void KeepVisible()
    {
        if (channels.empty()) {
            channel = firstChannel = 0;
            event = -1;
            return;
        }
        channel = std::clamp(channel, 0, int(channels.size()) - 1);
        if (channel < firstChannel) firstChannel = channel;
        if (channel >= firstChannel + kRows)
            firstChannel = channel - kRows + 1;
        firstChannel = std::clamp(firstChannel, 0, int(channels.size()) - 1);
    }

    const TimelineEvent *Selected() const
    {
        if (channel < 0 || channel >= int(channels.size()))
            return nullptr;
        const auto &events = channels[channel].events;
        return event < 0 || event >= int(events.size()) ? nullptr : &events[event];
    }

    void PickAt(time_t at)
    {
        event = -1;
        if (channel < 0 || channel >= int(channels.size()))
            return;
        const auto &events = channels[channel].events;
        time_t closestDistance = kPageSeconds * 4;
        for (size_t i = 0; i < events.size(); ++i) {
            const auto &e = events[i];
            if (e.start <= at && e.end > at) {
                event = int(i);
                return;
            }
            const time_t distance = e.start > at ? e.start - at : at - e.end;
            if (distance < closestDistance) {
                closestDistance = distance;
                event = int(i);
            }
        }
    }

    void MoveChannel(int change)
    {
        if (channels.empty()) return;
        channel = std::clamp(channel + change, 0, int(channels.size()) - 1);
        PickAt(focusTime);
        KeepVisible();
    }

    void MoveEvent(int change)
    {
        if (channel < 0 || channel >= int(channels.size())) return;
        const int count = int(channels[channel].events.size());
        if (count <= 0) {
            ShiftWindow(change * kTickSeconds);
            return;
        }
        const int original = event;
        if (event < 0)
            event = change > 0 ? 0 : count - 1;
        else
            event = std::clamp(event + change, 0, count - 1);
        if (event == original && change != 0) {
            ShiftWindow(change * kTickSeconds);
            return;
        }
        const auto &selected = channels[channel].events[event];
        focusTime = selected.start + (selected.end - selected.start) / 2;
        if (selected.start < visibleStart)
            visibleStart = (selected.start / kTickSeconds) * kTickSeconds;
        if (selected.start >= visibleStart + kWindowSeconds)
            visibleStart = (selected.start / kTickSeconds) * kTickSeconds;
        dayPage = visibleStart >= baseStart + kPageSeconds ? 1 : 0;
    }

    void ShiftWindow(int seconds)
    {
        const time_t lower = baseStart;
        const time_t upper = baseStart + 2 * kPageSeconds - kWindowSeconds;
        visibleStart = std::clamp(visibleStart + seconds, lower, upper);
        dayPage = visibleStart >= baseStart + kPageSeconds ? 1 : 0;
        focusTime = visibleStart + kWindowSeconds / 2;
        PickAt(focusTime);
    }

    void SetPage(int page)
    {
        dayPage = std::clamp(page, 0, 1);
        visibleStart = baseStart + dayPage * kPageSeconds;
        focusTime = visibleStart + kWindowSeconds / 2;
        PickAt(focusTime);
    }

    // The open OSD keeps its navigation position, but current-event lookup
    // and progress must use the live clock, not the opening timestamp.
    bool UpdateClock(time_t currentTime)
    {
        if (now == currentTime) return false;
        now = currentTime;
        return true;
    }

    static int ListEventIndex(const TimelineChannel &row, time_t at, bool next)
    {
        int present=-1;
        for (int i = 0; i < int(row.events.size()); ++i) {
            const auto &e = row.events[i];
            if(e.end<=e.start)continue;
            if(e.start>at)return next?i:present;
            if(e.end>at)present=i;
        }
        return next?-1:present;
    }

    static int Progress(const TimelineEvent &e, time_t at)
    {
        if (e.end <= e.start || at <= e.start) return 0;
        if (at >= e.end) return 100;
        return int(100.0 * double(at - e.start) / double(e.end - e.start));
    }

    void JumpNow()
    {
        dayPage = 0;
        visibleStart = ((now - 1800) / kTickSeconds) * kTickSeconds;
        focusTime = now;
        PickAt(focusTime);
    }

    bool CombinedList() const { return view==View::Live || view==View::Now; }
    void SelectListColumn(bool next) { if(CombinedList())listNext=next; }
    bool ListSelectionIsNext() const { return view==View::Next || (CombinedList()&&listNext); }
    int VerticalFirstChannel() const {
        return std::max(0,std::min(channel-5,int(channels.size())-6));
    }

    void NextView()
    {
        const int next = (int(view) + 1) % 6;
        view = static_cast<View>(next);
        listNext = false;
    }

    // Geometry equivalent to epgEventPositionForBounds in web frontend:
    // intersect the event with the visible interval, then compute its width.
    bool Geometry(const TimelineEvent &e, double &left, double &span) const
    {
        const time_t start = std::max(e.start, visibleStart);
        const time_t end = std::min(e.end, visibleStart + kWindowSeconds);
        if (end <= start) return false;
        left = double(start - visibleStart) / kWindowSeconds;
        span = double(end - start) / kWindowSeconds;
        return true;
    }
};

// Calendar days, not 86400-second offsets: local DST transitions are valid days.
// Only the selected channel's full native schedule is retained here.
struct ChannelSchedule {
    static constexpr int rows = 5;
    std::vector<TimelineEvent> events;
    std::vector<time_t> days;
    std::vector<int> visible;
    int day = 0, selected = 0, first = 0;
    static time_t Midnight(time_t stamp, int offset = 0) {
        tm local{};
        if (!localtime_r(&stamp, &local)) return stamp;
        local.tm_hour = local.tm_min = local.tm_sec = 0;
        local.tm_mday += offset;
        local.tm_isdst = -1;
        return mktime(&local);
    }
    void KeepVisible() {
        selected = std::clamp(selected, 0, std::max(0, int(visible.size()) - 1));
        first = std::clamp(first, 0, selected);
        if (selected >= first + rows) first = selected - rows + 1;
    }
    void SelectDay(int index, time_t focus = 0) {
        day = std::clamp(index, 0, std::max(0, int(days.size()) - 1));
        visible.clear(); selected = first = 0;
        if (days.empty()) return;
        const auto start = days[day], end = Midnight(start, 1);
        int present=-1,following=-1,last=-1;
        for (int i = 0; i < int(events.size()); ++i) {
            const auto &e = events[i];
            if (e.start < end && e.end > start) {
                const int index=int(visible.size());
                if(focus){
                    if(e.start<=focus&&focus<e.end)present=index;
                    else if(e.start>focus&&following<0)following=index;
                    else if(e.end<=focus)last=index;
                }
                visible.push_back(i);
            }
        }
        if(focus)selected=present>=0?present:following>=0?following:std::max(0,last);
        KeepVisible();
    }
    void Reset(std::vector<TimelineEvent> source, time_t now, time_t wantedDay = 0) {
        events = std::move(source);
        std::stable_sort(events.begin(), events.end(), [](const auto &a, const auto &b){return a.start < b.start;});
        const auto today = Midnight(now);
        auto last = today;
        for (const auto &e : events)
            if (e.end > e.start) last = std::max(last, Midnight(e.end - 1));
        days.clear();
        for (auto d = today; d <= last;) {
            days.push_back(d);
            const auto next = Midnight(d, 1);
            if (next <= d) break;
            d = next;
        }
        const auto it = std::lower_bound(days.begin(), days.end(), wantedDay ? wantedDay : today);
        const int index = it == days.end() ? int(days.size()) - 1 : int(it - days.begin());
        SelectDay(index, index == 0 ? now : 0);
    }
    void AdoptSnapshot(std::vector<TimelineEvent> source,time_t now) {
        const auto wantedDay=days.empty()?Midnight(now):days[day];
        const int oldFirst=first;
        const auto *old=Selected();
        const bool hadEvent=old!=nullptr;
        const uint32_t id=old?old->id:0;
        const time_t start=old?old->start:0;
        Reset(std::move(source),now,wantedDay);
        if(hadEvent&&days[day]==wantedDay){
            for(int i=0;i<int(visible.size());++i){
                const auto *e=At(i);
                if(e->id==id&&e->start==start){selected=i;break;}
            }
        }
        first=oldFirst;KeepVisible();
    }
    void MoveDay(int step) {
        const int next = std::clamp(day + step, 0, std::max(0, int(days.size()) - 1));
        if (next != day) SelectDay(next);
    }
    void MoveEvent(int step) { selected += step; KeepVisible(); }
    const TimelineEvent *At(int i) const {
        return i >= 0 && i < int(visible.size()) ? &events[visible[i]] : nullptr;
    }
    const TimelineEvent *Selected() const { return At(selected); }
};

} // namespace suiteosd

#endif // VDR_SUITEOSD_EPG_TIMELINE_H
