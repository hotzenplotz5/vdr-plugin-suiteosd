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
#include <vector>
namespace suiteosd {
// Small bounded concurrent working set; not a server-side request gate.
inline constexpr std::size_t kHomePosterWorkers=4;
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
// Closed Home is serviced by VDR's idle hook. Decode a bounded group of
// logo-only requests in one worker/readback instead of waiting for another
// idle hook between every logo. Never pull a scraper request into this batch.
inline constexpr std::size_t kClosedNativeLogoBatch=16;
template<class Work> std::vector<Work> TakeClosedNativeLogoBatch(std::deque<Work> &pending){
    std::vector<Work> batch;
    batch.reserve(std::min(pending.size(),kClosedNativeLogoBatch));
    while(batch.size()<kClosedNativeLogoBatch&&!pending.empty()&&pending.front().logoOnly){
        batch.push_back(std::move(pending.front()));
        pending.pop_front();
    }
    return batch;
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
 // Private image bytes/pixels only: no rail, detail or artwork manifest.
 // A fresh authorized manifest must confirm the asset before a caller uses it.
 template<class Key,class Value> class PrivateArtworkCache {
 public:
    using Clock=std::chrono::steady_clock;
    struct Entry {std::string asset;Value pixels;Clock::time_point expires{};};
 private:
    std::mutex lock;
    HomeLru<Key,Entry> items;
    std::size_t budget;
    static std::size_t bytes(const Entry &e){return e.pixels.argb.capacity()*sizeof(uint32_t);}
 public:
    explicit PrivateArtworkCache(std::size_t limit):budget(limit){}
    Entry get(const Key &key,Clock::time_point now=Clock::now()){
        std::lock_guard<std::mutex> guard(lock);
        auto it=items.find(key);
        if(it==items.end())return {};
        if(now>=it->second.expires){items.erase(key);return {};}
        return it->second;
    }
    void erase(const Key &key){std::lock_guard<std::mutex> guard(lock);items.erase(key);}
    void put(const Key &key,Entry e,Clock::time_point now=Clock::now()){
        std::lock_guard<std::mutex> guard(lock);
        items.eraseIf([&](const auto &,const Entry &v){return v.expires<=now;});
        items.erase(key);
        if(e.asset.empty()||!e.pixels.valid()||e.expires<=now||bytes(e)>budget)return;
        while(items.size()&&(items.size()>=192||items.totalWeight(bytes)+bytes(e)>budget))items.evictOldest();
        items.emplace(key,std::move(e));
    }
    void clear(){std::lock_guard<std::mutex> guard(lock);items.clear();}
    void expire(Clock::time_point now=Clock::now()){
        std::lock_guard<std::mutex> guard(lock);
        items.eraseIf([&](const auto &,const Entry &e){return e.expires<=now;});
    }
    std::size_t pixelBytes(){std::lock_guard<std::mutex> guard(lock);return items.totalWeight(bytes);}
 };
}
#endif
