#include "mediaplayer-service-v1.h"
#include "video_browser.h"
#include <vdr/player.h>
/*
 * VDR Suite OSD – first native Home screen.
 *
 * Draws real VDR EPG/recording data with a remote-only scrollable home.
 * This is not a cSkin replacement or an embedded HTML/video player.
 */
#include "navigation.h"
#include "weather_home.h"
#include "weather_artwork.h"
#include "music_home_native.h"
#include "photo_home_native.h"
#include "zapcache_selection.h"
#include "home_cache.h"
#include "home_perf.h"
#include <sys/resource.h>
#include "web_palette.h"
#include "sidebar_icons.h"
#include "settings_navigation.h"
#include "core_admin_client.h"
#include "pairing_dialog.h"
#include "core_admin_navigation.h"
#include "epg_timeline.h"
#include "pip_control.h"
#include "replay_pip_menu.h"
#include "recording_browser.h"
#include "photo_gallery.h"
#include "photo_carousel.h"
#include "logo_locator.h"
#include "genre_home_artwork.h"
#include "artwork_decode.h"
#include "screenshot.h"
#include "cinematic_home.h"
#include "scraper_detail.h"
#include "recording_detail_view.h"
#include "canonical_recording_skin.h"
#include "search_navigation.h"
#include "vendor/tvscraper/services.h"
#include "vendor/epgsearch/conflict-info.h"
#include "vendor/vdr-suite/SuiteBridgeNativeReplayEvidence.h"
#include <openssl/rand.h>

#include <vdr/channels.h>
#include <vdr/device.h>
#include <vdr/epg.h>
#include <vdr/font.h>
#include <vdr/menu.h>
#include <vdr/menuitems.h>
#include <vdr/config.h>
#include <vdr/osd.h>
#include <vdr/osdbase.h>
#include <vdr/plugin.h>
#include <vdr/recording.h>
#include <vdr/remote.h>
#include <vdr/timers.h>
#include <vdr/videodir.h>
#include <vdr/svdrp.h>
#include <vdr/status.h>

#include <algorithm>
#include <cstdlib>
#include <array>
#include <cstdio>
#include <cmath>
#include <chrono>
#include <future>
#include <functional>
#include <limits>
#include <memory>
#include <condition_variable>
#include <mutex>
#include <deque>
#include <thread>
#include <ctime>
#include <cstring>
#include <cstdint>
#include <strings.h>
#include <map>
#include <sstream>
#include <utility>
#include <string>
#include <vector>

static const char *VERSION = "0.9.70-dev";
static const char *DESCRIPTION = trNOOP("VDR Suite TV OSD");

namespace suiteosd { void RegisterSuiteSkin(); }

namespace {
constexpr tColor kBackground = suiteosd::webBackground;
constexpr tColor kSurface = suiteosd::webSurface;
constexpr tColor kCard = suiteosd::webCard;
constexpr tColor kCardAlt = suiteosd::webCardAlt;
constexpr tColor kFocus = suiteosd::webFocus;
constexpr tColor kHighlight = suiteosd::webSelection;
constexpr tColor kText = suiteosd::webText;
constexpr tColor kMuted = suiteosd::webMuted;
constexpr tColor kLine = suiteosd::webLine;

// Suite-OSD configuration is stored under the plugin owner in VDR setup.conf.
// This variable is loaded by SetupParse and written only through SetupStore.
int gLivePreviewEnabled = 1;
// Persisted through suiteosd.PhotoView: 0 = grid, 1 = carousel.
int gPhotoViewMode = 1;
int gWeatherSidebar=1,gWeatherRail=1;
char gCoreUrl[256] = "http://127.0.0.1:18080";
char gDeviceName[129] = "VDR Suite OSD";
std::mutex screenshotConfigMutex;
char gScreenshotDir[512]="/srv/pictures/screenshots";

std::mutex videoDirectoryMutex;
char gVideoDirectory[4096]="/srv/videos/Medien";

std::string videoDirectory()
{
    std::lock_guard<std::mutex> lock(videoDirectoryMutex);
    return gVideoDirectory;
}

bool setVideoDirectory(const char *value)
{
    if(!value)
        return false;

    const std::string path(value);

    if(path.size() >= sizeof(gVideoDirectory))
        return false;

    // Empty disables the media source.
    if(!path.empty()){
        const std::filesystem::path candidate(path);

        if(!candidate.is_absolute() ||
           candidate.lexically_normal() == "/")
            return false;

        for(const auto &part : candidate)
            if(part == "..")
                return false;

        if(path.find_first_of("\r\n") != std::string::npos)
            return false;
    }

    std::lock_guard<std::mutex> lock(videoDirectoryMutex);

    std::snprintf(gVideoDirectory,
        sizeof(gVideoDirectory), "%s", value);

    return true;
}


std::string screenshotDirectory(){
    std::lock_guard<std::mutex> lock(screenshotConfigMutex);
    return gScreenshotDir;
}
void setScreenshotDirectory(const char *value){
    std::lock_guard<std::mutex> lock(screenshotConfigMutex);
    std::snprintf(gScreenshotDir,sizeof(gScreenshotDir),"%s",value);
}
cString captureScreenshot(int &code){
    const auto directory=screenshotDirectory();
    auto *device=cDevice::PrimaryDevice();
    if(!device){code=550;return "Kein VDR-Ausgabegerät";}
    int size=0;
    std::unique_ptr<uchar,decltype(&std::free)> data(device->GrabImage(size,false),&std::free);
    if(!data||size<=0){code=550;return "Ausgabeplugin konnte kein Bildschirmbild liefern";}
    const auto rgb=suiteosd::ParseScreenshotPnm(data.get(),size_t(size));
    std::string error;
    const auto path=suiteosd::SaveScreenshotPng(directory,rgb,error);
    if(path.empty()){code=550;return error.c_str();}
    code=250;return path.c_str();
}
std::atomic<unsigned long> gProfileRevision{1};

// VDR must close the Home OSD before epgsearch constructs its own cOsdMenu.
// The main-loop plugin handoff consumes this one-shot selection.
enum class NativeEpgsearchMenu { None, Search, Conflicts };
NativeEpgsearchMenu pendingEpgsearchMenu=NativeEpgsearchMenu::None;
std::string pendingNativeRecording;

// One-shot UI handoff to VDR's actual timer editor. No second timer model;
// the saved navigation belongs only to the OSD being temporarily replaced.
struct EpgTimerReturn {
    suiteosd::Navigation navigation;
    suiteosd::Timeline timeline;
    suiteosd::ChannelSchedule schedule;
    std::string channelId;
    int channelNumber=0;
    uint32_t eventId=0;
    time_t eventStart=0;
    bool fromHero=false;
    bool editorPending=true;
};
std::unique_ptr<EpgTimerReturn> epgTimerReturn;

class SuiteNativeEpgTimerEditor final : public cMenuEditTimer {
    bool returnQueued=false;
public:
    SuiteNativeEpgTimerEditor(cTimer *timer,bool isNew):cMenuEditTimer(timer,isNew){}
    ~SuiteNativeEpgTimerEditor() override {
        if(!returnQueued)epgTimerReturn.reset();
    }
    eOSState ProcessKey(eKeys key) override {
        const auto state=cMenuEditTimer::ProcessKey(key);
        if(state==osBack||state==osEnd){
            // The native editor owns confirmation, folder selection, pattern,
            // remote peers and actual writes. Reopen Suite only after closing it.
            cMenuEditTimer::AddedTimer();
            returnQueued=cRemote::CallPlugin("suiteosd");
            return returnQueued?osEnd:state;
        }
        return state;
    }
};

cOsdObject *openNativeEpgTimerEditor(const EpgTimerReturn &request)
{
    LOCK_TIMERS_WRITE;
    LOCK_CHANNELS_READ;
    LOCK_SCHEDULES_READ;
    const cChannel *channel=nullptr;
    if(Channels){
        if(!request.channelId.empty()){
            for(const auto *ch=Channels->First();ch;ch=Channels->Next(ch)){
                if(ch->GroupSep())continue;
                const cString id=ch->GetChannelID().ToString();
                if(*id&&request.channelId==*id){channel=ch;break;}
            }
        }else channel=Channels->GetByNumber(request.channelNumber);
    }
    const auto *schedule=channel&&Schedules?Schedules->GetSchedule(channel):nullptr;
    const auto *event=schedule?schedule->GetEventById(request.eventId):nullptr;
    if(!event||event->StartTime()!=request.eventStart||event->EndTime()<=time(nullptr))return nullptr;
    Timers->SetExplicitModify();
    eTimerMatch match=tmNone;
    if(auto *existing=Timers->GetMatch(event,&match);existing&&match==tmFull)
        return new SuiteNativeEpgTimerEditor(existing,false);
    auto *timer=new cTimer(event);
    if(Setup.SVDRPPeering&&*Setup.SVDRPDefaultHost)timer->SetRemote(Setup.SVDRPDefaultHost);
    if(auto *existing=Timers->GetTimer(timer)){
        delete timer;
        return new SuiteNativeEpgTimerEditor(existing,false);
    }
    return new SuiteNativeEpgTimerEditor(timer,true);
}

bool nativeRecordingPresent(const std::string &path)
{
    if(path.empty())return false;
    LOCK_RECORDINGS_READ;
    return Recordings&&Recordings->GetByName(path.c_str());
}
bool queueNativeRecordingMenu(const std::string &path)
{
    if(!nativeRecordingPresent(path)||!cRemote::CallPlugin("suiteosd"))return false;
    pendingNativeRecording=path;
    return true;
}
const char *epgsearchMenuService(NativeEpgsearchMenu menu)
{
    return menu==NativeEpgsearchMenu::Search?"Epgsearch-searchmenu-v1.0":
        menu==NativeEpgsearchMenu::Conflicts?"Epgsearch-conflictmenu-v1.0":nullptr;
}
bool queueEpgsearchMenu(NativeEpgsearchMenu menu)
{
    auto *owner=cPluginManager::GetPlugin("epgsearch");
    const char *service=epgsearchMenuService(menu);
    if(!service||!owner||!owner->Service(service,nullptr))return false;
    if(!cRemote::CallPlugin("suiteosd"))return false;
    pendingEpgsearchMenu=menu;
    return true;
}

std::string deviceProfilePath()
{
    const char *dir = cPlugin::ConfigDirectory("suiteosd");
    return dir && *dir ? std::string(dir) + "/device-profiles.json" : "";
}
bool restoreDevice(suiteosd::CoreAdminClient &client)
{
    suiteosd::DeviceCredential credential;
    return suiteosd::loadDeviceProfile(deviceProfilePath(),client.origin(),credential) &&
           client.setDeviceCredential(credential);
}
std::string gReplayPersonSearch;
bool gReplayPipHomeRequested=false; // main-thread one-shot return to normal Suite Home

struct Programme {
    int channelNumber = 0;
    std::string channel;
    std::string title;
    std::string time;
    std::string description;
    int progress = 0;
    tEventID eventId = 0;
    time_t start = 0, end = 0;
    std::string subtitle;
    bool timerScheduled = false;
    std::string nativeChannelId;
};
struct Recording {
    std::string title;
    std::string baseName;
    std::string time;
    time_t start = 0;
    std::string fileName;
    std::string description;
};
struct RecordingMeta {
    std::string title;
    std::string episode;
    std::string release;
    std::string overview;
    std::vector<std::string> genres;
    int season = 0;
    int episodeNumber = 0;
    int runtime = 0;
    float rating = 0;
    suiteosd::Artwork artwork;
    // Exact local binding already confirmed by an authorized detail read.
    suiteosd::CoreSearchRecording verifiedRow;
    std::string posterArtworkId;
    bool artworkAttempted=false;
};
struct RecordingDetailImage {
    suiteosd::DetailMetadata metadata;
    suiteosd::Artwork fanart;
    suiteosd::Artwork poster;
    std::string status,posterArtworkId,fanartArtworkId;
    bool canonical=false,artworkAttempted=false,artworkComplete=false;
};
struct RecordingDetailReadback {
    std::string fileName;
    unsigned long generation=0;
    RecordingDetailImage image;
    suiteosd::CoreSearchRecording row;
    bool artworkOnly=false,artworkDenied=false;
    std::uint64_t cardCacheEpoch=0;
};

// Shared authenticated image transport. The interactive detail owner can
// present the validated metadata before this optional binary work completes.
bool readCanonicalImages(suiteosd::CoreAdminClient &client,const suiteosd::CoreSearchRecording &row,
        RecordingDetailImage &image,int pw,int ph,int fw,int fh,bool preview,
        const std::shared_ptr<std::atomic<bool>> &cancel)
{
    bool denied=false;image.artworkAttempted=true;
    std::string bytes;
    if(pw>0&&ph>0&&!cancel->load()){
        const auto status=client.publicRecordingArtwork(row,bytes,nullptr,{},nullptr,"poster",preview,image.posterArtworkId);
        if(status.ok)image.poster=suiteosd::LoadArtworkBytes(bytes,pw,ph);
        if(status.http==401||status.http==403)denied=true;
    }
    if(fw>0&&fh>0&&!denied&&!cancel->load()){
        const auto status=client.publicRecordingArtwork(row,bytes,nullptr,{},nullptr,"fanart",preview,image.fanartArtworkId);
        if(status.ok){
            image.fanart=suiteosd::LoadArtworkBytes(bytes,fw,fh);
            if(preview)image.fanart=suiteosd::CoverHomePoster(std::move(image.fanart),fw,fh,0,suiteosd::webCard);
            else{suiteosd::ExpandArtwork(image.fanart,fw,fh);suiteosd::FadeArtwork(image.fanart,kBackground);}
        }
        if(status.http==401||status.http==403)denied=true;
    }
    image.artworkComplete=true;
    return denied;
}

// One canonical reader for local recording cards, details and replay Info.
// Search discovers candidates; the backend-qualified equality proof is the
// only authority for binding one to a native recording.
RecordingDetailReadback readCanonicalRecording(const Recording &rec,
        const suiteosd::CoreSearchRecording &known,const std::string &origin,const std::string &profile,
        int pw,int ph,int fw,int fh,bool preview,unsigned long generation,
        const std::shared_ptr<std::atomic<bool>> &cancel)
{
    RecordingDetailReadback result;result.fileName=rec.fileName;result.generation=generation;
    auto &image=result.image;image.metadata.title=rec.baseName;image.metadata.overview=rec.description;
    image.status="VDR-Aufnahmedaten · Suite-Metadaten nicht verfügbar";
    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
    if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
    suiteosd::CoreSearchRecording matched;suiteosd::CoreSearchEvent detail;
    const std::vector<std::string> exact{rec.fileName};
    bool denied=false,unavailable=false;
    std::set<std::pair<std::string,std::string>> inspected;
    auto match=[&](const suiteosd::CoreSearchRecording &row){
        if(cancel->load()||row.id.empty()||(!rec.fileName.empty()&&row.backendId!="default"))return false;
        // A search page can repeat candidates while the backend is changing.
        // Never request the same exact proof again during this resolution.
        if(!inspected.emplace(row.backendId,row.id).second)return false;
        suiteosd::CoreSearchEvent read;
        const auto status=client.publicRecordingDetail(row,read,!rec.fileName.empty());
        if(status.http==401||status.http==403)denied=true;
        if(!status.ok&&(status.http==0||status.http==503))unavailable=true;
        if(!status.ok||(!rec.fileName.empty()&&suiteosd::matchNativeRecording(row,read.nativeMatchProof,exact)!=rec.fileName))return false;
        matched=row;detail=std::move(read);return true;
    };
    if(!match(known)&&!denied&&!unavailable&&!rec.fileName.empty()){
        const auto query=rec.baseName;
        if(query.size()>=2&&query.size()<=240)for(int offset=0;!cancel->load()&&!denied&&!unavailable;){
            suiteosd::CoreGlobalSearch page;
            if(!client.publicSearch("default",query,false,30,offset,page).ok)break;
            const auto before=inspected.size();
            for(const auto &row:page.recordings){if(match(row)||denied||unavailable)break;}
            if(!matched.id.empty()||!page.recordingHasMore||page.recordings.empty()||unavailable)break;
            if(inspected.size()==before){
                suiteosd::homeTrace("canonical_search_no_progress");
                break;
            }
            if(offset>1000000-30)break;
            offset+=30;
        }
    }
    if(cancel->load()||matched.id.empty())return result;
    image.canonical=true;image.metadata=std::move(detail.recordingMetadata);
    image.status=suiteosd::MetadataStatus(image.metadata);
    result.row=matched;
    image.posterArtworkId=detail.posterArtworkId;image.fanartArtworkId=detail.fanartArtworkId;
    if((pw>0&&ph>0)||(fw>0&&fh>0))
        denied=readCanonicalImages(client,matched,image,pw,ph,fw,fh,preview,cancel);
    if(denied){
        image={};result.row={};image.metadata.title=rec.baseName;image.metadata.overview=rec.description;
        image.status="VDR-Aufnahmedaten · Suite-Metadaten nicht verfügbar";
    }
    return result;
}

struct Snapshot {
    Programme live;
    Programme liveNext;
    std::vector<Programme> now;
    std::vector<Programme> next;
    std::vector<Recording> recordings;
};

std::string formatTime(time_t t)
{
    char buf[16] = {};
    struct tm tmValue;
    if (localtime_r(&t, &tmValue))
        strftime(buf, sizeof(buf), "%H:%M", &tmValue);
    return buf;
}

std::string recordingDate(time_t t)
{
    if (!t) return "";
    char buf[64] = {};
    tm value{};
    if (localtime_r(&t,&value)) strftime(buf,sizeof(buf),"%d.%m.%Y %H:%M",&value);
    return buf;
}

std::string eventTime(const cEvent *event)
{
    if (!event)
        return "";
    return formatTime(event->StartTime()) + " – " + formatTime(event->EndTime());
}

Programme fromEvent(const cChannel *ch, const cEvent *event)
{
    Programme p;
    p.channelNumber = ch->Number();
    p.channel = ch->Name() ? ch->Name() : "";
    const cString nativeId=ch->GetChannelID().ToString();
    if(*nativeId)p.nativeChannelId=*nativeId;
    p.title = event && event->Title() ? event->Title() : "Keine Programminformation";
    p.time = eventTime(event);
    if (event) { p.eventId=event->EventID(); p.start=event->StartTime(); p.end=event->EndTime();
        p.subtitle=event->ShortText()?event->ShortText():""; }
    p.description = event && event->Description() ? event->Description() : "";
    if (event && event->Duration() > 0) {
        const time_t now = time(nullptr);
        p.progress = std::clamp(int(100 * (now - event->StartTime()) / event->Duration()), 0, 100);
    }
    return p;
}

Snapshot readVdrSnapshot(bool prime=false,int liveOverride=0)
{
    suiteosd::SlowScope slow("SNAPSHOT","native_snapshot");
    Snapshot snapshot;
    // Copy strings while holding the authoritative VDR read locks.
    // No cChannel/cEvent/cRecording pointers escape this function.
    {
        // Same lock order as native timer creation: timers, channels, schedules.
        suiteosd::SlowLockScope timing("snapshot_epg_acquire","snapshot_epg_held");
        LOCK_TIMERS_READ;
        LOCK_CHANNELS_READ;
        LOCK_SCHEDULES_READ;
        timing.acquired();
        auto programme=[&](const cChannel *ch,const cEvent *event){
            auto p=fromEvent(ch,event);
            eTimerMatch match=tmNone;
            p.timerScheduled=event&&Timers&&Timers->GetMatch(event,&match)&&match==tmFull;
            return p;
        };
        const int liveNumber = liveOverride?liveOverride:cDevice::CurrentChannel();
        if (Channels) {
            for (const cChannel *ch = Channels->First(); ch; ch = Channels->Next(ch)) {
                if (ch->GroupSep() || ch->Number() <= 0)
                    continue;
                if(prime&&snapshot.now.size()>=12&&ch->Number()!=liveNumber)continue;
                const cSchedule *schedule = Schedules ? Schedules->GetSchedule(ch) : nullptr;
                const cEvent *now = schedule ? schedule->GetPresentEvent() : nullptr;
                const cEvent *next = schedule ? schedule->GetFollowingEvent() : nullptr;
                Programme current = programme(ch, now);
                if (liveNumber > 0 && ch->Number() == liveNumber) {
                    snapshot.live = current;
                    snapshot.liveNext = programme(ch, next);
                }
                // Keep VDR channel order and expose the complete rail;
                // horizontal navigation pages through every channel.
                if(!prime||snapshot.now.size()<12||ch->Number()==liveNumber){snapshot.now.push_back(current);
                snapshot.next.push_back(programme(ch, next));}
            }
        }
    }
    {
        suiteosd::SlowLockScope timing("snapshot_recordings_acquire","snapshot_recordings_held");
        LOCK_RECORDINGS_READ;
        timing.acquired();
        if (Recordings) {
            for (const cRecording *rec = Recordings->First(); rec; rec = Recordings->Next(rec)) {
                Recording r;
                if(prime){
                    r.start=rec->Start();r.fileName=rec->FileName()?rec->FileName():"";
                    if(snapshot.recordings.size()<6)snapshot.recordings.push_back(std::move(r));
                    else {auto oldest=std::min_element(snapshot.recordings.begin(),snapshot.recordings.end(),[](const auto &a,const auto &b){return a.start<b.start;});if(r.start>oldest->start)*oldest=std::move(r);}
                    continue;
                }
                r.title = rec->Name() ? rec->Name() : "";
                cString baseName = rec->BaseName();
                r.baseName = *baseName ? *baseName : r.title;
                r.start = rec->Start();
                r.time = formatTime(r.start);
                r.fileName = rec->FileName() ? rec->FileName() : "";
                if (rec->Info() && rec->Info()->Description())
                    r.description = rec->Info()->Description();
                snapshot.recordings.push_back(std::move(r));
            }
        }
    }
    std::stable_sort(snapshot.recordings.begin(),snapshot.recordings.end(),[](const Recording &a,const Recording &b){return a.start>b.start;});
    return snapshot;
}


suiteosd::Timeline ReadNativeTimeline(time_t retainedBase=0)
{
    suiteosd::Timeline timeline;
    const time_t now = time(nullptr);
    const int tunedChannel = cDevice::CurrentChannel();
    const auto lower=retainedBase?std::min(retainedBase,now-3600):now-3600;
    const auto upper=retainedBase?std::max(retainedBase+2*suiteosd::Timeline::kPageSeconds,now+49*3600):now+49*3600;
    // Read and copy actual schedules. cChannel and cEvent pointers never
    // escape VDR's read lock or enter the EPG navigation model.
    {
        LOCK_TIMERS_READ;
        LOCK_CHANNELS_READ;
        LOCK_SCHEDULES_READ;
        if (Channels) {
            std::string currentGroup = "Weitere Sender";
            for (const cChannel *channel = Channels->First(); channel;
                 channel = Channels->Next(channel)) {
                if (channel->GroupSep()) {
                    currentGroup = channel->Name() ? channel->Name() : "";
                    if (currentGroup.empty()) currentGroup = "Weitere Sender";
                    continue;
                }
                if (channel->Number() <= 0) continue;
                suiteosd::TimelineChannel row;
                row.number = channel->Number();
                row.name = channel->Name() ? channel->Name() : "";
                row.shortName = channel->ShortName(true) ? channel->ShortName(true) : "";
                row.group = currentGroup;
                const cString nativeId=channel->GetChannelID().ToString();
                if(*nativeId)row.nativeId=*nativeId;
                const cSchedule *schedule = Schedules ?
                    Schedules->GetSchedule(channel) : nullptr;
                if (schedule) {
                    for (const cEvent *event = schedule->Events()->First();
                         event; event = schedule->Events()->Next(event)) {
                        if (event->EndTime() <= lower)
                            continue;
                        if (event->StartTime() >= upper)
                            break;
                        if (event->EndTime() <= event->StartTime())
                            continue;
                        suiteosd::TimelineEvent e;
                        e.id = event->EventID();
                        e.start = event->StartTime();
                        e.end = event->EndTime();
                        e.title = event->Title() ? event->Title() : "";
                        e.subtitle = event->ShortText() ? event->ShortText() : "";
                        e.description = event->Description() ? event->Description() : "";
                        eTimerMatch match=tmNone;
                        e.timerScheduled=Timers&&Timers->GetMatch(event,&match)&&match==tmFull;
                        row.events.push_back(std::move(e));
                    }
                }
                timeline.channels.push_back(std::move(row));
            }
        }
    }
    timeline.InitializeGroups();
    timeline.Reset(now, tunedChannel);
    return timeline;
}

// Full available EPG for one selected native channel, not all channels/days.
std::vector<suiteosd::TimelineEvent> ReadChannelSchedule(int number, time_t today)
{
    std::vector<suiteosd::TimelineEvent> result;
    LOCK_TIMERS_READ;
    LOCK_CHANNELS_READ;
    LOCK_SCHEDULES_READ;
    const auto *channel = Channels ? Channels->GetByNumber(number) : nullptr;
    const auto *schedule = channel && Schedules ? Schedules->GetSchedule(channel) : nullptr;
    if (schedule) for (const auto *e = schedule->Events()->First(); e; e = schedule->Events()->Next(e)) {
        if (e->EndTime() <= today || e->EndTime() <= e->StartTime()) continue;
        eTimerMatch match = tmNone;
        const bool timer = Timers && Timers->GetMatch(e,&match) && match == tmFull;
        result.push_back({e->EventID(), e->StartTime(), e->EndTime(),
            e->Title()?e->Title():"",e->ShortText()?e->ShortText():"",
            e->Description()?e->Description():"",timer});
    }
    return result;
}

const std::array<const char *, suiteosd::Navigation::kSidebarItems> kSidebar = {{
    "Home", "Live-TV", "EPG", "Aufnahmen", "Timer",
    "Suchtimer", "HbbTV", "Teletext", "Bilder",
    "Einstellungen", "Musik", "Suche", "VDR-Menü", "Videothek"
}};


// This is the menu VDR asks for through cControl::GetInfo() when Info is
// pressed during replay. It displays canonical Suite data but leaves the
// playback engine and transport keys entirely with cReplayControl.
class NativeHomeCache;
struct PortraitReadback {
    unsigned long serial=0;
    std::string key;
    suiteosd::Artwork image;
    bool denied=false;
};

PortraitReadback readRecordingPortrait(unsigned long serial,const std::string &key,
        const std::string &id,const suiteosd::CoreSearchRecording &recording,
        const std::string &origin,const std::string &profile,
        const std::shared_ptr<std::atomic<bool>> &cancel,int w,int h)
{
    PortraitReadback result;result.serial=serial;result.key=key;
    try{
        suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
        if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
        std::string bytes;
        const auto status=client.publicRecordingArtwork(recording,bytes,nullptr,{},nullptr,{},false,id);
        result.denied=status.http==401||status.http==403;
        if(status.ok&&!cancel->load())result.image=suiteosd::LoadArtworkBytes(bytes,w,h);
    }catch(const std::exception &){}
    return result;
}

template<class T> void retireRecordingDetail(NativeHomeCache *,suiteosd::DispatchFuture<T>);
class cSuiteReplayInfo final : public cOsdObject {
    NativeHomeCache *owner;
    std::optional<suiteosd::NativeReplayPosition> openedReplayPosition;
    Recording recordingIdentity;
    suiteosd::DispatchFuture<RecordingDetailReadback> readJob;
    suiteosd::DispatchFuture<PortraitReadback> portraitJob;
    suiteosd::DispatchFuture<PortraitReadback> galleryJob;
    std::shared_ptr<std::atomic<bool>> galleryCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::Artwork galleryImage;
    bool galleryOpen=false,galleryDenied=false;
    int galleryIndex=0;
    std::string galleryAttempt,galleryNotice;
    suiteosd::CoreSearchRecording canonicalRow;
    std::string portraitOrigin,portraitProfile;
    bool portraitDenied=false;
    std::shared_ptr<std::atomic<bool>> cancel=std::make_shared<std::atomic<bool>>(false);
    std::string sourceStatus;
    cOsd *view = nullptr;
    cFont *titleFont = nullptr;
    cFont *bodyFont = nullptr;
    cFont *smallFont = nullptr;
    int width = 1600, height = 900;
    std::string title, episode, overview, release, genres;
    std::string fanartPath, posterPath;
    suiteosd::DetailMetadata detail;
    suiteosd::CreditNavigation castNav;
    std::map<std::string, suiteosd::Artwork> castCache;
    suiteosd::Artwork heroFanart, heroPoster;
    std::string recorded;
    int descriptionScroll = 0;
    int runtime = 0;
    int season = 0, episodeNumber = 0;
    float rating = 0;

    int X(int x) const { return x * width / 1600; }
    int Y(int y) const { return y * height / 900; }
    void box(int x0, int y0, int x1, int y1, tColor color)
    {
        if (view) view->DrawRectangle(X(x0), Y(y0), X(x1), Y(y1), color);
    }
    void label(int x, int y, const std::string &s, const cFont *font,
               tColor fg = kText, int max = 0)
    {
        if (view && font && !s.empty())
            view->DrawText(X(x), Y(y), s.c_str(), fg, clrTransparent,
                           font, max ? X(max) : 0);
    }
    void artwork(const std::string &path, int x, int y, int w, int h)
    {
        if (!view || path.empty()) return;
        suiteosd::Artwork image = suiteosd::LoadArtwork(path, X(w), Y(h));
        if (!image.valid()) return;
        cImage osdImage(cSize(image.width, image.height), image.argb.data());
        view->DrawImage(cPoint(X(x) + (X(w) - image.width) / 2,
                               Y(y) + (Y(h) - image.height) / 2), osdImage);
    }

    void requestPortrait()
    {
        if(portraitDenied||portraitJob.valid()||canonicalRow.id.empty()||cancel->load())return;
        std::set<std::string> visible;
        const int end=std::min(int(detail.people.size()),castNav.first+suiteosd::CreditNavigation::visible);
        for(int i=castNav.first;i<end;++i)
            if(!detail.people[i].portraitArtworkId.empty())visible.insert("api:"+detail.people[i].portraitArtworkId);
        for(int i=castNav.first;i<end;++i){
            const auto id=detail.people[i].portraitArtworkId,key="api:"+id;
            if(id.empty()||castCache.count(key))continue;
            if(castCache.size()>=24){
                for(auto it=castCache.begin();it!=castCache.end();++it)
                    if(!visible.count(it->first)){castCache.erase(it);break;}
            }
            const auto stopped=cancel;
            const int w=std::min(1024,X(88)),h=std::min(1024,Y(126));
            try{
                portraitJob=suiteosd::dispatchAsync("replay_portrait_submit",
                    [key,id,row=canonicalRow,origin=portraitOrigin,profile=portraitProfile,stopped,w,h]{
                        return readRecordingPortrait(0,key,id,row,origin,profile,stopped,w,h);
                    },stopped);
            }catch(const std::exception &){castCache[key]={};}
            break;
        }
    }

    void closeGallery()
    {
        galleryOpen=false;galleryCancel->store(true);
        retireRecordingDetail(owner,std::move(galleryJob));
        galleryImage={};galleryAttempt.clear();galleryNotice.clear();
    }
    void requestGalleryImage()
    {
        if(!galleryOpen||galleryDenied||galleryJob.valid()||canonicalRow.id.empty()||
           detail.gallery.empty())return;
        const auto id=detail.gallery[galleryIndex].id;
        if(id.empty()||galleryAttempt==id)return;
        galleryAttempt=id;galleryNotice="Bild wird geladen …";
        const int w=std::min(1024,X(1420)),h=std::min(1024,Y(600));
        const auto stopped=galleryCancel;
        try{
            galleryJob=suiteosd::dispatchAsync("replay_gallery_submit",
                [id,row=canonicalRow,origin=portraitOrigin,profile=portraitProfile,stopped,w,h]{
                    auto result=readRecordingPortrait(0,id,id,row,origin,profile,stopped,w,h);
                    if(!stopped->load())suiteosd::ExpandArtwork(result.image,w,h);
                    return result;
                },stopped);
        }catch(const std::exception &){galleryNotice="Bild konnte nicht geladen werden";}
    }
    void renderGallery()
    {
        requestGalleryImage();
        box(0,0,1599,899,kBackground);box(0,0,1599,77,kSurface);
        label(36,25,"VDR Suite",bodyFont,kText,225);
        label(286,25,"WIEDERGABE / AUFNAHMEBILDER",bodyFont,kMuted,1100);
        label(90,105,detail.title.empty()?title:detail.title,titleFont,kText,1420);
        if(!galleryDenied&&!detail.gallery.empty()){
            const auto &item=detail.gallery[galleryIndex];
            label(90,170,item.label+" · "+std::to_string(galleryIndex+1)+" / "+
                std::to_string(detail.gallery.size()),bodyFont,kMuted,1420);
            if(galleryImage.valid()){
                cImage image(cSize(galleryImage.width,galleryImage.height),galleryImage.argb.data());
                view->DrawImage(cPoint(X(90)+(X(1420)-galleryImage.width)/2,
                                       Y(215)+(Y(600)-galleryImage.height)/2),image);
            }
        }
        label(90,780,galleryNotice,bodyFont,kFocus,1420);
        label(90,837,"Links/Rechts: Bilder · Blau: Neu laden · Zurück: Details",bodyFont,kText,1420);
        {suiteosd::SlowScope flush("FLUSH","replay_gallery");view->Flush();}
    }
    void openGallery()
    {
        closeGallery();galleryCancel=std::make_shared<std::atomic<bool>>(false);
        galleryOpen=true;galleryIndex=0;
        galleryNotice=detail.gallery.empty()?"Keine weiteren Bilder verfügbar":"Bild wird geladen …";
        requestGalleryImage();
    }
    bool finishGalleryImage()
    {
        if(!galleryJob.valid()||galleryJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=galleryJob.get();
            if(result.denied){
                galleryDenied=true;galleryImage={};detail.gallery.clear();
                galleryNotice="Bildzugriff nicht autorisiert";
            }else if(!detail.gallery.empty()&&result.key==detail.gallery[galleryIndex].id){
                galleryImage=std::move(result.image);
                galleryNotice=galleryImage.valid()?"":"Bild nicht verfügbar";
                galleryAttempt=result.key;
            }else galleryAttempt.clear();
        }catch(const std::exception &){galleryNotice="Bild konnte nicht geladen werden";}
        return galleryOpen;
    }
    void galleryKey(eKeys base)
    {
        if(base==kBack||base==kInfo||base==k3||base==kOk)closeGallery();
        else if(!galleryDenied&&!detail.gallery.empty()){
            if(base==kLeft||base==kRight){
                const int next=suiteosd::NextDetailArtworkIndex(galleryIndex,int(detail.gallery.size()),base==kLeft?-1:1);
                if(next!=galleryIndex){
                    galleryIndex=next;galleryImage={};galleryAttempt.clear();galleryNotice="Bild wird geladen …";
                }
            }else if(base==kBlue&&!galleryJob.valid())galleryAttempt.clear();
        }
    }

public:
    explicit cSuiteReplayInfo(const cRecording *recording,NativeHomeCache *cache,
        std::optional<suiteosd::NativeReplayPosition> position={}):owner(cache),openedReplayPosition(position)
    {
        // Caller holds LOCK_RECORDINGS_READ. Copy everything before it ends.
        if (!recording) return;
        recorded = recordingDate(recording->Start());
        cString baseName = recording->BaseName();
        title = *baseName ? *baseName : (recording->Name() ? recording->Name() : "");
        if (recording->Info()) {
            if (recording->Info()->Title())
                title = recording->Info()->Title();
            if (recording->Info()->ShortText())
                episode = recording->Info()->ShortText();
            if (recording->Info()->Description())
                overview = recording->Info()->Description();
        }
        recordingIdentity.fileName=recording->FileName()?recording->FileName():"";
        recordingIdentity.baseName=*baseName?*baseName:title;
        recordingIdentity.start=recording->Start();recordingIdentity.description=overview;
        detail.title=title;detail.episode=episode;detail.overview=overview;
    }

    ~cSuiteReplayInfo() override
    {
        suiteosd::SlowScope slow("MENU","replay_info_close",50000);
        cancel->store(true);retireRecordingDetail(owner,std::move(readJob));
        retireRecordingDetail(owner,std::move(portraitJob));
        closeGallery();
        delete view;
        delete titleFont;
        delete bodyFont;
        delete smallFont;
    }
    void Show() override
    {
        suiteosd::SlowScope slow("MENU","replay_info_open");
        width = cOsd::OsdWidth();
        height = cOsd::OsdHeight();
        view = cOsdProvider::NewOsd(cOsd::OsdLeft(), cOsd::OsdTop());
        if (!view) return;
        const tArea full = {0, 0, width - 1, height - 1, 32};
        if (view->SetAreas(&full, 1) != oeOk) {
            delete view;
            view = nullptr;
            esyslog("suiteosd: TrueColor OSD unavailable for replay Info");
            return;
        }
        titleFont = cFont::CreateFont("Sans:Bold", std::max(20, Y(49)));
        bodyFont = cFont::CreateFont("Sans", std::max(14, Y(24)));
        smallFont = cFont::CreateFont("Sans", std::max(12, Y(19)));
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        portraitOrigin=origin;portraitProfile=profile;
        const auto rec=recordingIdentity;auto stopped=cancel;
        const int pw=std::min(1024,X(262)),ph=std::min(1024,Y(402)),fw=std::min(1024,X(1050)),fh=std::min(1024,Y(500));
        sourceStatus="Suite-Metadaten werden geladen …";detail.loading=true;
        readJob=suiteosd::dispatchAsync("replay_submit",[rec,origin,profile,pw,ph,fw,fh,stopped]{
            return readCanonicalRecording(rec,{},origin,profile,pw,ph,fw,fh,false,0,stopped);
        },stopped);
        if(detail.title.empty()) detail.title=title;
        if(detail.episode.empty()) detail.episode=episode;
        Render();
    }
    void Render()
    {
        suiteosd::SlowScope slow("RENDER","replay_info",50000);
        if (!view) return;
        if(galleryOpen){renderGallery();return;}
        requestPortrait();
        box(0,0,1599,899,kBackground);
        box(0,0,1599,77,kSurface);
        label(36,25,"VDR Suite",bodyFont,kText,225);
        label(286,25,sourceStatus.empty()?"WIEDERGABE / AUFNAHMEINFO":sourceStatus,bodyFont,kMuted,openedReplayPosition?700:1100);
        if(openedReplayPosition){
            // Snapshot at Info entry, not a second playback timer.
            const auto clock=[](int seconds){
                char value[32];std::snprintf(value,sizeof(value),"%d:%02d:%02d",seconds/3600,(seconds/60)%60,seconds%60);
                return std::string(value);
            };
            label(1010,25,clock(openedReplayPosition->positionSeconds)+" / "+
                clock(openedReplayPosition->durationSeconds),smallFont,kText,400);
        }
        label(1430,25,formatTime(time(nullptr)),bodyFont);
        suiteosd::DrawRecordingHero(view,width,height,titleFont,bodyFont,smallFont,
            detail,title,recorded,overview,heroFanart,heroPoster,descriptionScroll,&castNav,castCache,
            true,detail.loading);
        box(17,817,1580,889,kSurface);
        label(56,837,castNav.active ? "OK: Person suchen · Links/Rechts: Auswahl" :
              "OK / Info / Zurück: Wiedergabe · 9: PiP",bodyFont,kFocus,820);
        label(925,837,castNav.active ? "Hoch / Zurück: Details" :
              (detail.gallery.empty()?"Runter / Blau: Personen":"Blau: Personen · 3: Bilder"),bodyFont,kText,610);
        {suiteosd::SlowScope flush("FLUSH","replay_info");view->Flush();}
    }
    bool NeedsFastResponse() override {return cOsdObject::NeedsFastResponse()||suiteosd::fastDispatch(readJob.valid()||portraitJob.valid()||galleryJob.valid());}
    eOSState ProcessKey(eKeys key) override
    {
        const eKeys base = static_cast<eKeys>(key & ~k_Repeat);
        suiteosd::SlowScope slow("KEY",base==kNone?"replay_idle":"replay_key");
        if(readJob.valid()&&readJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{auto result=readJob.get();sourceStatus=result.image.status;
                if(result.image.canonical)canonicalRow=std::move(result.row);
                detail=std::move(result.image.metadata);heroPoster=std::move(result.image.poster);heroFanart=std::move(result.image.fanart);
                if(!detail.overview.empty())overview=detail.overview;
                castNav.Reconcile(int(detail.people.size()));
            }catch(const std::exception &){detail.loading=false;sourceStatus="Suite-Metadaten nicht verfügbar";}
            Render();
        }
        if(portraitJob.valid()&&portraitJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto result=portraitJob.get();
                if(result.denied){portraitDenied=true;castCache.clear();}
                else castCache[result.key]=std::move(result.image);
            }catch(const std::exception &){portraitDenied=true;}
            Render();
        }
        const bool galleryChanged=finishGalleryImage();
        if(galleryOpen){
            if(base!=kNone){galleryKey(base);Render();}
            else if(galleryChanged)Render();
            return osContinue;
        }
        if(base==k3&&!detail.gallery.empty()&&!galleryDenied){openGallery();Render();return osContinue;}
        if (castNav.active) {
            if (base == kOk && castNav.selected >= 0 && castNav.selected < int(detail.people.size())) {
                if (cRemote::CallPlugin("suiteosd")) {
                    gReplayPersonSearch = detail.people[castNav.selected].name;
                    return osBack;
                }
            } else if (base == kBack || base == kUp || base == kInfo) castNav.Close();
            else if (base == kLeft || base == kRight)
                castNav.Move(base == kLeft ? -1 : 1, int(detail.people.size()));
            else return osContinue;
            Render();
            return osContinue;
        }
        if(base==k9){
            if(key&k_Repeat)return osContinue;
            if(cRemote::CallPlugin("suiteosd"))return osBack;
            Skins.QueueMessage(mtWarning,"PiP-Menü konnte nicht geöffnet werden");
            return osContinue;
        }
        if ((base == kDown || base == kBlue) && !detail.people.empty()) {
            castNav.Open(); Render(); return osContinue;
        }
        if (base == kLeft || base == kRight) {
            const auto lines = suiteosd::HeroLines(suiteosd::RecordingDetailText(detail,overview),bodyFont,X(suiteosd::kHeroTextWidth));
            descriptionScroll=std::clamp(descriptionScroll+(base==kLeft?-1:1),0,
                std::max(0,int(lines.size())-suiteosd::kHeroTextRows));
            Render();
            return osContinue;
        }
        return base == kOk || base == kBack || base == kInfo ? osBack : osContinue;
    }
};

struct NativeReplayBaseline {
    suiteosd::CoreSearchRecording row;
    suiteosd::CoreRecordingProgress progress;
    suiteosd::DeviceCredential credential;
    std::string operationId;
};

class NativeReplayHistory {
    NativeHomeCache *owner;
    const std::string nativePath;
    const unsigned long historyProfileRevision;
    Recording recording;
    suiteosd::CoreSearchRecording known;
    bool started=false;
    std::optional<suiteosd::NativeReplayPosition> terminalPosition;
    std::shared_ptr<std::atomic<bool>> historyCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::DispatchFuture<NativeReplayBaseline> baselineJob;
    void startHistory(const Recording &recording,const suiteosd::CoreSearchRecording &known)
    {
        auto *bridge=cPluginManager::GetPlugin("suitebridge");
        using namespace vdrsuite::agent::native_replay;
        if(!bridge||!bridge->Service(ServiceId,nullptr)){
            isyslog("suiteosd: native replay history unavailable: suitebridge evidence service missing");return;
        }
        if(recording.fileName.empty())return;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const auto revision=historyProfileRevision;
        auto cancel=historyCancel;
        try {
            baselineJob=suiteosd::dispatchAsync("native_replay_history_read",[recording,known,origin,profile,revision,cancel]{
                NativeReplayBaseline result;
                suiteosd::DeviceCredential credential;
                if(cancel->load()||gProfileRevision.load()!=revision)return result;
                if(!suiteosd::loadDeviceProfile(profile,origin,credential)){
                    isyslog("suiteosd: native replay history unavailable: device profile");return result;
                }
                // Reuse the canonical exact native-match reader, without artwork.
                auto canonical=readCanonicalRecording(recording,known,origin,profile,0,0,0,0,false,0,cancel);
                suiteosd::CoreAdminClient client(origin);
                if(cancel->load()||gProfileRevision.load()!=revision)return NativeReplayBaseline{};
                if(!canonical.image.canonical){
                    isyslog("suiteosd: native replay history unavailable: canonical recording match");return NativeReplayBaseline{};
                }
                if(!client.setDeviceCredential(credential)){
                    isyslog("suiteosd: native replay history unavailable: device credential");return NativeReplayBaseline{};
                }
                const auto status=client.publicRecordingProgress(canonical.row,result.progress);
                if(!status.ok||result.progress.playbackAccountRevision<0){
                    isyslog("suiteosd: native replay history unavailable: progress baseline HTTP %ld account_revision=%d",
                        status.http,int(result.progress.playbackAccountRevision>=0));return NativeReplayBaseline{};
                }
                unsigned char nonce[16];
                if(RAND_bytes(nonce,sizeof(nonce))!=1)return NativeReplayBaseline{};
                static constexpr char hex[]="0123456789abcdef";
                result.operationId="native_";
                for(unsigned char b:nonce){result.operationId+=hex[b>>4];result.operationId+=hex[b&15];}
                result.row=std::move(canonical.row);result.credential=std::move(credential);
                return result;
            },cancel);
        }catch(const std::exception &){suiteosd::homeTrace("native_replay_history_read_failed");}
    }
    bool commitHistory()
    {
        using namespace vdrsuite::agent::native_replay;
        const auto &position=terminalPosition;
        const bool current=gProfileRevision.load()==historyProfileRevision;
        const bool valid=baselineJob.valid();
        const bool ready=valid&&baselineJob.wait_for(std::chrono::seconds(0))==std::future_status::ready;
        switch(suiteosd::NativeReplayWriteState(position,current,valid,ready)){
        case suiteosd::NativeReplayWriteDecision::Wait:return false;
        case suiteosd::NativeReplayWriteDecision::Discard:cancel();return true;
        case suiteosd::NativeReplayWriteDecision::Ready:break;
        }
        try {
            auto baseline=baselineJob.get();
            if(baseline.row.id.empty()||baseline.operationId.empty())return true;
            auto *bridge=cPluginManager::GetPlugin("suitebridge");
            Observation sample{baseline.credential.deviceId,baseline.row.backendId,baseline.row.id,
                nativePath,baseline.operationId,position->positionSeconds,position->durationSeconds,
                baseline.progress.revision,baseline.progress.playbackAccountRevision};
            std::string payload;
            if(!bridge||!encode(sample,payload)){
                isyslog("suiteosd: native replay history not written: evidence unavailable");return true;
            }
            ServiceData data;data.payload=payload.data();data.payloadBytes=payload.size();
            if(!bridge->Service(ServiceId,&data)){
                isyslog("suiteosd: native replay history not written: evidence rejected");return true;
            }
            const auto revision=historyProfileRevision;
            auto write=suiteosd::dispatchAsync("native_replay_history_write",[baseline=std::move(baseline),observed=*position,revision]{
                if(gProfileRevision.load()!=revision)return;
                suiteosd::CoreAdminClient client(baseline.credential.origin);
                if(!client.setDeviceCredential(baseline.credential))return;
                const auto status=client.commitNativeRecordingProgress(baseline.row,baseline.progress,observed,baseline.operationId);
                // A failed/uncertain write is never blindly retried. No title,
                // native path, token or account identity is written to the log.
                if(status.ok){suiteosd::homeTrace("native_replay_history_confirmed");isyslog("suiteosd: native replay history confirmed");}
                else esyslog("suiteosd: native replay history not confirmed (HTTP %ld) code=%s",
                    status.http,status.nativeReplayDiagnosticCode());
            });
            retireRecordingDetail(owner,std::move(write));
        }catch(const std::exception &){esyslog("suiteosd: native replay history dispatch failed");}
        return true;
    }
public:
    NativeReplayHistory(NativeHomeCache &cache,Recording rec,unsigned long revision)
        :owner(&cache),nativePath(rec.fileName),historyProfileRevision(revision),recording(std::move(rec)){}
    void configure(const Recording &rec,const suiteosd::CoreSearchRecording &row){
        if(!started&&rec.fileName==nativePath){recording=rec;known=row;}
    }
    void begin(){
        if(started)return;
        started=true;
        if(gProfileRevision.load()==historyProfileRevision)startHistory(recording,known);
    }
    void finish(std::optional<suiteosd::NativeReplayPosition> position,bool inactive,bool normalForward){
        // Recording/timer inspection is deliberately performed on the main
        // thread, not from an arbitrary VDR status callback thread.
        bool finished=false;
        if(normalForward&&!cRecordControls::GetRecordControl(nativePath.c_str())){
            const auto timer=GetRecordingTimerId(nativePath.c_str());
            finished=!*timer||!**timer;
        }
        terminalPosition=suiteosd::NativeTerminalProgress(position,inactive,normalForward,finished);
    }
    bool flush(){return commitHistory();}
    void cancel(){
        historyCancel->store(true);
        retireRecordingDetail(owner,std::move(baselineJob));
    }
};

class cSuiteReplayControl final : public cReplayControl {
    NativeHomeCache *owner;
public:
    explicit cSuiteReplayControl(NativeHomeCache &cache,const Recording &recording,
        const suiteosd::CoreSearchRecording &known);
    cOsdObject *GetInfo() override
    {
        int current=-1,total=-1;
        const bool measured=GetFrameNumber(current,total);
        const auto position=suiteosd::ObserveNativeReplayPosition(measured,current,total,FramesPerSecond());
        LOCK_RECORDINGS_READ;
        const char *path=cReplayControl::LastReplayed();
        const cRecording *recording=path&&Recordings?Recordings->GetByName(path):nullptr;
        return recording?new cSuiteReplayInfo(recording,owner,position):nullptr;
    }
};

// Native Home pixels are independent of the device credentials and OSD
// provider. The plugin owns them; VDR's main thread owns all cache mutations.
// Only copied paths and metadata cross to the file/decode worker.
struct NativeFocusPreview {
    suiteosd::DetailMetadata metadata;
    suiteosd::Artwork fanart;
    std::array<suiteosd::CinemaPatch,2> composedFanart;
    unsigned long compositionRevision=0;
    std::string channel;
    int duration=-1;
};
class NativeHomeCache {
    using HL=suiteosd::HomeLayout;
    using Clock=std::chrono::steady_clock;
    struct Work {
        std::string key;
        Programme programme;
        bool focus=false,logoOnly=false,visible=false,retainFallback=false,landscape=false;
        suiteosd::Artwork cachedLogo;
        int w=0,h=0,logoW=0,logoH=0,pad=0;
        unsigned long generation=0;
    };
    struct Result {
        Work work;
        suiteosd::Artwork poster,logo;
        NativeFocusPreview preview;
        bool missing=false;
    };
    suiteosd::WeatherHome weather_;
    suiteosd::WeatherArtworkSet weatherArt_;
    struct WeatherResult {
        suiteosd::WeatherHome snapshot;
        suiteosd::WeatherArtworkSet artwork;
    };
    suiteosd::DispatchFuture<WeatherResult> weatherJob;
    Clock::time_point nextWeather{};
    unsigned long weatherRevision_=0;
    std::deque<Work> pending;
    suiteosd::DispatchFuture<Result> job;
    std::vector<std::function<bool()>> retiredReads;
    struct PrimeProjection {
        suiteosd::HomeKind kind;
        int year;
        suiteosd::CoreHomePage page;
        std::string credential;
        Clock::time_point began;
    };
    struct PrimeReadback {
        unsigned long profile=0;
        std::uint64_t stream=0,version=0;
        bool denied=false;
        std::vector<PrimeProjection> pages;
    };
    std::future<PrimeReadback> publicPrime;
    std::atomic<bool> publicPrimeCancel{false};
    // Remember the profile whose successful preview cannot be retained.
    std::atomic<unsigned long> publicPrimeUncacheableProfile{0};
    bool publicPrimeRequested=true;
    std::atomic<bool> eventStop{false},recordingEvent{false},recordingDeniedEvent{false},progressEvent{false},progressScopeEvent{false};
    std::future<void> recordingStream,progressStream,musicHistoryStream;
    std::atomic<bool> musicHistoryEvent{false},musicHistoryScopeEvent{false};
    unsigned long musicHistoryRevision_=0,musicHistoryScopeRevision_=0;
    std::mutex reconnectMutex;
    std::condition_variable reconnectWake;
    unsigned long profileRevision=0,recordingRevision_=0,progressRevision_=0;
    unsigned long scopeProfileRevision=0,progressScopeRevision_=0;
    suiteosd::RecordingProjectionFence recordingProjectionFence;
    using ProjectionCache=suiteosd::HomeProjectionCache<std::pair<suiteosd::HomeKind,int>,suiteosd::CoreHomePage>;
    ProjectionCache recordingProjections;
    void stopStreams(){recordingProjectionFence.disconnected();eventStop.store(true);reconnectWake.notify_all();}
    void observeSuiteEvents(){
        const auto requested=gProfileRevision.load();
        // Invalidate actor-scoped views immediately, even while old streams stop.
        if(scopeProfileRevision!=requested){
            scopeProfileRevision=requested;++progressScopeRevision_;++progressRevision_;
            publicPrimeCancel.store(true);recordingProjections.clear();privateArtwork.clear();
        }
        if(profileRevision!=requested){
            stopStreams();
            auto done=[](auto &f){return !f.valid()||f.wait_for(std::chrono::seconds(0))==std::future_status::ready;};
            if(!done(recordingStream)||!done(progressStream)||!done(musicHistoryStream))return;
            if(recordingStream.valid())recordingStream.get();
            if(progressStream.valid())progressStream.get();
            if(musicHistoryStream.valid())musicHistoryStream.get();
            musicHistoryEvent.store(false);musicHistoryScopeEvent.store(false);++musicHistoryRevision_;++musicHistoryScopeRevision_;
            profileRevision=requested;recordingEvent.store(false);recordingDeniedEvent.store(false);progressEvent.store(false);progressScopeEvent.store(false);
            ++recordingRevision_;++progressRevision_;
            publicPrimeCancel.store(true);publicPrimeRequested=true;
            suiteosd::DeviceCredential credential;
            const std::string origin=gCoreUrl,path=deviceProfilePath();
            if(suiteosd::loadDeviceProfile(path,origin,credential)){
                eventStop.store(false);
                auto subscribe=[this,origin,credential](const std::string &domain,std::atomic<bool> &changed){
                    suiteosd::CoreAdminClient client(origin);
                    if(!client.setDeviceCredential(credential))return;
                    long lastDenied=0;
                    bool disconnected=false;
                    while(!eventStop.load()){
                        const auto http=client.recordingEvents("default",eventStop,changed,domain,
                            domain=="recordings"?&recordingProjectionFence:nullptr);
                        // Core disconnects Device SSE on a successful account binding
                        // mutation. A disconnect can also be routine expiration or
                        // transport failure: discard personal projections once per
                        // outage and allow the existing hello/readback to resync.
                        if(domain=="continueWatching"&&!eventStop.load()&&(!disconnected||http==200)){
                            progressScopeEvent.store(true);
                        }
                        if(domain=="music"&&!eventStop.load()&&(!disconnected||http==200))musicHistoryScopeEvent.store(true);
                        disconnected=true;
                        if(http==401||http==403){
                            if(lastDenied!=http){changed.store(true);if(domain=="recordings")recordingDeniedEvent.store(true);}
                            lastDenied=http;
                        }
                        else if(http==200)lastDenied=0;
                        std::unique_lock<std::mutex> lock(reconnectMutex);
                        reconnectWake.wait_for(lock,std::chrono::seconds(3),[this]{return eventStop.load();});
                    }
                };
                recordingStream=std::async(std::launch::async,[this,subscribe]{subscribe("recordings",recordingEvent);});
                progressStream=std::async(std::launch::async,[this,subscribe]{subscribe("continueWatching",progressEvent);});
                musicHistoryStream=std::async(std::launch::async,[this,subscribe]{subscribe("music",musicHistoryEvent);});
            }
        }
        if(recordingDeniedEvent.exchange(false)){
            recordingProjections.clear();privateArtwork.revoke(privateArtwork.epoch());
        }
        if(recordingEvent.exchange(false)){recordingProjections.clear();++recordingRevision_;publicPrimeRequested=true;}
        if(progressScopeEvent.exchange(false)){++progressScopeRevision_;++progressRevision_;}
        if(progressEvent.exchange(false))++progressRevision_;
        if(musicHistoryScopeEvent.exchange(false)){++musicHistoryScopeRevision_;++musicHistoryRevision_;}
        if(musicHistoryEvent.exchange(false))++musicHistoryRevision_;
    }
    std::atomic<bool> nativeChanged{true};
    std::atomic<bool> recordingChanged{true};
    suiteosd::ScheduleRefresh scheduleRefresh;
    cStateKey channelState,scheduleState,recordingState,timerState;
    struct PreparedGraphics {
        std::array<suiteosd::Artwork,2> backgrounds;
        std::vector<std::pair<std::array<int,7>,suiteosd::CinemaPatch>> frames;
    };
    suiteosd::DispatchFuture<PreparedGraphics> backgroundJob;
    suiteosd::DispatchFuture<Snapshot> snapshotJob;
    Snapshot preparedSnapshot;
    bool hasPreparedSnapshot=false;
    unsigned long requestedSnapshotRevision=1,launchedSnapshotRevision=0;
    int backgroundW=0,backgroundH=0;
    bool graphicsReady_=false;
    unsigned long graphicsRevision_=0;
    bool nativePrimeRequested=true;
    unsigned long snapshotRevision_=0;
    // VDR 2.8.4 can construct cReplayControl on the SVDRP thread. The
    // callback may copy player data while the control exists, but must never
    // mutate the main-thread session containers or dispatch HTTP workers.
    struct ReplayEvent {
        std::uintptr_t control=0;
        bool on=false;
        Recording recording;
        suiteosd::CoreSearchRecording known;
        unsigned long revision=0;
        std::optional<suiteosd::NativeReplayPosition> position;
        bool inactive=false,normalForward=false;
    };
    std::mutex replayEventMutex;
    std::deque<ReplayEvent> replayEvents;
    std::map<std::uintptr_t,std::unique_ptr<NativeReplayHistory>> replayHistories;
    std::vector<std::unique_ptr<NativeReplayHistory>> finishedReplayHistories;
    void observeReplay(const cControl *control,const char *name,const char *fileName,bool on){
        const auto *replay=dynamic_cast<const cReplayControl *>(control);
        if(!replay)return;
        ReplayEvent event;
        event.control=reinterpret_cast<std::uintptr_t>(control);
        event.on=on;event.revision=gProfileRevision.load();
        if(on){
            if(!name||!fileName||!*fileName)return;
            event.recording.title=name;event.recording.fileName=fileName;
            const auto sep=event.recording.title.find_last_of(FOLDERDELIMCHAR);
            event.recording.baseName=sep==std::string::npos?event.recording.title:event.recording.title.substr(sep+1);
        }else{
            // VDR calls Replaying(false) before deleting the native player.
            // Copy the actual frame now; never dereference the control later.
            int current=-1,total=-1;
            const bool measured=control->GetFrameNumber(current,total);
            event.position=suiteosd::ObserveNativeReplayPosition(measured,current,total,control->FramesPerSecond());
            bool play=false,forward=false;int speed=0;
            event.inactive=!const_cast<cReplayControl *>(replay)->Active();
            event.normalForward=event.inactive&&event.position&&event.position->lastFrame&&
                control->GetReplayMode(play,forward,speed)&&play&&forward&&speed==-1;
        }
        std::lock_guard<std::mutex> lock(replayEventMutex);
        if(!stopped)replayEvents.push_back(std::move(event));
    }
    void processReplayEvents(){
        std::deque<ReplayEvent> events;
        {std::lock_guard<std::mutex> lock(replayEventMutex);events.swap(replayEvents);}
        for(auto &event:events){
            const auto found=replayHistories.find(event.control);
            if(event.on){
                if(found!=replayHistories.end())continue;
                auto history=std::make_unique<NativeReplayHistory>(*this,event.recording,event.revision);
                history->configure(event.recording,event.known);
                replayHistories.emplace(event.control,std::move(history));
            }else{
                // Explicit Stop and the destructor can both notify. Consume
                // the active entry exactly once, by control identity.
                if(found==replayHistories.end())continue;
                found->second->finish(event.position,event.inactive,event.normalForward);
                finishedReplayHistories.push_back(std::move(found->second));
                replayHistories.erase(found);
            }
        }
    }
    class StatusMonitor final : public cStatus {
        NativeHomeCache &owner;
        void ChannelChange(const cChannel *) override {owner.nativeChanged.store(true);}
        void ChannelSwitch(const cDevice *,int number,bool live) override {if(live&&number>0)owner.nativeChanged.store(true);}
        void Recording(const cDevice *,const char *,const char *,bool) override {owner.recordingChanged.store(true);}
        void Replaying(const cControl *control,const char *name,const char *fileName,bool on) override {
            owner.nativeChanged.store(true);
            if(!on)owner.progressEvent.store(true); // native VDR resume changed, independent of Core
            owner.observeReplay(control,name,fileName,on);
        }
    public:
        explicit StatusMonitor(NativeHomeCache &cache):owner(cache){}
    } monitor{*this};
    // VDR exposes revision keys, not an EPG/recording-list change callback.
    // No periodic snapshot or network request: a changed native key triggers work.
    void observeNativeChanges(){
        if(cTimers::GetTimersRead(timerState,1)){timerState.Remove();++requestedSnapshotRevision;}
        if(cChannels::GetChannelsRead(channelState,1)){channelState.Remove();nativeChanged.store(true);}
        const bool schedule=cSchedules::GetSchedulesRead(scheduleState,1)!=nullptr;
        if(schedule){
            scheduleState.Remove();
            suiteosd::homeTrace("native_schedule_change");
        }
        if(cRecordings::GetRecordingsRead(recordingState,1)){recordingState.Remove();recordingChanged.store(true);}
        const bool changed=recordingChanged.exchange(false);
        if(changed){recordingProjections.clear();publicPrimeRequested=true;nativePrimeRequested=true;}
        const bool immediate=nativeChanged.exchange(false)||changed;
        if(scheduleRefresh.take(schedule,immediate,Clock::now())){
            suiteosd::homeTrace(immediate?"native_refresh_immediate":"native_refresh_schedule");
            ++requestedSnapshotRevision;
            // Negative artwork entries may be reconsidered on a native change,
            // never by a periodic retry timer.
            for(auto it=missing.begin();it!=missing.end();){
                const bool epg=it->first.rfind("epg:",0)==0;
                if(epg||changed){
                    if(suiteosd::InvalidateHomeFallback(artwork,it->first,it->second,[&](const auto &art){
                        if(menu)evicted.push_back(reinterpret_cast<std::uintptr_t>(&art));
                    }))++it;
                    else it=missing.erase(it);
                }else ++it;
            }
        }
    }
    void prepareSnapshot(){
        if(snapshotJob.valid()&&snapshotJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            preparedSnapshot=snapshotJob.get();hasPreparedSnapshot=true;
            snapshotRevision_=launchedSnapshotRevision;nativePrimeRequested=true;
        }
        if(!snapshotJob.valid()&&snapshotRevision_!=requestedSnapshotRevision){
            launchedSnapshotRevision=requestedSnapshotRevision;
            const int live=cDevice::CurrentChannel();
            snapshotJob=suiteosd::dispatchAsync("snapshot_submit",[live]{return readVdrSnapshot(false,live);});
        }
    }
    void prepareBackground(){
        if(backgroundJob.valid()&&backgroundJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto result=backgroundJob.get();
            if(backgroundW==width&&backgroundH==height){
                backgrounds=std::move(result.backgrounds);
                frames.clear();glyphs.clear();
                graphicsReady_=backgrounds[0].valid()&&backgrounds[1].valid();++graphicsRevision_;
                const auto bytes=[](const auto &p){return p.image.argb.capacity()*sizeof(uint32_t);};
                for(auto &item:result.frames){
                    if(frames.find(item.first)==frames.end()&&frames.totalWeight(bytes)+bytes(item.second)<=suiteosd::CinematicFrameBudget(width,height))
                        frames.emplace(item.first,std::move(item.second));
                }
            }
        }
        if(backgroundJob.valid()||width<=0||height<=0||graphicsReady_)return;
        backgroundW=width;backgroundH=height;
        backgroundJob=suiteosd::dispatchAsync("background_submit",[w=width,h=height]{
            PreparedGraphics result;
            result.backgrounds[0]=suiteosd::CinematicBackground(w,h,0);
            result.backgrounds[1]=suiteosd::CinematicBackground(w,h,HL::expandedSidebarWidth,&result.backgrounds[0],0);
            const auto frameBudget=suiteosd::CinematicFrameBudget(w,h);
            size_t used=0;
            auto add=[&](int x,int y,int fw,int fh,int radius,suiteosd::CinemaStyle style){
                const std::array<int,7> key{{x,y,fw,fh,radius,int(style),0}};
                auto patch=suiteosd::CinematicFrame(result.backgrounds[0],x*w/1600,y*h/900,fw*w/1600,fh*h/900,
                    std::max(1,radius*w/1600),style,std::max(.5,double(w)/1600),HL::frameMargin);
                const size_t size=patch.image.argb.capacity()*sizeof(uint32_t);
                if(size<=frameBudget-used){used+=size;result.frames.emplace_back(key,std::move(patch));}
            };
            add(HL::heroX(false),HL::liveY,HL::heroW(false),HL::liveH,16,suiteosd::CinemaStyle::Focus);
            add(HL::left,HL::liveY,HL::neighborW(false),HL::liveH,16,suiteosd::CinemaStyle::Panel);
            add(HL::nextX(false),HL::liveY,HL::neighborW(false),HL::liveH,16,suiteosd::CinemaStyle::Panel);
            for(int rail=1;rail<HL::rows;++rail)for(int col=0;col<HL::columns;++col)
                add(HL::cardX(col),HL::headingY(rail)+HL::titleHeight,HL::cardWidth,HL::cardHeight,HL::radius,suiteosd::CinemaStyle::Poster);
            return result;
        });
    }
    std::string inFlight;
    bool inFlightVisible=false;
    // Tracks only missing scraper artwork; true = attempted, false = refresh due.
    std::map<std::string,bool> missing;
    unsigned long generation=0;
    int width=0,height=0;
    bool menu=false,stopped=false;

    std::vector<std::string> dirty;
    std::vector<std::uintptr_t> evicted;
    const suiteosd::Artwork empty;
    static std::size_t bytes(const suiteosd::Artwork &a){return a.argb.capacity()*sizeof(uint32_t);}
    static constexpr std::size_t budget=32U*1024U*1024U;
    void discard(const std::string &key,const suiteosd::Artwork &a){
        missing.erase(key);
        if(menu)evicted.push_back(reinterpret_cast<std::uintptr_t>(&a));
    }
    const suiteosd::Artwork &queue(Work request,bool visible){
        auto it=artwork.find(request.key);
        if(it!=artwork.end()){
            ++hits;
            const auto retry=missing.find(request.key);
            if(!suiteosd::HomeFallbackNeedsRefresh(retry!=missing.end(),retry!=missing.end()&&retry->second))return it->second;
        }else ++misses;
        if(stopped)return it==artwork.end()?empty:it->second;
        if(request.key==inFlight){inFlightVisible|=visible;return it==artwork.end()?empty:it->second;}
        request.generation=generation;
        suiteosd::QueueNativeHomeWork(pending,std::move(request),visible,64);
        return it==artwork.end()?empty:it->second;
    }
    void launch(Work work){
        // Resolve VDR pointers and TVScraper on the existing VDR main thread.
        // Never retain a pointer or a VDR lock during file IO/decode.
        std::string path;
        NativeFocusPreview preview;
        const auto began=Clock::now();
        auto *scraper=cPluginManager::GetPlugin("tvscraper");
        if(!work.logoOnly&&scraper){
            suiteosd::PerfStage locks("scraper_lock_scope_begin","scraper_lock_scope_end");
            suiteosd::SlowLockScope timing("native_scraper_acquire","native_scraper_held");
            LOCK_CHANNELS_READ;
            LOCK_SCHEDULES_READ;
            timing.acquired();
            const auto *ch=Channels?Channels->GetByNumber(work.programme.channelNumber):nullptr;
            const auto *schedule=ch&&Schedules?Schedules->GetSchedule(ch):nullptr;
            const auto *event=schedule?schedule->GetEventById(work.programme.eventId):nullptr;
            if(event&&work.programme.start&&event->StartTime()==work.programme.start){
                cGetScraperVideo req(event,nullptr);
                ++scraperCalls;
                if(suiteosd::measureScraperService([&]{return scraper->Service("GetScraperVideo",&req);},&timing)&&req.m_scraperVideo){
                    if(work.focus)preview.metadata=suiteosd::ReadScraperDetail(req.m_scraperVideo.get());
                    else path=req.m_scraperVideo->getImage(cImageLevels(eImageLevel::episodeMovie,eImageLevel::seasonMovie,eImageLevel::tvShowCollection),
                        work.landscape?cOrientations(eOrientation::landscape,eOrientation::banner,eOrientation::portrait):
                        cOrientations(eOrientation::portrait,eOrientation::landscape,eOrientation::banner),true).path;
                }
            }
        }
        scraperUs+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-began).count();
        if(!work.focus&&!work.logoOnly){
            auto cached=logos.find(work.programme.channel);
            if(cached!=logos.end()&&cached->second.valid())work.cachedLogo=cached->second;
            auto fallback=artwork.find(work.key);
            work.retainFallback=missing.find(work.key)!=missing.end()&&fallback!=artwork.end()&&fallback->second.valid();
        }
        inFlight=work.key;inFlightVisible=work.visible;
        job=suiteosd::dispatchAsync("native_art_submit",[work=std::move(work),path=std::move(path),preview=std::move(preview)]() mutable {
            Result result;result.work=std::move(work);
            const auto &w=result.work;
            if(w.logoOnly){
                result.logo=suiteosd::LoadArtwork(suiteosd::FindChannelLogo(w.programme.channel,""),w.logoW,w.logoH);
                return result;
            }
            if(w.focus){
                result.preview=std::move(preview);
                result.preview.fanart=suiteosd::CoverHomePoster(
                    suiteosd::LoadArtwork(result.preview.metadata.fanartPath,std::min(1024,w.w*2),std::min(1024,w.h*2)),
                    w.w,w.h,0,suiteosd::webSurface);
                return result;
            }
            result.poster=suiteosd::CoverHomePoster(suiteosd::LoadArtwork(path,std::min(1024,w.w*2),std::min(1024,w.h*2)),w.w,w.h,0,suiteosd::webCard);
            result.missing=!result.poster.valid();
            const auto logoPath=suiteosd::FindChannelLogo(w.programme.channel,"");
            result.logo=w.cachedLogo.valid()?w.cachedLogo:suiteosd::LoadArtwork(logoPath,w.logoW,w.logoH);
            // A refresh without real artwork cannot improve an existing
            // valid fallback; do not decode/composite its large logo again.
            if(result.missing&&w.retainFallback)return result;
            if(result.missing&&result.logo.valid()){
                const int fallbackW=std::max(1,w.w*2/3),fallbackH=std::max(1,w.h/4);
                auto largeLogo=suiteosd::LoadArtwork(logoPath,fallbackW,fallbackH);
                if(!largeLogo.valid())largeLogo=result.logo;
                suiteosd::ExpandArtwork(largeLogo,fallbackW,fallbackH);
                result.poster={w.w,w.h,std::vector<uint32_t>(size_t(w.w)*w.h,suiteosd::webCard)};
                suiteosd::CinematicLogo(result.poster,largeLogo,w.pad,true);
            }else{
                suiteosd::CinematicLogo(result.poster,result.logo,w.pad);
            }
            return result;
        });
    }
    void apply(Result result){
        if(result.work.generation!=generation)return;
        const auto &key=result.work.key;
        if(!result.work.focus){
            auto oldLogo=logos.find(result.work.programme.channel);
            const bool exists=oldLogo!=logos.end();
            if(suiteosd::HomeLogoAccept(exists,exists&&oldLogo->second.valid(),result.logo.valid())){
                const bool changed=result.logo.valid();
                if(!exists&&logos.size()>=128)logos.evictOldest();
                logos.insertOrAssign(result.work.programme.channel,result.logo);
                if(menu&&changed)dirty.push_back("logo:"+result.work.programme.channel);
            }
        }
        if(result.work.logoOnly)return;
        if(result.work.focus){
            const auto panelBytes=std::size_t(std::max(1,width*HL::rightWidth/1600))*std::max(1,height*(HL::detailBottom-HL::detailY)/900)*4;
            const auto count=std::clamp<std::size_t>((16U*1024U*1024U)/std::max<std::size_t>(1,2*panelBytes+bytes(result.preview.fanart)),1,12);
            while(focusPreviews.size()>=count)focusPreviews.evictOldest();
            focusPreviews.emplace(key,std::move(result.preview));
            if(menu)dirty.push_back(key);
            return;
        }
        auto old=artwork.find(key);
        const bool changed=old==artwork.end()||old->second.width!=result.poster.width||old->second.height!=result.poster.height||old->second.argb!=result.poster.argb;
        if(old!=artwork.end()){
            // Do not replace good pixels with a transient missing scraper file.
            if(result.missing&&old->second.valid()){
                if(missing.find(key)!=missing.end())missing[key]=true;
                return;
            }
            if(changed){discard(key,old->second);artwork.erase(key);}
            else missing.erase(key);
        }
        if(changed){
        while(artwork.size()&&
              (artwork.size()>=192||artwork.totalWeight(bytes)+bytes(result.poster)>budget))
            artwork.evictOldest([&](const auto &k,const auto &a){discard(k,a);});
        artwork.emplace(key,std::move(result.poster));
        }
        if(result.missing)missing[key]=true;
        if(menu&&changed)dirty.push_back(key);
    }
public:
    suiteosd::HomeLru<std::string,suiteosd::Artwork> artwork,logos;
    suiteosd::HomeLru<std::string,NativeFocusPreview> focusPreviews;
    std::array<suiteosd::Artwork,2> backgrounds;
    suiteosd::HomeLru<std::array<int,7>,suiteosd::CinemaPatch> frames;
    std::map<std::array<int,4>,suiteosd::CinemaPatch> glyphs;
    using PrivateKey=std::tuple<std::string,std::string,std::string,int,int>;
    suiteosd::PrivateArtworkCache<PrivateKey,suiteosd::Artwork> privateArtwork{32U*1024U*1024U};
    using ArtworkEpoch=decltype(privateArtwork)::Epoch;
    suiteosd::VideoFacetMemory videoFacetMemory;
    using ProjectionStamp=ProjectionCache::Stamp;
    static bool reusableProjection(suiteosd::HomeKind kind){
        using K=suiteosd::HomeKind;
        return kind==K::New||kind==K::Movies||kind==K::Genres||kind==K::Folders||kind==K::Series;
    }
    std::uint64_t projectionStream()const{
        return profileRevision==gProfileRevision.load()?recordingProjectionFence.capture():0;
    }
    std::uint64_t projectionVersion()const{return recordingProjections.version();}
    bool projectionCurrent(const ProjectionStamp &stamp)const{
        return recordingProjections.current(stamp,gProfileRevision.load(),projectionStream());
    }
    auto warmProjection(suiteosd::HomeKind kind,int year){
        return recordingProjections.get({kind,year},gProfileRevision.load(),projectionStream());
    }
    void rememberProjection(suiteosd::HomeKind kind,int year,const suiteosd::CoreHomePage &page,
        const std::string &credential,unsigned long profile,std::uint64_t stream,std::uint64_t version,Clock::time_point began){
        if(reusableProjection(kind)&&profile==gProfileRevision.load()){
            using K=suiteosd::HomeKind;
            // Do not truncate a grouped navigation tree: all its children
            // must remain available, or use the ordinary authoritative read.
            std::size_t nodes=0;
            const auto count=[&](auto &&self,const auto &cards)->void{
                for(const auto &card:cards){
                    if(++nodes>256)return;
                    self(self,card.children);
                    if(nodes>256)return;
                }
            };
            count(count,page.cards);
            const auto maxCards=(kind==K::New||kind==K::Movies)?12U:256U;
            recordingProjections.put({kind,year},page,credential,profile,stream,projectionStream(),version,
                began,Clock::now(),nodes,maxCards);
        }
    }
    void denyProjection(unsigned long profile,std::uint64_t stream){
        if(profile==gProfileRevision.load()&&stream&&stream==projectionStream()){
            recordingProjections.clear();privateArtwork.revoke(privateArtwork.epoch());
        }
    }
    void denyMovieArtwork(ArtworkEpoch epoch){
        if(privateArtwork.revoke(epoch))recordingEvent.store(true);
    }
    // Call only with an authorized candidate/reference; join identical
    // cacheable artwork requests in the existing worker-owned raster cache.
    template<class Decode>
    suiteosd::Artwork candidateArtwork(suiteosd::CoreAdminClient &client,
        const suiteosd::CoreMetadataCandidate &movie,const char *variant,
        int w,int h,unsigned long profile,ArtworkEpoch epoch,int &http,Decode decode){
        const auto scope=client.artworkCredentialScope();
        const auto current=[&]{return profile==gProfileRevision.load()&&privateArtwork.current(epoch)&&!suiteosd::dispatchCancelled();};
        if(!current())return {};
        const auto asset=movie.externalNamespace+":"+movie.externalId+":"+movie.posterReference;
        const auto key=suiteosd::MovieArtworkCacheKey(scope,"default",profile,variant,asset,w,h);
        auto load=[&]()->decltype(privateArtwork)::Entry{
            if(!current())return {};
            suiteosd::homeTrace("video_artwork_cache_miss");
            suiteosd::homeTrace(suiteosd::VideoArtworkTrace(variant,false));
            std::string bytes;int maxAge=0;
            const auto began=Clock::now();
            const auto status=client.publicCandidateArtwork("default",movie,bytes,&maxAge);
            http=status.http;
            if(!status.ok){
                if((http==401||http==403)&&current())denyMovieArtwork(epoch);
                return {};
            }
            if(!current())return {};
            privateArtwork.authorized(epoch);
            auto pixels=decode(bytes);
            if(!current())return {};
            return {asset,std::move(pixels),maxAge>0?began+std::chrono::seconds(maxAge):Clock::time_point{}};
        };
        auto result=scope.empty()?load():privateArtwork.getOrLoad(epoch,key,asset,load);
        if(!current())return {};
        if(http==0&&result.pixels.valid()){
            suiteosd::homeTrace("video_artwork_cache_hit");
            suiteosd::homeTrace(suiteosd::VideoArtworkTrace(variant,true));
        }
        return std::move(result.pixels);
    }
    unsigned long long hits=0,misses=0,scraperCalls=0,scraperUs=0,completed=0;
    static std::string programmeKey(const Programme &p){
        return "epg:"+std::to_string(p.channelNumber)+":"+p.channel+":"+std::to_string(p.eventId)+":"+std::to_string(p.start);
    }
    void reset(){
        ++generation;pending.clear();missing.clear();artwork.clear();logos.clear();focusPreviews.clear();backgrounds={};frames.clear();glyphs.clear();graphicsReady_=false;++graphicsRevision_;
        dirty.clear();evicted.clear();nativePrimeRequested=true;publicPrimeCancel.store(true);publicPrimeRequested=true;recordingProjections.clear();privateArtwork.clear();
    }
    void setSize(int w,int h){
        if(w==width&&h==height)return;
        reset();width=w;height=h;nextWeather={};
    }
    void opened(){menu=true;if(publicPrime.valid())publicPrimeRequested=true;publicPrimeCancel.store(true);dirty.clear();evicted.clear();}
    void closed(){menu=false;if(recordingProjections.needsProof(gProfileRevision.load(),projectionStream()))publicPrimeRequested=true;dirty.clear();evicted.clear();inFlightVisible=false;suiteosd::CloseNativeHomeWork(pending);}
    bool graphicsReady()const{return graphicsReady_;}
    unsigned long graphicsRevision()const{return graphicsRevision_;}
    bool visibleWorkPending()const{
        return (job.valid()&&inFlightVisible)||!dirty.empty()||!evicted.empty()||snapshotJob.valid()||backgroundJob.valid()||
            std::any_of(pending.begin(),pending.end(),[](const Work &w){return w.visible;});
    }
    void cancelPending(){++generation;pending.clear();nativePrimeRequested=true;}
    const suiteosd::WeatherHome &weather()const{return weather_;}
    unsigned long weatherRevision()const{return weatherRevision_;}
    const suiteosd::Artwork &weatherArt(suiteosd::WeatherArtSlot slot,suiteosd::WeatherIcon icon)const{
        return weatherArt_.matches(width,height)?weatherArt_.get(slot,icon):empty;
    }
    bool weatherPending()const{return weatherJob.valid();}
    unsigned long snapshotRevision()const{return snapshotRevision_;}
    const Snapshot *snapshot()const{return hasPreparedSnapshot?&preparedSnapshot:nullptr;}
    unsigned long recordingRevision()const{return recordingRevision_;}
    unsigned long progressRevision()const{return progressRevision_;}
    unsigned long progressScopeRevision()const{return progressScopeRevision_;}
    unsigned long musicHistoryRevision()const{return musicHistoryRevision_;}
    unsigned long musicHistoryScopeRevision()const{return musicHistoryScopeRevision_;}
    void configureReplay(const cControl *control,const Recording &rec,const suiteosd::CoreSearchRecording &row){
        const auto key=reinterpret_cast<std::uintptr_t>(control);
        std::lock_guard<std::mutex> lock(replayEventMutex);
        for(auto it=replayEvents.rbegin();it!=replayEvents.rend();++it){
            if(it->control!=key)continue;
            if(it->on&&it->recording.fileName==rec.fileName){it->recording=rec;it->known=row;}
            break;
        }
    }
    template<class T> void retireDetail(suiteosd::DispatchFuture<T> job){
        if(!job.valid())return;
        auto owned=std::make_shared<suiteosd::DispatchFuture<T>>(std::move(job));
        retiredReads.emplace_back([owned]{return owned->wait_for(std::chrono::seconds(0))==std::future_status::ready;});
    }

    std::size_t pixelBytes()const{return artwork.totalWeight(bytes)+logos.totalWeight(bytes);}
    std::size_t graphicsPixelBytes()const{
        std::size_t total=0;
        for(const auto &a:backgrounds)total+=bytes(a);
        total+=frames.totalWeight([](const auto &v){return bytes(v.image);});
        for(const auto &v:glyphs)total+=bytes(v.second.image);
        return total+weatherArt_.bytes();
    }
    static std::size_t focusBytes(const NativeFocusPreview &v){
        std::size_t total=bytes(v.fanart);
        for(const auto &a:v.composedFanart)total+=bytes(a.image);
        return total;
    }
    std::size_t focusPixelBytes()const{return focusPreviews.totalWeight(focusBytes);}
    const suiteosd::Artwork &programme(const Programme &p,bool visible=true){
        Work w;w.key=programmeKey(p);w.programme=p;
        w.w=HL::posterW*width/1600;w.h=HL::programmeArtworkH*height/900;
        w.logoW=std::max(1,49*width/1600);w.logoH=std::max(1,30*height/900);w.pad=std::max(2,8*width/1600);
        return queue(std::move(w),visible);
    }
    void prioritizeVisibleProgrammes(const std::set<std::string> &keys){
        suiteosd::RefreshNativeHomeVisibility(pending,
            [](const Work &w){return !w.focus&&!w.logoOnly&&!w.landscape;},
            [&](const Work &w){return keys.count(w.key)!=0;});
        if(inFlight.rfind("epg:",0)==0&&
           (inFlight.size()<10||inFlight.compare(inFlight.size()-10,10,":landscape")!=0))
            inFlightVisible=keys.count(inFlight)!=0;
    }
    static std::string landscapeProgrammeKey(const Programme &p){return programmeKey(p)+":landscape";}
    const suiteosd::Artwork &landscapeProgramme(const Programme &p){
        Work w;w.key=landscapeProgrammeKey(p);w.programme=p;w.landscape=true;
        w.w=std::max(1,160*width/1600);w.h=std::max(1,90*height/900);
        w.logoW=std::max(1,49*width/1600);w.logoH=std::max(1,30*height/900);
        w.pad=std::max(2,8*width/1600);
        return queue(std::move(w),true);
    }
    void retainScheduleArtwork(const std::vector<std::string> &keys){
        pending.erase(std::remove_if(pending.begin(),pending.end(),[&](const Work &w){
            return w.landscape&&std::find(keys.begin(),keys.end(),w.key)==keys.end();
        }),pending.end());
    }
    static std::string focusProgrammeKey(const Programme &p){return "focus:"+programmeKey(p);}
    void requestFocus(const Programme &p,bool visible=true){
        if(stopped)return;
        Work w;w.focus=true;w.programme=p;w.key=focusProgrammeKey(p);
        if(focusPreviews.find(w.key)!=focusPreviews.end())return;
        if(inFlight==w.key){inFlightVisible|=visible;return;}
        w.visible=visible;
        // Only the most recent settled focus needs preparing.
        pending.erase(std::remove_if(pending.begin(),pending.end(),[](const Work &v){return v.focus;}),pending.end());
        w.w=std::max(1,(HL::rightWidth-4)*width/1600);w.h=std::max(1,210*height/900);w.generation=generation;
        if(pending.size()>=64)pending.pop_back();
        if(visible)pending.push_front(std::move(w));else pending.push_back(std::move(w));
    }
    const suiteosd::Artwork &requestLogo(const std::string &name,bool visible=true){
        auto it=logos.find(name);
        if(it!=logos.end())return it->second;
        Work w;w.key="logo:"+name;w.programme.channel=name;w.logoOnly=true;
        w.logoW=std::max(1,49*width/1600);w.logoH=std::max(1,30*height/900);
        return queue(std::move(w),visible);
    }
    // Closed-menu priming reuses existing authorized reads. Retain only
    // scoped compact first pages after the main-thread cursor fence check;
    // older Core no-store projections remain worker-local.
    void startPublicPrime(){
        if(menu||stopped||publicPrime.valid()||!publicPrimeRequested||width<=0||height<=0)return;
        publicPrimeRequested=false;
        if(profileRevision && publicPrimeUncacheableProfile.load()==profileRevision)return;
        const auto primeProfile=profileRevision;
        const auto primeStream=projectionStream(),primeVersion=projectionVersion();
        const auto cacheEpoch=privateArtwork.epoch();
        publicPrimeCancel.store(false);
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const int w=HL::posterW*width/1600,h=HL::posterH*height/900;
        const auto now=time(nullptr);tm t{};const int year=localtime_r(&now,&t)?1900+t.tm_year:2026;
        publicPrime=std::async(std::launch::async,[this,origin,profile,w,h,year,primeProfile,primeStream,primeVersion,cacheEpoch]{
            PrimeReadback result;result.profile=primeProfile;result.stream=primeStream;result.version=primeVersion;
            suiteosd::CoreAdminClient client(origin);
            suiteosd::DeviceCredential credential;
            if(!suiteosd::loadDeviceProfile(profile,origin,credential)||!client.setDeviceCredential(credential))return result;
            const auto scope=client.artworkCredentialScope();
            if(scope.empty())return result;
            for(auto kind:{suiteosd::HomeKind::New,suiteosd::HomeKind::Movies}){
                if(publicPrimeCancel.load()||!privateArtwork.current(cacheEpoch))return result;
                suiteosd::CoreHomePage page;
                const auto proofBegan=Clock::now();
                const auto status=client.publicHomePage("default",kind,"",12,0,year,page);
                if(!status.ok){
                    // An explicit denial invalidates every warmed projection
                    // from this pass (no partially admitted batch).
                    if(status.http==401||status.http==403){result.denied=true;result.pages.clear();return result;}
                    continue;
                }
                if(primeStream){
                    auto compact=page;
                    if(kind==suiteosd::HomeKind::Movies)suiteosd::GroupMovieCollectionCards(compact);
                    result.pages.push_back({kind,year,std::move(compact),scope,proofBegan});
                }
                size_t count=0;
                for(const auto &card:page.cards){
                    if(publicPrimeCancel.load()||!privateArtwork.current(cacheEpoch))return result;
                    if(count++>=6)break;
                    if(card.kind!=suiteosd::CoreHomeCard::Kind::Recording)continue;
                    const auto &row=card.recording;
                    if(row.backendId!="default"||row.id.empty())continue;
                    const PrivateKey key{scope,row.backendId,row.id,w,h};
                    const auto cached=privateArtwork.getFor(cacheEpoch,key);
                    std::string bytes,asset;int maxAge=0;
                    const auto began=Clock::now();
                    if(!row.preferredArtworkId.empty()&&cached.asset==row.preferredArtworkId&&
                        cached.pixels.valid()&&began<cached.expires)continue;
                    auto status=client.publicRecordingArtwork(row,bytes,&asset,cached.asset,&maxAge,{},true,row.preferredArtworkId);
                    if(publicPrimeCancel.load()||!privateArtwork.current(cacheEpoch))return result;
                    if(status.http==401||status.http==403){result.denied=true;result.pages.clear();return result;}
                    if(!status.ok||bytes.empty()||asset.empty())continue;
                    if(maxAge<=0){
                        // No background working set can be populated for
                        // this profile's current uncacheable preview policy.
                        publicPrimeUncacheableProfile.store(primeProfile);
                        return result;
                    }
                    auto pixels=suiteosd::CoverHomePoster(suiteosd::LoadArtworkBytes(bytes,std::min(1024,w*2),std::min(1024,h*2)),w,h,0);
                    if(!publicPrimeCancel.load())privateArtwork.putFor(cacheEpoch,key,{asset,std::move(pixels),began+std::chrono::seconds(maxAge)});
                }
            }
            return result;
        });
    }
    void takeChanges(std::vector<std::string> &keys,std::vector<std::uintptr_t> &ids){
        keys.swap(dirty);ids.swap(evicted);
    }
    void tick(){
        if(stopped)return;
        if(weatherJob.valid()&&weatherJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            WeatherResult value;
            try{value=weatherJob.get();}catch(const std::exception &){}
            bool changed=suiteosd::AcceptWeather(weather_,std::move(value.snapshot));
            if(value.artwork.matches(width,height)){
                weatherArt_=std::move(value.artwork);changed=true;
            }
            if(changed)++weatherRevision_;
        }
        // Read the same bounded native snapshot. Rasterize the embedded icons
        // once per actual OSD geometry on this existing worker, not per draw.
        const bool needArt=width>0&&height>0&&!weatherArt_.matches(width,height);
        if(menu&&(gWeatherSidebar||gWeatherRail)&&!weatherJob.valid()&&Clock::now()>=nextWeather){
            nextWeather=Clock::now()+std::chrono::minutes(1);
            try{weatherJob=suiteosd::dispatchAsync("weather_snapshot",[w=width,h=height,needArt,visible=weather_.visible()]{
                WeatherResult result;
                auto *owner=cPluginManager::GetPlugin("weatherforecast");
                result.snapshot=suiteosd::ReadWeatherHome([owner](const char *id,void *data){
                    return owner&&owner->Service(id,data);
                });
                if(needArt&&(visible||result.snapshot.visible()))
                    result.artwork=suiteosd::PrepareWeatherArtwork(w,h);
                return result;
            });}catch(const std::exception &){}
        }
        processReplayEvents();
        for(auto &entry:replayHistories)entry.second->begin();
        finishedReplayHistories.erase(std::remove_if(finishedReplayHistories.begin(),finishedReplayHistories.end(),
            [](auto &history){return history->flush();}),finishedReplayHistories.end());
        retiredReads.erase(std::remove_if(retiredReads.begin(),retiredReads.end(),[](auto &ready){return ready();}),retiredReads.end());
        if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{apply(job.get());++completed;}catch(const std::exception &){esyslog("suiteosd: native Home preparation failed");}
            inFlight.clear();inFlightVisible=false;
        }
        observeNativeChanges();
        try{prepareSnapshot();}catch(const std::exception &){snapshotRevision_=requestedSnapshotRevision;esyslog("suiteosd: snapshot preparation failed");}
        try{observeSuiteEvents();}catch(const std::exception &){esyslog("suiteosd: SSE subscription preparation failed");}
        if(!menu&&nativePrimeRequested){
            nativePrimeRequested=false;
            int w=0,h=0;double aspect=1.0;
            if(auto *device=cDevice::PrimaryDevice())device->GetOsdSize(w,h,aspect);
            const auto area=suiteosd::FullscreenOsdRect(w,h,{cOsd::OsdLeft(),cOsd::OsdTop(),cOsd::OsdWidth(),cOsd::OsdHeight()});
            setSize(area.w,area.h);nativePrimeRequested=false;
            // Closed-menu priming retains worker-only logo preparation.
            // TVScraper resolution itself runs synchronously under VDR locks;
            // defer uncached programme artwork until the menu needs it.
            privateArtwork.expire();
            if(!hasPreparedSnapshot){nativePrimeRequested=true;}
            else {
                const auto &snapshot=preparedSnapshot;
                if(snapshot.live.channelNumber>0)requestLogo(snapshot.live.channel,false);
                for(size_t i=0;i<2*HL::columns&&i<snapshot.now.size();++i)requestLogo(snapshot.now[i].channel,false);
                for(size_t i=0;i<2*HL::columns&&i<snapshot.next.size();++i)requestLogo(snapshot.next[i].channel,false);
            }
        }
        try{prepareBackground();}catch(const std::exception &){esyslog("suiteosd: background preparation failed");}
        if(publicPrime.valid()&&publicPrime.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto prime=publicPrime.get();
                if(prime.version==projectionVersion()&&prime.profile==gProfileRevision.load()&&
                    prime.stream&&prime.stream==projectionStream()){
                    if(prime.denied)denyProjection(prime.profile,prime.stream);
                    else for(const auto &entry:prime.pages)
                        rememberProjection(entry.kind,entry.year,entry.page,entry.credential,
                            prime.profile,prime.stream,projectionVersion(),entry.began);
                }
            }catch(const std::exception &){esyslog("suiteosd: public artwork preparation failed");}
        }
        if(!menu&&!job.valid()&&pending.empty()){
            try{startPublicPrime();}catch(const std::exception &){esyslog("suiteosd: cannot launch public artwork preparation");}
        }
        if(!job.valid()&&!pending.empty()){
            auto work=std::move(pending.front());pending.pop_front();
            if(suiteosd::NativeHomeWorkAllowed(menu,work.logoOnly)){
                try{launch(std::move(work));}catch(const std::exception &){inFlight.clear();inFlightVisible=false;esyslog("suiteosd: cannot launch native Home preparation");}
            }
        }
    }
    void stop(){
        {std::lock_guard<std::mutex> lock(replayEventMutex);stopped=true;replayEvents.clear();}
        stopStreams();publicPrimeCancel.store(true);pending.clear();
        for(auto &entry:replayHistories)entry.second->cancel();
        replayHistories.clear();
        for(auto &history:finishedReplayHistories)if(!history->flush())history->cancel();
        finishedReplayHistories.clear();
        if(recordingStream.valid())recordingStream.wait();
        if(progressStream.valid())progressStream.wait();
        if(musicHistoryStream.valid())musicHistoryStream.wait();
        if(job.valid())job.wait();
        if(publicPrime.valid())publicPrime.wait();
        if(backgroundJob.valid())backgroundJob.wait();
        if(snapshotJob.valid())snapshotJob.wait();
        if(weatherJob.valid())weatherJob.wait();
        retiredReads.clear(); // joining outstanding cancelled reads is safe at plugin shutdown
    }
};

cSuiteReplayControl::cSuiteReplayControl(NativeHomeCache &cache,const Recording &recording,
        const suiteosd::CoreSearchRecording &known):owner(&cache)
{
    cache.configureReplay(this,recording,known);
}

NativeHomeCache *skinReadOwner=nullptr;

template<class T> void retireRecordingDetail(NativeHomeCache *cache,suiteosd::DispatchFuture<T> job){
    if(cache)cache->retireDetail(std::move(job));
}

// Main-thread bridge to the plugin's playback request queue.
std::function<bool(const SuiteMediaPlayerV1 &)> videoPlaybackRequest;

// Single managed worker for video directory reads.
// Tasks own their input and never retain OSD pointers.
class VideoReadWorker {
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<std::function<void()>> jobs_;
    bool stopping_=false;
    std::thread thread_;

    void run()
    {
        for(;;){
            std::function<void()> job;

            {
                std::unique_lock<std::mutex> lock(mutex_);

                ready_.wait(lock,[this](){
                    return stopping_ || !jobs_.empty();
                });

                if(stopping_)
                    return;

                job=std::move(jobs_.front());
                jobs_.pop_front();
            }

            job();
        }
    }

public:
    VideoReadWorker():thread_([this](){run();}){}

    ~VideoReadWorker()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_=true;
            jobs_.clear();
        }

        ready_.notify_all();

        if(thread_.joinable())
            thread_.join();
    }

    bool submit(std::function<void()> job)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);

            if(stopping_)
                return false;

            // Keep at most one waiting request.
            // A newer browser supersedes abandoned reads.
            jobs_.clear();
            jobs_.push_back(std::move(job));
        }

        ready_.notify_one();
        return true;
    }
};

VideoReadWorker &videoReadWorker()
{
    static VideoReadWorker worker;
    return worker;
}

struct VideoBrowserReturn {
    uint32_t session=0;
    bool completed=false;
    bool pending=false;
    std::string source;
    std::filesystem::path directory;
    suiteosd::VideoPlaybackReturnKey selected;
    suiteosd::VideoPosition position;
    int first=0;
    bool grid=true;
    int homeSection=-1;
    bool fromSearch=false;
    std::string searchQuery;
    int searchOffset=0;
    suiteosd::VideoLibraryQuery query;
};

// Accessed exclusively from the VDR main thread.
VideoBrowserReturn videoBrowserReturn;
suiteosd::VideoBookmarkReturn videoBookmark;
bool videoBookmarkDirty=false;
unsigned long videoBookmarkRevision=0;

class cSuiteHome final : public cOsdObject {
private:
    NativeHomeCache &nativeHome;
    cOsd *osd = nullptr;
    cFont *fontTitle = nullptr;
    cFont *fontLarge = nullptr;
    cFont *fontBody = nullptr;
    cFont *fontSmall = nullptr;
    suiteosd::Navigation nav;
    bool pipMenuActive=false;
    suiteosd::PipMenu pipMenu;

    bool videosActive=false;
    bool videoGrid=true;
    bool videoDetails=false;
    int videoDetailOffset=0;


    int videoColumns() const
    {
        return videoGrid ? 6 : 1;
    }

    int videoPageSize() const
    {
        return videoGrid ? 6 : 10;
    }

    bool launchLocalVideo(const suiteosd::VideoEntry &entry,bool fromStart,const suiteosd::VideoBrowser *selectedBrowser=nullptr){
                std::string uri;

                auto playbackBrowser=selectedBrowser?*selectedBrowser:videoBrowser;
                if((selectedBrowser||!videoQuery.allFolders||playbackBrowser.SelectVideoParent(entry)) &&
                   playbackBrowser.PlaybackPath(entry,uri)){
                    SuiteMediaPlayerV1 request;
                    request.command=1;
                    request.value=fromStart?-1:0;

                    std::string playbackTitle=videoDisplayTitle(entry);

                    size_t titleLength=std::min(
                        playbackTitle.size(),
                        request.title.size()-1);

                    // UTF-8 nicht mitten im Zeichen abschneiden.
                    while(titleLength>0 &&
                          titleLength<playbackTitle.size() &&
                          (static_cast<unsigned char>(
                              playbackTitle[titleLength]
                          )&0xc0)==0x80)
                        --titleLength;

                    std::memcpy(
                        request.title.data(),
                        playbackTitle.data(),
                        titleLength);

                    request.title[titleLength]=0;

                    std::memcpy(request.uri.data(),
                        uri.c_str(),uri.size()+1);

                    std::memcpy(request.returnPlugin.data(),
                        "suiteosd",sizeof("suiteosd"));

                    if(videoPlaybackRequest &&
                       videoPlaybackRequest(request)){
                        videoBrowserReturn={};
                        videoBrowserReturn.pending=true;
                        videoBrowserReturn.source=videoDirectory();
                        videoBrowserReturn.directory=
                            selectedBrowser?playbackBrowser.Current():videoBrowser.Current();
                        videoBrowserReturn.selected={entry.inventoryKey,gProfileRevision.load(),
                            nativeHome.progressScopeRevision()};
                        videoBrowserReturn.first=videoFirst;
                        videoBrowserReturn.grid=videoGrid;
                        videoBrowserReturn.query=videoQuery;

                        isyslog("SUITEOSD_MPAPI VIDEO_BROWSER_SAVED");
                        return true;
                    }
                }

        return false;
    }
    eOSState playHomeVideo(const suiteosd::VideoEntry &entry,bool fromStart){
        suiteosd::VideoBrowser browser;
        if(browser.Open(videoDirectory())&&browser.SelectVideoParent(entry)){
            videoBrowser=std::move(browser);videoFirst=0;videoGrid=true;
            if(launchLocalVideo(entry,fromStart)){videoBrowserReturn.homeSection=nav.section;return osEnd;}
        }
        notice="Wiedergabe nicht verfügbar";return osContinue;
    }
    void normalizeVideoSelection()
    {
        videoSelected=std::clamp(
            videoSelected,0,
            std::max(0,int(videoEntries.size())-1));

        const int columns=videoColumns();
        const int page=videoPageSize();

        videoFirst=std::max(0,videoFirst);
        videoFirst=(videoFirst/columns)*columns;

        if(videoSelected<videoFirst)
            videoFirst=(videoSelected/columns)*columns;

        if(videoSelected>=videoFirst+page)
            videoFirst=
                (videoSelected/columns)*columns-page+columns;

        videoFirst=std::max(0,videoFirst);
    }
    suiteosd::VideoBrowser videoBrowser;
    std::vector<suiteosd::VideoEntry> videoEntries,videoInventory;
    suiteosd::VideoLibraryQuery videoQuery,videoDraftQuery;
    suiteosd::VideoLibraryFacets videoFacets;
    bool videoFilterOpen=false,videoFacetsReady=false;
    int videoFilterRow=0;
    std::size_t videoCount=0,videoVisibleCount=0;
    std::shared_ptr<std::atomic<bool>> videoFacetCancel=std::make_shared<std::atomic<bool>>(false);
    std::string videoViewRestoreKey;
    struct VideoFolderState{
        suiteosd::VideoLibraryQuery query;
        std::string selected;
        int first=0;
    };
    std::map<std::filesystem::path,VideoFolderState> videoFolderStates;
    struct VideoFacetRead{unsigned long generation=0;std::vector<suiteosd::VideoEntry> entries;};
    suiteosd::DispatchFuture<VideoFacetRead> videoFacetJob;
    struct OnlineFacetRead {
        unsigned long generation=0,profile=0,epoch=0;
        std::string key;
        suiteosd::VideoOnlineFacets facts;
        bool confirmed=false;
    };
    suiteosd::DispatchFuture<OnlineFacetRead> videoOnlineJob;
    std::shared_ptr<std::atomic<bool>> videoOnlineCancel=std::make_shared<std::atomic<bool>>(false);
    bool videoOnlineActive=false;
    std::size_t videoOnlineCursor=0;
    std::string videoOnlineNotice;
    void stopVideoOnline(){
        videoOnlineActive=false;videoOnlineCancel->store(true);
        nativeHome.retireDetail(std::move(videoOnlineJob));
        videoOnlineCancel=std::make_shared<std::atomic<bool>>(false);
    }
    void applyCachedVideoFacets(){
        for(auto& e:videoInventory){
            if(const auto* facts=nativeHome.videoFacetMemory.get(e.inventoryKey))suiteosd::ApplyVideoOnlineFacets(e,*facts);
        }
    }
    void scheduleVideoOnline(){
        if(!videoOnlineActive||!videoFilterOpen||!videoFacetsReady||videoOnlineJob.valid())return;
        while(videoOnlineCursor<videoInventory.size()){
            const auto& e=videoInventory[videoOnlineCursor++];
            if(!suiteosd::VideoMetadataEligible(e)||e.directory||e.episode.known||e.metadata.title.empty()||nativeHome.videoFacetMemory.get(e.inventoryKey)||
               (!e.genres.empty()&&!e.collection.empty()))continue;
            const auto generation=videoGeneration,revision=gProfileRevision.load();
            const auto epoch=nativeHome.privateArtwork.epoch();
            const std::string origin=gCoreUrl,profile=deviceProfilePath();
            videoOnlineJob=suiteosd::dispatchAsync("video_online_facets",
                [entry=e,generation,revision,epoch,origin,profile]{
                    OnlineFacetRead out;out.generation=generation;out.profile=revision;out.epoch=epoch;out.key=entry.inventoryKey;
                    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                    if(suiteosd::dispatchCancelled()||!suiteosd::loadDeviceProfile(profile,origin,saved)||
                       !client.setDeviceCredential(saved)||revision!=gProfileRevision.load())return out;
                    suiteosd::CoreMovieResolution result;
                    const auto status=client.publicResolveMovie("default",entry.metadata.title,entry.metadata.year,result,false,true);
                    if(status.ok){
                        if(result.status=="matched"&&result.movie.facetsAvailable){
                            out.facts={result.movie.genres,result.movie.collectionName};out.confirmed=true;
                        }else if(result.status=="not_found"||result.status=="ambiguous")out.confirmed=true;
                    }
                    return out;
                },videoOnlineCancel);
            return;
        }
        videoOnlineActive=false;videoOnlineNotice="Metadatenabgleich beendet";
        draw();
    }
    void pollVideoOnline(){
        if(videoOnlineJob.valid()&&videoOnlineJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto read=videoOnlineJob.get();
                if(read.generation!=videoGeneration||read.profile!=gProfileRevision.load()||
                   !nativeHome.privateArtwork.current(read.epoch)){stopVideoOnline();return;}
                if(!read.confirmed){
                    videoOnlineActive=false;
                    videoOnlineNotice="Online-Metadaten nicht verfügbar · Grün: erneut versuchen";
                }else{
                    nativeHome.videoFacetMemory.put(read.key,read.facts);
                    // The single outstanding job belongs to the preceding cursor entry.
                    auto& entry=videoInventory[videoOnlineCursor-1];
                    if(entry.inventoryKey==read.key){
                        suiteosd::ApplyVideoOnlineFacets(entry,read.facts);
                        const auto add=[](auto& values,const std::string& value){
                            if(value.empty())return;
                            auto it=std::lower_bound(values.begin(),values.end(),value);
                            if(it==values.end()||*it!=value)values.insert(it,value);
                        };
                        for(const auto& genre:suiteosd::VideoGenres(entry))add(videoFacets.genres,genre);
                        add(videoFacets.collections,suiteosd::VideoCollection(entry));
                    }
                }
            }catch(...){videoOnlineActive=false;videoOnlineNotice="Metadatenabgleich fehlgeschlagen";}
            if(videoFilterOpen)draw();
        }
        scheduleVideoOnline();
    }
    std::string currentVideoSelection()const{
        return videoSelected>=0&&videoSelected<int(videoEntries.size())?suiteosd::VideoSelectionKey(videoEntries[videoSelected]):std::string{};
    }
    void projectVideos(const std::string &key={},int fallback=0){
        std::set<std::string> resume;
        if(videoQuery.watch!=suiteosd::VideoWatch::All)
            for(const auto &entry:videoInventory)if(videoEntryPosition(entry).position>0)resume.insert(entry.inventoryKey);
        videoEntries=suiteosd::ProjectVideoLibrary(videoInventory,videoQuery,resume);
        videoCount=std::count_if(videoInventory.begin(),videoInventory.end(),[](const auto &e){return !e.directory;});
        videoVisibleCount=0;
        for(const auto& e:videoEntries)videoVisibleCount+=e.seriesGroup!=suiteosd::VideoSeriesGroup::None?e.episodeCount:std::size_t(!e.directory);
        videoSelected=suiteosd::FindVideoSelection(videoEntries,key,fallback);
        normalizeVideoSelection();
    }
    void retireVideoFacets(){
        stopVideoOnline();videoOnlineNotice.clear();
        videoFacetCancel->store(true);
        nativeHome.retireDetail(std::move(videoFacetJob));
        videoFacetCancel=std::make_shared<std::atomic<bool>>(false);
    }
    void startVideoFacets(){
        if(videoLoading||videoFacetsReady||videoFacetJob.valid())return;
        const auto generation=videoGeneration;
        videoFacetJob=suiteosd::dispatchAsync("video_local_facets",[generation,entries=videoInventory]()mutable{
            for(auto &entry:entries){if(suiteosd::dispatchCancelled())break;suiteosd::ReadVideoNfo(entry);}
            return VideoFacetRead{generation,std::move(entries)};
        },videoFacetCancel);
    }
    void pollVideoFacets(){
        if(!videoFacetJob.valid()||videoFacetJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{
            auto read=videoFacetJob.get();
            if(read.generation!=videoGeneration||!videosActive)return;
            videoInventory=std::move(read.entries);
            for(auto& entry:videoInventory){entry.onlineGenres.clear();entry.onlineCollection.clear();}
            applyCachedVideoFacets();
            videoFacets=suiteosd::VideoFacets(videoInventory);
            videoFacetsReady=true;
            if(!videoDetails)projectVideos(currentVideoSelection(),videoSelected);
            draw();
        }catch(...){stopVideoOnline();videoOnlineNotice="Lokale Metadaten konnten nicht gelesen werden";draw();}
    }
    void rememberVideoFolder(){
        videoFolderStates[videoBrowser.Current()]={videoQuery,currentVideoSelection(),videoFirst};
    }
    void restoreVideoFolder(){
        videoQuery={};videoViewRestoreKey.clear();videoFirst=0;
        const auto it=videoFolderStates.find(videoBrowser.Current());
        if(it!=videoFolderStates.end()){
            videoQuery=it->second.query;videoViewRestoreKey=it->second.selected;videoFirst=it->second.first;
        }
    }
    template<class T> void cycleVideoFacet(T &current,const std::vector<T> &values,int delta){
        int index=0;
        const auto it=std::find(values.begin(),values.end(),current);
        if(it!=values.end())index=int(std::distance(values.begin(),it))+1;
        const int n=int(values.size())+1;
        index=(index+delta+n)%n;
        current=index?values[index-1]:T{};
    }
    static const char *videoSortLabel(suiteosd::VideoSort sort){
        switch(sort){
        case suiteosd::VideoSort::TitleDescending:return "Dateititel Z–A";
        case suiteosd::VideoSort::Newest:return "Änderungsdatum (neu zuerst)";
        case suiteosd::VideoSort::Year:return "Dateijahr (neu zuerst)";
        default:return "Dateititel A–Z";
        }
    }
    static const char *videoWatchLabel(suiteosd::VideoWatch watch){
        switch(watch){
        case suiteosd::VideoWatch::Resume:return "Mit Bookmark";
        case suiteosd::VideoWatch::NoBookmark:return "Ohne Bookmark";
        default:return "Alle Videos";
        }
    }
    void changeVideoDraft(int delta){
        auto &q=videoDraftQuery;
        switch(videoFilterRow){
        case 0:q.sort=static_cast<suiteosd::VideoSort>((int(q.sort)+delta+4)%4);break;
        case 1:q.watch=static_cast<suiteosd::VideoWatch>((int(q.watch)+delta+3)%3);break;
        case 2:cycleVideoFacet(q.language,videoFacets.languages,delta);break;
        case 3:cycleVideoFacet(q.year,videoFacets.years,delta);break;
        case 4:cycleVideoFacet(q.genre,videoFacets.genres,delta);break;
        case 5:cycleVideoFacet(q.collection,videoFacets.collections,delta);break;
        case 6:stopVideoOnline();q.allFolders=!q.allFolders;break;
        case 7:q.seriesView=!q.seriesView;q.seriesKey.clear();q.season=-1;stopVideoOnline();
            if(q.seriesView){q.genre.clear();q.collection.clear();}
            break;
        case 8:q={};break;
        }
    }
    void drawVideoFilters(){
        drawCinemaImage(cinematicBackground(false,true),0,0);
        printFit(52,30,"Videothek · Filter und Sortierung",fontCinemaBrand,kText,1496);
        printFit(52,100,videoQuery.allFolders?"Dieser Ordner mit Unterordnern":"Dieser Ordner · Ordner bleiben erreichbar",fontBody,kMuted,1496);
        const auto &q=videoDraftQuery;
        const auto value=[](const std::string &v){return v.empty()?std::string("Alle"):v;};
        const std::string labels[]={"Sortierung","Wiedergabestatus","Dateisprache","Dateijahr","Genre","Sammlung","Bereich","Ansicht","Filter zurücksetzen"};
        const std::string values[]={videoSortLabel(q.sort),videoWatchLabel(q.watch),value(q.language),q.year?std::to_string(q.year):"Alle",
            value(q.genre),value(q.collection),q.allFolders?"Mit Unterordnern":"Nur dieser Ordner",q.seriesView?"Serien":"Alle Videos","OK"};
        for(int i=0;i<9;++i){
            const int y=140+i*65;
            panel(52,y,1496,56,true,i==videoFilterRow?kHighlight:kSurface);
            printFit(78,y+16,labels[i],fontBody,kText,600);
            printFit(710,y+16,values[i],fontBody,kText,780);
        }
        if(videoFacetJob.valid())printFit(52,735,"Lokale Metadaten werden gelesen …",fontSmall,kMuted,1496);
        else if(videoOnlineActive)printFit(52,735,"Metadatenabgleich "+std::to_string(videoOnlineCursor)+" / "+std::to_string(videoInventory.size()),fontSmall,kMuted,1496);
        else if(!videoOnlineNotice.empty())printFit(52,735,videoOnlineNotice,fontSmall,kMuted,1496);
        else printFit(52,735,"Grün: fehlende Genres und Sammlungen online ergänzen",fontSmall,kMuted,1496);
        fill(0,805,1600,900,kBackground);
        printFit(52,830,"← / →: Ändern     OK: Anwenden     Grün: Metadaten     Zurück",fontBody,kText,1496);
    }

    int videoSelected=0;
    int videoFirst=0;
    std::string videoNotice;

    struct VideoReadback {
        std::vector<suiteosd::VideoEntry> entries;
        unsigned long generation=0;
        bool failed=false,facets=false;
    };

    std::future<VideoReadback> videoReadJob;
    unsigned long videoGeneration=0;
    bool videoLoading=false;
    bool videoReadPending=false;
    suiteosd::VideoPlaybackReturnKey videoRestoreSelection,videoPositionKey;
    suiteosd::VideoPosition videoPosition;
    suiteosd::VideoBookmarkSnapshot videoBookmarks;
    unsigned long seenVideoBookmarkRevision=0;
    bool videoDurationsRequested=false;
    suiteosd::DispatchFuture<MediaplayerBookmarksV1> videoDurationsJob;

    void refreshVideoBookmarks(){
        nativeHome.retireDetail(std::move(videoDurationsJob));
        videoDurationsRequested=false;
        MediaplayerBookmarksV1 snapshot{};
        snapshot.size=sizeof(snapshot);
        const bool available=cPluginManager::CallFirstService(MediaplayerBookmarksService,&snapshot);
        videoBookmarks.replace(available,snapshot);
        seenVideoBookmarkRevision=videoBookmarkRevision;
    }
    void pollVideoBookmarkDurations(){
        if(videoDurationsJob.valid() &&
           videoDurationsJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto snapshot=videoDurationsJob.get();
                std::set<std::string> changed;
                const auto &durationEntries=videosActive?videoEntries:homeVideo.resume;
                for(const auto &entry:durationEntries){
                    const auto position=videoBookmarks.position(entry);
                    if(position.position>0 && position.duration<=0)changed.insert(entry.inventoryKey);
                }
                if(videoBookmarks.mergeDurations(snapshot) && !changed.empty()){
                    for(const auto &entry:durationEntries)
                        if(videoBookmarks.position(entry).duration<=0)changed.erase(entry.inventoryKey);
                    if(changed.empty())return;
                    if(!videosActive){
                        homeDirtySections.insert(suiteosd::Navigation::kContinue);homeDirtySections.insert(suiteosd::Navigation::kVideoNew);
                        if(homeAnimation.strip)homeAnimation.refreshAll=true;
                    }else if(videoGrid&&!videoDetails&&!videoFilterOpen&&!searchActive&&osd){
                        drawVideoGrid(&changed);
                        flushHomeOsd();
                    }else draw();
                }
            }catch(...){}
        }
        if((!videosActive&&!homeVideoDashboard())||(videosActive&&videoLoading)||videoDurationsRequested||!videoBookmarks.needsDurations())return;
        const auto &durationEntries=videosActive?videoEntries:homeVideo.resume;
        if(std::none_of(durationEntries.begin(),durationEntries.end(),[&](const auto &entry){
            const auto position=videoBookmarks.position(entry);
            return position.position>0&&position.duration<=0;
        }))return;
        videoDurationsRequested=true;
        videoDurationsJob=suiteosd::dispatchAsync("video_bookmark_durations",[]{
            MediaplayerBookmarksV1 snapshot{};
            snapshot.size=sizeof(snapshot);
            if(!cPluginManager::CallFirstService(MediaplayerBookmarkDurationsService,&snapshot))snapshot={};
            return snapshot;
        });
    }
    suiteosd::VideoHomeProjection homeVideo;
    suiteosd::DispatchFuture<suiteosd::VideoHomeProjection> homeVideoJob;
    std::string homeVideoSource;
    unsigned long homeVideoRevision=0,homeVideoProfile=0;
    bool homeVideoRequested=false,videoHomeDetailPending=false;
    int homeVideoRestoreSection=-1;
    std::string homeVideoRestoreKey;
    bool homeVideoDashboard() const {
        return osd&&!videosActive&&!searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&
            !timelineActive&&!recordingDetails&&!homeProgrammeDetails&&!weatherDetails&&homeCollections.empty();
    }
    const std::vector<suiteosd::VideoEntry> &homeLocalEntries(int section)const{
        static const std::vector<suiteosd::VideoEntry> empty;
        if(homeVideoSource!=videoDirectory()||homeVideoProfile!=gProfileRevision.load())return empty;
        if(section==suiteosd::Navigation::kContinue)return homeVideo.resume;
        if(section==suiteosd::Navigation::kVideoNew)return homeVideo.newest;
        return empty;
    }
    int homeLocalCount(int section)const{return int(homeLocalEntries(section).size());}
    const suiteosd::VideoEntry *homeLocalEntry(int section,int index)const{
        const auto &entries=homeLocalEntries(section);
        return index>=0&&index<int(entries.size())?&entries[index]:nullptr;
    }
    bool homeLocalVisible(int section) const{
        return section>=nav.firstVisibleSection&&section<nav.firstVisibleSection+HL::rows;
    }
    std::vector<suiteosd::VideoEntry> homeVideoDemand()const{
        std::vector<suiteosd::VideoEntry> out;
        if(!homeVideoDashboard())return out;
        for(int section:{suiteosd::Navigation::kContinue,suiteosd::Navigation::kVideoNew}){
            if(!homeLocalVisible(section))continue;
            const auto &entries=homeLocalEntries(section);
            for(int i=nav.firstCard[section];i<nav.firstCard[section]+HL::visibleColumns(nav.ExpandedSidebar())&&i<int(entries.size());++i)
                if(i>=0)out.push_back(entries[i]);
        }
        return out;
    }
    void pollHomeVideo(){
        if(!homeVideoDashboard())return;
        using N=suiteosd::Navigation;
        const auto source=videoDirectory();
        const auto profile=gProfileRevision.load();
        if(source!=homeVideoSource||profile!=homeVideoProfile||homeVideoRevision!=videoBookmarkRevision){
            nativeHome.retireDetail(std::move(homeVideoJob));
            homeVideoRequested=false;
            if(source!=homeVideoSource||profile!=homeVideoProfile){
                homeVideo={};
                nav.card[N::kContinue]=nav.firstCard[N::kContinue]=0;
                nav.card[N::kVideoNew]=nav.firstCard[N::kVideoNew]=0;
            }
            homeVideoSource=source;homeVideoProfile=profile;homeVideoRevision=videoBookmarkRevision;
            refreshVideoBookmarks();
            homeDirtySections.insert(N::kContinue);homeDirtySections.insert(N::kVideoNew);
        }
        if(homeVideoJob.valid()&&homeVideoJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto next=homeVideoJob.get();
                // Preserve an existing recording index or local identity when the prefix changes.
                for(int section:{N::kContinue,N::kVideoNew}){
                    const auto &old=homeLocalEntries(section);
                    const auto &fresh=section==N::kContinue?next.resume:next.newest;
                    const auto reindex=[&](int i){
                        if(i>=int(old.size())&&section==N::kContinue)
                            return i-int(old.size())+int(fresh.size());
                        if(i>=0&&i<int(old.size()))
                            for(int j=0;j<int(fresh.size());++j)if(fresh[j].inventoryKey==old[i].inventoryKey)return j;
                        return std::clamp(i,0,std::max(0,int(fresh.size())-1));
                    };
                    if(!old.empty()||(nav.section==section&&section==N::kContinue&&homeRails.count(section)&&homeRails.at(section).status.ok&&!homeRails.at(section).page.cards.empty())){
                        nav.card[section]=reindex(nav.card[section]);
                        nav.firstCard[section]=std::clamp(old.empty()?nav.firstCard[section]:reindex(nav.firstCard[section]),
                            std::max(0,nav.card[section]-HL::visibleColumns(nav.ExpandedSidebar())+1),nav.card[section]);
                    }
                    homeDirtySections.insert(section);
                }
                homeVideo=std::move(next);
                if(homeVideoRestoreSection>=0){
                    const int section=homeVideoRestoreSection;
                    if(nav.section==section){
                        const auto &entries=homeLocalEntries(section);
                        for(int i=0;i<int(entries.size());++i)if(entries[i].inventoryKey==homeVideoRestoreKey){
                            nav.card[section]=i;nav.firstCard[section]=std::max(0,i-HL::visibleColumns(nav.ExpandedSidebar())+1);break;
                        }
                    }
                    homeVideoRestoreSection=-1;homeVideoRestoreKey.clear();
                }
                if(homeAnimation.strip)homeAnimation.refreshAll=true;
            }catch(...){}
        }
        if(!homeVideoRequested&&(homeLocalVisible(N::kContinue)||homeLocalVisible(N::kVideoNew))){
            homeVideoRequested=true;
            const auto bookmarks=videoBookmarks;
            homeVideoJob=suiteosd::dispatchAsync("home_video_read",[source,bookmarks]{return suiteosd::ReadVideoHome(source,bookmarks);});
        }
        if(syncVideoMetadataScope()){homeDirtySections.insert(N::kContinue);homeDirtySections.insert(N::kVideoNew);if(homeAnimation.strip)homeAnimation.refreshAll=true;}
        pollVideoMetadata();
        pollVideoBookmarkDurations();
    }
    unsigned videoReturnSession=0;
    int videoRestoreFirst=0;


    struct VideoMetadataRead {
        std::chrono::steady_clock::time_point cachedAt{},attemptedAt{};
        unsigned long generation=0,profile=0;
        NativeHomeCache::ArtworkEpoch epoch=0;
        std::string key;
        suiteosd::CoreMovieResolution result;
        suiteosd::Artwork poster;
        int artworkHttp=0;
        bool posterDeferred=false,localSeries=false,localPoster=false,seriesPending=false;
        bool seasonRequested=false;
        std::string seriesEvidence;
        suiteosd::CoreSeriesResolution seriesResult;
        suiteosd::VideoSeriesLookup seriesLookup;
        suiteosd::CoreMetadataCandidate seriesDisplay,seriesArtwork;
        const suiteosd::CoreMetadataCandidate& display()const{return localSeries?seriesDisplay:result.movie;}
        const suiteosd::CoreMetadataCandidate& artwork()const{return localSeries?seriesArtwork:result.movie;}
        std::uintptr_t posterSerial=0; // assigned on the OSD thread
        std::string credentialScope;
        bool ok=false;
    };

    struct VideoMetadataTask {
        std::string key;
        unsigned long generation=0;
        suiteosd::DispatchFuture<VideoMetadataRead> job;
    };

    std::array<VideoMetadataTask,3> videoMetadataJobs;
    std::map<std::string,VideoMetadataRead> videoMetadataCache;
    std::uintptr_t videoPosterSerial=0;
    void clearVideoCardComposites(){
        cinematicComposites.eraseIf([](const auto &key,const auto &){
            return key.first[6]>=4;
        });
    }

    std::string videoMetadataKey(
        const suiteosd::VideoEntry &entry) const
    {
        return suiteosd::VideoMetadataIdentity(entry);
    }

    static constexpr size_t kVideoMetadataCacheLimit=24;
    static constexpr size_t kVideoPosterBudget=24U*1024U*1024U;
    static constexpr size_t kVideoCastBudget=8U*1024U*1024U;
    static std::size_t videoRasterBytes(const suiteosd::Artwork &a){
        return a.argb.capacity()*sizeof(uint32_t);
    }
    std::set<std::string> visibleVideoKeys()const{
        std::set<std::string> visible;
        if(localVideoSearchActive()){for(const auto &entry:searchVideoDemand())visible.insert(videoMetadataKey(entry));return visible;}
        if(!videosActive){for(const auto &entry:homeVideoDemand())visible.insert(videoMetadataKey(entry));return visible;}
        for(int i=videoFirst;i<videoFirst+videoPageSize()&&i<int(videoEntries.size());++i)
            if(i>=0&&suiteosd::VideoMetadataEligible(videoEntries[i]))visible.insert(videoMetadataKey(videoEntries[i]));
        if(videoSelected>=0&&videoSelected<int(videoEntries.size())&&suiteosd::VideoMetadataEligible(videoEntries[videoSelected]))
            visible.insert(videoMetadataKey(videoEntries[videoSelected]));
        return visible;
    }
    bool makeVideoMetadataCacheRoom(std::size_t incoming=0){
        const auto visible=visibleVideoKeys();
        return suiteosd::MakeVideoRasterRoom(videoMetadataCache,incoming,kVideoPosterBudget,
            kVideoMetadataCacheLimit,[](const auto &v){return videoRasterBytes(v.poster);},
            [&](const auto &key){return visible.count(key)!=0;});
    }

    static void scaleVideoBackdrop(
        suiteosd::Artwork &art,int w,int h)
    {
        if(!art.valid() || w<=0 || h<=0 ||
           w>3840 || h>2160)
            return;

        const int sw=art.width;
        const int sh=art.height;

        if(sw==w && sh==h)
            return;

        const double scale=std::max(
            double(w)/sw,double(h)/sh);

        const double ox=(sw-w/scale)*0.5;
        const double oy=(sh-h/scale)*0.5;

        suiteosd::Artwork out;
        out.width=w;
        out.height=h;
        out.argb.resize(size_t(w)*h);

        for(int y=0;y<h;++y){
            const double fy=std::clamp(
                oy+(y+0.5)/scale-0.5,
                0.0,double(sh-1));

            const int y0=int(fy);
            const int y1=std::min(y0+1,sh-1);
            const double dy=fy-y0;

            for(int x=0;x<w;++x){
                const double fx=std::clamp(
                    ox+(x+0.5)/scale-0.5,
                    0.0,double(sw-1));

                const int x0=int(fx);
                const int x1=std::min(x0+1,sw-1);
                const double dx=fx-x0;

                const uint32_t a=
                    art.argb[size_t(y0)*sw+x0];
                const uint32_t b=
                    art.argb[size_t(y0)*sw+x1];
                const uint32_t c=
                    art.argb[size_t(y1)*sw+x0];
                const uint32_t d=
                    art.argb[size_t(y1)*sw+x1];

                uint32_t pixel=0xff000000u;

                for(int shift : {0,8,16}){
                    const double top=
                        ((a>>shift)&255)*(1-dx)+
                        ((b>>shift)&255)*dx;

                    const double bottom=
                        ((c>>shift)&255)*(1-dx)+
                        ((d>>shift)&255)*dx;

                    pixel|=uint32_t(
                        top*(1-dy)+bottom*dy+0.5
                    )<<shift;
                }

                out.argb[size_t(y)*w+x]=pixel;
            }
        }

        art=std::move(out);
    }

    static void prepareVideoBackdrop(suiteosd::Artwork &art)
    {
        if(!art.valid())
            return;

        for(int y=0;y<art.height;++y){
            for(int x=0;x<art.width;++x){
                auto &pixel=art.argb[
                    size_t(y)*art.width+x];

                const double horizontal=
                    double(x)/std::max(1,art.width-1);

                const double vertical=
                    double(y)/std::max(1,art.height-1);

                const double light=
                    (0.10+0.27*horizontal)*
                    (1.0-0.72*vertical);

                const unsigned r=unsigned(
                    ((pixel>>16)&255u)*light);

                const unsigned g=unsigned(
                    ((pixel>>8)&255u)*light);

                const unsigned b=unsigned(
                    (pixel&255u)*light);

                pixel=0xff000000u |
                    (r<<16) | (g<<8) | b;
            }
        }
    }

    static tColor videoAccent(
        const suiteosd::Artwork *poster)
    {
        if(!poster || !poster->valid())
            return 0xffdddddd;

        unsigned long long red=0,green=0,blue=0;
        unsigned long long weight=0;

        for(size_t i=0;i<poster->argb.size();i+=97){
            const auto pixel=poster->argb[i];

            const unsigned r=(pixel>>16)&255u;
            const unsigned g=(pixel>>8)&255u;
            const unsigned b=pixel&255u;

            const unsigned hi=std::max({r,g,b});
            const unsigned lo=std::min({r,g,b});

            if(hi<65 || hi-lo<24)
                continue;

            const unsigned w=hi-lo;

            red+=r*w;
            green+=g*w;
            blue+=b*w;
            weight+=w;
        }

        if(!weight)
            return 0xffdddddd;

        const unsigned r=unsigned(red/weight);
        const unsigned g=unsigned(green/weight);
        const unsigned b=unsigned(blue/weight);

        return 0xff000000u |
            (((r+255u)/2)<<16) |
            (((g+255u)/2)<<8) |
            ((b+255u)/2);
    }

    struct VideoBackdropRead {
        unsigned long generation=0,profile=0;
        NativeHomeCache::ArtworkEpoch epoch=0;
        std::string key,movieId,reference;
        suiteosd::Artwork image;
        int http=0;
    };

    suiteosd::DispatchFuture<VideoBackdropRead> videoBackdropJob;
    VideoBackdropRead videoBackdrop;

    struct VideoCastPortrait {
        suiteosd::CoreMovieCastMember member;
        std::string portraitId;
    };

    struct VideoCastRead {
        unsigned long generation=0,profile=0;
        NativeHomeCache::ArtworkEpoch epoch=0;
        std::string key;
        std::string movieId;
        std::vector<VideoCastPortrait> people;
        suiteosd::VideoPortraits<suiteosd::Artwork> portraits;
        bool available=false;
    };

    static std::size_t videoCastBytes(const VideoCastRead &read){
        return read.portraits.bytes();
    }
    suiteosd::DispatchFuture<VideoCastRead> videoCastJob;
    std::map<std::string,VideoCastRead> videoCastCache;
    suiteosd::CreditNavigation videoCastNav;
    suiteosd::VideoMetadataScope videoMetadataScope;
    std::shared_ptr<std::atomic<bool>> videoMetadataCancel=std::make_shared<std::atomic<bool>>(false);

    void retireVideoMetadata(){
        videoMetadataCancel->store(true);
        videoMetadataCancel=std::make_shared<std::atomic<bool>>(false);
        for(auto &task:videoMetadataJobs)nativeHome.retireDetail(std::move(task.job));
        nativeHome.retireDetail(std::move(videoCastJob));
        nativeHome.retireDetail(std::move(videoBackdropJob));
    }
    bool syncVideoMetadataScope(){
        const auto profile=gProfileRevision.load();
        const auto epoch=nativeHome.privateArtwork.epoch();
        const bool facetChanged=nativeHome.videoFacetMemory.scope(profile,epoch,videoDirectory());
        if(!videoMetadataScope.update(profile,epoch)&&!facetChanged)return false;
        stopVideoOnline();videoOnlineNotice.clear();
        for(auto& entry:videoInventory){entry.onlineGenres.clear();entry.onlineCollection.clear();}
        for(auto& entry:videoEntries){entry.onlineGenres.clear();entry.onlineCollection.clear();}
        videoFacets=suiteosd::VideoFacets(videoInventory);
        if(videosActive&&!videoDetails&&!videoLoading&&videoQuery.needsFacets())
            projectVideos(currentVideoSelection(),videoSelected);
        suiteosd::homeTrace("video_metadata_scope_changed");
        retireVideoMetadata();
        clearVideoCardComposites();videoMetadataCache.clear();videoCastCache.clear();videoBackdrop={};
        videoCastNav.Close();
        return true;
    }

    void scheduleVideoCast()
    {
        if(!videosActive || !videoDetails ||
           videoLoading || videoCastJob.valid() ||
           videoSelected<0 ||
           videoSelected>=int(videoEntries.size()))
            return;

        const auto &entry=videoEntries[videoSelected];

        if(entry.directory)
            return;

        const auto key=videoMetadataKey(entry);
        const auto it=videoMetadataCache.find(key);

        if(it==videoMetadataCache.end() || it->second.localSeries || !videoMatchFresh(it->second) ||
           !it->second.ok ||
           it->second.result.status!="matched")
            return;

        const auto movie=it->second.result.movie;

        const auto cached=videoCastCache.find(key);

        if(cached!=videoCastCache.end() &&
           cached->second.movieId==movie.externalId)
            return;

        const auto title=entry.metadata.title;
        const auto year=entry.metadata.year;
        const std::string origin=gCoreUrl;
        const std::string profile=deviceProfilePath();

        const int portraitWidth=std::clamp(X(88),1,256);
        const int portraitHeight=std::clamp(Y(126),1,384);
        const auto generation=videoGeneration;
        const auto cacheEpoch=videoMetadataScope.artworkEpoch;
        const auto profileRevision=videoMetadataScope.profile;
        auto *cache=&nativeHome;

        videoCastJob=suiteosd::dispatchAsync(
            "video_cast_submit",
            [key,movie,title,year,origin,profile,cache,profileRevision,cacheEpoch,generation,
             portraitWidth,portraitHeight]{
                VideoCastRead read;
                read.key=key;
                read.movieId=movie.externalId;
                read.generation=generation;read.profile=profileRevision;read.epoch=cacheEpoch;

                try{
                    suiteosd::CoreAdminClient client(origin);
                    suiteosd::DeviceCredential saved;

                    if(!suiteosd::loadDeviceProfile(
                           profile,origin,saved) ||
                       !client.setDeviceCredential(saved))
                        return read;

                    suiteosd::CoreMovieResolution result;

                    const auto status=client.publicResolveMovie(
                        "default",title,year,result,true);
                    if((status.http==401||status.http==403)&&profileRevision==gProfileRevision.load())cache->denyMovieArtwork(cacheEpoch);
                    if(!cache->privateArtwork.current(cacheEpoch))return read;

                    if(!status.ok ||
                       result.status!="matched" ||
                       result.movie.externalId!=movie.externalId ||
                       !result.castAvailable)
                        return read;

                    read.available=true;

                    for(const auto &member:result.cast){
                        if(read.people.size()>=12||suiteosd::dispatchCancelled()||
                           !cache->privateArtwork.current(cacheEpoch)||profileRevision!=gProfileRevision.load())
                            break;

                        VideoCastPortrait portrait;
                        portrait.member=member;

                        if(!member.profileReference.empty()){
                            auto candidate=movie;
                            candidate.posterReference=
                                member.profileReference;

                            try{
                                int http=0;
                                auto image=cache->candidateArtwork(client,candidate,"portrait",
                                    portraitWidth,portraitHeight,profileRevision,cacheEpoch,http,
                                    [&](const std::string &bytes){
                                        return suiteosd::LoadArtworkBytes(bytes,portraitWidth,portraitHeight);
                                    });
                                portrait.portraitId=read.portraits.add(read.people.size(),std::move(image));
                            }catch(...){}
                        }

                        read.people.push_back(
                            std::move(portrait));
                    }
                }catch(...){}

                return read;
            },videoMetadataCancel);
    }

    void pollVideoCast()
    {
        if(videoCastJob.valid() &&
           videoCastJob.wait_for(
               std::chrono::seconds(0))
               ==std::future_status::ready){

            try{
                auto read=videoCastJob.get();
                if(!videosActive||read.generation!=videoGeneration||read.profile!=gProfileRevision.load()||
                   !nativeHome.privateArtwork.current(read.epoch))return;

                const auto key=read.key;
                if(!visibleVideoKeys().count(key))return;
                videoCastCache.erase(key);
                if(!suiteosd::MakeVideoRasterRoom(videoCastCache,videoCastBytes(read),kVideoCastBudget,24,
                    [](const auto &v){return videoCastBytes(v);},[](const auto &){return false;}))return;

                isyslog(
                    "SUITEOSD_MPAPI VIDEO_CAST available=%d people=%zu",
                    read.available?1:0,
                    read.people.size());

                videoCastCache[key]=std::move(read);

                if(videosActive && videoDetails &&
                   videoSelected>=0 &&
                   videoSelected<int(videoEntries.size()) &&
                   key==videoMetadataKey(
                       videoEntries[videoSelected]))
                    draw();

            }catch(...){
                isyslog(
                    "SUITEOSD_MPAPI VIDEO_CAST failed");
            }
        }

        scheduleVideoCast();
    }

    void scheduleVideoBackdrop()
    {
        if(!videosActive || !videoDetails ||
           videoLoading || videoBackdropJob.valid() ||
           videoSelected<0 ||
           videoSelected>=int(videoEntries.size()))
            return;

        const auto &entry=videoEntries[videoSelected];

        if(entry.directory)
            return;

        const auto key=videoMetadataKey(entry);

        const auto it=videoMetadataCache.find(key);

        if(it==videoMetadataCache.end() || it->second.localSeries || !videoMatchFresh(it->second) ||
           !it->second.ok ||
           it->second.result.status!="matched")
            return;

        auto movie=it->second.result.movie;

        if(movie.backdropReference.empty())
            return;

        if(videoBackdrop.generation==videoGeneration &&
           videoBackdrop.key==key&&videoBackdrop.movieId==movie.externalId&&
           videoBackdrop.reference==movie.backdropReference)
            return;

        // Reuse the authenticated candidate-image endpoint,
        // exactly as the Webfrontend does for backdrop artwork.
        movie.posterReference=movie.backdropReference;

        const auto generation=videoGeneration;
        const std::string origin=gCoreUrl;
        const std::string profile=deviceProfilePath();

        const int backdropWidth=
            std::clamp(X(1600),1,3840);
        const int backdropHeight=
            std::clamp(Y(900),1,2160);

        const auto profileRevision=videoMetadataScope.profile;
        const auto cacheEpoch=videoMetadataScope.artworkEpoch;
        auto *cache=&nativeHome;
        videoBackdropJob=suiteosd::dispatchAsync(
            "video_backdrop_submit",
            [movie,key,generation,origin,profile,cache,profileRevision,cacheEpoch,
             backdropWidth,backdropHeight]{
                VideoBackdropRead read;
                read.key=key;read.movieId=movie.externalId;read.reference=movie.posterReference;
                read.generation=generation;read.profile=profileRevision;read.epoch=cacheEpoch;

                try{
                    suiteosd::CoreAdminClient client(origin);
                    suiteosd::DeviceCredential saved;

                    if(!suiteosd::loadDeviceProfile(
                           profile,origin,saved) ||
                       !client.setDeviceCredential(saved))
                        return read;

                    read.image=cache->candidateArtwork(client,movie,"backdrop",
                        backdropWidth,backdropHeight,profileRevision,cacheEpoch,read.http,
                        [&](const std::string &bytes){
                            auto image=suiteosd::LoadArtworkBytes(bytes,1024,576);
                            scaleVideoBackdrop(image,backdropWidth,backdropHeight);
                            prepareVideoBackdrop(image);
                            return image;
                        });

                }catch(...){
                    read.image={};
                }

                return read;
            },videoMetadataCancel);
    }

    void pollVideoBackdrop()
    {
        if(videoBackdropJob.valid() &&
           videoBackdropJob.wait_for(
               std::chrono::seconds(0))
               ==std::future_status::ready){

            try{
                auto read=videoBackdropJob.get();

                if(videosActive &&
                   read.generation==videoGeneration &&
                   read.profile==gProfileRevision.load()&&nativeHome.privateArtwork.current(read.epoch)&&
                   videoSelected>=0 &&
                   videoSelected<int(videoEntries.size()) &&
                   read.key==videoMetadataKey(
                       videoEntries[videoSelected])){

                    isyslog(
                        "SUITEOSD_MPAPI VIDEO_BACKDROP http=%d decoded=%d",
                        read.http,
                        read.image.valid()?1:0);

                    videoBackdrop=std::move(read);

                    if(videoDetails)
                        draw();
                }
            }catch(...){
                isyslog(
                    "SUITEOSD_MPAPI VIDEO_BACKDROP failed");
            }
        }

        scheduleVideoBackdrop();
    }

    const suiteosd::Artwork *currentVideoBackdrop() const
    {
        if(!videosActive || !videoDetails ||
           videoSelected<0 ||
           videoSelected>=int(videoEntries.size()) ||
           videoBackdrop.generation!=videoGeneration ||
           videoBackdrop.key!=videoMetadataKey(
               videoEntries[videoSelected]) ||
           !videoBackdrop.image.valid())
            return nullptr;

        const auto *movie=resolvedVideo(videoEntries[videoSelected]);
        if(!movie||movie->externalId!=videoBackdrop.movieId||movie->backdropReference!=videoBackdrop.reference)return nullptr;
        return &videoBackdrop.image;
    }

    static bool videoMatchFresh(const VideoMetadataRead &read){
        return read.ok && read.result.status=="matched" &&
            std::chrono::steady_clock::now()-read.cachedAt<std::chrono::minutes(30);
    }

    void scheduleVideoMetadata()
    {
        const bool localSearch=localVideoSearchActive();
        if(!localSearch&&videosActive&&(videoLoading||videoFilterOpen))return;
        if(!localSearch&&!videosActive&&!homeVideoDashboard())return;
        const auto demand=localSearch?searchVideoDemand():videosActive?std::vector<suiteosd::VideoEntry>{}:homeVideoDemand();
        const auto &entries=(!localSearch&&videosActive)?videoEntries:demand;
        if(entries.empty())return;

        for(auto &task:videoMetadataJobs){
        if(task.job.valid())
            continue;

        int candidate=-1;
        auto work=suiteosd::VideoMetadataWork::Resolve;

        const auto consider=[&](int i){
            if(candidate>=0 || i<0 ||
               i>=int(entries.size()))
                return;

            const auto &entry=entries[i];

            if(!suiteosd::VideoMetadataEligible(entry) ||
               (!entry.episode.known&&entry.metadata.title.empty()))
                return;

            const auto key=videoMetadataKey(entry);

            for(const auto &pending:videoMetadataJobs){
                if(pending.job.valid() &&
                   pending.key==key &&
                   pending.generation==videoGeneration)
                    return;
            }

            const auto cached=videoMetadataCache.find(key);

            if(cached!=videoMetadataCache.end()){
                const auto &read=cached->second;
                const auto now=std::chrono::steady_clock::now();
                const bool wantPoster=localSearch||!videosActive||suiteosd::VideoPosterNeeded(videoGrid,videoDetails,i==videoSelected);
                work=read.localSeries&&(read.seriesPending||(wantPoster&&read.posterDeferred))?suiteosd::VideoMetadataWork::Resolve:
                    suiteosd::NextVideoMetadataWork(read.ok,read.result.status=="matched",
                    !read.artwork().posterReference.empty(),read.poster.valid(),read.posterDeferred,
                    wantPoster,now-read.cachedAt,now-read.attemptedAt);
                if(work==suiteosd::VideoMetadataWork::None)return;
            }else{
                work=suiteosd::VideoMetadataWork::Resolve;
            }

            candidate=i;
        };

        if(localSearch){
            consider(searchNav.selected-searchNav.First());
            for(int i=0;i<int(entries.size());++i)consider(i);
        }else if(videosActive){
            consider(videoSelected);
            for(int i=videoFirst;i<videoFirst+videoPageSize();++i)consider(i);
        }else for(int i=0;i<int(entries.size());++i)consider(i);

        if(candidate<0)
            return;

        const auto entry=entries[candidate];
        const auto key=videoMetadataKey(entry);
        if(!videoMetadataCache.count(key)&&!makeVideoMetadataCacheRoom())
            return;
        const auto generation=videoGeneration;

        const std::string origin=gCoreUrl;
        const std::string profile=deviceProfilePath();
        const int posterWidth=std::clamp(X(350),1,768);
        const int posterHeight=std::clamp(Y(525),1,768);

        const auto profileRevision=videoMetadataScope.profile;
        const auto cacheEpoch=videoMetadataScope.artworkEpoch;
        const bool wantPoster=localSearch||!videosActive||suiteosd::VideoPosterNeeded(videoGrid,videoDetails,candidate==videoSelected);
        // Keep the title visible during promotion. No pixels or cast are copied.
        suiteosd::CoreMovieResolution prior;
        std::string priorScope;
        std::chrono::steady_clock::time_point priorTime{};
        const auto previous=videoMetadataCache.find(key);
        if(previous!=videoMetadataCache.end() && work==suiteosd::VideoMetadataWork::Poster){
            prior=previous->second.result;
            priorScope=previous->second.credentialScope;
            priorTime=previous->second.cachedAt;
        }
        // Reuse a still-current exact series/episode response across a group
        // and its representative file, never by title or by series name alone.
        const std::string evidence=entry.directory?entry.seriesEvidenceKey:entry.inventoryKey;
        suiteosd::CoreSeriesResolution priorSeries;
        suiteosd::VideoSeriesLookup priorLookup;
        std::string seriesScope;
        std::chrono::steady_clock::time_point seriesTime{};
        bool priorSeasonRequested=false,priorLocalPoster=false,priorSeriesPending=false;
        if(previous!=videoMetadataCache.end()&&previous->second.localSeries){
            priorLocalPoster=previous->second.localPoster&&previous->second.poster.valid();
            priorSeriesPending=previous->second.seriesPending;
        }
        for(const auto &[cacheKey,read]:videoMetadataCache){
            (void)cacheKey;
            if(!read.localSeries||read.seriesEvidence!=evidence||read.seriesResult.status!="matched"||
               read.credentialScope.empty()||
               (entry.seriesGroup==suiteosd::VideoSeriesGroup::Season&&!read.seasonRequested)||
               std::chrono::steady_clock::now()-read.cachedAt>=std::chrono::minutes(30))continue;
            priorSeries=read.seriesResult;priorLookup=read.seriesLookup;seriesScope=read.credentialScope;seriesTime=read.cachedAt;
            priorSeasonRequested=read.seasonRequested;break;
        }
        auto *cache=&nativeHome;
        task.key=key;
        task.generation=generation;

        task.job=suiteosd::dispatchAsync(
            "video_metadata_submit",
            [entry,key,generation,origin,profile,cache,profileRevision,cacheEpoch,posterWidth,posterHeight,wantPoster,prior,priorScope,priorTime,evidence,priorSeries,priorLookup,seriesScope,seriesTime,priorSeasonRequested,priorLocalPoster,priorSeriesPending]{
                VideoMetadataRead read;
                read.key=key;
                read.generation=generation;read.profile=profileRevision;read.epoch=cacheEpoch;

                try{
                    // NFO-only episodes may not be identifiable in the lightweight
                    // inventory. Inspect only this visible file on the existing worker
                    // before sending a movie lookup, never on the render thread.
                    auto local=entry;
                    if(!local.directory)suiteosd::ReadVideoNfo(local);
                    if(local.episode.known){
                        read.localSeries=true;read.ok=true;read.result.status="not_found";
                        read.cachedAt=std::chrono::steady_clock::now();
                        read.posterDeferred=!wantPoster;
                        read.seriesEvidence=evidence;
                        const auto query=suiteosd::VideoSeriesLookupFor(local);
                        read.seriesLookup=query;
                        if(wantPoster&&!suiteosd::dispatchCancelled()){
                            if(priorSeriesPending&&priorLocalPoster)read.localPoster=true;
                            else{
                                const auto bytes=suiteosd::ReadVideoSeriesArtwork(local);
                                if(!bytes.empty())read.poster=suiteosd::LoadArtworkBytes(bytes,posterWidth,posterHeight);
                                read.localPoster=read.poster.valid();
                            }
                        }
                        if(!query.valid())return read;
                        // Let existing local cover pixels paint first. The same
                        // bounded worker then enriches only this visible card.
                        if(read.localPoster&&!priorLocalPoster&&!priorSeriesPending&&priorSeries.status.empty()){
                            read.seriesPending=true;
                            return read;
                        }
                        suiteosd::CoreAdminClient client(origin);
                        suiteosd::DeviceCredential saved;
                        if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))
                            return read;
                        if(!cache->privateArtwork.current(cacheEpoch)||profileRevision!=gProfileRevision.load()||
                           suiteosd::dispatchCancelled())return read;
                        read.credentialScope=client.artworkCredentialScope();
                        const bool season=local.seriesGroup==suiteosd::VideoSeriesGroup::Season;
                        if(!seriesScope.empty()&&seriesScope==read.credentialScope&&priorSeries.status=="matched"&&priorLookup==query){
                            read.seriesResult=priorSeries;read.cachedAt=seriesTime;
                            read.seasonRequested=priorSeasonRequested;
                        }else{
                            read.seasonRequested=season;
                            const auto status=client.publicResolveEpisode("default",query.title,query.season,query.episode,
                                query.year,query.episodeTitle,season,read.seriesResult);
                            if((status.http==401||status.http==403)&&profileRevision==gProfileRevision.load())
                                cache->denyMovieArtwork(cacheEpoch);
                            read.ok=status.ok;
                            if(!cache->privateArtwork.current(cacheEpoch)||!read.ok)return read;
                            cache->privateArtwork.authorized(cacheEpoch);
                        }
                        read.result.status=read.seriesResult.status;
                        if(read.result.status!="matched")return read;
                        const auto &match=read.seriesResult;
                        read.seriesDisplay=local.seriesGroup==suiteosd::VideoSeriesGroup::Series?match.series:
                            season?match.season:match.episode;
                        read.seriesArtwork=!read.seriesDisplay.posterReference.empty()?read.seriesDisplay:match.series;
                        if(wantPoster&&!read.localPoster&&!read.seriesArtwork.posterReference.empty())
                            read.poster=cache->candidateArtwork(client,read.seriesArtwork,"poster",posterWidth,
                                posterHeight,profileRevision,cacheEpoch,read.artworkHttp,
                                [&](const std::string &bytes){return suiteosd::LoadArtworkBytes(bytes,posterWidth,posterHeight);});
                        return read;
                    }
                    suiteosd::CoreAdminClient client(origin);
                    suiteosd::DeviceCredential saved;

                    if(!suiteosd::loadDeviceProfile(
                           profile,origin,saved) ||
                       !client.setDeviceCredential(saved))
                        return read;

                    if(!cache->privateArtwork.current(cacheEpoch) ||
                       profileRevision!=gProfileRevision.load() || suiteosd::dispatchCancelled())return read;
                    read.credentialScope=client.artworkCredentialScope();
                    if(suiteosd::ReuseVideoViewMatch(priorScope,read.credentialScope,
                           prior.status,std::chrono::steady_clock::now()-priorTime)){
                        read.result=prior;
                        read.cachedAt=priorTime;
                        read.ok=true;
                        suiteosd::homeTrace("video_view_match_reuse");
                    }else{
                        suiteosd::homeTrace("video_resolve_start");
                        const auto status=client.publicResolveMovie(
                            "default",entry.metadata.title,entry.metadata.year,read.result);
                        suiteosd::homeTrace("video_resolve_end");
                        if((status.http==401||status.http==403)&&profileRevision==gProfileRevision.load())
                            cache->denyMovieArtwork(cacheEpoch);
                        if(!cache->privateArtwork.current(cacheEpoch))return read;
                        read.ok=status.ok;
                        if(read.ok)cache->privateArtwork.authorized(cacheEpoch);
                        read.cachedAt=std::chrono::steady_clock::now();
                    }

                    if(read.ok && read.result.status=="matched" &&
                       !read.result.movie.posterReference.empty()){
                        if(!wantPoster){
                            read.posterDeferred=true;
                            return read;
                        }

                        try{
                        read.poster=cache->candidateArtwork(client,read.result.movie,"poster",
                            posterWidth,posterHeight,profileRevision,cacheEpoch,read.artworkHttp,
                            [&](const std::string &bytes){
                                return suiteosd::LoadArtworkBytes(bytes,posterWidth,posterHeight);
                            });
                        }catch(...){
                            read.poster={};
                        }
                    }

                }catch(...){
                    read.ok=false;
                }

                return read;
            },videoMetadataCancel);
        }
    }

    void pollVideoMetadata()
    {
        std::set<std::string> changed;

        for(auto &task:videoMetadataJobs){
        if(task.job.valid() &&
           task.job.wait_for(
               std::chrono::seconds(0))
               ==std::future_status::ready){

            try{
                auto read=task.job.get();

                if((videosActive||homeVideoDashboard()||localVideoSearchActive()) &&
                   read.generation==videoGeneration&&read.profile==gProfileRevision.load()&&
                   nativeHome.privateArtwork.current(read.epoch)){

                    isyslog(
                        "SUITEOSD_MPAPI VIDEO_METADATA status=%s",
                        read.ok
                            ?read.result.status.c_str()
                            :"unavailable");

                    isyslog(
                        "SUITEOSD_MPAPI VIDEO_ARTWORK http=%d decoded=%d",
                        read.artworkHttp,
                        read.poster.valid()?1:0);

                    const auto key=read.key;
                    read.attemptedAt=std::chrono::steady_clock::now();
                    if(read.cachedAt==std::chrono::steady_clock::time_point{})
                        read.cachedAt=read.attemptedAt;

                    if(!visibleVideoKeys().count(key))continue;
                    auto old=videoMetadataCache.find(key);
                    bool paint=(read.ok&&read.result.status=="matched")||read.poster.valid();
                    if(old!=videoMetadataCache.end()){
                        auto &previous=old->second;
                        const bool sameScope=!read.credentialScope.empty()&&
                            read.credentialScope==previous.credentialScope;
                        if(!read.ok&&previous.ok&&sameScope&&!previous.seriesPending){
                            // A transient refresh failure must not blank a still
                            // authorized view. The retry clock is independent.
                            previous.attemptedAt=read.attemptedAt;
                            continue;
                        }
                        const auto &a=previous.display();
                        const auto &b=read.display();
                        const bool oldMatch=previous.ok&&previous.result.status=="matched";
                        const bool newMatch=read.ok&&read.result.status=="matched";
                        const bool sameMovie=sameScope&&oldMatch&&newMatch&&
                            a.externalNamespace==b.externalNamespace&&a.externalId==b.externalId;
                        const auto &pa=previous.artwork(),&pb=read.artwork();
                        const bool samePoster=sameMovie&&pa.externalNamespace==pb.externalNamespace&&
                            pa.externalId==pb.externalId&&pa.posterReference==pb.posterReference;
                        if(read.localSeries&&read.localPoster&&!read.poster.valid()&&previous.localPoster){
                            read.poster=std::move(previous.poster);
                            read.posterSerial=previous.posterSerial;
                            read.posterDeferred=false;
                            paint=oldMatch!=newMatch||a.title!=b.title||a.overview!=b.overview||
                                a.releaseDate!=b.releaseDate;
                        }else
                        if(samePoster&&previous.localPoster==read.localPoster&&previous.poster.valid()&&!read.poster.valid()){
                            // Same newly confirmed reference: keep the current
                            // visible raster on a failed or deferred fetch.
                            read.poster=std::move(previous.poster);
                            read.posterSerial=previous.posterSerial;
                            read.posterDeferred=false;
                            paint=a.title!=b.title||a.originalTitle!=b.originalTitle||
                                a.overview!=b.overview||a.releaseDate!=b.releaseDate||
                                a.backdropReference!=b.backdropReference;
                        }else{
                            const bool sameRaster=previous.poster.width==read.poster.width&&
                                previous.poster.height==read.poster.height&&previous.poster.argb==read.poster.argb;
                            if((samePoster||(read.localPoster&&previous.localPoster))&&sameRaster)read.posterSerial=previous.posterSerial;
                            paint=oldMatch!=newMatch||
                                (oldMatch&&newMatch&&(!sameMovie||a.title!=b.title||
                                a.originalTitle!=b.originalTitle||a.overview!=b.overview||
                                a.releaseDate!=b.releaseDate||a.backdropReference!=b.backdropReference))||
                                !sameRaster;
                        }
                        videoMetadataCache.erase(old);
                    }
                    if(makeVideoMetadataCacheRoom(videoRasterBytes(read.poster))){
                        if(!read.posterSerial)read.posterSerial=++videoPosterSerial;
                        videoMetadataCache[key]=std::move(read);
                    }else paint=true;
                    if(paint)changed.insert(key);
                }
            }catch(...){
                esyslog(
                    "SUITEOSD_MPAPI VIDEO_METADATA worker_failed");
            }
        }

        }

        scheduleVideoMetadata();
        if(changed.empty())return;
        if(localVideoSearchActive()){if(osd)draw();return;}
        if(!videosActive){homeDirtySections.insert(suiteosd::Navigation::kContinue);homeDirtySections.insert(suiteosd::Navigation::kVideoNew);if(homeAnimation.strip)homeAnimation.refreshAll=true;return;}
        if(syncVideoMetadataScope() || !osd || videoLoading || !videoGrid || videoDetails || videoFilterOpen || searchActive){
            draw();
            return;
        }
        // The current page and focus were painted by the navigation path.
        // Repaint complete panels, including placeholders, in one flush.
        suiteosd::PerfStage render("video_grid_update_begin","video_grid_update_end");
        drawVideoGrid(&changed);
        flushHomeOsd();
    }

    const suiteosd::CoreMetadataCandidate *resolvedVideo(
        const suiteosd::VideoEntry &entry) const
    {
        if(!suiteosd::VideoMetadataEligible(entry)||entry.directory||entry.episode.known)
            return nullptr;

        const auto it=videoMetadataCache.find(
            videoMetadataKey(entry));

        if(it==videoMetadataCache.end() || it->second.localSeries || !it->second.ok ||
           it->second.result.status!="matched")
            return nullptr;

        return &it->second.result.movie;
    }

    const suiteosd::CoreMetadataCandidate *resolvedSeriesVideo(const suiteosd::VideoEntry &entry)const{
        const auto it=videoMetadataCache.find(videoMetadataKey(entry));
        if(it==videoMetadataCache.end()||!it->second.localSeries||!it->second.ok||
           it->second.result.status!="matched"||it->second.seriesDisplay.title.empty())return nullptr;
        return &it->second.seriesDisplay;
    }
    std::string videoDisplayTitle(const suiteosd::VideoEntry &entry,bool inSeries=false)const{
        if(const auto *movie=resolvedVideo(entry))return movie->title;
        if(const auto *episode=resolvedSeriesVideo(entry)){
            if(entry.seriesGroup==suiteosd::VideoSeriesGroup::Series)return episode->title;
            if(entry.seriesGroup==suiteosd::VideoSeriesGroup::Season)return entry.title;
            auto identity=entry.episode;
            if(!identity.groupable()){
                const auto &lookup=videoMetadataCache.at(videoMetadataKey(entry)).seriesLookup;
                identity={true,lookup.title,lookup.episodeTitle,"resolved",lookup.season,lookup.episode};
            }
            const auto code=suiteosd::VideoEpisodeLabel(identity);
            if(!code.empty())return (inSeries?std::string{}:identity.seriesTitle+" · ")+code+" · "+episode->title;
        }
        return suiteosd::VideoDisplayTitle(entry,inSeries);
    }

    const suiteosd::Artwork *videoPoster(
        const suiteosd::VideoEntry &entry) const
    {
        if(!suiteosd::VideoMetadataEligible(entry))
            return nullptr;

        const auto it=videoMetadataCache.find(
            videoMetadataKey(entry));

        if(it==videoMetadataCache.end() || !it->second.poster.valid() ||
           (entry.episode.known&&!it->second.localSeries))
            return nullptr;

        return &it->second.poster;
    }

    void startVideoRead()
    {
        if(videoReadJob.valid())
            return;

        const auto browser=videoBrowser;
        const auto generation=videoGeneration;
        const bool facets=videoQuery.needsFacets(),subtree=videoQuery.allFolders;

        videoReadPending=false;

        // The worker owns a browser copy and never accesses
        // the OSD or the VDR playback device.
        auto task=std::make_shared<
            std::packaged_task<VideoReadback()>>(
            [browser,generation,facets,subtree](){
                VideoReadback result;
                result.generation=generation;

                try{
                    result.entries=subtree?browser.SubtreeEntries():browser.Entries();
                    if(facets){for(auto &entry:result.entries)suiteosd::ReadVideoNfo(entry);result.facets=true;}
                }catch(...){
                    result.failed=true;
                }

                return result;
            });

        videoReadJob=task->get_future();

        if(!videoReadWorker().submit([task](){(*task)();})){
            videoReadJob={};
            videoLoading=false;
            videoNotice="Videoabfrage nicht verfügbar";
        }
    }

    void pollVideoEntries()
    {
        if(!videoReadJob.valid())
            return;

        if(videoReadJob.wait_for(
            std::chrono::seconds(0))
            !=std::future_status::ready)
            return;

        VideoReadback result;

        try{
            result=videoReadJob.get();
        }catch(const std::exception &){
            videoLoading=false;

            if(videoReadPending && videosActive){
                videoLoading=true;
                startVideoRead();
            }else if(videosActive){
                videoNotice="Videoabfrage abgebrochen";
                draw();
            }

            return;
        }

        if(result.generation==videoGeneration &&
           videosActive){

            videoInventory=std::move(result.entries);
            applyCachedVideoFacets();
            videoFacetsReady=result.facets;videoFacets=suiteosd::VideoFacets(videoInventory);
            videoLoading=false;

            if(result.failed)
                videoNotice="Verzeichnis konnte nicht gelesen werden";

            videoSelected=0;
            if(videoViewRestoreKey.empty())videoFirst=0;
            projectVideos(videoViewRestoreKey);videoViewRestoreKey.clear();

            if(!videoRestoreSelection.inventory.empty()){
                const auto found=std::find_if(
                    videoEntries.begin(),videoEntries.end(),
                    [&](const suiteosd::VideoEntry &entry){
                        return videoRestoreSelection.matchesLocal(entry,gProfileRevision.load());
                    });

                if(found!=videoEntries.end()){
                    videoSelected=int(std::distance(
                        videoEntries.begin(),found));

                    videoFirst=std::clamp(
                        videoRestoreFirst,0,
                        std::max(0,int(videoEntries.size())-10));

                    normalizeVideoSelection();
                }

                if(videoHomeDetailPending&&found!=videoEntries.end()){videoDetails=true;videoDetailOffset=0;}
                videoHomeDetailPending=false;
                videoRestoreSelection={};
            }

            // Start missing visible work before the first potentially slow flush.
            syncVideoMetadataScope();
            scheduleVideoMetadata();
            isyslog("SUITEOSD_MPAPI VIDEO_READ_COMPLETE entries=%zu",
                videoEntries.size());

            draw();
        }

        if(videoReadPending && videosActive)
            startVideoRead();
    }

    void refreshVideoEntries()
    {
        retireVideoMetadata();
        retireVideoFacets();
        ++videoGeneration;
        videoEntries.clear();videoInventory.clear();videoFacets={};videoFacetsReady=false;videoCount=videoVisibleCount=0;
        suiteosd::homeTrace("video_inventory_begin");
        videoLoading=true;
        videoReadPending=true;

        if(!videoReadJob.valid())
            startVideoRead();
    }

    void openVideoBrowser(bool refresh=true)
    {
        videoHomeDetailPending=false;
        videoQuery={};videoFilterOpen=false;videoFolderStates.clear();videoViewRestoreKey.clear();nativeHome.videoFacetMemory.expire();
        syncVideoMetadataScope();
        videosActive=true;
        traceVideoMemory("open");
        videoDetails=false;
        videoDetailOffset=0;
        videoSelected=0;
        videoFirst=0;
        videoNotice.clear();

        videoReturnSession=0;
        videoPositionKey={};
        videoPosition={};
        refreshVideoBookmarks();
        videoBrowser=suiteosd::VideoBrowser{};
        videoRestoreSelection={};
        if(!videoBrowser.Open(videoDirectory()))
            videoNotice="Videoverzeichnis nicht verfügbar";

        if(refresh)
            refreshVideoEntries();
    }

    void restoreVideoBrowser()
    {
        auto saved=std::move(videoBrowserReturn);
        videoBrowserReturn={};

        if(!saved.pending ||
           !saved.selected.currentLocal(gProfileRevision.load()) ||
           saved.source!=videoDirectory())
            return;

        if(saved.fromSearch){
            openSearch();
            searchNav.query=std::move(saved.searchQuery);
            searchNav.tab=suiteosd::SearchTab::Videos;
            searchNav.page=suiteosd::SearchPage::Results;
            searchNav.offset=saved.searchOffset;
            searchVideoRestoreKey=std::move(saved.selected.inventory);
            fetchSearch();
            return;
        }

        if(saved.homeSection==suiteosd::Navigation::kContinue||saved.homeSection==suiteosd::Navigation::kVideoNew){
            homeVideoRestoreSection=saved.homeSection;
            homeVideoRestoreKey=saved.selected.inventory;
            return;
        }
        openVideoBrowser(false);
        videoGrid=saved.grid;
        videoQuery=saved.query;

        // Walk only through validated browser entries.
        const auto relative=saved.directory.lexically_relative(
            videoBrowser.Current());

        for(const auto &part:relative){
            if(part==".")
                continue;

            if(part=="..")
                break;

            const auto entries=videoBrowser.Entries();

            const auto found=std::find_if(
                entries.begin(),entries.end(),
                [&](const suiteosd::VideoEntry &entry){
                    return entry.directory &&
                           entry.path.filename()==part;
                });

            if(found==entries.end() ||
               !videoBrowser.Enter(*found))
                break;
        }

        videoPositionKey=saved.selected;
        videoPosition=saved.position;
        videoReturnSession=saved.session;
        if(videoBookmark.take(videoReturnSession,videoPosition)){
            videoBookmarkDirty=false;
            isyslog("SUITEOSD_MPAPI BOOKMARK_APPLIED phase=return visible=%d",int(videoPosition.position>=1000));
        }
        videoRestoreSelection=saved.selected;
        videoRestoreFirst=saved.first;
        refreshVideoEntries();

        nav.sideIndex=suiteosd::Navigation::kVideosItem;

        isyslog(
            "SUITEOSD_MPAPI VIDEO_BROWSER_RESTORED view=%s",
            videoGrid?"grid":"list");
    }


    void drawVideoDetails()
    {
        if(videoEntries.empty() ||
           videoSelected<0 ||
           videoSelected>=int(videoEntries.size())){
            videoDetails=false;
            return;
        }

        const auto &entry=videoEntries[videoSelected];
        const auto *movie=resolvedVideo(entry);
        const auto *poster=videoPoster(entry);
        const auto *backdrop=currentVideoBackdrop();

        suiteosd::DetailMetadata detail;

        detail.title=videoDisplayTitle(entry);
        if(entry.episode.groupable())detail.originalTitle=entry.episode.seriesTitle;

        if(entry.metadata.year>0)
            detail.release=
                std::to_string(entry.metadata.year);

        if(movie){
            if(!movie->title.empty())
                detail.title=movie->title;

            detail.originalTitle=movie->originalTitle;
            detail.overview=movie->overview;

            if(!movie->releaseDate.empty())
                detail.release=movie->releaseDate;
        }

        if(const auto *episode=resolvedSeriesVideo(entry)){
            detail.overview=episode->overview;
            if(!episode->releaseDate.empty())detail.release=episode->releaseDate;
        }

        std::map<std::string,suiteosd::Artwork> emptyPortraits;
        auto *portraits=&emptyPortraits;

        const auto castIt=videoCastCache.find(
            videoMetadataKey(entry));

        if(movie &&
           castIt!=videoCastCache.end() &&
           castIt->second.movieId==movie->externalId){

            portraits=&castIt->second.portraits.images;
            for(const auto &person:castIt->second.people){
                suiteosd::PersonCredit credit;

                credit.name=person.member.name;
                credit.role=person.member.role;
                credit.character=
                    person.member.characterName;

                credit.portraitArtworkId=person.portraitId;

                suiteosd::AddCredit(
                    detail,std::move(credit));
            }
        }else{
            const auto read=videoMetadataCache.find(videoMetadataKey(entry));
            detail.loading=read==videoMetadataCache.end()||
                (!read->second.localSeries||read->second.seriesPending);
        }

        videoCastNav.Reconcile(
            int(detail.people.size()));

        suiteosd::Artwork heroPoster;

        if(poster && poster->valid()){
            heroPoster=*poster;

            suiteosd::ExpandArtwork(
                heroPoster,
                std::max(1,X(262)),
                std::max(1,Y(402)));
        }

        const suiteosd::Artwork empty;

        const auto lines=suiteosd::HeroLines(
            suiteosd::RecordingDetailText(
                detail,detail.overview),
            fontBody,X(suiteosd::kHeroTextWidth));

        videoDetailOffset=std::clamp(
            videoDetailOffset,0,
            std::max(0,int(lines.size())-
                suiteosd::kHeroTextRows));

        fill(0,0,1600,900,kBackground);
        fill(0,0,1600,84,kSurface);

        printFit(52,22,"VDR Suite",
            fontCinemaBrand,kText,240);

        printFit(315,22,"Filmdetails",
            fontCinemaBrand,kText,900);

        suiteosd::DrawRecordingHero(
            osd,width,height,
            fontTitle,fontBody,fontSmall,
            detail,entry.title,
            entry.metadata.language,
            detail.overview,
            backdrop?*backdrop:empty,
            heroPoster,
            videoDetailOffset,
            &videoCastNav,
            *portraits,
            true,
            !movie,
            true);

        fill(0,820,1600,900,kBackground);

        if(videoCastNav.active){
            printFit(52,838,"OK: Person suchen",fontBody,kText,800);
            printFit(900,838,"Hoch / Zurück: Details",fontSmall,kMuted,640);
        }else{
            drawVideoPlaybackActions(838);
            if(!detail.people.empty())
                drawVideoColorAction(900,838,0xff2878dc,"Personen",640);
        }
    }

    void playbackMeter(int x,int y,int width,double position,double duration){
        if(duration>0 && position>=0)
            cinemaProgress(x,y,width,int(100*std::clamp(position/duration,0.0,1.0)));
    }
    suiteosd::VideoPosition videoEntryPosition(const suiteosd::VideoEntry &entry)const{
        if(suiteosd::VideoPlaylistEntry(entry))return {};
        if(videoBookmarks.available())return videoBookmarks.position(entry);
        // Older providers only announce the last return; an SSE reconnect is not
        // a native bookmark mutation. Keep the actual profile and file fence.
        return videoPositionKey.matchesLocal(entry,gProfileRevision.load())
            ?videoPosition:suiteosd::VideoPosition{};
    }
    suiteosd::VideoPlaybackActions videoPlaybackActions()const{
        if(videoSelected<0 || videoSelected>=int(videoEntries.size()) || videoLoading)return {};
        const auto &entry=videoEntries[videoSelected];
        return suiteosd::VideoPlaybackActionsFor(entry.directory,videoEntryPosition(entry).position>0,suiteosd::VideoPlaylistEntry(entry));
    }
    void drawVideoColorAction(int x,int y,tColor color,const char *label,int w){
        fill(x,y+6,x+46,y+26,color);
        printFit(x+62,y,label,fontBody,kText,w-62);
    }
    void drawVideoPlaybackActions(int y){
        const auto actions=videoPlaybackActions();
        printFit(52,y,actions.primary,fontBody,kText,230);
        if(actions.restart)
            drawVideoColorAction(300,y,0xFFF12449U,"Von Anfang an",320);
    }

    // Same Home frame and poster crop/fade. Store only bounded composites
    // in the existing LRU; a serial (not a reused map address) fences artwork.
    void drawVideoCardArtwork(const suiteosd::VideoEntry &entry,int x,int y,bool selected,bool home=false){
        using VL=suiteosd::VideoCardLayout;
        const int w=home?HL::cardWidth:VL::width,h=home?HL::cardHeight:VL::height,
            pw=home?HL::posterW:VL::posterWidth,ph=home?HL::posterH:VL::posterHeight;
        const auto &frame=cinemaFrame(x,y,w,h,HL::radius,
            selected?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Poster,!home);
        const auto *poster=videoPoster(entry);
        if(!poster){
            drawCinemaImage(frame.image,frame.x,frame.y);
            if(suiteosd::VideoPlaylistEntry(entry)){
                printFit(x+VL::inset,y+VL::posterHeight/2,"Wiedergabeliste",fontBody,kMuted,VL::width-2*VL::inset);
            }else if(entry.directory){
                const char* type=entry.seriesGroup==suiteosd::VideoSeriesGroup::Series?"Serie":
                    entry.seriesGroup==suiteosd::VideoSeriesGroup::Season?"Staffel":"Ordner";
                printFit(x+VL::inset,y+VL::posterHeight/2,type,fontLarge,kMuted,VL::width-2*VL::inset);
            }
            else missingArtwork(x,y,w,y+ph/2-15);
            return;
        }
        const auto serial=videoMetadataCache.at(videoMetadataKey(entry)).posterSerial;
        const std::array<int,7> geom{{x,y,w,h,HL::radius,int(selected),home?5+nav.SidebarState():4}};
        const auto key=std::make_pair(geom,serial);
        auto it=cinematicComposites.find(key);
        if(it==cinematicComposites.end()){
            auto patch=frame;
            auto artwork=suiteosd::CoverHomePoster(*poster,std::max(1,X(pw)),
                std::max(1,Y(ph)),0);
            suiteosd::CinematicArtwork(patch,artwork,X(x)+(X(w)-artwork.width)/2,
                Y(y+1),X(x),Y(y),X(w),Y(h),X(HL::radius),
                std::max(1.0,(selected?3.5:1.2)*width/1600.0));
            const auto bytes=[](const auto &p){return p.image.argb.capacity()*sizeof(uint32_t);};
            while(cinematicComposites.size()&&(cinematicComposites.size()>=80||cinematicComposites.totalWeight(bytes)+bytes(patch)>16U*1024U*1024U))cinematicComposites.evictOldest();
            it=cinematicComposites.emplace(key,std::move(patch)).first;
        }
        drawCinemaImage(it->second.image,it->second.x,it->second.y);
    }

    void drawVideoGrid(const std::set<std::string> *changed)
    {
        for(int cell=0;cell<videoPageSize();++cell){
            const int index=videoFirst+cell;

            if(index>=int(videoEntries.size()))
                break;

            const auto &entry=videoEntries[index];
            if(!suiteosd::VideoGridNeedsPaint(entry,changed))continue;
            suiteosd::homeTrace("video_grid_cell");
            const auto &metadata=entry.metadata;

            std::string displayTitle=videoDisplayTitle(entry,videoQuery.seriesView);

            std::string facts;

            if(!entry.directory){
                if(metadata.year > 0)
                    facts=std::to_string(metadata.year);

                if(!metadata.language.empty()){
                    if(!facts.empty())facts+=" · ";
                    facts+=metadata.language;
                }
            }


            using VL=suiteosd::VideoCardLayout;
            const int x=VL::x(cell),y=VL::top;
            const bool selected=index==videoSelected;
            drawVideoCardArtwork(entry,x,y,selected);

            const auto position=videoEntryPosition(entry);
            if(position.position>0)facts=position.label();
            printFit(x+VL::inset,y+VL::titleY,displayTitle,
                fontBody,kText,VL::width-2*VL::inset);
            printFit(x+VL::inset,y+VL::timeY,
                entry.seriesGroup!=suiteosd::VideoSeriesGroup::None?std::to_string(entry.episodeCount)+" Folgen":
                    entry.directory?"Öffnen":suiteosd::VideoPlaylistEntry(entry)?"M3U · Abspielen":(facts.empty()?"Abspielen":facts),
                fontSmall,kMuted,VL::width-2*VL::inset);
            if(position.position>0)
                playbackMeter(x+VL::inset,y+VL::progressY,
                    VL::width-2*VL::inset,position.position,position.duration);

        }
    }

    void drawVideoBrowser()
    {
        syncVideoMetadataScope();
        if(videoFilterOpen){drawVideoFilters();return;}
        if(videoDetails && !videoEntries.empty()){
            drawVideoDetails();
            return;
        }

        drawCinemaImage(cinematicBackground(false,true),0,0);
        fill(0,0,1599,78,kSurface);

        printFit(52,22,"VDR Suite",
            fontCinemaBrand,kText,220);

        printFit(315,22,videoQuery.seriesView?"Videothek · Serien":"Videothek",
            fontCinemaBrand,kFocus,900);

        std::string breadcrumb=videoBrowser.Current().string()+(videoQuery.allFolders?" · Unterordner":"");
        if(videoQuery.seriesView&&!videoQuery.seriesKey.empty()){
            const auto separator=videoQuery.seriesKey.find(char(0));
            breadcrumb=videoQuery.seriesKey.substr(separator==std::string::npos?0:separator+1);
            if(videoQuery.season>=0)breadcrumb+=" · Staffel "+std::to_string(videoQuery.season);
        }
        printFit(52,103,breadcrumb,fontBody,kMuted,930);
        printFit(1000,103,videoLoading?"":videoQuery.seriesView?
            std::to_string(videoVisibleCount)+" Folgen":
            std::to_string(videoVisibleCount)+" / "+std::to_string(videoCount)+" Videos"+(videoQuery.filtered()?" · Filter aktiv":""),fontSmall,kMuted,550);

        if(videoLoading){
            printFit(52,220,"Videos werden geladen ...",
                fontLarge,kText,1496);
        }else if(videoEntries.empty()){
            printFit(52,220,
                videoNotice.empty()
                    ?(videoQuery.seriesView?(videoFacetJob.valid()?"Serienmetadaten werden gelesen …":"Keine eindeutig erkannten Episoden"):
                       videoQuery.filtered()?"Keine passenden Videos":"Keine Videos oder Ordner vorhanden")
                    :videoNotice,
                fontLarge,kText,1496);
        }

        if(videoGrid){
            drawVideoGrid(nullptr);
        }else{
        for(int row=0;row<10;++row){
            const int index=videoFirst+row;

            if(index>=int(videoEntries.size()))
                break;

            const auto &entry=videoEntries[index];
                const auto &metadata=entry.metadata;

                std::string displayTitle=videoDisplayTitle(entry,videoQuery.seriesView);

                std::string facts;

                if(!entry.directory){
                    if(metadata.year > 0)
                        facts=std::to_string(metadata.year);

                    if(!metadata.language.empty()){
                        if(!facts.empty())facts+=" · ";
                        facts+=metadata.language;
                    }
                }

            const int y=155+row*60;
            const bool selected=index==videoSelected;

            panel(40,y,1520,54,true,
                selected?kHighlight:kSurface);

            printFit(62,y+12,
                entry.seriesGroup==suiteosd::VideoSeriesGroup::Series?"[Serie]":
                    entry.seriesGroup==suiteosd::VideoSeriesGroup::Season?"[Staffel]":
                    entry.directory?"[Ordner]":suiteosd::VideoPlaylistEntry(entry)?"[Playlist]":entry.episode.known?"[Folge]":"[Video]",
                fontSmall,kMuted,130);


            const auto position=videoEntryPosition(entry);
            if(position.position>0){
                playbackMeter(210,y+48,1020,position.position,position.duration);
                facts=position.label();
            }
            if(entry.seriesGroup!=suiteosd::VideoSeriesGroup::None)facts=std::to_string(entry.episodeCount)+" Folgen";
            printFit(1260,y+12,facts,
                fontSmall,kMuted,270);

            printFit(210,y+10,displayTitle,
                fontBody,kText,1020);
        }

        }

        if(!videoNotice.empty())
            printFit(52,770,videoNotice,
                fontSmall,kFocus,1496);

        fill(0,805,1600,900,kBackground);
        drawVideoPlaybackActions(830);
        if(videoPlaybackActions().info)
            printFit(640,830,"Info: Details",fontSmall,kText,154);
        drawVideoColorAction(800,830,0xff2878dc,videoGrid?"Liste":"Kacheln",215);
        drawVideoColorAction(1050,830,0xffe6bc42,"Filter / Sortieren",365);
        printFit(1430,830,"Zurück",fontBody,kText,150);
    }

    eOSState processVideoKey(eKeys key)
    {
        if(seenGraphicsRevision!=nativeHome.graphicsRevision()){
            seenGraphicsRevision=nativeHome.graphicsRevision();
            cinematicComposites.clear();
            draw(); // replace a cold neutral frame once, not on a timer
        }
        if(videoBookmarkDirty && videoReturnSession &&
           videoBookmark.take(videoReturnSession,videoPosition)){
            videoBookmarkDirty=false;
            isyslog("SUITEOSD_MPAPI BOOKMARK_APPLIED phase=late visible=%d",int(videoPosition.position>=1000));
            draw();
        }
        if(seenVideoBookmarkRevision!=videoBookmarkRevision){
            refreshVideoBookmarks();
            if(!videoDetails&&videoQuery.watch!=suiteosd::VideoWatch::All)projectVideos(currentVideoSelection(),videoSelected);
            draw();
        }
        if(syncVideoMetadataScope())draw();
        pollVideoEntries();
        pollVideoFacets();
        pollVideoOnline();
        pollVideoBookmarkDurations();
        pollVideoMetadata();
        pollVideoBackdrop();
        pollVideoCast();

        if(key&k_Release)
            return osContinue;

        const auto base=static_cast<eKeys>(
            key & ~k_Repeat);

        if(videoFilterOpen){
            if(base==kBack||base==kYellow){stopVideoOnline();videoFilterOpen=false;draw();}
            else if(base==kGreen){
                if(videoDraftQuery.allFolders!=videoQuery.allFolders){
                    videoOnlineNotice="Bereich zuerst mit OK anwenden";
                }else if(!videoOnlineActive){
                    videoOnlineCursor=0;videoOnlineActive=true;videoOnlineNotice.clear();startVideoFacets();scheduleVideoOnline();
                }
                draw();
            }
            else if(base==kUp||base==kDown){videoFilterRow=(videoFilterRow+(base==kUp?8:1))%9;if(videoFilterRow==4||videoFilterRow==5)startVideoFacets();draw();}
            else if(base==kLeft||base==kRight){changeVideoDraft(base==kLeft?-1:1);draw();}
            else if(base==kOk){
                if(videoFilterRow==8){videoDraftQuery={};}
                const bool scopeChanged=videoQuery.allFolders!=videoDraftQuery.allFolders;
                const bool viewChanged=videoQuery.seriesView!=videoDraftQuery.seriesView;
                if(scopeChanged){videoDraftQuery.seriesKey.clear();videoDraftQuery.season=-1;}
                stopVideoOnline();videoQuery=videoDraftQuery;videoFilterOpen=false;
                const auto key=viewChanged?std::string{}:currentVideoSelection();
                if(scopeChanged){videoViewRestoreKey=key;refreshVideoEntries();}
                else{
                    projectVideos(key,viewChanged?0:videoSelected);
                    if(videoQuery.seriesView&&!videoFacetsReady)startVideoFacets();
                    scheduleVideoMetadata();
                }
                draw();
            }
            return osContinue;
        }
        if(!videoDetails&&base==kYellow&&!videoLoading){
            videoDraftQuery=videoQuery;videoFilterRow=0;videoFilterOpen=true;
            draw();return osContinue;
        }
        if(videoDetails){
            const VideoCastRead *selectedCast=nullptr;

            if(videoSelected>=0 &&
               videoSelected<int(videoEntries.size())){

                const auto &entry=videoEntries[videoSelected];
                const auto *movie=resolvedVideo(entry);

                const auto it=videoCastCache.find(
                    videoMetadataKey(entry));

                if(movie &&
                   it!=videoCastCache.end() &&
                   it->second.movieId==movie->externalId)
                    selectedCast=&it->second;
            }

            const int castCount=selectedCast
                ?int(selectedCast->people.size()):0;

            videoCastNav.Reconcile(castCount);

            if(videoCastNav.active){

                if(base==kOk){
                    const int index=videoCastNav.selected;

                    if(selectedCast &&
                       index>=0 && index<castCount){

                        const std::string name=
                            selectedCast->people[index]
                                .member.name;

                        if(!name.empty())
                            openSearch(name);
                    }

                }else if(base==kBack ||
                         base==kInfo ||
                         base==kUp){

                    videoCastNav.Close();

                }else if(base==kLeft ||
                         base==kRight){

                    videoCastNav.Move(
                        base==kLeft?-1:1,castCount);
                }

                draw();
                return osContinue;
            }

            if((base==kDown || base==kBlue) &&
               castCount>0){

                videoCastNav.Open();
                draw();
                return osContinue;
            }


            if(base==kBack || base==kInfo){
                videoDetails=false;
                videoDetailOffset=0;
                if(videoQuery.watch!=suiteosd::VideoWatch::All)projectVideos(currentVideoSelection(),videoSelected);
                draw();
                return osContinue;
            }

            if(base==kUp || base==kDown){
                videoDetailOffset=std::max(
                    0,videoDetailOffset+
                        (base==kUp?-1:1));
                draw();
                return osContinue;
            }

            if(base==kLeft || base==kRight){
                if(videoSelected>=0 &&
                   videoSelected<int(videoEntries.size())){

                    const auto it=videoCastCache.find(
                        videoMetadataKey(
                            videoEntries[videoSelected]));

                    if(it!=videoCastCache.end()){
                        videoCastNav.active=true;
                        videoCastNav.Move(
                            base==kLeft?-1:1,
                            int(it->second.people.size()));
                        draw();
                    }
                }
                return osContinue;
            }

            if(base!=kOk && base!=kRed)
                return osContinue;
        }

        if(base==kInfo && !videoLoading &&
           !videoEntries.empty() &&
           !videoEntries[videoSelected].directory &&
           !suiteosd::VideoPlaylistEntry(videoEntries[videoSelected])){

            videoDetails=true;
            videoDetailOffset=0;
            videoCastNav.Close();
            videoNotice.clear();
            scheduleVideoMetadata();
            scheduleVideoBackdrop();
            scheduleVideoCast();
            draw();
            return osContinue;
        }

        if(base==kBack){
            if(videoQuery.seriesView){
                const auto key=suiteosd::BackVideoSeriesGroup(videoQuery);
                projectVideos(key,0);scheduleVideoMetadata();draw();return osContinue;
            }
            if(videoQuery.allFolders){
                videoQuery={};videoViewRestoreKey=currentVideoSelection();refreshVideoEntries();draw();return osContinue;
            }
            rememberVideoFolder();
            if(videoBrowser.Back()){
                videoSelected=0;
                restoreVideoFolder();
                videoNotice.clear();
                refreshVideoEntries();
            }else{
                traceVideoMemory("close");
                videosActive=false;
                retireVideoFacets();
                videoInventory.clear();videoEntries.clear();videoFolderStates.clear();
                homeVideoRequested=false;
                nativeHome.retireDetail(std::move(homeVideoJob));
                nativeHome.retireDetail(std::move(videoDurationsJob));
                retireVideoMetadata();
                clearVideoCardComposites();videoMetadataCache.clear();videoCastCache.clear();videoBackdrop={};
                traceVideoMemory("released");
                videoPixelPeak=0;
                ++videoGeneration;
                videoLoading=false;
                videoReadPending=false;
                videoRestoreSelection={};
                nav.sideFocused=true;
                nav.sideIndex=
                    suiteosd::Navigation::kVideosItem;
            }
        }else if(base==kBlue){
            videoGrid=!videoGrid;
            normalizeVideoSelection();

        }else if(base==kUp||base==kDown||
                 (videoGrid&&(base==kLeft||base==kRight))){

            if(base==kUp)
                videoSelected-=videoColumns();
            else if(base==kDown)
                videoSelected+=videoColumns();
            else if(base==kLeft)
                --videoSelected;
            else if(base==kRight)
                ++videoSelected;

            normalizeVideoSelection();

        }else if((base==kOk||base==kRed)&&!videoLoading&&
                 !videoEntries.empty()){
            const auto entry=videoEntries[videoSelected];

            if(entry.directory){
                if(base==kOk){
                    if(entry.seriesGroup!=suiteosd::VideoSeriesGroup::None){
                        if(suiteosd::OpenVideoSeriesGroup(videoQuery,entry)){
                            projectVideos({},0);scheduleVideoMetadata();draw();
                        }
                        return osContinue;
                    }
                    rememberVideoFolder();
                    if(!videoBrowser.Enter(entry))return osContinue;
                    videoSelected=0;
                    restoreVideoFolder();
                    videoNotice.clear();
                    refreshVideoEntries();
                }
            }else{
                if(launchLocalVideo(entry,base==kRed))return osEnd;

                videoNotice="Wiedergabe nicht verfügbar";
            }
        }else{
            return osContinue;
        }

        scheduleVideoMetadata();
        draw();
        return osContinue;
    }
    unsigned long seenWeatherRevision=0;
    bool weatherDetails=false;
    int weatherHourPage=0;
    void syncWeatherNavigation(){
        const auto &w=nativeHome.weather();
        nav.weatherRail=gWeatherRail&&w.visible()&&w.days()>0;
        nav.weatherSidebar=gWeatherSidebar&&w.visible();
        if(!nav.weatherSidebar&&nav.sideIndex==suiteosd::Navigation::kWeatherItem)nav.sideIndex=0;
        nav.section=std::min(nav.section,nav.Sections()-1);
        nav.firstVisibleSection=HL::firstRow(nav.section,nav.Sections(),nav.firstVisibleSection);
    }
    suiteosd::Timeline timeline;
    suiteosd::ZapSelection zapSelection;
    suiteosd::HeroZap heroZap;
    suiteosd::HeroFrameGate heroFrameGate;
    std::chrono::steady_clock::time_point nextZapRead{};
    suiteosd::SettingsNavigation settingsNav;
    bool settingsActive = false;
    std::string settingsNotice;
    suiteosd::CoreAdminClient coreAdmin{gCoreUrl};
    suiteosd::CoreAdminNavigation coreNav;
    // HTTP reads own their client on a worker, never the OSD/VDR objects.
    struct SearchRead {
        std::string origin, profile, query;
        suiteosd::CoreSearchRecording recording;
        int offset=0, selected=0;
        bool epg=false, detail=false, people=false, namedPerson=false, home=false, resume=false, history=false;
        std::int64_t position=-1;
        std::vector<std::string> nativeNames;
        unsigned long generation=0,recordingRevision=0,profileRevision=0;
    };
    struct SearchReadback {
        SearchRead request;
        suiteosd::CoreStatus status;
        suiteosd::CoreGlobalSearch results;
        suiteosd::CoreSearchEvent detail;
        std::string nativeId;
    };
    bool homeDetailPending=false;
    suiteosd::DispatchFuture<SearchReadback> searchJob;
    SearchRead pendingSearch;
    bool searchQueued=false;
    unsigned long searchGeneration=0;
    suiteosd::SearchNavigation searchNav;
    suiteosd::CorePersonSearch personSearch;
    suiteosd::CoreGlobalSearch globalSearch;
    bool searchActive = false;
    suiteosd::DispatchFuture<suiteosd::VideoSearchProjection> searchVideoJob;
    std::shared_ptr<std::atomic<bool>> searchVideoCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::VideoSearchProjection searchVideos;
    std::string searchVideoSource,searchVideoQuery,searchVideoRestoreKey;
    bool searchVideoAttempted=false;
    struct HomeRail {
        suiteosd::CoreHomePage page;
        suiteosd::CoreStatus status;
        bool attempted = false;
        bool stale = false, loading = false;
        suiteosd::CoreStatus lastReadFailure;
        suiteosd::HomeRailRetry retry;
        unsigned long requestId=0;
        NativeHomeCache::ProjectionStamp warm{};
        std::string warmCredential;
        int warmSeedFirst=-1;
    };
    std::map<int,HomeRail> homeRails;
    unsigned long seenRecordingRevision=0,seenProgressRevision=0,seenProgressScopeRevision=0,seenHomeProfileRevision=0;
    unsigned long seenMusicRevision=0,seenMusicHistoryRevision=0,seenMusicHistoryScopeRevision=0,historyArtworkGeneration=0;
    struct HistoryPlayReadback {suiteosd::CoreStatus status;suiteosd::MusicHomeCard music;};
    suiteosd::DispatchFuture<HistoryPlayReadback> historyPlayJob;
    std::shared_ptr<std::atomic<bool>> historyPlayCancel=std::make_shared<std::atomic<bool>>(false);
    std::string historyPlayKey;
    unsigned long historyPlayProfile=0,historyPlayScope=0,historyPlayRevision=0;
    std::set<int> homeDirtySections;
    struct HomeRead {
        unsigned long id=0;
        int section=-1, offset=0, year=0;
        suiteosd::HomeKind kind=suiteosd::HomeKind::New;
        std::string origin,profile,key;
        bool localHistory=false;
        long long queuedNs=0;
        unsigned long projectionProfile=0;
        std::uint64_t projectionStream=0,projectionVersion=0;
    };
    struct HomeReadback {
        HomeRead request; suiteosd::CoreStatus status; suiteosd::CoreHomePage page;
        std::string projectionCredential;
        std::chrono::steady_clock::time_point projectionBegan{};
    };
    suiteosd::DispatchFuture<HomeReadback> homeReadJob,homeSeriesJob;
    std::deque<HomeRead> homeReadQueue;
    struct HomeReadFlight {
        HomeRead request;
        std::shared_ptr<std::atomic<bool>> cancel;
    };
    HomeReadFlight homeReadFlight,homeSeriesFlight;
    bool homeReadBatch=false;
    void cancelHomeReads(){
        for(auto *flight:{&homeReadFlight,&homeSeriesFlight})
            if(flight->cancel)flight->cancel->store(true);
    }
    struct SeriesRepairReadback {
        unsigned long requestId=0;
        suiteosd::CoreHomeCard card;
        suiteosd::CoreStatus status;
    };
    suiteosd::DispatchFuture<SeriesRepairReadback> seriesRepairJob;
    unsigned long seriesRepairRequestId=0;
    std::set<std::string> seriesRepairAttempted;
    struct HomePosterRead {
        std::string key,nativeId,assetId,requestedArtworkId;
        std::set<std::string> attemptedArtworkIds;
        suiteosd::Artwork poster;
        suiteosd::CoreSearchEvent detail;
        suiteosd::CoreStatus detailStatus,artStatus;
        std::chrono::steady_clock::time_point fetched{},expires{};
        unsigned long generation=0,revision=0,detailRevision=0;
        NativeHomeCache::ArtworkEpoch cacheEpoch=0;
        unsigned retries=0;
        bool reused=false,metadataOnly=false,detailAttempted=false;
        std::vector<HomePosterRead> genreBatch;
    };
    std::map<std::string,suiteosd::DispatchFuture<HomePosterRead>> homePosterJobs;
    suiteosd::HomeLru<std::string,HomePosterRead> publicHomePosters;
    unsigned long homePosterGeneration=0,homePosterRevision=0;
    unsigned long homeReadSerial=0;
    std::string recommendedGenreId,recommendedGenreTitle;
    std::string randomFolderKey,randomFolderTitle;
    struct HomeCollection {
        suiteosd::HomeKind kind;
        std::string key,title;
        HomeRail rail;
        int offset=0,selected=0,first=0;
        std::vector<int> previous;
        bool localHistory=false;
    };
    std::vector<HomeCollection> homeCollections;
    Recording homeDetailRecording;
    std::int64_t homeResumeSeconds=-1;
    bool homeResumeDetail=false,homeHistoryDetail=false;
    bool searchFromReplay = false;
    int detailScroll = 0, searchOriginScroll = 0;
    std::string searchNotice;
    Recording searchRecording;
    suiteosd::CoreSearchEvent searchEvent;
    // Unmatched public recordings have their own read-only detail identity.
    suiteosd::CoreSearchRecording searchPublicRow;
    std::string searchPublicOrigin,searchPublicProfile;
    suiteosd::CreditNavigation searchPublicCast;
    RecordingDetailImage searchPublicArt;
    std::map<std::string,suiteosd::Artwork> searchPublicPortraits;
    std::shared_ptr<std::atomic<bool>> searchPublicCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::DispatchFuture<RecordingDetailImage> searchPublicArtJob;
    suiteosd::DispatchFuture<PortraitReadback> searchPublicPortraitJob;
    bool searchPublicDenied=false;
    struct SearchThumbnailTarget {
        std::string key;
        suiteosd::CoreSearchRecording recording;
        suiteosd::CoreSearchEvent epg;
        bool event=false;
    };
    struct SearchThumbnailReadback {
        std::string key;
        suiteosd::Artwork image;
    };
    suiteosd::DispatchFuture<SearchThumbnailReadback> searchThumbJob;
    std::shared_ptr<std::atomic<bool>> searchThumbCancel=std::make_shared<std::atomic<bool>>(false);
    std::map<std::string,suiteosd::Artwork> searchThumbs;
    struct SearchFrame {
        suiteosd::SearchNavigation nav;
        suiteosd::CorePersonSearch person;
        suiteosd::CoreGlobalSearch global;
        Recording recording;
        suiteosd::CoreSearchEvent event;
        suiteosd::CreditNavigation cast;
        int scroll;
        std::string notice;
        suiteosd::CoreSearchRecording publicRow;
        std::string publicOrigin,publicProfile;
        suiteosd::CreditNavigation publicCast;
    };
    std::vector<SearchFrame> searchHistory;
    suiteosd::CreditNavigation searchOriginCast;
    std::vector<suiteosd::CoreItem> coreBackends;
    std::vector<suiteosd::CoreItem> coreAccounts;
    std::vector<suiteosd::CoreItem> coreDevices;
    std::string coreNotice;
    bool timelineActive = false;
    struct TimelineRefresh {
        suiteosd::Timeline snapshot;
        int scheduleNumber=0;
        std::vector<suiteosd::TimelineEvent> schedule;
    };
    suiteosd::DispatchFuture<TimelineRefresh> timelineRefreshJob;
    unsigned long seenTimelineRevision=0;
    bool timelineFromHero = false;
    bool timelineGroupPicker=false;
    int timelineGroupCursor=0, timelineGroupChannelFirst=0;
    bool timelineGroupPreviewFocus=false;
    suiteosd::ChannelSchedule channelSchedule;
    std::vector<std::string> channelScheduleArtworkKeys;
    bool timelineDetails = false;
    bool timelineTimerConfirm = false;
    std::string timelineTimerNotice;
    std::map<std::string, suiteosd::Artwork> channelLogos;
    suiteosd::HomeLru<std::string, suiteosd::Artwork> &homeArtwork=nativeHome.artwork;
    // EPG details reuse NativeHomeCache's exact native event metadata.
    std::string epgDetailViewKey,epgDetailFocusKey,epgDetailArtworkKey,searchEpgNativeKey,searchEpgArtKey;
    Programme searchEpgNative;
    int epgDetailScroll=0;
    suiteosd::CreditNavigation epgDetailCast;
    std::vector<suiteosd::PersonCredit> epgDetailCredits;
    suiteosd::DispatchFuture<suiteosd::Artwork> searchEpgArtJob;
    std::shared_ptr<std::atomic<bool>> searchEpgArtCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::Artwork searchEpgArt;
    Snapshot data;
    unsigned long seenNativeRevision=0,seenGraphicsRevision=0;
    suiteosd::HomeLru<std::string,RecordingMeta> recordingMeta;
    std::map<std::string,suiteosd::DispatchFuture<RecordingDetailReadback>> cardJobs;
    std::map<std::string, RecordingDetailImage> recordingDetailImages;
    std::map<std::string,suiteosd::CoreSearchRecording> detailRows;
    suiteosd::DispatchFuture<RecordingDetailReadback> detailJob,detailArtworkJob;
    std::shared_ptr<std::atomic<bool>> detailCancel=std::make_shared<std::atomic<bool>>(false);
    unsigned long detailGeneration=0;
    suiteosd::CreditNavigation detailCastNav;
    std::map<std::string, suiteosd::Artwork> detailCastCache;
    suiteosd::DispatchFuture<PortraitReadback> portraitJob;
    std::string detailCastFile;
    unsigned long detailCastSerial=0;
    bool detailPortraitDenied=false;
    struct GenreReadback {
        std::string key;
        suiteosd::CoreStatus status;
        std::vector<suiteosd::BrowserEntry> entries;
        std::map<std::string,suiteosd::CoreSearchRecording> rows;
        std::map<std::string,RecordingMeta> cardMetadata;
        std::size_t unmatched=0;
    };
    suiteosd::DispatchFuture<GenreReadback> genreJob;
    std::shared_ptr<std::atomic<bool>> genreCancel=std::make_shared<std::atomic<bool>>(false);
    std::string genreRequested, genreNotice;
    bool genreAttempted=false;
    // Manual Genre is a Suite-owned edit; the local VDR recording remains untouched.
    struct GenreEditResult {
        unsigned long generation=0;
        bool write=false;
        suiteosd::CoreSearchRecording row;
        suiteosd::CoreRecordingGenre state;
        suiteosd::CoreStatus status;
        bool readback=false,uncertain=false;
    };
    suiteosd::DispatchFuture<GenreEditResult> genreEditJob;
    bool genreEditActive=false,genreEditReadPending=false,genreEditNeedsRead=false;
    unsigned long genreEditGeneration=0;
    Recording genreEditRecording;
    suiteosd::CoreSearchRecording genreEditRow;
    suiteosd::CoreRecordingGenre genreEditState;
    std::string genreEditNotice,genreEditOrigin,genreEditProfile;
    int genreEditSelected=0;
    static constexpr int genreEditVisible=8;
    enum class MetadataEditPage { Query, Candidates, Seasons, Episodes, Confirm, Withdraw };
    enum class MetadataEditOp { Read, Search, Seasons, Episodes, Assign, Withdraw };
    struct MetadataEditResult {
        unsigned long generation=0;
        MetadataEditOp operation=MetadataEditOp::Read;
        suiteosd::CoreSearchRecording row;
        suiteosd::CoreManualMetadata state;
        suiteosd::CoreMetadataPage page;
        suiteosd::CoreStatus status;
        bool readback=false;
    };
    struct MetadataEditFrame {
        MetadataEditPage page=MetadataEditPage::Query;
        suiteosd::CoreMetadataPage candidates;
        int selected=0;
        suiteosd::CoreMetadataCandidate series,season;
    };
    suiteosd::DispatchFuture<MetadataEditResult> metadataEditJob;
    bool metadataEditActive=false,metadataEditReadPending=false,metadataEditKnown=false;
    unsigned long metadataEditGeneration=0;
    Recording metadataEditRecording;
    suiteosd::CoreSearchRecording metadataEditRow;
    suiteosd::CoreManualMetadata metadataEditState;
    MetadataEditFrame metadataEditFrame;
    std::vector<MetadataEditFrame> metadataEditHistory;
    suiteosd::CoreMetadataCandidate metadataEditChoice;
    suiteosd::SearchNavigation metadataEditKeyboard;
    std::string metadataEditOrigin,metadataEditProfile,metadataEditNotice;
    bool metadataEditSeries=false;
    static constexpr int metadataEditVisible=6;
    struct HierarchyEditResult {
        unsigned long generation=0;
        bool write=false,readback=false;
        suiteosd::CoreSearchRecording row;
        suiteosd::CoreHomeCard member;
        suiteosd::CoreStatus status;
    };
    suiteosd::DispatchFuture<HierarchyEditResult> hierarchyEditJob;
    bool hierarchyEditActive=false,hierarchyEditKnown=false,hierarchyEditLabel=false,hierarchyEditPending=false;
    unsigned long hierarchyEditGeneration=0;
    Recording hierarchyEditRecording;
    suiteosd::CoreSearchRecording hierarchyEditRow;
    suiteosd::CoreHomeCard hierarchyEditMember;
    suiteosd::CoreSeriesHierarchy hierarchyEditDraft;
    suiteosd::SearchNavigation hierarchyKeyboard;
    std::string hierarchyEditOrigin,hierarchyEditProfile,hierarchyEditNotice;
    int hierarchyEditField=0;
    struct DetailGalleryRead {
        int index=-1;
        suiteosd::Artwork image;
        suiteosd::CoreStatus status;
    };
    suiteosd::DispatchFuture<DetailGalleryRead> detailGalleryJob;
    std::shared_ptr<std::atomic<bool>> detailGalleryCancel=std::make_shared<std::atomic<bool>>(false);
    suiteosd::CoreSearchRecording detailGalleryRow;
    std::vector<suiteosd::DetailArtwork> detailGalleryItems;
    suiteosd::Artwork detailGalleryImage;
    bool detailGalleryActive=false;
    int detailGalleryIndex=0,detailGalleryAttempt=-1;
    std::string detailGalleryOrigin,detailGalleryProfile,detailGalleryTitle,detailGalleryNotice;
    suiteosd::RecordingBrowser recordingBrowser;
    bool recordingsActive = false;
    bool photosActive = false;
    suiteosd::PhotoGallery photoGallery;
    suiteosd::CarouselBitmap photoBackdrop;
    bool photoInfoVisible = false;
    float photoVisualCenter = 0.0f;
    float photoAnimationFrom = 0.0f;
    float photoAnimationTo = 0.0f;
    bool photoAnimating = false;
    std::chrono::steady_clock::time_point photoAnimationStart{};
    std::chrono::steady_clock::time_point photoLastFrame{};
    std::string photoNotice;
    std::map<std::string, imagenext::Thumbnail> photoThumbnails;
    bool browserDetails = false;
    bool browserDeleteConfirm = false;
    std::string browserNotice;
    cDevice *scaledDevice = nullptr;
    cRect scaledRect;
    bool scaledForHome = false;
    int scaledHomeSidebar = 0;
    std::chrono::steady_clock::time_point nextPreviewAttempt{};
    using HL = suiteosd::HomeLayout;
    // Only rail drawing is redirected while preparing a clipped animation strip.
    cPixmap *railDrawPixmap=nullptr;
    int railDrawX=0,railDrawY=0;
    struct HomeAnimation {
        cPixmap *strip=nullptr;
        bool vertical=false,refreshAll=false;
        int from=0,to=0,first=0;
        std::chrono::steady_clock::time_point start{},last{};
    } homeAnimation;
    std::array<suiteosd::Artwork,2> &cinematicBackgrounds=nativeHome.backgrounds;
    suiteosd::HomeLru<std::array<int,7>,suiteosd::CinemaPatch> &cinematicFrames=nativeHome.frames;
    suiteosd::HomeLru<std::pair<std::array<int,7>,std::uintptr_t>,suiteosd::CinemaPatch> cinematicComposites;
    std::map<std::array<int,4>,suiteosd::CinemaPatch> &cinematicGlyphs=nativeHome.glyphs;
    cFont *fontCinemaBrand=nullptr,*fontCinemaCard=nullptr,*fontCinemaMeta=nullptr;
    suiteosd::HomeLru<std::string,suiteosd::Artwork> &cinematicLogos=nativeHome.logos;
    suiteosd::HomeLru<std::string,NativeFocusPreview> &focusPreviews=nativeHome.focusPreviews;
    time_t focusClockMinute=-1;
    int homeMuteShown=-1;
    std::string notice;
    bool recordingDetails = false;
    bool homeProgrammeDetails = false;
    bool homeTimerConfirm = false;
    std::string homeTimerNotice;
    int width = 1600;
    int height = 900;
    int osdOriginX=0,osdOriginY=0;

    using PerfClock=std::chrono::steady_clock;
    const suiteosd::HomeTraceLifetime traceLifetime{};
    std::array<suiteosd::HomeRailPerf,suiteosd::Navigation::kSections> traceRailFrames{},tracePublished{};
    suiteosd::HomeRailPerf *traceRailDrawing=nullptr;
    unsigned long long traceView=0;
    std::map<std::string,unsigned long long> traceArtworkIds;
    unsigned long long traceArtworkId(const std::string &key){
        if(!traceLifetime.id||!suiteosd::homeTraceEnabled())return 0;
        const auto found=traceArtworkIds.find(key);
        if(found!=traceArtworkIds.end())return found->second;
        if(traceArtworkIds.size()>=4096)return 0; // diagnostic memory only
        return traceArtworkIds.emplace(key,traceArtworkIds.size()+1).first->second;
    }
    int traceLastFirst=-1;
    bool traceLastExpanded=false;
    std::array<int,suiteosd::Navigation::kSections> traceLastCards{};
    const PerfClock::time_point openedAt=PerfClock::now();
    const std::clock_t cpuOpened=std::clock();
    PerfClock::time_point keyAt{};
    const unsigned long long startHits=nativeHome.hits,startMisses=nativeHome.misses,startScraper=nativeHome.scraperCalls,startScraperUs=nativeHome.scraperUs,startCompleted=nativeHome.completed;
    const bool warmOpen=nativeHome.artwork.size()!=0;
    const unsigned long long startHttp=suiteosd::homePerf.http.load(),startHttpBytes=suiteosd::homePerf.httpBytes.load(),startHttpUs=suiteosd::homePerf.httpUs.load(),startConnections=suiteosd::homePerf.connections.load(),startDecodes=suiteosd::homePerf.decodes.load(),startDecodeUs=suiteosd::homePerf.decodeUs.load();
    const unsigned long long startImageRequests=suiteosd::homePerf.imageRequests.load(),startApiRequests=suiteosd::homePerf.apiRequests.load();
    unsigned long long posterSubmitted=0,posterRetried=0,posterAccepted=0,posterDiscarded=0;
    PerfClock::time_point firstPosterSubmit{};
    long long firstPosterAcceptedUs=-1;
    unsigned long long fullDraws=0,flushes=0,flushUs=0,keySamples=0,keyUs=0,keyMaxUs=0;
    long long firstFrameUs=-1,initialRailsUs=-1;
    bool initialHomeResolved=false;
    int initialExpected=0,initialPixelCards=0;
    bool keyPending=false;
    std::size_t cachePixelPeak=0;
    std::size_t videoPixelPeak=0;
    void traceVideoMemory(const char *phase){
        if(!suiteosd::homeTraceEnabled())return;
        std::size_t posters=0,portraits=0;
        for(const auto &v:videoMetadataCache)posters+=videoRasterBytes(v.second.poster);
        for(const auto &v:videoCastCache)portraits+=videoCastBytes(v.second);
        const auto backdrop=videoRasterBytes(videoBackdrop.image);
        isyslog("suiteosd: VIDEO_MEMORY phase=%s posters=%zu portraits=%zu backdrop=%zu view_peak=%zu private_shared=%zu",
            phase,posters,portraits,backdrop,videoPixelPeak,nativeHome.privateArtwork.pixelBytes());
    }
    std::size_t cachePixelBytes(){
        auto bytes=[](const auto &a){return a.argb.capacity()*sizeof(uint32_t);};
        std::size_t total=nativeHome.pixelBytes()+nativeHome.graphicsPixelBytes()+nativeHome.focusPixelBytes()+nativeHome.privateArtwork.pixelBytes();
        total+=cinematicComposites.totalWeight([&](const auto &v){return bytes(v.image);});
        total+=publicHomePosters.totalWeight([&](const auto &v){return bytes(v.poster);});
        total+=recordingMeta.totalWeight([&](const auto &v){return bytes(v.artwork);});
        for(const auto &v:recordingDetailImages)total+=bytes(v.second.poster)+bytes(v.second.fanart);
        for(const auto &v:channelLogos)total+=bytes(v.second);
        total+=bytes(searchEpgArt);
        for(const auto &v:detailCastCache)total+=bytes(v.second);
        total+=bytes(searchPublicArt.poster)+bytes(searchPublicArt.fanart)+bytes(detailGalleryImage);
        for(const auto &v:searchPublicPortraits)total+=bytes(v.second);
        for(const auto &v:searchThumbs)total+=bytes(v.second);
        const auto beforeVideo=total;
        for(const auto &v:videoMetadataCache)total+=videoRasterBytes(v.second.poster);
        for(const auto &v:videoCastCache)total+=videoCastBytes(v.second);
        total+=videoRasterBytes(videoBackdrop.image);
        videoPixelPeak=std::max(videoPixelPeak,total-beforeVideo);
        total+=bytes(photoBackdrop);
        for(const auto &v:photoThumbnails)total+=bytes(v.second);
        return total;
    }
    bool firstHomeDraw=true,initialPreviewPending=true;
    // Do not mistake offscreen animation strip preparation or a detail overlay
    // for a stable, visible Home frame. Publish only after the actual flush.
    void traceFlushedHome(PerfClock::time_point now){
        if(!traceLifetime.id||!suiteosd::homeTraceEnabled())return;
        if(searchActive||photosActive||settingsActive||recordingsActive||timelineActive||
           recordingDetails||homeProgrammeDetails||detailGalleryActive||hierarchyEditActive||
           metadataEditActive||genreEditActive||!homeCollections.empty()){
            traceLastFirst=-1;return;
        }
        if(homeAnimation.strip)return;
        if(traceLastFirst!=nav.firstVisibleSection||traceLastExpanded!=nav.ExpandedSidebar()||
           traceLastCards!=nav.firstCard){
            ++traceView;traceLastFirst=nav.firstVisibleSection;traceLastExpanded=nav.ExpandedSidebar();
            traceLastCards=nav.firstCard;tracePublished.fill(suiteosd::HomeRailPerf{});
        }
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
        for(int s=nav.firstVisibleSection;s<nav.firstVisibleSection+HL::rows;++s){
            const auto &f=traceRailFrames[s];
            if(f.section!=s||f.first!=nav.firstCard[s]||!f.composedNs||f.same(tracePublished[s]))continue;
            suiteosd::homeRailFrame(f,traceLifetime.id,traceView,flushes,nav.section,ns);
            tracePublished[s]=f;
        }
    }
    void flushHomeOsd(){
        const auto began=PerfClock::now();suiteosd::homeTrace("flush_begin");
        {suiteosd::SlowScope slow("FLUSH","suite_osd");osd->Flush();}
        suiteosd::homeTrace("flush_end");
        const auto now=PerfClock::now();
        ++flushes;flushUs+=std::chrono::duration_cast<std::chrono::microseconds>(now-began).count();
        if(suiteosd::homeTraceEnabled())cachePixelPeak=std::max(cachePixelPeak,cachePixelBytes());
        if(firstFrameUs<0){firstFrameUs=std::chrono::duration_cast<std::chrono::microseconds>(now-openedAt).count();suiteosd::homeTrace("first_flush");}
        if(initialRailsUs<0&&!searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&!recordingDetails&&!homeProgrammeDetails&&homeCollections.empty()&&!nav.sideFocused&&nav.firstVisibleSection==0&&nav.firstCard[1]==0&&nav.firstCard[2]==0){
            int expected=0,resolved=0,pixels=0;
            const auto &cache=nativeHome.artwork;
            for(const auto *items:{&data.now,&data.next}){
                for(size_t i=0;i<HL::columns&&i<items->size();++i){
                    ++expected;
                    auto it=cache.find(NativeHomeCache::programmeKey((*items)[i]));
                    if(it!=cache.end()){++resolved;if(it->second.valid())++pixels;}
                }
            }
            initialExpected=expected;initialPixelCards=pixels;
            if(nativeHome.snapshot()&&seenNativeRevision==nativeHome.snapshotRevision()&&expected==resolved){initialRailsUs=std::chrono::duration_cast<std::chrono::microseconds>(now-openedAt).count();suiteosd::homeTrace("initial_epg_resolved");}
        }
        if(!initialHomeResolved&&initialRailsUs>=0&&nativeHome.graphicsReady()&&nativeHome.snapshot()&&
            !searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&!recordingDetails&&!homeProgrammeDetails&&
            homeHeroVisible()&&!nav.sideFocused&&nav.section==0){
            initialHomeResolved=true;suiteosd::homeTrace("initial_home_resolved");
        }
        if(keyPending){
            const auto us=static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::microseconds>(now-keyAt).count());
            ++keySamples;keyUs+=us;keyMaxUs=std::max(keyMaxUs,us);keyPending=false;
            suiteosd::homeTrace("dpad_flush");
        }
        traceFlushedHome(now);
    }
    int X(int px) const { return px * width / 1600; }
    int Y(int px) const { return px * height / 900; }

    void fill(int left, int top, int right, int bottom, tColor color)
    {
        int x0 = std::max(0, X(left));
        int y0 = std::max(0, Y(top));
        int x1 = std::min(width - 1, suiteosd::InclusiveOsdEnd(right,1600,width));
        int y1 = std::min(height - 1, suiteosd::InclusiveOsdEnd(bottom,900,height));
        if (osd && x1 >= x0 && y1 >= y0) {
            if(railDrawPixmap)
                railDrawPixmap->DrawRectangle(cRect(x0+railDrawX,y0+railDrawY,x1-x0+1,y1-y0+1),color);
            else osd->DrawRectangle(x0, y0, x1, y1, color);
        }
    }

    void print(int x, int y, const std::string &s, const cFont *f,
               tColor fg = kText, int maxWidth = 0)
    {
        if (osd && f && !s.empty() && y >= 0 && y < 885) {
            const int w=maxWidth>0?X(maxWidth):0;
            if(railDrawPixmap)
                railDrawPixmap->DrawText(cPoint(X(x)+railDrawX,Y(y)+railDrawY),s.c_str(),fg,clrTransparent,f,w);
            else osd->DrawText(X(x),Y(y),s.c_str(),fg,clrTransparent,f,w);
        }
    }

    void panel(int x, int y, int w, int h, bool focused = false, tColor bg = kCard)
    {
        if (focused)
            fill(x - 2, y - 2, x + w + 2, y + h + 2, kFocus);
        fill(x, y, x + w, y + h, bg);
    }

    int count(int section) const
    {
        switch (section) {
        case 0: return int(data.now.size());
        case 1: return int(data.now.size());
        case 2: return int(data.next.size());
        case suiteosd::Navigation::kWeather:return nativeHome.weather().days();
        case suiteosd::Navigation::kVideoNew:return std::max(1,homeLocalCount(section));
        case suiteosd::Navigation::kNew:
            if(homeRails.find(section)==homeRails.end()||!homeRails.at(section).status.ok)
                return int(data.recordings.size());
            break;
        }
        auto it=homeRails.find(section);
        return std::max(1,homeLocalCount(section)+(it==homeRails.end()?0:int(it->second.page.cards.size())+
            (it->second.page.hasMore?1:0)));
    }

    const suiteosd::Artwork &channelLogo(const suiteosd::TimelineChannel &channel,int w,int h)
    {
        const std::string key = channel.name + "\n" + channel.shortName + ":" + std::to_string(w) + ":" + std::to_string(h);
        auto it = channelLogos.find(key);
        if (it != channelLogos.end()) return it->second;
        if (channelLogos.size() >= 48) channelLogos.clear();
        const std::string path = suiteosd::FindChannelLogo(channel.name, channel.shortName);
        auto art = suiteosd::LoadArtwork(path, std::max(1,X(w)), std::max(1,Y(h)));
        suiteosd::OpaqueArtwork(art, suiteosd::webLogo);
        return channelLogos.emplace(key, std::move(art)).first->second;
    }

    bool drawChannelLogo(const suiteosd::TimelineChannel &channel,
                         int x, int y, int w, int h)
    {
        const suiteosd::Artwork &art = channelLogo(channel,std::max(1,w-10),std::max(1,h-8));
        if (!art.valid() || !osd) return false;
        cImage image(cSize(art.width, art.height), art.argb.data());
        fill(x, y, x + w - 1, y + h - 1, suiteosd::webLogo);
        const int px = X(x) + (X(w) - art.width) / 2;
        const int py = Y(y) + (Y(h) - art.height) / 2;
        osd->DrawImage(cPoint(px, py), image);
        return true;
    }

    // Suite-Webfrontend EPG: dark rounded channel labels, proportional
    // programme tiles, anchored time-axis ticks, orange Jetzt marker.
    // The wide Web timeline is zoomed to a four-hour television viewport.
    static const char *ViewLabel(suiteosd::Timeline::View view)
    {
        switch (view) {
        case suiteosd::Timeline::View::Horizontal: return "Zeit horizontal";
        case suiteosd::Timeline::View::Vertical: return "Zeit vertikal";
        case suiteosd::Timeline::View::Live: return "Live-Liste";
        case suiteosd::Timeline::View::Now: return "Läuft jetzt";
        case suiteosd::Timeline::View::Next: return "Als nächstes";
        case suiteosd::Timeline::View::Channel: return "Senderprogramm";
        }
        return "EPG";
    }

    static bool zapService(const char *id,void *data){
        return cPluginManager::CallFirstService(id,data);
    }
    bool heroVideoVisible() const {
        const auto *device=cDevice::PrimaryDevice();
        return osd&&gLivePreviewEnabled&&scaledDevice&&scaledDevice==device&&scaledForHome&&
            !(device->Replaying()&&!device->Transferring())&&
            !searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&
            !recordingDetails&&!homeProgrammeDetails&&!detailGalleryActive&&!hierarchyEditActive&&
            !metadataEditActive&&!genreEditActive&&!weatherDetails&&homeHeroVisible();
    }
    bool heroZapActive() const {return heroVideoVisible()&&!nav.sideFocused&&nav.section==0;}
    std::uint64_t heroFrameState() const {
        return suiteosd::ReadHeroFrameState(zapService);
    }
    void refreshHeroFrame(){
        const int current=cDevice::CurrentChannel();
        if(!heroFrameGate.Blocked(current)){
            heroFrameGate.Refresh(current,0);
            return;
        }
        if(!heroVideoVisible()||homeAnimation.strip)return;
        if(heroFrameGate.Refresh(current,heroFrameState())){
            suiteosd::homeTrace("hero_frame_ready");
            drawHomeLivePanel();flushHomeOsd();
        }
    }
    void dispatchHeroZap(){
        const auto *p=heroProgramme(0);
        const int number=heroZap.Take(p?p->channelNumber:0,cDevice::CurrentChannel(),
            heroZapActive(),suiteosd::HeroZap::Clock::now());
        if(!number)return;
        // The selected logo is opaque until native channel readback matches.
        // Query uses VDR's ordinary LIVEPRIORITY selection without detaching
        // receivers; SwitchTo is the sole mutating owner (as for ordinary OK).
        drawHomeLivePanel();flushHomeOsd();
        const auto previousFrame=heroFrameState();
        bool switched=false;
        {
            suiteosd::SlowScope slow("SERVICE","hero_channel_switch");
            LOCK_CHANNELS_READ;
            const auto *channel=Channels?Channels->GetByNumber(number):nullptr;
            if(channel&&cDevice::GetDevice(channel,LIVEPRIORITY,true,true))
                switched=Channels->SwitchTo(number);
        }
        if(switched&&cDevice::CurrentChannel()==number){
            heroFrameGate.Arm(number,previousFrame,suiteosd::HeroFrameGate::Clock::now());
            heroFrameGate.Refresh(number,heroFrameState());
            // Preserve the negotiated slot through the stream boundary. No
            // fullscreen intermediate, no decoder/receiver owned by SuiteOSD.
            if(scaledDevice==cDevice::PrimaryDevice()&&scaledDevice&&!scaledRect.IsEmpty())
                scaledDevice->ScaleVideo(cRect(scaledRect.X()+osdOriginX,scaledRect.Y()+osdOriginY,
                    scaledRect.Width(),scaledRect.Height()));
            syncZapSelection();
            suiteosd::homeTrace("hero_zap_switched");
            isyslog("suiteosd: native hero channel=%d switched",number);
        }else{
            notice="Senderwechsel nicht verfügbar";
            suiteosd::homeTrace("hero_zap_unavailable");
        }
        drawHomeLivePanel();drawHomeFocusPanel();drawHomeNotice();flushHomeOsd();
    }
    int desiredZapChannel() const {
        if(!osd||searchActive||photosActive||settingsActive||recordingsActive||
           recordingDetails||homeProgrammeDetails||detailGalleryActive||hierarchyEditActive||
           metadataEditActive||genreEditActive||!homeCollections.empty()||nav.sideFocused)return 0;
        int number=0;
        if(timelineActive){
            if(!timelineDetails&&timeline.channel>=0&&timeline.channel<int(timeline.channels.size()))
                number=timeline.channels[timeline.channel].number;
        }else if(nav.section==0){
            if(const auto *p=heroProgramme(0))number=p->channelNumber;
        }
        return number==cDevice::CurrentChannel()?0:number;
    }
    bool syncZapSelection(){
        const int number=desiredZapChannel();
        if(number==zapSelection.channel())return false;
        const auto previous=zapSelection.state();
        zapSelection.Select(number,zapService);
        nextZapRead=std::chrono::steady_clock::now()+std::chrono::milliseconds(500);
        return previous!=zapSelection.state()||zapSelection.state()!=suiteosd::ZapSelection::State::None;
    }
    void drawZapStatus(int number,int x,int y,int w){
        if(number<=0||number!=zapSelection.channel())return;
        switch(zapSelection.state()){
        case suiteosd::ZapSelection::State::Buffered:
            printFit(x,y,"Puffer bereit",fontSmall,0xFF86EFACu,w);break;
        case suiteosd::ZapSelection::State::Tuned:
            printFit(x,y,"Vorgetunt",fontSmall,kMuted,w);break;
        default:break;
        }
    }
    void refreshZapStatus(){
        if(homeAnimation.strip)return;
        bool changed=syncZapSelection();
        if(zapSelection.available()&&std::chrono::steady_clock::now()>=nextZapRead){
            nextZapRead=std::chrono::steady_clock::now()+std::chrono::milliseconds(500);
            changed=zapSelection.Refresh(zapService)||changed;
        }
        if(!changed)return;
        if(timelineActive&&!searchActive&&!settingsActive&&!photosActive&&!recordingsActive)draw();
        else if(desiredZapChannel()>0&&homeHeroVisible()){drawHomeLivePanel();flushHomeOsd();}
        else if(!searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&
                !recordingDetails&&!homeProgrammeDetails&&homeCollections.empty()&&homeHeroVisible())draw();
    }
    // Same palette and native-resolution antialiasing as Home.
    static constexpr tColor epgBackground=suiteosd::tvBackground, epgSurface=suiteosd::tvSurface,
        epgCard=suiteosd::tvCard, epgFocus=suiteosd::tvFocus, epgMeta=suiteosd::tvMeta,
        epgNow=suiteosd::tvRed;

    void epgRoundRect(int x,int y,int w,int h,int radius,tColor color,tColor under=epgBackground)
    {
        if(!osd||w<=0||h<=0)return;
        const int px=X(x),py=Y(y),pw=X(x+w)-px,ph=Y(y+h)-py;
        const int r=std::min({std::max(0,X(radius)),pw/2,ph/2});
        if(pw<=0||ph<=0)return;
        auto rect=[&](int a,int b,int c,int d){if(a<=c&&b<=d)osd->DrawRectangle(a,b,c,d,color);};
        if(r<2){rect(px,py,px+pw-1,py+ph-1);return;}
        rect(px+r,py,px+pw-r-1,py+ph-1);
        rect(px,py+r,px+r-1,py+ph-r-1);
        rect(px+pw-r,py+r,px+pw-1,py+ph-r-1);
        for(int i=0;i<4;++i){
            const auto corner=suiteosd::SmoothCorner(r,color,under,i);
            drawCinemaImage(corner,px+((i&1)?pw-r:0),py+((i&2)?ph-r:0));
        }
    }

    void epgPanel(int x,int y,int w,int h,bool focused=false,tColor under=epgBackground)
    {
        if(w<=2||h<=2)return;
        const int border=focused?2:1;
        const auto rim=focused?epgFocus:suiteosd::webLine;
        epgRoundRect(x,y,w,h,8,rim,under);
        epgRoundRect(x+border,y+border,w-2*border,h-2*border,8-border,
            focused?suiteosd::tvSelection:epgCard,rim);
    }

    void epgHeader(const std::string &title)
    {
        fill(0,0,1599,77,suiteosd::webHeader);
        print(33,24,"VDR Suite",fontLarge,kText,226);
        fill(257,20,258,58,kLine);
        print(276,24,title,fontLarge,kText,780);
        print(1320,25,"Jetzt "+formatTime(time(nullptr)),fontBody,epgMeta,250);
    }

    void epgKey(int x,const std::string &label,tColor color)
    {
        if(osd)osd->DrawEllipse(X(x),Y(854),X(x+23)-1,Y(877)-1,color);
        print(x+34,851,label,fontBody,kText,220);
    }

    void epgTimerBadge(int x,int y)
    {
        if(osd)osd->DrawEllipse(X(x),Y(y+4),X(x+11),Y(y+15),epgNow);
        print(x+17,y,"REC",fontSmall,0xFFFFB4B8,48);
    }

    void drawPipMenu()
    {
        fill(0,0,1599,899,epgBackground);
        epgHeader("Bild-in-Bild (PiP)");
        epgPanel(250,102,1100,100);
        printFit(275,114,"Auswahl: "+(pipMenu.channelName.empty()?std::string("Kein Sender"):pipMenu.channelName),
                 fontBody,kText,1050);
        printFit(275,158,pipMenu.status.text,fontSmall,pipMenu.status.ok()?epgMeta:epgNow,1050);
        for(int i=0;i<int(suiteosd::kPipChoices.size());++i){
            const int y=218+i*70;
            epgPanel(250,y,1100,60,i==pipMenu.selected);
            printFit(275,y+14,suiteosd::kPipChoices[i].label,fontBody,
                     i==0&&pipMenu.channelId.empty()?kMuted:kText,1050);
        }
        printFit(275,800,"Pfeile: Aktion wählen · OK: Ausführen · Zurück / 9: Schließen",
                 fontBody,kText,1050);
    }

    eOSState openPipMenu(const std::string &channelId,const std::string &channelName)
    {
        pipMenu={};
        pipMenu.channelId=channelId;
        pipMenu.channelName=channelName;
        if(channelId.empty())pipMenu.selected=1;
        pipMenu.status=suiteosd::NativePipCall(cPluginManager::GetPlugin("vaapivideo"));
        pipMenuActive=true;
        draw();
        return osContinue;
    }

    eOSState pipMenuKey(eKeys key)
    {
        if(key&k_Release)return osContinue;
        const auto base=static_cast<eKeys>(key&~k_Repeat);
        if(base==kBack||base==k9){
            if(key&k_Repeat)return osContinue;
            pipMenuActive=false;draw();return osContinue;
        }
        if(base==kUp||base==kDown){
            pipMenu.Move(base==kUp?-1:1);draw();return osContinue;
        }
        if(base!=kOk||(key&k_Repeat))return osContinue;
        if(!pipMenu.CanExecute()){
            pipMenu.status={0,"Kein Sender ausgewählt"};draw();return osContinue;
        }
        pipMenu.status=suiteosd::NativePipCall(cPluginManager::GetPlugin("vaapivideo"),pipMenu.Option());
        if(!pipMenu.status.ok()){draw();return osContinue;}
        pipMenuActive=false;
        restoreLivePreview();
        return osEnd;
    }

    void epgFooter(bool schedule)
    {
        epgPanel(16,839,1568,55);
        if(timelineDetails){
            printFit(36,851,timelineTimerConfirm?"Aufnahme programmieren":epgDetailCast.active?"Pfeile: Person wählen":"Pfeile: Text scrollen",fontBody,kText,370);
            if(timelineTimerConfirm)epgKey(470,"Timer bearbeiten",suiteosd::tvGreen);
            if(!timelineTimerConfirm&&!epgDetailCast.active)epgKey(420,"Aufnahme",epgNow);
            if(!timelineTimerConfirm&&!epgDetailCredits.empty())epgKey(910,epgDetailCast.active?"Zurück":"Mitwirkende",0xFF008CFF);
            printFit(1270,851,timelineTimerConfirm?"OK: Bestätigen":epgDetailCast.active?"OK: Person suchen":"OK / Zurück",fontBody,kText,295);
            return;
        }
        printFit(36,851,"Pfeile: Auswahl · 9: PiP",fontBody,kText,345);
        epgKey(420,schedule?"Aufnahme":"Jetzt",0xFFFF414D);
        epgKey(665,schedule?"−1 Tag":"−24h",0xFF00D76B);
        epgKey(860,schedule?"+1 Tag":"+24h",0xFFFFDA28);
        epgKey(1055,"Ansicht",0xFF008CFF);
        fill(1302,851,1360,878,epgMeta);
        fill(1304,853,1358,876,epgSurface);
        print(1311,851,"OK",fontBody,kText,55);
        print(1372,851,"Details",fontBody,kText,190);
    }

    void drawTimelineHeader()
    {
        epgHeader(timeline.view==suiteosd::Timeline::View::Live||timeline.view==suiteosd::Timeline::View::Now?"Jetzt & Gleich":"EPG Zeitleiste");
        if(timeline.channel>=0&&timeline.channel<int(timeline.channels.size()))
            drawZapStatus(timeline.channels[timeline.channel].number,970,25,255);
        epgPanel(149,88,1418,96);
        const bool vertical=timeline.view==suiteosd::Timeline::View::Vertical;
        const int first=vertical?timeline.VerticalFirstChannel():timeline.firstChannel;
        const int count=vertical?6:suiteosd::Timeline::kRows;
        print(168, 96, std::string(ViewLabel(timeline.view)) +
              "  ·  Kanäle " +
              (timeline.channels.empty() ? "0" : std::to_string(first+1)) +
              "–" + std::to_string(std::min(int(timeline.channels.size()),first+count)) +
              " / " + std::to_string(timeline.channels.size()) +
              "   ·   Gruppe: " + timeline.GroupLabel(),
              fontBody, kText, 1200);
        const time_t end = timeline.visibleStart + suiteosd::Timeline::kWindowSeconds;
        print(168, 143, formatTime(timeline.visibleStart) + " – " +
              formatTime(end) + (timeline.dayPage ? "  ·  Nächste 24h" : "  ·  Aktuelle 24h"),
              fontSmall, kFocus);
        print(1065,145,"0: Sendergruppen  ·  Blau: Ansicht",fontSmall,epgMeta);
    }

    int timelineX(time_t stamp, int trackX, int trackWidth) const
    {
        return trackX + int(double(stamp - timeline.visibleStart) *
                 trackWidth / suiteosd::Timeline::kWindowSeconds);
    }

    void drawTimelineHorizontal()
    {
        const int channelX = 151;
        const int trackX = 393;
        const int trackWidth = 1171;
        const int top = 190;
        const int axisHeight = 58;
        const int rowTop = top + axisHeight + 7;
        const int rowHeight = 76;
        const int rowGap = 5;
        epgPanel(channelX,top,222,axisHeight);
        print(channelX+14,top+15,"Kanal",fontBody,kText);
        epgPanel(trackX,top,trackWidth,axisHeight);
        const time_t end = timeline.visibleStart + suiteosd::Timeline::kWindowSeconds;
        const time_t firstTick = ((timeline.visibleStart + 1799) / 1800) * 1800;
        for (time_t tick = firstTick; tick < end; tick += 1800) {
            const int x = timelineX(tick, trackX, trackWidth);
            fill(x, top + 42, x + 1, top+axisHeight-1, kLine);
            print(x + 5, top + 3, formatTime(tick), fontSmall, kText, 86);
        }

        for (int n = 0; n < suiteosd::Timeline::kRows; ++n) {
            const int index = timeline.firstChannel + n;
            if (index >= int(timeline.channels.size()))
                break;
            const auto &channel = timeline.channels[index];
            const int y = rowTop + n * (rowHeight + rowGap);
            const bool focusedChannel = index == timeline.channel;
            epgPanel(channelX,y,222,rowHeight,focusedChannel);
            drawChannelLogo(channel,channelX+8,y+13,68,45);
            print(channelX+83,y+8,std::to_string(channel.number),fontSmall,epgMeta,50);
            printFit(channelX+83,y+36,channel.name,fontBody,kText,132);
            fill(trackX,y,trackX+trackWidth,y+rowHeight,epgBackground);
            int shown = 0;
            for (int eIndex = 0; eIndex < int(channel.events.size()); ++eIndex) {
                const auto &e = channel.events[eIndex];
                double left = 0, span = 0;
                if (!timeline.Geometry(e, left, span))
                    continue;
                const int x = trackX + int(std::round(left * trackWidth));
                const int w = std::min(trackWidth - (x - trackX),
                                       std::max(3, int(std::round(span * trackWidth)) - 5));
                if (w <= 0) continue;
                const bool selected = focusedChannel && timeline.event == eIndex;
                epgPanel(x+2,y+5,w-3,rowHeight-10,selected);
                if(w>=65){
                    const bool badge=e.timerScheduled&&w>=135;
                    printFit(x+8,y+7,formatTime(e.start),fontSmall,epgMeta,w-17-(badge?62:0));
                    if(badge)epgTimerBadge(x+w-63,y+7);
                    else if(e.timerScheduled)fill(x+4,y+8,x+6,y+rowHeight-9,epgNow);
                }else if(e.timerScheduled&&w>=12)fill(x+4,y+8,x+6,y+rowHeight-9,epgNow);
                if(w>=65){
                    const int textW=w-17;
                    const auto lines=suiteosd::HeroLines(e.title,fontSmall,X(textW));
                    for(int i=0;i<std::min(2,int(lines.size()));++i)
                        printFit(x+8,y+29+i*20,lines[i]+(i==1&&lines.size()>2?"…":""),fontSmall,kText,textW);
                }
                ++shown;
            }
            if (!shown)
                print(trackX + 17, y + 29, "Kein EPG im sichtbaren Zeitfenster",
                      fontSmall, kMuted);
        }
        const time_t current = time(nullptr);
        if (current >= timeline.visibleStart && current < end) {
            const int x = timelineX(current, trackX, trackWidth);
            // Keep the marker at its exact time, but outside event text.
            // Each row has an uninterrupted red tick in its upper/lower gutter.
            fill(x,top+42,x+2,rowTop-1,epgNow);
            for(int n=0;n<suiteosd::Timeline::kRows&&timeline.firstChannel+n<int(timeline.channels.size());++n){
                const int y=rowTop+n*(rowHeight+rowGap);
                fill(x,y,x+2,y+4,epgNow);
                fill(x,y+rowHeight-5,x+2,y+rowHeight+rowGap-1,epgNow);
            }
            const int badgeX=std::clamp(x-32,trackX,trackX+trackWidth-68);
            // Reserve a separate badge lane below the clock labels.
            epgRoundRect(badgeX,top+30,68,25,7,epgNow,epgCard);
            printFit(badgeX+8,top+30,"Jetzt",fontSmall,kText,56);
        }
    }

    void drawTimelineVertical()
    {
        // Six TV columns as in the approved widescreen design.
        const int startX=300,top=259,trackW=210,trackH=538;
        const int first=timeline.VerticalFirstChannel();
        panel(149,205,1420,608,false,epgBackground);
        print(161, 231, "ZEIT", fontSmall, kFocus);
        for (int i=0;i<6&&first+i<int(timeline.channels.size());++i) {
            const int x = startX + i * trackW;
            const int index = first + i;
            const auto &channel = timeline.channels[index];
            epgPanel(x,213,trackW-5,40,index==timeline.channel);
            drawChannelLogo(channel, x + 7, 218, 43, 28);
            print(x + 57, 224, std::to_string(channel.number) + "  " + channel.name,
                  fontBody, kText, trackW - 66);
            panel(x,top,trackW-5,trackH,false,epgBackground);
            for (int j = 0; j < int(channel.events.size()); ++j) {
                const auto &e = channel.events[j];
                double rel = 0, span = 0;
                if (!timeline.Geometry(e, rel, span)) continue;
                const int y = top + int(rel * trackH);
                const int h = std::min(trackH - (y - top),
                    std::max(3, int(span * trackH) - 4));
                epgPanel(x+3,y+2,trackW-12,std::max(1,h-3),
                      index==timeline.channel&&timeline.event==j);
                if(e.timerScheduled&&h>=12)fill(x+6,y+5,x+9,y+h-3,epgNow);
                if(h>=30){
                    const auto lines=suiteosd::HeroLines(e.title,fontSmall,X(trackW-30));
                    const int count=std::min(int(lines.size()),std::min(2,(h-12)/23));
                    for(int l=0;l<count;++l)printFit(x+12,y+7+l*23,lines[l],fontSmall,kText,trackW-30);
                    if(h>=count*23+34)printFit(x+12,y+7+count*23,formatTime(e.start)+" – "+formatTime(e.end),fontSmall,epgMeta,trackW-30);
                }
            }
        }
        for (time_t tick = ((timeline.visibleStart + 1799) / 1800) * 1800;
             tick < timeline.visibleStart + suiteosd::Timeline::kWindowSeconds;
             tick += 1800) {
            const int y = top + int(double(tick - timeline.visibleStart) * trackH /
                                   suiteosd::Timeline::kWindowSeconds);
            fill(281,y,297,y+1,epgMeta);
            print(160, y - 9, formatTime(tick), fontSmall);
        }
        const time_t current = time(nullptr);
        if (current >= timeline.visibleStart &&
            current < timeline.visibleStart + suiteosd::Timeline::kWindowSeconds) {
            const int y = top + int(double(current - timeline.visibleStart) * trackH /
                                   suiteosd::Timeline::kWindowSeconds);
            fill(282,y,startX+2,y+2,epgNow);
            // Show the exact time in the gaps between programme columns,
            // never on top of a title or a time label.
            for(int i=0;i<6&&first+i<int(timeline.channels.size());++i){
                const int edge=startX+(i+1)*trackW;
                fill(edge-8,y,std::min(edge+2,1559),y+2,epgNow);
            }
            // Keep the live badge clear of half-hour labels in the time gutter.
            const int badgeY=std::clamp(y-12,top,top+trackH-25);
            epgRoundRect(221,badgeY,61,25,7,epgNow);
            printFit(227,badgeY,"Jetzt",fontSmall,kText,53);
        }
    }

    int timelineListEventIndex(const suiteosd::TimelineChannel &row) const
    {
        return suiteosd::Timeline::ListEventIndex(row,timeline.now,timeline.ListSelectionIsNext());
    }

    void drawTimelineList()
    {
        const int top = 211;
        const bool combined=timeline.CombinedList();
        for (int n = 0; n < suiteosd::Timeline::kRows; ++n) {
            const int index = timeline.firstChannel + n;
            if (index >= int(timeline.channels.size())) break;
            const auto &ch = timeline.channels[index];
            const int y = top + n * 87;
            const bool selected = index == timeline.channel;
            epgPanel(153,y,1409,77,selected);
            drawChannelLogo(ch,166,y+12,90,52);
            printFit(268,y+23,std::to_string(ch.number)+"  "+ch.name,fontBody,kText,245);
            const int eventIndex=suiteosd::Timeline::ListEventIndex(ch,timeline.now,!combined);
            if(selected&&combined)
                epgPanel(timeline.listNext?1127:517,y+4,timeline.listNext?426:598,68,true,suiteosd::tvSelection);
            if (eventIndex >= 0) {
                const auto &e=ch.events[eventIndex];
                printFit(527,y+7,e.title,fontBody,kText,(combined?580:990)-(e.timerScheduled?68:0));
                if(e.timerScheduled)epgTimerBadge(combined?1034:1480,y+8);
                printFit(527,y+43,formatTime(e.start)+" – "+formatTime(e.end),
                    fontSmall,epgMeta,260);
                if(combined){
                    const int progress=suiteosd::Timeline::Progress(e,timeline.now);
                    fill(805,y+48,1035,y+55,suiteosd::webSelection);
                    if(progress>0)fill(805,y+48,805+230*progress/100,y+55,suiteosd::webProgress);
                    print(1044,y+41,std::to_string(progress)+" %",fontSmall,epgMeta,65);
                }
            }else printFit(527,y+23,"Keine Programminformation",fontBody,epgMeta,580);
            if(combined){
                fill(1120,y+12,1121,y+65,suiteosd::webLine);
                print(1135,y+4,"Danach:",fontSmall,epgMeta,400);
                const int next=suiteosd::Timeline::ListEventIndex(ch,timeline.now,true);
                if(next>=0){
                    const auto &e=ch.events[next];
                    printFit(1135,y+25,e.title,fontBody,kText,410-(e.timerScheduled?65:0));
                    if(e.timerScheduled)epgTimerBadge(1480,y+25);
                    printFit(1135,y+52,formatTime(e.start)+" – "+formatTime(e.end),fontSmall,epgMeta,410);
                }else printFit(1135,y+28,"Keine Programmdaten",fontSmall,epgMeta,410);
            }
        }
    }

    const suiteosd::TimelineEvent *timelineSelectedEvent() const
    {
        if(timeline.view==suiteosd::Timeline::View::Channel)return channelSchedule.Selected();
        if (timeline.view == suiteosd::Timeline::View::Horizontal ||
            timeline.view == suiteosd::Timeline::View::Vertical)
            return timeline.Selected();
        if (timeline.channel < 0 || timeline.channel >= int(timeline.channels.size()))
            return nullptr;
        const auto &row = timeline.channels[timeline.channel];
        const int index = timelineListEventIndex(row);
        return index >= 0 ? &row.events[index] : nullptr;
    }

    Programme timelineDetailProgramme() const
    {
        Programme p;
        const auto *e=timelineSelectedEvent();
        if(!e||timeline.channel<0||timeline.channel>=int(timeline.channels.size()))return p;
        const auto &ch=timeline.channels[timeline.channel];
        p.channelNumber=ch.number;p.channel=ch.name;p.eventId=e->id;
        p.start=e->start;p.end=e->end;p.title=e->title;p.subtitle=e->subtitle;p.description=e->description;p.timerScheduled=e->timerScheduled;
        return p;
    }

    static std::string epgSearchKey(const suiteosd::CoreSearchEvent &event)
    {
        return "public-epg:"+event.backendId+"\n"+event.channelId+"\n"+event.eventId+"\n"+event.startTime+"\n"+event.endTime;
    }
    static std::string searchEpgTimeLabel(const suiteosd::CoreSearchEvent &event)
    {
        auto epoch=[](const std::string &value,std::time_t &out){
            const auto result=std::from_chars(value.data(),value.data()+value.size(),out);
            return result.ec==std::errc{}&&result.ptr==value.data()+value.size()&&out>0;
        };
        std::time_t start{},end{};
        if(!epoch(event.startTime,start))return event.startTime;
        return recordingDate(start)+(epoch(event.endTime,end)?" – "+formatTime(end):std::string{});
    }
    const Programme &searchDetailProgramme()
    {
        const auto key=epgSearchKey(searchEvent);
        if(searchEpgNativeKey==key)return searchEpgNative;
        searchEpgNativeKey=key;searchEpgNative={};
        tEventID id{};
        if(!suiteosd::ParseNativeSearchEventId(searchEvent.backendId,searchEvent.channelId,searchEvent.eventId,id))
            return searchEpgNative;
        LOCK_CHANNELS_READ;
        LOCK_SCHEDULES_READ;
        if(!Channels||!Schedules)return searchEpgNative;
        for(const cChannel *ch=Channels->First();ch;ch=Channels->Next(ch)){
            if(ch->GroupSep())continue;
            const cString channelId=ch->GetChannelID().ToString();
            if(!*channelId||searchEvent.channelId!=*channelId)continue;
            const auto *schedule=Schedules->GetSchedule(ch);
            const auto *event=schedule?schedule->GetEventById(id):nullptr;
            if(event&&suiteosd::MatchNativeSearchEventTime(searchEvent.startTime,searchEvent.endTime,event->StartTime(),event->EndTime())){
                searchEpgNative.channelNumber=ch->Number();searchEpgNative.channel=ch->Name();
                searchEpgNative.eventId=id;searchEpgNative.start=event->StartTime();searchEpgNative.end=event->EndTime();
            }
            break;
        }
        return searchEpgNative;
    }
    void clearSearchEpgArtwork()
    {
        searchEpgArtCancel->store(true);nativeHome.retireDetail(std::move(searchEpgArtJob));
        searchEpgArtCancel=std::make_shared<std::atomic<bool>>(false);
        searchEpgArt={};searchEpgArtKey.clear();searchEpgNativeKey.clear();searchEpgNative={};
    }
    void requestSearchEpgArtwork()
    {
        const auto key=epgSearchKey(searchEvent);
        if(searchEpgArtKey==key)return;
        // The native correlation is independent of the public image lifetime.
        searchEpgArtCancel->store(true);nativeHome.retireDetail(std::move(searchEpgArtJob));
        searchEpgArtCancel=std::make_shared<std::atomic<bool>>(false);
        searchEpgArt={};searchEpgArtKey=key;
        const auto event=searchEvent;const auto cancel=searchEpgArtCancel;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const int w=std::min(1024,X(430)),h=std::min(1024,Y(210));
        try{
            searchEpgArtJob=suiteosd::dispatchAsync("epg_detail_art",[event,cancel,origin,profile,w,h]{
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))
                    return suiteosd::Artwork{};
                std::string bytes;
                auto status=client.publicEpgArtwork(event,bytes,true,true);
                if(status.http==404&&!cancel->load())status=client.publicEpgArtwork(event,bytes,true);
                return status.ok&&!cancel->load()?suiteosd::LoadArtworkBytes(bytes,w,h):suiteosd::Artwork{};
            },cancel);
        }catch(const std::exception &){}
    }
    bool finishSearchEpgArtwork()
    {
        if(!searchEpgArtJob.valid()||searchEpgArtJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{searchEpgArt=searchEpgArtJob.get();}catch(const std::exception &){searchEpgArt={};}
        return searchActive&&searchNav.page==suiteosd::SearchPage::Event&&searchEpgArtKey==epgSearchKey(searchEvent);
    }

    void resetEpgDetail()
    {
        epgDetailViewKey.clear();epgDetailFocusKey.clear();epgDetailArtworkKey.clear();
        epgDetailCast.Close();epgDetailCredits.clear();epgDetailScroll=0;
    }
    // Same native metadata owner as the Home focus preview; no second scraper
    // service call or file decode is needed for an already prepared event.
    void drawEpgDetailBody(const Programme &p,const std::string &identity,const std::string &description,
                           int x,int y,int w,int rows,int &scroll,
                           const suiteosd::Artwork *publicArt=nullptr,const suiteosd::CoreSearchEvent *search=nullptr)
    {
        if(epgDetailViewKey!=identity){resetEpgDetail();epgDetailViewKey=identity;scroll=0;}
        suiteosd::DetailMetadata meta;
        const suiteosd::Artwork *art=publicArt&&publicArt->valid()?publicArt:nullptr;
        if(p.channelNumber>0&&p.eventId&&p.start){
            epgDetailFocusKey=NativeHomeCache::focusProgrammeKey(p);
            nativeHome.requestFocus(p);
            auto it=focusPreviews.find(epgDetailFocusKey);
            if(it!=focusPreviews.end()){
                meta=it->second.metadata;
                if(!art&&it->second.fanart.valid()&&!meta.fanartPath.empty())art=&it->second.fanart;
                if(!art&&!meta.posterPath.empty()){
                    epgDetailArtworkKey=NativeHomeCache::programmeKey(p);
                    const auto &poster=nativeHome.programme(p);
                    if(poster.valid())art=&poster;
                }
            }
        }
        if(search&&!search->person.empty()&&
           std::none_of(meta.people.begin(),meta.people.end(),[&](const auto &credit){return credit.name==search->person;}))
            suiteosd::AddCredit(meta,{search->person,suiteosd::CreditRoleLabel(search->role),"",""});
        epgDetailCredits=meta.people;epgDetailCast.Reconcile(int(epgDetailCredits.size()));
        // No empty artwork box: the synopsis or cast uses the whole
        // available width unless actual artwork has been resolved.
        const int textWidth=art?w-450:w-12;
        if(art){
            fill(x+w-435,y,x+w-5,y+210,kCardAlt);
            homePicture(*art,x+w-435,y,430,210);
        }
        if(epgDetailCast.active){
            const int count=std::min(int(epgDetailCredits.size()),epgDetailCast.first+suiteosd::CreditNavigation::visible);
            for(int i=epgDetailCast.first;i<count;++i){
                const int top=y+(i-epgDetailCast.first)*38;
                const auto &credit=epgDetailCredits[i];
                panel(x,top,textWidth,34,i==epgDetailCast.selected,kCardAlt);
                print(x+8,top+3,credit.name+" · "+credit.role+(credit.character.empty()?"":" · "+credit.character),
                    fontSmall,kText,textWidth-16);
            }
            return;
        }
        const auto lines=suiteosd::HeroLines(suiteosd::EpgDetailText(meta,description),fontBody,X(textWidth));
        scroll=std::clamp(scroll,0,std::max(0,int(lines.size())-rows));
        for(int i=scroll;i<std::min(int(lines.size()),scroll+rows);++i)
            print(x,y+(i-scroll)*34,lines[i],fontBody,kText,textWidth);
    }
    bool epgDetailCastKey(eKeys base)
    {
        if(base==kNone)return false;
        if(epgDetailCast.active){
            if(base==kBack||base==kInfo||base==kBlue)epgDetailCast.Close();
            else if(base==kUp||base==kDown||base==kLeft||base==kRight)
                epgDetailCast.Move(base==kUp||base==kLeft?-1:1,int(epgDetailCredits.size()));
            else if(base==kOk&&epgDetailCast.selected<int(epgDetailCredits.size())){
                const auto name=epgDetailCredits[epgDetailCast.selected].name;
                openSearch(name);
            }
            return true;
        }
        if(base==kBlue&&!epgDetailCredits.empty()){epgDetailCast.Open();return true;}
        return false;
    }

    std::string createSelectedVdrTimer()
    {
        const suiteosd::TimelineEvent *selected = timelineSelectedEvent();
        if (!selected || timeline.channel < 0 ||
            timeline.channel >= int(timeline.channels.size()))
            return "Keine Sendung ausgewählt";
        if (selected->end <= time(nullptr))
            return "Diese Sendung ist bereits beendet";

        const int channelNumber = timeline.channels[timeline.channel].number;
        const tEventID eventID = selected->id;
        const time_t eventStart = selected->start;
        bool scheduled=false;
        const auto notice=createNativeTimer(channelNumber,eventID,eventStart,&scheduled,nullptr,
                                            timeline.channels[timeline.channel].nativeId);
        if(scheduled){
            // Do not let a read started before the timer mutation replace
            // the confirmed marker; the native revision will request fresh data.
            nativeHome.retireDetail(std::move(timelineRefreshJob));
            timeline.MarkTimer(eventID,eventStart);
            if(channelScheduleActive()&&channelSchedule.Selected())
                channelSchedule.events[channelSchedule.visible[channelSchedule.selected]].timerScheduled=true;
        }
        return notice;
    }

    std::string createNativeTimer(int channelNumber,tEventID eventID,time_t eventStart,bool *scheduled=nullptr,
                                  const suiteosd::CoreSearchEvent *search=nullptr,
                                  const std::string &nativeId={})
    {
        if(scheduled)*scheduled=false;
        // Match the lock order and timer life cycle of VDR's own
        // cMenuSchedule::Record(). Resolve the original event again under
        // its lock, so an outdated EPG snapshot never writes a wrong timer.
        LOCK_TIMERS_WRITE;
        LOCK_CHANNELS_READ;
        LOCK_SCHEDULES_READ;
        const cChannel *channel = nullptr;
        if(search){
            if(!suiteosd::ParseNativeSearchEventId(search->backendId,search->channelId,search->eventId,eventID))
                return "Sendung ist dem lokalen VDR nicht eindeutig zugeordnet";
            if(Channels)for(const cChannel *ch=Channels->First();ch;ch=Channels->Next(ch)){
                if(ch->GroupSep())continue;
                const cString id=ch->GetChannelID().ToString();
                if(*id&&search->channelId==*id){channel=ch;break;}
            }
        }else if(Channels&&!nativeId.empty()){
            for(const cChannel *ch=Channels->First();ch;ch=Channels->Next(ch)){
                if(ch->GroupSep())continue;
                const cString id=ch->GetChannelID().ToString();
                if(*id&&nativeId==*id){channel=ch;break;}
            }
        }else if(Channels)channel=Channels->GetByNumber(channelNumber);
        const cSchedule *schedule = channel && Schedules ?
            Schedules->GetSchedule(channel) : nullptr;
        const cEvent *event = schedule ? schedule->GetEventById(eventID) : nullptr;
        if (!event || event->EndTime() <= time(nullptr) ||
            (search ? !suiteosd::MatchNativeSearchEventTime(search->startTime,search->endTime,
                         event->StartTime(),event->EndTime()) : event->StartTime()!=eventStart))
            return search?"Sendung nicht mehr im lokalen EPG vorhanden":"Die Sendung wurde geändert. Bitte EPG neu öffnen";

        eTimerMatch match = tmNone;
        if (Timers->GetMatch(event, &match) && match == tmFull){
            if(scheduled)*scheduled=true;
            return "Ein Timer für diese Sendung ist bereits vorhanden";
        }

        cTimer *timer = new cTimer(event);
        if (Setup.SVDRPPeering && *Setup.SVDRPDefaultHost)
            timer->SetRemote(Setup.SVDRPDefaultHost);
        if (Timers->GetTimer(timer)) {
            delete timer;
            if(scheduled)*scheduled=true;
            return "Ein entsprechender Timer ist bereits vorhanden";
        }

        Timers->SetExplicitModify();
        Timers->Add(timer);
        Timers->SetModified();
        cString failure;
        if (!HandleRemoteTimerModifications(timer, nullptr, &failure)) {
            Timers->Del(timer);
            Timers->SetModified();
            return *failure ? std::string(*failure) : "VDR konnte den Timer nicht erstellen";
        }
        if (timer->Remote())
            Timers->SetSyncStateKey(StateKeySVDRPRemoteTimersPoll);
        // The VDR list is authoritative; GetTimer() verifies local readback.
        const bool confirmed=Timers->GetTimer(timer)!=nullptr;
        if(scheduled)*scheduled=confirmed;
        return confirmed?"Aufnahme programmiert":"Timer nicht bestätigt";
    }

    void drawTimelineDetails()
    {
        if (!timelineDetails) return;
        const auto *e = timelineSelectedEvent();
        if (!e || timeline.channel >= int(timeline.channels.size()))
            return;
        fill(0,0,1600,900,epgBackground);
        epgHeader(timelineTimerConfirm?"Timer anlegen":"Sendungsdetails");
        epgPanel(149,101,1418,717);
        drawChannelLogo(timeline.channels[timeline.channel],173,121,110,66);
        printFit(306,120,e->title,fontTitle,kText,1220);
        printFit(306,179,e->subtitle,fontLarge,kText,1220);
        printFit(174,240,timeline.channels[timeline.channel].name+"  ·  "+recordingDate(e->start)+"  ·  "+
                 formatTime(e->start)+" – "+formatTime(e->end)+"  ·  "+std::to_string((e->end-e->start)/60)+" Min.",
                 fontBody,epgMeta,1340);
        if(e->timerScheduled)epgTimerBadge(1470,241);
        const auto p=timelineDetailProgramme();
        drawEpgDetailBody(p,NativeHomeCache::focusProgrammeKey(p),e->description,176,298,1358,10,epgDetailScroll);
        if(timelineTimerConfirm){
            epgPanel(174,680,1360,80,true,epgCard);
            printFit(197,696,"Aufnahme programmieren?  OK: Bestätigen  ·  Zurück: Abbrechen",fontBody,kText,1300);
            printFit(197,728,"OK: VDR-Voreinstellungen  ·  Grün: vollständiger nativer Timereditor",fontSmall,epgMeta,1300);
        }else if(e->start<=timeline.now&&timeline.now<e->end){
            const int progress=suiteosd::Timeline::Progress(*e,timeline.now);
            fill(175,701,700,709,suiteosd::webSelection);
            if(progress)fill(175,701,175+525*progress/100,709,suiteosd::webProgress);
            print(715,693,std::to_string(progress)+" %  ·  Läuft jetzt",fontBody,epgMeta,450);
        }
        if(!timelineTimerNotice.empty())printFit(176,771,timelineTimerNotice,fontBody,epgMeta,1350);
        epgFooter(channelScheduleActive());
    }

    bool channelScheduleActive() const {
        return timelineActive&&timeline.view==suiteosd::Timeline::View::Channel;
    }
    void loadChannelSchedule(time_t wantedDay=0){
        const auto now=time(nullptr);
        const int number=timeline.channel>=0&&timeline.channel<int(timeline.channels.size())?
            timeline.channels[timeline.channel].number:0;
        channelSchedule.Reset(ReadChannelSchedule(number,suiteosd::ChannelSchedule::Midnight(now)),now,wantedDay);
        timelineTimerNotice.clear();
    }
    void clearChannelScheduleArtwork(){
        channelScheduleArtworkKeys.clear();nativeHome.retainScheduleArtwork(channelScheduleArtworkKeys);
    }
    Programme channelProgramme(const suiteosd::TimelineEvent &e) const {
        Programme p;
        const auto &ch=timeline.channels[timeline.channel];
        p.channelNumber=ch.number;p.channel=ch.name;p.eventId=e.id;p.start=e.start;p.end=e.end;
        p.title=e.title;p.subtitle=e.subtitle;p.description=e.description;p.timerScheduled=e.timerScheduled;
        return p;
    }
    static std::string scheduleDayLabel(time_t d,int i){
        if(i==0)return "Heute";
        if(i==1)return "Morgen";
        tm t{};char buf[32]={};
        static const char *const names[]={"So","Mo","Di","Mi","Do","Fr","Sa"};
        if(localtime_r(&d,&t))std::snprintf(buf,sizeof(buf),"%s %02d.%02d.",names[t.tm_wday],t.tm_mday,t.tm_mon+1);
        return buf;
    }
    void drawChannelSchedule(){
        fill(0,0,1600,900,epgBackground);
        epgHeader("Senderprogramm");
        if(timeline.channel>=0&&timeline.channel<int(timeline.channels.size()))
            drawZapStatus(timeline.channels[timeline.channel].number,1080,25,400);
        if(timeline.channels.empty()){
            print(160,220,"Keine Sender vorhanden",fontBody,kMuted);
            epgFooter(true);drawSidebar();return;
        }
        const auto &ch=timeline.channels[timeline.channel];
        drawChannelLogo(ch,150,90,98,55);
        print(266,94,std::to_string(ch.number)+" · "+ch.name,fontTitle,kText,1050);
        printFit(1120,105,"Links/Rechts: Sender  ·  0: Gruppe",fontSmall,epgMeta,440);
        const int firstDay=std::max(0,std::min(channelSchedule.day-2,int(channelSchedule.days.size())-7));
        for(int i=firstDay;i<std::min(firstDay+7,int(channelSchedule.days.size()));++i){
            const int x=150+(i-firstDay)*202;
            epgPanel(x,158,195,53,i==channelSchedule.day);
            print(x+12,170,scheduleDayLabel(channelSchedule.days[i],i),fontBody,kText,175);
        }
        const int first=channelSchedule.first;
        channelScheduleArtworkKeys.clear();
        // Queue only displayed events; the selected preview uses the existing focus owner.
        for(int i=first;i<first+suiteosd::ChannelSchedule::rows;++i){
            const auto *e=channelSchedule.At(i);
            if(e)channelScheduleArtworkKeys.push_back(NativeHomeCache::landscapeProgrammeKey(channelProgramme(*e)));
        }
        const auto *selected=channelSchedule.Selected();
        if(selected)channelScheduleArtworkKeys.push_back(NativeHomeCache::focusProgrammeKey(channelProgramme(*selected)));
        nativeHome.retainScheduleArtwork(channelScheduleArtworkKeys);
        for(int i=std::min(first+suiteosd::ChannelSchedule::rows,int(channelSchedule.visible.size()))-1;i>=first;--i){
            const auto *e=channelSchedule.At(i);
            if(!e)continue;
            const int y=225+(i-first)*119;
            epgPanel(150,y,795,110,i==channelSchedule.selected);
            const auto p=channelProgramme(*e);
            const auto &art=nativeHome.landscapeProgramme(p);
            if(art.valid())homePicture(art,162,y+10,160,90);
            else drawChannelLogo(ch,177,y+30,130,50);
            print(340,y+8,formatTime(e->start)+" – "+formatTime(e->end)+(e->timerScheduled?"  ·  REC":""),fontSmall,e->timerScheduled?0xFFF87171u:kFocus,580);
            printFit(340,y+35,e->title,fontBody,kText,580);
            printFit(340,y+72,e->subtitle,fontSmall,kMuted,580);
        }
        if(!selected)print(170,250,"Keine Programmdaten für diesen Tag",fontBody,kMuted,760);
        else {
            const auto p=channelProgramme(*selected);
            nativeHome.requestFocus(p);
            const auto found=focusPreviews.find(NativeHomeCache::focusProgrammeKey(p));
            epgPanel(961,225,607,585);
            const bool hasArt=found!=focusPreviews.end()&&found->second.fanart.valid()&&!found->second.metadata.fanartPath.empty();
            if(hasArt)homePicture(found->second.fanart,978,240,572,230);
            const int titleTop=hasArt?480:249;
            const auto titleLines=suiteosd::HeroLines(p.title,fontLarge,X(560));
            const int titleCount=std::min(hasArt?1:2,int(titleLines.size()));
            for(int i=0;i<titleCount;++i)
                printFit(984,titleTop+i*37,titleLines[i]+(i==titleCount-1&&int(titleLines.size())>titleCount?"…":""),fontLarge,kText,560);
            const int subTop=titleTop+std::max(1,titleCount)*42;
            if(!p.subtitle.empty())printFit(984,subTop,p.subtitle,fontBody,kText,560);
            const int timeTop=subTop+(p.subtitle.empty()?0:31);
            printFit(984,timeTop,formatTime(p.start)+" – "+formatTime(p.end)+"  ·  "+std::to_string((p.end-p.start)/60)+" Min.",fontBody,epgMeta,560);
            const auto description=found!=focusPreviews.end()?suiteosd::EpgDetailText(found->second.metadata,p.description):p.description;
            const int descriptionTop=timeTop+37;
            const auto lines=suiteosd::HeroLines(description,fontBody,X(555));
            const int count=std::max(0,(749-descriptionTop)/30);
            for(int i=0;i<std::min(count,int(lines.size()));++i)
                printFit(984,descriptionTop+i*30,lines[i]+(i==count-1&&int(lines.size())>count?"…":""),fontBody,kText,555);
            print(984,760,p.timerScheduled?"Timer vorhanden":p.end<=time(nullptr)?"Sendung beendet":"Rot: Aufnahme programmieren",fontSmall,kFocus,550);
        }
        epgFooter(true);
        drawTimelineDetails();
        drawSidebar();
    }
    void drawTimelineGroups()
    {
        fill(0,0,1600,900,epgBackground);
        epgHeader("Sendergruppen");
        epgPanel(149,100,540,65);
        print(170,117,"VDR-Sendergruppen",fontLarge,kText,500);
        const int groupFirst=std::max(0,timelineGroupCursor-8);
        for(int i=groupFirst;i<std::min(groupFirst+9,int(timeline.groups.size()));++i){
            const int y=178+(i-groupFirst)*68;
            const auto count=std::count_if(timeline.allChannels.begin(),timeline.allChannels.end(),
                [&](const auto &ch){return timeline.InGroup(ch,i);});
            epgPanel(149,y,540,60,i==timelineGroupCursor&&!timelineGroupPreviewFocus);
            printFit(170,y+15,timeline.groups[i],fontBody,kText,410);
            printFit(596,y+15,std::to_string(count),fontBody,epgMeta,75);
        }
        epgPanel(704,100,864,65,timelineGroupPreviewFocus);
        if(timelineGroupCursor>=0&&timelineGroupCursor<int(timeline.groups.size()))
            printFit(724,117,timeline.groups[timelineGroupCursor],fontLarge,kText,810);
        int matched=0,drawn=0;
        for(const auto &ch:timeline.allChannels){
            if(!timeline.InGroup(ch,timelineGroupCursor))continue;
            if(matched++<timelineGroupChannelFirst)continue;
            if(drawn>=9)continue;
            const int y=178+drawn++*68;
            epgPanel(704,y,864,60);
            printFit(725,y+17,std::to_string(ch.number),fontBody,epgMeta,78);
            drawChannelLogo(ch,802,y+8,78,43);
            printFit(896,y+17,ch.name,fontBody,kText,650);
        }
        if(!matched)print(724,190,"Keine Sender in dieser Gruppe",fontBody,epgMeta);
        else printFit(724,799,std::to_string(timelineGroupChannelFirst+1)+"–"+
            std::to_string(std::min(matched,timelineGroupChannelFirst+9))+" / "+std::to_string(matched),
            fontSmall,epgMeta,810);
        epgPanel(16,839,1568,55);
        printFit(36,851,"Pfeile: Gruppe / Senderliste",fontBody,kText,700);
        print(805,851,"OK: Gruppe übernehmen",fontBody,kText,430);
        print(1320,851,"Zurück: Abbrechen",fontBody,kText,240);
        drawSidebar();
    }

    void openTimelineGroups()
    {
        timelineGroupPicker=true;
        timelineGroupCursor=timeline.groupIndex;
        timelineGroupChannelFirst=0;
        timelineGroupPreviewFocus=false;
    }

    void drawTimeline()
    {
        if(timelineGroupPicker){drawTimelineGroups();return;}
        if(timelineDetails){drawTimelineDetails();drawSidebar();return;}
        if(channelScheduleActive()){drawChannelSchedule();return;}
        fill(0,0,1600,900,epgBackground);
        drawTimelineHeader();
        if (timeline.view == suiteosd::Timeline::View::Horizontal)
            drawTimelineHorizontal();
        else if (timeline.view == suiteosd::Timeline::View::Vertical)
            drawTimelineVertical();
        else
            drawTimelineList();
        epgFooter(false);
        drawTimelineDetails();
        drawSidebar();
    }

    bool refreshTimeline()
    {
        if(timelineDetails)return false;
        bool changed=false;
        if(timelineRefreshJob.valid()&&timelineRefreshJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto fresh=timelineRefreshJob.get();
                // NativeHome uses the authoritative VDR revision keys. No
                // periodic full schedule read, HTTP request or new EPG store.
                const int oldNumber=timeline.channels.empty()?0:timeline.channels[timeline.channel].number;
                const auto oldId=timeline.channels.empty()?std::string{}:timeline.channels[timeline.channel].nativeId;
                timeline.AdoptSnapshot(std::move(fresh.snapshot));
                const int number=timeline.channels.empty()?0:timeline.channels[timeline.channel].number;
                if(channelScheduleActive()){
                    const auto id=timeline.channels.empty()?std::string{}:timeline.channels[timeline.channel].nativeId;
                    if(number&&number==fresh.scheduleNumber&&number==oldNumber&&id==oldId)
                        channelSchedule.AdoptSnapshot(std::move(fresh.schedule),time(nullptr));
                    else if(number!=oldNumber||id!=oldId)loadChannelSchedule();
                }
                changed=true;
            }catch(const std::exception &){esyslog("suiteosd: native EPG refresh failed");}
        }
        const auto revision=nativeHome.snapshotRevision();
        if(!timelineRefreshJob.valid()&&seenTimelineRevision!=revision){
            seenTimelineRevision=revision;
            const auto base=timeline.baseStart;
            const int number=channelScheduleActive()&&!timeline.channels.empty()?timeline.channels[timeline.channel].number:0;
            timelineRefreshJob=suiteosd::dispatchAsync("native_epg_refresh",[base,number]{
                TimelineRefresh result;
                result.snapshot=ReadNativeTimeline(base);
                result.scheduleNumber=number;
                if(number)result.schedule=ReadChannelSchedule(number,suiteosd::ChannelSchedule::Midnight(time(nullptr)));
                return result;
            });
        }
        return changed;
    }

    void openTimeline(int heroChannel=0)
    {
        timelineFromHero=heroChannel>0;
        clearChannelScheduleArtwork();
        photosActive = false;
        photoThumbnails.clear();

        settingsActive = false;
        if (recordingsActive) closeRecordingBrowser();
        nativeHome.retireDetail(std::move(timelineRefreshJob));
        seenTimelineRevision=nativeHome.snapshotRevision();
        timeline = ReadNativeTimeline();
        timelineActive = true;
        timelineGroupPicker=false;
        if(heroChannel>0){
            timeline.Reset(time(nullptr),heroChannel);
            timeline.view=suiteosd::Timeline::View::Channel;
            loadChannelSchedule();
        }
        nav.sideFocused=false;
        timelineDetails = false;
        timelineTimerConfirm = false;
        timelineTimerNotice.clear();
        resetEpgDetail();
        channelLogos.clear();
        notice.clear();
    }

    bool queueTimelineTimerEditor()
    {
        const auto *event=timelineSelectedEvent();
        if(!event||timeline.channel<0||timeline.channel>=int(timeline.channels.size()))return false;
        auto context=std::make_unique<EpgTimerReturn>();
        context->eventId=event->id;context->eventStart=event->start;
        context->channelId=timeline.channels[timeline.channel].nativeId;
        context->channelNumber=timeline.channels[timeline.channel].number;
        context->navigation=nav;context->fromHero=timelineFromHero;
        if(!cRemote::CallPlugin("suiteosd"))return false;
        context->timeline=std::move(timeline);
        context->schedule=std::move(channelSchedule);
        epgTimerReturn=std::move(context);
        return true;
    }

    void restoreTimelineAfterEditor(std::unique_ptr<EpgTimerReturn> context)
    {
        nav=context->navigation;
        timeline=std::move(context->timeline);
        channelSchedule=std::move(context->schedule);
        timeline.AdoptSnapshot(ReadNativeTimeline(timeline.baseStart));
        timeline.UpdateClock(time(nullptr));
        timelineActive=true;
        timelineFromHero=context->fromHero;
        timelineGroupPicker=false;
        seenTimelineRevision=nativeHome.snapshotRevision();
        if(channelScheduleActive()&&!timeline.channels.empty()){
            const auto &ch=timeline.channels[timeline.channel];
            channelSchedule.AdoptSnapshot(ReadChannelSchedule(ch.number,suiteosd::ChannelSchedule::Midnight(time(nullptr))),time(nullptr));
        }
        const auto *event=timelineSelectedEvent();
        const bool sameChannel=!timeline.channels.empty()&&
            (context->channelId.empty()?timeline.channels[timeline.channel].number==context->channelNumber:
             timeline.channels[timeline.channel].nativeId==context->channelId);
        timelineDetails=sameChannel&&event&&event->id==context->eventId&&event->start==context->eventStart;
        timelineTimerConfirm=false;
        resetEpgDetail();
    }

    eOSState timelineKey(eKeys base)
    {
        const time_t current=time(nullptr);
        const bool minuteChanged=current/60!=timeline.now/60;
        if(timelineGroupPicker){
            if(base==kNone)return osContinue;
            const int groups=int(timeline.groups.size());
            if(base==kBack)timelineGroupPicker=false;
            else if(base==kOk){
                const auto day=channelSchedule.days.empty()?0:channelSchedule.days[channelSchedule.day];
                const int before=timeline.channels.empty()?0:timeline.channels[timeline.channel].number;
                timeline.SelectGroup(timelineGroupCursor);
                const int after=timeline.channels.empty()?0:timeline.channels[timeline.channel].number;
                timelineGroupPicker=false;
                if(channelScheduleActive()&&before!=after)loadChannelSchedule(day);
            }else if(base==kLeft)timelineGroupPreviewFocus=false;
            else if(base==kRight)timelineGroupPreviewFocus=true;
            else if(base==kUp||base==kDown||base==k0){
                const int step=base==kUp?-1:1;
                if(timelineGroupPreviewFocus&&base!=k0){
                    const int count=int(std::count_if(timeline.allChannels.begin(),timeline.allChannels.end(),
                        [&](const auto &ch){return timeline.InGroup(ch,timelineGroupCursor);}));
                    timelineGroupChannelFirst=std::clamp(timelineGroupChannelFirst+step,0,std::max(0,count-9));
                }else if(groups){
                    timelineGroupCursor=base==k0?(timelineGroupCursor+1)%groups:
                        std::clamp(timelineGroupCursor+step,0,groups-1);
                    timelineGroupChannelFirst=0;
                }
            }else return osContinue;
            draw();return osContinue;
        }
        // Freeze the displayed event while its details/confirmation are
        // open. Never retarget a timer because the clock crossed a boundary.
        if(base==kNone){
            if(!timelineDetails){
                bool changed=refreshTimeline()||minuteChanged;
                if(timeline.CombinedList()||timeline.view==suiteosd::Timeline::View::Next){
                    for(int i=timeline.firstChannel;i<std::min(timeline.firstChannel+suiteosd::Timeline::kRows,int(timeline.channels.size()));++i){
                        const auto &row=timeline.channels[i];
                        for(bool next:{false,true})
                            changed=changed||suiteosd::Timeline::ListEventIndex(row,timeline.now,next)!=suiteosd::Timeline::ListEventIndex(row,current,next);
                    }
                }
                if(changed){timeline.UpdateClock(current);draw();}
            }
            return osContinue;
        }
        if (timelineDetails) {
            if (timelineTimerConfirm) {
                if(base==kGreen){
                    if(queueTimelineTimerEditor())return osEnd;
                    timelineTimerNotice="Nativer Timereditor nicht verfügbar";
                }else if (base == kOk) {
                    timelineTimerNotice = createSelectedVdrTimer();
                    timelineTimerConfirm = false;
                } else if (base == kBack || base == kInfo) {
                    timelineTimerConfirm = false;
                }
            } else if(epgDetailCastKey(base)){
                // Cast selection owns navigation until it closes.
            } else if(base==kUp||base==kDown||base==kLeft||base==kRight){
                epgDetailScroll=std::max(0,epgDetailScroll+(base==kUp||base==kLeft?-1:1));
            } else if (base == kRed || base == kRecord) {
                timelineTimerConfirm = true;
                timelineTimerNotice.clear();
            } else if (base == kBack || base == kInfo || base == kOk) {
                timelineDetails = false;
                timeline.UpdateClock(current);
                resetEpgDetail();timelineTimerNotice.clear();
            } else {
                return osContinue;
            }
            draw();
            return osContinue;
        }
        if(base==k9){
            if(timeline.channel>=0&&timeline.channel<int(timeline.channels.size())){
                const auto &ch=timeline.channels[timeline.channel];
                return openPipMenu(ch.nativeId,ch.name);
            }
            return openPipMenu({},{});
        }
        if(channelScheduleActive()&&base!=kBack){
            const auto day=channelSchedule.days.empty()?0:channelSchedule.days[channelSchedule.day];
            switch(base){
            case kGreen: channelSchedule.MoveDay(-1);break;
            case kYellow: channelSchedule.MoveDay(1);break;
            case kUp: channelSchedule.MoveEvent(-1);break;
            case kDown: channelSchedule.MoveEvent(1);break;
            case kLeft: case kRight:{
                const int before=timeline.channel;
                timeline.MoveChannel(base==kLeft?-1:1);
                if(before!=timeline.channel)loadChannelSchedule(day);
                break;
            }
            case kBlue: clearChannelScheduleArtwork();timeline.NextView();break;
            case k0: openTimelineGroups();break;
            case kInfo: case kOk: case kRed: case kRecord:
                if(channelSchedule.Selected()){
                    resetEpgDetail();timelineDetails=true;timelineTimerNotice.clear();
                    timelineTimerConfirm=base==kRed||base==kRecord;
                }
                break;
            default:return osContinue;
            }
            draw();return osContinue;
        }
        switch (base) {
        case kBack:
            clearChannelScheduleArtwork();
            nativeHome.retireDetail(std::move(timelineRefreshJob));
            timelineActive = false;
            nav.sideFocused = false;
            if(!timelineFromHero)nav.section = 0;
            timelineFromHero=false;
            draw();
            return osContinue;
        case kRed:
            timeline.UpdateClock(current);
            timeline.SelectListColumn(false);
            timeline.JumpNow();
            break;
        case kGreen:
            timeline.SetPage(0);
            break;
        case kYellow:
            timeline.SetPage(1);
            if (timeline.view == suiteosd::Timeline::View::Now ||
                timeline.view == suiteosd::Timeline::View::Next ||
                timeline.view == suiteosd::Timeline::View::Live)
                timeline.view = suiteosd::Timeline::View::Horizontal;
            break;
        case kBlue:
            timeline.NextView();
            if(channelScheduleActive())loadChannelSchedule();
            break;
        case k0:
            openTimelineGroups();
            break;
        case kUp:
            if (timeline.view == suiteosd::Timeline::View::Vertical)
                timeline.MoveEvent(-1);
            else
                timeline.MoveChannel(-1);
            break;
        case kDown:
            if (timeline.view == suiteosd::Timeline::View::Vertical)
                timeline.MoveEvent(1);
            else
                timeline.MoveChannel(1);
            break;
        case kLeft:
            if(timeline.CombinedList())timeline.SelectListColumn(false);
            else if (timeline.view == suiteosd::Timeline::View::Vertical)
                timeline.MoveChannel(-1);
            else
                timeline.MoveEvent(-1);
            break;
        case kRight:
            if(timeline.CombinedList())timeline.SelectListColumn(true);
            else if (timeline.view == suiteosd::Timeline::View::Vertical)
                timeline.MoveChannel(1);
            else
                timeline.MoveEvent(1);
            break;
        case kRecord:
        case kInfo:
        case kOk:
            if (timelineSelectedEvent()) {
                timelineDetails = true;
                resetEpgDetail();timelineTimerConfirm = base==kRecord;
                timelineTimerNotice.clear();
            }
            break;
        default: return osContinue;
        }
        draw();
        return osContinue;
    }

    eOSState playBrowserRecording()
    {
        const Recording *rec = browserSelectedRecording();
        if (!rec || rec->fileName.empty()) {
            browserNotice = "Bitte eine Aufnahme auswählen";
            return osContinue;
        }
        restoreLivePreview(); // Fullscreen replay owns the video plane
        cReplayControl::SetRecording(rec->fileName.c_str());
        const auto known=detailRows.find(rec->fileName);
        cControl::Launch(new cSuiteReplayControl(nativeHome,*rec,
            known==detailRows.end()?suiteosd::CoreSearchRecording{}:known->second));
        return osEnd;
    }

    eOSState manageNativeRecording(const Recording &rec,std::string &message)
    {
        if(queueNativeRecordingMenu(rec.fileName)){
            restoreLivePreview();
            return osEnd;
        }
        message="Lokale Aufnahme oder VDR-Verwaltung nicht verfügbar";
        return osContinue;
    }

    eOSState deleteBrowserRecording()
    {
        const Recording *rec = browserSelectedRecording();
        if (!rec) return osContinue;
        const std::string fileName = rec->fileName;
        // VDR's existing recordings menu owns the more complex "currently
        // recording", remote timer and background editing workflows. Hand
        // those cases to it rather than implement a conflicting deletion path.
        if (cRecordControls::GetRecordControl(fileName.c_str()) ||
            RecordingsHandler.GetUsage(fileName.c_str())) {
            browserNotice = "Laufende/Bearbeitete Aufnahme: VDR-Verwaltung öffnen";
            return manageNativeRecording(*rec,browserNotice);
        }
        RecordingsHandler.Del(fileName.c_str()); // never while holding list locks
        bool removed = false;
        {
            cStateKey writeKey, deletedKey;
            cRecordings *recordings = cRecordings::GetRecordingsWrite(writeKey);
            cRecordings *deleted = cRecordings::GetDeletedRecordingsWrite(deletedKey);
            if (recordings && deleted) {
                cRecording *recording = recordings->GetByName(fileName.c_str());
                if (recording && recording->Delete()) {
                    cReplayControl::ClearLastReplayed(fileName.c_str());
                    if (cReplayControl::NowReplaying() &&
                        std::strcmp(cReplayControl::NowReplaying(), fileName.c_str()) == 0)
                        cControl::Shutdown();
                    recordings->Del(recording, false);
                    deleted->Add(recording);
                    recordings->SetModified();
                    deleted->SetModified();
                    removed = true;
                }
            }
            deletedKey.Remove();
            writeKey.Remove();
        }
        if (removed) {
            cVideoDiskUsage::ForceCheck();
            cRecordings::TouchUpdate();
            if(auto old=recordingMeta.find(fileName);old!=recordingMeta.end())forgetComposite(old->second.artwork);
            recordingMeta.erase(fileName);
            nativeHome.cancelPending();
            ++homePosterRevision;
            recordingDetailImages.erase(fileName);
            cancelGenreRead();
            refreshHomeSnapshot();
            refreshBrowser();
            browserNotice = "Aufnahme gelöscht";
        } else
            browserNotice = "VDR konnte die Aufnahme nicht löschen";
        return osContinue;
    }

    eOSState browserKey(eKeys base)
    {
        if(base==kNone)return osContinue;
        if (browserDeleteConfirm) {
            if (base == kBack || base == kYellow) {
                browserDeleteConfirm = false;
            } else if (base == kOk) {
                browserDeleteConfirm = false;
                const eOSState result = deleteBrowserRecording();
                if (result != osContinue) return result;
            } else return osContinue;
            draw();
            return osContinue;
        }
        if (browserDetails) {
            if (handleDetailCast(base, browserSelectedRecording())) return osContinue;
            if (base == kOk || base == kPlay || base == kRed) {
                const eOSState result = playBrowserRecording();
                if (result != osContinue) return result;
            } else if (base == kYellow) {
                if(const auto *rec=browserSelectedRecording()){
                    const auto result=manageNativeRecording(*rec,browserNotice);
                    if(result!=osContinue)return result;
                }
            } else if (base == kBack || base == kInfo || base == kBlue) {
                browserDetails = false;
            } else return osContinue;
            draw();
            return osContinue;
        }
        if (nav.sideFocused) {
            if (base == kBack || base == kRight) {
                nav.sideFocused = false;
                draw();
                return osContinue;
            }
            if (base == kUp)
                nav.Move(suiteosd::Direction::Up, 1, 4, false);
            else if (base == kDown)
                nav.Move(suiteosd::Direction::Down, 1, 4, false);
            else if (base == kOk) {
                const int target = nav.sideIndex;
                nav.sideFocused = false;
                if (target == 3) {
                    recordingBrowser.tabsFocused = true;
                } else if (target == 0) {
                    closeRecordingBrowser();
                } else {
                    closeRecordingBrowser();
                    const eOSState result = action(suiteosd::Activation::Module);
                    if (result != osContinue) return result;
                }
            }
            draw();
            return osContinue;
        }

        if (base == kBack) {
            if (!recordingBrowser.Back())
                closeRecordingBrowser();
        } else if (base == kGreen || base == k0) {
            recordingBrowser.ToggleSort();
            browserNotice.clear();
        } else if (base == kInfo || base == kBlue) {
            if (browserSelectedRecording()) { detailCastNav.Close(); detailScroll=0; browserDetails = true; }
        } else if (base == kYellow) {
            if (browserSelectedRecording()) browserDeleteConfirm = true;
        } else if (base == kRed || base == kPlay) {
            const eOSState result = playBrowserRecording();
            if (result != osContinue) return result;
        } else if (recordingBrowser.tabsFocused) {
            if (base == kLeft) {
                if (recordingBrowser.view == suiteosd::RecordingBrowser::View::Folders) {
                    nav.sideFocused = true;
                    nav.sideIndex = 3;
                } else {
                    recordingBrowser.ChangeView(static_cast<suiteosd::RecordingBrowser::View>(
                        int(recordingBrowser.view) - 1));
                    refreshBrowser();
                }
            } else if (base == kRight) {
                if (recordingBrowser.view != suiteosd::RecordingBrowser::View::All) {
                    recordingBrowser.ChangeView(static_cast<suiteosd::RecordingBrowser::View>(
                        int(recordingBrowser.view) + 1));
                    refreshBrowser();
                }
            } else if (base == kDown || base == kOk)
                recordingBrowser.tabsFocused = false;
        } else {
            switch (base) {
            case kLeft: recordingBrowser.Move(-1, 0); break;
            case kRight: recordingBrowser.Move(1, 0); break;
            case kUp: recordingBrowser.Move(0, -1); break;
            case kDown: recordingBrowser.Move(0, 1); break;
            case kOk: {
                const std::string fileName = recordingBrowser.Open();
                if (!fileName.empty()) {
                    detailCastNav.Close();
                    detailScroll = 0;
                    browserDetails = true;
                }
                break;
            }
            default: return osContinue;
            }
        }
        if(recordingsActive)ensureGenreRead();
        draw();
        return osContinue;
    }

    void drawHeader()
    {
        print(104, 15, "VDR Suite", fontCinemaBrand, kText, 200);
        const auto now=time(nullptr);
        tm date{};char buf[64]={};
        if(localtime_r(&now,&date))strftime(buf,sizeof(buf),"%a, %d. %b.",&date);
        print(1320,24,buf,fontBody,kText,143);
        print(1495,19,formatTime(now),fontLarge,kText,102);
    }

    void drawHero(int scroll)
    {
        int y = 89 - scroll;
        if (y + 275 < 80 || y > 830)
            return;
        panel(154, y, 1000, 270, nav.section == 0 && !nav.sideFocused, kSurface);
        suiteosd::TimelineChannel logo; logo.name=data.live.channel;
        drawChannelLogo(logo,187,y+22,130,88);
        print(337, y + 23, "LIVE-TV  ·  KANAL " + std::to_string(data.live.channelNumber),
              fontSmall, kFocus);
        print(337, y + 61, data.live.channel.empty() ? "Kein aktiver Sender" : data.live.channel,
              fontTitle, kText, 482);
        // Match the approved Webfrontend Home: Jetzt and Als Nächstes
        // come from VDR's present/following events for the tuned channel.
        print(189, y + 130, "JETZT", fontSmall, kFocus);
        print(189, y + 161, data.live.title.empty() ? "EPG nicht verfügbar" : data.live.title,
              fontBody, kText, 302);
        print(189, y + 207, data.live.time, fontSmall, kMuted, 303);
        print(518, y + 130, "ALS NÄCHSTES", fontSmall, kFocus);
        print(518, y + 161,
              data.liveNext.title.empty() ? "EPG nicht verfügbar" : data.liveNext.title,
              fontBody, kText, 285);
        print(518, y + 207, data.liveNext.time, fontSmall, kMuted, 286);
        fill(189, y + 242, 805, y + 250, kLine);
        fill(189, y + 242, 189 + (616 * data.live.progress / 100), y + 250, kFocus);
        panel(830, y + 18, 272, 224, false, kCardAlt);
        print(845, y + 30, "ZUR SENDUNG", fontSmall, kFocus, 242);
        const std::string synopsis = data.live.description.empty() ?
            "Keine Beschreibung verfügbar." : data.live.description;
        std::istringstream words(synopsis);
        std::string line, word;
        int lineY = y + 65;
        while (words >> word && lineY <= y + 200) {
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && fontSmall && fontSmall->Width(candidate.c_str()) > X(242)) {
                print(845, lineY, line, fontSmall, kText, 242);
                lineY += 26;
                line = word;
            } else line = candidate;
        }
        if (lineY <= y + 200) print(845, lineY, line, fontSmall, kText, 242);

    }

    suiteosd::Artwork loadHomePoster(const std::string &path) {
        const int w=X(HL::posterW),h=Y(HL::posterH);
        return suiteosd::CoverHomePoster(
            suiteosd::LoadArtwork(path,std::min(1024,w*2),std::min(1024,h*2)),
            w,h,0,suiteosd::webCard);
    }
    size_t homePosterCapacity() const {
        const size_t bytes=size_t(std::max(1,X(HL::posterW)))*std::max(1,Y(HL::posterH))*4;
        return std::clamp<size_t>((32U*1024U*1024U)/bytes,1,192);
    }
    void forgetComposite(const suiteosd::Artwork &art){
        const auto id=reinterpret_cast<std::uintptr_t>(&art);
        cinematicComposites.eraseIf([&](const auto &key,const auto &){return key.second==id;});
    }
    void trimLocalHomeArtwork(){
        if(homeArtwork.size()>=homePosterCapacity())
            homeArtwork.evictOldest([&](const auto &,const auto &art){forgetComposite(art);});
    }
    const suiteosd::Artwork &programmePoster(const Programme &item)
    {
        return nativeHome.programme(item);
    }

    void homePicture(const suiteosd::Artwork &art,int x,int y,int w,int h)
    {
        if(!art.valid())return;
        cImage img(cSize(art.width,art.height),art.argb.data());
        osd->DrawImage(cPoint(X(x)+(X(w)-art.width)/2,Y(y)+(Y(h)-art.height)/2),img);
    }
    void homeCard(int x,int y,int w,int h,bool focused)
    {
        fill(x-1,y-1,x+w+1,y+h+1,focused?kFocus:kLine);
        fill(x,y,x+w,y+h,kCard);
    }
    const suiteosd::Artwork &cinematicLogo(const std::string &name)
    {
        return nativeHome.requestLogo(name);
    }
    int cinematicSidebarWidth() const {return nav.ExpandedSidebar()?HL::expandedSidebarWidth:nav.IconSidebar()?HL::sidebarWidth:0;}
    int homeCardX(int col) const {return HL::cardX(col,nav.ExpandedSidebar(),nav.IconSidebar());}
    int homeLeft() const {return homeCardX(0);}
    const suiteosd::Artwork &cinematicBackground(bool sidebarPatch=false,bool plain=false)
    {
        auto &bg=cinematicBackgrounds[(!plain&&(nav.ExpandedSidebar()||sidebarPatch))?1:0];
        if(!bg.valid()||bg.width!=width||bg.height!=height){
            cinematicFrames.clear();cinematicComposites.clear();cinematicGlyphs.clear();
            // The full approved raster is generated by prepareBackground() on its worker.
            // On a genuinely cold start use the same dark base while it is pending.
            bg={width,height,std::vector<uint32_t>(size_t(width)*height,kBackground)};
        }
        return bg;
    }
    void drawCinemaImage(const cImage &img,int x,int y)
    {
        if(railDrawPixmap)
            railDrawPixmap->DrawImage(cPoint(x+railDrawX,y+railDrawY),img);
        else osd->DrawImage(cPoint(x,y),img);
    }
    void drawCinemaImage(const suiteosd::Artwork &art,int x,int y)
    {
        if(!art.valid())return;
        cImage img(cSize(art.width,art.height),art.argb.data());
        drawCinemaImage(img,x,y);
    }
    // The VDR image constructor without a source allocates uninitialized pixels.
    // Fill that single native buffer directly, instead of zeroing a temporary
    // Artwork, copying the crop into it, and copying it again into cImage.
    std::unique_ptr<cImage> homeBackgroundRegion(int x,int y,int w,int h)
    {
        const auto &bg=cinematicBackground();
        auto image=std::make_unique<cImage>(cSize(w,h));
        for(int row=0;row<h;++row){
            const auto *source=bg.argb.data()+size_t(y+row)*width+x;
            for(int col=0;col<w;++col)
                image->SetPixel(cPoint(col,row),source[col]);
        }
        return image;
    }
    void paintHomeBackground()
    {
        drawCinemaImage(cinematicBackground(),0,0);
    }
    const suiteosd::CinemaPatch &cinemaFrame(int x,int y,int w,int h,int radius,suiteosd::CinemaStyle style,bool plain=false)
    {
        const bool sidebarPatch=style==suiteosd::CinemaStyle::Sidebar;
        const auto &bg=cinematicBackground(sidebarPatch,plain);
        const std::array<int,7> key{{x,y,w,h,radius,int(style),(!plain&&(nav.ExpandedSidebar()||sidebarPatch))?1:0}};
        auto it=cinematicFrames.find(key);
        if(it!=cinematicFrames.end())return it->second;
        suiteosd::CinemaPatch patch;
        if(nativeHome.graphicsReady()){
            suiteosd::PerfStage frame("frame_begin","frame_end");
            patch=suiteosd::CinematicFrame(bg,X(x),Y(y),X(w),Y(h),
                std::max(1,X(radius)),style,std::max(.5,double(width)/1600),
                HL::frameMargin);
        }else{
            // Neutral, bounded cold placeholder; the prepared raster replaces it once.
            patch.x=X(x);patch.y=Y(y);
            const int pw=std::max(1,X(w)),ph=std::max(1,Y(h));
            const auto edge=style==suiteosd::CinemaStyle::Focus||style==suiteosd::CinemaStyle::Sidebar?kFocus:kLine;
            patch.image={pw,ph,std::vector<uint32_t>(size_t(pw)*ph,kSurface)};
            for(int i=0;i<pw;++i){patch.image.argb[i]=edge;patch.image.argb[size_t(ph-1)*pw+i]=edge;}
            for(int i=0;i<ph;++i){patch.image.argb[size_t(i)*pw]=edge;patch.image.argb[size_t(i)*pw+pw-1]=edge;}
        }
        const auto bytes=[](const auto &p){return p.image.argb.capacity()*sizeof(uint32_t);};
        while(cinematicFrames.size()&&(cinematicFrames.size()>=160||cinematicFrames.totalWeight(bytes)+bytes(patch)>suiteosd::CinematicFrameBudget(width,height)))cinematicFrames.evictOldest();
        return cinematicFrames.emplace(key,std::move(patch)).first->second;
    }
    void cinemaPanel(int x,int y,int w,int h,int radius,suiteosd::CinemaStyle style,bool plain=false)
    {
        const auto &f=cinemaFrame(x,y,w,h,radius,style,plain);
        drawCinemaImage(f.image,f.x,f.y);
    }
    // Draw only a neutral local symbol; no synthetic cover or network request.
    void missingArtwork(int x,int y,int w,int cy,bool loading=false)
    {
        const int cx=x+w/2;
        fill(cx-15,cy-18,cx+15,cy+18,kLine);
        fill(cx-11,cy-14,cx+11,cy+14,kCardAlt);
        for(int j=-11;j<=11;j+=8){fill(cx-14,cy+j,cx-11,cy+j+2,kMuted);fill(cx+11,cy+j,cx+14,cy+j+2,kMuted);}
        printFit(x+8,cy+26,suiteosd::MissingArtworkLabel(loading),fontCinemaMeta?fontCinemaMeta:fontSmall,kMuted,w-16);
    }
    void portraitCard(int x,int y,bool focused,const suiteosd::Artwork *art=nullptr,bool loading=false,bool topAligned=false)
    {
        const int w=HL::cardWidth,h=HL::cardHeight,r=HL::radius;
        const auto &frame=cinemaFrame(x,y,w,h,r,focused?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Poster);
        if(!art||!art->valid()){
            drawCinemaImage(frame.image,frame.x,frame.y);
            if(art)missingArtwork(x,y,w,y+(topAligned?HL::programmeArtworkH:HL::posterH)/2-15,loading);
            return;
        }
        const std::array<int,7> geom{{x,y,w,h,r,int(focused),int(nav.ExpandedSidebar())+2*int(topAligned)}};
        const auto key=std::make_pair(geom,reinterpret_cast<std::uintptr_t>(art));
        auto it=cinematicComposites.find(key);
        if(it==cinematicComposites.end()){
            auto patch=frame;
            suiteosd::CinematicArtwork(patch,*art,X(x)+(X(w)-art->width)/2,
                Y(y+1),X(x),Y(y),X(w),Y(h),X(r),
                std::max(1.0,(focused?3.5:1.2)*width/1600.0));
            const auto bytes=[](const auto &p){return p.image.argb.capacity()*sizeof(uint32_t);};
            while(cinematicComposites.size()&&(cinematicComposites.size()>=80||cinematicComposites.totalWeight(bytes)+bytes(patch)>16U*1024U*1024U))cinematicComposites.evictOldest();
            it=cinematicComposites.emplace(key,std::move(patch)).first;
        }
        drawCinemaImage(it->second.image,it->second.x,it->second.y);
    }
    void printFit(int x,int y,const std::string &value,const cFont *font,tColor color,int maxWidth)
    {
        if(!font||value.empty())return;
        print(x,y,suiteosd::EllipsizeUtf8(value,X(maxWidth),
            [font](const std::string &s){return font->Width(s.c_str());}),font,color,maxWidth);
    }
    void portraitTitle(int x,int top,const std::string &title,const std::string &subtitle,
                       const std::string &episode={}) {
        const auto *f=fontCinemaCard?fontCinemaCard:fontSmall;
        auto lines=suiteosd::HeroLines(title,f,X(HL::cardWidth-16));
        // A separate opaque caption below the full 2:3 poster.
        const int titleY=top+HL::posterH+5;
        const auto &meta=subtitle.empty()?episode:subtitle;
        const int maxLines=meta.empty()?2:1;
        for(int i=0;i<maxLines&&i<int(lines.size());++i)
            printFit(x+8,titleY+i*19,lines[i]+(i==maxLines-1&&int(lines.size())>maxLines?"…":""),f,kText,HL::cardWidth-16);
        if(!meta.empty())
            printFit(x+8,titleY+23,meta,fontCinemaMeta?fontCinemaMeta:fontSmall,kMuted,HL::cardWidth-16);
    }
    void cinematicHeading(int y,const std::string &heading)
    {
        // Card patches are opaque, including their outer margin. Keep the
        // actual font height above the first patch pixel even at small OSD sizes.
        const auto *font=fontLarge&&fontLarge->Height()<=Y(HL::titleHeight-HL::frameMargin-1)?fontLarge:fontBody;
        if(!font)return;
        print(homeLeft(),y,heading,font,kText,800);
        const int x=homeLeft()+font->Width(heading.c_str())*1600/std::max(1,width)+15;
        for(int j=0;j<8;++j){fill(x+j,y+8+j,x+j+1,y+9+j,kText);
            fill(x+7-j,y+16+j,x+8-j,y+17+j,kText);}
    }
    void cinemaProgress(int x,int y,int w,int percent)
    {
        fill(x,y,x+w-1,y+4,kLine);
        const int done=w*std::clamp(percent,0,100)/100;
        if(done>0)fill(x,y,x+done-1,y+4,suiteosd::webProgress);
    }
    void drawPrograms(int section, int y, const char *heading, const std::vector<Programme> &items)
    {
        cinematicHeading(y,heading);
        if(traceRailDrawing)traceRailDrawing->state=items.empty()?(nativeHome.snapshot()?2:0):1;
        for(int col=0;col<HL::visibleColumns(nav.ExpandedSidebar()) && nav.firstCard[section]+col<int(items.size());++col){
            const int index=nav.firstCard[section]+col,x=homeCardX(col),top=y+HL::titleHeight;
            const auto &item=items[index];
            const bool focus=!nav.sideFocused&&nav.section==section&&nav.card[section]==index;
            const auto &poster=programmePoster(item);
            portraitCard(x,top,focus,&poster,false,true);
            if(traceRailDrawing)traceRailDrawing->record(true,poster.valid());
            // The whole card is the only focus target. Metadata is below
            // the artwork, never on top of it. Full details remain on Info.
            const int inner=HL::cardWidth-16;
            const int caption=top+HL::programmeArtworkH+5;
            const auto lines=suiteosd::HeroLines(item.title,fontCinemaCard,X(inner));
            for(int i=0;i<2&&i<int(lines.size());++i)
                printFit(x+8,caption+i*19,lines[i]+(i==1&&lines.size()>2?"…":""),fontCinemaCard,kText,inner);
            const auto logo=nativeHome.logos.find(item.channel);
            const bool showName=!poster.valid()||logo==nativeHome.logos.end()||!logo->second.valid();
            const auto timing=item.time+(showName?" · "+item.channel:std::string{});
            printFit(x+8,caption+42,timing,fontCinemaMeta,kMuted,inner-(item.timerScheduled?10:0));
            if(item.timerScheduled)
                fill(x+HL::cardWidth-13,caption+46,x+HL::cardWidth-8,caption+52,0xFFEF4444u);
            if(section==1)cinemaProgress(x+8,top+HL::cardHeight-8,inner,HL::progressPercent(item.start,item.end,time(nullptr)));
        }
        if(items.empty())print(homeLeft(),y+94,"Keine EPG-Daten verfügbar",fontBody,kMuted);
    }

    static RecordingMeta cardMetadata(const suiteosd::DetailMetadata &d){
        RecordingMeta meta;
        meta.title=d.title;meta.episode=d.episode;meta.release=d.release;meta.overview=d.overview;meta.genres=d.genres;
        meta.season=d.season;meta.episodeNumber=d.episodeNumber;meta.runtime=d.runtime;meta.rating=d.rating;
        return meta;
    }
    void retainRecordingMeta(const std::string &file,RecordingMeta meta){
        const auto bytes=[](const auto &v){return v.artwork.argb.capacity()*sizeof(uint32_t);};
        if(auto old=recordingMeta.find(file);old!=recordingMeta.end()){
            forgetComposite(old->second.artwork);recordingMeta.erase(file);
        }
        while(recordingMeta.size()&&(recordingMeta.size()>=48||recordingMeta.totalWeight(bytes)+bytes(meta)>16U*1024U*1024U))
            recordingMeta.evictOldest([&](const auto &,const auto &old){forgetComposite(old.artwork);});
        recordingMeta.insertOrAssign(file,std::move(meta));
    }
    const RecordingMeta &metaFor(const Recording &item,bool allowRead=true)
    {
        auto cached=recordingMeta.find(item.fileName);
        if(cached!=recordingMeta.end()&&cached->second.artworkAttempted)return cached->second;
        if(allowRead&&suiteosd::RecordingCardReadAllowed(recordingsActive,cardJobs.size(),cardJobs.count(item.fileName)!=0)){
            suiteosd::CoreSearchRecording row;
            if(auto it=detailRows.find(item.fileName);it!=detailRows.end())row=it->second;
            const auto prior=cached!=recordingMeta.end()?cached->second.verifiedRow:suiteosd::CoreSearchRecording{};
            const auto asset=cached!=recordingMeta.end()?cached->second.posterArtworkId:std::string{};
            const std::string origin=gCoreUrl,profile=deviceProfilePath();
            const int pw=std::min(1024,X(132)),ph=std::min(1536,Y(198));
            const auto generation=detailGeneration;auto cancel=detailCancel;
            auto *cache=&nativeHome.privateArtwork;const auto epoch=cache->epoch();
            cardJobs.emplace(item.fileName,suiteosd::dispatchAsync("card_submit",[item,row,prior,asset,origin,profile,pw,ph,generation,cancel,cache,epoch]{
                // No title search or repeat detail read when this view already
                // obtained an exact native binding. Otherwise resolve details
                // once, then use the exact authorized raster if still valid.
                const bool reuse=suiteosd::ReuseRecordingCardDetail(prior.backendId,prior.id);
                RecordingDetailReadback result;
                if(reuse){
                    result.fileName=item.fileName;result.generation=generation;
                    result.artworkOnly=true;result.row=prior;result.image.posterArtworkId=asset;
                }else result=readCanonicalRecording(item,row,origin,profile,0,0,0,0,true,generation,cancel);
                result.cardCacheEpoch=epoch;
                if(result.row.id.empty()||cancel->load()||!cache->current(epoch))return result;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                    result.artworkDenied=true;
                }else{
                    const auto scope=client.artworkCredentialScope();
                    const auto exact=result.image.posterArtworkId;
                    const NativeHomeCache::PrivateKey key{scope,result.row.backendId,"browser:"+result.row.id,pw,ph};
                    // Only a freshly authorized detail can vouch for a
                    // cached asset. Older in-view metadata uses the normal
                    // authenticated image GET instead of trusting a raster.
                    if(!reuse&&!scope.empty()&&!exact.empty()){
                        auto cached=cache->getFor(epoch,key);
                        if(cached.asset==exact&&cached.pixels.valid()){
                            result.image.poster=std::move(cached.pixels);
                            suiteosd::homeTrace("recording_browser_raster_hit");return result;
                        }
                    }
                    std::string bytes,actual;int maxAge=0;
                    const auto began=PerfClock::now();
                    const auto status=client.publicRecordingArtwork(result.row,bytes,&actual,{},&maxAge,"poster",true,exact);
                    result.artworkDenied=status.http==401||status.http==403;
                    if(result.artworkDenied)cache->eraseFor(epoch,key);
                    if(status.ok&&!cancel->load()&&cache->current(epoch)){
                        result.image.poster=suiteosd::LoadArtworkBytes(bytes,pw,ph);
                        if(!scope.empty()&&maxAge>0&&!actual.empty()&&result.image.poster.valid())
                            cache->putFor(epoch,key,{actual,result.image.poster,began+std::chrono::seconds(maxAge)});
                    }
                }
                if(result.artworkDenied&&!reuse){
                    result.row={};result.image={};result.image.metadata.title=item.baseName;
                    result.image.metadata.overview=item.description;
                }
                return result;
            },cancel));
        }
        static const RecordingMeta empty;
        return cached==recordingMeta.end()?empty:cached->second;
    }
    bool finishRecordingCard(){
        bool changed=false;
        for(auto it=cardJobs.begin();it!=cardJobs.end();){
            if(it->second.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
            auto job=std::move(it->second);it=cardJobs.erase(it);changed=true;
            try{
                auto result=job.get();if(result.generation!=detailGeneration||!nativeHome.privateArtwork.current(result.cardCacheEpoch))continue;
                if(result.artworkOnly){
                    auto old=recordingMeta.find(result.fileName);
                    if(old==recordingMeta.end()||old->second.verifiedRow.id!=result.row.id||
                       old->second.verifiedRow.backendId!=result.row.backendId)continue;
                    if(result.artworkDenied){
                        detailRows.erase(result.fileName);
                        RecordingMeta native;native.artworkAttempted=true;
                        retainRecordingMeta(result.fileName,std::move(native));
                    }else{
                        auto meta=std::move(old->second);meta.artwork=std::move(result.image.poster);
                        meta.artworkAttempted=true;retainRecordingMeta(result.fileName,std::move(meta));
                    }
                }else{
                    if(!result.row.id.empty())detailRows[result.fileName]=result.row;
                    auto meta=cardMetadata(result.image.metadata);meta.artwork=std::move(result.image.poster);
                    meta.artworkAttempted=true;retainRecordingMeta(result.fileName,std::move(meta));
                }
                changed=true;
            }catch(const std::exception &){esyslog("suiteosd: canonical recording card read failed");}
        }
        return changed;
    }

    const Recording *findRecording(const std::string &fileName) const
    {
        for (const Recording &item : data.recordings)
            if (item.fileName == fileName)
                return &item;
        return nullptr;
    }

    void cancelGenreRead()
    {
        genreCancel->store(true);
        nativeHome.retireDetail(std::move(genreJob));
        genreCancel=std::make_shared<std::atomic<bool>>(false);
        genreAttempted=false;
    }

    void ensureGenreRead()
    {
        if(recordingBrowser.view!=suiteosd::RecordingBrowser::View::Genres){
            if(genreJob.valid())cancelGenreRead();
            genreAttempted=false;genreNotice.clear();return;
        }
        const auto key=recordingBrowser.genre;
        if(genreAttempted&&genreRequested==key)return;
        if(genreJob.valid())cancelGenreRead();
        genreAttempted=true;genreRequested=key;
        genreNotice="Suite-Genres werden geladen …";
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        std::vector<std::string> names;
        if(!key.empty())for(const auto &rec:data.recordings)names.push_back(rec.fileName);
        auto cancel=genreCancel;
        genreJob=suiteosd::dispatchAsync("genre_submit",[key,origin,profile,names=std::move(names),cancel]{
            GenreReadback result;result.key=key;
            suiteosd::CoreAdminClient client(origin);
            suiteosd::DeviceCredential saved;
            if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                result.status={false,0,"Keine Geräteanmeldung"};return result;
            }
            std::set<std::string> seen;
            for(int offset=0;!cancel->load();){
                suiteosd::CoreHomePage page;
                result.status=client.publicHomePage("default",key.empty()?suiteosd::HomeKind::Genres:suiteosd::HomeKind::Genre,
                    key,30,offset,0,page);
                if(!result.status.ok)return result;
                const auto before=seen.size();
                for(const auto &card:page.cards){
                    if(cancel->load())return result;
                    if(!seen.insert(card.key).second)continue;
                    suiteosd::BrowserEntry entry;
                    entry.title=card.title;
                    if(key.empty()){
                        entry.kind=suiteosd::BrowserEntry::Kind::Genre;entry.path=card.key;
                        entry.count=static_cast<int>(std::min<std::int64_t>(card.count,2147483647));
                    }else{
                        suiteosd::CoreSearchEvent detail;
                        const auto status=client.resolveHomeRecording(card.recording,names,detail,entry.fileName);
                        if(status.http==404){++result.unmatched;continue;}
                        if(!status.ok){result.status=status;return result;}
                        if(entry.fileName.empty()){++result.unmatched;continue;}
                        if(!result.rows.emplace(entry.fileName,card.recording).second)continue;
                        if(!detail.recordingMetadata.title.empty())entry.title=detail.recordingMetadata.title;
                        if(result.cardMetadata.size()<48){
                            auto meta=cardMetadata(detail.recordingMetadata);
                            meta.verifiedRow=card.recording;meta.posterArtworkId=detail.posterArtworkId;
                            result.cardMetadata.emplace(entry.fileName,std::move(meta));
                        }
                    }
                    result.entries.push_back(std::move(entry));
                }
                if(!page.hasMore)break;
                if(seen.size()==before||page.nextOffset<=offset||page.nextOffset>1000000){
                    result.status={false,0,"Ungültige Genre-Seitenfolge"};return result;
                }
                offset=page.nextOffset;
            }
            return result;
        },cancel);
    }

    bool finishGenreRead()
    {
        if(!genreJob.valid()||genreJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready||
            browserDetails||browserDeleteConfirm)return false;
        try{
            auto result=genreJob.get();
            if(!recordingsActive||recordingBrowser.view!=suiteosd::RecordingBrowser::View::Genres||
                result.key!=recordingBrowser.genre)return false;
            std::string selected;
            if(const auto *entry=recordingBrowser.Selected())
                selected=entry->kind==suiteosd::BrowserEntry::Kind::Genre?entry->path:entry->fileName;
            if(result.status.ok){
                if(result.key.empty()){
                    recordingBrowser.genreFacets=std::move(result.entries);
                    if(!recordingBrowser.genreFacets.empty())suiteosd::homeTrace("genre_facets_published");
                }else{
                    if(!result.entries.empty())suiteosd::homeTrace("genre_members_published");
                    if(result.unmatched)suiteosd::homeTrace("genre_unmatched");
                    recordingBrowser.genreMemberKey=result.key;
                    recordingBrowser.genreMembers=std::move(result.entries);
                    for(auto &row:result.rows)detailRows[row.first]=std::move(row.second);
                    for(auto &entry:result.cardMetadata)
                        if(recordingMeta.find(entry.first)==recordingMeta.end())
                            retainRecordingMeta(entry.first,std::move(entry.second));
                }
                genreNotice=result.unmatched?std::to_string(result.unmatched)+" Aufnahmen ohne exakten lokalen Identitätsnachweis":"";
            }else{
                if(result.status.http==401||result.status.http==403){
                    recordingBrowser.genreFacets.clear();recordingBrowser.genreMembers.clear();
                }
                genreNotice="Suite-Genres nicht verfügbar: "+result.status.message;
                suiteosd::homeTrace("genre_read_failed");
            }
            recordingBrowser.Refresh();
            if(!selected.empty())for(int i=0;i<int(recordingBrowser.entries.size());++i){
                const auto &entry=recordingBrowser.entries[i];
                if((entry.kind==suiteosd::BrowserEntry::Kind::Genre?entry.path:entry.fileName)==selected){
                    recordingBrowser.selected=i;recordingBrowser.KeepVisible();break;
                }
            }
        }catch(const std::exception &){
            genreNotice="Suite-Genres konnten nicht geladen werden";
        }
        return true;
    }

    void refreshBrowser()
    {
        recordingBrowser.source.clear();
        recordingBrowser.source.reserve(data.recordings.size());
        for (const Recording &item : data.recordings) {
            suiteosd::BrowserRecording row;
            row.fileName = item.fileName;
            row.name = item.title;
            row.title = item.baseName;
            row.start = item.start;
            recordingBrowser.source.push_back(std::move(row));
        }
        recordingBrowser.Refresh();
        ensureGenreRead();
    }

    void startLivePreview(bool home)
    {
        if (!gLivePreviewEnabled) { restoreLivePreview(); return; }
        cDevice *device = cDevice::PrimaryDevice();
        if (scaledDevice && scaledDevice==device && scaledForHome==home &&
            (!home||scaledHomeSidebar==nav.SidebarState())&&
            !(device->Replaying()&&!device->Transferring())) return;
        // Live DVB transfer mode has an attached player too. Only exclude
        // real recording replay, not the transfer player used for live TV.
        if (!device || (device->Replaying() && !device->Transferring())) {
            restoreLivePreview();
            return;
        }
        const int left = osdOriginX;
        const int top = osdOriginY;
        // Reuse the exact rectangle verified by the user in recordings.
        // 4:2:0 output providers may round odd screen coordinates down.
        // Align inward before negotiation, so normalization cannot make an
        // otherwise supported video rectangle escape the reserved slot.
        const int x=left+X(home?HL::videoX(nav.ExpandedSidebar(),nav.IconSidebar()):1197), y=top+Y(home?HL::videoY:151);
        const int w=X(home?HL::videoW:338), h=Y(home?HL::videoH:190);
        const auto aligned=suiteosd::AlignPreviewRect(x,y,w,h);
        if(aligned.w<2||aligned.h<2){restoreLivePreview();return;}
        const cRect requested(aligned.x,aligned.y,aligned.w,aligned.h);
        const cRect available = device->CanScaleVideo(requested);
        if (available.IsEmpty() ||
            available.X() < requested.X() || available.Y() < requested.Y() ||
            available.X() + available.Width() > requested.X() + requested.Width() ||
            available.Y() + available.Height() > requested.Y() + requested.Height()){
            restoreLivePreview();
            return; // never cover surrounding controls with the video plane
        }
        // A valid new slot on the same device replaces the old rectangle
        // directly. Do not request fullscreen between two preview rectangles:
        // the output provider may rebuild its video graph / display resources.
        if(suiteosd::RestoreBeforePreview(scaledDevice,device))restoreLivePreview();
        scaledDevice = device;
        scaledForHome = home;
        scaledHomeSidebar=home?nav.SidebarState():0;
        // The device uses screen coordinates, the OSD draws locally.
        scaledRect = cRect(available.X() - left, available.Y() - top,
                           available.Width(), available.Height());
        const auto scaleStart=std::chrono::steady_clock::now();
        suiteosd::SlowScope slow("SERVICE","video_scale");
        suiteosd::homeTrace("video_scale_begin");device->ScaleVideo(available);suiteosd::homeTrace("video_scale_end");
        isyslog("suiteosd: HOME_PERF_VIDEO scale_us=%lld",(long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-scaleStart).count());
    }

    void restoreLivePreview()
    {
        if (!scaledDevice) return;
        {suiteosd::SlowScope slow("SERVICE","video_restore");scaledDevice->ScaleVideo(cRect::Null);}
        scaledDevice = nullptr;
        scaledRect = cRect::Null;
    }

    void openRecordingBrowser()
    {
        photosActive = false;
        photoThumbnails.clear();

        settingsActive = false;
        if (timelineActive) timelineActive = false;
        cancelGenreRead();
        recordingBrowser.genreFacets.clear();recordingBrowser.genreMembers.clear();recordingBrowser.genreMemberKey.clear();
        recordingBrowser.ChangeView(suiteosd::RecordingBrowser::View::Folders);
        recordingBrowser.tabsFocused = true;
        browserDetails = browserDeleteConfirm = false;
        browserNotice.clear();
        // Reuse the native snapshot already prepared by the plugin owner.
        // Its next revision is consumed in ProcessKey; opening the browser
        // must never synchronously scan the full VDR recording/EPG lists.
        refreshHomeSnapshot(false,true);
        refreshBrowser();
        recordingsActive = true;
    }

    void closeRecordingBrowser()
    {
        restoreLivePreview();
        recordingsActive = false;
        cancelGenreRead();
        recordingBrowser.genreFacets.clear();recordingBrowser.genreMembers.clear();recordingBrowser.genreMemberKey.clear();
        genreNotice.clear();
        browserDetails = browserDeleteConfirm = false;
        browserNotice.clear();
        nav.sideFocused = false;
        nav.section = 0;
    }

    std::string homeRecordingTitle(const Recording &rec,const std::string &fallback) const
    {
        auto it=recordingMeta.find(rec.fileName);
        return it==recordingMeta.end()||it->second.title.empty()?fallback:it->second.title;
    }
    std::string homeRecordingEpisode(const Recording &rec) const
    {
        auto it=recordingMeta.find(rec.fileName);if(it==recordingMeta.end())return {};
        suiteosd::DetailMetadata d;d.title=it->second.title;d.episode=it->second.episode;
        d.season=it->second.season;d.episodeNumber=it->second.episodeNumber;
        return suiteosd::RecordingEpisodeLabel(d);
    }
    const suiteosd::Artwork &recordingPoster(const Recording &rec,int=184,int=240)
    {
        return metaFor(rec).artwork;
    }
    void drawRecordings(int y,bool allowRead)
    {
        cinematicHeading(y,"Neu aufgenommen");
        if(traceRailDrawing)traceRailDrawing->state=data.recordings.empty()?(nativeHome.snapshot()?2:0):1;
        const int first=nav.firstCard[suiteosd::Navigation::kNew];
        for(int col=0;col<HL::visibleColumns(nav.ExpandedSidebar()) && first+col<int(data.recordings.size());++col){
            const auto &item=data.recordings[first+col];
            const int x=homeCardX(col),top=y+HL::titleHeight;
            const auto &poster=metaFor(item,allowRead).artwork;
            portraitCard(x,top,!nav.sideFocused&&nav.section==suiteosd::Navigation::kNew&&
                         nav.card[suiteosd::Navigation::kNew]==first+col,&poster);
            portraitTitle(x,top,homeRecordingTitle(item,item.baseName),{},homeRecordingEpisode(item));
            if(traceRailDrawing)traceRailDrawing->record(true,poster.valid());
        }
    }

    const RecordingDetailImage &detailImageFor(const Recording &rec)
    {
        auto found=recordingDetailImages.find(rec.fileName);
        if(found!=recordingDetailImages.end())return found->second;
        if(recordingDetailImages.size()>=3)recordingDetailImages.clear();
        RecordingDetailImage initial;initial.metadata.title=rec.baseName;
        initial.metadata.overview=rec.description;
        initial.metadata.loading=true;initial.status=suiteosd::MetadataStatus(initial.metadata);
        // The native recording is authoritative for playback only. Metadata
        // must come from the exact same Suite identity as in the Web frontend.
        if(!detailJob.valid()){
            suiteosd::CoreSearchRecording known;
            if(auto it=detailRows.find(rec.fileName);it!=detailRows.end())known=it->second;
            const std::string origin=gCoreUrl,profile=deviceProfilePath();

            const auto generation=detailGeneration;
            auto cancel=detailCancel;
            detailJob=suiteosd::dispatchAsync("detail_submit",[rec,known,origin,profile,generation,cancel]{
                return readCanonicalRecording(rec,known,origin,profile,0,0,0,0,false,generation,cancel);
            },cancel);
        }else{
            // Do not cache a placeholder for a second selection until its
            // own request has actually been launched.
            static const RecordingDetailImage loading=[]{
                RecordingDetailImage image;image.metadata.loading=true;image.status=suiteosd::MetadataStatus(image.metadata);return image;
            }();
            return loading;
        }
        return recordingDetailImages.emplace(rec.fileName,std::move(initial)).first->second;
    }
    bool finishRecordingDetail(){
        if(!detailJob.valid()||detailJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=detailJob.get();
            if(result.generation!=detailGeneration)return true;
            detailCastCache.clear();++detailCastSerial;detailPortraitDenied=false;
            if(!result.row.id.empty())detailRows[result.fileName]=result.row;
            if(result.image.canonical){
                if(!result.row.id.empty()&&recordingMeta.find(result.fileName)==recordingMeta.end()){
                    auto meta=cardMetadata(result.image.metadata);
                    meta.verifiedRow=result.row;meta.posterArtworkId=result.image.posterArtworkId;
                    retainRecordingMeta(result.fileName,std::move(meta));
                }
                suiteosd::homeTrace("recording_detail_canonical");
                if(result.image.poster.valid()&&result.image.fanart.valid())suiteosd::homeTrace("recording_detail_artwork_ready");
            }else suiteosd::homeTrace("recording_detail_native");
            recordingDetailImages[result.fileName]=std::move(result.image);
        }catch(const std::exception &){
            // Only the in-flight selection can have a loading placeholder.
            // Keep its native title/overview and settle it until the existing
            // revision invalidation. Do not retry on every OSD redraw or
            // discard successfully resolved details for other selections.
            for(auto &entry:recordingDetailImages){
                auto &image=entry.second;
                if(image.metadata.loading&&!image.canonical){
                    image.metadata.loading=false;
                    image.status="VDR-Aufnahmedaten · Suite-Metadaten nicht verfügbar";
                }
            }
            esyslog("suiteosd: canonical recording detail read failed");
        }
        return true;
    }


    void requestRecordingArtwork(const Recording &rec){
        if(detailArtworkJob.valid())return;
        auto found=recordingDetailImages.find(rec.fileName);
        if(found==recordingDetailImages.end()||!found->second.canonical||found->second.artworkAttempted)return;
        auto row=detailRows.find(rec.fileName);
        if(row==detailRows.end()||row->second.id.empty())return;
        auto &image=found->second;
        image.artworkAttempted=true;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const auto generation=detailGeneration;
        const auto cancel=detailCancel;
        const int pw=std::min(1024,X(262)),ph=std::min(1024,Y(402));
        const int fw=std::min(1024,X(1050)),fh=std::min(1024,Y(500));
        detailArtworkJob=suiteosd::dispatchAsync("detail_artwork_submit",
            [rec,row=row->second,origin,profile,generation,cancel,pw,ph,fw,fh,
             posterId=image.posterArtworkId,fanartId=image.fanartArtworkId]{
                RecordingDetailReadback result;result.fileName=rec.fileName;result.row=row;result.generation=generation;
                auto &pixels=result.image;
                pixels.posterArtworkId=posterId;pixels.fanartArtworkId=fanartId;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(cancel->load())return result;
                if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)||
                   readCanonicalImages(client,row,pixels,pw,ph,fw,fh,false,cancel)){
                    pixels={};pixels.metadata.title=rec.baseName;pixels.metadata.overview=rec.description;
                    pixels.status="VDR-Aufnahmedaten · Suite-Metadaten nicht verfügbar";
                }else pixels.canonical=true;
                return result;
            },cancel);
    }
    bool finishRecordingArtwork(){
        if(!detailArtworkJob.valid()||detailArtworkJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=detailArtworkJob.get();
            if(result.generation!=detailGeneration)return true;
            auto found=recordingDetailImages.find(result.fileName);
            auto row=detailRows.find(result.fileName);
            if(found==recordingDetailImages.end()||row==detailRows.end()||
               row->second.id!=result.row.id||row->second.backendId!=result.row.backendId||
               !found->second.canonical)return true;
            if(!result.image.canonical){
                found->second=std::move(result.image);
                detailRows.erase(row);detailCastCache.clear();++detailCastSerial;detailPortraitDenied=true;
            }else{
                found->second.poster=std::move(result.image.poster);
                found->second.fanart=std::move(result.image.fanart);
                found->second.artworkComplete=true;
                if(found->second.poster.valid()&&found->second.fanart.valid())
                    suiteosd::homeTrace("recording_detail_artwork_ready");
            }
        }catch(const std::exception &){
            // There is only one artwork job in flight. Its exceptional
            // completion must also resolve the placeholder, not retry forever.
            for(auto &entry:recordingDetailImages)
                if(entry.second.artworkAttempted&&!entry.second.artworkComplete)
                    entry.second.artworkComplete=true;
            esyslog("suiteosd: recording detail artwork read failed");
        }
        return true;
    }

    bool finishRecordingPortrait(){
        if(!portraitJob.valid()||portraitJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=portraitJob.get();
            if(result.serial==detailCastSerial){
                if(result.denied){detailPortraitDenied=true;detailCastCache.clear();}
                else detailCastCache[result.key]=std::move(result.image);
                if(!result.denied&&detailCastCache[result.key].valid())suiteosd::homeTrace("recording_portrait_ready");
            }
        }catch(const std::exception &){detailPortraitDenied=true;}
        return true;
    }
    void requestRecordingPortrait(const Recording &rec,const RecordingDetailImage &image){
        if(detailCastFile!=rec.fileName){
            detailCastFile=rec.fileName;detailCastCache.clear();++detailCastSerial;detailPortraitDenied=false;
        }
        if(!image.canonical||portraitJob.valid()||detailPortraitDenied)return;
        const auto row=detailRows.find(rec.fileName);
        if(row==detailRows.end()||row->second.id.empty())return;
        const auto &people=image.metadata.people;
        std::set<std::string> visible;
        for(int i=detailCastNav.first;i<int(people.size())&&i<detailCastNav.first+suiteosd::CreditNavigation::visible;++i)
            if(!people[i].portraitArtworkId.empty())visible.insert("api:"+people[i].portraitArtworkId);
        for(int i=detailCastNav.first;i<int(people.size())&&i<detailCastNav.first+suiteosd::CreditNavigation::visible;++i){
            const auto id=people[i].portraitArtworkId,key="api:"+id;
            if(id.empty()||detailCastCache.count(key))continue;
            if(detailCastCache.size()>=24){
                for(auto it=detailCastCache.begin();it!=detailCastCache.end();++it)
                    if(!visible.count(it->first)){detailCastCache.erase(it);break;}
            }
            const auto serial=detailCastSerial;
            const std::string origin=gCoreUrl,profile=deviceProfilePath();
            const auto cancel=detailCancel;
            const int w=std::min(1024,X(88)),h=std::min(1024,Y(126));
            portraitJob=suiteosd::dispatchAsync("portrait_submit",[serial,key,id,recording=row->second,origin,profile,cancel,w,h]{
                return readRecordingPortrait(serial,key,id,recording,origin,profile,cancel,w,h);
            },cancel);
            break;
        }
    }

    void drawRecordingDetailPage(const Recording &rec)
    {

        const auto &image = detailImageFor(rec);
        const auto &detail = image.metadata;
        if(!detail.loading)detailCastNav.Reconcile(int(detail.people.size()));
        requestRecordingArtwork(rec);
        requestRecordingPortrait(rec,image);
        fill(0,0,1600,900,kBackground);
        fill(0,0,1599,78,kSurface);
        print(35,22,"VDR Suite",fontLarge,kText,226);
        print(284,24,image.status.empty()?"AUFNAHMEN / DETAILS":image.status,fontBody,kMuted,1100);
        print(1440,23,formatTime(time(nullptr)),fontLarge);
        suiteosd::DrawRecordingHero(osd,width,height,fontTitle,fontBody,fontSmall,
            detail,rec.baseName,recordingDate(rec.start),
            detail.overview.empty()?rec.description:detail.overview,
            image.fanart,image.poster,detailScroll,&detailCastNav,detailCastCache,
            true,detail.loading||(image.canonical&&!image.artworkComplete));
        fill(18,822,1580,892,kSurface);
        print(52,838,detailCastNav.active ?
              "OK: Person suchen · Links/Rechts: Auswahl" : "OK / Rot: Wiedergabe · Gelb: Verwalten",
              fontBody,kFocus,810);
        print(900,838,detailCastNav.active ? "Hoch / Zurück: Details" :
              "Blau: Personen · 0: Genre · 1: Meta · 2: Staffel · 3: Bilder",fontSmall,kText,640);
    }

    void startGenreEditRead()
    {
        if(genreEditJob.valid()||!genreEditReadPending)return;
        genreEditReadPending=false;
        const auto rec=genreEditRecording;
        suiteosd::CoreSearchRecording known;
        if(auto it=detailRows.find(rec.fileName);it!=detailRows.end())known=it->second;
        const auto generation=genreEditGeneration;
        const auto origin=genreEditOrigin,profile=genreEditProfile;
        const auto cancel=detailCancel;
        try{
            genreEditJob=suiteosd::dispatchAsync("genre_edit_read",[rec,known,generation,origin,profile,cancel]{
                GenreEditResult result;result.generation=generation;
                const auto resolved=readCanonicalRecording(rec,known,origin,profile,0,0,0,0,false,generation,cancel);
                if(!resolved.image.canonical||resolved.row.id.empty()){
                    result.status={false,0,"Keine exakte Suite-Aufnahmezuordnung verfügbar"};
                    return result;
                }
                result.row=resolved.row;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                    result.status={false,0,"Suite-Geräteanmeldung nicht verfügbar"};return result;
                }
                result.status=client.publicRecordingGenre(result.row,result.state);
                result.readback=result.status.ok;
                return result;
            },cancel);
        }catch(const std::exception &){genreEditNotice="Genre-Abfrage konnte nicht gestartet werden";}
    }

    void openGenreEditor(const Recording &rec)
    {
        ++genreEditGeneration;genreEditActive=true;genreEditReadPending=true;
        genreEditRecording=rec;genreEditRow={};genreEditState={};genreEditSelected=0;
        genreEditOrigin=gCoreUrl;genreEditProfile=deviceProfilePath();genreEditNeedsRead=false;
        genreEditNotice="Genres werden geladen …";startGenreEditRead();
    }

    void saveGenreEditor()
    {
        if(genreEditJob.valid())return;
        if(genreEditNeedsRead){
            genreEditReadPending=true;genreEditNotice="Aktueller Stand wird gelesen …";startGenreEditRead();return;
        }
        if(genreEditRow.id.empty()||genreEditState.recordingId.empty())return;
        const std::string genre=genreEditSelected>0?genreEditState.genres[genreEditSelected-1].id:"";
        if(genre==genreEditState.selectedGenreId){genreEditNotice="Genre bereits gespeichert";return;}
        const auto row=genreEditRow;
        const auto generation=genreEditGeneration;
        const auto origin=genreEditOrigin,profile=genreEditProfile;
        genreEditNotice="Genre wird gespeichert …";
        try{
            // A submitted write is not canceled or repeated when leaving the view.
            genreEditJob=suiteosd::dispatchAsync("genre_edit_save",[row,genre,generation,origin,profile]{
                GenreEditResult result;result.generation=generation;result.write=true;result.row=row;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                    result.status={false,0,"Suite-Geräteanmeldung nicht verfügbar"};return result;
                }
                result.status=client.setPublicRecordingGenre(row,genre,result.state);
                result.readback=result.status.ok;
                // Uncertain POST outcome: one authoritative read, never another POST.
                if(!result.status.ok&&(result.status.http==0||result.status.http>=500||
                        (result.status.http>=200&&result.status.http<300))){
                    const auto checked=client.publicRecordingGenre(row,result.state);
                    result.readback=checked.ok;result.uncertain=!checked.ok;
                    if(checked.ok&&result.state.selectedGenreId==genre)
                        result.status={true,checked.http,"Genre per Readback bestätigt"};
                }
                return result;
            });
        }catch(const std::exception &){genreEditNotice="Genre-Schreibauftrag konnte nicht gestartet werden";}
    }

    bool finishGenreEditor()
    {
        if(!genreEditJob.valid()||genreEditJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=genreEditJob.get();
            if(result.write&&(result.status.ok||result.readback)){
                ++detailGeneration;recordingDetailImages.clear();detailCastCache.clear();
                ++detailCastSerial;detailPortraitDenied=false;recordingMeta.clear();cancelGenreRead();
            }
            if(genreEditActive&&result.generation==genreEditGeneration){
                if(result.readback){
                    genreEditRow=std::move(result.row);genreEditState=std::move(result.state);
                    genreEditNeedsRead=false;genreEditSelected=0;
                    for(size_t i=0;i<genreEditState.genres.size();++i)
                        if(genreEditState.genres[i].id==genreEditState.selectedGenreId)
                            genreEditSelected=int(i)+1;
                }else if(result.status.http==401){
                    genreEditState={};genreEditNeedsRead=true;
                }else if(result.uncertain){
                    // Keep the last readable list; obtain authoritative state
                    // before a further mutation. No automatic POST retry.
                    genreEditNeedsRead=true;
                }
                genreEditNotice=result.status.ok?(result.write?"Genre gespeichert – Readback bestätigt":
                    "Genre auswählen · OK: Speichern"):(result.status.http>0?
                    "HTTP "+std::to_string(result.status.http)+" · "+result.status.message:result.status.message);
                if(genreEditNeedsRead)
                    genreEditNotice+=" · Blau: Aktuellen Stand lesen";
            }
        }catch(const std::exception &){
            if(genreEditActive&&!genreEditReadPending){genreEditNeedsRead=true;genreEditNotice="Genre-Auftrag nicht bestätigt · Blau: Neu lesen";}
        }
        startGenreEditRead();
        return true;
    }

    void drawGenreEditor()
    {
        fill(0,0,1600,900,kBackground);fill(0,0,1599,78,kSurface);
        print(35,22,"VDR Suite",fontLarge,kText,226);
        print(284,24,"AUFNAHMEN / GENRE",fontBody,kMuted,1100);
        print(90,115,genreEditRecording.baseName,fontTitle,kText,1420);
        print(90,190,"Manuelles Genre ergänzt die automatisch erkannten Genres",fontBody,kMuted,1420);
        if(!genreEditState.recordingId.empty()){
            const int count=int(genreEditState.genres.size())+1;
            const int first=std::clamp(genreEditSelected-genreEditVisible+1,0,std::max(0,count-genreEditVisible));
            for(int i=first;i<count&&i<first+genreEditVisible;++i){
                const int y=245+(i-first)*65;
                const auto label=i==0?std::string("Kein manuelles Genre"):genreEditState.genres[i-1].name;
                const auto id=i==0?std::string{}:genreEditState.genres[i-1].id;
                panel(90,y,1420,58,i==genreEditSelected,kCardAlt);
                print(112,y+14,label,fontBody,kText,1100);
                if(id==genreEditState.selectedGenreId)print(1250,y+14,genreEditNeedsRead?"Letzter Stand":"Gespeichert",fontSmall,kFocus,240);
            }
        }
        print(90,789,genreEditNotice,fontSmall,kFocus,1420);
        print(90,843,genreEditNeedsRead?"Blau / OK: Stand lesen · Zurück: Aufnahmedetails":
              "Pfeile: Auswahl · OK: Speichern · Blau: Neu lesen · Zurück",fontBody,kText,1420);
    }

    eOSState genreEditorKey(eKeys key)
    {
        const auto base=static_cast<eKeys>(key&~k_Repeat);
        if(base==kBack||base==kInfo){
            genreEditActive=false;genreEditReadPending=false;++genreEditGeneration;
        }else if(!genreEditJob.valid()&&(base==kBlue||(base==kOk&&genreEditNeedsRead))&&!(key&k_Repeat)){
            genreEditReadPending=true;genreEditNotice="Genres werden geladen …";startGenreEditRead();
        }else if(!genreEditState.recordingId.empty()&&!genreEditJob.valid()){
            const int count=int(genreEditState.genres.size())+1;
            if(base==kUp||base==kDown||base==kLeft||base==kRight){
                const int delta=base==kUp?-1:base==kDown?1:base==kLeft?-genreEditVisible:genreEditVisible;
                genreEditSelected=std::clamp(genreEditSelected+delta,0,count-1);
            }else if(base==kOk&&!(key&k_Repeat))saveGenreEditor();
        }
        draw();return osContinue;
    }

    void startMetadataEdit(MetadataEditOp operation)
    {
        if(metadataEditJob.valid())return;
        if(operation==MetadataEditOp::Read)metadataEditReadPending=false;
        const auto generation=metadataEditGeneration;
        const auto origin=metadataEditOrigin,profile=metadataEditProfile;
        const auto rec=metadataEditRecording;
        auto row=metadataEditRow;
        if(operation==MetadataEditOp::Read&&row.id.empty())
            if(auto it=detailRows.find(rec.fileName);it!=detailRows.end())row=it->second;
        const auto query=metadataEditKeyboard.query;
        const std::string kind=metadataEditSeries?"series":"movie";
        const auto series=metadataEditFrame.series,season=metadataEditFrame.season;
        const auto choice=metadataEditChoice;
        const int revision=metadataEditState.revision;
        const bool write=operation==MetadataEditOp::Assign||operation==MetadataEditOp::Withdraw;
        const auto cancel=write?std::shared_ptr<std::atomic<bool>>{}:detailCancel;
        metadataEditNotice=write?"Metadaten werden gespeichert …":
            operation==MetadataEditOp::Read?"Aktuelle Zuordnung wird gelesen …":"Kandidaten werden geladen …";
        try{
            metadataEditJob=suiteosd::dispatchAsync("metadata_edit",
                [operation,generation,origin,profile,rec,row,query,kind,series,season,choice,revision,write,cancel]{
                    MetadataEditResult result;result.operation=operation;result.generation=generation;
                    result.row=row;
                    if(operation==MetadataEditOp::Read){
                        const auto resolved=readCanonicalRecording(rec,row,origin,profile,0,0,0,0,false,generation,cancel);
                        if(!resolved.image.canonical||resolved.row.id.empty()){
                            result.status={false,0,"Keine exakte Suite-Aufnahmezuordnung verfügbar"};return result;
                        }
                        result.row=resolved.row;
                    }
                    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                    if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                        result.status={false,0,"Suite-Geräteanmeldung nicht verfügbar"};return result;
                    }
                    if(operation==MetadataEditOp::Read){
                        result.status=client.publicManualMetadata(result.row,result.state);
                        result.readback=result.status.ok;
                    }else if(operation==MetadataEditOp::Search){
                        result.status=client.publicMetadataCandidates(row.backendId,query,kind,result.page);
                    }else if(operation==MetadataEditOp::Seasons||operation==MetadataEditOp::Episodes){
                        result.status=client.publicMetadataSeriesLevel(row.backendId,series,
                            operation==MetadataEditOp::Episodes?&season:nullptr,result.page);
                    }else if(write){
                        result.status=operation==MetadataEditOp::Assign?
                            client.assignPublicMetadata(row,choice,choice.kind=="episode"?series.title:
                                choice.kind=="series"?choice.title:std::string{},revision):
                            client.withdrawPublicMetadata(row,revision);
                        // One authoritative read; never retry the mutation automatically.
                        const auto checked=client.publicManualMetadata(row,result.state);
                        result.readback=checked.ok;
                        if(checked.ok){
                            const auto &actual=result.state.candidate;
                            const bool matches=operation==MetadataEditOp::Withdraw?!result.state.found:
                                result.state.found&&result.state.revision>revision&&
                                actual.providerId==choice.providerId&&actual.externalNamespace==choice.externalNamespace&&
                                actual.externalId==choice.externalId&&actual.kind==choice.kind&&
                                actual.season==choice.season&&actual.episode==choice.episode;
                            if(matches&&result.status.ok)result.status={true,checked.http,"Zuordnung im Core bestätigt"};
                            else if(result.status.ok)result.status={false,checked.http,"Gespeicherte Zuordnung stimmt nicht mit der Auswahl überein"};
                        }else if(result.status.ok)result.status={false,checked.http,"Schreibvorgang erfolgt, aktueller Stand nicht bestätigt"};
                    }
                    return result;
                },cancel);
        }catch(const std::exception &){
            metadataEditNotice="Metadatenauftrag konnte nicht gestartet werden";
        }
    }

    void openMetadataEditor(const Recording &rec)
    {
        ++metadataEditGeneration;metadataEditActive=true;metadataEditReadPending=true;metadataEditKnown=false;
        metadataEditRecording=rec;metadataEditRow={};metadataEditState={};metadataEditFrame={};
        metadataEditChoice={};metadataEditHistory.clear();metadataEditKeyboard={};
        metadataEditKeyboard.query=rec.baseName;metadataEditSeries=false;
        metadataEditOrigin=gCoreUrl;metadataEditProfile=deviceProfilePath();
        metadataEditNotice="Aktuelle Zuordnung wird gelesen …";
        startMetadataEdit(MetadataEditOp::Read);
    }

    bool finishMetadataEditor()
    {
        if(!metadataEditJob.valid()||metadataEditJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=metadataEditJob.get();
            const bool write=result.operation==MetadataEditOp::Assign||result.operation==MetadataEditOp::Withdraw;
            if(write){
                ++detailGeneration;recordingDetailImages.clear();detailCastCache.clear();
                ++detailCastSerial;detailPortraitDenied=false;recordingMeta.clear();cancelGenreRead();
            }
            if(metadataEditActive&&result.generation==metadataEditGeneration){
                if(result.readback){
                    metadataEditRow=std::move(result.row);metadataEditState=std::move(result.state);
                    metadataEditKnown=true;
                }else if(write||result.operation==MetadataEditOp::Read){
                    metadataEditKnown=false;
                    if(result.status.http==401||result.status.http==403)metadataEditState={};
                }
                if(result.status.ok&&!write&&result.operation!=MetadataEditOp::Read){
                    metadataEditHistory.push_back(metadataEditFrame);
                    metadataEditFrame.page=result.operation==MetadataEditOp::Search?MetadataEditPage::Candidates:
                        result.operation==MetadataEditOp::Seasons?MetadataEditPage::Seasons:MetadataEditPage::Episodes;
                    metadataEditFrame.candidates=std::move(result.page);metadataEditFrame.selected=0;
                    metadataEditNotice=metadataEditFrame.candidates.candidates.empty()?"Keine passenden Treffer":
                        std::to_string(metadataEditFrame.candidates.candidates.size())+" Treffer"+
                        (metadataEditFrame.candidates.truncated?" · weitere Treffer, Suche eingrenzen":"");
                }else if(result.status.ok){
                    metadataEditNotice=write?result.status.message:"Aktuelle Zuordnung gelesen";
                    if(write){metadataEditFrame={};metadataEditHistory.clear();}
                }else{
                    metadataEditNotice=(result.status.http>0?"HTTP "+std::to_string(result.status.http)+" · ":"")+result.status.message;
                    if(write){
                        // Return to the query; choosing a new candidate is a new explicit action.
                        metadataEditFrame={};metadataEditHistory.clear();
                    }
                }
            }
        }catch(const std::exception &){
            if(metadataEditActive&&!metadataEditReadPending){
                metadataEditKnown=false;metadataEditNotice="Metadatenauftrag nicht bestätigt · Blau: Stand lesen";
                metadataEditFrame={};metadataEditHistory.clear();
            }
        }
        if(metadataEditActive&&metadataEditReadPending)startMetadataEdit(MetadataEditOp::Read);
        return true;
    }

    void drawMetadataEditor()
    {
        fill(0,0,1600,900,kBackground);fill(0,0,1599,78,kSurface);
        print(35,22,"VDR Suite",fontLarge,kText,226);
        print(284,24,"AUFNAHMEN / METADATEN",fontBody,kMuted,1100);
        print(90,105,metadataEditRecording.baseName,fontTitle,kText,1420);
        const std::string current=metadataEditState.found?
            "Manuell: "+metadataEditState.candidate.title+" · Revision "+std::to_string(metadataEditState.revision):
            "Keine manuelle Zuordnung";
        print(90,168,metadataEditKnown?current:metadataEditState.found?"Letzter Stand: "+current:
            "Aktuelle Zuordnung noch nicht bestätigt",fontBody,kMuted,1420);
        const auto page=metadataEditFrame.page;
        if(page==MetadataEditPage::Query){
            panel(90,220,1420,63,true,kCard);
            print(110,237,metadataEditKeyboard.query.empty()?"Titel eingeben":metadataEditKeyboard.query,fontBody,kText,1380);
            for(int i=0;i<int(suiteosd::SearchNavigation::Keys().size());++i){
                const int x=90+(i%10)*142,y=303+(i/10)*73;
                panel(x,y,128,64,i==metadataEditKeyboard.key,kCardAlt);
                const auto key=metadataEditKeyboard.KeyLabel(i);
                print(x+43,y+13,key==" "?"␣":key,fontLarge,kText,76);
            }
            print(90,688,metadataEditSeries?"Suchtyp: Serie":"Suchtyp: Film",fontBody,kFocus,600);
            print(720,688,metadataEditKnown&&metadataEditState.found?"1: Zuordnung entfernen":"",fontBody,kMuted,790);
            print(90,744,"Rot: Suchen · Grün: Film/Serie · Gelb: Löschen · OK: Zeichen",fontSmall,kText,1420);
            print(90,843,"Blau: Stand lesen · 2: Groß/Klein · 3: Text leeren · Zurück",fontBody,kText,1420);
        }else if(page==MetadataEditPage::Confirm||page==MetadataEditPage::Withdraw){
            const bool remove=page==MetadataEditPage::Withdraw;
            print(90,246,remove?"Manuelle Zuordnung entfernen?":"Diesen Treffer dauerhaft zuordnen?",fontLarge,kFocus,1420);
            print(90,325,remove?metadataEditState.candidate.title:metadataEditChoice.title,fontTitle,kText,1420);
            if(!remove)print(90,399,metadataEditChoice.releaseDate+
                (metadataEditChoice.kind=="episode"?" · "+metadataEditFrame.series.title+" · S"+
                    std::to_string(metadataEditChoice.season)+" E"+std::to_string(metadataEditChoice.episode):""),
                fontBody,kMuted,1420);
            print(90,843,"OK: Bestätigen · Zurück: Abbrechen",fontBody,kText,1420);
        }else{
            const auto &items=metadataEditFrame.candidates.candidates;
            const int count=int(items.size());
            const int first=std::clamp(metadataEditFrame.selected-metadataEditVisible+1,0,
                std::max(0,count-metadataEditVisible));
            print(90,218,page==MetadataEditPage::Seasons?"Staffeln: "+metadataEditFrame.series.title:
                page==MetadataEditPage::Episodes?"Folgen: "+metadataEditFrame.series.title+" · Staffel "+
                    std::to_string(metadataEditFrame.season.season):"Suchtreffer",fontBody,kFocus,1420);
            for(int i=first;i<count&&i<first+metadataEditVisible;++i){
                const int y=265+(i-first)*75;
                panel(90,y,800,66,i==metadataEditFrame.selected,kCardAlt);
                print(108,y+8,items[i].title,fontBody,kText,765);
                print(108,y+37,items[i].releaseDate+
                    (items[i].kind=="episode"?" · S"+std::to_string(items[i].season)+" E"+std::to_string(items[i].episode):""),
                    fontSmall,kMuted,765);
            }
            if(count>0){
                const auto &selected=items[metadataEditFrame.selected];
                print(930,265,selected.originalTitle,fontBody,kMuted,580);
                const auto lines=suiteosd::HeroLines(selected.overview,fontBody,X(580));
                for(int i=0;i<std::min(12,int(lines.size()));++i)
                    print(930,310+i*32,lines[i],fontBody,kText,580);
            }
            const auto hint=page==MetadataEditPage::Candidates&&metadataEditSeries?
                "OK: Staffeln · Gelb: Serie zuordnen · Zurück":
                page==MetadataEditPage::Seasons?"OK: Folgen · Zurück":"OK: Treffer zuordnen · Zurück";
            print(90,843,hint,fontBody,kText,1420);
        }
        print(90,789,metadataEditNotice,fontSmall,kFocus,1420);
    }

    eOSState metadataEditorKey(eKeys key)
    {
        const auto base=static_cast<eKeys>(key&~k_Repeat);
        const auto page=metadataEditFrame.page;
        if(base==kBack||base==kInfo){
            if(metadataEditJob.valid()||metadataEditHistory.empty()){
                metadataEditActive=false;metadataEditReadPending=false;++metadataEditGeneration;
            }else{
                metadataEditFrame=std::move(metadataEditHistory.back());metadataEditHistory.pop_back();
                metadataEditNotice.clear();
            }
        }else if(!metadataEditJob.valid()){
            if(page==MetadataEditPage::Query){
                if(base==kUp)metadataEditKeyboard.MoveKey(0,-1);
                else if(base==kDown)metadataEditKeyboard.MoveKey(0,1);
                else if(base==kLeft)metadataEditKeyboard.MoveKey(-1,0);
                else if(base==kRight)metadataEditKeyboard.MoveKey(1,0);
                else if(base==kOk)metadataEditKeyboard.Type();
                else if(base==kYellow)metadataEditKeyboard.Erase();
                else if(base==kGreen)metadataEditSeries=!metadataEditSeries;
                else if(base==k2)metadataEditKeyboard.uppercase=!metadataEditKeyboard.uppercase;
                else if(base==k3)metadataEditKeyboard.query.clear();
                else if(base==kBlue&&!(key&k_Repeat))startMetadataEdit(MetadataEditOp::Read);
                else if(base==kRed&&!(key&k_Repeat)){
                    if(metadataEditRow.id.empty()){metadataEditNotice="Blau: Aktuelle Aufnahmezuordnung lesen";}
                    else if(metadataEditKeyboard.query.empty())metadataEditNotice="Bitte Titel eingeben";
                    else startMetadataEdit(MetadataEditOp::Search);
                }else if(base==k1&&metadataEditKnown&&metadataEditState.found&&!(key&k_Repeat)){
                    metadataEditHistory.push_back(metadataEditFrame);metadataEditFrame.page=MetadataEditPage::Withdraw;
                }
            }else if(page==MetadataEditPage::Confirm||page==MetadataEditPage::Withdraw){
                if(base==kOk&&!(key&k_Repeat)){
                    if(!metadataEditKnown){
                        metadataEditFrame={};metadataEditHistory.clear();startMetadataEdit(MetadataEditOp::Read);
                    }else startMetadataEdit(page==MetadataEditPage::Withdraw?MetadataEditOp::Withdraw:MetadataEditOp::Assign);
                }
            }else{
                auto &frame=metadataEditFrame;
                const int count=int(frame.candidates.candidates.size());
                if(base==kUp||base==kDown||base==kLeft||base==kRight){
                    const int delta=base==kUp?-1:base==kDown?1:base==kLeft?-metadataEditVisible:metadataEditVisible;
                    frame.selected=std::clamp(frame.selected+delta,0,std::max(0,count-1));
                }else if(count>0&&!(key&k_Repeat)){
                    const auto candidate=frame.candidates.candidates[frame.selected];
                    if(page==MetadataEditPage::Candidates&&candidate.kind=="series"&&base==kOk){
                        frame.series=candidate;startMetadataEdit(MetadataEditOp::Seasons);
                    }else if(page==MetadataEditPage::Seasons&&base==kOk){
                        frame.season=candidate;startMetadataEdit(MetadataEditOp::Episodes);
                    }else if((base==kOk&&(candidate.kind=="movie"||candidate.kind=="episode"))||
                             (base==kYellow&&candidate.kind=="series")){
                        metadataEditChoice=candidate;
                        metadataEditHistory.push_back(frame);frame.page=MetadataEditPage::Confirm;
                    }
                }
            }
        }
        draw();return osContinue;
    }

    void startHierarchyEdit(bool write,bool clear=false)
    {
        if(hierarchyEditJob.valid())return;
        hierarchyEditPending=false;
        const auto generation=hierarchyEditGeneration;
        const auto origin=hierarchyEditOrigin,profile=hierarchyEditProfile;
        const auto rec=hierarchyEditRecording;
        auto row=hierarchyEditRow;
        if(row.id.empty())if(auto it=detailRows.find(rec.fileName);it!=detailRows.end())row=it->second;
        auto draft=hierarchyEditDraft;
        draft.available=!clear;
        const int revision=hierarchyEditMember.hierarchy.revision;
        const auto cancel=write?std::make_shared<std::atomic<bool>>(false):detailCancel;
        hierarchyEditNotice=write?"Serienzuordnung wird gespeichert …":"Serienzuordnung wird gelesen …";
        try{
            hierarchyEditJob=suiteosd::dispatchAsync("hierarchy_edit",
                [generation,origin,profile,rec,row,draft,revision,write,cancel]{
                    HierarchyEditResult result;result.generation=generation;result.write=write;result.row=row;
                    if(!write){
                        auto resolved=readCanonicalRecording(rec,row,origin,profile,0,0,0,0,false,generation,cancel);
                        if(!resolved.image.canonical||resolved.row.id.empty()){
                            result.status={false,0,"Keine exakte Suite-Aufnahmezuordnung verfügbar"};return result;
                        }
                        result.row=resolved.row;
                    }
                    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                    if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                        result.status={false,0,"Suite-Geräteanmeldung nicht verfügbar"};return result;
                    }
                    if(!write){
                        result.status=client.publicSeriesMember(result.row,result.member,*cancel);
                        result.readback=result.status.ok;
                    }else{
                        suiteosd::CoreSeriesHierarchy confirmed;
                        result.status=client.setPublicSeriesHierarchy(result.row,draft,revision,confirmed);
                        // Existing collection is the authoritative read after a write.
                        const auto checked=client.publicSeriesMember(result.row,result.member,*cancel);
                        result.readback=checked.ok;
                        if(result.status.ok){
                            const auto &actual=result.member.hierarchy;
                            if(!checked.ok||actual.available!=confirmed.available||
                               (actual.available&&actual.revision!=confirmed.revision))
                                result.status={false,checked.http,"Änderung noch nicht in der Serienansicht bestätigt"};
                        }
                    }
                    return result;
                },cancel);
        }catch(const std::exception &){hierarchyEditNotice="Serienauftrag konnte nicht gestartet werden";}
    }

    void openHierarchyEditor(const Recording &rec)
    {
        ++hierarchyEditGeneration;hierarchyEditActive=true;hierarchyEditKnown=false;
        hierarchyEditLabel=false;hierarchyEditPending=true;hierarchyEditField=0;
        hierarchyEditRecording=rec;hierarchyEditRow={};hierarchyEditMember={};hierarchyEditDraft={};
        hierarchyEditOrigin=gCoreUrl;hierarchyEditProfile=deviceProfilePath();
        hierarchyEditNotice="Serienzuordnung wird gelesen …";
        startHierarchyEdit(false);
    }

    bool finishHierarchyEditor()
    {
        if(!hierarchyEditJob.valid()||hierarchyEditJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=hierarchyEditJob.get();
            if(result.write){
                cancelGenreRead();
                for(auto &rail:homeRails)rail.second.stale=true;
            }
            if(hierarchyEditActive&&result.generation==hierarchyEditGeneration){
                hierarchyEditKnown=result.readback;
                if(result.readback){
                    hierarchyEditRow=std::move(result.row);hierarchyEditMember=std::move(result.member);
                    hierarchyEditDraft=hierarchyEditMember.hierarchy;
                    if(!hierarchyEditDraft.available){
                        hierarchyEditDraft.groupType="season";
                        hierarchyEditDraft.season=std::max(1,hierarchyEditMember.nativeSeason);
                        hierarchyEditDraft.episodeStart=hierarchyEditMember.nativeEpisode;
                    }
                }else if(result.status.http==401||result.status.http==403){
                    hierarchyEditMember={};hierarchyEditDraft={};
                }
                hierarchyEditNotice=result.status.ok?(result.write?"Serienzuordnung bestätigt":"Zuordnung bearbeiten"):
                    (result.status.http>0?"HTTP "+std::to_string(result.status.http)+" · ":"")+result.status.message;
            }
        }catch(const std::exception &){hierarchyEditKnown=false;hierarchyEditNotice="Auftrag nicht bestätigt · Blau: Neu lesen";}
        if(hierarchyEditActive&&hierarchyEditPending)startHierarchyEdit(false);
        return true;
    }

    void drawHierarchyEditor()
    {
        fill(0,0,1600,900,kBackground);fill(0,0,1599,78,kSurface);
        print(35,22,"VDR Suite",fontLarge,kText,226);
        print(284,24,"AUFNAHMEN / SERIENZUORDNUNG",fontBody,kMuted,1100);
        print(90,105,hierarchyEditRecording.baseName,fontTitle,kText,1420);
        if(hierarchyEditLabel){
            print(90,200,hierarchyKeyboard.query,fontLarge,kFocus,1420);
            for(int i=0;i<int(suiteosd::SearchNavigation::Keys().size());++i){
                const int x=90+(i%10)*142,y=303+(i/10)*73;
                panel(x,y,128,64,i==hierarchyKeyboard.key,kCardAlt);
                const auto key=hierarchyKeyboard.KeyLabel(i);
                print(x+43,y+13,key==" "?"␣":key,fontLarge,kText,76);
            }
            print(90,843,"OK: Zeichen · Gelb: Löschen · Grün: Groß/Klein · Rot: Übernehmen · Zurück",fontBody,kText,1420);
            return;
        }
        const auto &d=hierarchyEditDraft;
        print(90,177,hierarchyEditKnown?(hierarchyEditMember.hierarchy.available?"Manuelle Zuordnung · Revision "+
            std::to_string(hierarchyEditMember.hierarchy.revision):"Automatische Zuordnung"):"Aktueller Stand nicht bestätigt",fontBody,kMuted,1420);
        const std::string group=d.groupType=="season"?"Staffel":d.groupType=="custom"?"Eigene Gruppe":d.groupLabel;
        const std::array<std::string,6> values{group,std::to_string(d.season),
            std::to_string(d.episodeStart),std::to_string(d.episodeEnd),d.groupLabel,std::to_string(d.sortOrder)};
        const std::array<std::string,6> labels{"Gruppe","Staffelnummer","Folge von","Folge bis (0 = einzeln)","Gruppenname","Sortierung"};
        for(int i=0;i<6;++i){
            const int y=245+i*76;
            panel(90,y,1420,68,i==hierarchyEditField,kCardAlt);
            print(112,y+17,labels[i],fontBody,kText,550);
            print(690,y+17,values[i],fontBody,kFocus,790);
        }
        print(90,740,"Links/Rechts: Wert · OK: Gruppenname ändern · Rot: Speichern",fontBody,kText,1420);
        print(90,789,hierarchyEditNotice,fontSmall,kFocus,1420);
        print(90,843,"Gelb: Automatische Zuordnung · Blau: Neu lesen · Zurück",fontBody,kText,1420);
    }

    eOSState hierarchyEditorKey(eKeys key)
    {
        const auto base=static_cast<eKeys>(key&~k_Repeat);
        if(hierarchyEditLabel){
            if(base==kBack)hierarchyEditLabel=false;
            else if(base==kUp)hierarchyKeyboard.MoveKey(0,-1);
            else if(base==kDown)hierarchyKeyboard.MoveKey(0,1);
            else if(base==kLeft)hierarchyKeyboard.MoveKey(-1,0);
            else if(base==kRight)hierarchyKeyboard.MoveKey(1,0);
            else if(base==kOk)hierarchyKeyboard.Type();
            else if(base==kYellow)hierarchyKeyboard.Erase();
            else if(base==kGreen)hierarchyKeyboard.uppercase=!hierarchyKeyboard.uppercase;
            else if(base==kRed){hierarchyEditDraft.groupLabel=hierarchyKeyboard.query;hierarchyEditLabel=false;}
        }else if(base==kBack||base==kInfo){
            hierarchyEditActive=false;hierarchyEditPending=false;++hierarchyEditGeneration;
        }else if(!hierarchyEditJob.valid()){
            auto &d=hierarchyEditDraft;
            if(base==kBlue&&!(key&k_Repeat))startHierarchyEdit(false);
            else if(base==kUp||base==kDown)hierarchyEditField=std::clamp(hierarchyEditField+(base==kUp?-1:1),0,5);
            else if(hierarchyEditKnown){
                if(base==kLeft||base==kRight){
                    const int delta=base==kLeft?-1:1;
                    if(hierarchyEditField==0){
                        int type=d.groupType=="season"?0:d.groupType=="custom"?3:d.sortOrder<0?1:2;
                        type=(type+delta+4)%4;
                        d.groupType=type==0?"season":type==3?"custom":"special";
                        d.groupLabel=type==1?"Pilot / Miniserie":type==2?"TV-Filme / Specials":"";
                        d.sortOrder=type==1?-100:type==2?1000:type==3?750:0;
                        d.season=type==0?std::max(1,hierarchyEditMember.nativeSeason):0;
                    }else{
                        int *value=hierarchyEditField==1?&d.season:hierarchyEditField==2?&d.episodeStart:
                            hierarchyEditField==3?&d.episodeEnd:hierarchyEditField==5?&d.sortOrder:nullptr;
                        if(value)*value=int(std::clamp<long long>(static_cast<long long>(*value)+delta,
                            hierarchyEditField==5?std::numeric_limits<int>::min():0,std::numeric_limits<int>::max()));
                    }
                }else if(base==kOk&&hierarchyEditField==4){
                    d.groupType="custom";d.season=0;d.sortOrder=750;
                    hierarchyKeyboard={};hierarchyKeyboard.query=d.groupLabel;hierarchyEditLabel=true;
                }else if(base==kRed&&!(key&k_Repeat)){
                    if(d.groupType=="season"){d.groupLabel.clear();d.sortOrder=0;}
                    else d.season=0;
                    startHierarchyEdit(true);
                }else if(base==kYellow&&!(key&k_Repeat)){
                    if(hierarchyEditMember.hierarchy.available)startHierarchyEdit(true,true);
                    else hierarchyEditNotice="Automatische Zuordnung bereits aktiv";
                }
            }
        }
        draw();return osContinue;
    }

    void closeDetailGallery()
    {
        detailGalleryActive=false;detailGalleryCancel->store(true);
        nativeHome.retireDetail(std::move(detailGalleryJob));
        detailGalleryCancel=std::make_shared<std::atomic<bool>>(false);
        detailGalleryItems.clear();detailGalleryImage={};detailGalleryRow={};
        detailGalleryIndex=0;detailGalleryAttempt=-1;
    }

    void requestDetailGalleryImage()
    {
        if(!detailGalleryActive||detailGalleryJob.valid()||detailGalleryRow.id.empty()||
           detailGalleryIndex<0||detailGalleryIndex>=int(detailGalleryItems.size())||
           detailGalleryAttempt==detailGalleryIndex)return;
        detailGalleryAttempt=detailGalleryIndex;
        const int index=detailGalleryIndex;
        const auto id=detailGalleryItems[index].id;
        const auto row=detailGalleryRow;
        const auto origin=detailGalleryOrigin,profile=detailGalleryProfile;
        const auto cancel=detailGalleryCancel;
        const int w=std::min(1024,X(1420)),h=std::min(1024,Y(625));
        detailGalleryNotice="Bild wird geladen …";
        try{
            detailGalleryJob=suiteosd::dispatchAsync("detail_gallery_image",
                [index,id,row,origin,profile,cancel,w,h]{
                    DetailGalleryRead result;result.index=index;
                    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                    if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved)){
                        result.status={false,0,"Suite-Geräteanmeldung nicht verfügbar"};return result;
                    }
                    std::string bytes;
                    result.status=client.publicRecordingArtwork(row,bytes,nullptr,{},nullptr,{},false,id);
                    if(result.status.ok&&!cancel->load()){
                        result.image=suiteosd::LoadArtworkBytes(bytes,w,h);
                        suiteosd::ExpandArtwork(result.image,w,h);
                    }
                    return result;
                },cancel);
        }catch(const std::exception &){detailGalleryNotice="Bild konnte nicht geladen werden";}
    }

    void openDetailGallery(const suiteosd::CoreSearchRecording &row,const suiteosd::DetailMetadata &meta,
            const std::string &title,const std::string &origin,const std::string &profile)
    {
        closeDetailGallery();
        detailGalleryActive=true;detailGalleryRow=row;detailGalleryItems=meta.gallery;
        detailGalleryTitle=title;detailGalleryOrigin=origin;detailGalleryProfile=profile;
        detailGalleryNotice=meta.loading?"Metadaten werden noch geladen · Zurück und erneut öffnen":
            "Keine weiteren Bilder verfügbar";
        requestDetailGalleryImage();
    }

    bool finishDetailGallery()
    {
        if(!detailGalleryJob.valid()||detailGalleryJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=detailGalleryJob.get();
            if(result.status.http==401||result.status.http==403){
                detailGalleryItems.clear();detailGalleryImage={};detailGalleryRow={};
                detailGalleryNotice="Bildzugriff nicht autorisiert";
            }else if(result.index==detailGalleryIndex){
                detailGalleryImage=std::move(result.image);
                detailGalleryNotice=detailGalleryImage.valid()?"":result.status.ok?"Bild nicht darstellbar":result.status.message;
            }else detailGalleryAttempt=-1;
        }catch(const std::exception &){detailGalleryNotice="Bild konnte nicht geladen werden";}
        requestDetailGalleryImage();return detailGalleryActive;
    }

    void drawDetailGallery()
    {
        fill(0,0,1600,900,kBackground);fill(0,0,1599,78,kSurface);
        print(35,22,"VDR Suite",fontLarge,kText,226);
        print(284,24,"AUFNAHMEN / BILDER",fontBody,kMuted,1100);
        print(90,105,detailGalleryTitle,fontTitle,kText,1420);
        if(!detailGalleryItems.empty()){
            const auto &item=detailGalleryItems[detailGalleryIndex];
            print(90,170,item.label+" · "+std::to_string(detailGalleryIndex+1)+" / "+
                std::to_string(detailGalleryItems.size()),fontBody,kMuted,1420);
            homePicture(detailGalleryImage,90,215,1420,600);
        }
        print(90,780,detailGalleryNotice,fontBody,kFocus,1420);
        print(90,843,"Links/Rechts: Bilder · Blau: Neu laden · Zurück: Details",fontBody,kText,1420);
    }

    eOSState detailGalleryKey(eKeys base)
    {
        if(base==kBack||base==kInfo||base==k3){closeDetailGallery();}
        else if(!detailGalleryItems.empty()&&(base==kLeft||base==kRight)){
            const int count=int(detailGalleryItems.size());
            const int next=(detailGalleryIndex+(base==kLeft?-1:1)+count)%count;
            if(next!=detailGalleryIndex){
                detailGalleryIndex=next;detailGalleryAttempt=-1;detailGalleryImage={};
                detailGalleryNotice="Bild wird geladen …";requestDetailGalleryImage();
            }
        }else if(base==kBlue&&!detailGalleryJob.valid()){
            detailGalleryAttempt=-1;requestDetailGalleryImage();
        }
        draw();return osContinue;
    }

    bool handleDetailCast(eKeys base, const Recording *rec)
    {
        if (!rec) { detailCastNav.Close(); return false; }
        if(base==k0){openGenreEditor(*rec);draw();return true;}
        if(base==k1){openMetadataEditor(*rec);draw();return true;}
        if(base==k2){openHierarchyEditor(*rec);draw();return true;}
        if(base==k3){
            const auto &image=detailImageFor(*rec);
            suiteosd::CoreSearchRecording row;
            if(image.canonical)if(auto it=detailRows.find(rec->fileName);it!=detailRows.end())row=it->second;
            openDetailGallery(row,image.metadata,rec->baseName,gCoreUrl,deviceProfilePath());
            draw();return true;
        }
        if (detailCastNav.active) {
            if (base == kOk) {
                const auto &people = detailImageFor(*rec).metadata.people;
                if (detailCastNav.selected >= 0 && detailCastNav.selected < int(people.size())) {
                    const std::string name = people[detailCastNav.selected].name;
                    openSearch(name);
                }
            } else if (base == kBack || base == kInfo || base == kUp) detailCastNav.Close();
            else if (base == kLeft || base == kRight)
                detailCastNav.Move(base == kLeft ? -1 : 1, int(detailImageFor(*rec).metadata.people.size()));
            draw();
            return true;
        }
        if (base == kLeft || base == kRight) {
            const auto &meta=detailImageFor(*rec).metadata;
            const auto lines=suiteosd::HeroLines(suiteosd::RecordingDetailText(meta,meta.overview.empty()?rec->description:meta.overview),
                          fontBody,X(suiteosd::kHeroTextWidth));
            detailScroll=std::clamp(detailScroll+(base==kLeft?-1:1),0,
                          std::max(0,int(lines.size())-suiteosd::kHeroTextRows));
            draw(); return true;
        }
        if ((base == kDown || base == kBlue) && !detailImageFor(*rec).metadata.people.empty()) {
            detailCastNav.Open();
            draw();
            return true;
        }
        return false;
    }

    void drawRecordingDetails()
    {
        if (recordingDetails) {
            drawRecordingDetailPage(homeDetailRecording);
            if(homeResumeDetail&&!detailCastNav.active){
                fill(20,822,1580,892,kSurface);
                print(52,837,"OK / Rot: Fortsetzen · Grün: Von vorn · Gelb: Verwalten",fontSmall,kFocus,850);
                print(900,837,"Runter / Blau: Personen",fontBody,kText,640);
            }
            if(!notice.empty())print(55,785,notice,fontSmall,kFocus,1470);
        }
    }

    const Recording *browserSelectedRecording() const
    {
        const suiteosd::BrowserEntry *entry = recordingBrowser.Selected();
        return entry && entry->kind == suiteosd::BrowserEntry::Kind::Recording ?
               findRecording(entry->fileName) : nullptr;
    }

    void drawBrowserDetails()
    {
        const Recording *rec = browserSelectedRecording();
        if (rec && browserDetails) {
            drawRecordingDetailPage(*rec);
            if(!browserNotice.empty())print(55,785,browserNotice,fontSmall,kFocus,1470);
        }
    }

    void drawBrowserDeleteConfirm()
    {
        if (!browserDeleteConfirm) return;
        const Recording *rec = browserSelectedRecording();
        if (!rec) return;
        epgPanel(370,325,859,240,true);
        print(409, 366, "Aufnahme löschen?", fontTitle, kText);
        print(409, 435, rec->baseName, fontBody, kMuted, 776);
        print(409, 512, "OK: Löschen   ·   Zurück: Abbrechen", fontBody, kFocus);
    }

    void drawLivePreviewPanel()
    {
        // Live-TV preview is VDR's existing primary video plane, not a
        // streamed thumbnail or another player.
        epgPanel(1184,105,372,667);
        print(1207,115,"LIVE-TV",fontBody,epgMeta);
        if (scaledDevice && !scaledRect.IsEmpty()) {
            // Carve an actual transparent OSD hole above the scaled video.
            // This must happen AFTER the background was painted.
            osd->DrawRectangle(
                scaledRect.X(), scaledRect.Y(),
                scaledRect.X() + scaledRect.Width() - 1,
                scaledRect.Y() + scaledRect.Height() - 1, clrTransparent);
        } else {
            panel(1197, 151, 338, 190, false, kCard);
            suiteosd::TimelineChannel logoChannel;
            logoChannel.name = data.live.channel;
            drawChannelLogo(logoChannel, 1207, 175, 318, 86);
            print(1217, 273, "Live-TV läuft weiter", fontBody, kText, 300);
        }
        print(1202, 365, data.live.channel.empty() ? "Live-TV" : data.live.channel,
              fontBody, kText, 322);
        print(1202, 403, data.live.title, fontSmall, kMuted, 322);
    }

    void drawRecordingBrowser()
    {
        fill(0,0,1600,900,epgBackground);
        epgHeader("Aufnahmen");
        printFit(1010,23,std::to_string(data.recordings.size())+" Aufnahmen",fontBody,epgMeta,290);

        const std::array<const char *, 3> views = {{"Ordner", "Genre", "Alle"}};
        for (int i = 0; i < 3; ++i) {
            const int x = 157 + i * 173;
            const bool selected = int(recordingBrowser.view) == i;
            epgPanel(x,107,157,51,recordingBrowser.tabsFocused&&selected&&!nav.sideFocused);
            if(selected)fill(x+8,151,x+149,154,epgFocus);
            print(x+28,120,views[i],fontBody,selected?kText:epgMeta);
        }
        const std::string sortText =
            recordingBrowser.sort == suiteosd::RecordingBrowser::Sort::Newest ?
            "Neueste zuerst" : "Nach Namen";
        print(794, 123, "Sortierung: " + sortText, fontSmall, kMuted, 335);

        std::string crumb = recordingBrowser.view ==
            suiteosd::RecordingBrowser::View::Folders ?
            recordingBrowser.folder : recordingBrowser.genre;
        if(recordingBrowser.view==suiteosd::RecordingBrowser::View::Genres&&!crumb.empty())
            for(const auto &facet:recordingBrowser.genreFacets)if(facet.path==crumb){crumb=facet.title;break;}
        std::replace(crumb.begin(), crumb.end(), '~', '/');
        if (crumb.empty())
            crumb = recordingBrowser.view == suiteosd::RecordingBrowser::View::Folders ?
                    "Alle Ordner" :
                    recordingBrowser.view == suiteosd::RecordingBrowser::View::Genres ?
                    "Alle Genres" : "Alle Aufnahmen";
        print(166, 185, crumb, fontBody, kFocus, 900);

        // Reserve the first available worker for the selected visible card.
        if(!browserDetails&&!browserDeleteConfirm&&!recordingBrowser.tabsFocused&&!nav.sideFocused)
            if(const auto *selected=browserSelectedRecording())metaFor(*selected);
        constexpr int columns = suiteosd::RecordingBrowser::kColumns;
        for (int i = 0; i < suiteosd::RecordingBrowser::kVisibleItems; ++i) {
            const int index = recordingBrowser.firstVisible + i;
            if (index >= int(recordingBrowser.entries.size())) break;
            const auto &entry = recordingBrowser.entries[index];
            const int x = 157 + (i % columns) * 247;
            const int y = 236 + (i / columns) * 291;
            const bool focus = !nav.sideFocused && !recordingBrowser.tabsFocused &&
                               index == recordingBrowser.selected;
            epgPanel(x,y,224,276,focus);
            if (entry.kind != suiteosd::BrowserEntry::Kind::Recording) {
                print(x+16,y+76,entry.title,fontBody,kText,192);
                print(x+16,y+125,std::to_string(entry.count)+" Aufnahmen",fontSmall,kMuted,192);
                continue;
            }
            const Recording *rec = findRecording(entry.fileName);
            if (!rec) continue;
            const RecordingMeta &meta = metaFor(*rec,!browserDetails&&!browserDeleteConfirm);
            // Like Home: portrait artwork and a separate opaque caption.
            epgRoundRect(x+46,y+6,132,198,5,kCardAlt,focus?suiteosd::tvSelection:epgCard);
            if(meta.artwork.valid())homePicture(meta.artwork,x+46,y+6,132,198);
            else missingArtwork(x+46,y+6,132,y+86,!meta.artworkAttempted);
            fill(x+3,y+207,x+221,y+272,focus?suiteosd::tvSelection:epgCard);
            const auto lines=suiteosd::HeroLines(meta.title.empty()?entry.title:meta.title,fontBody,X(192));
            const bool episode=!meta.episode.empty();
            const int maxLines=episode?1:2;
            for(int row=0;row<maxLines&&row<int(lines.size());++row)
                printFit(x+15,y+209+row*25,lines[row]+(row==maxLines-1&&int(lines.size())>maxLines?"…":""),fontBody,kText,192);
            if(episode)printFit(x+15,y+240,meta.episode,fontSmall,kMuted,192);
        }
        if (recordingBrowser.entries.empty())
            print(178, 345, genreNotice.empty()?"Keine Aufnahmen in dieser Ansicht":genreNotice, fontBody, kMuted, 922);

        drawLivePreviewPanel();
        const Recording *selected = browserSelectedRecording();
        if (selected) {
            const RecordingMeta &meta = metaFor(*selected,!browserDetails&&!browserDeleteConfirm);
            print(1202, 466, "AUSGEWÄHLT", fontSmall, kFocus);
            print(1202, 498, meta.title.empty() ? selected->baseName : meta.title,
                  fontBody, kText, 320);
            print(1202, 544, selected->time, fontSmall, kMuted);
            if (!meta.genres.empty()) {
                std::string joined;
                for (const auto &name : meta.genres)
                    joined += (joined.empty() ? "" : ", ") + name;
                print(1202, 589, joined, fontSmall, kMuted, 323);
            }
        }
        epgPanel(16,839,1568,55);
        epgKey(36,"Abspielen",suiteosd::tvRed);
        epgKey(335,"Sortieren",suiteosd::tvGreen);
        epgKey(635,"Löschen",suiteosd::tvYellow);
        epgKey(910,"Info",suiteosd::tvBlue);
        printFit(1185,851,"OK: Öffnen  ·  Zurück",fontBody,kText,385);
        if (!browserNotice.empty()||(!genreNotice.empty()&&recordingBrowser.view==suiteosd::RecordingBrowser::View::Genres)) {
            fill(159, 782, 1563, 823, kSurface);
            print(180, 791, browserNotice.empty()?genreNotice:browserNotice, fontSmall, kFocus, 1340);
        }
        drawSidebar();
        drawBrowserDetails();
        drawBrowserDeleteConfirm();
    }

    const Programme *selectedHomeProgramme() const
    {
        switch (nav.section) {
        case 0: return heroProgramme(0);
        case 1:
            return nav.card[1] >= 0 && nav.card[1] < int(data.now.size()) ?
                &data.now[nav.card[1]] : nullptr;
        case 2:
            return nav.card[2] >= 0 && nav.card[2] < int(data.next.size()) ?
                &data.next[nav.card[2]] : nullptr;
        default: return nullptr;
        }
    }

    const suiteosd::CoreHomeCard *focusedCoreCard() const {
        if(!homeCollections.empty()){
            const auto &c=homeCollections.back();
            return c.selected>=0&&c.selected<int(c.rail.page.cards.size())?
                &c.rail.page.cards[c.selected]:nullptr;
        }
        const auto it=homeRails.find(nav.section);
        if(it==homeRails.end()||!it->second.status.ok)return nullptr;
        const int index=nav.card[nav.section]-homeLocalCount(nav.section);
        return index>=0&&index<int(it->second.page.cards.size())?
            &it->second.page.cards[index]:nullptr;
    }
    void liveBadge(int x,int y,int w,int h,tColor color)
    {
        if(!osd||w<h)return;
        const int r=h/2;
        fill(x+r,y,x+w-r-1,y+h-1,color);
        osd->DrawEllipse(X(x),Y(y),X(x+h)-1,Y(y+h)-1,color);
        osd->DrawEllipse(X(x+w-h),Y(y),X(x+w)-1,Y(y+h)-1,color);
    }
    const Programme *heroProgramme(int offset) const {
        const int count=int(data.now.size());
        return count?&data.now[HL::channelIndex(nav.card[0],offset,count)]:nullptr;
    }
    static bool sameNativeProgramme(const Programme &a,const Programme &b){
        return std::tie(a.channelNumber,a.channel,a.title,a.time,a.description,a.progress,
            a.eventId,a.start,a.end,a.subtitle,a.timerScheduled)==
            std::tie(b.channelNumber,b.channel,b.title,b.time,b.description,b.progress,
            b.eventId,b.start,b.end,b.subtitle,b.timerScheduled);
    }
    static int snapshotHeroSelection(const Snapshot &snapshot,int number){
        int index=0;
        for(int i=0;i<int(snapshot.now.size());++i)
            if(snapshot.now[i].channelNumber==snapshot.live.channelNumber)index=i;
        if(number)for(int i=0;i<int(snapshot.now.size());++i)
            if(snapshot.now[i].channelNumber==number){index=i;break;}
        return index;
    }
    bool nativeSnapshotAffectsVisibleHome(const Snapshot &incoming) const {
        const int first=nav.firstVisibleSection,columns=HL::visibleColumns(nav.ExpandedSidebar());
        const auto visible=[&](int section){return section>=first&&section<first+HL::rows;};
        if(visible(0)){
            if(data.now.empty()!=incoming.now.empty()||
                !sameNativeProgramme(data.live,incoming.live))return true;
            if(!data.now.empty()){
                const auto *selected=heroProgramme(0);
                const int nextIndex=snapshotHeroSelection(incoming,selected?selected->channelNumber:0);
                for(int offset:{-1,0,1}){
                    const auto &old=*heroProgramme(offset);
                    const auto &next=incoming.now[HL::channelIndex(nextIndex,offset,int(incoming.now.size()))];
                    if(!sameNativeProgramme(old,next))return true;
                }
                const auto &oldNext=nav.card[0]<int(data.next.size())?data.next[nav.card[0]]:*selected;
                const auto &nextNext=nextIndex<int(incoming.next.size())?incoming.next[nextIndex]:incoming.now[nextIndex];
                if(!sameNativeProgramme(oldNext,nextNext))return true;
            }
        }
        if(visible(1)&&!suiteosd::SameHomeVisibleRange(data.now,incoming.now,nav.firstCard[1],columns,sameNativeProgramme))return true;
        if(visible(2)&&!suiteosd::SameHomeVisibleRange(data.next,incoming.next,nav.firstCard[2],columns,sameNativeProgramme))return true;
        for(int s=std::max(3,first);s<first+HL::rows;++s){
            const auto it=homeRails.find(s);
            if((s==suiteosd::Navigation::kNew&&(it==homeRails.end()||!it->second.status.ok))||
                (it!=homeRails.end()&&it->second.status.ok&&it->second.status.http==0)){
                if(data.recordings.size()!=incoming.recordings.size()||
                   !std::equal(data.recordings.begin(),data.recordings.end(),incoming.recordings.begin(),
                   [](const Recording &a,const Recording &b){
                       return std::tie(a.title,a.baseName,a.time,a.start,a.fileName,a.description)==
                           std::tie(b.title,b.baseName,b.time,b.start,b.fileName,b.description);
                   }))return true;
                break;
            }
        }
        return false;
    }
    void requestVisibleNativeProgrammeArtwork(bool request=true){
        // Reclassify old EPG work before submitting current demand. A
        // snapshot revision may also make a previous scraper miss retryable
        // even when the displayed programme fields did not change.
        const int first=nav.firstVisibleSection,columns=HL::visibleColumns(nav.ExpandedSidebar());
        std::set<std::string> visible;
        std::vector<const Programme *> wanted;
        for(int section:{1,2})if(section>=first&&section<first+HL::rows){
            const auto &items=section==1?data.now:data.next;
            const int begin=std::max(0,nav.firstCard[section]);
            const int count=std::max(0,std::min(columns,int(items.size())-begin));
            suiteosd::HomeFocusedFirst(begin,count,nav.card[section],[&](int i){
                visible.insert(NativeHomeCache::programmeKey(items[i]));wanted.push_back(&items[i]);
            });
        }
        nativeHome.prioritizeVisibleProgrammes(visible);
        if(request)for(const auto *item:wanted)nativeHome.programme(*item);
    }
    void refreshHomeSnapshot(bool initial=false,bool prepared=false){
        suiteosd::SlowScope slow("SNAPSHOT","suite_snapshot_copy",50000);
        const auto *selected=heroProgramme(0);
        const int number=!initial&&selected?selected->channelNumber:0;
        if(initial||prepared){
            if(const auto *snapshot=nativeHome.snapshot())data=*snapshot;
            else data=Snapshot{}; // initial structure never waits on the native recording scan
        }else data=readVdrSnapshot();
        seenNativeRevision=nativeHome.snapshotRevision();
        nav.card[0]=snapshotHeroSelection(data,number);nav.firstCard[0]=0;
    }
    bool homeHeroVisible() const {return homeCollections.empty()&&nav.firstVisibleSection==0;}
    void drawHomeHero(int y) {
        focusClockMinute=time(nullptr)/60;
        cinematicHeading(y,"Live-TV");
        const int top=y+HL::titleHeight;
        auto focused=[&](int i){return nav.section==0&&!nav.sideFocused&&i==1;};
        auto neighbor=[&](int i,int x,int w){
            cinemaPanel(x,top,w,HL::liveH,16,focused(i)?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Panel);
            const auto *p=heroProgramme(i-1);
            if(!p)return;
            suiteosd::TimelineChannel channel;channel.name=p->channel;
            // Use the cached logo through the same draw target as the rail.
            const auto &logo=cinematicLogo(p->channel);
            if(logo.valid()){
                auto art=logo;suiteosd::OpaqueArtwork(art,suiteosd::webSurface);
                drawCinemaImage(art,X(x+w/2)-art.width/2,Y(top+42)-art.height/2);
            }
            printFit(x+10,top+76,p->channel,fontBody,kText,w-20);
            const auto lines=suiteosd::HeroLines(p->title,fontSmall,X(w-20));
            for(int j=0;j<2&&j<int(lines.size());++j)
                printFit(x+10,top+112+j*22,lines[j]+(j==1&&lines.size()>2?"…":""),fontSmall,kText,w-20);
            printFit(x+10,top+170,p->time,fontCinemaMeta,kMuted,w-20);
        };
        const bool expanded=nav.ExpandedSidebar(),icons=nav.IconSidebar();
        neighbor(0,homeLeft(),HL::neighborW(expanded));
        neighbor(2,HL::nextX(expanded),HL::neighborW(expanded));
        cinemaPanel(HL::heroX(expanded,icons),top,HL::heroW(expanded,icons),HL::liveH,16,
            focused(1)?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Panel);
        const auto *selected=heroProgramme(0);
        if(!selected){printFit(HL::heroX(expanded,icons)+12,top+55,"Keine Sender vorhanden",fontBody,kMuted,HL::heroW(expanded,icons)-24);return;}
        const auto &current=*selected;
        const auto &next=nav.card[0]<int(data.next.size())?data.next[nav.card[0]]:current;
        const bool tuned=current.channelNumber==cDevice::CurrentChannel();
        const bool awaitingFrame=tuned&&heroFrameGate.Blocked(current.channelNumber);
        const int vx=HL::videoX(expanded,icons),vy=top+8;
        fill(vx,vy,vx+HL::videoW-1,vy+HL::videoH-1,suiteosd::webSurface);
        if(tuned&&!awaitingFrame&&!railDrawPixmap&&y==HL::top&&scaledDevice&&!scaledRect.IsEmpty())
            osd->DrawRectangle(scaledRect.X(),scaledRect.Y(),scaledRect.X()+scaledRect.Width()-1,
                scaledRect.Y()+scaledRect.Height()-1,clrTransparent);
        else {
            const auto &logo=cinematicLogo(current.channel);
            if(logo.valid()){
                auto art=logo;suiteosd::OpaqueArtwork(art,suiteosd::webSurface);
                drawCinemaImage(art,X(vx+HL::videoW/2)-art.width/2,Y(vy+HL::videoH/2)-art.height/2);
            }
            if(awaitingFrame||!tuned)printFit(vx+12,vy+HL::videoH-28,awaitingFrame||heroZap.pending()?"Senderwechsel …":"OK: Live ansehen",fontSmall,kText,HL::videoW-24);
        }
        const int tx=vx+HL::videoW+12,tw=HL::heroX(expanded,icons)+HL::heroW(expanded,icons)-tx-12;
        printFit(tx,top+9,current.channel,fontBody,kFocus,tw);
        printFit(tx,top+40,current.title,fontBody,kText,tw);
        printFit(tx,top+67,current.time,fontSmall,kMuted,tw);
        print(tx,top+103,"Als nächstes",fontSmall,kFocus,tw);
        const auto lines=suiteosd::HeroLines(next.title,fontSmall,X(tw));
        for(int i=0;i<2&&i<int(lines.size());++i)
            printFit(tx,top+128+i*21,lines[i]+(i==1&&lines.size()>2?"…":""),fontSmall,kText,tw);
        printFit(tx,top+174,next.time,fontCinemaMeta,kMuted,tw);
        if(focused(1))drawZapStatus(current.channelNumber,tx,top+220,tw);
        cinemaProgress(vx,top+HL::liveH-15,HL::videoW,
            HL::progressPercent(current.start,current.end,time(nullptr)));
    }
    void drawHomeLivePanel() {if(homeHeroVisible())drawHomeHero(HL::top);}
    void drawHomeFocusPanel() {
        // No right-hand detail column, no automatic fanart requests and
        // no geometry changes on focus. Full detail pages keep their owners.
        fill(homeLeft(),HL::viewportBottom,1581,849,kBackground);
        if(nav.sideFocused)return;
        const Programme *p=homeCollections.empty()?selectedHomeProgramme():nullptr;
        const auto *card=p?nullptr:focusedCoreCard();
        std::string title,facts;
        const auto *local=homeCollections.empty()?homeLocalEntry(nav.section,nav.card[nav.section]):nullptr;
        if(local){title=videoDisplayTitle(*local);facts="Videothek · Lokal";}
        else if(p){
            title=p->title;facts=p->channel+" · "+p->time;
        }else if(card){
            title=card->title;facts=card->subtitle;
            if(card->kind==suiteosd::CoreHomeCard::Kind::Recording&&card->seriesKey.empty()){
                const auto *loaded=publicHomePoster(card->recording);
                const bool history=suiteosd::IsPersonalHistory(homeCollections.empty()?homeRailKind(nav.section):homeCollections.back().kind);
                if((history||!card->recording.canonicalTitle)&&loaded&&loaded->detailStatus.ok&&!loaded->detail.title.empty()&&
                   (card->recording.preferredArtworkId.empty()||!loaded->detail.metadataSeriesTitle.empty()||
                    !loaded->detail.metadataProviderTitle.empty()))title=loaded->detail.title;
                if(history&&loaded&&loaded->detailStatus.ok&&!loaded->detail.metadataSeriesTitle.empty()){
                    const auto label=suiteosd::HistoryEpisodeLabel(loaded->detail.recordingMetadata);
                    if(!label.empty())facts=label;
                    if(card->completed)facts+=" · Angesehen";
                    else if(card->position>=0)facts+=" · "+playbackClock(card->position);
                }
            }
        }else if(homeCollections.empty()&&nav.section==suiteosd::Navigation::kNew){
            const auto it=homeRails.find(nav.section);
            const int i=nav.card[nav.section];
            if((it==homeRails.end()||!it->second.status.ok)&&i>=0&&i<int(data.recordings.size()))
                title=homeRecordingTitle(data.recordings[i],data.recordings[i].baseName);
        }
        if(title.empty())return;
        printFit(homeLeft()+4,HL::viewportBottom+4,title,fontBody,kText,760);
        printFit(homeLeft()+780,HL::viewportBottom+5,facts,fontSmall,kMuted,1581-homeLeft()-790);
    }
    void drawHomeSidePanel() {
        focusClockMinute=time(nullptr)/60;
        drawHomeFocusPanel();
    }

    void drawHomeProgrammeInfo()
    {
        if (!homeProgrammeDetails) return;
        const Programme *p = selectedHomeProgramme();
        if (!p) return;
        panel(266, 163, 1087, 550, true, kSurface);
        print(301, 190, p->title, fontTitle, kText, 980);
        print(301, 256, p->channel + "  ·  " + p->time, fontBody, kFocus, 950);
        drawEpgDetailBody(*p,NativeHomeCache::focusProgrammeKey(*p),p->description,301,317,1000,9,epgDetailScroll);
        fill(290,638,1328,704,kSurface);
        print(301,643,homeTimerConfirm?"OK: Timer bestätigen · Zurück: Abbrechen":
            epgDetailCast.active?"OK: Person suchen · Pfeile: Auswahl · Zurück":
            epgDetailCredits.empty()?"Rot: Timer · Pfeile: Text · Zurück":
            "Rot: Timer · Pfeile: Text · Blau: Mitwirkende · Zurück",fontSmall,kFocus,1000);
        print(301,676,homeTimerNotice,fontSmall,kText,1000);
    }

    static const char *settingsTitle(int id)
    {
        static const char *const titles[] = {
            "VDR", "VDR-Suite", "Plugins", "TV-Oberfläche",
            "Benutzer & Geräte", "System"
        };
        return id >= 0 && id < 6 ? titles[id] : "Einstellungen";
    }

    static const char *settingsSubtitle(int id)
    {
        static const char *const titles[] = {
            "OSD · EPG · DVB · Aufnahmen · Wiedergabe",
            "Backend · Geräteverbindung",
            "Einstellungen installierter VDR-Plugins",
            "Suite-OSD · Vorschau · Sprache",
            "Konten · Rechte · TV-Kopplung",
            "Versionen · VDR-Pluginstatus"
        };
        return id >= 0 && id < 6 ? titles[id] : "";
    }

    static const char *settingsOwner(int id)
    {
        switch (id) {
        case suiteosd::SettingsNavigation::Vdr: return "Eigentümer: VDR-Kern";
        case suiteosd::SettingsNavigation::Suite: return "Eigentümer: VDR-Suite Core / Agent";
        case suiteosd::SettingsNavigation::Plugins: return "Eigentümer: jeweiliges VDR-Plugin";
        case suiteosd::SettingsNavigation::Television: return "Eigentümer: Suite-OSD / VDR";
        case suiteosd::SettingsNavigation::Accounts: return "Eigentümer: VDR-Suite Core";
        default: return "Lokale VDR-Systeminformationen";
        }
    }

    const std::vector<suiteosd::CoreItem> &coreList() const
    {
        return coreNav.page == suiteosd::CorePage::Backends ||
               coreNav.page == suiteosd::CorePage::BackendSettings ?
            coreBackends : coreNav.page == suiteosd::CorePage::Devices ||
                           coreNav.page == suiteosd::CorePage::DeviceDetails ?
            coreDevices : coreAccounts;
    }

    const suiteosd::CoreItem *coreSelectedItem() const
    {
        const auto &items = coreList();
        return coreNav.selected >= 0 && coreNav.selected < int(items.size())
            ? &items[coreNav.selected] : nullptr;
    }

    void coreReport(const suiteosd::CoreStatus &result,
                    const std::string &success = "")
    {
        coreNotice = result.ok ? success :
            (result.message.empty() ? "Core-Aktion fehlgeschlagen" : result.message);
    }

    void refreshCoreAdmin()
    {
        const auto page = coreNav.page;
        suiteosd::CoreStatus result;
        if (page == suiteosd::CorePage::Backends) {
            result = coreAdmin.backends(coreBackends);
        } else if (page == suiteosd::CorePage::Accounts) {
            result = coreAdmin.accounts(coreAccounts);
        } else if (page == suiteosd::CorePage::Devices) {
            result = coreAdmin.devices(coreDevices);
        } else if (page == suiteosd::CorePage::BackendSettings) {
            result = coreAdmin.backends(coreBackends);
        } else return;
        coreReport(result, result.ok ? "Core-Daten aktualisiert" : "");
        if (result.http == 401 || result.http == 403) {
            if (page == suiteosd::CorePage::Backends) coreBackends.clear();
            if (page == suiteosd::CorePage::Accounts) coreAccounts.clear();
            if (page == suiteosd::CorePage::Devices) coreDevices.clear();
            coreNotice = result.http == 401 ?
                "Geräteanmeldung prüfen: VDR-Setup / Plugins / suiteosd" :
                "Berechtigungen und Administration im Webfrontend verwalten";
        }
        if (coreNav.selected >= int(coreList().size()))
            coreNav.selected = std::max(0, int(coreList().size()) - 1);
    }

    void openCoreAdmin(suiteosd::CorePage target)
    {
        coreAdmin.setOrigin(gCoreUrl);
        coreNotice.clear();
        coreNav.selected = coreNav.action = 0;
        coreNav.confirmation = suiteosd::CoreConfirmation::None;
        coreNav.page = target;
        if (!restoreDevice(coreAdmin)) {
            coreAdmin.forgetDevice();
            coreBackends.clear(); coreAccounts.clear(); coreDevices.clear();
            coreNotice = "Gerät koppeln: VDR-Setup / Plugins / suiteosd";
            return;
        }
        refreshCoreAdmin();
    }

    static const char *corePageName(suiteosd::CorePage page)
    {
        switch (page) {
        case suiteosd::CorePage::Backends: return "Backend auswählen";
        case suiteosd::CorePage::BackendSettings: return "Backend-Informationen";
        case suiteosd::CorePage::Accounts: return "Benutzerkonten";
        case suiteosd::CorePage::AccountDetails: return "Konto bearbeiten";
        case suiteosd::CorePage::Devices: return "Gekoppelte TV-Geräte";
        case suiteosd::CorePage::DeviceDetails: return "Gerät verwalten";
        case suiteosd::CorePage::Rename: return "Anzeigename ändern";
        default: return "VDR-Suite Core";
        }
    }

    void drawCoreAdmin()
    {
        fill(0, 0, 1599, 899, kBackground);
        fill(0, 0, 1599, 76, kSurface);
        print(33, 23, "VDR Suite", fontLarge, kText, 226);
        print(279, 23, corePageName(coreNav.page), fontLarge);
        print(1250, 29, "Core-Verwaltung", fontSmall, kMuted);
        panel(148, 113, 1417, 700, false, kSurface);

        const auto *item = coreSelectedItem();
        if (coreNav.page == suiteosd::CorePage::Rename) {
            print(189, 140, "Anzeigename des ausgewählten Benutzerkontos",
                  fontBody, kFocus, 1280);
            panel(185, 187, 1326, 64, true, kCard);
            print(207, 200, "Anzeigename: " + coreNav.editingName,
                  fontBody, kText, 1270);
            print(192, 281, coreNav.uppercase ? "GROSSBUCHSTABEN" :
                  "Kleinbuchstaben", fontSmall, kFocus);
            const std::string &chars = suiteosd::CoreAdminNavigation::keys();
            for (int i = 0; i < int(chars.size()); ++i) {
                const int x = 193 + (i % 10) * 130;
                const int y = 319 + (i / 10) * 79;
                panel(x, y, 111, 67, i == coreNav.keyIndex, kCardAlt);
                char c = chars[i];
                if (coreNav.uppercase && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
                print(x + 39, y + 15, c == ' ' ? "␣" : std::string(1,c),
                      fontBody, kText, 79);
            }
            print(193, 740, "OK: Zeichen  ·  Grün: Feld leeren  ·  Rot: Namen speichern",
                  fontSmall, kText, 1200);
            print(193, 777, "Gelb: Löschen  ·  Blau: Groß/Klein  ·  Zifferntasten: Direkt",
                  fontSmall, kMuted, 1220);
        } else if (coreNav.page == suiteosd::CorePage::Backends ||
                   coreNav.page == suiteosd::CorePage::Accounts ||
                   coreNav.page == suiteosd::CorePage::Devices) {
            const auto &items = coreList();
            print(185, 144, coreAdmin.hasDeviceCredential() ?
                  "Geräteberechtigung gespeichert · VDR-Suite Core" :
                  "Nicht gekoppelt · VDR-Suite Core",
                  fontBody, kFocus, 1280);
            const int rows = 8;
            const int first = coreNav.selected / rows * rows;
            for (int i = 0; i < rows && first + i < int(items.size()); ++i) {
                const int index = first + i;
                const auto &item = items[index];
                const int y = 212 + i * 68;
                panel(183, y, 1327, 58, index == coreNav.selected, kCardAlt);
                print(206, y + 11, item.name, fontBody, kText, 768);
                print(1044, y + 12,
                      item.revoked ? "Widerrufen" :
                      (item.active ? "Aktiv" : "Inaktiv"),
                      fontSmall, item.revoked ? kMuted : kFocus, 200);
                print(1235, y + 16, item.id, fontSmall, kMuted, 230);
            }
            if (items.empty())
                print(211, 298, "Keine Einträge gefunden", fontBody, kMuted, 1000);
            print(189, 775, "OK: Öffnen   ·   Blau: Konten / Geräte   ·   Gelb: Aktualisieren",
                  fontSmall, kFocus, 1210);
        } else {
            if (item) {
                print(189, 150, item->name, fontTitle, kText, 1255);
                print(190, 214, "ID: " + item->id, fontSmall, kMuted, 1200);
            }
            if (coreNav.page == suiteosd::CorePage::BackendSettings) {
                print(189, 267, "Backend-Status", fontBody, kFocus);
                print(189, 327, item && item->active ? "Aktiv" : "Inaktiv", fontBody, kText);
                print(189, 385, "Verwaltung und Medienaufträge im Webfrontend", fontBody, kMuted, 1250);
                print(189, 735, "OK/Gelb: Status aktualisieren · Zurück: Backends", fontSmall, kFocus, 1250);
            } else if (coreNav.page == suiteosd::CorePage::AccountDetails) {
                print(191, 294, std::string("Kontostatus: ") +
                      (item && item->active ? "Aktiv" : "Inaktiv"), fontBody, kFocus);
                print(191, 366, "Rot: Konto aktivieren / deaktivieren",
                      fontBody, kText);
                print(191, 421, "Grün: Anzeigenamen ändern", fontBody, kText);
                print(191, 507, "Prüfung von ETag, Rechten und letztem Admin: VDR-Suite Core",
                      fontSmall, kMuted, 1200);
            } else if (coreNav.page == suiteosd::CorePage::DeviceDetails) {
                print(190, 291, item && item->revoked ? "Gerät widerrufen" :
                      item && item->active ? "Gerät aktiv" : "Gerät inaktiv",
                      fontBody, kFocus);
                print(190, 376, "Rot: Gerätezugang widerrufen (alle Credentials)",
                      fontBody, kText);
                print(190, 449, "Widerruf ist nicht rückgängig zu machen.",
                      fontBody, kMuted);
                print(190, 511, "Aktuelle Geräte-ID und ETag werden vor Änderung geprüft.",
                      fontSmall, kFocus, 1150);
            }
        }
        fill(16, 832, 1581, 895, kSurface);
        print(164, 850, "Zurück: Vorherige Seite", fontSmall, kMuted);
        if (!coreNotice.empty()) {
            fill(162, 782, 1540, 829, kCard);
            print(188, 795, coreNotice, fontSmall, kFocus, 1310);
        }
        if (coreNav.confirmation != suiteosd::CoreConfirmation::None) {
            panel(333, 289, 928, 303, true, kSurface);
            std::string question;
            if (coreNav.confirmation == suiteosd::CoreConfirmation::ToggleAccount)
                question = item && item->active ? "Konto deaktivieren?" :
                                                   "Konto aktivieren?";
            else
                question = "Ausgewähltes Gerät unwiderruflich widerrufen?";
            print(378, 354, question, fontLarge, kText, 829);
            if (item) print(379, 416, item->id, fontSmall, kMuted, 820);
            print(377, 514, "OK: Bestätigen     Zurück: Abbrechen",
                  fontBody, kFocus);
        }
        drawSidebar();
    }

    void executeCoreConfirmation()
    {
        const auto confirm = coreNav.confirmation;
        coreNav.confirmation = suiteosd::CoreConfirmation::None;
        const suiteosd::CoreItem *current = coreSelectedItem();
        suiteosd::CoreStatus result;

        if (confirm == suiteosd::CoreConfirmation::ToggleAccount) {
            if (!current) return;
            const suiteosd::CoreItem target = *current;
            result = coreAdmin.changeAccount(target, "", true, !target.active);
            if (result.ok) {
                coreNav.page = suiteosd::CorePage::Accounts;
                refreshCoreAdmin();
                if (coreNav.page == suiteosd::CorePage::Accounts &&
                    coreSelectedItem())
                    coreNav.page = suiteosd::CorePage::AccountDetails;
                coreNotice = target.active ? "Konto deaktiviert" : "Konto aktiviert";
            } else coreReport(result);
        } else if (confirm == suiteosd::CoreConfirmation::RevokeDevice) {
            if (!current) return;
            const suiteosd::CoreItem target = *current;
            result = coreAdmin.revokeDevice(target);
            if (result.ok) {
                coreNav.page = suiteosd::CorePage::Devices;
                refreshCoreAdmin();
                coreNav.page = suiteosd::CorePage::DeviceDetails;
                coreNotice = "Gerätezugang widerrufen";
            } else coreReport(result);
        }
    }

    void submitCoreKeyboard()
    {
        if (coreNav.page == suiteosd::CorePage::Rename) {
            const auto *item = coreSelectedItem();
            if (!item) {
                coreNotice = "Benutzerkonto nicht ausgewählt";
                return;
            }
            const auto changed = coreAdmin.changeAccount(
                *item, coreNav.editingName, false, false);
            if (changed.ok) {
                coreNav.page = suiteosd::CorePage::Accounts;
                refreshCoreAdmin();
                coreNav.page = suiteosd::CorePage::AccountDetails;
                coreNav.editingName.clear();
                coreNotice = "Anzeigename gespeichert";
            } else coreReport(changed);
        }
    }

    eOSState coreAdminKey(eKeys base)
    {
        using suiteosd::CorePage;
        using suiteosd::CoreConfirmation;
        if (coreNav.confirmation != CoreConfirmation::None) {
            if (base == kOk)
                executeCoreConfirmation();
            else if (base == kBack || base == kRed)
                coreNav.confirmation = CoreConfirmation::None;
            else
                return osContinue;
            draw();
            return osContinue;
        }

        if (coreNav.page == CorePage::Rename) {
            if (base == kBack) {
                coreNav.back();
            } else if (base == kGreen) {
                coreNav.editingName.clear();
            } else if (base == kBlue)
                coreNav.uppercase = !coreNav.uppercase;
            else if (base == kYellow)
                coreNav.backspace();
            else if (base == kRed)
                submitCoreKeyboard();
            else if (base == kOk)
                coreNav.typeKey();
            else if (base == kUp)
                coreNav.moveKey(0, -1);
            else if (base == kDown)
                coreNav.moveKey(0, 1);
            else if (base == kLeft)
                coreNav.moveKey(-1, 0);
            else if (base == kRight)
                coreNav.moveKey(1, 0);
            else {
                char digit = '\0';
                switch (base) {
                case k0: digit = '0'; break;
                case k1: digit = '1'; break;
                case k2: digit = '2'; break;
                case k3: digit = '3'; break;
                case k4: digit = '4'; break;
                case k5: digit = '5'; break;
                case k6: digit = '6'; break;
                case k7: digit = '7'; break;
                case k8: digit = '8'; break;
                case k9: digit = '9'; break;
                default: return osContinue;
                }
                coreNav.digit(digit);
            }
            draw();
            return osContinue;
        }

        if (base == kBack) {
            coreNav.back();
        } else if (coreNav.page == CorePage::Backends ||
                   coreNav.page == CorePage::Accounts ||
                   coreNav.page == CorePage::Devices) {
            const int total = int(coreList().size());
            if (base == kUp)
                coreNav.selected = std::max(0, coreNav.selected - 1);
            else if (base == kDown)
                coreNav.selected = std::min(std::max(0,total - 1),coreNav.selected + 1);
            else if (base == kLeft)
                coreNav.selected = std::max(0, coreNav.selected - 8);
            else if (base == kRight)
                coreNav.selected = std::min(std::max(0,total - 1),coreNav.selected + 8);
            else if (base == kBlue) {
                if (coreNav.page == CorePage::Backends ||
                    coreNav.page == CorePage::Devices)
                    coreNav.page = CorePage::Accounts;
                else
                    coreNav.page = CorePage::Devices;
                coreNav.selected = 0;
                refreshCoreAdmin();
            } else if (base == kYellow) {
                refreshCoreAdmin();
            } else if (base == kOk) {
                if (coreSelectedItem()) {
                    if (coreNav.page == CorePage::Backends) {
                        coreNav.page = CorePage::BackendSettings;
                        coreNav.action = 0;
                        refreshCoreAdmin();
                    } else {
                        coreNav.page = coreNav.page == CorePage::Accounts ?
                                       CorePage::AccountDetails : CorePage::DeviceDetails;
                    }
                }
            } else return osContinue;
        } else if (coreNav.page == CorePage::BackendSettings) {
            if (base == kOk || base == kYellow) refreshCoreAdmin();
            else return osContinue;
        } else if (coreNav.page == CorePage::AccountDetails) {
            if (base == kRed) {
                if (coreSelectedItem())
                    coreNav.confirmation = CoreConfirmation::ToggleAccount;
            } else if (base == kGreen) {
                if (const auto *item = coreSelectedItem()) {
                    coreNav.editingName = item->name;
                    coreNav.page = CorePage::Rename;
                    coreNav.keyIndex = 0;
                    coreNav.uppercase = false;
                }
            } else return osContinue;
        } else if (coreNav.page == CorePage::DeviceDetails) {
            if (base == kRed) {
                if (const auto *item = coreSelectedItem()) {
                    if (!item->revoked)
                        coreNav.confirmation = CoreConfirmation::RevokeDevice;
                    else coreNotice = "Dieses Gerät ist bereits widerrufen";
                }
            } else return osContinue;
        } else return osContinue;
        draw();
        return osContinue;
    }

    void drawSettings()
    {
        if (coreNav.page != suiteosd::CorePage::None) {
            drawCoreAdmin();
            return;
        }
        fill(0, 0, 1599, 899, kBackground);
        fill(0, 0, 1599, 76, kSurface);
        print(33, 23, "VDR Suite", fontLarge, kText, 226);
        print(274, 23, "Einstellungen", fontLarge);
        print(1154, 27, "VDR + Suite", fontBody, kMuted);

        if (!settingsNav.detail) {
            print(160, 111, "Eine Oberfläche · Bestehende Konfigurationen",
                  fontBody, kMuted, 1160);
            for (int i = 0; i < suiteosd::SettingsNavigation::kCategories; ++i) {
                const int x = 159 + (i % 2) * 698;
                const int y = 183 + (i / 2) * 210;
                const bool focus = !nav.sideFocused && settingsNav.selected == i;
                panel(x, y, 661, 186, focus, focus ? kHighlight : kCardAlt);
                print(x + 28, y + 28, settingsTitle(i), fontLarge, kText, 598);
                print(x + 28, y + 83, settingsSubtitle(i), fontBody, kMuted, 598);
                print(x + 28, y + 138, settingsOwner(i), fontSmall,
                      focus ? kText : kFocus, 602);
            }
        } else {
            const int category = settingsNav.selected;
            print(164, 113, std::string("Einstellungen  /  ") +
                  settingsTitle(category), fontBody, kFocus, 1240);
            panel(152, 168, 1410, 641, false, kSurface);
            print(194, 196, settingsTitle(category), fontTitle, kText, 1200);
            print(194, 258, settingsOwner(category), fontBody, kMuted, 1100);

            switch (category) {
            case suiteosd::SettingsNavigation::Vdr:
                print(194, 329, "VDR verwaltet seine Einstellungen selbst.",
                      fontBody, kText, 1120);
                print(194, 368, "OSD, EPG, DVB, LNB, CAM, Aufnahmen, Wiedergabe und Plugins",
                      fontBody, kMuted, 1190);
                break;
            case suiteosd::SettingsNavigation::Suite:
                print(194, 327, "Backend-Informationen des verbundenen Core anzeigen.",
                      fontBody, kText, 1160);
                print(194, 368, "Gerät in VDR-Setup / Plugins / suiteosd koppeln.",
                      fontBody, kMuted, 1200);
                print(194, 418, "Core: " + std::string(gCoreUrl),
                      fontSmall, kFocus, 1160);
                break;
            case suiteosd::SettingsNavigation::Plugins: {
                print(194, 325, "Plugin-Einstellungen über das native VDR-Menü.",
                      fontBody, kText, 1160);
                print(194, 366, "Nach dem Öffnen: Einstellungen  >  Plugins auswählen.",
                      fontBody, kMuted, 1170);
                std::string installed;
                for (const char *name : {"tvscraper", "epgsearch", "web", "osdteletext"}) {
                    if (cPluginManager::GetPlugin(name)) {
                        if (!installed.empty()) installed += "  ·  ";
                        installed += name;
                    }
                }
                print(194, 414, "Installiert (Auswahl): " +
                      (installed.empty() ? "keine der vier geprüften Plugins" : installed),
                      fontSmall, kFocus, 1150);
                break;
            }
            case suiteosd::SettingsNavigation::Television:
                print(194, 327, "VDR-Suite-Design und Fernbedienungsnavigation.",
                      fontBody, kText, 1100);
                print(194, 366, "Die Live-TV-Vorschau nutzt die native Videoausgabe.",
                      fontBody, kMuted, 1130);
                print(194, 409, "Die VDR-Sprache und OSD-Grundeinstellungen bleiben bei VDR.",
                      fontSmall, kMuted, 1160);
                break;
            case suiteosd::SettingsNavigation::Accounts:
                print(194, 328, "Konten und Geräteberechtigungen im Webfrontend verwalten.",
                      fontBody, kText, 1150);
                print(194, 369, "Geräte koppeln: VDR-Setup / Plugins / suiteosd.",
                      fontBody, kMuted, 1170);
                print(194, 420, "Der Core prüft die bestehenden Geräteberechtigungen.",
                      fontSmall, kFocus, 1190);
                break;
            case suiteosd::SettingsNavigation::System:
                print(194, 325, std::string("Suite-OSD-Version: ") + VERSION,
                      fontBody, kText);
                print(194, 372, std::string("Kompiliert für VDR: ") + VDRVERSION,
                      fontBody, kText);
                print(194, 419, std::string("TVScraper: ") +
                      (cPluginManager::GetPlugin("tvscraper") ? "installiert" : "nicht geladen"),
                      fontBody, kMuted);
                print(194, 462, std::string("Epgsearch: ") +
                      (cPluginManager::GetPlugin("epgsearch") ? "installiert" : "nicht geladen"),
                      fontBody, kMuted);
                print(194, 514, "Backend-Status wird hier noch nicht aus Core gelesen.",
                      fontSmall, kFocus, 1170);
                break;
            }

            if (settingsNav.ActionCount() > 0) {
                for (int i = 0; i < settingsNav.ActionCount(); ++i) {
                    const int y = 512 + i * 94;
                    const bool selected = settingsNav.action == i && !nav.sideFocused;
                    panel(190, y, 1180, 69, selected, selected ? kHighlight : kCard);
                    std::string title;
                    if (category == suiteosd::SettingsNavigation::Vdr)
                        title = "VDR-Einstellungen öffnen";
                    else if (category == suiteosd::SettingsNavigation::Suite)
                        title = "Backend-Informationen anzeigen";
                    else if (category == suiteosd::SettingsNavigation::Accounts)
                        title = "Konten- und Geräteinformationen";
                    else if (category == suiteosd::SettingsNavigation::Plugins)
                        title = "VDR-Setup mit Plugin-Einstellungen öffnen";
                    else if (category == suiteosd::SettingsNavigation::Television)
                        title = i == 0 ?
                            std::string("Live-TV-Fenster in Aufnahmen: ") +
                                (gLivePreviewEnabled ? "Ein" : "Aus") :
                            "VDR-OSD und Spracheinstellungen öffnen";
                    print(218, y + 16, title, fontBody, kText, 1096);
                }
            } else
                print(194, 665, "Informationen · Weitere Änderungen im Suite-Webfrontend",
                      fontSmall, kFocus, 1180);
        }

        fill(16, 837, 1581, 893, kSurface);
        print(151, 852, "Pfeile: Navigation", fontSmall);
        print(518, 852, "OK: Öffnen / Ändern", fontSmall);
        print(992, 852, "Zurück: Übersicht / Home", fontSmall);
        if (!settingsNotice.empty()) {
            fill(155, 785, 1552, 833, kSurface);
            print(177, 795, settingsNotice, fontSmall, kFocus, 1280);
        }
        drawSidebar();
    }

    void openSettings()
    {
        photosActive = false;
        photoThumbnails.clear();
        if (recordingsActive)
            closeRecordingBrowser(); // restore scaled video before changing views
        timelineActive = false;
        recordingDetails = false;
        homeProgrammeDetails = false;
        settingsActive = true;
        settingsNotice.clear();
        coreAdmin.setOrigin(gCoreUrl);
        coreNav.page = suiteosd::CorePage::None;

        settingsNav.Open();
        nav.sideFocused = false;
    }

    bool toggleLivePreviewSetting()
    {
        cPlugin *owner = cPluginManager::GetPlugin("suiteosd");
        if (!owner) {
            settingsNotice = "VDR-Suite-Plugin-Konfiguration nicht verfügbar";
            return false;
        }
        const int previous = gLivePreviewEnabled;
        const int next = previous ? 0 : 1;
        // Reuse VDR's authoritative plugin section in setup.conf.
        owner->SetupStore("LivePreview", next);
        if (!Setup.Save()) {
            owner->SetupStore("LivePreview", previous);
            settingsNotice = "VDR konnte die Einstellung nicht speichern";
            return false;
        }
        gLivePreviewEnabled = next;
        settingsNotice = next ? "Live-TV-Vorschau eingeschaltet" :
                                "Live-TV-Vorschau ausgeschaltet";
        return true;
    }

    eOSState settingsKey(eKeys key)
    {
        if (coreNav.page != suiteosd::CorePage::None)
            return coreAdminKey(key);
        if (nav.sideFocused) {
            switch (key) {
            case kUp: nav.Move(suiteosd::Direction::Up, 1, 2, false); break;
            case kDown: nav.Move(suiteosd::Direction::Down, 1, 2, false); break;
            case kLeft:
            case kBack:
            case kRight: nav.sideFocused = false; break;
            case kOk: {
                const int dest = nav.sideIndex;
                nav.sideFocused = false;
                if (dest == 10) {
                    settingsNav.Open();
                } else if (dest == 0) {
                    settingsActive = false;
                } else {
                    settingsActive = false;
                    const eOSState state = action(suiteosd::Activation::Module);
                    if (state != osContinue) return state;
                }
                break;
            }
            default: return osContinue;
            }
        } else if (key == kBack) {
            if (!settingsNav.Back())
                settingsActive = false;
        } else if (key == kUp)
            settingsNav.Move(0, -1);
        else if (key == kDown)
            settingsNav.Move(0, 1);
        else if (key == kLeft) {
            if (!settingsNav.detail &&
                settingsNav.selected % suiteosd::SettingsNavigation::kColumns == 0) {
                nav.sideIndex = suiteosd::Navigation::kSettingsItem;
                nav.sideFocused = true;
            } else
                settingsNav.Move(-1, 0);
        } else if (key == kRight)
            settingsNav.Move(1, 0);
        else if (key == kOk) {
            const suiteosd::SettingsAction selected = settingsNav.Select();
            if (selected == suiteosd::SettingsAction::OpenVdrSetup ||
                selected == suiteosd::SettingsAction::OpenPluginSetup) {
                // VDR owns Setup and plugin setup pages. The public VDR OSD
                // API doesn't provide a direct link to its private submenus.
                // Never claim a direct plugin submenu jump.
                if (cRemote::Put(kSetup, true))
                    return osEnd;
                settingsNotice = "VDR-Einstellungen konnten nicht geöffnet werden";
            } else if (selected == suiteosd::SettingsAction::ToggleLivePreview)
                toggleLivePreviewSetting();
            else if (selected == suiteosd::SettingsAction::OpenCoreBackend)
                openCoreAdmin(suiteosd::CorePage::Backends);
            else if (selected == suiteosd::SettingsAction::OpenCoreAccounts)
                openCoreAdmin(suiteosd::CorePage::Accounts);
            else
                settingsNotice.clear();
        } else
            return osContinue;
        if (!settingsActive) {

            coreNav.page = suiteosd::CorePage::None;
        }
        draw();
        return osContinue;
    }

    // SuiteOSD only presents and navigates; image_next owns configured
    // sources, directory enumeration, decoding and the VDR photo player.
    cPlugin *imageNext() const
    {
        return cPluginManager::GetPlugin("image_next");
    }

    bool loadPhotoSources()
    {
        photoThumbnails.clear();
        imagenext::Browse request;
        cPlugin *provider = imageNext();
        if (!provider || !provider->Service(imagenext::kBrowse, &request) ||
            !request.success) {
            photoGallery.SetSources({});
            photoNotice = provider ? "image_next: Galerie-Service nicht verfügbar" :
                                     "image_next ist nicht installiert oder geladen";
            return false;
        }
        photoGallery.SetSources(std::move(request.sources));
        photoVisualCenter = 0.0f;
        photoAnimating = false;
        photoNotice.clear();
        if (photoGallery.sources.empty())
            photoNotice = "Keine Bildquellen konfiguriert (imagesources.conf)";
        else if (photoGallery.sources.size() == 1) {
            const int source = photoGallery.sources.front().index;
            photoGallery.OpenSource(source);
            return loadPhotoDirectory();
        }
        return true;
    }

    bool loadPhotoDirectory()
    {
        photoThumbnails.clear();
        imagenext::Browse request;
        request.source = photoGallery.source;
        request.directory = photoGallery.directory;
        cPlugin *provider = imageNext();
        if (!provider || !provider->Service(imagenext::kBrowse, &request) ||
            !request.success) {
            photoGallery.SetEntries({});
            photoNotice = request.error.empty() ? "Bilderordner nicht verfügbar" :
                                                request.error;
            return false;
        }
        photoGallery.SetEntries(std::move(request.entries));
        photoVisualCenter = 0.0f;
        photoAnimating = false;
        photoNotice = photoGallery.entries.empty() ? "Dieser Ordner enthält keine Bilder" : "";
        return true;
    }

    void openPhotoGallery()
    {

        settingsActive = false;
        if (recordingsActive) closeRecordingBrowser();
        timelineActive = false;
        timelineDetails = false;
        homeProgrammeDetails = false;
        recordingDetails = false;
        photosActive = true;
        photoInfoVisible = false;
        // The Home/recordings preview leaves a transparent video window in
        // the reused OSD. Restore the scale and cover the ENTIRE physical
        // output immediately, before image_next scans source directories.
        // Otherwise the live TV picture remains visible during a slow browse.
        restoreLivePreview();
        if (osd) {
            osd->DrawRectangle(0, 0, width - 1, height - 1, kBackground);
            flushHomeOsd();
        }
        photoGallery.SetView(gPhotoViewMode ? suiteosd::PhotoGallery::View::Carousel :
                                             suiteosd::PhotoGallery::View::Grid);
        nav.sideIndex = 8;
        nav.sideFocused = false;
        loadPhotoSources();
    }

    // Requests the visible bitmaps only. image_next returns not-ready
    // immediately and completes the load on its existing thumbnail worker.
    bool pollPhotoThumbnails()
    {
        cPlugin *provider = imageNext();
        if (!provider || photoGallery.InSources())
            return false;
        bool changed = false;
        const bool carousel = photoGallery.view == suiteosd::PhotoGallery::View::Carousel;
        const int first = carousel ?
            std::max(0, std::min(photoGallery.selected,
                                  int(std::floor(photoVisualCenter))) - 3) :
            photoGallery.firstVisible;
        const int last = carousel ?
            std::min(photoGallery.Count(),
                     std::max(photoGallery.selected, int(std::ceil(photoVisualCenter))) + 4) :
            std::min(photoGallery.Count(),
                     photoGallery.firstVisible + suiteosd::PhotoGallery::kVisible);
        for (int i = first; i < last; ++i) {
            const auto &item = photoGallery.entries[i];
            if (item.cover.empty()) continue;
            const std::string key = std::to_string(photoGallery.source) + ":" + item.cover;
            if (photoThumbnails.find(key) != photoThumbnails.end()) continue;
            imagenext::Thumbnail request;
            request.source = photoGallery.source;
            request.path = item.cover;
            request.maxWidth = std::min(896, std::max(1, X(carousel ? 720 : 760)));
            request.maxHeight = std::min(896, std::max(1, Y(carousel ? 450 : 310)));
            if (provider->Service(imagenext::kThumbnail, &request) && request.ready) {
                if (photoThumbnails.size() >= 20)
                    photoThumbnails.clear(); // bound the foreground ARGB copies
                photoThumbnails.emplace(key, std::move(request));
                changed = true;
            }
        }
        return changed;
    }

    eOSState playPhoto(bool slideshow)
    {
        const imagenext::Entry *selected = photoGallery.SelectedEntry();
        if (!selected || selected->directory)
            return osContinue;
        imagenext::Play request;
        request.source = photoGallery.source;
        request.path = selected->path;
        request.slideshow = slideshow;
        cPlugin *provider = imageNext();
        if (provider && provider->Service(imagenext::kPlay, &request) && request.started)
            return osEnd; // The existing image_next cControl now owns playback.
        photoNotice = "Bild konnte nicht mit image_next geöffnet werden";
        draw();
        return osContinue;
    }

    void advancePhotoCarousel()
    {
        if (!photoAnimating) return;
        const auto now = std::chrono::steady_clock::now();
        const float elapsed = float(std::chrono::duration_cast<
                                    std::chrono::milliseconds>(
                                    now - photoAnimationStart).count());
        const float t = std::clamp(elapsed / 220.0f, 0.0f, 1.0f);
        const float eased = t * t * (3.0f - 2.0f * t);
        photoVisualCenter = photoAnimationFrom +
                            (photoAnimationTo - photoAnimationFrom) * eased;
        if (t >= 1.0f) {
            photoVisualCenter = photoAnimationTo;
            photoAnimating = false;
            SetNeedsFastResponse(false);
        }
    }

    void startPhotoCarouselMove(int oldIndex)
    {
        if (oldIndex == photoGallery.selected) return;
        advancePhotoCarousel(); // a rapid second key continues smoothly
        photoAnimationFrom = photoVisualCenter;
        photoAnimationTo = float(photoGallery.selected);
        photoAnimationStart = std::chrono::steady_clock::now();
        photoLastFrame = photoAnimationStart;
        photoAnimating = true;
        SetNeedsFastResponse(true); // native animation frames only
    }

    // VDR's existing setup.conf is the only persistent preference owner.
    void togglePhotoView()
    {
        const int previous = gPhotoViewMode;
        const int next = previous ? 0 : 1;
        cPlugin *owner = cPluginManager::GetPlugin("suiteosd");
        if (!owner) {
            photoNotice = "SuiteOSD-Einstellungen nicht verfügbar";
            return;
        }
        owner->SetupStore("PhotoView", next);
        if (!Setup.Save()) {
            owner->SetupStore("PhotoView", previous);
            photoNotice = "Ansicht konnte nicht gespeichert werden";
            return;
        }
        gPhotoViewMode = next;
        photoGallery.SetView(next ? suiteosd::PhotoGallery::View::Carousel :
                                    suiteosd::PhotoGallery::View::Grid);
        photoThumbnails.clear();
        photoVisualCenter = float(photoGallery.selected);
        photoAnimating = false;
        photoNotice.clear();
    }

    eOSState photoKey(eKeys base)
    {
        const bool carousel =
            photoGallery.view == suiteosd::PhotoGallery::View::Carousel;
        if (base == kNone) {
            bool refresh = pollPhotoThumbnails();
            if (carousel && photoAnimating) {
                const auto now = std::chrono::steady_clock::now();
                if (now - photoLastFrame >= std::chrono::milliseconds(33)) {
                    photoLastFrame = now;
                    advancePhotoCarousel();
                    refresh = true;
                }
            }
            if (refresh) draw();
            return osContinue;
        }

        // The approved gallery is fullscreen: no permanent left-hand sidebar.
        if (nav.sideFocused)
            nav.sideFocused = false;

        if (base != kLeft && base != kRight) {
            photoAnimating = false;
            photoVisualCenter = float(photoGallery.selected);
            SetNeedsFastResponse(false);
        }
        if (base == k1) {
            togglePhotoView();
        } else if (base == kBack || base == kBlue) {
            if (!photoGallery.Back()) {
                photosActive = false;
                photoThumbnails.clear();
                nav.section = 0;
            } else if (photoGallery.InSources()) {
                imagenext::Browse sources;
                cPlugin *provider = imageNext();
                if (provider && provider->Service(imagenext::kBrowse, &sources) &&
                    sources.success)
                    photoGallery.SetSources(std::move(sources.sources));
            } else {
                loadPhotoDirectory();
            }
            photoThumbnails.clear();
            photoVisualCenter = float(photoGallery.selected);
            photoAnimating = false;
            photoInfoVisible = false;
        } else if (base == kLeft || base == kRight) {
            const int previous = photoGallery.selected;
            if (carousel) {
                photoGallery.MoveCarousel(base == kLeft ? -1 : 1);
                startPhotoCarouselMove(previous);
            } else {
                photoGallery.Move(base == kLeft ? -1 : 1, 0);
            }
        } else if (base == kUp || base == kDown) {
            if (!carousel)
                photoGallery.Move(0, base == kUp ? -1 : 1);
            else
                return osContinue;
        } else if (base == kChanUp || base == kChanDn) {
            if (carousel) {
                photoGallery.MoveCarousel(base == kChanUp ? 5 : -5);
                photoVisualCenter = float(photoGallery.selected);
                photoAnimating = false;
            } else {
                photoGallery.Page(base == kChanUp ? 1 : -1);
            }
        } else if (base == k0) {
            if (photoGallery.InSources())
                loadPhotoSources();
            else
                loadPhotoDirectory();
            photoVisualCenter = float(photoGallery.selected);
            photoAnimating = false;
        } else if (base == kYellow || base == kInfo) {
            photoInfoVisible = !photoInfoVisible;
        } else if (base == kOk || base == kRed || base == kGreen) {
            if (photoGallery.InSources()) {
                const auto *source = photoGallery.SelectedSource();
                if (source) {
                    photoGallery.OpenSource(source->index);
                    loadPhotoDirectory();
                }
            } else {
                const auto *entry = photoGallery.SelectedEntry();
                if (entry && entry->directory) {
                    photoGallery.OpenDirectory(entry->path);
                    loadPhotoDirectory();
                } else if (entry) {
                    return playPhoto(base == kGreen);
                }
            }
            photoVisualCenter = float(photoGallery.selected);
            photoAnimating = false;
            photoInfoVisible = false;
        } else {
            return osContinue;
        }
        draw();
        return osContinue;
    }

    std::string photoFolderTitle() const
    {
        if (photoGallery.InSources())
            return "Bildquellen";
        std::string source = "Bilder";
        for (const auto &item : photoGallery.sources) {
            if (item.index == photoGallery.source) {
                source = item.title;
                break;
            }
        }
        return photoGallery.directory.empty() ?
               source : source + " / " + photoGallery.directory;
    }

    // The gallery uses one opaque native canvas. The ARGB layers never
    // replace layer-0 pixels on the output device directly.
    void photoComposite(cPixmapMemory &canvas,int x,int y,
                        const suiteosd::CarouselBitmap &bitmap)
    {
        if (!bitmap.valid()) return;
        const cRect rect(0,0,bitmap.width,bitmap.height);
        cPixmapMemory layer(1,rect);
        const cImage image(cSize(bitmap.width,bitmap.height),bitmap.argb.data());
        layer.DrawImage(cPoint(0,0),image);
        canvas.Render(&layer,rect,cPoint(x,y));
    }

    void photoPanel(cPixmapMemory &canvas,int x,int y,int w,int h,int radius,
                    tColor color,tColor rim=0,int border=0,int halo=0)
    {
        const int pad=halo?std::max(1,Y(halo)):0;
        const auto patch=suiteosd::PhotoPanel(std::max(1,X(w)),std::max(1,Y(h)),
            float(Y(radius)),color,rim,float(border?std::max(1,Y(border)):0),pad);
        photoComposite(canvas,X(x)-pad,Y(y)-pad,patch);
    }

    void photoText(cPixmapMemory &canvas,int x,int y,int w,
                   const std::string &s,const cFont *font,tColor color,bool center=false)
    {
        if (!font || s.empty() || w<=0) return;
        const int left=X(x), avail=X(w);
        const int dx=center?std::max(0,(avail-font->Width(s.c_str()))/2):0;
        canvas.DrawText(cPoint(left+dx,Y(y)),s.c_str(),color,clrTransparent,font,
                        std::max(1,avail-dx));
    }

    void photoCard(cPixmapMemory &canvas,int index,const suiteosd::CarouselSlot &slot,
                   bool focus,bool carousel)
    {
        std::string name,cover;
        bool folder=true;
        if (photoGallery.InSources()) name=photoGallery.sources[index].title;
        else {
            const auto &item=photoGallery.entries[index];
            name=item.name;cover=item.cover;folder=item.directory;
        }
        const int x=slot.x,y=slot.y,w=slot.width,h=slot.height;
        const int pw=std::max(1,X(w)),ph=std::max(1,Y(h));
        const float radius=float(std::max(1,Y(focus?25:18)));
        const float rim=float(std::max(1,Y(focus?3:1)));
        const tColor edge=focus?kFocus:kLine;
        // A crisp outline identifies the active photo, without an exterior halo.
        const auto found=cover.empty()?photoThumbnails.end():photoThumbnails.find(
            std::to_string(photoGallery.source)+":"+cover);
        const uint32_t placeholder=kCard;
        const bool loaded=found!=photoThumbnails.end()&&found->second.ready&&
            !found->second.argb.empty();
        const auto picture=loaded?suiteosd::WarpCarousel(found->second.argb.data(),
            found->second.width,found->second.height,pw,ph,slot.side,slot.inset,
            slot.opacity,radius,rim,edge):
            suiteosd::WarpCarousel(&placeholder,1,1,pw,ph,slot.side,slot.inset,
                slot.opacity,radius,rim,edge);
        if(carousel&&picture.valid()){
            const auto mirror=suiteosd::ReflectCarousel(picture,std::max(1,Y(focus?108:78)));
            photoComposite(canvas,X(x),Y(y)+ph+Y(9),mirror);
        }
        photoComposite(canvas,X(x),Y(y),picture);
        if(!loaded)
            photoText(canvas,x+12,y+h/2-16,w-24,folder?"ORDNER":"FOTO",
                      fontLarge,kMuted,true);
        // Photos are the content; only the selected file needs its filename.
        // Folder names stay visible so remote navigation remains meaningful.
        if((focus||folder)&&(!carousel||slot.inset<0.025f)){
            const int labelH=focus?48:38;
            photoPanel(canvas,x+6,y+h-labelH-6,w-12,labelH,13,0xE0101626U);
            photoText(canvas,x+14,y+h-labelH+3,w-28,name,
                      focus?fontBody:fontSmall,kText,true);
        }
    }

    void drawPhotoCarousel(cPixmapMemory &canvas)
    {
        const float centre=photoVisualCenter;
        std::vector<int> visible;
        const int first=std::max(0,int(std::floor(centre))-3);
        const int last=std::min(photoGallery.Count(),int(std::ceil(centre))+4);
        for(int i=first;i<last;++i)
            if(std::fabs(float(i)-centre)<=2.22f)visible.push_back(i);
        std::stable_sort(visible.begin(),visible.end(),[centre](int a,int b){
            return std::fabs(float(a)-centre)>std::fabs(float(b)-centre);
        });
        for(int index:visible){
            const auto slot=suiteosd::CarouselGeometry(float(index)-centre);
            photoCard(canvas,index,slot,std::fabs(float(index)-centre)<0.5f,true);
        }
        if(photoGallery.Count()){
            photoText(canvas,420,646,760,"<   "+std::to_string(photoGallery.selected+1)+
                " / "+std::to_string(photoGallery.Count())+"   >",fontLarge,kText,true);
            const int dots=std::min(9,photoGallery.Count());
            const int firstDot=std::clamp(photoGallery.selected-dots/2,0,photoGallery.Count()-dots);
            for(int i=0;i<dots;++i){
                const bool active=firstDot+i==photoGallery.selected;
                photoPanel(canvas,800-dots*18+i*36+11,708,13,13,4,
                    active?kFocus:kLine,0,0,0);
            }
        }
    }

    void drawPhotoGrid(cPixmapMemory &canvas)
    {
        const int start=photoGallery.firstVisible;
        const int count=std::min(photoGallery.Count()-start,suiteosd::PhotoGallery::kVisible);
        // Paint the focus last so its slight enlargement floats over adjacent
        // tiles without shifting their positions or the D-pad selection.
        for(int pass=0;pass<2;++pass)for(int cell=0;cell<count;++cell){
            const int index=start+cell;
            const bool focus=index==photoGallery.selected;
            if(focus!=(pass==1))continue;
            const int column=suiteosd::PhotoGallery::GridStart(cell,count);
            const int span=suiteosd::PhotoGallery::GridSpan(cell,count);
            suiteosd::CarouselSlot slot;
            slot.x=52+column*380;slot.y=194+(cell/4)*304;
            slot.width=span*380-24;slot.height=270;
            if(focus){slot.x-=9;slot.y-=8;slot.width+=18;slot.height+=16;}
            photoCard(canvas,index,slot,focus,false);
        }
    }

    void drawPhotoGallery()
    {
        // One cached opaque background and one composed frame. This also
        // keeps the carousel's reflection and rounded grid free of live TV.
        if(!photoBackdrop.valid()||photoBackdrop.width!=width||photoBackdrop.height!=height)
            photoBackdrop=suiteosd::PhotoBackdrop(width,height);
        if(!photoBackdrop.valid())return;
        cPixmapMemory canvas(0,cRect(0,0,width,height));
        const cImage background(cSize(width,height),photoBackdrop.argb.data());
        canvas.DrawImage(cPoint(0,0),background);
        canvas.DrawRectangle(cRect(X(27),Y(82),X(1546),std::max(1,Y(1))),kLine);
        canvas.DrawRectangle(cRect(X(265),Y(26),std::max(1,X(1)),Y(30)),kLine);
        photoText(canvas,52,22,208,"VDR Suite",fontCinemaBrand,kText);
        photoText(canvas,315,22,300,"Bilder",fontCinemaBrand,kFocus);
        photoText(canvas,1380,22,166,formatTime(time(nullptr)),fontCinemaBrand,kText,true);
        photoText(canvas,52,108,1496,photoFolderTitle(),fontCinemaBrand,kText);

        const bool carousel=photoGallery.view==suiteosd::PhotoGallery::View::Carousel;
        if(carousel)drawPhotoCarousel(canvas);else drawPhotoGrid(canvas);
        if(!photoGallery.Count()&&photoNotice.empty())
            photoText(canvas,200,420,1200,"Dieser Ordner enthält keine Bilder",fontLarge,kMuted,true);

        // Shared rounded action bar matching both approved designs.
        photoPanel(canvas,26,792,1548,78,28,kSurface,kLine,1);
        for(int x:{298,604,854,1240})
            canvas.DrawRectangle(cRect(X(x),Y(814),std::max(1,X(1)),Y(32)),kLine);
        photoPanel(canvas,72,812,60,38,10,0xFFF12449U);
        photoText(canvas,72,816,60,"OK",fontBody,kText,true);
        photoText(canvas,148,816,145,"Vollbild",fontBody,kText);
        photoPanel(canvas,364,812,55,38,10,0xFF09C753U);
        photoText(canvas,364,816,55,">",fontBody,kText,true);
        photoText(canvas,435,816,160,"Diashow",fontBody,kText);
        photoPanel(canvas,668,812,53,38,10,0xFFFFC619U);
        photoText(canvas,668,816,53,"i",fontBody,kBackground,true);
        photoText(canvas,738,816,110,"Info",fontBody,kText);
        photoPanel(canvas,916,812,55,38,10,kFocus);
        photoText(canvas,916,816,55,"1",fontBody,kBackground,true);
        photoText(canvas,989,816,240,carousel?"Raster wählen":"Karussell wählen",fontBody,kText);
        photoText(canvas,1260,816,285,"Zurück: Ordner",fontBody,kFocus,true);

        if(photoInfoVisible){
            const auto *entry=photoGallery.SelectedEntry();
            if(entry){
                photoPanel(canvas,188,741,1224,43,12,kSurface);
                photoText(canvas,210,749,1180,entry->path,fontSmall,kText,true);
            }
        }
        if(!photoNotice.empty()){
            photoPanel(canvas,160,741,1280,43,12,kSurface);
            photoText(canvas,182,749,1236,photoNotice,fontSmall,kFocus,true);
        }
        const cImage frame(cSize(width,height),reinterpret_cast<const tColor *>(canvas.Data()));
        osd->DrawImage(cPoint(0,0),frame);
    }

    // Resolve exact native IDs in the existing local VDR recording list.
    bool resolveSearchRecording(const suiteosd::CoreSearchRecording &row, Recording &out)
    {
        if (row.backendId != "default" || row.nativeId.empty()) return false;
        LOCK_RECORDINGS_READ;
        const cRecording *rec = Recordings ? Recordings->GetByName(row.nativeId.c_str()) : nullptr;
        if (!rec) return false;
        out = Recording{};
        out.fileName = rec->FileName() ? rec->FileName() : "";
        out.title = rec->Name() ? rec->Name() : "";
        const cString base = rec->BaseName();
        out.baseName = *base ? *base : out.title;
        out.start = rec->Start();
        out.time = formatTime(out.start);
        if (rec->Info() && rec->Info()->Description()) out.description = rec->Info()->Description();
        return !out.fileName.empty();
    }

    void clearSearchPublic()
    {
        clearSearchEpgArtwork();
        searchPublicCancel->store(true);
        nativeHome.retireDetail(std::move(searchPublicArtJob));
        nativeHome.retireDetail(std::move(searchPublicPortraitJob));
        searchPublicCancel=std::make_shared<std::atomic<bool>>(false);
        searchPublicRow={};searchPublicOrigin.clear();searchPublicProfile.clear();
        searchPublicCast.Close();searchPublicArt={};searchPublicPortraits.clear();
        searchPublicDenied=false;
    }

    void requestSearchPublicArtwork()
    {
        if(searchPublicArt.artworkAttempted||searchPublicRow.id.empty()||searchPublicDenied)return;
        searchPublicArt.artworkAttempted=true;
        const auto row=searchPublicRow;
        const auto origin=searchPublicOrigin,profile=searchPublicProfile;
        const auto poster=searchEvent.posterArtworkId,fanart=searchEvent.fanartArtworkId;
        const auto cancel=searchPublicCancel;
        const int pw=std::min(1024,X(262)),ph=std::min(1024,Y(402)),
            fw=std::min(1024,X(1050)),fh=std::min(1024,Y(500));
        try{
            searchPublicArtJob=suiteosd::dispatchAsync("search_public_art_submit",
                [row,origin,profile,poster,fanart,cancel,pw,ph,fw,fh]{
                    RecordingDetailImage result;
                    result.artworkAttempted=result.artworkComplete=true;
                    suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                    if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
                    result.posterArtworkId=poster;result.fanartArtworkId=fanart;
                    result.canonical=true;
                    if(readCanonicalImages(client,row,result,pw,ph,fw,fh,false,cancel)){
                        result={};result.artworkAttempted=result.artworkComplete=true;
                        result.status="Artwork nicht autorisiert";
                    }
                    return result;
                },cancel);
        }catch(const std::exception &){searchPublicArt.artworkComplete=true;}
    }

    void requestSearchPublicPortrait()
    {
        if(!searchPublicArt.artworkComplete||searchPublicPortraitJob.valid()||
           searchPublicRow.id.empty()||searchPublicDenied)return;
        const auto &people=searchEvent.recordingMetadata.people;
        const int end=std::min(int(people.size()),searchPublicCast.first+suiteosd::CreditNavigation::visible);
        std::set<std::string> visible;
        for(int i=searchPublicCast.first;i<end;++i)
            if(!people[i].portraitArtworkId.empty())visible.insert("api:"+people[i].portraitArtworkId);
        for(int i=searchPublicCast.first;i<end;++i){
            const auto id=people[i].portraitArtworkId,key="api:"+id;
            if(id.empty()||searchPublicPortraits.count(key))continue;
            if(searchPublicPortraits.size()>=24)
                for(auto it=searchPublicPortraits.begin();it!=searchPublicPortraits.end();++it)
                    if(!visible.count(it->first)){searchPublicPortraits.erase(it);break;}
            const auto cancel=searchPublicCancel;
            const int w=std::min(1024,X(88)),h=std::min(1024,Y(126));
            try{
                searchPublicPortraitJob=suiteosd::dispatchAsync("search_public_portrait_submit",
                    [key,id,row=searchPublicRow,origin=searchPublicOrigin,profile=searchPublicProfile,cancel,w,h]{
                        return readRecordingPortrait(0,key,id,row,origin,profile,cancel,w,h);
                    },cancel);
            }catch(const std::exception &){searchPublicPortraits[key]={};}
            break;
        }
    }

    bool finishSearchPublicArtwork()
    {
        bool changed=false;
        if(searchPublicArtJob.valid()&&searchPublicArtJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                searchPublicArt=searchPublicArtJob.get();
                if(!searchPublicArt.status.empty()){
                    searchPublicDenied=true;searchPublicPortraits.clear();
                    searchNotice=searchPublicArt.status;
                    // Same authorization-denial disposition as the native detail reader,
                    // but there is no verified local recording to fall back to here.
                    searchEvent={};searchPublicCast.Close();
                }
            }catch(const std::exception &){searchPublicArt.artworkComplete=true;}
            changed=true;
        }
        if(searchPublicPortraitJob.valid()&&searchPublicPortraitJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            try{
                auto result=searchPublicPortraitJob.get();
                if(result.denied){searchPublicDenied=true;searchPublicPortraits.clear();}
                else searchPublicPortraits[result.key]=std::move(result.image);
            }catch(const std::exception &){searchPublicDenied=true;}
            changed=true;
        }
        return changed;
    }

    void clearSearchThumbnails()
    {
        searchThumbCancel->store(true);
        nativeHome.retireDetail(std::move(searchThumbJob));
        searchThumbCancel=std::make_shared<std::atomic<bool>>(false);
        searchThumbs.clear();
    }
    void invalidateSearchRead()
    {
        clearSearchThumbnails();
        ++searchGeneration;
        searchQueued=false;
    }
    void launchSearchRead()
    {
        if(searchJob.valid()||!searchQueued)return;
        auto request=std::move(pendingSearch);
        searchQueued=false;
        try {
            searchJob=suiteosd::dispatchAsync("search_submit",[request=std::move(request)]{
                SearchReadback result;
                result.request=request;
                suiteosd::CoreAdminClient client(request.origin);
                suiteosd::DeviceCredential credential;
                if(!suiteosd::loadDeviceProfile(request.profile,client.origin(),credential)||
                   !client.setDeviceCredential(credential)){
                    result.status={false,0,"Keine Geräteanmeldung – Kopplung in den Plugin-Einstellungen prüfen"};
                }else if(request.detail){
                    if(request.home&&!request.recording.nativeMatchProof.empty())
                        result.status=client.resolveHomeRecording(request.recording,request.nativeNames,result.detail,result.nativeId);
                    else{
                        result.status=client.publicRecordingDetail(request.recording,result.detail,true);
                        if(result.status.ok)result.nativeId=suiteosd::matchNativeRecording(
                            request.recording,result.detail.nativeMatchProof,request.nativeNames);
                    }
                }else if(request.people||request.namedPerson){
                    result.status=client.publicPeopleSearch("default",request.query,
                        suiteosd::SearchNavigation::pageSize,request.offset,result.results,!request.namedPerson);
                }else{
                    result.status=client.publicSearch("default",request.query,request.epg,
                        suiteosd::SearchNavigation::pageSize,request.offset,result.results);
                }
                return result;
            },detailCancel);
        }catch(const std::exception &){
            searchNotice="Suchauftrag konnte nicht gestartet werden";
        }
    }
    void queueSearchRead(SearchRead request)
    {
        request.origin=gCoreUrl;
        request.profile=deviceProfilePath();
        request.generation=++searchGeneration;
        request.recordingRevision=nativeHome.recordingRevision();request.profileRevision=gProfileRevision.load();
        if(request.detail){
            request.nativeNames.reserve(data.recordings.size());
            for(const auto &rec:data.recordings)request.nativeNames.push_back(rec.fileName);
        }
        pendingSearch=std::move(request);
        searchQueued=true;
        searchNotice=pendingSearch.detail?"Aufnahmedetails werden geladen …":"Suche läuft …";
        launchSearchRead();
    }
    bool finishSearchRead()
    {
        if(!searchJob.valid()||searchJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
            return false;
        bool redraw=false;
        try {
            auto result=searchJob.get();
            if(result.request.home&&homeDetailPending&&result.request.generation==searchGeneration){
                homeDetailPending=false;
                if(result.request.recordingRevision!=nativeHome.recordingRevision()||
                   result.request.profileRevision!=gProfileRevision.load()){
                    notice="Aufnahmen wurden aktualisiert – bitte erneut öffnen";
                }else if(result.status.ok&&!result.nativeId.empty()){
                    suiteosd::CoreHomeCard card;
                    card.recording=result.request.recording;card.recording.nativeId=result.nativeId;
                    card.position=result.request.position;
                    openHomeRecording(card,result.request.resume,result.request.history);
                }else notice=result.status.ok?"Aufnahme konnte nicht exakt dem lokalen VDR zugeordnet werden":
                    "HTTP "+std::to_string(result.status.http)+" · "+result.status.message;
                redraw=true;
            }else if(searchActive&&result.request.generation==searchGeneration&&
               searchNav.page==suiteosd::SearchPage::Results){
                if(result.request.detail&&result.request.selected!=searchNav.selected){
                    searchNotice.clear();
                }else if(result.status.ok){
                    searchNotice.clear();
                    if(result.request.detail){
                        auto row=result.request.recording;row.nativeId=result.nativeId;
                        if(resolveSearchRecording(row,searchRecording)){
                            detailRows[searchRecording.fileName]=row;
                            detailCastNav.Close();detailScroll=0;searchNav.page=suiteosd::SearchPage::Recording;
                        }else{
                            clearSearchPublic();
                            searchEvent=std::move(result.detail);
                            searchPublicRow=row;
                            searchPublicOrigin=result.request.origin;searchPublicProfile=result.request.profile;
                            searchNav.OpenPublicRecording();
                        }
                    }else{
                        globalSearch=std::move(result.results);
                        searchNotice=result.status.message;
                    }
                }else{
                    // Preserve the server reason code rather than guessing missing grants.
                    searchNotice=result.status.http>0?
                        "HTTP "+std::to_string(result.status.http)+" · "+result.status.message:
                        result.status.message;
                    if(searchNotice.empty())searchNotice="Suche fehlgeschlagen";
                }
                redraw=true;
            }
        }catch(const std::exception &){
            if(searchActive&&!searchQueued&&searchNav.page==suiteosd::SearchPage::Results){
                searchNotice="Suchantwort konnte nicht verarbeitet werden";
                redraw=true;
            }
        }
        launchSearchRead();
        return redraw;
    }
    bool localVideoSearchActive()const{
        return searchActive&&searchNav.page==suiteosd::SearchPage::Results&&searchNav.tab==suiteosd::SearchTab::Videos;
    }
    bool searchVideosCurrent()const{
        return searchVideoSource==videoDirectory()&&searchVideoQuery==searchNav.query;
    }
    void clearLocalVideoSearch(){
        searchVideoCancel->store(true);
        nativeHome.retireDetail(std::move(searchVideoJob));
        searchVideoCancel=std::make_shared<std::atomic<bool>>(false);
        searchVideos={};searchVideoAttempted=false;searchVideoSource.clear();searchVideoQuery.clear();
        searchVideoRestoreKey.clear();
    }
    const suiteosd::VideoEntry *searchVideoAt(int index)const{
        if(!searchVideosCurrent()||index<0||searchNav.offset<0)return nullptr;
        const auto i=std::size_t(searchNav.offset)+std::size_t(index);
        return i<searchVideos.matches.size()?&searchVideos.matches[i]:nullptr;
    }
    std::vector<suiteosd::VideoEntry> searchVideoDemand()const{
        std::vector<suiteosd::VideoEntry> entries;
        if(!localVideoSearchActive())return entries;
        for(int i=searchNav.First();i<searchNav.First()+suiteosd::SearchNavigation::visibleRows;++i){
            if(const auto *entry=searchVideoAt(i))entries.push_back(*entry);
        }
        return entries;
    }
    void startLocalVideoSearch(){
        if(!searchVideosCurrent()){
            auto restore=std::move(searchVideoRestoreKey);
            clearLocalVideoSearch();searchVideoRestoreKey=std::move(restore);
            searchVideoSource=videoDirectory();searchVideoQuery=searchNav.query;
        }
        if(searchVideoJob.valid()){searchNotice="Videothek wird durchsucht …";return;}
        if(searchVideoAttempted){
            searchNotice=searchVideos.available?"":"Videoverzeichnis nicht verfügbar";
            return;
        }
        searchVideoAttempted=true;
        const auto source=searchVideoSource,query=searchVideoQuery;
        const auto cancel=searchVideoCancel;
        searchNotice="Videothek wird durchsucht …";
        try{
            searchVideoJob=suiteosd::dispatchAsync("search_local_video",[source,query,cancel]{
                return suiteosd::ReadVideoSearch(source,query,[&]{return cancel->load();});
            },cancel);
        }catch(...){searchNotice="Videothek konnte nicht durchsucht werden";}
    }
    bool finishLocalVideoSearch(){
        if(!searchVideoJob.valid()||searchVideoJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=searchVideoJob.get();
            if(result.cancelled||searchVideoSource!=videoDirectory()){searchVideoAttempted=false;return false;}
            searchVideos=std::move(result);
        }catch(...){
            searchVideos={};
        }
        if(!localVideoSearchActive()||!searchVideosCurrent())return false;
        searchNotice=searchVideos.available?"":"Videoverzeichnis nicht verfügbar";
        const int restored=searchVideos.restoreIndex(searchVideoRestoreKey);
        if(restored>=0){
            searchNav.offset=restored/suiteosd::SearchNavigation::pageSize*suiteosd::SearchNavigation::pageSize;
            searchNav.selected=restored-searchNav.offset;
        }else{
            if(!searchVideoRestoreKey.empty()&&searchVideos.available)
                searchNotice="Die zuvor gewählte Datei ist nicht mehr vorhanden";
            const int last=std::max(0,int(searchVideos.matches.size())-1);
            searchNav.offset=std::clamp(searchNav.offset,0,last/suiteosd::SearchNavigation::pageSize*suiteosd::SearchNavigation::pageSize);
            searchNav.Move(0,searchCount());
        }
        searchVideoRestoreKey.clear();
        return true;
    }
    bool playSearchVideo(const suiteosd::VideoEntry &entry){
        suiteosd::VideoBrowser browser;
        if(searchVideosCurrent()&&browser.Open(searchVideoSource)&&browser.SelectVideoParent(entry)&&
           launchLocalVideo(entry,false,&browser)){
            videoBrowserReturn.fromSearch=true;
            videoBrowserReturn.searchQuery=searchNav.query;
            videoBrowserReturn.searchOffset=searchNav.offset;
            return true;
        }
        searchNotice="Datei nicht mehr verfügbar oder Wiedergabe fehlgeschlagen";
        return false;
    }
    void fetchSearch()
    {
        invalidateSearchRead();
        searchNotice.clear();
        searchNav.page=suiteosd::SearchPage::Results;
        if(localVideoSearchActive()){
            if(!searchVideoAttempted||seenVideoBookmarkRevision!=videoBookmarkRevision)refreshVideoBookmarks();
            startLocalVideoSearch();
            return;
        }
        personSearch={};
        globalSearch={};
        SearchRead request;
        request.query=searchNav.query;
        request.offset=searchNav.offset;
        request.epg=searchNav.tab==suiteosd::SearchTab::Epg;
        request.people=searchNav.tab==suiteosd::SearchTab::People;
        request.namedPerson=searchNav.person;
        queueSearchRead(std::move(request));
    }

    void switchPersonSearchTab(suiteosd::SearchTab target)
    {
        if(!searchNav.SelectPersonTab(target))return;
        clearSearchPublic();detailCastNav.Close();
        // Both result pages were loaded on entry. Reuse an authorized first
        // page immediately; otherwise request the first page of both domains.
        // An in-flight detail must not reopen the previous domain.
        const bool reuse=globalSearch.query==searchNav.query&&globalSearch.offset==0&&
            globalSearch.recordingsReady&&globalSearch.epgReady;
        if(reuse){invalidateSearchRead();searchNotice.clear();}
        else fetchSearch();
    }

    void openSearch(const std::string &person = "")
    {
        if (!searchActive) {
            clearLocalVideoSearch();
            searchOriginCast = detailCastNav;
            searchOriginScroll = detailScroll;
            searchHistory.clear();
        } else {
            searchHistory.push_back({searchNav, personSearch, globalSearch,
                 searchRecording, searchEvent, detailCastNav, detailScroll, searchNotice,
                 searchPublicRow,searchPublicOrigin,searchPublicProfile,searchPublicCast});
        }
        clearSearchPublic();
        invalidateSearchRead();
        searchActive = true;
        detailCastNav.Close();
        searchNav.Open(person);
        personSearch = {};
        globalSearch = {};
        searchNotice.clear();
        if (!person.empty()) fetchSearch();
    }

    void closeSearch()
    {
        clearSearchPublic();
        invalidateSearchRead();
        if (!searchHistory.empty()) {
            auto frame = std::move(searchHistory.back());
            searchHistory.pop_back();
            searchNav = std::move(frame.nav);
            personSearch = std::move(frame.person);
            globalSearch = std::move(frame.global);
            searchRecording = std::move(frame.recording);
            searchEvent = std::move(frame.event);
            detailCastNav = frame.cast;
            detailScroll = frame.scroll;
            searchNotice = std::move(frame.notice);
            searchPublicRow=std::move(frame.publicRow);
            searchPublicOrigin=std::move(frame.publicOrigin);searchPublicProfile=std::move(frame.publicProfile);
            searchPublicCast=frame.publicCast;
        } else {
            clearLocalVideoSearch();
            searchActive = false;
            if(nav.section>=3)loadHomeRail(nav.section);
            nav.KeepVisible(suiteosd::Navigation::kHomeVisibleCards,count(nav.section));
            detailCastNav = searchOriginCast;
            detailScroll = searchOriginScroll;
        }
    }

    const std::vector<suiteosd::CoreSearchRecording> &searchRecordings() const
    {
        return globalSearch.recordings;
    }
    int searchCount() const
    {
        switch (searchNav.tab) {
        case suiteosd::SearchTab::Recordings: return int(searchRecordings().size());
        case suiteosd::SearchTab::Epg: return int(globalSearch.epg.size());
        case suiteosd::SearchTab::People: return int(globalSearch.people.size());
        case suiteosd::SearchTab::Videos:
            return searchVideosCurrent()?int(std::min(std::size_t(suiteosd::SearchNavigation::pageSize),
                searchVideos.matches.size()-std::min(searchVideos.matches.size(),std::size_t(std::max(0,searchNav.offset))))):0;
        }
        return 0;
    }
    bool searchHasMore() const
    {
        switch (searchNav.tab) {
        case suiteosd::SearchTab::Recordings:
            return globalSearch.recordingHasMore;
        case suiteosd::SearchTab::Epg: return globalSearch.epgHasMore;
        case suiteosd::SearchTab::People:
            return globalSearch.recordingHasMore || globalSearch.epgHasMore;
        case suiteosd::SearchTab::Videos:
            return searchVideosCurrent()&&std::size_t(searchNav.offset)+suiteosd::SearchNavigation::pageSize<searchVideos.matches.size();
        }
        return false;
    }

    SearchThumbnailTarget searchThumbnailTarget(int index) const
    {
        using suiteosd::SearchTab;
        SearchThumbnailTarget target;
        if(index<0||index>=searchCount()||searchNav.tab==SearchTab::Videos)return target;
        if(searchNav.tab==SearchTab::Recordings){
            const auto &row=globalSearch.recordings[index];
            if(row.preferredArtworkId.empty()&&!row.artworkAvailable)return target;
            target.recording=row;
        }else if(searchNav.tab==SearchTab::Epg){
            const auto &row=globalSearch.epg[index];
            if(!row.artworkAvailable)return target;
            target.event=true;target.epg=row;
            target.key="epg\n"+row.backendId+"\n"+row.channelId+"\n"+row.eventId+"\n"+row.startTime;
            return target;
        }else{
            const auto &person=globalSearch.people[index];
            if(person.portraitRecordingId.empty()||person.portraitArtworkId.empty())return target;
            target.recording.backendId=globalSearch.backendId;
            target.recording.id=person.portraitRecordingId;
            target.recording.preferredArtworkId=person.portraitArtworkId;
        }
        const auto &row=target.recording;
        if(row.id.empty()||row.backendId.empty())return {};
        target.key="rec\n"+row.backendId+"\n"+row.id+"\n"+row.preferredArtworkId;
        return target;
    }

    void requestSearchThumbnail()
    {
        if(!searchActive||searchNav.page!=suiteosd::SearchPage::Results||searchThumbJob.valid())return;
        SearchThumbnailTarget target;
        const int first=searchNav.First();
        const int count=std::max(0,std::min(suiteosd::SearchNavigation::visibleRows,searchCount()-first));
        suiteosd::HomeFocusedFirst(first,count,searchNav.selected,[&](int i){
            if(!target.key.empty())return;
            auto next=searchThumbnailTarget(i);
            if(!next.key.empty()&&!searchThumbs.count(next.key))target=std::move(next);
        });
        if(target.key.empty())return;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const auto cancel=searchThumbCancel;
        const int w=std::min(1024,X(96)),h=std::min(1024,Y(65));
        const auto key=target.key;
        try{
            searchThumbJob=suiteosd::dispatchAsync("search_thumb",[target=std::move(target),origin,profile,cancel,w,h]{
                SearchThumbnailReadback result;result.key=target.key;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
                std::string bytes;
                const auto status=target.event?client.publicEpgArtwork(target.epg,bytes,true):
                    client.publicRecordingArtwork(target.recording,bytes,nullptr,{},nullptr,{},true,target.recording.preferredArtworkId);
                if(status.ok&&!bytes.empty()&&!cancel->load())
                    result.image=suiteosd::LoadArtworkBytes(bytes,w,h);
                return result;
            },cancel);
        }catch(const std::exception &){searchThumbs.emplace(key,suiteosd::Artwork{});}
    }

    bool finishSearchThumbnail()
    {
        if(!searchThumbJob.valid()||searchThumbJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        try{
            auto result=searchThumbJob.get();
            if(!searchThumbCancel->load()&&!result.key.empty())searchThumbs[result.key]=std::move(result.image);
        }catch(const std::exception &){return false;}
        requestSearchThumbnail();
        return searchActive&&searchNav.page==suiteosd::SearchPage::Results;
    }

    std::vector<std::string> searchDetailLines() const
    {
        const auto text=searchNav.page==suiteosd::SearchPage::PublicRecording?
            suiteosd::RecordingDetailText(searchEvent.recordingMetadata,searchEvent.description):
            searchEvent.description;
        return suiteosd::HeroLines(text,fontBody,X(searchNav.page==suiteosd::SearchPage::PublicRecording?
            suiteosd::kHeroTextWidth:1390));
    }
    void drawSearch()
    {
        using suiteosd::SearchPage;
        using suiteosd::SearchTab;
        if (searchNav.page == SearchPage::Recording) {
            drawRecordingDetailPage(searchRecording);
            if(searchNav.person&&!detailCastNav.active&&searchNotice.empty())
                print(58,784,"Grün: EPG-Treffer dieser Person",fontSmall,kFocus,1480);
            if (!searchNotice.empty()) print(58, 784, searchNotice, fontSmall, kFocus, 1480);
            return;
        }
        fill(0,0,1600,900,epgBackground);
        epgHeader(searchNav.page==SearchPage::Event?"Sendungsdetails":
            searchNav.person?"Aufnahmen & EPG zur Person":"Suche");
        if (searchNav.page == SearchPage::Query) {
            print(154,110,"Aufnahmen, EPG, Personen und Videothek",fontTitle,kText,1400);
            epgPanel(158,189,1377,63,true);
            print(180,205,searchNav.query.empty()?"Suchbegriff eingeben":searchNav.query,fontBody,kText,1300);
            for(int i=0;i<int(suiteosd::SearchNavigation::Keys().size());++i){
                int x=158+(i%10)*138,y=286+(i/10)*84;
                epgPanel(x,y,118,70,i==searchNav.key);
                const auto value=searchNav.KeyLabel(i);
                print(x+40,y+18,value==" "?"␣":value,fontLarge,kText,76);
            }
            print(158,744,"Pfeile: Zeichen wählen  ·  OK: Zeichen  ·  Zurück: Abbrechen",fontBody,epgMeta,1360);
            epgPanel(16,839,1568,55);
            epgKey(36,"Suchen",suiteosd::tvRed);
            epgKey(335,"Leeren",suiteosd::tvGreen);
            epgKey(635,"Löschen",suiteosd::tvYellow);
            epgKey(935,"Groß/Klein",suiteosd::tvBlue);
            printFit(1265,851,"OK: Zeichen",fontBody,kText,285);
        } else if(searchNav.page==SearchPage::PublicRecording){
            requestSearchPublicArtwork();
            requestSearchPublicPortrait();
            const auto &detail=searchEvent.recordingMetadata;
            searchPublicCast.Reconcile(int(detail.people.size()));
            suiteosd::DrawRecordingHero(osd,width,height,fontTitle,fontBody,fontSmall,
                detail,searchEvent.title,searchEvent.startTime,searchEvent.description,
                searchPublicArt.fanart,searchPublicArt.poster,
                searchNav.DetailTextFirst(int(searchDetailLines().size()),suiteosd::kHeroTextRows),
                &searchPublicCast,searchPublicPortraits,true,!searchPublicArt.artworkComplete);
            fill(18,822,1580,892,kSurface);
            print(52,838,searchPublicCast.active?"OK: Person suchen · Links/Rechts: Auswahl":
                  "Pfeile: Text · Blau/Runter: Mitwirkende",fontBody,kFocus,810);
            print(865,838,searchPublicCast.active?"Hoch / Zurück: Details":
                  searchNav.person?"3: Bilder · Grün: EPG · Zurück":"3: Bilder · Zurück: Suchergebnisse",fontSmall,kText,680);
        } else if (searchNav.page == SearchPage::Event) {
            print(90, 120, searchEvent.title, fontTitle, kText, 1410);
            print(90, 198, (searchEvent.channelName.empty()?"":searchEvent.channelName+" · ")+searchEvent.subtitle, fontBody, kMuted, 1410);
            print(90,230,searchEpgTimeLabel(searchEvent),fontSmall,kMuted,1410);
            requestSearchEpgArtwork();
            const auto &p=searchDetailProgramme();
            drawEpgDetailBody(p,epgSearchKey(searchEvent),searchEvent.description,90,267,1410,
                suiteosd::SearchNavigation::detailVisibleLines,searchNav.detailTextOffset,&searchEpgArt,&searchEvent);
            print(90,768,searchNav.timerConfirm?"OK: Timer bestätigen · Zurück: Abbrechen":
                  epgDetailCast.active?"OK: Person suchen · Pfeile: Auswahl · Zurück":
                  searchNav.person?(epgDetailCredits.empty()?"Rot: Timer · Grün: Aufnahmen · Pfeile: Text":
                    "Rot: Timer · Grün: Aufnahmen · Blau: Mitwirkende · Pfeile: Text"):
                  epgDetailCredits.empty()?"Rot/Record: Timer · Pfeile: Text · Zurück":
                  "Rot/Record: Timer · Blau: Mitwirkende · Pfeile: Text · Zurück",fontSmall,kFocus,1410);
        } else {
            print(157, 108, searchNav.query, fontTitle, kText, 1350);
            const char *labels[] = {"Aufnahmen", "EPG", "Personen", "Videothek"};
            for (int i = 0; i < (searchNav.person ? 2 : 4); ++i) {
                const int w=searchNav.person?390:210;
                const int x=157+i*(w+20);
                epgPanel(x,181,w,51,i==int(searchNav.tab));
                std::string label=labels[i];
                if(i<2){
                    const bool ready=i==0?globalSearch.recordingsReady:globalSearch.epgReady;
                    const auto total=i==0?globalSearch.recordingTotal:globalSearch.epgTotal;
                    if(ready||searchNav.person)label+=" ("+(ready?std::to_string(total):"—")+")";
                }
                if(i==int(SearchTab::Videos)&&searchVideosCurrent()&&searchVideos.available)
                    label+=" ("+std::to_string(searchVideos.matches.size())+")";
                printFit(x+16,193,label,fontBody,kText,w-32);
            }
            const int count = searchCount();
            if(searchNav.tab==SearchTab::Videos){
                print(1080,192,searchVideosCurrent()&&searchVideos.available?
                    std::to_string(searchVideos.matches.size())+" Treffer":"Lokale Videothek",fontBody,kMuted,420);
            }else if (searchNav.tab != SearchTab::People) {
                const bool ready=searchNav.tab==SearchTab::Epg?globalSearch.epgReady:globalSearch.recordingsReady;
                const auto total = searchNav.tab == SearchTab::Epg ? globalSearch.epgTotal :
                    globalSearch.recordingTotal;
                print(1080,192,ready?std::to_string(total)+" Treffer":"Keine Ergebnisdaten",fontBody,kMuted,420);
            }
            if(localVideoSearchActive())scheduleVideoMetadata();
            else requestSearchThumbnail();
            const int first = searchNav.First();
            for (int n = 0; n < suiteosd::SearchNavigation::visibleRows && first+n < count; ++n) {
                const int i = first+n, y = 253+n*83;
                epgPanel(157,y,1380,73,i==searchNav.selected);
                std::string title, info;
                if (searchNav.tab == SearchTab::Recordings) {
                    const auto &row = searchRecordings()[i];
                    title = row.title;
                    if(!row.subtitle.empty()&&row.subtitle!=title)title+=" – "+row.subtitle;
                    info = row.character.empty() ? row.subtitle : row.person + " · " + row.character;
                } else if (searchNav.tab == SearchTab::Epg) {
                    const auto &row = globalSearch.epg[i];
                    title = row.title;
                    info=searchEpgTimeLabel(row);
                    if(!row.channelName.empty())info+=" · "+row.channelName;
                    if(!row.person.empty())info+=" · "+row.person;
                    if(!row.subtitle.empty())info+=" · "+row.subtitle;
                } else if(searchNav.tab==SearchTab::Videos){
                    const auto *entry=searchVideoAt(i);
                    if(!entry)continue;
                    title=resolvedVideo(*entry)||resolvedSeriesVideo(*entry)?videoDisplayTitle(*entry):suiteosd::VideoSearchTitle(*entry);
                    const auto position=videoBookmarks.position(*entry);
                    info=suiteosd::VideoPlaylistEntry(*entry)?"Wiedergabeliste":entry->episode.known?"Serie":"Film";
                    if(!suiteosd::VideoPlaylistEntry(*entry)&&entry->metadata.year)info+=" · "+std::to_string(entry->metadata.year);
                    if(position.position>0)info+=" · "+position.label();
                    const auto parent=entry->path.parent_path().lexically_relative(searchVideoSource);
                    if(!parent.empty()&&parent!="."&&*parent.begin()!="..")info+=" · "+parent.string();
                } else {
                    const auto &row = globalSearch.people[i];
                    title = row.name;
                    info = row.role + " · " + std::to_string(row.recordingCount) + " Aufnahmen · " +
                        std::to_string(row.epgCount) + " EPG (diese Seite)";
                }
                // Fixed image slot: missing/loading artwork never moves the
                // title, focus or row height. Only authorized bytes are drawn.
                fill(168,y+4,265,y+68,kBackground);
                if(searchNav.tab==SearchTab::Videos){
                    const auto *entry=searchVideoAt(i);
                    const auto *poster=entry?videoPoster(*entry):nullptr;
                    if(poster&&poster->valid())homePicture(*poster,192,y+4,44,65);
                    else print(192,y+22,"—",fontSmall,kMuted,48);
                }else{
                    const auto target=searchThumbnailTarget(i);
                    const auto image=searchThumbs.find(target.key);
                    if(image!=searchThumbs.end()&&image->second.valid())homePicture(image->second,168,y+4,98,65);
                    else print(192,y+22,"—",fontSmall,kMuted,48);
                }
                printFit(282,y+7,title,fontBody,kText,1215);
                printFit(282,y+38,info,fontSmall,epgMeta,1215);
            }
            if(!count){
                const bool ready=searchNav.tab==SearchTab::Videos?searchVideosCurrent()&&searchVideos.available:
                    searchNav.tab==SearchTab::Recordings?globalSearch.recordingsReady:
                    searchNav.tab==SearchTab::Epg?globalSearch.epgReady:globalSearch.status=="ready"||globalSearch.status=="partial";
                if(ready)print(180,335,"Keine Treffer in dieser Ansicht",fontBody,kMuted);
                else if(searchNotice.empty())print(180,335,"Ergebnisdaten nicht verfügbar",fontBody,kMuted);
            }
            printFit(157,768,"Pfeile: Auswahl  ·  Zurück",fontSmall,epgMeta,1370);
            epgPanel(16,839,1568,55);
            epgKey(36,"Neue Suche",suiteosd::tvRed);
            epgKey(335,searchNav.person?(searchNav.tab==SearchTab::Recordings?"EPG":"Aufnahmen"):"Treffergruppe",suiteosd::tvGreen);
            epgKey(635,"Vorherige Seite",suiteosd::tvYellow);
            epgKey(935,"Nächste Seite",suiteosd::tvBlue);
            printFit(1265,851,localVideoSearchActive()?"OK: Abspielen":"OK: Öffnen",fontBody,kText,285);
        }
        if(!searchNotice.empty()){
            const bool footer=searchNav.page==SearchPage::Query||searchNav.page==SearchPage::Results;
            const int y=footer?797:837;
            epgPanel(155,y,1383,footer?36:54);
            printFit(175,y+6,searchNotice,fontSmall,epgMeta,1340);
        }
        if (searchNav.page != SearchPage::Event&&searchNav.page!=SearchPage::PublicRecording) drawSidebar();
    }

    eOSState searchKey(eKeys base)
    {
        using suiteosd::SearchPage;
        using suiteosd::SearchTab;
        if (searchNav.page == SearchPage::Query) {
            if (base == kBack) closeSearch();
            else if (base == kRed) {
                searchNav.offset = searchNav.selected = 0;
                searchNav.person = false;
                searchNav.tab = SearchTab::Recordings;
                fetchSearch();
            } else if (base == kGreen) searchNav.query.clear();
            else if (base == kYellow) searchNav.Erase();
            else if (base == kBlue) searchNav.uppercase = !searchNav.uppercase;
            else if (base == kOk) searchNav.Type();
            else if (base == kUp) searchNav.MoveKey(0,-1);
            else if (base == kDown) searchNav.MoveKey(0,1);
            else if (base == kLeft) searchNav.MoveKey(-1,0);
            else if (base == kRight) searchNav.MoveKey(1,0);
            else if (base >= k0 && base <= k9) searchNav.query += char('0' + int(base-k0));
        } else if (searchNav.page == SearchPage::Recording) {
            if(searchNav.person&&base==kGreen&&!detailCastNav.active){
                switchPersonSearchTab(SearchTab::Epg);draw();return osContinue;
            }
            if (handleDetailCast(base, &searchRecording)) return osContinue;
            if(base==kYellow){
                const auto result=manageNativeRecording(searchRecording,searchNotice);
                if(result!=osContinue)return result;
            }else if (base == kBack || base == kInfo) searchNav.page = SearchPage::Results;
            else if (base == kOk || base == kRed || base == kPlay) {
                bool present = false;
                {
                    LOCK_RECORDINGS_READ;
                    present = Recordings && Recordings->GetByName(searchRecording.fileName.c_str());
                }
                if (present) {
                    restoreLivePreview();
                    cReplayControl::SetRecording(searchRecording.fileName.c_str());
                    const auto known=detailRows.find(searchRecording.fileName);
                    cControl::Launch(new cSuiteReplayControl(nativeHome,searchRecording,
                        known==detailRows.end()?suiteosd::CoreSearchRecording{}:known->second));
                    return osEnd;
                }
                searchNotice = "Aufnahme nicht mehr im lokalen VDR vorhanden";
            }
        } else if (searchNav.page == SearchPage::Event) {
            if(searchNav.timerConfirm){
                if(base==kOk&&searchNav.FinishTimer()){
                    searchNotice=createNativeTimer(0,0,0,nullptr,&searchEvent);
                }else if(base==kBack||base==kInfo){
                    searchNav.BackFromEvent();searchNotice.clear();
                }
            }else if(epgDetailCastKey(base)){
                // The selected credit opens the same combined person search.
            }else if(searchNav.person&&base==kGreen){
                switchPersonSearchTab(SearchTab::Recordings);
            }else if(base==kUp||base==kDown||base==kLeft||base==kRight){
                searchNav.detailTextOffset=std::max(0,searchNav.detailTextOffset+(base==kUp||base==kLeft?-1:1));
            }else if(base==kRed||base==kRecord){
                if(searchNav.BeginTimer())searchNotice.clear();
            }else if(base==kBack||base==kInfo||base==kOk){
                searchNav.BackFromEvent();searchNotice.clear();clearSearchEpgArtwork();resetEpgDetail();
            }
        } else if (searchNav.page == SearchPage::PublicRecording) {
            if(base==k3){
                openDetailGallery(searchPublicRow,searchEvent.recordingMetadata,searchEvent.title,
                    searchPublicOrigin,searchPublicProfile);
                draw();return osContinue;
            }
            const auto &people=searchEvent.recordingMetadata.people;
            if(searchNav.person&&base==kGreen&&!searchPublicCast.active){
                switchPersonSearchTab(SearchTab::Epg);draw();return osContinue;
            }
            if(searchPublicCast.active){
                if(base==kBack||base==kInfo||base==kUp)searchPublicCast.Close();
                else if(base==kLeft||base==kRight)searchPublicCast.Move(base==kLeft?-1:1,int(people.size()));
                else if(base==kOk&&searchPublicCast.selected<int(people.size())){
                    const std::string name=people[searchPublicCast.selected].name;
                    openSearch(name);
                }
            }else if((base==kBlue||base==kDown)&&!people.empty()){
                searchPublicCast.Open();
            }else if(base==kBack||base==kInfo||base==kOk){
                clearSearchPublic();searchNotice.clear();searchNav.page=SearchPage::Results;
            }else if(base==kUp||base==kDown||base==kLeft||base==kRight){
                searchNav.ScrollDetailText(base==kUp||base==kLeft?-1:1,int(searchDetailLines().size()),
                    suiteosd::kHeroTextRows);
            }
        } else {
            if (base == kBack) closeSearch();
            else if (base == kRed) {
                invalidateSearchRead();
                clearLocalVideoSearch();
                searchNav.Open();
                searchNotice.clear();
            } else if(searchNav.person&&(base==kGreen||base==kLeft||base==kRight)){
                const auto target=base==kLeft?SearchTab::Recordings:base==kRight?SearchTab::Epg:
                    searchNav.tab==SearchTab::Recordings?SearchTab::Epg:SearchTab::Recordings;
                switchPersonSearchTab(target);
            } else if (base == kGreen) {
                searchNav.CycleTab(); fetchSearch();
            } else if (base == kYellow && searchNav.offset > 0) {
                searchNav.PreviousPage(); fetchSearch();
            } else if (base == kBlue && searchHasMore()) {
                searchNav.NextPage(); fetchSearch();
            } else if (base == kUp) searchNav.Move(-1, searchCount());
            else if (base == kDown) searchNav.Move(1, searchCount());
            else if (base == kLeft) searchNav.Move(-suiteosd::SearchNavigation::visibleRows, searchCount());
            else if (base == kRight) searchNav.Move(suiteosd::SearchNavigation::visibleRows, searchCount());
            else if (base == kOk && searchNav.selected < searchCount()) {
                searchNotice.clear();
                const int i = searchNav.selected;
                if (searchNav.tab == SearchTab::Recordings) {
                    if (resolveSearchRecording(searchRecordings()[i], searchRecording)) {
                        detailRows[searchRecording.fileName]=searchRecordings()[i];
                        detailCastNav.Close(); detailScroll=0; searchNav.page = SearchPage::Recording;
                    } else {
                        SearchRead request;
                        request.detail=true;
                        request.recording=searchRecordings()[i];
                        request.selected=i;
                        queueSearchRead(std::move(request));
                    }
                } else if (searchNav.tab == SearchTab::Epg) {
                    clearSearchEpgArtwork();resetEpgDetail();
                    searchEvent = globalSearch.epg[i]; searchNav.OpenEvent();
                } else if(searchNav.tab==SearchTab::Videos){
                    if(const auto *entry=searchVideoAt(i);entry&&playSearchVideo(*entry))return osEnd;
                } else {
                    const std::string name = globalSearch.people[i].name;
                    openSearch(name);
                }
            }
        }
        if (searchFromReplay && !searchActive) return osEnd;
        draw();
        return osContinue;
    }

    std::string homeRailTitle(int section) const {
        switch(section){
        case suiteosd::Navigation::kContinue:return "Weiterschauen";
        case suiteosd::Navigation::kNew:return "Neu aufgenommen";
        case suiteosd::Navigation::kSeries:return "Serien";
        case suiteosd::Navigation::kGenres:return "Genres";
        case suiteosd::Navigation::kFolders:return "Aufnahmeordner";
        case suiteosd::Navigation::kRandomFolder:return randomFolderTitle.empty()?
            "Ordner entdecken":"Ordner entdecken: "+randomFolderTitle;
        case suiteosd::Navigation::kRecommendation:return recommendedGenreTitle.empty()?"Genre-Empfehlungen":recommendedGenreTitle;
        case suiteosd::Navigation::kMovies:return "Filme der letzten 5 Jahre";
        case suiteosd::Navigation::kRecent:return "Zuletzt angesehen";
        case suiteosd::Navigation::kVideoNew:return "Neu in der Videothek";
        case suiteosd::Navigation::kMusicAlbums:return "Musik entdecken";
        case suiteosd::Navigation::kMusicGenres:return "Musik nach Genre";
        case suiteosd::Navigation::kMusicFavorites:return "Meine Favoriten";
        case suiteosd::Navigation::kMusicPlaylists:return "Meine Playlists";
        case suiteosd::Navigation::kMusicHistory:return "Zuletzt gehört (lokal)";
        case suiteosd::Navigation::kPhotos:return "Bilder entdecken · Lokal";
        default:return "";
        }
    }
    static suiteosd::HomeKind homeRailKind(int section) {
        using suiteosd::HomeKind;
        switch(section){
        case suiteosd::Navigation::kContinue:return HomeKind::Continue;
        case suiteosd::Navigation::kSeries:return HomeKind::Series;
        case suiteosd::Navigation::kGenres:return HomeKind::Genres;
        case suiteosd::Navigation::kFolders:
        case suiteosd::Navigation::kRandomFolder:return HomeKind::Folders;
        case suiteosd::Navigation::kRecommendation:return HomeKind::Genre;
        case suiteosd::Navigation::kMovies:return HomeKind::Movies;
        case suiteosd::Navigation::kRecent:return HomeKind::Recent;
        case suiteosd::Navigation::kMusicAlbums:return HomeKind::MusicAlbums;
        case suiteosd::Navigation::kMusicGenres:return HomeKind::MusicGenres;
        case suiteosd::Navigation::kMusicFavorites:return HomeKind::MusicFavorites;
        case suiteosd::Navigation::kMusicPlaylists:return HomeKind::MusicPlaylists;
        case suiteosd::Navigation::kMusicHistory:return HomeKind::MusicHistory;
        case suiteosd::Navigation::kPhotos:return HomeKind::Photos;
        default:return HomeKind::New;
        }
    }
    int currentYear() const {
        const auto now=time(nullptr);tm t{};return localtime_r(&now,&t)?1900+t.tm_year:2026;
    }
    bool nativeHomePage(suiteosd::HomeKind kind,const std::string &key,int offset,
                        suiteosd::CoreHomePage &page) {
        using suiteosd::HomeKind;
        using Card=suiteosd::CoreHomeCard;
        std::vector<Card> cards;
        auto recordingCard=[](const Recording &rec){
            Card card;
            card.key=rec.fileName;card.title=rec.baseName;
            card.recording.backendId="default";card.recording.nativeId=rec.fileName;
            card.subtitle=recordingDate(rec.start);return card;
        };
        // Project VDR's existing resume files only. Do not write, import or
        // masquerade as a Core account history. Also works with the native
        // recordings menu / output plugin, without a Suite device profile.
        if(suiteosd::IsPersonalHistory(kind)){
            LOCK_RECORDINGS_READ;
            const char *last=kind==HomeKind::Recent?cReplayControl::LastReplayed():nullptr;
            if(Recordings)for(const auto &rec:data.recordings){
                if(kind==HomeKind::Recent&&(!last||rec.fileName!=last))continue;
                const auto *r=Recordings->GetByName(rec.fileName.c_str());
                if(!r)continue;
                const int resume=r->GetResume();const double fps=r->FramesPerSecond();
                if(resume<=0||!std::isfinite(fps)||fps<=0)continue;
                const int duration=r->LengthInSeconds();
                const auto position=static_cast<std::int64_t>(resume/fps);
                if(position<=0||(duration>0&&position>=duration))continue;
                auto card=recordingCard(rec);
                card.position=position;card.duration=duration>0?duration:-1;
                cards.push_back(std::move(card));
            }
        }else if(kind==HomeKind::New){
            for(const auto &rec:data.recordings)cards.push_back(recordingCard(rec));
        }else if(kind==HomeKind::Folders||kind==HomeKind::Root){
            suiteosd::RecordingBrowser browser;
            browser.view=suiteosd::RecordingBrowser::View::Folders;
            browser.folder=key;
            for(const auto &rec:data.recordings){
                suiteosd::BrowserRecording row;
                row.fileName=rec.fileName;row.name=rec.title;row.title=rec.baseName;row.start=rec.start;
                browser.source.push_back(std::move(row));
            }
            browser.Refresh();
            int direct=0;
            for(const auto &entry:browser.entries){
                if(entry.kind==suiteosd::BrowserEntry::Kind::Recording){
                    if(kind==HomeKind::Folders&&key.empty()){++direct;continue;}
                    if(const auto *rec=findRecording(entry.fileName))cards.push_back(recordingCard(*rec));
                }else if(kind!=HomeKind::Root){
                    Card card;
                    card.kind=entry.kind==suiteosd::BrowserEntry::Kind::Genre?Card::Kind::Genre:Card::Kind::Folder;
                    card.key=entry.path;card.title=entry.title;card.count=entry.count;
                    card.subtitle=std::to_string(entry.count)+" Aufnahmen";cards.push_back(std::move(card));
                }
            }
            if(direct){
                Card card;card.kind=Card::Kind::Root;card.key="root";
                card.title="Hauptverzeichnis";card.count=direct;
                card.subtitle=std::to_string(direct)+" Aufnahmen";cards.insert(cards.begin(),std::move(card));
            }
        }else return false;
        page={};page.total=cards.size();
        if(suiteosd::IsPersonalHistory(kind))page.historyScope="local";
        const int first=std::clamp(offset,0,int(cards.size()));
        const int end=(kind==HomeKind::Genres||(kind==HomeKind::Folders&&key.empty()))?int(cards.size()):std::min(first+12,int(cards.size()));
        for(int i=first;i<end;++i)page.cards.push_back(std::move(cards[i]));
        page.nextOffset=end;page.hasMore=end<int(cards.size());return true;
    }

    int homeReadPriority(const HomeRead &request) const {
        using N=suiteosd::Navigation;
        using K=suiteosd::HomeKind;
        if(request.section<0)return 0;
        if(!homeCollections.empty()){
            const auto &collection=homeCollections.back();
            if((request.section==N::kSeries&&collection.kind==K::Series)||
               (request.section==N::kFolders&&collection.kind==K::Root))return 0;
            return 3;
        }
        const int dependent=request.section==N::kGenres?N::kRecommendation:
            request.section==N::kFolders?N::kRandomFolder:-1;
        return suiteosd::HomeRailReadPriority(request.section,nav.firstVisibleSection,
            HL::rows,nav.section,dependent);
    }
    void launchHomeRead(){
        if(homeReadBatch)return;
        // Keep the existing two bounded workers. Cancel an obsolete offscreen
        // read only when a foreground request needs that same slot. Never
        // start another worker until its cancelled future has returned.
        auto launch=[&](auto &job,HomeReadFlight &flight,bool series){
        auto eligible=[&](const auto &req){
            const bool bulk=req.kind==suiteosd::HomeKind::Series||req.kind==suiteosd::HomeKind::Photos||
                (req.kind==suiteosd::HomeKind::Folders&&req.section>=0&&req.key.empty());
            return bulk==series;
        };
        const int first=nav.firstVisibleSection;
        auto priority=[&](const auto &req){return homeReadPriority(req);};
        auto it=homeReadQueue.end();
        for(auto candidate=homeReadQueue.begin();candidate!=homeReadQueue.end();++candidate)
            if(eligible(*candidate)&&(it==homeReadQueue.end()||priority(*candidate)<priority(*it)))it=candidate;
        if(it==homeReadQueue.end())return;
        if(job.valid()){
            if(flight.cancel&&!flight.cancel->load()&&
               suiteosd::PreemptHomeRailRead(priority(flight.request),priority(*it))&&
               job.wait_for(std::chrono::seconds(0))!=std::future_status::ready){
                flight.cancel->store(true);
                suiteosd::homeTrace("rail_cancel_obsolete");
            }
            return;
        }
        auto request=std::move(*it);homeReadQueue.erase(it);
        if(request.section>=0&&request.offset==0&&request.key.empty()&&NativeHomeCache::reusableProjection(request.kind)){
            if(request.projectionProfile==gProfileRevision.load()&&request.origin==gCoreUrl&&request.profile==deviceProfilePath()){
                request.projectionStream=nativeHome.projectionStream();
                request.projectionVersion=nativeHome.projectionVersion();
            }
        }
        const auto cancel=std::make_shared<std::atomic<bool>>(false);
        flight={request,cancel};
        const bool visible=request.section<0||(request.section>=first&&request.section<first+HL::rows);
        job=suiteosd::dispatchAsync("rail_submit",[request,cancel,visible]{
            suiteosd::homeJobRail(request.section,int(request.kind),visible,0,0,0,"rail",request.queuedNs);
            HomeReadback result;result.request=request;
            if(cancel->load()||request.localHistory)return result;
            if(request.kind==suiteosd::HomeKind::Photos){
                result.status=suiteosd::ReadNativePhotoHome(result.page,*cancel);return result;
            }
            if(suiteosd::IsMusicHome(request.kind)){
                result.status=suiteosd::ReadNativeMusicHome(request.kind,request.key,request.offset,result.page,*cancel);
                return result;
            }
            suiteosd::CoreAdminClient client(request.origin);
            suiteosd::DeviceCredential saved;
            if(!suiteosd::loadDeviceProfile(request.profile,client.origin(),saved)||!client.setDeviceCredential(saved)){
                result.status={false,0,"Keine Geräteanmeldung"};
                return result;
            }


            if(request.projectionStream){
                result.projectionCredential=client.artworkCredentialScope();
                result.projectionBegan=PerfClock::now();
            }
            if(request.kind==suiteosd::HomeKind::Series)
                result.status=client.publicSeriesPage("default",result.page,*cancel);
            else if(request.section>=0&&request.key.empty()&&(request.kind==suiteosd::HomeKind::Folders||request.kind==suiteosd::HomeKind::Genres))
                result.status=client.publicHomeDirectory("default",request.kind,result.page,*cancel);
            else result.status=client.publicHomePage("default",request.kind,request.key,12,
                request.offset,request.year,result.page);
            // Group only the visible discovery page, never the native genre
            // browser's raw recording list or the group's own member page.
            if(result.status.ok&&(request.kind==suiteosd::HomeKind::Movies||
                (request.kind==suiteosd::HomeKind::Genre&&request.key!="series")))
                suiteosd::GroupMovieCollectionCards(result.page);
            return result;
        },cancel);
        };
        launch(homeReadJob,homeReadFlight,false);launch(homeSeriesJob,homeSeriesFlight,true);
    }
    void queueHomeRead(HomeRail &rail,int section,suiteosd::HomeKind kind,const std::string &key,int offset,bool localHistory=false){
        rail.attempted=true;rail.loading=true; // keep the existing projection visible during normal readback
        rail.requestId=++homeReadSerial;
        HomeRead request;request.id=rail.requestId;request.section=section;
        request.kind=kind;request.key=key;request.offset=offset;request.year=currentYear();request.localHistory=localHistory;
        request.origin=gCoreUrl;request.profile=deviceProfilePath();request.projectionProfile=gProfileRevision.load();
        if(traceLifetime.id&&suiteosd::homeTraceEnabled())request.queuedNs=suiteosd::monotonicNs();
        if(section>=0)homeReadQueue.erase(std::remove_if(homeReadQueue.begin(),homeReadQueue.end(),
            [&](const auto &old){return old.section==section;}),homeReadQueue.end());
        homeReadQueue.push_back(std::move(request));launchHomeRead();
    }
    // A queued GET has not read anything yet: it already covers the latest
    // hint. An active GET may be older; let it finish before requesting its
    // replacement, coalescing any further hints in the meantime.
    void invalidateHomeRail(HomeRail &rail,bool profileChanged=false){
        if(!profileChanged&&rail.loading&&std::any_of(homeReadQueue.begin(),homeReadQueue.end(),
            [&](const auto &req){return req.id==rail.requestId;}))return;
        if(rail.loading&&rail.attempted&&!profileChanged)suiteosd::homeTrace("rail_inflight_invalidated");
        rail.retry={};
        rail.attempted=false;
        if(profileChanged){rail.loading=false;rail.requestId=0;}
    }
    void loadHomeRail(int section,bool force=false) {
        if(section<3||section>=suiteosd::Navigation::kWeather||section==suiteosd::Navigation::kVideoNew)return;
        auto &rail=homeRails[section];
        if(rail.loading||(rail.attempted&&!force))return;
        std::string key;
        if(section==suiteosd::Navigation::kRecommendation){
            loadHomeRail(suiteosd::Navigation::kGenres);
            const auto &genres=homeRails[suiteosd::Navigation::kGenres];
            if(genres.loading)return;
            if(!genres.status.ok||genres.page.cards.empty()){rail.attempted=true;rail.status=genres.status;return;}
            if(std::none_of(genres.page.cards.begin(),genres.page.cards.end(),[&](const auto &genre){return genre.key==recommendedGenreId;})){
                const auto &genre=genres.page.cards[size_t(std::rand())%genres.page.cards.size()];
                recommendedGenreId=genre.key;recommendedGenreTitle=genre.title;
            }
            key=recommendedGenreId;
        }else if(section==suiteosd::Navigation::kRandomFolder){
            // Same eligibility and stable selection as Web Home. The root
            // pseudo-folder and empty folders are not discovery candidates.
            loadHomeRail(suiteosd::Navigation::kFolders);
            const auto &folders=homeRails[suiteosd::Navigation::kFolders];
            if(folders.loading)return;
            using Card=suiteosd::CoreHomeCard;
            std::vector<const Card *> eligible;
            if(folders.status.ok)for(const auto &card:folders.page.cards)
                if(card.kind==Card::Kind::Folder&&!card.key.empty()&&card.count>0)
                    eligible.push_back(&card);
            if(eligible.empty()){
                randomFolderKey.clear();randomFolderTitle.clear();
                rail={};rail.attempted=true;rail.status=folders.status;
                nav.card[section]=nav.firstCard[section]=0;
                return;
            }
            auto chosen=std::find_if(eligible.begin(),eligible.end(),[&](const Card *card){
                return card->key==randomFolderKey;
            });
            const auto *folder=chosen!=eligible.end()?*chosen:
                eligible[size_t(std::rand())%eligible.size()];
            if(randomFolderKey!=folder->key){
                rail={};nav.card[section]=nav.firstCard[section]=0;
            }
            randomFolderKey=folder->key;randomFolderTitle=folder->title;
            key=randomFolderKey;
        }
        const auto kind=homeRailKind(section);
        if(!force&&key.empty()&&!rail.status.ok&&NativeHomeCache::reusableProjection(kind)){
            if(auto warm=nativeHome.warmProjection(kind,currentYear())){
                rail.page=std::move(warm->page);rail.status={true,200,"Privater Home-Cache"};
                rail.attempted=true;rail.warm=warm->stamp;rail.warmCredential=std::move(warm->credential);
                if(nativeHome.projectionCurrent(rail.warm)){
                    suiteosd::homeTrace("rail_projection_cache_hit");return;
                }
                rail={};
            }
        }
        queueHomeRead(rail,section,kind,key,0);
    }
    // Queue every visible rail immediately; a pending recommendation
    // dependency must not starve unrelated rows further down.
    bool loadVisibleHomeRails(bool redraw=false){
        if(!homeCollections.empty())return false;
        // Collect the entire visible demand before selecting a worker.
        // Otherwise the first iterated rail starts before the focused rail
        // or a higher-priority prerequisite even reaches the queue.
        homeReadBatch=true;
        bool changed=false;
        const int first=nav.firstVisibleSection;
        // Retry only visible demand (including hidden prerequisites).
        // Rebuild each request with the current profile, key and request ID.
        using N=suiteosd::Navigation;
        const auto visible=[&](int section){return section>=first&&section<first+HL::rows;};
        for(auto &[section,rail]:homeRails){
            if(!rail.retry.due||rail.loading||!rail.attempted)continue;
            const bool demand=visible(section)||
                (section==N::kGenres&&visible(N::kRecommendation))||
                (section==N::kFolders&&visible(N::kRandomFolder));
            if(rail.retry.take(demand,suiteosd::monotonicNs())){
                suiteosd::homeTrace("rail_retry_visible");
                loadHomeRail(section,true);
            }
        }
        for(int section=std::max(3,first);section<first+HL::rows;++section){
            const auto it=homeRails.find(section);
            if(it!=homeRails.end()&&it->second.attempted)continue;
            const bool needsPlaceholder=it==homeRails.end()||!it->second.status.ok;
            loadHomeRail(section);
            const auto loaded=homeRails.find(section);
            if(redraw&&needsPlaceholder&&loaded!=homeRails.end()&&loaded->second.attempted){
                if(section==nav.section)nav.KeepVisible(HL::columns,count(section));
                redrawHomeRail(section,first,true);
                changed=true;
            }
        }
        homeReadBatch=false;
        launchHomeRead();
        return changed;
    }
    // One-shot lookahead within the open Home. Existing attempted/loading
    // state and SSE invalidation own the lifetime of each request.
    void prepareAdjacentHomeRails(){
        if(!homeCollections.empty()||homeReadJob.valid()||!homeReadQueue.empty())return;
        const int first=nav.firstVisibleSection;
        for(int section:{first+HL::rows,first+HL::rows+1,first-1}){
            if(section<3||section>=suiteosd::Navigation::kWeather)continue;
            loadHomeRail(section);
            if(homeReadJob.valid()||!homeReadQueue.empty())break;
        }
    }
    void loadHomeCollection(HomeCollection &collection) {
        collection.rail.page={};collection.rail.status={};
        collection.selected=collection.first=0;
        queueHomeRead(collection.rail,-1,collection.kind,collection.key,collection.offset,collection.localHistory);
    }

    bool finishHomeRead(suiteosd::DispatchFuture<HomeReadback> &job,HomeReadFlight &flight){
        if(!job.valid()||job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        auto result=job.get();
        const bool cancelled=flight.cancel&&flight.cancel->load();
        flight={};
        HomeRail *rail=nullptr;int *selected=nullptr,*first=nullptr;
        if(result.request.section>=0){
            auto it=homeRails.find(result.request.section);
            if(it!=homeRails.end()&&it->second.requestId==result.request.id){
                rail=&it->second;selected=&nav.card[result.request.section];first=&nav.firstCard[result.request.section];
            }
        }else for(auto &collection:homeCollections)if(collection.rail.requestId==result.request.id){
            rail=&collection.rail;selected=&collection.selected;first=&collection.first;break;
        }
        bool changed=false;
        if(cancelled&&!result.status.ok){
            // A completed successful read still belongs to the exact
            // request ID. Keep it if the existing revision/scope checks
            // below admit it, even when cancellation raced its completion.
            // Cancellation is neither an empty collection nor a transport
            // error. Keep its previous projection and let visible demand
            // or ordinary lookahead request a fresh result when needed.
            if(rail){rail->loading=false;rail->attempted=false;}
            launchHomeRead();
            return false;
        }
        if(rail){
            rail->loading=false;
            if(!rail->attempted){
                // The old request has finished. Exactly one replacement is
                // needed if its rail/collection is still being displayed.
                if(result.request.section<0){
                    if(!homeCollections.empty()&&rail==&homeCollections.back().rail)
                        queueHomeRead(*rail,-1,result.request.kind,result.request.key,result.request.offset,result.request.localHistory);
                }else {
                    const int s=result.request.section;
                    const bool rootOpen=!homeCollections.empty()&&
                        ((s==suiteosd::Navigation::kSeries&&homeCollections.back().kind==suiteosd::HomeKind::Series)||
                         (s==suiteosd::Navigation::kFolders&&homeCollections.back().kind==suiteosd::HomeKind::Root));
                    if(rootOpen||(homeCollections.empty()&&s>=nav.firstVisibleSection&&s<nav.firstVisibleSection+HL::rows))loadHomeRail(s);
                }
                launchHomeRead();return false;
            }
            if(result.request.section>=0)
                rail->retry.finish(result.status.ok,result.status.http,result.status.message,suiteosd::monotonicNs());
            rail->lastReadFailure=result.status.ok?suiteosd::CoreStatus{}:result.status;
            const auto kind=result.request.kind;
            if(result.request.projectionStream){
                if(result.status.ok)
                    nativeHome.rememberProjection(kind,result.request.year,result.page,result.projectionCredential,
                        result.request.projectionProfile,result.request.projectionStream,result.request.projectionVersion,result.projectionBegan);
                else if(result.status.http==401||result.status.http==403)
                    nativeHome.denyProjection(result.request.projectionProfile,result.request.projectionStream);
            }
            const bool wasWarm=rail->warm.stream!=0;
            if(suiteosd::UseNativeHomeHistory(kind,result.status.ok,result.page.historyScope,
                    result.page.total,result.request.localHistory)){
                suiteosd::CoreHomePage local;
                if(nativeHomePage(kind,result.request.key,result.request.offset,local)){
                    // An available canonical history wins; a local projection
                    // supplements an empty/unavailable history only.
                    if(!result.status.ok||result.request.localHistory||local.total>0){
                        result.page=std::move(local);result.status={true,0,"Lokaler VDR"};
                    }
                }
            }else if(!result.status.ok&&result.status.http==0&&result.status.message=="Keine Geräteanmeldung"&&
                nativeHomePage(kind,result.request.key,result.request.offset,result.page))
                result.status={true,0,"Lokaler VDR"};
            if(result.status.ok){
                rail->warm={};rail->warmCredential.clear();rail->warmSeedFirst=-1;
                changed=!rail->status.ok||rail->stale||!suiteosd::SameHomePage(rail->page,result.page);
                if(!changed){rail->status=result.status;launchHomeRead();return false;}
                const int prefix=homeLocalCount(result.request.section);
                auto preserve=[&](int index){
                    index-=prefix;
                    return index>=0&&index<int(rail->page.cards.size())?rail->page.cards[index].key:std::string{};
                };
                const auto selection=preserve(*selected),scroll=preserve(*first);
                rail->page=std::move(result.page);rail->status=result.status;rail->stale=false;
                if(suiteosd::IsMusicHome(kind))suiteosd::homeTrace("music_home_rail_ready");
                auto locate=[&](const std::string &key,int old){
                    if(old<prefix)return old;
                    for(int i=0;i<int(rail->page.cards.size());++i)if(rail->page.cards[i].key==key)return i+prefix;
                    return std::clamp(old,0,std::max(0,prefix+int(rail->page.cards.size())-1));
                };
                *selected=locate(selection,*selected);*first=locate(scroll,*first);
                if(*selected<*first)*first=*selected;
                if(*selected>=*first+HL::columns)*first=*selected-HL::columns+1;
            }else if(rail->status.ok&&suiteosd::MayRetainHomeProjectionOnError(result.request.kind,result.status.http)&&
                     (!wasWarm||nativeHome.projectionCurrent(rail->warm))){
                changed=true;rail->stale=true;
            }else{
                changed=true;rail->page={};rail->warm={};rail->warmCredential.clear();rail->warmSeedFirst=-1;rail->status=result.status;rail->stale=false;*selected=*first=0;
            }
            if(changed&&result.request.section==suiteosd::Navigation::kGenres){
                const int s=suiteosd::Navigation::kRecommendation;
                auto it=homeRails.find(s);
                if(it!=homeRails.end()){
                    const auto selected=std::find_if(rail->page.cards.begin(),rail->page.cards.end(),
                        [&](const auto &card){return card.key==recommendedGenreId;});
                    if(rail->status.ok&&selected!=rail->page.cards.end()){
                        recommendedGenreTitle=selected->title;
                    }else if(!rail->stale){
                        it->second.attempted=false;it->second.loading=false;it->second.requestId=0;
                        homeReadQueue.erase(std::remove_if(homeReadQueue.begin(),homeReadQueue.end(),
                            [s](const auto &req){return req.section==s;}),homeReadQueue.end());
                        loadHomeRail(s);
                    }
                    homeDirtySections.insert(s);
                }
            }
        }


        const bool seriesChanged=changed&&rail&&result.request.section==suiteosd::Navigation::kSeries;
        const bool foldersChanged=changed&&rail&&result.request.section==suiteosd::Navigation::kFolders;
        if(seriesChanged){
            if(rail->status.ok&&!rail->stale)suiteosd::homeTrace("series_rail_ready");
            refreshProjectedCollections(*rail,suiteosd::HomeKind::Series);
        }
        if(foldersChanged){
            if(rail->status.ok&&!rail->stale)suiteosd::homeTrace("folder_rail_ready");
            refreshProjectedCollections(*rail,suiteosd::HomeKind::Root);
            // Refresh the dependent inline rail only when already requested
            // or visible. Discard pending results for a removed folder.
            const int s=suiteosd::Navigation::kRandomFolder;
            auto it=homeRails.find(s);
            if(it!=homeRails.end()){
                const auto selected=std::find_if(rail->page.cards.begin(),rail->page.cards.end(),
                    [&](const auto &card){return card.kind==suiteosd::CoreHomeCard::Kind::Folder&&
                        card.key==randomFolderKey&&card.count>0;});
                if(rail->status.ok&&selected!=rail->page.cards.end()){
                    randomFolderTitle=selected->title;
                }else if(!rail->stale){
                    it->second.attempted=false;it->second.loading=false;it->second.requestId=0;
                    homeReadQueue.erase(std::remove_if(homeReadQueue.begin(),homeReadQueue.end(),
                        [s](const auto &req){return req.section==s;}),homeReadQueue.end());
                    loadHomeRail(s);
                }
                homeDirtySections.insert(s);
            }
        }
        launchHomeRead();
        if(!changed||!rail)return false;
        if(result.request.section>=0)homeDirtySections.insert(result.request.section);
        if(!homeCollections.empty())return rail==&homeCollections.back().rail||
            (seriesChanged&&homeCollections.back().kind==suiteosd::HomeKind::Series)||
            (foldersChanged&&homeCollections.back().kind==suiteosd::HomeKind::Root&&!homeCollections.back().key.empty());
        const auto visible=[&](int section){return section>=nav.firstVisibleSection&&
            section<nav.firstVisibleSection+HL::rows;};
        return std::any_of(homeDirtySections.begin(),homeDirtySections.end(),visible);
    }
    void scheduleSeriesRepair()
    {
        if(seriesRepairJob.valid()||searchActive||photosActive||settingsActive||
           recordingsActive||timelineActive||recordingDetails||homeProgrammeDetails)return;
        const int section=suiteosd::Navigation::kSeries;
        auto it=homeRails.find(section);
        if(it==homeRails.end())return;
        const auto &rail=it->second;
        if(!rail.status.ok||rail.loading||rail.stale||!rail.attempted||!rail.requestId)return;
        if(seriesRepairRequestId!=rail.requestId){
            seriesRepairRequestId=rail.requestId;seriesRepairAttempted.clear();
        }
        const auto &cards=rail.page.cards;
        const suiteosd::CoreHomeCard *next=nullptr;
        auto eligible=[&](const auto &card){
            return card.kind==suiteosd::CoreHomeCard::Kind::Series&&
                (!card.nativeSeriesMetadata||card.recording.preferredArtworkId.empty())&&
                !seriesRepairAttempted.count(card.key);
        };
        // Open collection first, then focused/visible groups, then the rest.
        if(!homeCollections.empty()&&homeCollections.back().kind==suiteosd::HomeKind::Series){
            const auto &key=homeCollections.back().key;
            for(const auto &card:cards)if(eligible(card)&&(key==card.key||key.rfind(card.key+"/",0)==0)){next=&card;break;}
        }
        const int first=nav.firstCard[section];
        const int visible=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(cards.size())-first));
        suiteosd::HomeFocusedFirst(first,visible,nav.card[section],[&](int i){
            if(!next&&eligible(cards[i]))next=&cards[i];
        });
        if(!next)for(const auto &card:cards)if(eligible(card)){next=&card;break;}
        if(!next)return;
        const auto card=*next;seriesRepairAttempted.insert(card.key);
        const auto id=rail.requestId;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const auto cancel=detailCancel;
        try{
            seriesRepairJob=suiteosd::dispatchAsync("series_repair",[card,id,origin,profile,cancel]{
                SeriesRepairReadback result;result.requestId=id;result.card=card;
                if(cancel->load())return result;
                suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
                if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
                result.status=client.repairPublicSeriesCard(result.card);
                return result;
            },cancel);
        }catch(const std::exception &){esyslog("suiteosd: series representative read could not start");}
    }

    bool finishSeriesRepair()
    {
        if(!seriesRepairJob.valid()||seriesRepairJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
        bool changed=false;
        try{
            auto result=seriesRepairJob.get();
            const int section=suiteosd::Navigation::kSeries;
            auto it=homeRails.find(section);
            if(it!=homeRails.end()&&it->second.requestId==result.requestId&&result.status.ok&&
               it->second.status.ok&&!it->second.stale&&!it->second.loading){
                auto &rail=it->second;auto &cards=rail.page.cards;
                auto card=std::find_if(cards.begin(),cards.end(),[&](const auto &v){return v.key==result.card.key;});
                if(card!=cards.end()){
                    changed=!suiteosd::SameHomeCards({*card},{result.card});
                    auto keyAt=[&](int i){return i>=0&&i<int(cards.size())?cards[i].key:std::string{};};
                    const auto selection=keyAt(nav.card[section]),scroll=keyAt(nav.firstCard[section]);
                    *card=std::move(result.card);
                    if(changed){
                        std::sort(cards.begin(),cards.end(),[](const auto &a,const auto &b){
                            const int cmp=std::strcoll(a.title.c_str(),b.title.c_str());
                            return cmp!=0?cmp<0:a.key<b.key;
                        });
                        auto locate=[&](const std::string &key,int old){
                            for(int i=0;i<int(cards.size());++i)if(cards[i].key==key)return i;
                            return std::clamp(old,0,std::max(0,int(cards.size())-1));
                        };
                        nav.card[section]=locate(selection,nav.card[section]);
                        nav.firstCard[section]=std::clamp(locate(scroll,nav.firstCard[section]),
                            std::max(0,nav.card[section]-HL::columns+1),nav.card[section]);
                        refreshProjectedCollections(rail,suiteosd::HomeKind::Series);
                        homeDirtySections.insert(section);
                        suiteosd::homeTrace("series_repair_applied");
                    }
                }
            }
        }catch(const std::exception &){esyslog("suiteosd: series representative read failed");}
        return changed;
    }

    static std::string playbackClock(std::int64_t seconds) {
        if(seconds<0)return "";
        char buf[64];std::snprintf(buf,sizeof(buf),"%lld:%02lld:%02lld",
          static_cast<long long>(seconds/3600),static_cast<long long>((seconds/60)%60),static_cast<long long>(seconds%60));
        return buf;
    }
    static std::string musicPosterKey(const suiteosd::CoreHomeCard &card){
        return card.kind==suiteosd::CoreHomeCard::Kind::Music&&card.music.artworkTrackId>0?
            "music:"+std::to_string(card.music.artworkTrackId):std::string{};
    }
    static std::string photoPosterKey(const suiteosd::CoreHomeCard &card){
        return card.kind==suiteosd::CoreHomeCard::Kind::Photo?suiteosd::PhotoHomeKey(card.photo):std::string{};
    }
    static std::string historyPosterKey(const suiteosd::CoreHomeCard &card){
        return card.kind==suiteosd::CoreHomeCard::Kind::MusicHistory&&card.historyTrackId>0?
            "historymusic:art:"+std::to_string(card.historyTrackId):std::string{};
    }
    static std::string genrePosterKey(const suiteosd::CoreHomeCard &card){
        if(card.kind==suiteosd::CoreHomeCard::Kind::Genre)
            return "genreart:film:"+suiteosd::GenreHomeMotif(card.key,card.title).slug;
        if(card.kind==suiteosd::CoreHomeCard::Kind::Music&&card.music.rail==suiteosd::MusicHomeRail::Genres)
            return "genreart:music:"+suiteosd::MusicGenreHomeMotif(card.title).slug;
        return {};
    }
    static std::string cardPosterKey(const suiteosd::CoreHomeCard &card){
        const auto genreKey=genrePosterKey(card);
        if(!genreKey.empty())return genreKey;
        if(card.kind==suiteosd::CoreHomeCard::Kind::Music)return musicPosterKey(card);
        if(card.kind==suiteosd::CoreHomeCard::Kind::Photo)return photoPosterKey(card);
        if(card.kind==suiteosd::CoreHomeCard::Kind::MusicHistory)return historyPosterKey(card);
        return homePosterKey(card.recording);
    }
    static std::string homePosterIdentity(const suiteosd::CoreSearchRecording &row){
        // A series and its representative episode can be visible together.
        // Separate their cached pixels and in-flight reads.
        return row.preferredArtworkId.rfind("sc1_",0)==0
            ?row.id+"\n"+row.preferredArtworkId:row.id;
    }
    static std::string homePosterKey(const suiteosd::CoreSearchRecording &row){
        return row.backendId+"\n"+homePosterIdentity(row);
    }
    void invalidatePublicHomePosters(){
        ++homePosterGeneration;++homePosterRevision;cinematicComposites.clear();publicHomePosters.clear();
    }
    HomePosterRead *publicHomePoster(const suiteosd::CoreSearchRecording &row) {
        auto it=publicHomePosters.find(homePosterKey(row));
        return it==publicHomePosters.end()?nullptr:&it->second;
    }
    bool discardWarmHomeProjections(){
        bool changed=false;
        for(auto &entry:homeRails){
            auto &rail=entry.second;
            if(!rail.warm.stream)continue;
            if(!nativeHome.projectionCurrent(rail.warm)){
                // Keep an already running authoritative refresh's request ID.
                // Never issue a duplicate GET merely because its preview expired.
                if(rail.loading){rail.page={};rail.status={};rail.warm={};rail.warmCredential.clear();rail.warmSeedFirst=-1;rail.stale=false;}
                else rail={};
                homeDirtySections.insert(entry.first);
                nav.card[entry.first]=nav.firstCard[entry.first]=0;changed=true;
            }else if(!rail.loading&&!rail.stale&&homeCollections.empty()&&!searchActive&&!photosActive&&
                     !settingsActive&&!recordingsActive&&!timelineActive&&!recordingDetails&&!homeProgrammeDetails&&
                     entry.first>=nav.firstVisibleSection&&entry.first<nav.firstVisibleSection+HL::rows&&
                     rail.warm.expires-PerfClock::now()<=std::chrono::seconds(1)){
                // Refresh asynchronously shortly before the proof expires;
                // short reopenings need no duplicate projection request.
                loadHomeRail(entry.first,true);
            }
        }
        if(changed&&homeAnimation.strip)destroyHomeAnimation();
        return changed;
    }
    void seedWarmHomePosters(HomeRail &rail,int section){
        const int first=std::max(0,nav.firstCard[section]-homeLocalCount(section));
        if(rail.warmSeedFirst==first)return;
        rail.warmSeedFirst=first;
        const auto &credential=rail.warmCredential;
        const int end=std::min(first+HL::visibleColumns(nav.ExpandedSidebar()),int(rail.page.cards.size()));
        const auto epoch=nativeHome.privateArtwork.epoch();
        for(int i=std::max(0,first);i<end;++i){
            if(!nativeHome.projectionCurrent(rail.warm))break;
            const auto &row=rail.page.cards[i].recording;
            if(row.backendId!="default"||row.id.rfind("rec_",0)!=0||row.preferredArtworkId.empty())continue;
            const auto key=homePosterKey(row);
            if(publicHomePosters.find(key)!=publicHomePosters.end())continue;
            const NativeHomeCache::PrivateKey privateKey{credential,row.backendId,homePosterIdentity(row),X(HL::posterW),Y(HL::posterH)};
            auto cached=nativeHome.privateArtwork.tryGetFor(epoch,privateKey,row.preferredArtworkId);
            if(!cached.pixels.valid()||!nativeHome.projectionCurrent(rail.warm))continue;
            HomePosterRead result;
            result.key=key;result.assetId=cached.asset;result.requestedArtworkId=cached.asset;
            result.attemptedArtworkIds.insert(cached.asset);result.poster=std::move(cached.pixels);
            result.fetched=PerfClock::now();result.expires=cached.expires;result.generation=homePosterGeneration;
            result.revision=homePosterRevision;result.cacheEpoch=epoch;result.artStatus={true,0,"Privater Artwork-Cache"};
            if(firstPosterSubmit==PerfClock::time_point{})firstPosterSubmit=PerfClock::now();
            applyHomePoster(std::move(result));
        }
    }
    void scheduleVisibleHomePoster(){
        if(searchActive||photosActive||settingsActive||recordingsActive||
           timelineActive||recordingDetails||homeProgrammeDetails)return;
        // Static local genre assets must not wait behind network/MP3
        // poster jobs. One bounded batch in the same dispatcher and LRU,
        // only for visible cards, coalesces aliases and one completion.
        if(!homePosterJobs.count("genreart:batch")){
            struct GenreWork {std::string key;suiteosd::GenreHomeAsset asset;unsigned long long traceId;};
            std::vector<GenreWork> work;
            std::set<std::string> seen;
            auto scan=[&](const HomeRail &rail,int first,int selected){
                if(!rail.status.ok)return;
                const auto &cards=rail.page.cards;
                const int n=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(cards.size())-first));
                suiteosd::HomeFocusedFirst(first,n,selected,[&](int i){
                    const auto &card=cards[i];const auto key=genrePosterKey(card);
                    if(key.empty()||publicHomePosters.find(key)!=publicHomePosters.end()||!seen.insert(key).second)return;
                    const bool music=card.kind==suiteosd::CoreHomeCard::Kind::Music;
                    work.push_back({key,music?suiteosd::MusicGenreHomeMotif(card.title):
                        suiteosd::GenreHomeMotif(card.key,card.title),traceArtworkId(key)});
                });
            };
            if(!homeCollections.empty()){
                const auto &col=homeCollections.back();scan(col.rail,col.first,col.selected);
            }else suiteosd::HomeFocusedFirst(nav.firstVisibleSection,HL::rows,nav.section,[&](int section){
                if(section!=suiteosd::Navigation::kGenres&&section!=suiteosd::Navigation::kMusicGenres)return;
                const auto it=homeRails.find(section);
                if(it!=homeRails.end())scan(it->second,nav.firstCard[section],nav.card[section]);
            });
            if(!work.empty()){
                const auto generation=homePosterGeneration;const auto cancel=detailCancel;
                const int w=X(HL::posterW),filmH=Y(HL::posterH),musicH=Y(HL::posterW);
                homePosterJobs.emplace("genreart:batch",suiteosd::dispatchAsync("genre_artwork_submit",
                    [work=std::move(work),generation,cancel,w,filmH,musicH]{
                    HomePosterRead batch;
                    for(const auto &item:work){
                        if(cancel->load())break;
                        HomePosterRead result;result.key=item.key;result.generation=generation;
                        suiteosd::homeJobRail(item.asset.music?suiteosd::Navigation::kMusicGenres:suiteosd::Navigation::kGenres,
                            int(item.asset.music?suiteosd::HomeKind::MusicGenres:suiteosd::HomeKind::Genres),true,item.traceId,generation,0,"artwork");
                        suiteosd::homeTrace(item.asset.music?"music_genre_begin":"film_genre_begin");
                        result.poster=suiteosd::ReadGenreHomeArtwork(item.asset,w,item.asset.music?musicH:filmH);
                        suiteosd::homeTrace(item.asset.music?"music_genre_end":"film_genre_end");
                        result.artStatus={result.poster.valid(),0,result.poster.valid()?"Lokales Genre-Artwork":"Genre-SVG nicht lesbar: "+item.asset.slug};
                        batch.genreBatch.push_back(std::move(result));
                    }
                    return batch;
                },cancel));
            }
        }
        // MP3's native artwork service has one outstanding request; share
        // the existing Home worker budget and LRU with recording artwork.
        if(homePosterJobs.size()<suiteosd::kHomePosterWorkers&&std::none_of(homePosterJobs.begin(),homePosterJobs.end(),
            [](const auto &v){return v.first.rfind("music:",0)==0;})){
            const suiteosd::CoreHomeCard *music=nullptr,*musicRetry=nullptr;
            int musicSection=-1,retrySection=-1;
            bool retryMusic=false;
            auto scanMusic=[&](const HomeRail &rail,int first,int selected,int section){
                if(music||!rail.status.ok||rail.loading||rail.stale||!rail.attempted)return;
                const int n=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(rail.page.cards.size())-first));
                suiteosd::HomeFocusedFirst(first,n,selected,[&](int i){
                    const auto &card=rail.page.cards[i];const auto key=musicPosterKey(card);
                    if(music||key.empty())return;
                    const auto it=publicHomePosters.find(key);
                    if(it==publicHomePosters.end()||it->second.revision!=seenMusicRevision){music=&card;musicSection=section;}
                    else if(!musicRetry&&!it->second.poster.valid()&&suiteosd::RetryNativeMusicPoster(
                        it->second.artStatus.ok,it->second.artStatus.message,it->second.retries)){
                        musicRetry=&card;retrySection=section;
                    }
                });
            };
            if(!homeCollections.empty()){
                const auto &col=homeCollections.back();scanMusic(col.rail,col.first,col.selected,-1);
            }else suiteosd::HomeFocusedFirst(nav.firstVisibleSection,HL::rows,nav.section,[&](int section){
                const auto it=homeRails.find(section);
                if(it!=homeRails.end())scanMusic(it->second,nav.firstCard[section],nav.card[section],section);
            });
            // A busy/aborted cover must not starve other unseen albums.
            if(!music&&musicRetry){music=musicRetry;musicSection=retrySection;retryMusic=true;}
            if(music){
                const auto key=musicPosterKey(*music);const auto id=music->music.artworkTrackId;
                const auto generation=homePosterGeneration,revision=seenMusicRevision;const int w=X(HL::posterW),h=Y(HL::posterW);
                const auto cancel=detailCancel;
                const auto traceId=traceArtworkId(key);
                homePosterJobs.emplace(key,suiteosd::dispatchAsync("music_artwork_submit",[key,id,generation,revision,w,h,cancel,traceId,musicSection,retryMusic]{
                    suiteosd::homeJobRail(musicSection,-1,true,traceId,generation,revision,retryMusic?"retry":"artwork");
                    HomePosterRead result;result.key=key;result.generation=generation;result.revision=revision;
                    result.retries=retryMusic?1:0;
                    result.artStatus=suiteosd::ReadNativeMusicArtwork(id,w,h,result.poster,*cancel);return result;
                },cancel));
            }
        }
        if(homePosterJobs.size()<suiteosd::kHomePosterWorkers&&homeCollections.empty()&&
            std::none_of(homePosterJobs.begin(),homePosterJobs.end(),[](const auto &v){return v.first.rfind("photo:",0)==0;})){
            const int section=suiteosd::Navigation::kPhotos;
            const auto it=homeRails.find(section);
            if(section>=nav.firstVisibleSection&&section<nav.firstVisibleSection+HL::rows&&
                it!=homeRails.end()&&it->second.status.ok&&it->second.attempted&&!it->second.loading&&!it->second.stale){
                const auto &cards=it->second.page.cards;
                const int first=nav.firstCard[section];
                const int n=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(cards.size())-first));
                const suiteosd::CoreHomeCard *candidate=nullptr;
                suiteosd::HomeFocusedFirst(first,n,nav.card[section],[&](int i){
                    const auto key=photoPosterKey(cards[i]);
                    if(!candidate&&!key.empty()&&publicHomePosters.find(key)==publicHomePosters.end())candidate=&cards[i];
                });
                if(candidate){
                    const auto photo=candidate->photo;const auto key=photoPosterKey(*candidate);
                    const auto generation=homePosterGeneration;const auto cancel=detailCancel;
                    const int w=X(HL::posterW),h=Y(HL::posterW*3/4);
                    const auto traceId=traceArtworkId(key);
                    homePosterJobs.emplace(key,suiteosd::dispatchAsync("photo_artwork_submit",[photo,key,generation,cancel,w,h,traceId]{
                        suiteosd::homeJobRail(suiteosd::Navigation::kPhotos,int(suiteosd::HomeKind::Photos),true,traceId,generation,0,"artwork");
                        HomePosterRead result;result.key=key;result.generation=generation;
                        result.artStatus=suiteosd::ReadNativePhotoArtwork(photo,w,h,result.poster,*cancel);return result;
                    },cancel));
                }
            }
        }
        if(homePosterJobs.size()<suiteosd::kHomePosterWorkers&&homeCollections.empty()&&
            std::none_of(homePosterJobs.begin(),homePosterJobs.end(),[](const auto &v){return v.first.rfind("historymusic:art:",0)==0;})){
            const int section=suiteosd::Navigation::kMusicHistory;
            const auto it=homeRails.find(section);
            if(section>=nav.firstVisibleSection&&section<nav.firstVisibleSection+HL::rows&&
               it!=homeRails.end()&&it->second.status.ok&&it->second.attempted&&!it->second.loading&&!it->second.stale){
                const auto &cards=it->second.page.cards;
                const int first=nav.firstCard[section];
                const int n=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(cards.size())-first));
                const suiteosd::CoreHomeCard *candidate=nullptr,*retry=nullptr;
                suiteosd::HomeFocusedFirst(first,n,nav.card[section],[&](int i){
                    const auto key=historyPosterKey(cards[i]);if(candidate||key.empty())return;
                    const auto old=publicHomePosters.find(key);
                    if(old==publicHomePosters.end()||old->second.revision!=seenMusicHistoryRevision)candidate=&cards[i];
                    else if(!retry&&suiteosd::RetryHomePoster(old->second.artStatus.ok,
                        old->second.artStatus.http,old->second.artStatus.message,old->second.retries))retry=&cards[i];
                });
                const bool retrying=!candidate&&retry;
                if(retrying)candidate=retry;
                if(candidate){
                    const auto key=historyPosterKey(*candidate);const auto id=candidate->historyTrackId;
                    const auto generation=historyArtworkGeneration,revision=seenMusicHistoryRevision;
                    const std::string origin=gCoreUrl,profile=deviceProfilePath();const auto cancel=detailCancel;
                    const int w=X(HL::posterW),h=Y(HL::posterW);
                    const auto traceId=traceArtworkId(key);
                    homePosterJobs.emplace(key,suiteosd::dispatchAsync("music_history_artwork_submit",[key,id,generation,revision,origin,profile,cancel,w,h,traceId,retrying]{
                        suiteosd::homeJobRail(suiteosd::Navigation::kMusicHistory,int(suiteosd::HomeKind::MusicHistory),true,traceId,generation,revision,retrying?"retry":"artwork");
                        HomePosterRead result;result.key=key;result.generation=generation;result.revision=revision;
                        result.retries=retrying?1:0;
                        suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential credential;
                        if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,credential)||!client.setDeviceCredential(credential)){
                            result.artStatus={false,0,"Keine Geräteanmeldung"};return result;
                        }
                        std::string bytes;result.artStatus=client.publicMusicArtwork("default",id,bytes);
                        if(result.artStatus.ok&&!bytes.empty()&&!cancel->load())result.poster=suiteosd::LoadArtworkBytes(bytes,w,h);
                        return result;
                    },cancel));
                }
            }
        }
        while(homePosterJobs.size()<suiteosd::kHomePosterWorkers){
        const suiteosd::CoreSearchRecording *candidate=nullptr,*stale=nullptr,*retry=nullptr,*metadata=nullptr;
        struct TraceChoice {int section=-1;bool visible=false;};
        TraceChoice candidateTrace,staleTrace,retryTrace,metadataTrace;
        bool visibleRailPending=false;
        auto scan=[&](const HomeRail &rail,int first,int selected,int section,bool visible=true,bool history=false){
            if(!rail.status.ok||candidate)return;
            const int count=std::max(0,std::min(HL::visibleColumns(nav.ExpandedSidebar()),int(rail.page.cards.size())-first));
            suiteosd::HomeFocusedFirst(first,count,selected,[&](int i){
                if(candidate)return;
                const auto &card=rail.page.cards[i];
                if((card.kind!=suiteosd::CoreHomeCard::Kind::Recording&&
                    card.recording.preferredArtworkId.empty())||
                   card.recording.id.rfind("rec_",0)!=0||
                   homePosterJobs.count(homePosterKey(card.recording)))return;
                // Retain already drawn pixels while the authoritative rail
                // is being refreshed, but never start a job for its old cards
                // (including cache misses after an eviction).
                if(!rail.attempted||rail.loading||rail.stale)return;
                auto *cached=publicHomePoster(card.recording);
                if(!cached){candidate=&card.recording;candidateTrace={section,visible};return;}
                const auto &wanted=card.recording.preferredArtworkId;
                // A fresh authorized compact projection confirms the exact
                // image. Reuse its still-private, unexpired pixels directly
                // instead of dispatching another job/copy. no-store and
                // expired images still follow the normal SSE revalidation.
                if(cached->revision!=homePosterRevision&&!wanted.empty()&&wanted==cached->assetId&&
                    cached->artStatus.ok&&cached->poster.valid()&&PerfClock::now()<cached->expires){
                    cached->revision=homePosterRevision;cached->attemptedArtworkIds={wanted};
                    cached->retries=0;
                    suiteosd::homeTrace("poster_revision_cache_hit");
                }
                const bool unseenExact=!wanted.empty()&&wanted!=cached->assetId&&
                    !cached->attemptedArtworkIds.count(wanted);
                if(!retry&&cached->revision==homePosterRevision&&!unseenExact&&
                   !cached->poster.valid()&&suiteosd::RetryHomePoster(
                       cached->artStatus.ok,cached->artStatus.http,cached->artStatus.message,cached->retries))
                    {retry=&card.recording;retryTrace={section,visible};}
                if(!stale&&(cached->revision!=homePosterRevision||unseenExact)){stale=&card.recording;staleTrace={section,visible};}
                if(visible&&!metadata&&!unseenExact&&cached->revision==homePosterRevision&&
                   (!cached->detailAttempted||cached->detailRevision!=homePosterRevision)&&
                   (history||(!card.recording.nativeMatchProof.empty()||(!wanted.empty()&&!card.recording.canonicalTitle&&!card.recording.title.empty())))&&
                   cached->artStatus.http!=401&&cached->artStatus.http!=403)
                    {metadata=&card.recording;metadataTrace={section,visible};}
            });
        };
        if(!homeCollections.empty()){
            const auto &collection=homeCollections.back();
            const int root=collection.kind==suiteosd::HomeKind::Series?suiteosd::Navigation::kSeries:
                collection.kind==suiteosd::HomeKind::Root&&!collection.key.empty()?suiteosd::Navigation::kFolders:-1;
            if(root>=0){
                const auto it=homeRails.find(root);
                if(it==homeRails.end()||!it->second.attempted||it->second.loading||it->second.stale)return;
            }
            visibleRailPending=!collection.rail.attempted||collection.rail.loading||collection.rail.stale;
            scan(collection.rail,collection.first,collection.selected,root,true,suiteosd::IsPersonalHistory(collection.kind));
        }else {
            const int first=nav.firstVisibleSection;
            suiteosd::HomeFocusedFirst(first,HL::rows,nav.section,[&](int section){
                auto it=homeRails.find(section);
                // Only recording rails share the network poster path; local
                // Music/Photos/genre readiness must not block other images.
                using N=suiteosd::Navigation;
                const bool recording=section>=3&&section<N::kMusicAlbums&&section!=N::kGenres&&section!=N::kFolders&&section!=N::kVideoNew;
                if(recording&&(it==homeRails.end()||!it->second.attempted||it->second.loading||it->second.stale))
                    visibleRailPending=true;
                if(it!=homeRails.end())scan(it->second,std::max(0,nav.firstCard[section]-homeLocalCount(section)),nav.card[section]-homeLocalCount(section),section,true,suiteosd::IsPersonalHistory(homeRailKind(section)));
            });
        }
        // Complete visible image work before optional title enrichment and
        // adjacent prefetch. A metadata-only read occupies at most one slot
        // and cannot hold a known image hostage until its HTTP response.
        // The same recording can occur in history and a compact rail. A
        // later exact-ID cache hit may have satisfied an earlier stale pick.
        auto stillStale=[&](const auto *row){
            if(!row)return false;
            const auto *cached=publicHomePoster(*row);
            return !cached||cached->revision!=homePosterRevision||
                (!row->preferredArtworkId.empty()&&row->preferredArtworkId!=cached->assetId&&
                 !cached->attemptedArtworkIds.count(row->preferredArtworkId));
        };
        if(!stillStale(stale))stale=nullptr;
        bool retrying=!candidate&&retry;
        if(retrying){candidate=retry;candidateTrace=retryTrace;}
        if(!candidate){candidate=stale;candidateTrace=staleTrace;}
        const bool metadataOnly=!candidate&&metadata&&homePosterJobs.empty()&&!visibleRailPending;
        if(metadataOnly){candidate=metadata;candidateTrace=metadataTrace;}
        if(!candidate&&!metadata&&homeCollections.empty()&&
           suiteosd::AllowHomePosterLookahead(visibleRailPending,homePosterJobs.size())){
            const int first=nav.firstVisibleSection;
            for(int section:{first+HL::rows,first-1}){
                auto it=homeRails.find(section);
                if(it!=homeRails.end())scan(it->second,std::max(0,nav.firstCard[section]-homeLocalCount(section)),nav.card[section]-homeLocalCount(section),section,false);
                if(candidate)break;
            }
            if(!stillStale(stale))stale=nullptr;
            retrying=!candidate&&retry;
            if(retrying){candidate=retry;candidateTrace=retryTrace;}
            if(!candidate){candidate=stale;candidateTrace=staleTrace;}
        }
        if(!candidate)return;
        const auto row=*candidate;
        const std::string origin=gCoreUrl,profile=deviceProfilePath();
        const auto generation=homePosterGeneration,revision=homePosterRevision;
        const int w=X(HL::posterW),h=Y(HL::posterH);
        auto *privateArtwork=&nativeHome.privateArtwork;
        const auto cacheEpoch=privateArtwork->epoch();
        std::vector<std::string> names;
        if(row.backendId=="default"&&(row.preferredArtworkId.empty()||!row.nativeMatchProof.empty()))
            for(const auto &rec:data.recordings)names.push_back(rec.fileName);
        if(!posterSubmitted)firstPosterSubmit=PerfClock::now();
        if(!metadataOnly){++posterSubmitted;if(retrying)++posterRetried;}
        const auto posterKey=homePosterKey(row);
        const auto traceId=traceArtworkId(posterKey);
        homePosterJobs.emplace(posterKey,suiteosd::dispatchAsync(metadataOnly?"poster_metadata_submit":"poster_submit",[row,origin,profile,generation,revision,w,h,privateArtwork,cacheEpoch,retrying,metadataOnly,candidateTrace,traceId,names=std::move(names)]{
            suiteosd::homeJobRail(candidateTrace.section,-1,candidateTrace.visible,traceId,generation,revision,
                                  metadataOnly?"metadata":retrying?"retry":"artwork");
            HomePosterRead result;result.key=homePosterKey(row);result.generation=generation;result.revision=revision;result.cacheEpoch=cacheEpoch;
            result.retries=retrying?1:0;
            result.metadataOnly=metadataOnly;
            result.detailAttempted=metadataOnly||row.preferredArtworkId.empty()||!row.nativeMatchProof.empty();
            if(result.detailAttempted)result.detailRevision=revision;
            result.requestedArtworkId=row.preferredArtworkId;
            if(!metadataOnly&&!row.preferredArtworkId.empty())result.attemptedArtworkIds.insert(row.preferredArtworkId);
            try {
            suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential saved;
            if(!suiteosd::loadDeviceProfile(profile,origin,saved)||!client.setDeviceCredential(saved))return result;
            // Exact IDs use the existing authenticated artwork route/cache
            // immediately. Optional title readback is a separate completion.
            if(result.detailAttempted){
                if(!row.nativeMatchProof.empty())
                    result.detailStatus=client.resolveHomeRecording(row,names,result.detail,result.nativeId);
                else{
                    result.detailStatus=client.publicRecordingDetail(row,result.detail,!names.empty());
                    if(result.detailStatus.ok)
                        result.nativeId=suiteosd::matchNativeRecording(row,result.detail.nativeMatchProof,names);
                }
            }
            const auto scope=client.artworkCredentialScope();
            const NativeHomeCache::PrivateKey key{scope,row.backendId,homePosterIdentity(row),w,h};
            if(result.detailStatus.http==401||result.detailStatus.http==403){
                privateArtwork->eraseFor(cacheEpoch,key);return result;
            }
            if(metadataOnly)return result;
            suiteosd::homeTrace("poster_cache_lookup_begin");
            const auto cached=scope.empty()?decltype(privateArtwork->get(key)){}:privateArtwork->getFor(cacheEpoch,key);
            suiteosd::homeTrace("poster_cache_lookup_end");
            std::string bytes;int maxAge=0;
            auto began=std::chrono::steady_clock::now();
            const auto exact=row.preferredArtworkId.empty()?result.detail.posterArtworkId:row.preferredArtworkId;
            if(!exact.empty()&&cached.asset==exact&&cached.pixels.valid()&&began<cached.expires){
                result.assetId=exact;result.poster=cached.pixels;result.fetched=began;result.expires=cached.expires;
                result.artStatus={true,0,"Privater Artwork-Cache"};
                suiteosd::homeTrace("poster_cache_hit");
                return result;
            }
            suiteosd::homeTrace("poster_cache_miss");
            result.artStatus=client.publicRecordingArtwork(row,bytes,&result.assetId,cached.asset,&maxAge,{},true,exact);
            if(result.artStatus.ok&&!cached.asset.empty()&&result.assetId==cached.asset&&bytes.empty()){
                if(std::chrono::steady_clock::now()<cached.expires){
                    result.poster=cached.pixels;result.fetched=began;result.expires=cached.expires;
                    suiteosd::homeTrace("poster_revalidation_hit");
                    return result;
                }
                began=std::chrono::steady_clock::now();
                result.artStatus=client.publicRecordingArtwork(row,bytes,&result.assetId,{},&maxAge,{},true,exact);
            }
            if(result.artStatus.ok&&!bytes.empty()){
                auto decoded=suiteosd::LoadArtworkBytes(bytes,std::min(1024,w*2),std::min(1024,h*2));
                suiteosd::homeTrace("poster_scale_begin");
                result.poster=suiteosd::CoverHomePoster(std::move(decoded),w,h,0);
                suiteosd::homeTrace("poster_scale_end");
                result.fetched=std::chrono::steady_clock::now();
                if(!scope.empty()&&maxAge>0){result.expires=began+std::chrono::seconds(maxAge);
                    privateArtwork->putFor(cacheEpoch,key,{result.assetId,result.poster,result.expires});}
            }else if(result.artStatus.http==401||result.artStatus.http==403||(result.artStatus.ok&&result.assetId.empty())){
                privateArtwork->eraseFor(cacheEpoch,key);
            }
            }catch(const std::exception &){
                // A failed job is a resolved attempt for this revision, not a
                // reason to abandon the other visible cards or retry in a loop.
                esyslog("suiteosd: public Home poster preparation failed");
            }
            return result;
        },detailCancel));
        }
    }
    std::vector<std::string> finishHomePosters(){
        std::vector<std::string> changed;
        for(auto it=homePosterJobs.begin();it!=homePosterJobs.end();){
            if(it->second.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
            auto result=it->second.get();
            it=homePosterJobs.erase(it);
            if(!result.genreBatch.empty()){
                for(auto &entry:result.genreBatch){
                    auto key=applyHomePoster(std::move(entry));
                    if(!key.empty())changed.push_back(std::move(key));
                }
            }else if(!result.key.empty()){
                auto key=applyHomePoster(std::move(result));
                if(!key.empty())changed.push_back(std::move(key));
            }
        }
        return changed;
    }
    std::string applyHomePoster(HomePosterRead result){
        if(result.cacheEpoch&&!nativeHome.privateArtwork.current(result.cacheEpoch)){++posterDiscarded;return {};}
        if(result.key.rfind("historymusic:art:",0)==0){
            if(result.generation!=historyArtworkGeneration||result.revision!=seenMusicHistoryRevision)return {};
            const auto key=result.key;
            auto old=publicHomePosters.find(key);
            if(old!=publicHomePosters.end()){
                if(suiteosd::RetainMusicHistoryPoster(old->second,result))return {};
                forgetComposite(old->second.poster);publicHomePosters.insertOrAssign(key,std::move(result));
            }
            else {if(publicHomePosters.size()>=homePosterCapacity())publicHomePosters.evictOldest([&](const auto &,const auto &entry){forgetComposite(entry.poster);});publicHomePosters.emplace(key,std::move(result));}
            return key;
        }
        if(result.key.rfind("music:",0)==0||result.key.rfind("photo:",0)==0||result.key.rfind("genreart:",0)==0){
            if(result.generation!=homePosterGeneration||(result.key.rfind("music:",0)==0&&result.revision!=seenMusicRevision))return {};
            if(result.key.rfind("music:",0)==0){
                suiteosd::homeTrace(result.poster.valid()?"music_artwork_ready":"music_artwork_unavailable");
                if(!result.artStatus.ok)dsyslog("suiteosd: native music artwork: %s",result.artStatus.message.c_str());
            }
            if(result.key.rfind("genreart:",0)==0){
                suiteosd::homeTrace(result.poster.valid()?"genre_artwork_ready":"genre_artwork_unavailable");
                if(!result.artStatus.ok)esyslog("suiteosd: %s",result.artStatus.message.c_str());
            }
            const auto key=result.key;
            auto old=publicHomePosters.find(key);
            if(old!=publicHomePosters.end()){
                if(!result.artStatus.ok){
                    old->second.revision=result.revision;
                    // Retain already valid pixels. Remember the bounded
                    // retry outcome instead of marking a transient miss as
                    // an implicitly successful cover for this revision.
                    if(!old->second.poster.valid()){
                        old->second.artStatus=result.artStatus;
                        old->second.retries=result.retries;
                    }
                    return {};
                }
                forgetComposite(old->second.poster);
                publicHomePosters.insertOrAssign(key,std::move(result));
            }else{
                if(publicHomePosters.size()>=homePosterCapacity())
                    publicHomePosters.evictOldest([&](const auto &,const auto &entry){forgetComposite(entry.poster);});
                publicHomePosters.emplace(key,std::move(result));
            }
            return key;
        }
        if(result.generation!=homePosterGeneration||result.revision!=homePosterRevision){++posterDiscarded;return {};}
        const auto key=result.key;
        if(result.detailStatus.ok&&!result.nativeId.empty()&&result.artStatus.http!=401&&result.artStatus.http!=403){
            const auto sep=key.find('\n');
            if(sep!=std::string::npos){suiteosd::CoreSearchRecording row;row.backendId=key.substr(0,sep);row.id=key.substr(sep+1);row.title=result.detail.title;
                detailRows[result.nativeId]=row;
                if(suiteosd::ReuseRecordingCardDetail(row.backendId,row.id)&&result.artStatus.http!=401&&result.artStatus.http!=403&&
                   recordingMeta.find(result.nativeId)==recordingMeta.end()){
                    auto meta=cardMetadata(result.detail.recordingMetadata);
                    meta.verifiedRow=std::move(row);meta.posterArtworkId=result.detail.posterArtworkId;
                    retainRecordingMeta(result.nativeId,std::move(meta));
                }}
        }
        auto old=publicHomePosters.find(key);
        const bool denied=result.detailStatus.http==401||result.detailStatus.http==403||
                          result.artStatus.http==401||result.artStatus.http==403;
        if(!denied&&result.artStatus.ok&&result.poster.valid()){
            ++posterAccepted;
            if(firstPosterAcceptedUs<0)firstPosterAcceptedUs=suiteosd::slowUs(firstPosterSubmit);
        }
        if(old==publicHomePosters.end()){
            if(publicHomePosters.size()>=homePosterCapacity())
                publicHomePosters.evictOldest([&](const auto &,const auto &entry){forgetComposite(entry.poster);});
            if(denied){result.poster={};result.detail={};result.nativeId.clear();result.assetId.clear();}
            publicHomePosters.emplace(key,std::move(result));return key;
        }
        auto &cached=old->second;
        if(cached.revision!=result.revision)cached.attemptedArtworkIds.clear();
        cached.revision=result.revision;
        if(result.detailAttempted){cached.detailAttempted=true;cached.detailRevision=result.detailRevision;}
        if(!result.metadataOnly){
            cached.requestedArtworkId=std::move(result.requestedArtworkId);
            cached.retries=result.retries;cached.artStatus=result.artStatus;
            cached.attemptedArtworkIds.insert(result.attemptedArtworkIds.begin(),result.attemptedArtworkIds.end());
        }
        bool changed=false;
        if(denied){
            forgetComposite(cached.poster);cached.poster={};cached.detail={};
            cached.nativeId.clear();cached.assetId.clear();cached.fetched={};cached.expires={};
            cached.detailStatus={};
            if(result.metadataOnly)cached.artStatus=result.detailStatus;
            return key;
        }
        if(result.detailStatus.ok){
            changed=!cached.detailStatus.ok||cached.nativeId!=result.nativeId||cached.detail.title!=result.detail.title||
                cached.detail.subtitle!=result.detail.subtitle||cached.detail.description!=result.detail.description||
                cached.detail.startTime!=result.detail.startTime||
                cached.detail.metadataSeriesTitle!=result.detail.metadataSeriesTitle||
                cached.detail.recordingMetadata.season!=result.detail.recordingMetadata.season||
                cached.detail.recordingMetadata.episodeNumber!=result.detail.recordingMetadata.episodeNumber;
            cached.detailStatus=result.detailStatus;
            cached.nativeId=std::move(result.nativeId);cached.detail=std::move(result.detail);
        }
        // Keep successful pixels until a valid replacement is decoded.
        // A reconnect or a transient error is not a new empty poster.
        if(!result.metadataOnly&&result.artStatus.ok&&!result.reused){
            if(result.poster.valid()){
                if(cached.poster.width!=result.poster.width||cached.poster.height!=result.poster.height||
                   cached.poster.argb!=result.poster.argb){
                    forgetComposite(cached.poster);cached.poster=std::move(result.poster);changed=true;
                }
                cached.assetId=std::move(result.assetId);cached.fetched=result.fetched;cached.expires=result.expires;
            }else if(result.assetId.empty()&&cached.poster.valid()){
                // An authoritative empty manifest means the image was removed.
                forgetComposite(cached.poster);cached.poster={};cached.assetId.clear();cached.fetched={};cached.expires={};changed=true;
            }
        }
        return changed?key:std::string{};
    }
    void drawHomeLocalVideoCard(const suiteosd::VideoEntry &entry,int x,int top,bool focus){
        drawVideoCardArtwork(entry,x,top,focus,true);
        const auto position=videoBookmarks.position(entry);
        const auto title=videoDisplayTitle(entry);
        portraitTitle(x,top,title,position.position>0?position.label():"Videothek · Lokal");
        if(position.position>0&&position.duration>0)playbackMeter(x+8,top+HL::cardHeight-8,HL::cardWidth-16,position.position,position.duration);
        if(traceRailDrawing)traceRailDrawing->record(true,videoPoster(entry)!=nullptr);
    }
    void drawCoreCards(const HomeRail &rail,int first,int selected,int y,bool focus,bool moreCard=false,bool history=false,int localSection=-1) {
        const int prefix=homeLocalCount(localSection);
        if(traceRailDrawing)traceRailDrawing->state=prefix?1:rail.status.ok?(rail.page.cards.empty()?2:1):(!rail.attempted||rail.loading?0:3);
        if(!rail.status.ok&&!prefix){
            print(homeLeft(),y+58,(!rail.attempted||rail.loading)?"Wird geladen …":
                suiteosd::HomeReadStatusText(rail.status),fontSmall,kMuted,940);
            return;
        }
        if(!prefix&&rail.page.cards.empty()&&!(moreCard&&rail.page.hasMore)){
            print(homeLeft(),y+65,"Keine Einträge vorhanden",fontBody,kMuted);return;
        }
        const int size=prefix+(rail.status.ok?int(rail.page.cards.size()):0);
        for(int col=0;col<HL::visibleColumns(nav.ExpandedSidebar())&&first+col<size+(moreCard&&rail.page.hasMore?1:0);++col){
            const int index=first+col,x=homeCardX(col),top=y+HL::titleHeight;
            if(index<prefix){drawHomeLocalVideoCard(*homeLocalEntry(localSection,index),x,top,focus&&index==selected);continue;}
            if(index==size){
                portraitCard(x,top,focus&&index==selected);
                print(x+12,top+65,"Weitere",fontBody,kText,HL::cardWidth-24);
                print(x+12,top+95,"Aufnahmen",fontSmall,kText,HL::cardWidth-24);
                print(x+12,top+HL::cardHeight-30,"OK: Öffnen",fontSmall,kFocus,HL::cardWidth-24);
                continue;
            }
            const auto &card=rail.page.cards[index-prefix];
            if(card.kind==suiteosd::CoreHomeCard::Kind::Photo||card.kind==suiteosd::CoreHomeCard::Kind::PhotoLibrary){
                const int w=HL::cardWidth,h=w*3/4;
                cinemaPanel(x,top,w,h+64,HL::radius,focus&&index==selected?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Poster);
                const auto key=photoPosterKey(card);const auto loaded=publicHomePosters.find(key);
                if(traceRailDrawing&&card.kind==suiteosd::CoreHomeCard::Kind::Photo)
                    traceRailDrawing->record(true,!key.empty()&&loaded!=publicHomePosters.end()&&loaded->second.poster.valid());
                if(!key.empty()&&loaded!=publicHomePosters.end()&&loaded->second.poster.valid()){
                    const auto &art=loaded->second.poster;
                    drawCinemaImage(art,X(x)+(X(w)-art.width)/2,Y(top)+(Y(h)-art.height)/2);
                }else {
                    auto glyph=suiteosd::CinematicSidebarGlyph(suiteosd::Navigation::kPicturesItem,std::max(1,X(48)));
                    suiteosd::OpaqueArtwork(glyph,kSurface);
                    drawCinemaImage(glyph,X(x+w/2)-glyph.width/2,Y(top+h/2)-glyph.height/2);
                }
                printFit(x+8,top+h+6,card.title,fontCinemaCard,kText,w-16);
                printFit(x+8,top+h+30,card.subtitle,fontCinemaMeta,kMuted,w-16);
            }else if(card.kind==suiteosd::CoreHomeCard::Kind::Music||card.kind==suiteosd::CoreHomeCard::Kind::MusicLibrary||card.kind==suiteosd::CoreHomeCard::Kind::MusicHistory){
                const int side=HL::cardWidth,cardH=side+64;
                cinemaPanel(x,top,side,cardH,HL::radius,focus&&index==selected?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Poster);
                const auto key=cardPosterKey(card);
                const auto loaded=publicHomePosters.find(key);
                if(traceRailDrawing&&card.kind!=suiteosd::CoreHomeCard::Kind::MusicLibrary)
                    traceRailDrawing->record(card.kind==suiteosd::CoreHomeCard::Kind::MusicHistory||
                        card.music.rail!=suiteosd::MusicHomeRail::Playlists||!key.empty(),
                        !key.empty()&&loaded!=publicHomePosters.end()&&loaded->second.poster.valid());
                if(!key.empty()&&loaded!=publicHomePosters.end()&&loaded->second.poster.valid()){
                    const auto &art=loaded->second.poster;
                    drawCinemaImage(art,X(x)+(X(side)-art.width)/2,Y(top)+(Y(side)-art.height)/2);
                }else {
                    auto glyph=suiteosd::CinematicSidebarGlyph(suiteosd::Navigation::kMusicItem,std::max(1,X(48)));
                    suiteosd::OpaqueArtwork(glyph,kSurface);
                    drawCinemaImage(glyph,X(x+side/2)-glyph.width/2,Y(top+side/2)-glyph.height/2);
                }
                printFit(x+8,top+side+6,card.title,fontCinemaCard,kText,side-16);
                printFit(x+8,top+side+30,card.subtitle,fontCinemaMeta,kMuted,side-16);
            }else if(card.kind==suiteosd::CoreHomeCard::Kind::Genre){
                const auto loaded=publicHomePosters.find(genrePosterKey(card));
                if(traceRailDrawing)traceRailDrawing->record(true,loaded!=publicHomePosters.end()&&loaded->second.poster.valid());
                portraitCard(x,top,focus&&index==selected,loaded!=publicHomePosters.end()?&loaded->second.poster:nullptr);
                portraitTitle(x,top,card.title,card.subtitle);
            }else if(card.kind==suiteosd::CoreHomeCard::Kind::Recording){
                const auto *loaded=publicHomePoster(card.recording);
                const auto *local=findRecording(loaded&&!loaded->nativeId.empty()?loaded->nativeId:card.recording.nativeId);
                const bool native=local&&card.recording.backendId=="default";
                const auto *poster=loaded&&loaded->poster.valid()?&loaded->poster:
                    native&&card.recording.id.empty()?&recordingPoster(*local,HL::posterW,HL::posterH):nullptr;
                static const suiteosd::Artwork emptyPoster;
                const bool loading=!loaded&&!card.recording.id.empty();
                portraitCard(x,top,focus&&index==selected,poster?poster:&emptyPoster,loading);
                if(traceRailDrawing)traceRailDrawing->record(true,poster&&poster->valid());
                std::string subtitle=!card.seriesKey.empty()?card.subtitle:card.completed?"Angesehen":card.position>=0?playbackClock(card.position):std::string{};
                const bool compact=!card.recording.preferredArtworkId.empty()||!card.seriesKey.empty();
                const bool canonicalDetail=loaded&&(!loaded->detail.metadataSeriesTitle.empty()||
                    !loaded->detail.metadataProviderTitle.empty());
                std::string title=card.seriesKey.empty()&&!card.recording.canonicalTitle&&loaded&&loaded->detailStatus.ok&&
                    ((!compact&&!loaded->detail.title.empty())||canonicalDetail)?loaded->detail.title:
                    native&&card.recording.id.empty()?homeRecordingTitle(*local,card.title):card.title;
                if(history&&loaded&&loaded->detailStatus.ok&&canonicalDetail){
                    title=loaded->detail.title;
                    if(!loaded->detail.metadataSeriesTitle.empty()){
                        const auto label=suiteosd::HistoryEpisodeLabel(loaded->detail.recordingMetadata);
                        if(!label.empty())subtitle=label;
                    }
                }
                portraitTitle(x,top,title,subtitle,!compact&&loaded&&!loaded->detail.subtitle.empty()?loaded->detail.subtitle:
                              native&&card.recording.id.empty()?homeRecordingEpisode(*local):card.seriesKey.empty()?card.subtitle:std::string{});
                playbackMeter(x+9,top+HL::cardHeight-9,HL::cardWidth-18,card.position,card.duration);
            }else{
                const auto *loaded=!card.recording.preferredArtworkId.empty()?publicHomePoster(card.recording):nullptr;
                if(traceRailDrawing)traceRailDrawing->record(!card.recording.preferredArtworkId.empty()||
                    card.kind==suiteosd::CoreHomeCard::Kind::Series||card.kind==suiteosd::CoreHomeCard::Kind::Season||
                    card.kind==suiteosd::CoreHomeCard::Kind::MovieCollection,loaded&&loaded->poster.valid());
                if(loaded&&loaded->poster.valid()){
                    portraitCard(x,top,focus&&index==selected,&loaded->poster);
                    portraitTitle(x,top,card.title,card.subtitle);
                }else if(card.kind==suiteosd::CoreHomeCard::Kind::Series||
                         card.kind==suiteosd::CoreHomeCard::Kind::Season||
                         card.kind==suiteosd::CoreHomeCard::Kind::MovieCollection){
                    static const suiteosd::Artwork emptyPoster;
                    portraitCard(x,top,focus&&index==selected,&emptyPoster,
                        !loaded&&!card.recording.preferredArtworkId.empty());
                    portraitTitle(x,top,card.title,card.subtitle);
                }else{
                    portraitCard(x,top,focus&&index==selected);
                    printFit(x+12,top+60,card.title,fontBody,kText,HL::cardWidth-24);
                    printFit(x+12,top+98,card.subtitle,fontSmall,kMuted,HL::cardWidth-24);
                }
            }
        }
    }
    void drawHomeRail(int section,int y) {
        if(!traceLifetime.id||!suiteosd::homeTraceEnabled()||railDrawPixmap){drawHomeRailContent(section,y);return;}
        auto &f=traceRailFrames[section];f={};f.section=section;f.first=nav.firstCard[section];
        traceRailDrawing=&f;
        drawHomeRailContent(section,y);
        traceRailDrawing=nullptr;
        f.composedNs=suiteosd::monotonicNs();
    }
    void weatherGlyph(suiteosd::WeatherIcon icon,int x,int y,int logicalSize,suiteosd::WeatherArtSlot slot){
        const auto &art=nativeHome.weatherArt(slot,icon);
        if(art.valid())drawCinemaImage(art,X(x)+(X(logicalSize)-art.width)/2,Y(y)+(Y(logicalSize)-art.height)/2);
    }
    void weatherGlyph(const cServiceWeatherPointV1 &p,int x,int y,int size,suiteosd::WeatherArtSlot slot){
        weatherGlyph(suiteosd::WeatherGlyph(p.icon),x,y,size,slot);
    }
    int weatherTextWidth(const std::string &text,const cFont *font)const{
        return font?(font->Width(text.c_str())*1600+width-1)/std::max(1,width):0;
    }
    void weatherCentered(int x,int y,int w,const std::string &text,const cFont *font,tColor color){
        const int offset=std::max(0,(w-weatherTextWidth(text,font))/2);
        printFit(x+offset,y,text,font,color,std::max(1,w-offset));
    }
    void drawWeatherRail(int y){
        const auto &w=nativeHome.weather();
        cinematicHeading(y,"Wettervorhersage"+(w.config.city.empty()?std::string{}:" · "+w.config.city));
        if(w.stale||w.config.refreshPending)printFit(homeLeft()+750,y+4,"Letzter verfügbarer Stand",fontCinemaMeta,kMuted,480);
        const int gap=14, cw=(HL::railRight-homeLeft()-4*gap-12)/5;
        for(int i=0;i<w.days();++i){
            const auto &p=w.forecast.daily[i];const int x=homeLeft()+i*(cw+gap),top=y+HL::titleHeight;
            const bool focus=!nav.sideFocused&&nav.section==suiteosd::Navigation::kWeather&&nav.card[nav.section]==i;
            cinemaPanel(x,top,cw,HL::cardHeight,HL::radius,focus?suiteosd::CinemaStyle::Focus:suiteosd::CinemaStyle::Poster);
            printFit(x+17,top+15,suiteosd::WeatherTime(p.timeStamp,"%a %d.%m."),fontBody,kText,cw-34);
            weatherGlyph(p,x+(cw-112)/2,top+53,112,suiteosd::WeatherArtSlot::Rail);
            const auto hi=suiteosd::WeatherDegrees(p.maxTemperature),lo=" / "+suiteosd::WeatherDegrees(p.minTemperature);
            const int hiW=weatherTextWidth(hi,fontTitle),loW=weatherTextWidth(lo,fontLarge);
            const int tx=x+std::max(12,(cw-hiW-loW)/2);
            printFit(tx,top+171,hi,fontTitle,kText,cw-24);
            printFit(tx+hiW,top+187,lo,fontLarge,0xFFA9D7F2u,std::max(1,x+cw-12-tx-hiW));
            weatherCentered(x+12,top+235,cw-24,p.summary,fontBody,kText);
            const auto rain=suiteosd::WeatherMetric(p.precipitationProbability*100,"%");
            const int rx=x+(cw-23-8-weatherTextWidth(rain,fontBody))/2;
            weatherGlyph(suiteosd::WeatherIcon::Drop,rx,top+276,23,suiteosd::WeatherArtSlot::Drop);
            printFit(rx+31,top+275,rain,fontBody,0xFFB8DCF5u,cw-24);
        }
    }
    void drawWeatherDetails(){
        restoreLivePreview();
        fill(0,0,1600,900,kBackground);drawHeader();
        const auto &w=nativeHome.weather();
        printFit(48,88,"Wetter"+(w.config.city.empty()?std::string{}:" · "+w.config.city),fontTitle,kText,1400);
        if(w.stale||w.config.refreshPending)printFit(48,150,"Letzter verfügbarer Stand",fontSmall,kMuted,1400);
        if(w.forecast.hasCurrent){
            const auto &p=w.forecast.current;
            weatherGlyph(p,48,184,104,suiteosd::WeatherArtSlot::DetailHero);
            printFit(170,190,suiteosd::WeatherDegrees(p.temperature)+" · "+p.summary,fontTitle,kText,1300);
            printFit(170,250,"Gefühlt "+suiteosd::WeatherDegrees(p.apparentTemperature)+(w.forecast.currentIsForecast?" · Vorhersage":"")+" · "+suiteosd::WeatherTime(p.timeStamp,"%d.%m. %H:%M"),fontBody,kMuted,1300);
            printFit(48,322,"Wind "+suiteosd::WeatherMetric(p.windSpeed,"km/h")+"   ·   Luftfeuchte "+suiteosd::WeatherMetric(p.humidity*100,"%")+"   ·   Druck "+suiteosd::WeatherMetric(p.pressure,"hPa")+"   ·   Sicht "+suiteosd::WeatherMetric(p.visibility,"km"),fontBody,kText,1490);
            printFit(48,362,"Sonnenaufgang "+suiteosd::WeatherTime(p.sunrise,"%H:%M")+"   ·   Sonnenuntergang "+suiteosd::WeatherTime(p.sunset,"%H:%M"),fontBody,kMuted,1490);
        }
        printFit(48,420,"Nächste 48 Stunden",fontLarge,kText,1450);
        const int count=int(w.forecast.hourly.size()),first=std::min(weatherHourPage*8,std::max(0,count-1));
        for(int i=0;i<8&&first+i<count;++i){
            const auto &p=w.forecast.hourly[first+i];const int x=48+i*188;
            cinemaPanel(x,465,174,150,14,suiteosd::CinemaStyle::Poster,true);
            printFit(x+9,475,suiteosd::WeatherTime(p.timeStamp,"%a %H:%M"),fontSmall,kText,156);
            weatherGlyph(p,x+60,506,54,suiteosd::WeatherArtSlot::DetailSmall);
            printFit(x+9,565,suiteosd::WeatherDegrees(p.temperature),fontBody,kText,156);
        }
        printFit(48,646,"5-Tage-Vorhersage",fontLarge,kText,1450);
        for(int i=0;i<w.days();++i){
            const auto &p=w.forecast.daily[i];const int x=48+i*300;
            cinemaPanel(x,688,282,133,14,suiteosd::CinemaStyle::Poster,true);
            printFit(x+10,699,suiteosd::WeatherTime(p.timeStamp,"%a %d.%m."),fontSmall,kText,260);
            weatherGlyph(p,x+10,735,54,suiteosd::WeatherArtSlot::DetailSmall);
            printFit(x+70,746,suiteosd::WeatherDegrees(p.maxTemperature)+" / "+suiteosd::WeatherDegrees(p.minTemperature),fontBody,kText,200);
        }
        printFit(48,851,"Links / Rechts: Stunden wechseln · Zurück: Home",fontSmall,kMuted,1400);
    }
    void drawHomeRailContent(int section,int y) {
        if(section==0){
            drawHomeHero(y);
            if(traceRailDrawing){
                const bool present=heroProgramme(0)!=nullptr;
                traceRailDrawing->state=present?1:nativeHome.snapshot()?2:0;
                if(present)traceRailDrawing->record(false,false);
            }
            return;
        }
        if(section==1){drawPrograms(1,y,"Was läuft jetzt",data.now);return;}
        if(section==2){drawPrograms(2,y,"Was läuft als nächstes",data.next);return;}
        if(section==suiteosd::Navigation::kWeather){drawWeatherRail(y);return;}
        if(section==suiteosd::Navigation::kVideoNew){
            cinematicHeading(y,homeRailTitle(section));
            printFit(homeLeft()+540,y+4,homeVideo.truncated?"Nach Dateidatum · Teilauswahl":"Nach Dateidatum · Lokal",fontCinemaMeta,kMuted,500);
            if(homeLocalCount(section)){HomeRail empty;drawCoreCards(empty,nav.firstCard[section],nav.card[section],y,!nav.sideFocused&&nav.section==section,false,false,section);}
            else print(homeLeft(),y+58,homeVideoJob.valid()?"Wird geladen …":homeVideo.available?"Keine Filme vorhanden":"Videothek nicht verfügbar",fontSmall,kMuted);
            return;
        }
        auto it=homeRails.find(section);
        if(it!=homeRails.end()&&it->second.warm.stream){
            if(nativeHome.projectionCurrent(it->second.warm))
                seedWarmHomePosters(it->second,section);
            if(!nativeHome.projectionCurrent(it->second.warm)){
                // Do not paint a preview whose SSE/proof boundary changed
                // between viewport preparation and this actual draw.
                auto &rail=it->second;
                if(rail.loading){rail.page={};rail.status={};rail.warm={};rail.warmCredential.clear();rail.warmSeedFirst=-1;rail.stale=false;}
                else {rail={};loadHomeRail(section,true);}
            }
        }
        if(section==suiteosd::Navigation::kNew&&(it==homeRails.end()||!it->second.status.ok)){
            const bool allowRead=it!=homeRails.end()&&suiteosd::AllowNativeFallbackCardRead(
                it->second.attempted,it->second.loading);
            drawRecordings(y,allowRead);
            if(it!=homeRails.end()&&it->second.status.http>=500)
                printFit(homeLeft()+520,y+4,suiteosd::HomeReadStatusText(it->second.status),fontCinemaMeta,kMuted,700);
            return;
        }
        auto title=homeRailTitle(section);
        if(it!=homeRails.end()&&it->second.page.historyScope=="local")
            title=section==suiteosd::Navigation::kRecent?"Zuletzt lokal fortgesetzt":"Weiterschauen · Lokal";
        cinematicHeading(y,title);
        if(it!=homeRails.end()){
            const auto &rail=it->second;
            if(rail.stale||(rail.page.historyScope=="local"&&rail.lastReadFailure.http>=500))
                printFit(homeLeft()+520,y+4,rail.loading||rail.lastReadFailure.message.empty()?"Wird aktualisiert …":
                    suiteosd::HomeReadStatusText(rail.lastReadFailure),fontCinemaMeta,kMuted,std::max(1,HL::railRight-homeLeft()-530));
        }
        static const HomeRail empty;
        drawCoreCards(it==homeRails.end()?empty:it->second,nav.firstCard[section],nav.card[section],y,
            !nav.sideFocused&&nav.section==section,true,suiteosd::IsPersonalHistory(homeRailKind(section)),section);
    }
    bool openHomeRecording(const suiteosd::CoreHomeCard &card,bool resume,bool history=false) {
        const bool local=card.recording.id.empty()&&!card.recording.nativeId.empty();
        homeHistoryDetail=history&&!local;
        if(card.recording.nativeId.empty()&&card.recording.id.rfind("rec_",0)==0){
            SearchRead request;request.detail=true;request.home=true;request.resume=resume;request.history=history;
            request.position=card.position;request.recording=card.recording;
            if(const auto *loaded=publicHomePoster(card.recording);loaded&&loaded->revision==homePosterRevision&&
               (loaded->detailStatus.http==401||loaded->detailStatus.http==403||
                loaded->artStatus.http==401||loaded->artStatus.http==403)){
                notice="Suite-Aufnahme nicht autorisiert";return false;
            }
            homeDetailPending=true;notice="Aufnahmedetails werden geladen …";
            queueSearchRead(std::move(request));return false;
        }
        if(!resolveSearchRecording(card.recording,homeDetailRecording)){
            notice="Öffentliche Aufnahme-ID noch nicht nativ zugeordnet";return false;
        }
        if(!card.recording.id.empty())detailRows[homeDetailRecording.fileName]=card.recording;
        detailCastNav.Close();detailScroll=0;recordingDetails=true;
        homeResumeDetail=resume;
        // Recent playback starts at the beginning unless an explicit Continue
        // card supplied the current actor's position. Never inherit another
        // account's global VDR resume file from a history card.
        // Native cards use the exact VDR frame resume, not rounded seconds.
        homeResumeSeconds=local?-1:history?(resume?std::max<std::int64_t>(0,card.position):0):(resume?card.position:-1);
        notice.clear();return true;
    }
    eOSState playHomeRecording(bool fromStart=false) {
        const auto path=homeDetailRecording.fileName;
        bool exists=false,pes=false;double fps=0;int frames=-1;
        {
            LOCK_RECORDINGS_READ;
            const auto *r=Recordings?Recordings->GetByName(path.c_str()):nullptr;
            if(r){exists=true;pes=r->IsPesRecording();fps=r->FramesPerSecond();frames=r->NumFrames();}
        }
        if(!exists){notice="Aufnahme nicht mehr vorhanden";return osContinue;}
        if(fromStart||homeResumeSeconds>=0){
            cResumeFile resume(path.c_str(),pes);
            // VDR's own resume file, written only on an explicit playback action.
            if(fromStart||homeResumeSeconds==0)resume.Delete();
            else if(fps>0){
                const double position=std::max(0.0,double(homeResumeSeconds)*fps);
                const int target=int(std::min(position,frames>0?double(frames-1):double(2147483647)));
                if(!resume.Save(target)){notice="Wiedergabeposition konnte nicht übernommen werden";return osContinue;}
            }
        }
        restoreLivePreview();
        cReplayControl::SetRecording(path.c_str());
        const auto known=detailRows.find(path);
        cControl::Launch(new cSuiteReplayControl(nativeHome,homeDetailRecording,
            known==detailRows.end()?suiteosd::CoreSearchRecording{}:known->second));
        return osEnd;
    }

    // Project the already loaded canonical series tree into the existing
    // collection stack. Opening a season needs no additional HTTP query.
    static const suiteosd::CoreHomeCard *seriesNode(const std::vector<suiteosd::CoreHomeCard> &cards,const std::string &key){
        for(const auto &card:cards){
            if(card.key==key)return &card;
            if(const auto *found=seriesNode(card.children,key))return found;
        }
        return nullptr;
    }
    void refreshProjectedCollections(const HomeRail &root,suiteosd::HomeKind kind){
        for(auto &collection:homeCollections){
            if(collection.kind!=kind||collection.key.empty())continue;
            auto &rail=collection.rail;
            rail.status=root.status;rail.stale=root.stale;rail.loading=false;
            if(root.stale)continue;
            const auto selection=collection.selected<int(rail.page.cards.size())?
                rail.page.cards[collection.selected].key:std::string{};
            const auto *node=root.status.ok?seriesNode(root.page.cards,collection.key):nullptr;
            rail.page={};
            if(node){
                collection.title=node->title;rail.page.cards=node->children;
                rail.page.total=rail.page.nextOffset=int(rail.page.cards.size());
            }
            int index=0;
            for(int i=0;i<int(rail.page.cards.size());++i)if(rail.page.cards[i].key==selection){index=i;break;}
            collection.selected=index;
            collection.first=std::clamp(collection.first,std::max(0,index-HL::columns+1),index);
        }
    }
    void openHomeCard(const suiteosd::CoreHomeCard &card,bool resume=false,bool history=false){
        using Kind=suiteosd::CoreHomeCard::Kind;using suiteosd::HomeKind;
        if(card.kind==Kind::Recording){openHomeRecording(card,resume,history);return;}

        HomeCollection collection;
        if(card.kind==Kind::MovieCollection){
            collection.kind=HomeKind::MovieCollection;
            collection.key=card.movieCollectionKey+"/"+card.recording.id;
            collection.title=card.title;
            loadHomeCollection(collection);homeCollections.push_back(std::move(collection));
            suiteosd::homeTrace("movie_collection_open");return;
        }
        if(card.kind==Kind::Series||card.kind==Kind::Season||(card.kind==Kind::Root&&!card.children.empty())){
            collection.kind=card.kind==Kind::Root?HomeKind::Root:HomeKind::Series;
            collection.key=card.key;collection.title=card.title;
            collection.rail.attempted=true;collection.rail.status={true,200,""};
            collection.rail.page.cards=card.children;
            collection.rail.page.total=collection.rail.page.nextOffset=int(card.children.size());
            suiteosd::homeTrace(card.kind==Kind::Root?"root_collection_open":card.kind==Kind::Series?"series_collection_open":"series_season_open");
            homeCollections.push_back(std::move(collection));return;
        }
        collection.kind=card.kind==Kind::Genre?HomeKind::Genre:
             card.kind==Kind::Root?HomeKind::Root:HomeKind::Folders;
        collection.key=card.kind==Kind::Root?"":card.key;collection.title=card.title;
        loadHomeCollection(collection);homeCollections.push_back(std::move(collection));
    }
    eOSState activateMusicCard(const suiteosd::CoreHomeCard &card){
        using Kind=suiteosd::CoreHomeCard::Kind;
        if(card.kind==Kind::MusicLibrary){
            if(cPluginManager::GetPlugin("mp3")&&cRemote::CallPlugin("mp3"))return osEnd;
            notice="MP3-Menü nicht verfügbar";return osContinue;
        }
        if(card.music.rail==suiteosd::MusicHomeRail::Genres){
            HomeCollection collection;collection.kind=suiteosd::HomeKind::MusicGenreTracks;
            collection.key=card.music.title;collection.title=card.title;
            loadHomeCollection(collection);homeCollections.push_back(std::move(collection));return osContinue;
        }
        auto *owner=cPluginManager::GetPlugin("mp3");
        auto play=suiteosd::MusicHomePlay(card.music,suiteosd::NativeMusicCapabilities(owner));
        if(owner&&play&&owner->Service("MP3-CatalogPlay-v1",&*play)&&
            play->status==MP3_CATALOG_ACCEPTED&&play->requestId){
            // Owner starts playback asynchronously after Home has closed.
            suiteosd::musicPlayRequest=play->requestId;
            return osEnd;
        }
        notice="MP3: Wiedergabeauftrag nicht angenommen";
        return osContinue;
    }
    void cancelHistoryPlay(){
        historyPlayCancel->store(true);nativeHome.retireDetail(std::move(historyPlayJob));historyPlayKey.clear();
    }
    void startHistoryPlay(const suiteosd::CoreHomeCard &card){
        if(historyPlayJob.valid())return;
        historyPlayCancel=std::make_shared<std::atomic<bool>>(false);
        const auto cancel=historyPlayCancel;const std::string origin=gCoreUrl,profile=deviceProfilePath();
        historyPlayKey=card.key;historyPlayProfile=gProfileRevision.load();
        historyPlayScope=seenMusicHistoryScopeRevision;historyPlayRevision=seenMusicRevision;
        notice="Lokalen Musiktitel prüfen …";
        historyPlayJob=suiteosd::dispatchAsync("music_history_play_read",[card,origin,profile,cancel]{
            HistoryPlayReadback r;suiteosd::CoreAdminClient client(origin);suiteosd::DeviceCredential credential;
            if(cancel->load()||!suiteosd::loadDeviceProfile(profile,origin,credential)||!client.setDeviceCredential(credential)){
                r.status={false,0,"Keine Geräteanmeldung"};return r;
            }
            r.status=suiteosd::ReadNativeHistoryAction(client,card,r.music,*cancel);return r;
        },cancel);
    }
    eOSState finishHistoryPlay(){
        if(!historyPlayJob.valid()||historyPlayJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return osContinue;
        auto r=historyPlayJob.get();const auto key=std::exchange(historyPlayKey,std::string{});
        const auto *selected=focusedCoreCard();
        if(historyPlayCancel->load()||historyPlayProfile!=gProfileRevision.load()||
           historyPlayScope!=seenMusicHistoryScopeRevision||historyPlayRevision!=seenMusicRevision||
           nav.sideFocused||nav.section!=suiteosd::Navigation::kMusicHistory||!homeCollections.empty()||
           searchActive||photosActive||settingsActive||recordingsActive||timelineActive||recordingDetails||
           homeProgrammeDetails||!selected||selected->key!=key){notice.clear();return osContinue;}
        if(!r.status.ok){notice=suiteosd::HomeReadStatusText(r.status);draw();return osContinue;}
        suiteosd::CoreHomeCard local;local.kind=suiteosd::CoreHomeCard::Kind::Music;local.music=std::move(r.music);
        const auto state=activateMusicCard(local);if(state==osContinue)draw();return state;
    }
    eOSState activateHomeRail(){
        const int s=nav.section;
        if(const auto *entry=homeLocalEntry(s,nav.card[s]))return playHomeVideo(*entry,false);
        if(s==suiteosd::Navigation::kVideoNew)return osContinue;
        const int index=nav.card[s]-homeLocalCount(s);
        loadHomeRail(s);
        auto &rail=homeRails[s];
        if(!rail.status.ok){
            return osContinue;
        }else if(index>=0&&index<int(rail.page.cards.size())){
            auto card=rail.page.cards[index];
            if(rail.loading||rail.stale||!rail.attempted||
               (rail.warm.stream&&!nativeHome.projectionCurrent(rail.warm)))
                card.recording.nativeMatchProof.clear();
            if(card.kind==suiteosd::CoreHomeCard::Kind::PhotoLibrary){openPhotoGallery();return osContinue;}
            if(card.kind==suiteosd::CoreHomeCard::Kind::Photo){
                imagenext::Play request;request.source=card.photo.source;request.path=card.photo.path;
                auto *owner=imageNext();
                if(owner&&owner->Service(imagenext::kPlay,&request)&&request.started)return osEnd;
                notice="Bild konnte nicht mit image_next geöffnet werden";return osContinue;
            }
            if(card.kind==suiteosd::CoreHomeCard::Kind::MusicHistory){
                startHistoryPlay(card);return osContinue;
            }
            if(card.kind==suiteosd::CoreHomeCard::Kind::Music||card.kind==suiteosd::CoreHomeCard::Kind::MusicLibrary){
                if(card.kind==suiteosd::CoreHomeCard::Kind::Music&&(rail.loading||rail.stale||!rail.attempted)){
                    notice="Musikbibliothek wird aktualisiert";return osContinue;
                }
                return activateMusicCard(card);
            }
            openHomeCard(card,s==suiteosd::Navigation::kContinue,
                suiteosd::IsPersonalHistory(homeRailKind(s)));
        }else if(rail.page.hasMore){
            HomeCollection c;
            c.kind=homeRailKind(s);c.title=homeRailTitle(s);
            c.localHistory=rail.page.historyScope=="local";
            if(c.localHistory)c.title=suiteosd::Navigation::kRecent==s?"Zuletzt lokal fortgesetzt":"Weiterschauen · Lokal";
            if(s==suiteosd::Navigation::kRecommendation)c.key=recommendedGenreId;
            if(s==suiteosd::Navigation::kRandomFolder)c.key=randomFolderKey;
            loadHomeCollection(c);homeCollections.push_back(std::move(c));
        }
        return osContinue;
    }
    void drawHomeCollection(){
        const auto &c=homeCollections.back();
        print(homeLeft(),96,c.title,fontTitle,kText,985);
        drawCoreCards(c.rail,c.first,c.selected,190,true,false,suiteosd::IsPersonalHistory(c.kind));
        print(155,600,suiteosd::IsMusicHome(c.kind)?"Links/Rechts: Auswahl · OK: Abspielen · Zurück":"Links/Rechts: Auswahl · OK: Öffnen · Zurück",fontBody,kFocus,985);
        if(c.rail.page.hasMore||!c.previous.empty())print(155,650,"Gelb: Vorherige Seite · Blau: Nächste Seite",fontBody,kText,985);
        if(!notice.empty())print(155,725,notice,fontSmall,kFocus,1390);
        drawCinematicSidebar();
    }
    eOSState homeCollectionKey(eKeys key){
        auto &c=homeCollections.back();notice.clear();
        if(key==kBack)homeCollections.pop_back();
        else if(key==kOk||key==kInfo){
            if(!c.rail.status.ok){return osContinue;}
            else if(c.selected<int(c.rail.page.cards.size())){
                auto card=c.rail.page.cards[c.selected];
                const HomeRail *source=&c.rail;
                if(c.kind==suiteosd::HomeKind::Series||(c.kind==suiteosd::HomeKind::Root&&!c.key.empty())){
                    const auto root=homeRails.find(c.kind==suiteosd::HomeKind::Series?
                        suiteosd::Navigation::kSeries:suiteosd::Navigation::kFolders);
                    source=root==homeRails.end()?nullptr:&root->second;
                }
                if(!source||source->loading||source->stale||!source->attempted||
                   (source->warm.stream&&!nativeHome.projectionCurrent(source->warm)))
                    card.recording.nativeMatchProof.clear();
                if(card.kind==suiteosd::CoreHomeCard::Kind::Music){
                    if(c.rail.loading||c.rail.stale||!c.rail.attempted){notice="Musikbibliothek wird aktualisiert";draw();return osContinue;}
                    const auto result=activateMusicCard(card);
                    if(result!=osContinue)return result;
                }else openHomeCard(card,c.kind==suiteosd::HomeKind::Continue,suiteosd::IsPersonalHistory(c.kind));
            }
        }else if(key==kBlue&&c.rail.page.hasMore){
            c.previous.push_back(c.offset);c.offset=c.rail.page.nextOffset;loadHomeCollection(c);
        }else if(key==kYellow&&!c.previous.empty()){
            c.offset=c.previous.back();c.previous.pop_back();loadHomeCollection(c);
        }else if(key==kLeft||key==kRight){
            c.selected=std::clamp(c.selected+(key==kLeft?-1:1),0,std::max(0,int(c.rail.page.cards.size())-1));
            if(c.selected<c.first)c.first=c.selected;
            if(c.selected>=c.first+suiteosd::Navigation::kHomeVisibleCards)c.first=c.selected-suiteosd::Navigation::kHomeVisibleCards+1;
        }
        draw();return osContinue;
    }

    void drawSidebar()
    {
        // Expanded sidebar overlays the content; it never permanently
        // consumes additional space. All descriptions appear together.
        const int right = nav.sideFocused ? 270 : 99;
        const bool tv=timelineActive||searchActive||recordingsActive;
        if(tv){
            fill(18,90,right,816,epgSurface);
            for(int position=0;position<int(kSidebar.size());++position){
            const int i=suiteosd::Navigation::SidebarItemAt(position);
                const int y=98+position*suiteosd::Navigation::kSidebarStep;
                const bool active=nav.sideFocused?nav.sideIndex==i:
                    i==(searchActive?suiteosd::Navigation::kSearchItem:timelineActive?2:3);
                if(active)epgPanel(31,y,right-51,48,true,epgSurface);
                auto icon=suiteosd::CinematicSidebarGlyph(i,std::max(1,X(28)));
                const auto under=active?suiteosd::tvSelection:epgSurface;
                for(auto &pixel:icon.argb)pixel=suiteosd::CinemaMix(under,pixel,(pixel>>24)/255.0);
                drawCinemaImage(icon,X(43),Y(y+10));
                if(nav.sideFocused)print(102,y+11,kSidebar[i],fontBody,kText,145);
            }
            return;
        }
        panel(18,90,right-18,726,false,kSurface);
        for(int position=0;position<int(kSidebar.size());++position){
            const int i=suiteosd::Navigation::SidebarItemAt(position);
            const int y = 98 + position*suiteosd::Navigation::kSidebarStep;
            const bool selected = nav.sideFocused && nav.sideIndex == i;
            if(selected){
                panel(31,y,right-51,48,true,kHighlight);
            }else if(!nav.sideFocused&&i==
                     (searchActive?suiteosd::Navigation::kSearchItem:photosActive?suiteosd::Navigation::kPicturesItem:settingsActive?suiteosd::Navigation::kSettingsItem:timelineActive?2:recordingsActive?3:0)){
                panel(31,y,52,48,false,kHighlight);
            }
            suiteosd::DrawSidebarIcon(i,[&](int px,int py){
                fill(42+px,y+12+py,43+px,y+13+py,kText);
            });
            if (nav.sideFocused)
                print(102, y + 11, kSidebar[i], fontBody, kText, 145);
        }
    }

    void drawCinematicSidebar()
    {
        const int right=cinematicSidebarWidth();
        if(!right)return;
        // Reuse the expanded background for sidebar patches in icon mode.
        // The narrow solid band needs no third full-resolution raster.
        fill(0,71,right-1,899,suiteosd::webSurface);
        const auto &weather=nativeHome.weather();
        if(nav.weatherSidebar){
            const bool focus=nav.sideIndex==suiteosd::Navigation::kWeatherItem;
            if(focus)cinemaPanel(10,83,right-20,55,12,suiteosd::CinemaStyle::Sidebar);
            if(weather.forecast.hasCurrent){
                weatherGlyph(weather.forecast.current,22,91,30,focus?suiteosd::WeatherArtSlot::SidebarFocus:suiteosd::WeatherArtSlot::Sidebar);
                printFit(57,88,suiteosd::WeatherDegrees(weather.forecast.current.temperature),fontSmall,kText,right-58);
            }
            if(nav.ExpandedSidebar())printFit(57,111,weather.config.city.empty()?"Wetter":weather.config.city,fontCinemaMeta,kMuted,right-64);
        }
        for(int position=0;position<int(kSidebar.size());++position){
            const int i=suiteosd::Navigation::SidebarItemAt(position);
            const int y=112+(nav.weatherSidebar?50:0)+position*suiteosd::Navigation::kSidebarStep;
            const bool selected=nav.sideFocused&&nav.sideIndex==i;
            const bool active=selected||(!nav.sideFocused&&i==0);
            const suiteosd::CinemaPatch *frame=nullptr;
            if(active){
                frame=&cinemaFrame(19,y,right-38,48,13,suiteosd::CinemaStyle::Sidebar);
                drawCinemaImage(frame->image,frame->x,frame->y);
            }
            const std::array<int,4> key{{i,int(nav.ExpandedSidebar()),int(active),width}};
            auto glyph=cinematicGlyphs.find(key);
            if(glyph==cinematicGlyphs.end())
                glyph=cinematicGlyphs.emplace(key,suiteosd::CinematicGlyphPatch(
                    cinematicBackground(true),frame,X(37),Y(y+10),std::max(1,X(28)),i)).first;
            drawCinemaImage(glyph->second.image,glyph->second.x,glyph->second.y);
            if(nav.ExpandedSidebar())print(90,y+11,kSidebar[i],fontBody,kText,right-98);
        }
    }
    void redrawHomeRail(int section,int first,bool clearRow)
    {
        const int row=section-first;
        if(row<0||row>=HL::rows)return;
        if(clearRow){
            const int x0=X(std::max(cinematicSidebarWidth(),homeLeft()-12)),x1=X(HL::railRight-9);
            const int y0=Y(HL::headingY(row)),y1=Y(HL::headingY(row+1));
            drawCinemaImage(*homeBackgroundRegion(x0,y0,x1-x0,y1-y0),x0,y0);
        }
        drawHomeRail(section,HL::headingY(row));
    }
    // Slide only the hero rail; the native switch follows settled input.
    // During the transition both compositions are opaque, then the true
    // video cutout is restored only for the tuned selection.
    // Animation pixels and pixmap ownership stay on VDR's main thread.
    // The native fast-response dispatcher advances a frame only when due;
    // input and worker completions are never held in a sleep loop.
    void beginHomeAnimation(cPixmap *strip,bool vertical,int from,int to,int first){
        const auto now=std::chrono::steady_clock::now();
        homeAnimation={strip,vertical,false,from,to,first,now,now};
        suiteosd::homeTrace(vertical?"home_rows_begin":"home_hero_begin");
        strip->SetDrawPortPoint(vertical?cPoint(0,-from):cPoint(-from,0));
        flushHomeOsd();
    }
    void destroyHomeAnimation(){
        if(!homeAnimation.strip)return;
        osd->DestroyPixmap(homeAnimation.strip);
        homeAnimation={};
        suiteosd::homeTrace("home_animation_cancel");
    }
    void finishHomeAnimation(){
        if(!homeAnimation.strip)return;
        const auto state=homeAnimation;
        homeAnimation={};
        suiteosd::PerfStage settle(state.vertical?"rows_settle_begin":"hero_settle_begin",
            state.vertical?"rows_settle_end":"hero_settle_end");
        if(state.refreshAll){
            osd->DestroyPixmap(state.strip);
            draw();
        }else{
            if(state.vertical){
                for(int row=0;row<HL::rows;++row)
                    redrawHomeRail(state.first+row,state.first,true);
            }else redrawHomeRail(0,0,true);
            osd->DestroyPixmap(state.strip);
            if(state.vertical&&state.first==0){startLivePreview(true);drawHomeHero(HL::top);}
            drawHomeFocusPanel();drawHomeNotice();flushHomeOsd();
        }
        suiteosd::homeTrace(state.vertical?"home_rows_end":"home_hero_end");
    }
    void advanceHomeAnimation(){
        if(!homeAnimation.strip)return;
        const auto now=std::chrono::steady_clock::now();
        const int duration=homeAnimation.vertical?HL::scrollDurationMs:HL::heroScrollDurationMs;
        const int elapsed=int(std::chrono::duration_cast<std::chrono::milliseconds>(now-homeAnimation.start).count());
        if(elapsed>=duration){finishHomeAnimation();return;}
        if(now-homeAnimation.last<std::chrono::milliseconds(24))return;
        homeAnimation.last=now;
        const int offset=HL::scrollOffset(homeAnimation.from,homeAnimation.to,elapsed*HL::scrollDurationMs/duration);
        homeAnimation.strip->SetDrawPortPoint(homeAnimation.vertical?cPoint(0,-offset):cPoint(-offset,0));
        flushHomeOsd();
    }
    bool animateHeroChannels(int previous,bool forward){
        if(!osd||previous==nav.card[0])return false;
        suiteosd::PerfStage prep("hero_prep_begin","hero_prep_end");
        const int x0=X(std::max(cinematicSidebarWidth(),homeLeft()-12)),x1=X(HL::railRight-9);
        const int y0=Y(HL::top),y1=Y(HL::headingY(1));
        const int w=x1-x0,h=y1-y0;
        if(w<=0||h<=0)return false;
        auto *strip=osd->CreatePixmap(1,cRect(x0,y0,w,h),cRect(0,0,2*w,h));
        if(!strip)return false;
        const auto patch=homeBackgroundRegion(x0,y0,w,h);
        const int selected=nav.card[0],from=forward?0:w,to=forward?w:0;
        railDrawPixmap=strip;railDrawY=-y0;
        for(int i=0;i<2;++i){
            railDrawX=i*w-x0;
            nav.card[0]=i*w==from?previous:selected;
            drawCinemaImage(*patch,x0,y0);
            drawHomeHero(HL::top);
        }
        nav.card[0]=selected;railDrawPixmap=nullptr;
        beginHomeAnimation(strip,false,from,to,0);
        return true;
    }
    // Render adjacent rails once, then move their native draw port inside
    // the fixed Home viewport. No image decoding or API work per frame.
    bool animateHomeRows(int previousFirst,int first)
    {
        if(!osd||std::abs(first-previousFirst)!=1)return false;
        suiteosd::PerfStage prep("rows_prep_begin","rows_prep_end");
        if(previousFirst==0||first==0)restoreLivePreview();
        const int x0=X(std::max(cinematicSidebarWidth(),homeLeft()-12)),x1=X(HL::railRight-9);
        const int y0=Y(HL::top),y1=Y(HL::viewportBottom);
        const int step=Y(HL::headingY(1))-y0;
        const int w=x1-x0,h=y1-y0;
        if(w<=0||h<=0||step<=0)return false;
        cPixmap *strip=osd->CreatePixmap(1,cRect(x0,y0,w,h),cRect(0,0,w,h+step+2));
        if(!strip)return false; // providers without a large pixmap keep normal navigation
        strip->Fill(kBackground);
        const int start=std::min(previousFirst,first);
        int preparedRow=-1;
        std::unique_ptr<cImage> patch;
        for(int i=0;i<=HL::rows;++i){
            // Use a real on-screen row for composition, including the entering
            // rail; translate only its finished drawing into the strip.
            const int row=std::clamp(start+i-first,0,HL::rows-1);
            const int sourceY=Y(HL::headingY(row));
            const int destY=Y(HL::headingY(i))-y0;
            const int sourceH=Y(HL::headingY(row+1))-sourceY;
            // The entering/exiting rail shares an edge row's background.
            // Reuse those identical pixels without retaining another cache.
            if(preparedRow!=row){
                patch=homeBackgroundRegion(x0,sourceY,w,sourceH);
                preparedRow=row;
            }
            railDrawPixmap=strip;
            railDrawX=-x0;
            railDrawY=destY-sourceY;
            drawCinemaImage(*patch,x0,sourceY);
            drawHomeRail(start+i,HL::headingY(row));
            railDrawPixmap=nullptr;
        }
        // The animation also paints the exiting row. Its artwork is no
        // longer foreground demand once the destination has been selected.
        requestVisibleNativeProgrammeArtwork(false);
        const int from=(previousFirst-start)*step,to=(first-start)*step;
        beginHomeAnimation(strip,true,from,to,first);
        return true;
    }
    void drawHomeNotice()
    {
        // Reserve only the existing footer band; update it with the focus.
        const bool timerFocus=nav.sideFocused&&(nav.sideIndex==4||nav.sideIndex==5);
        const auto *p=!nav.sideFocused?selectedHomeProgramme():nullptr;
        fill(homeLeft(),850,1581,895,kBackground);
        const auto *device=cDevice::PrimaryDevice();
        homeMuteShown=device?int(device->IsMute()):-1;
        if(!notice.empty()){
            printFit(homeLeft()+14,858,notice,fontBody,kText,1420);
        }else if(timerFocus){
            printFit(homeLeft()+14,858,"OK: Öffnen · Gelb: Timerkonflikte (epgsearch)",fontBody,kText,1280);
        }else if(p){
            printFit(homeLeft()+14,858,nav.section==2?"OK: Details":"OK: Live-TV",fontSmall,kText,260);
            if(p->start>0){
                fill(440,865,453,878,0xFFEF4444u);
                printFit(465,858,p->timerScheduled?"Timer vorhanden":"Rot: Timer erstellen",fontSmall,kText,420);
            }
            printFit(920,858,nav.section==0?"Gelb: Programm · Info · 9: PiP":"Info: Details · 9: PiP",fontSmall,kMuted,345);
            if(homeMuteShown>=0)printFit(1265,858,homeMuteShown?"Mute: Ton aus":"Mute: Ton an",fontSmall,kMuted,310);
        }else if(!nav.sideFocused&&homeCollections.empty()&&homeLocalEntry(nav.section,nav.card[nav.section])){
            const auto *local=homeLocalEntry(nav.section,nav.card[nav.section]);
            printFit(homeLeft()+14,858,videoBookmarks.position(*local).position>0?"OK: Fortsetzen":"OK: Abspielen",fontSmall,kText,260);
            fill(440,865,453,878,0xFFEF4444u);printFit(465,858,"Von Anfang an",fontSmall,kText,260);printFit(920,858,"Info: Details · Zurück",fontSmall,kMuted,345);
        }else if(!nav.sideFocused&&nav.section>=3){
            const auto *card=focusedCoreCard();
            const bool play=card&&(card->kind==suiteosd::CoreHomeCard::Kind::MusicHistory||(card->kind==suiteosd::CoreHomeCard::Kind::Music&&card->music.rail!=suiteosd::MusicHomeRail::Genres));
            printFit(homeLeft()+14,858,play?"OK: Abspielen · Zurück":"OK / Info: Öffnen · Zurück",fontSmall,kMuted,650);
        }
    }

    void draw()
    {
        suiteosd::SlowScope slow("RENDER","suite_osd",50000);
        if (!osd)
            return;
        syncZapSelection();
        destroyHomeAnimation(); // mode transitions never retain a temporary strip
        suiteosd::PerfStage render("draw_begin","draw_end");
        ++fullDraws;
        if(pipMenuActive){restoreLivePreview();drawPipMenu();flushHomeOsd();return;}
        if(videosActive && !searchActive){
            restoreLivePreview();
            drawVideoBrowser();
            flushHomeOsd();
            return;
        }
        if(weatherDetails){drawWeatherDetails();flushHomeOsd();return;}
        if(detailGalleryActive){
            restoreLivePreview();drawDetailGallery();flushHomeOsd();return;
        }
        if(hierarchyEditActive){
            restoreLivePreview();drawHierarchyEditor();flushHomeOsd();return;
        }
        if(metadataEditActive){
            restoreLivePreview();drawMetadataEditor();flushHomeOsd();return;
        }
        if(genreEditActive){
            restoreLivePreview();drawGenreEditor();flushHomeOsd();return;
        }
        if (searchActive) {
            restoreLivePreview();
            drawSearch();
            flushHomeOsd();
            return;
        }
        const bool home = !photosActive && !settingsActive && !recordingsActive && !timelineActive;
        if(home)nav.firstVisibleSection=HL::firstRow(nav.section,nav.Sections(),nav.firstVisibleSection);
        if (!firstHomeDraw&&((home && homeHeroVisible() && !recordingDetails && !homeProgrammeDetails) ||
            (recordingsActive && !browserDetails && !browserDeleteConfirm)))
            startLivePreview(home);
        else
            restoreLivePreview();
        if (photosActive) {
            drawPhotoGallery();
            flushHomeOsd();
            return;
        }
        if (settingsActive) {
            drawSettings();
            flushHomeOsd();
            return;
        }
        if (recordingsActive) {
            drawRecordingBrowser();
            flushHomeOsd();
            return;
        }
        if (timelineActive) {
            drawTimeline();
            flushHomeOsd();
            return;
        }
        paintHomeBackground();
        drawHeader();
        if(!homeCollections.empty()){
            drawHomeCollection();
            if(!recordingDetails)drawHomeSidePanel();
            drawRecordingDetails();scheduleVisibleHomePoster();flushHomeOsd();return;
        }
        nav.firstVisibleSection=HL::firstRow(nav.section,nav.Sections(),nav.firstVisibleSection);
        const int first=nav.firstVisibleSection;
        requestVisibleNativeProgrammeArtwork(false);
        loadVisibleHomeRails();
        for(int row=0;row<HL::rows;++row)
            drawHomeRail(first+row,HL::headingY(row));
        drawHomeSidePanel();
        drawHomeNotice();
        drawCinematicSidebar();
        drawRecordingDetails();
        drawHomeProgrammeInfo();
        scheduleVisibleHomePoster();
        flushHomeOsd();
        prepareAdjacentHomeRails();
    }

    eOSState action(suiteosd::Activation a)
    {
        switch (a) {
        case suiteosd::Activation::Hero: {
            const auto *p=heroProgramme(0);
            if(p){
                if(p->channelNumber==cDevice::CurrentChannel())return osEnd;
                restoreLivePreview();
                bool switched=false;
                {LOCK_CHANNELS_READ; switched=Channels&&Channels->SwitchTo(p->channelNumber);}
                if(switched)return osEnd;
            }
            notice="Senderwechsel nicht verfügbar";break;
        }
        case suiteosd::Activation::ChannelNow: {
            const auto *p=selectedHomeProgramme();
            if(p){
                if(p->channelNumber==cDevice::CurrentChannel())return osEnd;
                restoreLivePreview();
                bool switched=false;
                {LOCK_CHANNELS_READ;switched=Channels&&Channels->SwitchTo(p->channelNumber);}
                if(switched)return osEnd;
            }
            notice="Senderwechsel nicht verfügbar";break;
        }
        case suiteosd::Activation::ChannelNext:
            if(selectedHomeProgramme()){resetEpgDetail();homeProgrammeDetails=true;}
            break;
        case suiteosd::Activation::Recording: {
            auto it=homeRails.find(nav.section);
            if(it!=homeRails.end()&&it->second.status.ok)return activateHomeRail();
            const int index=nav.card[nav.section];
            if(index>=0&&index<int(data.recordings.size())){
                homeDetailRecording=data.recordings[index];homeResumeDetail=false;homeHistoryDetail=false;homeResumeSeconds=-1;
                detailCastNav.Close();detailScroll=0;recordingDetails=true;
            }
            break;
        }
        case suiteosd::Activation::HomeCard:
            if(nav.section==suiteosd::Navigation::kWeather){weatherDetails=true;weatherHourPage=0;return osContinue;}
            return activateHomeRail();
        case suiteosd::Activation::Module: {
            // VDR handles direct-menu keys in its main loop and creates
            // its own cMenuMain submenus. Returning osSchedule/osTimers
            // from a plain cOsdObject would NOT open them.
            eKeys nativeKey = kNone;
            switch (nav.sideIndex) {
            case suiteosd::Navigation::kWeatherItem:weatherDetails=true;weatherHourPage=0;return osContinue;
            case suiteosd::Navigation::kVideosItem:
                openVideoBrowser();return osContinue;
            case 1: return osEnd;       // Live-TV: return to current broadcast
            case 2: openTimeline(); break; // Native VDR schedule, Suite Web timeline design
            case 3: openRecordingBrowser(); return osContinue; // Native Suite recording grid
            case suiteosd::Navigation::kPicturesItem: openPhotoGallery(); return osContinue; // image_next VDR service
            case 4: nativeKey = kTimers; break;     // Timers
            case suiteosd::Navigation::kSearchItem: openSearch(); return osContinue;
            case suiteosd::Navigation::kClassicMenuItem: nativeKey = kMenu; break; // classic VDR menu remains accessible
            case suiteosd::Navigation::kSettingsItem: openSettings(); return osContinue; // Unified VDR+Suite settings
            default: break;
            }
            if (nativeKey != kNone) {
                if (cRemote::Put(nativeKey, true))
                    return osEnd;
                notice = "VDR-Menü konnte nicht geöffnet werden";
            } else if (nav.sideIndex == 5) {
                // Search timers belong to the local epgsearch VDR plugin,
                // NOT the VDR core or VDR-Suite Public API v1.
                // Prefer epgsearchonly's direct native search menu when
                // installed; epgsearch itself is a usable local fallback.
                const bool directPlugin=cPluginManager::GetPlugin("epgsearchonly")!=nullptr;
                if(directPlugin&&cRemote::CallPlugin("epgsearchonly"))return osEnd;
                // The same native search list is provided by epgsearch itself,
                // even if the optional epgsearchonly wrapper is not installed.
                if(queueEpgsearchMenu(NativeEpgsearchMenu::Search))return osEnd;
                if(cPluginManager::GetPlugin("epgsearch")&&cRemote::CallPlugin("epgsearch"))
                    return osEnd;
                notice = directPlugin||cPluginManager::GetPlugin("epgsearch")?
                    "Epgsearch-Menü konnte nicht geöffnet werden":"Epgsearch-Plugin nicht installiert";
            } else if (nav.sideIndex == suiteosd::Navigation::kMusicItem) {
                // Native MP3 owns browsing, queue, replay and its own menu.
                // VDR processes the queued plugin action after Home closes.
                if (cPluginManager::GetPlugin("mp3") && cRemote::CallPlugin("mp3"))
                    return osEnd;
                notice = cPluginManager::GetPlugin("mp3")
                    ? "Musik-Menü konnte nicht geöffnet werden"
                    : "MP3-Plugin nicht verfügbar";
            } else if (nav.sideIndex == 6 || nav.sideIndex == 7) {
                // Keep HbbTV and teletext owned by their installed VDR plugins.
                const char *plugin = nav.sideIndex == 6 ? "web" : "osdteletext";
                if (cPluginManager::GetPlugin(plugin) && cRemote::CallPlugin(plugin))
                    return osEnd;
                notice = nav.sideIndex == 6
                    ? "HbbTV-Plugin nicht verfügbar"
                    : "Teletext-Plugin nicht verfügbar";
            } else {
                notice = "Dieses Suite-Modul folgt in einem weiteren Integrationsschritt.";
            }
            break;
        }
        default: break;
        }
        return osContinue;
    }

public:
    explicit cSuiteHome(NativeHomeCache &cache):nativeHome(cache){
        suiteosd::homeTrace("menu_enter");
        nativeHome.opened();
        if(videoBrowserReturn.pending &&
           videoBrowserReturn.completed &&
           videoBrowserReturn.session!=0)
            restoreVideoBrowser();
    }
    bool NeedsFastResponse() override {
        if(videosActive && !searchActive)
            return videoLoading || suiteosd::fastDispatch(
                videoCastJob.valid() || videoBackdropJob.valid() || videoDurationsJob.valid() || videoFacetJob.valid() || videoOnlineJob.valid() ||
                std::any_of(videoMetadataJobs.begin(),videoMetadataJobs.end(),
                    [](const auto &task){return task.job.valid();}));
        if(homeAnimation.strip||heroZap.pending()||(heroVideoVisible()&&heroFrameGate.Fast(cDevice::CurrentChannel(),suiteosd::HeroFrameGate::Clock::now())))return true;
        if(cOsdObject::NeedsFastResponse())return true; // existing ImageNext animation
        if(!osd)return false;
        const bool dashboard=!searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&!recordingDetails&&!homeProgrammeDetails;
        const bool recordingDetail=recordingDetails||browserDetails||(searchActive&&searchNav.page==suiteosd::SearchPage::Recording);
        const bool pending=(homeVideoDashboard()&&(homeVideoJob.valid()||videoDurationsJob.valid()||std::any_of(videoMetadataJobs.begin(),videoMetadataJobs.end(),[](const auto &task){return task.job.valid();})))||nativeHome.weatherPending()||(timelineActive&&!timelineDetails&&!timelineGroupPicker&&timelineRefreshJob.valid())||detailGalleryJob.valid()||hierarchyEditJob.valid()||metadataEditJob.valid()||genreEditJob.valid()||(dashboard&&(!cardJobs.empty()||nativeHome.visibleWorkPending()||homeReadJob.valid()||homeSeriesJob.valid()||seriesRepairJob.valid()||historyPlayJob.valid()||!homePosterJobs.empty()||(initialPreviewPending&&gLivePreviewEnabled&&homeHeroVisible())))||
            ((dashboard||searchActive)&&searchJob.valid())||
            (searchActive&&(searchPublicArtJob.valid()||searchPublicPortraitJob.valid()||searchThumbJob.valid()||searchVideoJob.valid()||(localVideoSearchActive()&&std::any_of(videoMetadataJobs.begin(),videoMetadataJobs.end(),[](const auto &task){return task.job.valid();}))))||
            (recordingDetail&&(detailJob.valid()||detailArtworkJob.valid()||portraitJob.valid()))||
            (recordingsActive&&!browserDetails&&!browserDeleteConfirm&&(!cardJobs.empty()||genreJob.valid()))||
            ((timelineActive&&(timelineDetails||channelScheduleActive())||homeProgrammeDetails||
              searchActive&&searchNav.page==suiteosd::SearchPage::Event)&&nativeHome.visibleWorkPending())||
            (searchActive&&searchEpgArtJob.valid());
        return suiteosd::fastDispatch(pending);
    }
    ~cSuiteHome() override
    {
        clearLocalVideoSearch();
        stopVideoOnline();videoFacetCancel->store(true);nativeHome.retireDetail(std::move(videoFacetJob));
        nativeHome.retireDetail(std::move(homeVideoJob));
        suiteosd::SlowScope slow("MENU","suite_close",50000);
        suiteosd::PerfStage closing("close_begin","close_end");
        heroZap.Cancel();
        zapSelection.Select(0,zapService);
        destroyHomeAnimation();
        isyslog("suiteosd: HOME_PERF warm=%d first_flush_us=%lld initial_epg_resolved_us=%lld initial_epg_cards=%d initial_epg_pixel_cards=%d full_draws=%llu flushes=%llu flush_us=%llu dpad_samples=%llu dpad_total_us=%llu dpad_max_us=%llu native_hits=%llu native_misses=%llu scraper_calls=%llu scraper_us=%llu native_completed=%llu native_pixel_bytes=%zu private_pixel_bytes=%zu",
            int(warmOpen),firstFrameUs,initialRailsUs,initialExpected,initialPixelCards,fullDraws,flushes,flushUs,keySamples,keyUs,keyMaxUs,
            nativeHome.hits-startHits,nativeHome.misses-startMisses,nativeHome.scraperCalls-startScraper,
            nativeHome.scraperUs-startScraperUs,nativeHome.completed-startCompleted,nativeHome.pixelBytes(),nativeHome.privateArtwork.pixelBytes());
        struct rusage usage{};getrusage(RUSAGE_SELF,&usage);
        if(suiteosd::homeTraceEnabled()){
            const auto cached=cachePixelBytes();
            if(videosActive)traceVideoMemory("home_close");
            cachePixelPeak=std::max(cachePixelPeak,cached);
            const double cpuMs=1000.0*double(std::clock()-cpuOpened)/CLOCKS_PER_SEC;
            // Sampled retained raster capacities, not transient/provider/GPU allocations.
            // RSS is the whole VDR process high-water mark, not just SuiteOSD.
            std::fprintf(stderr,"NATIVE_RESOURCE %dx%d cached_pixel_bytes=%zu peak_cached_pixel_bytes=%zu peak_rss_kib=%ld process_cpu_ms=%.3f flushes=%llu full_draws=%llu dpad_max_us=%llu\n",width,height,cached,cachePixelPeak,usage.ru_maxrss,cpuMs,flushes,fullDraws,keyMaxUs);
        }
        isyslog("suiteosd: HOME_PERF_PROCESS http=%llu http_bytes=%llu http_us=%llu connections=%llu decode_attempts=%llu decode_us=%llu peak_rss_kib=%ld",
            suiteosd::homePerf.http.load()-startHttp,suiteosd::homePerf.httpBytes.load()-startHttpBytes,suiteosd::homePerf.httpUs.load()-startHttpUs,suiteosd::homePerf.connections.load()-startConnections,suiteosd::homePerf.decodes.load()-startDecodes,suiteosd::homePerf.decodeUs.load()-startDecodeUs,usage.ru_maxrss);
        isyslog("suiteosd: HOME_PERF_ARTWORK poster_submitted=%llu poster_retried=%llu poster_valid_readbacks=%llu poster_discarded=%llu first_valid_readback_us=%lld image_http=%llu api_http=%llu tracked_raster_bytes=%zu",
            posterSubmitted,posterRetried,posterAccepted,posterDiscarded,firstPosterAcceptedUs,
            suiteosd::homePerf.imageRequests.load()-startImageRequests,
            suiteosd::homePerf.apiRequests.load()-startApiRequests,cachePixelBytes());
        detailCancel->store(true);
        cancelHomeReads();
        cancelHistoryPlay();
        searchPublicCancel->store(true);
        clearSearchThumbnails();
        nativeHome.retireDetail(std::move(searchPublicArtJob));nativeHome.retireDetail(std::move(searchPublicPortraitJob));
        genreCancel->store(true);nativeHome.retireDetail(std::move(genreJob));
        nativeHome.retireDetail(std::move(genreEditJob));
        nativeHome.retireDetail(std::move(metadataEditJob));
        nativeHome.retireDetail(std::move(hierarchyEditJob));
        closeDetailGallery();
        nativeHome.retireDetail(std::move(detailJob));
        nativeHome.retireDetail(std::move(detailArtworkJob));
        nativeHome.retireDetail(std::move(portraitJob));
        clearSearchEpgArtwork();
        for(auto &entry:cardJobs)nativeHome.retireDetail(std::move(entry.second));
        nativeHome.retireDetail(std::move(timelineRefreshJob));
        nativeHome.retireDetail(std::move(videoDurationsJob));
        retireVideoMetadata();
        nativeHome.closed();
        for(auto &entry:homePosterJobs)nativeHome.retireDetail(std::move(entry.second));
        nativeHome.retireDetail(std::move(homeReadJob));nativeHome.retireDetail(std::move(homeSeriesJob));nativeHome.retireDetail(std::move(seriesRepairJob));nativeHome.retireDetail(std::move(searchJob));
        restoreLivePreview();
        delete osd;
        delete fontTitle;
        delete fontLarge;
        delete fontBody;
        delete fontSmall;
        delete fontCinemaBrand;
        delete fontCinemaCard;
        delete fontCinemaMeta;
    }

    void Show() override
    {
        suiteosd::SlowScope slow("MENU","suite_open");
        suiteosd::PerfStage opening("show_begin","show_end");
        const auto started=PerfClock::now();
        suiteosd::homeTrace("snapshot_read_begin");refreshHomeSnapshot(true);suiteosd::homeTrace("snapshot_read_end");
        const auto snapshotDone=PerfClock::now();
        suiteosd::homeTrace("osd_init_begin");
        int outputW=0,outputH=0;
        double pixelAspect=1.0;
        if(auto *device=cDevice::PrimaryDevice())
            device->GetOsdSize(outputW,outputH,pixelAspect);
        const auto area=suiteosd::FullscreenOsdRect(outputW,outputH,
            {cOsd::OsdLeft(),cOsd::OsdTop(),cOsd::OsdWidth(),cOsd::OsdHeight()});
        width=area.w;height=area.h;osdOriginX=area.x;osdOriginY=area.y;
        nativeHome.setSize(width,height);seenGraphicsRevision=nativeHome.graphicsRevision();
        osd = cOsdProvider::NewOsd(osdOriginX,osdOriginY);
        if (!osd)
            return;
        const tArea fullArea = {0, 0, width - 1, height - 1, 32};
        if (osd->SetAreas(&fullArea, 1) != oeOk) {
            esyslog("suiteosd: TrueColor OSD area unavailable; cannot render Home");
            delete osd;osd=nullptr;
            return;
        }
        isyslog("suiteosd: dashboard OSD %dx%d at (%d,%d), output %dx%d",
            width,height,osdOriginX,osdOriginY,outputW,outputH);
        const auto osdDone=PerfClock::now();suiteosd::homeTrace("osd_init_end");suiteosd::homeTrace("fonts_begin");
        // Cover the entire output before exposing any intentional video slot.
        osd->DrawRectangle(0,0,width-1,height-1,kBackground);
        fontTitle = cFont::CreateFont("Sans:Bold", std::max(20, Y(50)));
        fontLarge = cFont::CreateFont("Sans:Bold", std::max(16, Y(HL::headingFont)));
        fontBody = cFont::CreateFont("Sans", std::max(14, Y(23)));
        fontSmall = cFont::CreateFont("Sans", std::max(12, Y(19)));
        fontCinemaBrand = cFont::CreateFont("Sans:Bold",std::max(20,Y(34)));
        fontCinemaCard = cFont::CreateFont("Sans",std::max(12,Y(19)));
        fontCinemaMeta = cFont::CreateFont("Sans",std::max(11,Y(16)));
        const auto fontsDone=PerfClock::now();suiteosd::homeTrace("fonts_end");
        nav.section=homeVideoRestoreSection>=0?homeVideoRestoreSection:0;
        nav.firstVisibleSection=HL::firstRow(nav.section,nav.Sections());
        syncWeatherNavigation();seenWeatherRevision=nativeHome.weatherRevision();
        seenRecordingRevision=nativeHome.recordingRevision();
        seenHomeProfileRevision=gProfileRevision.load();
        seenProgressRevision=nativeHome.progressRevision();
        seenProgressScopeRevision=nativeHome.progressScopeRevision();
        seenMusicRevision=suiteosd::musicHomeRevision.load();
        seenMusicHistoryRevision=nativeHome.musicHistoryRevision();seenMusicHistoryScopeRevision=nativeHome.musicHistoryScopeRevision();
        if(epgTimerReturn&&!epgTimerReturn->editorPending){
            restoreTimelineAfterEditor(std::move(epgTimerReturn));
        }else if (!gReplayPersonSearch.empty()) {
            searchFromReplay=true;
            const std::string name=std::exchange(gReplayPersonSearch,"");
            openSearch(name);
        }
        const auto eventsDone=PerfClock::now();
        draw();firstHomeDraw=false;
        auto ms=[](auto a,auto b){return std::chrono::duration_cast<std::chrono::milliseconds>(b-a).count();};
        isyslog("suiteosd: HOME_PERF_OPEN snapshot_ms=%lld osd_ms=%lld fonts_ms=%lld events_ms=%lld draw_ms=%lld",
            (long long)ms(started,snapshotDone),(long long)ms(snapshotDone,osdDone),(long long)ms(osdDone,fontsDone),
            (long long)ms(fontsDone,eventsDone),(long long)ms(eventsDone,PerfClock::now()));
    }

    eOSState ProcessKey(eKeys key) override
    {
        const eKeys base = static_cast<eKeys>(key & ~k_Repeat);
        if(pipMenuActive)return pipMenuKey(key);
        if(videosActive && !searchActive)return processVideoKey(key);
        if(videosActive)syncVideoMetadataScope();
        const bool weatherChanged=seenWeatherRevision!=nativeHome.weatherRevision();
        if(weatherChanged){seenWeatherRevision=nativeHome.weatherRevision();syncWeatherNavigation();}
        if(weatherDetails){
            if(key&k_Release)return osContinue;
            if(base==kBack||base==kInfo){weatherDetails=false;draw();}
            else if(base==kLeft||base==kRight){
                weatherHourPage=std::clamp(weatherHourPage+(base==kRight?1:-1),0,
                    std::max(0,(int(nativeHome.weather().forecast.hourly.size())-1)/8));draw();
            }else if(weatherChanged)draw();
            return osContinue;
        }
        const auto keyReceived=PerfClock::now();
        if(historyPlayJob.valid()&&base!=kNone&&!(key&k_Release)){
            if(base==kOk)return osContinue;
            cancelHistoryPlay();notice.clear();
        }
        suiteosd::SlowScope slow("KEY",base==kNone?"suite_idle":"suite_key");
        const bool dpad=base==kUp||base==kDown||base==kLeft||base==kRight;
        // An interrupted vertical Home strip is obsolete. Remove it without
        // painting its destination; the same key draws the latest viewport.
        // Leave the horizontal Live-TV hero/ZapCache path untouched.
        const bool interruptedRows=homeAnimation.strip&&homeAnimation.vertical&&
            !nav.sideFocused&&(base==kUp||base==kDown)&&!(key&k_Release);
        if(base!=kNone){
            if(!(key&k_Release))heroZap.Cancel();
            suiteosd::homeTrace("key_enter");
            if(dpad)suiteosd::homeTrace("dpad_enter");
            keyPending=false;
            if(interruptedRows)destroyHomeAnimation();
            else if(homeAnimation.strip)finishHomeAnimation();
        }
        // Include necessary animation cleanup in key latency. A superseded
        // vertical destination is not separately composed or flushed.
        keyPending=dpad;
        if(keyPending)keyAt=keyReceived;
        if(base==kNone&&osd){
            refreshZapStatus();
            if(!homeAnimation.strip&&heroZap.pending())dispatchHeroZap();
            refreshHeroFrame();
        }
        if(base==kNone&&!weatherDetails&&!homeAnimation.strip&&osd&&gLivePreviewEnabled&&!searchActive&&!photosActive&&!settingsActive&&!timelineActive){
            const bool home=!recordingsActive;
            const bool wantsPreview=home?(homeHeroVisible()&&!recordingDetails&&!homeProgrammeDetails):
                (!browserDetails&&!browserDeleteConfirm);
            if(wantsPreview&&(initialPreviewPending||std::chrono::steady_clock::now()>=nextPreviewAttempt)){
                initialPreviewPending=false;
                nextPreviewAttempt=std::chrono::steady_clock::now()+std::chrono::milliseconds(750);
                const auto *previous=scaledDevice;
                startLivePreview(home);
                if(previous!=scaledDevice){
                    if(home){drawHomeLivePanel();flushHomeOsd();}
                    else draw();
                }
            }
        }
        if(homeDetailPending&&base!=kNone){homeDetailPending=false;invalidateSearchRead();notice.clear();}
        homeDirtySections.clear();
        pollHomeVideo();
        bool warmInvalidated=discardWarmHomeProjections();
        const auto musicRevision=suiteosd::musicHomeRevision.load();
        if(seenMusicRevision!=musicRevision){
            seenMusicRevision=musicRevision;
            for(auto &entry:homeRails)if(suiteosd::IsMusicHome(homeRailKind(entry.first)))invalidateHomeRail(entry.second);
            if(!homeCollections.empty()&&suiteosd::IsMusicHome(homeCollections.back().kind)){
                auto &col=homeCollections.back();invalidateHomeRail(col.rail);
                if(!col.rail.loading)queueHomeRead(col.rail,-1,col.kind,col.key,col.offset);
            }
        }
        bool metadataChanged=false;
        const bool profileChanged=seenHomeProfileRevision!=gProfileRevision.load();
        if(profileChanged){seenHomeProfileRevision=gProfileRevision.load();invalidatePublicHomePosters();homeReadQueue.clear();cancelHomeReads();}
        if(profileChanged||seenRecordingRevision!=nativeHome.recordingRevision()){
            seenRecordingRevision=nativeHome.recordingRevision();metadataChanged=true;
            suiteosd::homeTrace("recording_revision_readback");
            clearSearchThumbnails();
            ++detailGeneration;recordingDetailImages.clear();detailCastCache.clear();++detailCastSerial;detailPortraitDenied=false;cinematicComposites.clear();recordingMeta.clear();cancelGenreRead();
            for(auto &entry:homeRails)if((!suiteosd::IsMusicHome(homeRailKind(entry.first))&&homeRailKind(entry.first)!=suiteosd::HomeKind::Photos&&homeRailKind(entry.first)!=suiteosd::HomeKind::MusicHistory)||profileChanged)invalidateHomeRail(entry.second,profileChanged);
            ++homePosterRevision;
            if(!homeCollections.empty()){
                auto &collection=homeCollections.back();
                if(collection.kind==suiteosd::HomeKind::Series)loadHomeRail(suiteosd::Navigation::kSeries);
                else if(collection.kind==suiteosd::HomeKind::Root&&!collection.key.empty())loadHomeRail(suiteosd::Navigation::kFolders);
                else if(!suiteosd::IsMusicHome(collection.kind)||profileChanged){
                    invalidateHomeRail(collection.rail,profileChanged);
                    if(!collection.rail.loading)queueHomeRead(collection.rail,-1,collection.kind,collection.key,collection.offset,collection.localHistory);
                }
            }
        }
        const bool progressScopeChanged=seenProgressScopeRevision!=nativeHome.progressScopeRevision();
        if(progressScopeChanged){
            seenProgressScopeRevision=nativeHome.progressScopeRevision();
            // The previous scope is no longer trustworthy. Reject obsolete
            // worker results and remove old history immediately; catalog
            // rails, artwork caches and the native player remain independent.
            for(int section:{suiteosd::Navigation::kContinue,suiteosd::Navigation::kRecent}){
                homeRails.erase(section);
                homeDirtySections.insert(section);
                nav.card[section]=nav.firstCard[section]=0;
            }
            homeReadQueue.erase(std::remove_if(homeReadQueue.begin(),homeReadQueue.end(),
                [](const auto &req){return suiteosd::IsPersonalHistory(req.kind);}),homeReadQueue.end());
            homeCollections.erase(std::remove_if(homeCollections.begin(),homeCollections.end(),
                [](const auto &collection){return suiteosd::IsPersonalHistory(collection.kind);}),homeCollections.end());
            if(homeHistoryDetail){
                if(homeDetailPending){homeDetailPending=false;invalidateSearchRead();notice.clear();}
                if(recordingDetails){recordingDetails=false;notice.clear();}
                homeHistoryDetail=false;homeResumeDetail=false;homeResumeSeconds=-1;
            }
        }
        if(seenProgressRevision!=nativeHome.progressRevision()){
            seenProgressRevision=nativeHome.progressRevision();
            for(int section:{suiteosd::Navigation::kContinue,suiteosd::Navigation::kRecent}){
                auto it=homeRails.find(section);
                if(it!=homeRails.end())invalidateHomeRail(it->second,profileChanged);
            }
        }
        const bool historyScopeChanged=profileChanged||progressScopeChanged||seenMusicHistoryScopeRevision!=nativeHome.musicHistoryScopeRevision();
        if(historyScopeChanged){
            seenMusicHistoryScopeRevision=nativeHome.musicHistoryScopeRevision();
            ++historyArtworkGeneration;cancelHistoryPlay();
            const int section=suiteosd::Navigation::kMusicHistory;
            homeRails.erase(section);homeDirtySections.insert(section);nav.card[section]=nav.firstCard[section]=0;
            homeReadQueue.erase(std::remove_if(homeReadQueue.begin(),homeReadQueue.end(),
                [section](const auto &req){return req.section==section;}),homeReadQueue.end());
            publicHomePosters.eraseIf([&](const auto &key,const auto &entry){
                if(key.rfind("historymusic:art:",0)!=0)return false;
                forgetComposite(entry.poster);
                return true;
            });
        }
        if(seenMusicHistoryRevision!=nativeHome.musicHistoryRevision()){
            seenMusicHistoryRevision=nativeHome.musicHistoryRevision();
            auto it=homeRails.find(suiteosd::Navigation::kMusicHistory);
            if(it!=homeRails.end())invalidateHomeRail(it->second,profileChanged);
        }
        if(base==kNone){const auto state=finishHistoryPlay();if(state!=osContinue)return state;}
        const bool normalHomeChanged=finishHomeRead(homeReadJob,homeReadFlight);
        const bool seriesHomeChanged=finishHomeRead(homeSeriesJob,homeSeriesFlight);
        warmInvalidated=discardWarmHomeProjections()||warmInvalidated;
        const bool seriesRepairChanged=finishSeriesRepair();
        scheduleSeriesRepair();
        const bool homeChanged=warmInvalidated||normalHomeChanged||seriesHomeChanged||seriesRepairChanged||progressScopeChanged||historyScopeChanged;
        const auto posterJobsBefore=homePosterJobs.size();
        const auto posterChanged=finishHomePosters();
        // Completion and visible pixel change are different facts. A stale,
        // identical or missing result still frees a slot for another card.
        if(homePosterJobs.size()<posterJobsBefore)scheduleVisibleHomePoster();
        const bool galleryChanged=finishDetailGallery();
        const bool hierarchyEditorChanged=finishHierarchyEditor();
        const bool metadataEditorChanged=finishMetadataEditor();
        const bool genreEditorChanged=finishGenreEditor();
        if(detailGalleryActive){
            if(base!=kNone)return detailGalleryKey(base);
            if(galleryChanged)draw();
            return osContinue;
        }
        if(hierarchyEditActive){
            if(base!=kNone)return hierarchyEditorKey(key);
            if(hierarchyEditorChanged)draw();
            return osContinue;
        }
        if(metadataEditActive){
            if(base!=kNone)return metadataEditorKey(key);
            if(metadataEditorChanged)draw();
            return osContinue;
        }
        if(genreEditActive){
            if(base!=kNone)return genreEditorKey(key);
            if(genreEditorChanged)draw();
            return osContinue;
        }
        const bool localSearchChanged=finishLocalVideoSearch();
        if(localVideoSearchActive()){
            if(!searchVideosCurrent())startLocalVideoSearch();
            syncVideoMetadataScope();
            pollVideoMetadata();
        }
        const bool searchResultChanged=finishSearchRead()||localSearchChanged;
        const bool searchArtworkChanged=finishSearchPublicArtwork();
        const bool searchThumbChanged=finishSearchThumbnail();
        const bool searchChanged=searchResultChanged||searchArtworkChanged||searchThumbChanged||
            (metadataChanged&&searchActive&&searchNav.page==suiteosd::SearchPage::Results);
        const bool canonicalDetailChanged=finishRecordingDetail();
        const bool artworkChanged=finishRecordingArtwork();
        const bool portraitChanged=finishRecordingPortrait();
        const bool detailChanged=canonicalDetailChanged||artworkChanged||portraitChanged||genreEditorChanged||metadataEditorChanged||hierarchyEditorChanged;
        const bool cardChanged=finishRecordingCard();
        if(recordingsActive&&!browserDetails&&!browserDeleteConfirm){
            if(seenNativeRevision!=nativeHome.snapshotRevision()){
                seenNativeRevision=nativeHome.snapshotRevision();
                if(const auto *snapshot=nativeHome.snapshot()){
                    const auto &incoming=snapshot->recordings;
                    const bool same=incoming.size()==data.recordings.size()&&std::equal(incoming.begin(),incoming.end(),
                        data.recordings.begin(),[](const Recording &a,const Recording &b){
                            return a.fileName==b.fileName&&a.start==b.start&&a.title==b.title&&
                                a.baseName==b.baseName&&a.description==b.description;
                        });
                    if(!same){data.recordings=incoming;cancelGenreRead();refreshBrowser();draw();}
                }
            }
            ensureGenreRead();
        }
        if(finishSearchEpgArtwork()&&osd)draw();
        const bool genreChanged=finishGenreRead();
        if(genreChanged&&osd&&recordingsActive)draw();
        if(homeAnimation.strip){
            // Consume completed jobs while the strip is visible. Apply any
            // accumulated content/graphics changes once at the destination.
            std::vector<std::string> keys;std::vector<std::uintptr_t> evictions;
            nativeHome.takeChanges(keys,evictions);
            if(!evictions.empty())cinematicComposites.eraseIf([&](const auto &key,const auto &){
                return std::find(evictions.begin(),evictions.end(),key.second)!=evictions.end();
            });
            const bool graphicsChanged=seenGraphicsRevision!=nativeHome.graphicsRevision();
            if(graphicsChanged){seenGraphicsRevision=nativeHome.graphicsRevision();cinematicComposites.clear();}
            homeAnimation.refreshAll|=homeChanged||!posterChanged.empty()||searchChanged||detailChanged||cardChanged||metadataChanged||graphicsChanged||!keys.empty();
            advanceHomeAnimation();
            return osContinue;
        }
        const bool homeDashboard=osd&&!searchActive&&!photosActive&&!settingsActive&&!recordingsActive&&!timelineActive&&!recordingDetails&&!homeProgrammeDetails;
        if(cardChanged&&!homeDashboard&&osd&&!searchActive&&!photosActive&&!settingsActive&&!timelineActive&&!recordingDetails&&!browserDetails&&!browserDeleteConfirm)draw();
        if((detailChanged||metadataChanged)&&osd&&(recordingDetails||browserDetails||(searchActive&&searchNav.page==suiteosd::SearchPage::Recording)))draw();
        const bool graphicsChanged=seenGraphicsRevision!=nativeHome.graphicsRevision();
        if(graphicsChanged){seenGraphicsRevision=nativeHome.graphicsRevision();cinematicComposites.clear();}
        std::vector<std::string> localKeys;std::vector<std::uintptr_t> localEvictions;
        nativeHome.takeChanges(localKeys,localEvictions);
        if(!localEvictions.empty())cinematicComposites.eraseIf([&](const auto &key,const auto &){
            return std::find(localEvictions.begin(),localEvictions.end(),key.second)!=localEvictions.end();
        });
        if(osd&&!epgDetailFocusKey.empty()&&
            ((searchActive&&searchNav.page==suiteosd::SearchPage::Event)||
             (!searchActive&&(homeProgrammeDetails||(timelineActive&&timelineDetails))))&&
            (std::find(localKeys.begin(),localKeys.end(),epgDetailFocusKey)!=localKeys.end()||
             (!epgDetailArtworkKey.empty()&&std::find(localKeys.begin(),localKeys.end(),epgDetailArtworkKey)!=localKeys.end())))draw();
        if(osd&&channelScheduleActive()&&!timelineDetails&&std::any_of(localKeys.begin(),localKeys.end(),[&](const auto &k){
            return std::find(channelScheduleArtworkKeys.begin(),channelScheduleArtworkKeys.end(),k)!=channelScheduleArtworkKeys.end();
        }))draw();
        if(homeDashboard&&!interruptedRows){
            const bool any=homeChanged||cardChanged||graphicsChanged||!localKeys.empty()||!posterChanged.empty();
            if(cardChanged||graphicsChanged||(!homeCollections.empty()&&any)||profileChanged)draw();
            else {
                if(homeChanged)loadVisibleHomeRails();
                // Coalesce simultaneous worker completions into one redraw of
                // each affected visible rail and a single focus/OSD flush.
                const bool events=std::any_of(localKeys.begin(),localKeys.end(),[](const auto &k){return k.rfind("epg:",0)==0;});
                const bool recordings=std::any_of(localKeys.begin(),localKeys.end(),[](const auto &k){return k.rfind("rec:",0)==0;});
                const bool logos=std::any_of(localKeys.begin(),localKeys.end(),[](const auto &k){return k.rfind("logo:",0)==0;});
                bool changed=false;
                const int first=nav.firstVisibleSection;
                for(int section=first;section<first+HL::rows;++section){
                    bool rail=homeDirtySections.count(section)||(logos&&section==0)||(recordings&&section>=3&&section<suiteosd::Navigation::kMusicAlbums&&section!=suiteosd::Navigation::kVideoNew);
                    if(events&&(section==1||section==2)){
                        const auto &items=section==1?data.now:data.next;
                        const int begin=nav.firstCard[section];
                        for(int i=begin;i<begin+HL::visibleColumns(nav.ExpandedSidebar())&&i<int(items.size());++i){
                            const auto key=NativeHomeCache::programmeKey(items[i]);
                            if(std::find(localKeys.begin(),localKeys.end(),key)!=localKeys.end()){rail=true;break;}
                        }
                    }
                    const auto it=homeRails.find(section);
                    if(!rail&&!posterChanged.empty()&&it!=homeRails.end()){
                        const auto &cards=it->second.page.cards;
                        const int start=std::max(0,nav.firstCard[section]-homeLocalCount(section));
                        for(int i=start;i<start+HL::visibleColumns(nav.ExpandedSidebar())&&i<int(cards.size());++i)
                            if(std::find(posterChanged.begin(),posterChanged.end(),cardPosterKey(cards[i]))!=posterChanged.end()){
                                rail=true;break;
                            }
                    }
                    if(rail){redrawHomeRail(section,first,true);changed=true;}
                }
                if(changed){drawHomeFocusPanel();scheduleVisibleHomePoster();flushHomeOsd();}
            }
        }
        if(searchChanged&&!searchActive&&base==kNone&&osd){draw();return osContinue;}
        if (searchActive) {
            if(base==kNone){if(searchChanged)draw();return osContinue;}
            return searchKey(base);
        }
        if (base == kSetup) {
            openSettings();
            draw();
            return osContinue;
        }
        if (base == kRecordings) {
            if (!recordingsActive) openRecordingBrowser();
            draw();
            return osContinue;
        }
        if (photosActive)
            return photoKey(base);
        if (recordingsActive)
            return browserKey(base);
        if (timelineActive) {
            if(base==k9&&(key&k_Repeat))return osContinue;
            return timelineKey(base);
        }
        if (settingsActive)
            return settingsKey(base);
        if (homeProgrammeDetails) {
            if(base==kNone)return osContinue;
            if(homeTimerConfirm){
                if(base==kOk&&!(key&k_Repeat)){
                    const auto *p=selectedHomeProgramme();
                    bool scheduled=false;
                    homeTimerNotice=p?createNativeTimer(p->channelNumber,p->eventId,p->start,&scheduled):"Keine Sendung ausgewählt";
                    // Immediate authoritative readback without a synchronous full
                    // recording/EPG scan on the input thread. The native revision
                    // key will deliver subsequent changes through the snapshot worker.
                    if(p&&scheduled){
                        auto mark=[&](Programme &item){
                            if(item.channelNumber==p->channelNumber&&item.eventId==p->eventId&&item.start==p->start)
                                item.timerScheduled=true;
                        };
                        for(auto &item:data.now)mark(item);
                        for(auto &item:data.next)mark(item);
                        mark(data.live);mark(data.liveNext);
                    }
                    homeTimerConfirm=false;
                }else if(base==kBack||base==kInfo)homeTimerConfirm=false;
            }else if(epgDetailCastKey(base)){
                // Cast selection stays in the event until closed.
            }else if(base==kUp||base==kDown||base==kLeft||base==kRight){
                epgDetailScroll=std::max(0,epgDetailScroll+(base==kUp||base==kLeft?-1:1));
            }else if(base==kRed||base==kRecord){
                homeTimerConfirm=true;homeTimerNotice.clear();
            }else if(base==kYellow||base==kInfo||base==kBack||base==kOk){
                homeProgrammeDetails=false;resetEpgDetail();homeTimerNotice.clear();
            }
            draw();return osContinue;
        }
        if (recordingDetails) {
            if(base==kNone)return osContinue;
            if(handleDetailCast(base,&homeDetailRecording))return osContinue;
            if(base==kOk||base==kPlay||base==kRed||(base==kGreen&&homeResumeDetail)){
                const auto result=playHomeRecording(base==kGreen);
                if(result!=osContinue)return result;
            }else if(base==kYellow){
                const auto result=manageNativeRecording(homeDetailRecording,notice);
                if(result!=osContinue)return result;
            }else if(base==kInfo||base==kBack){recordingDetails=false;notice.clear();}
            draw();return osContinue;
        }
        if(base==kNone){
            if(weatherChanged&&osd&&homeDashboard&&(nav.sideFocused||nav.section>=suiteosd::Navigation::kPhotos)){draw();return osContinue;}
            if(homeChanged&&osd&&!homeDashboard){draw();return osContinue;}
            if(osd&&homeCollections.empty()){
                if(seenNativeRevision!=nativeHome.snapshotRevision()){
                    const auto *incoming=nativeHome.snapshot();
                    const bool repaint=!incoming||nativeSnapshotAffectsVisibleHome(*incoming);
                    refreshHomeSnapshot(false,true);
                    if(repaint)draw();
                    else{
                        suiteosd::homeTrace("native_snapshot_unchanged_view");
                        requestVisibleNativeProgrammeArtwork();
                    }
                }
                if(loadVisibleHomeRails(true)){drawHomeFocusPanel();flushHomeOsd();}
                prepareAdjacentHomeRails();
                scheduleVisibleHomePoster();
            }
            if(homeDashboard&&homeCollections.empty()&&!nav.sideFocused&&selectedHomeProgramme()){
                const auto *device=cDevice::PrimaryDevice();
                if(device&&homeMuteShown!=int(device->IsMute())){drawHomeNotice();flushHomeOsd();}
            }
            if(osd&&notice.empty()&&focusClockMinute!=time(nullptr)/60){
                drawHomeLivePanel();drawHomeSidePanel();flushHomeOsd(); // local clock only, no status polling
            }
            return osContinue;
        }
        if(!homeCollections.empty())return homeCollectionKey(base);
        if(!nav.sideFocused&&(base==kRed||base==kInfo||base==kYellow)){
            if(const auto *entry=homeLocalEntry(nav.section,nav.card[nav.section])){
                if(key&k_Repeat)return osContinue;
                if(base==kRed){const auto state=playHomeVideo(*entry,true);if(state==osContinue)draw();return state;}
                const auto selected=*entry;
                openVideoBrowser(false);
                if(videoBrowser.SelectVideoParent(selected)){
                    videoRestoreSelection={selected.inventoryKey,gProfileRevision.load(),nativeHome.progressScopeRevision()};
                    videoRestoreFirst=0;videoHomeDetailPending=true;
                }else videoNotice="Film nicht mehr verfügbar";
                refreshVideoEntries();draw();return osContinue;
            }
        }
        if(!nav.sideFocused&&selectedHomeProgramme()){
            const auto *p=selectedHomeProgramme();
            if(base==k9){
                if(key&k_Repeat)return osContinue;
                return openPipMenu(p->nativeChannelId,p->channel);
            }
            if(base==kRed||base==kRecord){
                if(key&k_Repeat)return osContinue;
                if(p->timerScheduled){notice="Timer ist bereits vorhanden";draw();return osContinue;}
                if(p->start<=0){notice="Keine Sendung ausgewählt";draw();return osContinue;}
                resetEpgDetail();homeProgrammeDetails=true;homeTimerConfirm=true;homeTimerNotice.clear();
                draw();return osContinue;
            }
            if(base==kOk&&(key&k_Repeat))return osContinue;
        }
        if(!nav.sideFocused&&nav.section==suiteosd::Navigation::kVideoNew&&base==kYellow)return osContinue;
        if(base==kYellow&&!nav.sideFocused&&nav.section==0&&heroProgramme(0)){
            openTimeline(heroProgramme(0)->channelNumber);draw();return osContinue;
        }
        if ((base == kInfo || base == kYellow) && !nav.sideFocused) {
            if(nav.section>=3) {
                if(suiteosd::IsMusicHome(homeRailKind(nav.section))&&base==kYellow)return osContinue;
                const auto result=action(nav.section==suiteosd::Navigation::kNew?
                    suiteosd::Activation::Recording:suiteosd::Activation::HomeCard);
                if(result!=osContinue)return result;
            }else if(selectedHomeProgramme()){resetEpgDetail();homeProgrammeDetails=true;}
            draw();return osContinue;
        }
        if(base==kYellow&&nav.sideFocused&&(nav.sideIndex==4||nav.sideIndex==5)){
            if(queueEpgsearchMenu(NativeEpgsearchMenu::Conflicts))return osEnd;
            notice="Epgsearch-Konfliktmenü nicht verfügbar";draw();return osContinue;
        }
        if (base == kRed) {
            openRecordingBrowser();
            draw();
            return osContinue;
        }
        if (base == kGreen) {
            openTimeline();
            draw();
            return osContinue;
        }
        if (base == kBlue) {
            if (cRemote::Put(kTimers, true))
                return osEnd;
            notice = "VDR-Timerverwaltung nicht verfügbar";
            draw();
            return osContinue;
        }
        if (base == k0) {
            refreshHomeSnapshot();
            recordingMeta.clear(); // explicit refresh checks for updated scraper results
            ++detailGeneration;recordingDetailImages.clear();detailRows.clear();
            focusPreviews.clear();
            cinematicComposites.clear();nativeHome.reset();
            homeRails.clear();recommendedGenreId.clear();recommendedGenreTitle.clear();invalidatePublicHomePosters();
            homeReadQueue.clear();loadHomeRail(nav.section);
            nav.KeepVisible(suiteosd::Navigation::kHomeVisibleCards, count(nav.section));
            notice = "EPG und Aufnahmen aktualisiert";
            draw();
            return osContinue;
        }
        suiteosd::Direction direction;
        switch (base) {
        case kUp: direction = suiteosd::Direction::Up; break;
        case kDown: direction = suiteosd::Direction::Down; break;
        case kLeft: direction = suiteosd::Direction::Left; break;
        case kRight: direction = suiteosd::Direction::Right; break;
        case kOk: direction = suiteosd::Direction::Select; break;
        case kBack: return nav.Move(suiteosd::Direction::Back, count(nav.section), suiteosd::Navigation::kHomeVisibleCards) ==
                           suiteosd::Activation::Close ? osEnd : (draw(), osContinue);
        default: return osContinue;
        }
        const bool hadNotice=!notice.empty();
        notice.clear();
        // Navigation changes the section before clamping the card focus.
        // Use the destination section's actual item count, not the old row's.
        int target = nav.section;
        if (!nav.sideFocused && direction == suiteosd::Direction::Down)
            target = std::min(nav.Sections()-1, target + 1);
        if (!nav.sideFocused && direction == suiteosd::Direction::Up)
            target = std::max(0, target - 1);
        if (nav.sideFocused && direction == suiteosd::Direction::Select &&
            nav.sideIndex == 0)
            target = 0;
        const auto previous=nav;
        const bool railLoaded=target>=3&&target<suiteosd::Navigation::kWeather&&(homeRails.find(target)==homeRails.end()||!homeRails.at(target).attempted);
        // Select work only after navigation has established the new
        // viewport/focus, not with the previous rail's priority.
        homeReadBatch=true;
        if(target>=3)loadHomeRail(target);
        homeReadBatch=false;
        const eOSState result = action(nav.Move(direction, count(target), suiteosd::Navigation::kHomeVisibleCards));
        if(weatherDetails){
            // Preserve the actual Home focus/scroll and three-state sidebar
            // while the independent native details page owns remote input.
            nav=previous;draw();return osContinue;
        }
        if (result != osContinue)
            return result;
        if(heroZapActive()&&previous.section==0&&!previous.sideFocused&&previous.card[0]!=nav.card[0]&&
            (direction==suiteosd::Direction::Left||direction==suiteosd::Direction::Right)){
            if(const auto *p=heroProgramme(0))heroZap.Select(p->channelNumber,cDevice::CurrentChannel(),suiteosd::HeroZap::Clock::now());
        }
        syncZapSelection();
        if(homeCollections.empty())requestVisibleNativeProgrammeArtwork(false);
        loadVisibleHomeRails();
        scheduleVisibleHomePoster();
        const bool changed=previous.section!=nav.section||previous.SidebarState()!=nav.SidebarState()||
            previous.sideIndex!=nav.sideIndex||previous.card!=nav.card||previous.firstCard!=nav.firstCard;
        // The base pixmap under a cancelled strip belongs to an older
        // viewport. Render the new destination once, including all worker
        // completions consumed above, even if the key reached a boundary.
        if(direction==suiteosd::Direction::Select||hadNotice||interruptedRows){draw();return osContinue;}
        if(!changed&&!railLoaded)return osContinue;
        if(osd&&previous.sideFocused&&nav.sideFocused&&previous.SidebarState()==nav.SidebarState()&&
           previous.sideIndex!=nav.sideIndex&&!railLoaded){
            // Icon focus changes only redraw the sidebar and footer; the
            // current video plane, rail cards and cached artwork stay intact.
            drawHomeNotice();drawCinematicSidebar();flushHomeOsd();return osContinue;
        }
        if(previous.section==0&&nav.section==0&&!previous.sideFocused&&!nav.sideFocused&&
           (direction==suiteosd::Direction::Left||direction==suiteosd::Direction::Right)&&
           !(key&k_Repeat)&&animateHeroChannels(previous.card[0],direction==suiteosd::Direction::Right))return osContinue;
        const int first=nav.firstVisibleSection;
        if(osd&&!previous.sideFocused&&!nav.sideFocused&&first!=previous.firstVisibleSection&&
            (direction==suiteosd::Direction::Up||direction==suiteosd::Direction::Down)&&
            suiteosd::AnimateHomeRowsForKey(bool(key&k_Repeat),interruptedRows)&&
            animateHomeRows(previous.firstVisibleSection,first))return osContinue;
        if(osd&&!previous.sideFocused&&!nav.sideFocused&&
            first==previous.firstVisibleSection){
            redrawHomeRail(previous.section,first,previous.firstCard[previous.section]!=nav.firstCard[previous.section]||
                          (railLoaded&&previous.section==target));
            if(nav.section!=previous.section)
                redrawHomeRail(nav.section,first,previous.firstCard[nav.section]!=nav.firstCard[nav.section]||railLoaded);
            // redrawHomeRail already painted the visible hero if section 0
            // is involved; a second draw of the same hero is redundant.
            drawHomeFocusPanel();
            drawHomeNotice();
            flushHomeOsd();
        }else draw();
        return osContinue;
    }
};

// Also expose the same preference through VDR's original plugin setup menu.
// Both entry points persist the exact same setting under the suiteosd plugin
// namespace; no parallel settings file or database is created.
class cMenuSuiteOsdSetup final : public cMenuSetupPage {
private:
    int livePreview;
    int photoView;
    int weatherSidebar,weatherRail;
    char coreUrl[256] = {};
    char deviceName[129] = {};
    char screenshotDir[512] = {};
    char videoDir[4096] = {};
    suiteosd::CoreAdminClient pairingClient{gCoreUrl};
    suiteosd::DevicePairing pairing;
    // Issued credential is retained only in memory until the private vault
    // confirms storage. A storage failure must not repeat issuance.
    suiteosd::DeviceCredential issued;
    cOsdItem *stateItem = nullptr;
    cOsdItem *codeItem = nullptr;
    cOsdItem *startItem = nullptr;
    cOsdItem *finishItem = nullptr;
    cOsdItem *testItem = nullptr;
    cOsdItem *forgetItem = nullptr;
    enum class PairAction {Start,Complete,Test};
    struct PairResult {
        std::string origin, message;
        suiteosd::DevicePairing pairing;
        suiteosd::DeviceCredential issued;
    };
    // Only the setup menu owns this bounded worker. It never uses VDR UI
    // objects, and all profile writes finish before the worker is destroyed.
    std::future<PairResult> pairingJob;
    std::chrono::steady_clock::time_point nextPairingCheck{};
    std::string visiblePairingStatus;
    bool verifyOnOpen=false;

    bool pairingConnected() const { return visiblePairingStatus=="Erfolgreich gekoppelt"; }
    std::string pairingCodeText() const
    {
        if(pairingConnected())return "Verbunden";
        return pairing.userCode.empty()?"Kein offener Kopplungscode":suiteosd::kPairingCodePrefix+pairing.userCode;
    }
    void setStatus(const std::string &message)
    {
        const bool changed=visiblePairingStatus!=message;
        visiblePairingStatus=message;
        const std::string code=pairingCodeText();
        if(!changed&&code==codeItem->Text())return;
        stateItem->SetText(message.c_str());
        codeItem->SetText(code.c_str());
        startItem->SetText(pairingConnected()?"Gerätestatus anzeigen":"Gerät koppeln");
        if(!HasSubMenu()){
            Display();
            SetStatus(message.c_str());
        }
    }
    void selectServer()
    {
        if (pairingClient.origin() != coreUrl) {
            pairing = {};
            pairingClient.setOrigin(coreUrl);
        }
    }
    void runPairing(PairAction action,bool manual=true)
    {
        if(pairingJob.valid())return;
        selectServer();
        const std::string origin=pairingClient.origin(), name=deviceName, path=deviceProfilePath();
        if(action==PairAction::Start&&!issued.secret.empty()){
            setStatus("Zuerst ausgestellte Berechtigung speichern");return;
        }
        if(manual||action!=PairAction::Complete)
            setStatus(action==PairAction::Start?"Kopplungsanfrage wird erstellt ...":
                      action==PairAction::Test||pairing.requestId.empty()?"Geräteverbindung wird geprüft ...":"Freigabe wird geprüft ...");
        try {
            pairingJob=std::async(std::launch::async,[origin,name,path,action,p=pairing,c=issued]() mutable {
                PairResult out{origin,{},std::move(p),std::move(c)};
                suiteosd::CoreAdminClient client(origin);
                suiteosd::CoreStatus status;
                if(action==PairAction::Start){
                    status=client.beginPairing(name,VERSION,out.pairing);
                    out.message=status.ok?"Code im Webfrontend genehmigen – Abschluss automatisch":status.message;
                }else if(action==PairAction::Complete){
                    status=client.completePairing(out.pairing,out.issued,path);
                    if(status.ok&&status.http==201)++gProfileRevision;
                    out.message=status.message;
                }else{
                    suiteosd::DeviceCredential saved;
                    if(!suiteosd::loadDeviceProfile(path,origin,saved)||!client.setDeviceCredential(saved))
                        out.message="Keine gespeicherte Kopplung für diesen Server";
                    else {
                        status=client.testDevice();
                        out.message=status.ok?"Erfolgreich gekoppelt":status.message;
                    }
                }
                return out;
            });
        }catch(const std::exception &){setStatus("Gerätevorgang konnte nicht gestartet werden");}
    }
    void updatePairing()
    {
        if(pairingJob.valid()){
            if(pairingJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try {
                auto result=pairingJob.get();
                if(result.origin==coreUrl){
                    pairing=std::move(result.pairing);issued=std::move(result.issued);
                    setStatus(result.message);
                    nextPairingCheck=std::chrono::steady_clock::now()+std::chrono::seconds(pairing.pollIntervalSeconds);
                }else{
                    // Credential storage (if issued) used the original exact origin.
                    // Never project its state onto a newly edited server URL.
                    pairing={};issued=std::move(result.issued);selectServer();
                    setStatus("Server geändert – Kopplungsstatus für neues Ziel prüfen");
                }
            }catch(const std::exception &){pairing={};setStatus("Gerätevorgang fehlgeschlagen – Status prüfen");}
        }
        if(!pairingJob.valid()&&pairing.state=="pending"&&pairing.origin==coreUrl){
            if(pairing.expiresAtEpoch>0&&time(nullptr)>=pairing.expiresAtEpoch){
                // Server remains authoritative; the manual check can still read its status.
                pairing.state="expired";
                setStatus("Kopplung abgelaufen – neue Anfrage starten oder Status prüfen");
            }else if(std::chrono::steady_clock::now()>=nextPairingCheck)
                runPairing(PairAction::Complete,false);
        }
    }
    class PairingDialog final : public cOsdMenu {
        cMenuSuiteOsdSetup &owner;
        cOsdItem *code=nullptr,*status=nullptr,*help1=nullptr,*help2=nullptr,*check=nullptr,*back=nullptr;
        void UpdateLabels()
        {
            const bool pending=!owner.pairing.userCode.empty();
            help1->SetText(pending?"Im Webfrontend: Einstellungen > Wartende Geräte":"");
            help2->SetText(pending?"Dieses Gerät genehmigen. Der Abschluss erfolgt automatisch.":"");
            check->SetText(pending?"Status prüfen":"Verbindung prüfen");
        }
    public:
        explicit PairingDialog(cMenuSuiteOsdSetup &parent)
            :cOsdMenu(suiteosd::kPairingDialogTitle),owner(parent)
        {
            SetMenuCategory(mcPluginSetup);
            Add(code=new cOsdItem(owner.pairingCodeText().c_str(),osUnknown,false));
            Add(status=new cOsdItem(owner.visiblePairingStatus.c_str(),osUnknown,false));
            Add(help1=new cOsdItem("",osUnknown,false));
            Add(help2=new cOsdItem("",osUnknown,false));
            Add(check=new cOsdItem("Status prüfen"),true);
            Add(back=new cOsdItem("Zurück zu den Einstellungen"));
            UpdateLabels();
        }
        void Refresh()
        {
            const auto nextCode=owner.pairingCodeText();
            if(nextCode==code->Text()&&owner.visiblePairingStatus==status->Text())return;
            code->SetText(nextCode.c_str());
            status->SetText(owner.visiblePairingStatus.c_str());
            UpdateLabels();
            Display();
        }
        eOSState ProcessKey(eKeys key) override
        {
            if(key!=kOk)return cOsdMenu::ProcessKey(key);
            const auto *item=Get(Current());
            if(item==back)return osBack;
            if(owner.pairingJob.valid())owner.setStatus("Gerätevorgang läuft ...");
            else if(item==check)owner.runPairing(PairAction::Complete);
            Refresh();
            return osContinue;
        }
    };
protected:
    void Store(void) override
    {
        gLivePreviewEnabled = livePreview;
        SetupStore("LivePreview", gLivePreviewEnabled);
        gPhotoViewMode = photoView;
        SetupStore("PhotoView", gPhotoViewMode);
        gWeatherSidebar=weatherSidebar;gWeatherRail=weatherRail;
        SetupStore("WeatherSidebar",gWeatherSidebar);SetupStore("WeatherRail",gWeatherRail);
        if(std::strcmp(gCoreUrl,coreUrl)!=0){
            std::snprintf(gCoreUrl, sizeof(gCoreUrl), "%s", coreUrl);
            ++gProfileRevision;
        }
        SetupStore("CoreURL", gCoreUrl);
        std::snprintf(gDeviceName, sizeof(gDeviceName), "%s", deviceName);
        SetupStore("DeviceName", gDeviceName);
        setScreenshotDirectory(screenshotDir);
        SetupStore("ScreenshotDir",screenshotDir);

        if(setVideoDirectory(videoDir)){
            SetupStore("VideoDirectory",videoDir);
        }else{
            esyslog("suiteosd: invalid video directory");
            Skins.QueueMessage(mtWarning,
                "Ungültiges Videoverzeichnis");
        }

    }
public:
    cMenuSuiteOsdSetup(void)
        : livePreview(gLivePreviewEnabled), photoView(gPhotoViewMode),weatherSidebar(gWeatherSidebar),weatherRail(gWeatherRail)
    {
        std::snprintf(coreUrl, sizeof(coreUrl), "%s", gCoreUrl);
        std::snprintf(deviceName, sizeof(deviceName), "%s", gDeviceName);
        std::snprintf(screenshotDir,sizeof(screenshotDir),"%s",screenshotDirectory().c_str());
        std::snprintf(videoDir,sizeof(videoDir),"%s",
            videoDirectory().c_str());


        SetSection("VDR Suite-OSD");
        Add(new cMenuEditBoolItem("Live-TV-Vorschau in Home und Aufnahmen", &livePreview));
        static const char * const views[] = {"Raster", "Karussell"};
        Add(new cMenuEditStraItem("Bildergalerie - Anzeigeart",
                                  &photoView, 2, views));
        Add(new cMenuEditBoolItem("Wetter im Home-Menü", &weatherSidebar));
        Add(new cMenuEditBoolItem("Wettervorhersage auf Home", &weatherRail));
        Add(new cMenuEditStrItem("VDR-Suite Core URL", coreUrl, sizeof(coreUrl)));
        Add(new cMenuEditStrItem("Gerätename", deviceName, sizeof(deviceName)));
        Add(new cMenuEditStrItem("Screenshot-Verzeichnis",screenshotDir,sizeof(screenshotDir)));
        Add(new cMenuEditStrItem("Videoverzeichnis",
            videoDir,sizeof(videoDir)));
        verifyOnOpen=restoreDevice(pairingClient);
        visiblePairingStatus=verifyOnOpen?"Geräteberechtigung gespeichert":"Nicht gekoppelt";
        Add(stateItem = new cOsdItem(visiblePairingStatus.c_str(),osUnknown,false));
        Add(codeItem = new cOsdItem("Kein offener Kopplungscode",osUnknown,false));
        Add(new cOsdItem("Für entfernte Server HTTPS verwenden",osUnknown,false));
        Add(startItem = new cOsdItem("Gerät koppeln"));
        Add(finishItem = new cOsdItem("Status prüfen"));
        Add(testItem = new cOsdItem("Verbindung testen"));
        Add(forgetItem = new cOsdItem("Lokale Kopplung aufheben"));
        Add(new cOsdItem("Einstellungen speichern"));
    }
    eOSState ProcessKey(eKeys Key) override
    {
        suiteosd::SlowScope slow("KEY","setup_key",50000);
        if(verifyOnOpen){
            verifyOnOpen=false;
            if(pairingClient.origin()==coreUrl)runPairing(PairAction::Test);
        }
        updatePairing();
        if(HasSubMenu()){
            static_cast<PairingDialog*>(SubMenu())->Refresh();
            const auto state=cMenuSetupPage::ProcessKey(Key);
            if(!HasSubMenu()&&!visiblePairingStatus.empty())SetStatus(visiblePairingStatus.c_str());
            return state;
        }
        if (Key != kOk) return cMenuSetupPage::ProcessKey(Key);
        cOsdItem *item = Get(Current());
        if (item != startItem && item != finishItem &&
            item != testItem && item != forgetItem)
            return cMenuSetupPage::ProcessKey(Key);
        if(item==startItem){
            if(!pairingJob.valid()){
                const bool alreadyConnected=pairingConnected()&&pairingClient.origin()==coreUrl;
                selectServer();
                if(alreadyConnected)runPairing(PairAction::Test);
                else if(pairing.state!="pending"||pairing.origin!=coreUrl)runPairing(PairAction::Start);
            }
            return AddSubMenu(new PairingDialog(*this));
        }
        if(pairingJob.valid()){
            setStatus("Gerätevorgang läuft ...");return osContinue;
        }
        selectServer();
        if(item==finishItem)runPairing(PairAction::Complete);
        else if(item==testItem)runPairing(PairAction::Test);
        else {
            if (!suiteosd::removeDeviceProfile(deviceProfilePath(),pairingClient.origin())) {
                setStatus("Lokale Kopplung konnte nicht entfernt werden");
                return osContinue;
            }
            ++gProfileRevision;
            pairingClient.forgetDevice();
            pairing = {};
            if (issued.origin == pairingClient.origin()) issued = {};
            setStatus("Lokal entkoppelt – Servergerät im Webfrontend widerrufen");
        }
        return osContinue;
    }
};

class cPluginSuiteOsd final : public cPlugin {
    SuiteMediaPlayerV1 mediaEvent{};
    suiteosd::VideoPosition ownedPosition;
    std::mutex mediaEventMutex;
    unsigned long mediaEventCount=0;
    uint32_t mediaOwnedSession=0;
    std::array<char,4096> mediaExpectedUri{};
    uint32_t mediaPreviousSession=0;
    bool mediaAwaitingSession=false;
    std::chrono::steady_clock::time_point mediaSessionDeadline{};

    std::mutex mediaRequestMutex;
    bool mediaRequestPending=false;
    SuiteMediaPlayerV1 mediaRequest{};

    bool queueMediaPlayerRequest(
        const SuiteMediaPlayerV1 &request)
    {
        std::lock_guard<std::mutex> lock(mediaRequestMutex);

        if(mediaRequestPending)
            return false;

        mediaRequest=request;
        mediaRequestPending=true;
        return true;
    }

    void dispatchMediaPlayerRequest()
    {
        SuiteMediaPlayerV1 request;

        {
            std::lock_guard<std::mutex> lock(mediaRequestMutex);

            if(!mediaRequestPending)
                return;

            request=mediaRequest;
            mediaRequestPending=false;
        }

        if(request.command==1){
            SuiteMediaPlayerV1 status;

            if(!suiteosd::MediaPlayerCall(status) ||
               status.result!=0 || status.state!=0){
                videoBrowserReturn={};
                esyslog("SUITEOSD_MPAPI PLAY_REJECTED provider_busy_or_unavailable");
                return;
            }

            bool busy=false;
            {
                cMutexLock lock;
                bool lockedOtherwise=false;
                busy=cControl::Control(
                    lock,false,&lockedOtherwise)!=nullptr ||
                    lockedOtherwise;
            }

            if(busy){
                videoBrowserReturn={};
            esyslog("SUITEOSD_MPAPI PLAY_REJECTED existing_replay");
                return;
            }
        }

        if(request.command==2){
            SuiteMediaPlayerV1 status;

            if(!suiteosd::MediaPlayerCall(status) ||
               status.result!=0)
                return;

            {
                std::lock_guard<std::mutex> lock(mediaEventMutex);

                if(!mediaOwnedSession ||
                   status.session!=mediaOwnedSession ||
                   status.state==0){
                    isyslog("SUITEOSD_MPAPI STOP_REJECTED foreign_or_inactive_session");
                    return;
                }
                request.session=mediaOwnedSession;
            }
        }

        if(request.command==1){
            SuiteMediaPlayerV1 status;

            if(!suiteosd::MediaPlayerCall(status) ||
               status.result!=0 || status.state!=0){
                videoBrowserReturn={};
                return;
            }

            std::lock_guard<std::mutex> lock(mediaEventMutex);

            if(mediaAwaitingSession)
                return;

            mediaExpectedUri=request.uri;
            mediaPreviousSession=status.session;
            mediaOwnedSession=0;
            mediaAwaitingSession=true;
            mediaSessionDeadline=
                std::chrono::steady_clock::now()+
                std::chrono::seconds(15);
        }

        bool upstream=false;
        const bool handled=suiteosd::MediaPlayerCall(request,&upstream);

        // Upstream names the session in the reply. Bind it now: an immediate
        // failure may produce only the idle event.
        if(request.command==1 && upstream && handled &&
           request.result==0 && request.session){
            std::lock_guard<std::mutex> lock(mediaEventMutex);
            if(mediaAwaitingSession)
                acquireMediaSession(request.session);
        }

        if(request.command==1 &&
           (!handled || request.result!=0)){
            std::lock_guard<std::mutex> lock(mediaEventMutex);
            mediaAwaitingSession=false;
            mediaOwnedSession=0;
            mediaExpectedUri.fill(0);
            videoBrowserReturn={};
        }

        isyslog(
            "SUITEOSD_MPAPI DISPATCH command=%u handled=%d result=%u",
            request.command,handled?1:0,request.result);

        if(!handled || request.result!=0)
            Skins.QueueMessage(
                mtWarning,"MediaPlayer: Auftrag fehlgeschlagen");
    }


    // Caller holds mediaEventMutex.
    void acquireMediaSession(uint32_t session)
    {
        mediaOwnedSession=session;
        ownedPosition={};

        if(videoBrowserReturn.pending){
            videoBookmark.begin(mediaOwnedSession);
            videoBookmarkDirty=false;
            videoBrowserReturn.session=mediaOwnedSession;
            videoBrowserReturn.completed=false;
        }
        mediaAwaitingSession=false;

        isyslog(
            "SUITEOSD_MPAPI SESSION_ACQUIRED session=%u",
            mediaOwnedSession);
    }

    // endReason is 0 for the legacy provider, which cannot tell.
    void handleMediaEvent(uint32_t endReason,int32_t endPositionMs)
    {
                ++mediaEventCount;

                if(mediaAwaitingSession &&
                   mediaEvent.session!=0 &&
                   mediaEvent.session!=mediaPreviousSession &&
                   mediaEvent.state!=0 &&
                   mediaEvent.uri[0]!='\0' &&
                   mediaEvent.uri==mediaExpectedUri){

                    acquireMediaSession(mediaEvent.session);
                }

                // Idle events may reset both counters. Never infer EOF from idle.
                if(mediaEvent.state!=0 && mediaOwnedSession &&
                   mediaEvent.session==mediaOwnedSession){
                    ownedPosition.observe(mediaEvent.session,mediaOwnedSession,
                        mediaEvent.uri==mediaExpectedUri,mediaEvent.positionMs,mediaEvent.durationMs);
                }
                if(mediaOwnedSession &&
                   mediaEvent.session==mediaOwnedSession &&
                   mediaEvent.state==0){

                    isyslog(
                        "SUITEOSD_MPAPI SESSION_ENDED session=%u reason=%u end_ms=%d",
                        mediaOwnedSession,endReason,endPositionMs);

                    if(endReason){
                        ownedPosition.finish(endReason==suiteosd::kMediaEndFinished,
                            endReason==suiteosd::kMediaEndFailed,endPositionMs);
                        if(endReason==suiteosd::kMediaEndFailed)
                            Skins.QueueMessage(mtWarning,"MediaPlayer: Wiedergabefehler");
                    }

                    if(videoBrowserReturn.pending &&
                       videoBrowserReturn.session==mediaOwnedSession){
                        videoBrowserReturn.position=ownedPosition;
                        videoBrowserReturn.completed=true;
                    }

                    mediaExpectedUri.fill(0);
                    mediaOwnedSession=0;
                }
    }

    NativeHomeCache nativeHome;
public:
    bool Service(const char *id,void *data) override {
        // Both provider notifications are dispatched by the VDR main thread.
        if(id&&std::strcmp(id,"MediaPlayer-Bookmark-v1.0")==0){
            if(!data)return true;
            if(videoBookmark.accept(data)){
                videoBookmarkDirty=true;
                isyslog("SUITEOSD_MPAPI BOOKMARK_ACCEPTED");
            }
            return true;
        }
        if(id&&std::strcmp(id,"Mediaplayer-Event-v1.0")==0){
            if(data){
                uint32_t size=0;
                std::memcpy(&size,data,sizeof(size));
                if(size!=sizeof(MediaplayerServiceV1))
                    return false;
                MediaplayerServiceV1 event;
                std::memcpy(&event,data,sizeof(event));
                std::lock_guard<std::mutex> lock(mediaEventMutex);
                mediaEvent=SuiteMediaPlayerV1{};
                suiteosd::MediaPlayerFromUpstream(event,mediaEvent);
                // PersistBookmark precedes the terminal event in 1.13.0.
                if(event.state==0 && event.endReason!=0)++videoBookmarkRevision;
                handleMediaEvent(event.state==0?event.endReason:0,event.endPositionMs);
            }
            return true;
        }
        if(id&&std::strcmp(id,"MediaPlayer-Event-v1.0")==0){
            if(data){
                uint32_t size=0;
                std::memcpy(&size,data,sizeof(size));
                if(size!=sizeof(SuiteMediaPlayerV1))
                    return false;
                SuiteMediaPlayerV1 event;
                std::memcpy(&event,data,sizeof(event));
                std::lock_guard<std::mutex> lock(mediaEventMutex);
                mediaEvent=event;
                handleMediaEvent(0,0);
            }
            return true;
        }

        if(id&&std::strcmp(id,"MP3-Event-v1")==0){
            if(data){
                const auto &event=*static_cast<const MP3EventV1*>(data);
                if(event.size!=sizeof(event))return false;
                if(event.state.libraryRevision!=suiteosd::musicProviderRevision){
                    suiteosd::musicProviderRevision=event.state.libraryRevision;
                    ++suiteosd::musicHomeRevision;
                }
            }
            return true;
        }
        if(id&&std::strcmp(id,"MP3-CatalogPlayResult-v1")==0){
            if(data){
                const auto &result=*static_cast<const MP3CatalogPlayResultV1*>(data);
                if(result.size!=sizeof(result))return false;
                if(result.requestId&&result.requestId==suiteosd::musicPlayRequest){
                    suiteosd::musicPlayRequest=0;
                    if(result.status!=MP3_CATALOG_ACCEPTED)
                        Skins.QueueMessage(mtWarning,"MP3: Wiedergabe konnte nicht gestartet werden");
                }
            }
            return true;
        }
        return false;
    }
    void MainThreadHook() override {
        {
            std::lock_guard<std::mutex> lock(mediaEventMutex);
            if(mediaAwaitingSession &&
               std::chrono::steady_clock::now()>=mediaSessionDeadline){
                mediaAwaitingSession=false;
                mediaExpectedUri.fill(0);
                videoBrowserReturn={};
                isyslog("SUITEOSD_MPAPI SESSION_TIMEOUT");
            }
        }
        dispatchMediaPlayerRequest();
        suiteosd::SlowScope slow("MENU","main_thread_hook");
        nativeHome.tick();
    }
    void Stop() override {skinReadOwner=nullptr;nativeHome.stop();}
    bool Start() override { skinReadOwner=&nativeHome;suiteosd::RegisterSuiteSkin(); return true; }
    const char *Version() override { return VERSION; }
    const char *Description() override { return tr(DESCRIPTION); }
    const char *MainMenuEntry() override { return tr("VDR Suite"); }
    cOsdObject *MainMenuAction() override {
        const bool replayHome=std::exchange(gReplayPipHomeRequested,false);
        if(epgTimerReturn&&epgTimerReturn->editorPending){
            epgTimerReturn->editorPending=false;
            if(auto *editor=openNativeEpgTimerEditor(*epgTimerReturn))return editor;
            Skins.QueueMessage(mtWarning,"Sendung nicht mehr im lokalen EPG vorhanden");
        }
        const auto recording=std::exchange(pendingNativeRecording,std::string{});
        if(!recording.empty()){
            // VDR has destroyed SuiteHome before calling MainMenuAction.
            // Revalidate the exact native path; never select by title and
            // never enqueue a destructive key against a changed selection.
            if(nativeRecordingPresent(recording)){
                cMenuRecordings::SetRecording(recording.c_str());
                return new cMenuMain(osRecordings,true);
            }
            Skins.QueueMessage(mtWarning,"Aufnahme nicht mehr vorhanden");
        }
        const auto requested=std::exchange(pendingEpgsearchMenu,NativeEpgsearchMenu::None);
        if(requested!=NativeEpgsearchMenu::None){
            auto *owner=cPluginManager::GetPlugin("epgsearch");
            EpgSearchMenu_v1_0 menu{};
            if(owner&&owner->Service(epgsearchMenuService(requested),&menu)&&menu.Menu)
                return menu.Menu; // native VDR main loop owns Show, keys and destruction
            if(owner&&requested==NativeEpgsearchMenu::Search)
                if(auto *fallback=owner->MainMenuAction())return fallback;
            Skins.QueueMessage(mtInfo,"Epgsearch-Menü nicht verfügbar");
        }
        // VDR takes the menu keys while its current replay control stays
        // attached. Do not steal 7/9, marks, seek or playlist keys from it.
        const auto *device=cDevice::PrimaryDevice();
        const bool replay=device&&device->Replaying()&&!device->Transferring();
        if(suiteosd::OpenReplayPipMenu(replay,replayHome,!gReplayPersonSearch.empty(),
           videoBrowserReturn.pending&&videoBrowserReturn.completed)){
            return new suiteosd::ReplayPipMenu([]{
                if(!cRemote::CallPlugin("suiteosd"))return false;
                gReplayPipHomeRequested=true;
                return true;
            });
        }
        suiteosd::homeTraceRun=suiteosd::homeTraceEnabled()?++suiteosd::homeRunSerial:0;
        isyslog("SUITEOSD_MPAPI HOME_OPEN");
        videoPlaybackRequest=[this](const SuiteMediaPlayerV1 &request){
            return queueMediaPlayerRequest(request);
        };
        suiteosd::homeTrace("main_menu_action");return new cSuiteHome(nativeHome);
    }
    const char **SVDRPHelpPages() override {
        static const char *pages[]={
            "MPSTATUS [Dateipfad]\n    Status des nativen MediaPlayers; optionaler exakter Quellenvergleich.",
            "SNAP\n    Speichert das aktuelle VDR-Bild als PNG im konfigurierten Screenshot-Verzeichnis.",
            "PERF [ON|OFF|STATUS]\n    Aktiviert/deaktiviert detaillierte Home-Messung ohne Neustart.",nullptr};
        return pages;
    }
    cString SVDRPCommand(const char *command,const char *option,int &code) override {

        if(strcasecmp(command,"MPSTATUS")==0){
            SuiteMediaPlayerV1 request;
            MediaplayerServiceV1 native{};
            bool upstream=false;
            if(!suiteosd::MediaPlayerCall(request,&upstream,&native)){
                code=550;
                return "MediaPlayer-Service nicht verfuegbar";
            }
            const auto *device=cDevice::PrimaryDevice();
            const bool replay=device&&device->Replaying()&&!device->Transferring();
            const bool matches=upstream&&option&&*option&&
                std::strcmp(option,request.uri.data())==0;
            std::lock_guard<std::mutex> lock(mediaEventMutex);
            code=request.result==0?250:550;
            return cString::sprintf(
                "RESULT=%u STATE=%u KIND=%u SESSION=%u "
                "POSITION_MS=%d DURATION_MS=%d EVENTS=%lu OWNED_SESSION=%u PENDING=%u "
                "UPSTREAM=%u MATCH=%u END_REASON=%u END_POSITION_MS=%d ENTRY_ERROR=%u REPLAY=%u",
                request.result,request.state,request.kind,
                request.session,request.positionMs,
                request.durationMs,mediaEventCount,
                mediaOwnedSession,
                mediaAwaitingSession?1u:0u,upstream?1u:0u,matches?1u:0u,
                native.endReason,native.endPositionMs,native.entryError,replay?1u:0u);
        }
        if(strcasecmp(command,"PERF")==0){
            if(option&&*option&&strcasecmp(option,"STATUS")!=0){
                if(strcasecmp(option,"ON")==0)suiteosd::homeTraceOverride.store(1,std::memory_order_relaxed);
                else if(strcasecmp(option,"OFF")==0)suiteosd::homeTraceOverride.store(0,std::memory_order_relaxed);
                else {code=501;return "PERF erwartet ON, OFF oder STATUS";}
            }
            code=250;
            return suiteosd::homeTraceEnabled()?"HOME_TRACE=ON":"HOME_TRACE=OFF";
        }
        if(strcasecmp(command,"SNAP")!=0)return nullptr;
        if(option&&*option){code=501;return "SNAP benötigt keine Parameter";}
        return captureScreenshot(code);
    }
    cMenuSetupPage *SetupMenu() override { return new cMenuSuiteOsdSetup(); }
    bool SetupParse(const char *Name, const char *Value) override
    {
        if(std::strcmp(Name,"ScreenshotDir")==0){setScreenshotDirectory(Value);return true;}
        if(std::strcmp(Name,"VideoDirectory")==0){
            return setVideoDirectory(Value);
        }
        if(std::strcmp(Name,"WeatherSidebar")==0){gWeatherSidebar=std::atoi(Value)!=0;return true;}
        if(std::strcmp(Name,"WeatherRail")==0){gWeatherRail=std::atoi(Value)!=0;return true;}
        if (std::strcmp(Name, "LivePreview") == 0) {
            gLivePreviewEnabled = std::atoi(Value) != 0 ? 1 : 0;
            return true;
        }
        if (std::strcmp(Name, "PhotoView") == 0) {
            gPhotoViewMode = std::atoi(Value) == 0 ? 0 : 1;
            return true;
        }
        if (std::strcmp(Name, "CoreURL") == 0) {
            std::snprintf(gCoreUrl, sizeof(gCoreUrl), "%s", Value);
            return true;
        }
        if (std::strcmp(Name, "DeviceName") == 0) {
            std::snprintf(gDeviceName, sizeof(gDeviceName), "%s", Value);
            return true;
        }
        return false;
    }
};
} // namespace

namespace suiteosd {
SkinRecordingIdentity CopySkinRecording(const cRecording *recording)
{
    SkinRecordingIdentity copy;
    if(!recording)return copy;
    copy.fileName=recording->FileName()?recording->FileName():"";
    const cString base=recording->BaseName();
    copy.title=*base?*base:(recording->Name()?recording->Name():"");
    if(const auto *info=recording->Info()){
        if(info->ShortText())copy.subtitle=info->ShortText();
        if(info->Description())copy.description=info->Description();
    }
    return copy;
}
SkinLocalArtworkReader::~SkinLocalArtworkReader()
{
    if(job.valid()&&skinReadOwner)skinReadOwner->retireDetail(std::move(job));
}
const Artwork &SkinLocalArtworkReader::read(const std::string &pathOrName,int w,int h,
    bool detail,bool logo,const std::string &shortName)
{
    const Key key{pathOrName,shortName,w,h,detail,logo};
    if(key!=requested){requested=key;result={};resolved=false;}
    if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        Artwork next;
        try{next=job.get();}catch(const std::exception &){}
        if(submitted==requested){result=std::move(next);resolved=true;}
    }
    if(!resolved&&!job.valid()&&!pathOrName.empty()&&skinReadOwner){
        submitted=requested;
        try{
            job=dispatchAsync("skin_local_art_submit",[pathOrName,shortName,w,h,detail,logo]{
                const auto path=logo?FindChannelLogo(pathOrName,shortName):pathOrName;
                auto art=detail?LoadDetailArtwork(path,w,h):LoadArtwork(path,w,h);
                if(logo)OpaqueArtwork(art,webLogo);
                return art;
            });
        }catch(const std::exception &){resolved=true;}
    }
    return result;
}
SkinRecordingReader::~SkinRecordingReader(){clear();}
void SkinRecordingReader::clear()
{
    if(cancel)cancel->store(true);
    if(job.valid()&&skinReadOwner)skinReadOwner->retireDetail(std::move(job));
    else if(job.valid())job={}; // only possible outside the running plugin lifecycle
    cancel.reset();identity={};result={};pw=ph=fw=fh=0;
}
const SkinRecordingReadback &SkinRecordingReader::read(const SkinRecordingIdentity &recording,
    int posterW,int posterH,int fanartW,int fanartH,bool homePreview)
{
    if(recording.fileName.empty()){
        if(!identity.fileName.empty())clear();
        return result;
    }
    posterW=std::clamp(posterW,0,1024);posterH=std::clamp(posterH,0,1024);
    fanartW=std::clamp(fanartW,0,1024);fanartH=std::clamp(fanartH,0,1024);
    const auto profile=gProfileRevision.load();
    const auto revision=skinReadOwner?skinReadOwner->recordingRevision():0;
    if(!(identity==recording)||pw!=posterW||ph!=posterH||fw!=fanartW||fh!=fanartH||
        preview!=homePreview||profileRevision!=profile||recordingRevision!=revision){
        clear();identity=recording;pw=posterW;ph=posterH;fw=fanartW;fh=fanartH;preview=homePreview;
        profileRevision=profile;recordingRevision=revision;
        result.metadata.title=identity.title;result.metadata.episode=identity.subtitle;result.metadata.overview=identity.description;
        result.status="VDR-Aufnahmedaten";
        if(skinReadOwner){
            cancel=std::make_shared<std::atomic<bool>>(false);
            Recording native;native.fileName=identity.fileName;native.baseName=identity.title;native.description=identity.description;
            const std::string origin=gCoreUrl,path=deviceProfilePath(),subtitle=identity.subtitle;
            auto token=cancel;
            try{
                job=dispatchAsync("skin_recording_submit",[native,origin,path,subtitle,posterW,posterH,fanartW,fanartH,homePreview,token]{
                    auto readback=readCanonicalRecording(native,{},origin,path,posterW,posterH,fanartW,fanartH,homePreview,0,token);
                    SkinRecordingReadback out;
                    out.metadata=std::move(readback.image.metadata);out.poster=std::move(readback.image.poster);
                    out.fanart=std::move(readback.image.fanart);out.status=std::move(readback.image.status);
                    out.canonical=readback.image.canonical;
                    if(!out.canonical)out.metadata.episode=subtitle;
                    return out;
                },token);
            }catch(const std::exception &){result.status="Suite-Metadaten nicht verfügbar";}
        }
    }
    if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        try{result=job.get();}
        catch(const std::exception &){result.status="Suite-Metadaten nicht verfügbar";}
    }
    return result;
}
} // namespace suiteosd

VDRPLUGINCREATOR(cPluginSuiteOsd);
