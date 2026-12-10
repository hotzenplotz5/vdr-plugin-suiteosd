#include "../epg_timeline.h"
#include <cassert>
#include <cmath>
#include <cstdlib>

int main()
{
    using namespace suiteosd;
    Timeline t;
    const time_t now = 1763901000;
    for (int ch = 1; ch <= 15; ++ch) {
        TimelineChannel c;
        c.number = ch;
        c.name = "Channel " + std::to_string(ch);
        for (int i = -1; i < 55; ++i) {
            TimelineEvent e;
            e.start = now + i * 3600;
            e.end = e.start + 3600;
            e.title = "Event " + std::to_string(i);
            c.events.push_back(e);
        }
        t.channels.push_back(c);
    }

    t.Reset(now, 9);
    assert(t.channel == 8);
    assert(t.firstChannel == 2);
    assert(t.Selected() != nullptr);
    assert(t.dayPage == 0);
    assert(t.view == Timeline::View::Horizontal);
    t.MoveChannel(3);
    assert(t.channel == 11 && t.firstChannel == 5);
    const auto *old = t.Selected();
    assert(old);
    t.MoveEvent(1);
    const auto *next = t.Selected();
    assert(next && next->start > old->start);

    double left = -1, span = -1;
    TimelineEvent longEvent;
    longEvent.start = t.visibleStart - 3600;
    longEvent.end = t.visibleStart + 1800;
    assert(t.Geometry(longEvent, left, span));
    assert(left == 0.0);
    assert(std::fabs(span - 0.125) < 1e-10);
    longEvent.start = t.visibleStart + 20000;
    longEvent.end += 20000;
    assert(!t.Geometry(longEvent, left, span));

    t.SetPage(1);
    assert(t.dayPage == 1);
    assert(t.visibleStart == t.baseStart + 86400);
    t.NextView();
    assert(t.view == Timeline::View::Vertical);
    t.NextView();
    assert(t.view == Timeline::View::Live);
    assert(t.CombinedList()&&!t.ListSelectionIsNext());
    t.SelectListColumn(true);
    assert(t.ListSelectionIsNext());
    t.SelectListColumn(false);
    assert(!t.ListSelectionIsNext());
    t.NextView();
    assert(t.view == Timeline::View::Now && !t.ListSelectionIsNext());
    t.NextView();
    assert(t.view == Timeline::View::Next && t.ListSelectionIsNext());
    t.NextView();
    assert(t.view == Timeline::View::Channel);
    t.NextView();
    assert(t.view == Timeline::View::Horizontal);
    t.JumpNow();
    assert(t.dayPage == 0);
    assert(t.Selected());
    t.MoveChannel(-1000);
    assert(t.channel == 0);
    t.MoveChannel(1000);
    assert(t.channel == 14);
    assert(t.VerticalFirstChannel()==9);

    // Current and next change at the exact end boundary, even when the
    // OSD was opened before the transition.
    TimelineChannel clockRow;
    clockRow.events = {{1,now-60,now+60,"First","","",false},{2,now+60,now+120,"Second","","",false},
                       {3,now+180,now+240,"After gap","","",false}};
    assert(Timeline::ListEventIndex(clockRow,now,false)==0);
    assert(Timeline::ListEventIndex(clockRow,now,true)==1);
    assert(Timeline::Progress(clockRow.events[0],now)==50);
    assert(t.UpdateClock(now+60));
    assert(!t.UpdateClock(now+60));
    assert(Timeline::ListEventIndex(clockRow,t.now,false)==1);
    assert(Timeline::ListEventIndex(clockRow,now+120,false)==-1);
    assert(Timeline::ListEventIndex(clockRow,now+120,true)==2);
    assert(Timeline::Progress(clockRow.events[0],now+60)==100);
    assert(Timeline::Progress(clockRow.events[2],now)==0);

    TimelineChannel overlap;
    overlap.events={{1,now-120,now+120,"Old overlap","","",false},
                    {2,now-60,now+60,"Current","","",false},
                    {3,now+60,now+120,"Following","","",false}};
    assert(Timeline::ListEventIndex(overlap,now,false)==1);
    assert(Timeline::ListEventIndex(overlap,now,true)==2);

    // VDR group separators become the same named EPG filter as Webfrontend.
    Timeline grouped;
    grouped.channels.push_back({1, "Das Erste", "Das Erste", "Öffentlich-Rechtlich", {}, ""});
    grouped.channels.push_back({2, "ZDF", "ZDF", "Öffentlich-Rechtlich", {}, ""});
    grouped.channels.push_back({3, "RTL", "RTL", "Private", {}, ""});
    grouped.channels.push_back({4, "Unsorted", "Unsorted", "", {}, ""});
    grouped.InitializeGroups();
    grouped.Reset(now, 2);
    assert(grouped.GroupLabel() == "Alle Sender");
    assert(grouped.channels.size() == 4);
    grouped.CycleGroup();
    assert(grouped.GroupLabel() == "Öffentlich-Rechtlich");
    assert(grouped.channels.size() == 2 && grouped.channels[grouped.channel].number == 2);
    grouped.CycleGroup();
    assert(grouped.GroupLabel() == "Private");
    assert(grouped.channels.size() == 1 && grouped.channels[0].number == 3);
    grouped.CycleGroup();
    assert(grouped.GroupLabel() == "Weitere Sender");
    assert(grouped.channels.size() == 1);
    grouped.CycleGroup();
    assert(grouped.GroupLabel() == "Alle Sender" && grouped.channels.size() == 4);
    grouped.SelectGroup(2);
    assert(grouped.GroupLabel()=="Private"&&grouped.channels[0].number==3);
    grouped.SelectGroup(99);
    assert(grouped.GroupLabel()=="Private");
    grouped.SelectGroup(0);
    assert(grouped.channels[grouped.channel].number==3);
    assert(grouped.InGroup(grouped.channels[grouped.channel],2));

    ChannelSchedule schedule;
    const auto today=ChannelSchedule::Midnight(now);
    const auto tomorrow=ChannelSchedule::Midnight(today,1);
    const auto later=ChannelSchedule::Midnight(today,10);
    schedule.Reset({{1,today-1800,today+1800,"Cross midnight","","",false},
                    {2,tomorrow+3600,tomorrow+7200,"Tomorrow","","",false},
                    {3,later+3600,later+7200,"Beyond 7 days","","",false}},now);
    assert(schedule.days.size()==11 && schedule.day==0 && schedule.Selected()->id==1);
    schedule.MoveDay(1);
    assert(schedule.Selected()->id==2);
    schedule.MoveDay(1);
    assert(!schedule.Selected());
    schedule.MoveDay(8);
    assert(schedule.Selected()->id==3);
    schedule.MoveDay(1);
    assert(schedule.day==10);
    schedule.Reset({},now,later);
    assert(schedule.days.size()==1 && !schedule.Selected());

    // Refresh retains the selected channel, group, view, time window and event
    // even when new entries were inserted ahead of it or the channel renumbered.
    Timeline refresh;
    refresh.channels={{4,"One","","Group",{{11,now,now+3600,"Selected","","",false}},"native:one"},
                      {5,"Two","","Other",{},"native:two"}};
    refresh.InitializeGroups();refresh.Reset(now,4);refresh.CycleGroup();
    refresh.view=Timeline::View::Vertical;
    const auto window=refresh.visibleStart;
    Timeline incoming;
    incoming.channels={{8,"One","","Group",{{10,now-3600,now,"New previous","","",false},
                        {11,now,now+3600,"Updated", "", "",true}},"native:one"}};
    incoming.InitializeGroups();
    refresh.AdoptSnapshot(std::move(incoming));
    assert(refresh.GroupLabel()=="Group"&&refresh.view==Timeline::View::Vertical);
    assert(refresh.visibleStart==window&&refresh.channels[refresh.channel].number==8);
    assert(refresh.Selected()->id==11&&refresh.Selected()->title=="Updated"&&refresh.Selected()->timerScheduled);
    refresh.MarkTimer(10,now-3600);
    assert(refresh.channels[0].events[0].timerScheduled&&refresh.allChannels[0].events[0].timerScheduled);
    schedule.Reset({{1,now-3600,now-60,"Ended","","",false},{2,now+60,now+3600,"Upcoming","","",false}},now);
    assert(schedule.Selected()->id==2);
    schedule.AdoptSnapshot({{1,now-3600,now-60,"Ended","","",false},{3,now,now+60,"Inserted","","",false},
                            {2,now+60,now+3600,"Updated upcoming","","",false}},now);
    assert(schedule.Selected()->id==2&&schedule.Selected()->title=="Updated upcoming");

    // Real local calendar arithmetic across spring and autumn DST changes.
    setenv("TZ","Europe/Berlin",1);tzset();
    tm spring{};spring.tm_year=126;spring.tm_mon=2;spring.tm_mday=29;spring.tm_isdst=-1;
    const auto springDay=mktime(&spring);
    assert(ChannelSchedule::Midnight(springDay,1)-springDay==23*3600);
    tm autumn{};autumn.tm_year=126;autumn.tm_mon=9;autumn.tm_mday=25;autumn.tm_isdst=-1;
    const auto autumnDay=mktime(&autumn);
    assert(ChannelSchedule::Midnight(autumnDay,1)-autumnDay==25*3600);
    Timeline empty;
    empty.Reset(now, 1);
    empty.MoveChannel(1);
    empty.MoveEvent(1);
    empty.SetPage(1);
    assert(empty.Selected() == nullptr);
    return 0;
}
