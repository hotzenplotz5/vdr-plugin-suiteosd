#ifndef SUITEOSD_HOME_CACHE_H
#define SUITEOSD_HOME_CACHE_H
#include <map>
#include <algorithm>
#include <deque>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <chrono>
#include <mutex>
#include <string>
#include <tuple>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <optional>
namespace suiteosd {
// Leading edge plus one pending EPG refresh. Further changes cannot
// postpone the trailing refresh. No work is generated while idle.
class ScheduleRefresh {
    using Clock=std::chrono::steady_clock;
    Clock::time_point next=Clock::time_point::min();
    bool pending=false;
public:
    bool take(bool schedule,bool immediate,Clock::time_point now){
        pending=pending||schedule;
        if(!immediate&&(!pending||now<next))return false;
        pending=false;
        next=now+std::chrono::milliseconds(750);
        return true;
    }
};

// Device SSE cursor for process-local projection previews. An odd serial
// denotes an admitted uninterrupted stream; every transition/change fences
// previously captured reads, including results arriving after disconnect.
class RecordingProjectionFence {
    std::atomic<std::uint64_t> serial_{0};
    void advance(bool connected){
        auto old=serial_.load();
        while(!serial_.compare_exchange_weak(old,(old&~std::uint64_t(1))+2+(connected?1:0))){}
    }
public:
    void connected(){advance(true);}
    void disconnected(){advance(false);}
    void changed(){
        auto old=serial_.load();
        while(!serial_.compare_exchange_weak(old,old+2)){}
    }
    std::uint64_t capture()const{
        const auto value=serial_.load();return value&1?value:0;
    }
};

// Main-thread-owned small presentation working set. The raster cache has
// separate memory/authorization rules. Match the Web Home proof age (5s).
template<class Key,class Page> class HomeProjectionCache {
public:
    using Clock=std::chrono::steady_clock;
    struct Stamp {
        unsigned long profile=0;
        std::uint64_t stream=0,version=0;
        Clock::time_point expires{};
    };
    struct Preview { Page page;std::string credential;Stamp stamp; };
private:
    struct Stored {Page page;Clock::time_point retainedUntil;std::size_t nodes;std::uint64_t used;};
    std::map<Key,Stored> pages;
    std::string scope,credential_;
    unsigned long profile_=0;
    std::uint64_t stream_=0,version_=1,clock_=0;
    Clock::time_point proofUntil{};
    static constexpr std::size_t MaxPages=5,MaxNodes=256;
    std::size_t nodes()const{
        std::size_t total=0;for(const auto &entry:pages)total+=entry.second.nodes;return total;
    }
public:
    void clear(){pages.clear();scope.clear();credential_.clear();++version_;profile_=0;stream_=0;proofUntil={};}
    std::uint64_t version()const{return version_;}
    bool needsProof(unsigned long profile,std::uint64_t stream,Clock::time_point now=Clock::now())const{
        return stream&&stream==stream_&&profile==profile_&&now>=proofUntil&&
            std::any_of(pages.begin(),pages.end(),[&](const auto &entry){return now<entry.second.retainedUntil;});
    }
    bool current(const Stamp &s,unsigned long profile,std::uint64_t stream,
                 Clock::time_point now=Clock::now())const{
        return stream&&s.stream==stream&&s.profile==profile&&s.version==version_&&now<s.expires&&now<proofUntil;
    }
    void put(const Key &key,const Page &page,const std::string &credential,
             unsigned long profile,std::uint64_t captured,std::uint64_t live,std::uint64_t expectedVersion,
             Clock::time_point began,Clock::time_point now=Clock::now(),std::size_t weight=0,
             std::size_t maxCards=12){
        if(!captured||captured!=live||expectedVersion!=version_)return;
        if(page.recordingScope.empty()||credential.empty()){clear();return;}
        if(profile_!=profile||stream_!=live||scope!=page.recordingScope||credential_!=credential){
            clear();profile_=profile;stream_=live;scope=page.recordingScope;credential_=credential;
        }
        const auto expires=began+std::chrono::seconds(5);
        // Renew only from a new, authorized response in the SAME uninterrupted
        // recording stream. Never extend proof merely because a cache was read.
        if(!page.historyScope.empty()){pages.erase(key);return;}
        if(now>=expires)return;
        proofUntil=std::max(proofUntil,expires);
        pages.erase(key);
        if(!weight)weight=page.cards.size();
        if(page.cards.size()>maxCards||weight>MaxNodes)return;
        for(auto it=pages.begin();it!=pages.end();)
            if(now>=it->second.retainedUntil)it=pages.erase(it);else ++it;
        while(!pages.empty()&&(pages.size()>=MaxPages||nodes()+weight>MaxNodes)){
            auto oldest=std::min_element(pages.begin(),pages.end(),[](const auto &a,const auto &b){
                return a.second.used<b.second.used;
            });
            pages.erase(oldest);
        }
        pages.emplace(key,Stored{page,began+std::chrono::seconds(60),weight,++clock_});
    }
    std::optional<Preview> get(const Key &key,unsigned long profile,std::uint64_t stream,
                               Clock::time_point now=Clock::now()){
        if(!stream||profile!=profile_||stream!=stream_)return {};
        auto it=pages.find(key);
        if(it==pages.end())return {};
        if(now>=it->second.retainedUntil){pages.erase(it);return {};}
        if(now>=proofUntil)return {}; // dormant, not authorized for display
        it->second.used=++clock_;
        return Preview{it->second.page,credential_,{profile,stream,version_,std::min(proofUntil,it->second.retainedUntil)}};
    }
};
// Small bounded concurrent working set; not a server-side request gate.
inline constexpr std::size_t kHomePosterWorkers=4;
// Native browser shares the same visible-worker budget; Home fallback
// retains its single job. Repeated redraws cannot enqueue the same card.
inline constexpr bool RecordingCardReadAllowed(bool browser,std::size_t active,bool outstanding){
    return !outstanding&&active<(browser?kHomePosterWorkers:1U);
}
// Only an already proven native row is eligible for the artwork-only path.
// The call site must have obtained it from a successful exact detail or compact card proof.
inline bool ReuseRecordingCardDetail(const std::string &backend,const std::string &id){
    return backend=="default"&&id.size()==36&&id.rfind("rec_",0)==0&&
        std::all_of(id.begin()+4,id.end(),[](unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
// While the authoritative New rail is pending, show cached native cards
// without starting a second, per-recording canonical search.
inline constexpr bool AllowNativeFallbackCardRead(bool attempted,bool loading){return attempted&&!loading;}
// Native fallback remains visible while a changed snapshot retries it.
inline constexpr bool HomeFallbackNeedsRefresh(bool tracked,bool attempted){return tracked&&!attempted;}
// Never replace valid channel pixels with an empty result.
inline constexpr bool HomeLogoAccept(bool exists,bool valid,bool incoming){return !exists||(!valid&&incoming);}
// Return true if a valid fallback survives invalidation and can be retried
// in place. Only genuinely empty entries need to be removed.
template<class Cache,class Evict>
bool InvalidateHomeFallback(Cache &cache,const std::string &key,bool &attempted,Evict evict){
    auto art=cache.find(key);
    if(art==cache.end())return false;
    if(art->second.valid()){attempted=false;return true;}
    evict(art->second);cache.erase(key);return false;
}
// Preserve the visible range, but prepare the selected rail/card first.
template<class F> void HomeFocusedFirst(int first,int count,int selected,F visit){
    const bool visible=selected>=first&&selected-first<count;
    if(visible)visit(selected);
    for(int i=first;i<first+count;++i)if(!visible||i!=selected)visit(i);
}
// A snapshot revision alone does not change the pixels of a visible rail.
// Compare its bounded displayed range, including appearance/disappearance.
template<class Sequence,class Equal> bool SameHomeVisibleRange(
        const Sequence &a,const Sequence &b,int first,int count,Equal equal){
    for(int col=0;col<count;++col){
        const int i=first+col;
        const bool hasA=i>=0&&std::size_t(i)<a.size();
        const bool hasB=i>=0&&std::size_t(i)<b.size();
        if(hasA!=hasB||(hasA&&!equal(a[i],b[i])))return false;
    }
    return true;
}
// A prerequisite inherits the priority of its dependent rail. Explicit
// collections remain ahead of dashboard work.
inline int HomeRailReadPriority(int section,int first,int rows,int focused,int dependent=-1){
    const auto priority=[&](int s){
        if(s<0)return 0;
        if(s==focused)return 1;
        return s>=first&&s<first+rows?2:3;
    };
    return dependent<0?priority(section):std::min(priority(section),priority(dependent));
}
inline constexpr bool PreemptHomeRailRead(int active,int waiting){
    return active==3&&waiting<3;
}
// Visible native work is FIFO within its priority class. A redraw is not a
// new demand: it must neither reverse the rail nor move a queued card ahead
// of earlier visible work. Promote background work only on its first demand.
template<class Work> void QueueNativeHomeWork(std::deque<Work> &pending,Work request,
        bool visible,std::size_t capacity){
    if(!capacity)return;
    auto queued=std::find_if(pending.begin(),pending.end(),[&](const Work &w){return w.key==request.key;});
    if(queued!=pending.end()){
        if(!visible||queued->visible)return;
        request=std::move(*queued);
        pending.erase(queued);
    }else if(pending.size()>=capacity){
        // A lookahead may not displace a visible request.
        if(!visible&&pending.back().visible)return;
        pending.pop_back();
    }
    request.visible=visible;
    if(visible){
        auto background=std::find_if(pending.begin(),pending.end(),[](const Work &w){return !w.visible;});
        pending.insert(background,std::move(request));
    }else pending.push_back(std::move(request));
}
// The native scraper resolves VDR objects synchronously on the main thread.
// Closed Home may prepare logos, but must not start another scraper call.
inline constexpr bool NativeHomeWorkAllowed(bool menu,bool logoOnly){
    return menu||logoOnly;
}
template<class Work> void CloseNativeHomeWork(std::deque<Work> &pending){
    pending.erase(std::remove_if(pending.begin(),pending.end(),[](const Work &w){
        return !NativeHomeWorkAllowed(false,w.logoOnly);
    }),pending.end());
    for(auto &w:pending)w.visible=false;
}
// Reclassify queued portrait EPG work against the CURRENT viewport, not
// against the view that originally requested it. Retain FIFO within each
// class and keep unrelated native work (focus, logos, schedule) intact.
template<class Work,class IsProgramme,class IsVisible>
void RefreshNativeHomeVisibility(std::deque<Work> &pending,IsProgramme programme,IsVisible visible){
    for(auto &work:pending)if(programme(work))work.visible=visible(work);
    std::stable_partition(pending.begin(),pending.end(),[](const Work &w){return w.visible;});
}
// An unsuccessful native owner request is not always a missing cover.
// Retry a transient result once, after fresh visible cards. Missing covers,
// unsupported services and deterministic decoding errors remain resolved.
inline bool RetryNativeMusicPoster(bool ok,const std::string &message,unsigned retries){
    return !ok&&retries==0&&
        (message=="Musikbibliothek beschäftigt"||message=="Musikbibliothek: Abfrage fehlgeschlagen"||
         message=="MP3-Artwork abgebrochen"||message=="Abgebrochen");
}
// A repeated vertical key need not animate the obsolete intermediate
// viewport. A single settled move retains the approved scroll animation.
inline constexpr bool AnimateHomeRowsForKey(bool repeat,bool interrupted){
    return !repeat&&!interrupted;
}
// Do not spend the visible worker budget on optional lookahead while
// authoritative visible recording data is outstanding.
inline constexpr bool AllowHomePosterLookahead(bool visiblePending,std::size_t active){
    return !visiblePending&&active==0;
}
// Only retry a transport failure or gateway failure once, never a denial,
// missing image, invalid request or arbitrary server error.
inline bool RetryHomePoster(bool ok,long http,const std::string &message,unsigned retries){
    return !ok && retries==0 &&
        (http==502 || http==504 ||
         (http==0 && message=="Core-HTTP-Verbindung fehlgeschlagen"));
}
// Only the existing visible-demand pass can consume a deadline. Never
// retain a request, credential or page across an invalidation.
struct HomeRailRetry {
    unsigned used=0;
    std::int64_t due=0;
    void finish(bool ok,long http,const std::string &message,std::int64_t now){
        if(ok){*this={};return;}
        due=0;
        if(used<2&&(http==503||RetryHomePoster(false,http,message,0)))
            due=now+(used==0?250000000LL:1000000000LL);
    }
    bool take(bool visible,std::int64_t now){
        if(!visible||!due||now<due)return false;
        ++used;due=0;return true;
    }
};
// Keep already displayed personal music pixels only on the existing
// transient HTTP classification, and only inside the same scope generation.
// A denial, authoritative miss or changed scope must replace/discard them.
template<class Poster> bool RetainMusicHistoryPoster(Poster &old,const Poster &incoming){
    if(old.generation!=incoming.generation||!old.poster.valid()||
       !RetryHomePoster(incoming.artStatus.ok,incoming.artStatus.http,incoming.artStatus.message,0))return false;
    old.revision=incoming.revision;old.retries=incoming.retries;old.artStatus=incoming.artStatus;
    return true;
}
// A bounded Home working set with stable node addresses. Evict individual
// least-recently used entries, never the entire cache on a capacity miss.
template<class Key,class Value> class HomeLru {
    std::map<Key,Value> entries;
    std::map<Key,std::uint64_t> used;
    std::uint64_t clock=0;
    void touch(const Key &key){used[key]=++clock;}
public:
    auto find(const Key &key){
        auto it=entries.find(key);if(it!=entries.end())touch(key);return it;
    }
    auto find(const Key &key) const{return entries.find(key);}
    auto end(){return entries.end();}
    auto end() const{return entries.end();}
    auto size() const{return entries.size();}
    template<class F> std::size_t totalWeight(F weight) const {
        std::size_t sum=0;for(const auto &entry:entries)sum+=weight(entry.second);return sum;
    }
    void clear(){entries.clear();used.clear();clock=0;}
    template<class V> auto emplace(const Key &key,V &&v){
        auto result=entries.emplace(key,std::forward<V>(v));touch(key);return result;
    }
    template<class V> void insertOrAssign(const Key &key,V &&v){
        entries.insert_or_assign(key,std::forward<V>(v));touch(key);
    }
    void erase(const Key &key){entries.erase(key);used.erase(key);}
    template<class F> void evictOldest(F beforeErase){
        if(used.empty())return;
        auto oldest=used.begin();
        for(auto it=used.begin();it!=used.end();++it)if(it->second<oldest->second)oldest=it;
        auto entry=entries.find(oldest->first);
        beforeErase(entry->first,entry->second);
        entries.erase(entry);used.erase(oldest);
    }
    void evictOldest(){evictOldest([](const Key &,const Value &){});}
    template<class F> void eraseIf(F predicate){
        for(auto it=entries.begin();it!=entries.end();){
            if(predicate(it->first,it->second)){used.erase(it->first);it=entries.erase(it);}
            else ++it;
        }
    }
};
// Candidate images are a different API identity from recording Artwork IDs.
// The variant also isolates differently prepared pixels at the same size.
inline auto MovieArtworkCacheKey(const std::string &scope,const std::string &backend,
    unsigned long profile,const std::string &variant,const std::string &asset,int w,int h){
    return std::make_tuple(scope,backend,"candidate:"+std::to_string(profile)+":"+variant+":"+asset,w,h);
}
// Bound a view's retained rasters without evicting visible entries just
// to accept a completion from a previous viewport. The caller owns the map.
template<class Map,class Weight,class Protected>
bool MakeVideoRasterRoom(Map &items,std::size_t incoming,std::size_t budget,
                         std::size_t limit,Weight weight,Protected keep){
    if(incoming>budget||!limit)return false;
    std::size_t total=0;
    for(const auto &item:items)total+=weight(item.second);
    while(items.size()>=limit||total>budget-incoming){
        auto victim=std::find_if(items.begin(),items.end(),[&](const auto &item){return !keep(item.first);});
        if(victim==items.end())return false;
        total-=weight(victim->second);items.erase(victim);
    }
    return true;
}
// The video worker owns these pixels until the readback moves into the
// existing cast cache. The renderer borrows the same map for every frame.
template<class Image> struct VideoPortraits {
    std::map<std::string,Image> images;
    std::string add(std::size_t index, Image &&image){
        if(!image.valid())return {};
        const auto id=std::to_string(index);
        images.emplace("api:"+id,std::move(image));
        return id;
    }
    std::size_t bytes()const{
        std::size_t total=0;
        for(const auto &item:images)total+=item.second.argb.capacity()*sizeof(uint32_t);
        return total;
    }
};

 // Private image bytes/pixels only: no rail, detail or artwork manifest.
 // A fresh authorized manifest must confirm the asset before a caller uses it.
template<class Key,class Value> class PrivateArtworkCache {
 public:
    using Clock=std::chrono::steady_clock;
    using Epoch=std::uint64_t;
    struct Entry {std::string asset;Value pixels;Clock::time_point expires{};};
 private:
    using Stored=std::shared_ptr<const Entry>;
    std::mutex lock;
    std::condition_variable changed;
    HomeLru<Key,Stored> items;
    std::map<Key,Epoch> flights;
    std::atomic<Epoch> epoch_{1};
    bool denied=false;
    const std::size_t budget;
    static std::size_t bytes(const Stored &e){return e->pixels.argb.capacity()*sizeof(uint32_t);}
    Stored findLocked(const Key &key,Clock::time_point now){
        auto it=items.find(key);
        if(it==items.end())return {};
        if(now>=it->second->expires){items.erase(key);return {};}
        return it->second;
    }
    void expireLocked(Clock::time_point now){
        items.eraseIf([&](const auto &,const Stored &v){return v->expires<=now;});
    }
    void putLocked(const Key &key,Stored e,Clock::time_point now){
        expireLocked(now);
        items.erase(key);
        if(e->asset.empty()||!e->pixels.valid()||e->expires<=now||bytes(e)>budget)return;
        while(items.size()&&(items.size()>=192||items.totalWeight(bytes)+bytes(e)>budget))items.evictOldest();
        items.emplace(key,std::move(e));
    }
    void invalidateLocked(){
        ++epoch_;items.clear();flights.clear();changed.notify_all();
    }
 public:
    explicit PrivateArtworkCache(std::size_t limit):budget(limit){}
    Epoch epoch()const{return epoch_.load();}
    bool current(Epoch expected)const{return epoch()==expected;}
    Entry getFor(Epoch expected,const Key &key,Clock::time_point now=Clock::now()){
        Stored value;
        {
            std::lock_guard<std::mutex> guard(lock);
            if(!current(expected))return {};
            value=findLocked(key,now);
        }
        // Large raster copies are outside the mutex shared with OSD invalidation.
        Entry copy=value?*value:Entry{};
        return current(expected)?std::move(copy):Entry{};
    }
    Entry get(const Key &key,Clock::time_point now=Clock::now()){return getFor(epoch(),key,now);}
    // OSD fast path: never wait for a worker or its single flight. Copy only
    // the already decoded, immutable exact raster after releasing the lock.
    Entry tryGetFor(Epoch expected,const Key &key,const std::string &asset,Clock::time_point now=Clock::now()){
        Stored value;
        {
            std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
            if(!guard.owns_lock()||!current(expected))return {};
            value=findLocked(key,now);
            if(!value||value->asset!=asset)return {};
        }
        Entry copy=*value;
        return current(expected)?std::move(copy):Entry{};
    }
    void eraseFor(Epoch expected,const Key &key){
        std::lock_guard<std::mutex> guard(lock);
        if(current(expected))items.erase(key);
    }
    void erase(const Key &key){eraseFor(epoch(),key);}
    void putFor(Epoch expected,const Key &key,Entry e,Clock::time_point now=Clock::now()){
        auto value=std::make_shared<const Entry>(std::move(e));
        std::lock_guard<std::mutex> guard(lock);
        if(current(expected))putLocked(key,std::move(value),now);
    }
    void put(const Key &key,Entry e,Clock::time_point now=Clock::now()){putFor(epoch(),key,std::move(e),now);}
    void clear(){std::lock_guard<std::mutex> guard(lock);denied=false;invalidateLocked();}
    // A denial invalidates once until a fresh authorized resolver succeeds.
    // Repeated denied reads must not start an invalidation/reload loop.
    bool revoke(Epoch expected){
        std::lock_guard<std::mutex> guard(lock);
        if(!current(expected)||denied)return false;
        denied=true;invalidateLocked();return true;
    }
    void authorized(Epoch expected){
        std::lock_guard<std::mutex> guard(lock);
        if(current(expected))denied=false;
    }
    // Worker-only single flight for an exact, freshly authorized candidate.
    // A no-store result is returned to its own caller only. Other callers
    // may fetch it independently following the existing HTTP policy.
    template<class Loader>
    Entry getOrLoad(Epoch expected,const Key &key,const std::string &asset,Loader load){
        {
            std::unique_lock<std::mutex> guard(lock);
            for(;;){
                if(!current(expected))return {};
                auto value=findLocked(key,Clock::now());
                if(value&&value->asset==asset){
                    guard.unlock();
                    Entry copy=*value;
                    return current(expected)?std::move(copy):Entry{};
                }
                if(!flights.count(key)){flights.emplace(key,expected);break;}
                changed.wait(guard);
            }
        }
        auto finish=[&]{
            auto flight=flights.find(key);
            if(flight!=flights.end()&&flight->second==expected)flights.erase(flight);
            changed.notify_all();
        };
        try{
            auto result=load();
            // The retained copy is prepared outside the mutex.
            Stored retained;
            if(result.asset==asset&&result.pixels.valid()&&result.expires>Clock::now()&&
               result.pixels.argb.capacity()*sizeof(uint32_t)<=budget)
                retained=std::make_shared<const Entry>(result);
            {
                std::lock_guard<std::mutex> guard(lock);
                if(current(expected)&&retained)putLocked(key,std::move(retained),Clock::now());
                finish();
            }
            return current(expected)?std::move(result):Entry{};
        }catch(...){
            std::lock_guard<std::mutex> guard(lock);finish();throw;
        }
    }
    void expire(Clock::time_point now=Clock::now()){
        std::lock_guard<std::mutex> guard(lock);expireLocked(now);
    }
    std::size_t pixelBytes(){std::lock_guard<std::mutex> guard(lock);return items.totalWeight(bytes);}
 };
}
#endif
