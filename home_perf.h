#pragma once
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <future>
#include <functional>
#include <thread>
#include <memory>
#include <type_traits>
#include <utility>
#include <syslog.h>
namespace suiteosd {
// A/B uses the same binary. Without opt-in, no per-stage log is emitted.
enum class HomeTimingMode { Off, Baseline, Fast };
inline HomeTimingMode homeTimingMode(){
    static const auto mode=[]{
        const char *s=std::getenv("VDR_SUITEOSD_TIMING");
        if(s&&std::strcmp(s,"baseline")==0)return HomeTimingMode::Baseline;
        if(s&&std::strcmp(s,"fast")==0)return HomeTimingMode::Fast;
        return HomeTimingMode::Off;
    }();
    return mode;
}
// Runtime tracing is independent of the dispatcher A/B setting.
inline std::atomic<int> homeTraceOverride{-1};
inline bool homeTraceEnabled(){
    const int value=homeTraceOverride.load(std::memory_order_relaxed);
    return value<0?homeTimingMode()!=HomeTimingMode::Off:value!=0;
}
inline bool fastDispatch(bool pending){return pending&&homeTimingMode()!=HomeTimingMode::Baseline;}
inline std::int64_t monotonicNs(){
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline std::atomic<unsigned long long> dispatchSerial{0};
inline thread_local unsigned long long dispatchId=0;
inline std::atomic<unsigned long long> homeRunSerial{0};
inline thread_local unsigned long long homeTraceRun=0;
struct HomeTraceLifetime {
    unsigned long long id=homeTraceRun;
    ~HomeTraceLifetime(){if(homeTraceRun==id)homeTraceRun=0;}
};
inline thread_local const std::atomic<bool> *dispatchCancel=nullptr;
inline bool dispatchCancelled(){return dispatchCancel&&dispatchCancel->load();}
inline void homeTrace(const char *stage,unsigned long long id=dispatchId,unsigned long long run=homeTraceRun){
    if(!homeTraceEnabled())return;
    const auto mode=homeTimingMode();
    const auto ns=static_cast<long long>(monotonicNs());
    const char *name=mode==HomeTimingMode::Baseline?"baseline":"fast";
    // Only fixed stage labels, monotonic time and process-local correlation ID.
    syslog(LOG_INFO,"suiteosd: HOME_TRACE mode=%s id=%llu stage=%s ns=%lld run=%llu",name,id,stage,ns,run);
    if(homeTimingMode()!=HomeTimingMode::Off)
        std::fprintf(stderr,"suiteosd: HOME_TRACE mode=%s id=%llu stage=%s ns=%lld run=%llu\n",name,id,stage,ns,run);
}
// Counts collected at the real draw calls, never inferred from cache readiness.
struct HomeRailPerf {
    int section=-1,first=0,state=0,cards=0,slots=0,artwork=0;
    long long composedNs=0;
    void record(bool slot,bool valid){++cards;if(slot||valid)++slots;if(valid)++artwork;}
    bool same(const HomeRailPerf &o) const {
        return section==o.section&&first==o.first&&state==o.state&&cards==o.cards&&slots==o.slots&&artwork==o.artwork;
    }
};
inline void homeRailFrame(const HomeRailPerf &f,unsigned long long run,unsigned long long view,
                          unsigned long long frame,int focus,long long ns){
    if(!homeTraceEnabled()||!run)return;
    const char *state=f.state==1?"ready":f.state==2?"empty":f.state==3?"error":"pending";
    const char *format="suiteosd: HOME_RAIL_FRAME run=%llu view=%llu frame=%llu section=%d first=%d focus=%d state=%s cards=%d slots=%d artwork=%d compose_ns=%lld ns=%lld";
    char message[512];
    std::snprintf(message,sizeof(message),format,run,view,frame,f.section,f.first,focus,state,f.cards,f.slots,f.artwork,f.composedNs,ns);
    syslog(LOG_INFO,"%s",message);
    if(homeTimingMode()!=HomeTimingMode::Off)std::fprintf(stderr,"%s\n",message);
}
inline void homeJobRail(int section,int kind,bool visible,unsigned long long artwork=0,
                        unsigned long generation=0,unsigned long revision=0,const char *role="rail",long long queuedNs=0){
    if(!homeTraceEnabled())return;
    syslog(LOG_INFO,"suiteosd: HOME_JOB run=%llu id=%llu section=%d kind=%d visible=%d art=%llu generation=%lu revision=%lu role=%s queued_ns=%lld ns=%lld",
           homeTraceRun,dispatchId,section,kind,int(visible),artwork,generation,revision,role,queuedNs,static_cast<long long>(monotonicNs()));
}
// Always-on threshold-only journal evidence; no periodic sampling, no URLs,
// keys, credentials, titles or other user data. Thread token is process-local.
using SlowClock=std::chrono::steady_clock;
inline long long slowUs(SlowClock::time_point start,SlowClock::time_point end=SlowClock::now()){
    return std::chrono::duration_cast<std::chrono::microseconds>(end-start).count();
}
inline void reportSlowDuration(const char *category,const char *stage,long long us,
                               long long thresholdUs=50000){
    if(us<thresholdUs)return;
    const auto thread=std::hash<std::thread::id>{}(std::this_thread::get_id());
    syslog(LOG_WARNING,"suiteosd: SUITEOSD_SLOW_%s stage=%s duration_us=%lld severity=%s thread=%zu dispatch=%llu",
           category,stage,static_cast<long long>(us),us>=1000000?"critical":us>=200000?"slow":"notice",
           thread,dispatchId);
}
inline void reportSlow(const char *category,const char *stage,SlowClock::time_point start,
                       long long thresholdUs=50000){
    reportSlowDuration(category,stage,slowUs(start),thresholdUs);
}
// Declare before native lock objects, mark after acquiring them. Reverse
// destruction order emits the journal evidence only after the locks release.
struct SlowLockScope {
    const char *acquireStage,*heldStage;
    SlowClock::time_point start=SlowClock::now(),acquiredAt{};
    long long serviceUs=0;
    SlowLockScope(const char *a,const char *h):acquireStage(a),heldStage(h){}
    void acquired(){acquiredAt=SlowClock::now();}
    ~SlowLockScope(){
        const auto end=SlowClock::now();
        if(acquiredAt==SlowClock::time_point{}){
            reportSlowDuration("LOCK",acquireStage,slowUs(start,end));return;
        }
        reportSlowDuration("LOCK",acquireStage,slowUs(start,acquiredAt));
        reportSlowDuration("LOCK",heldStage,slowUs(acquiredAt,end));
        reportSlowDuration("SERVICE","tvscraper",serviceUs);
    }
    SlowLockScope(const SlowLockScope&)=delete;
    SlowLockScope& operator=(const SlowLockScope&)=delete;
};
struct SlowScope {
    const char *category,*stage;
    long long threshold;
    SlowClock::time_point start=SlowClock::now();
    SlowScope(const char *c,const char *s,long long limit=50000):category(c),stage(s),threshold(limit){}
    ~SlowScope(){reportSlow(category,stage,start,threshold);}
    SlowScope(const SlowScope&)=delete;
    SlowScope& operator=(const SlowScope&)=delete;
};
struct PerfStage {
    const char *end;
    PerfStage(const char *start,const char *finish):end(finish){homeTrace(start);}
    ~PerfStage(){homeTrace(end);}
};
template<class T> class DispatchFuture {
    std::future<T> future;
    unsigned long long id=0,run=0;
public:
    DispatchFuture()=default;
    DispatchFuture(std::future<T> f,unsigned long long n,unsigned long long r):future(std::move(f)),id(n),run(r){}
    DispatchFuture(DispatchFuture&&)=default;
    DispatchFuture& operator=(DispatchFuture&&)=default;
    bool valid() const noexcept{return future.valid();}
    template<class D> auto wait_for(const D &duration) const{return future.wait_for(duration);}
    void wait() const{future.wait();}
    T get(){homeTrace("take",id,run);return future.get();}
};
template<class F> auto dispatchAsync(const char *kind,F fn,std::shared_ptr<std::atomic<bool>> cancel={}){
    using T=std::invoke_result_t<F&>;
    const auto id=homeTraceEnabled()?++dispatchSerial:0;
    const auto run=homeTraceRun;
    homeTrace(kind,id,run);
    auto future=std::async(std::launch::async,[id,run,kind,fn=std::move(fn),cancel=std::move(cancel)]() mutable -> T{
        dispatchId=id;homeTraceRun=run;dispatchCancel=cancel.get();
        // This scope ends immediately before std::async publishes readiness.
        SlowScope slow("WORKER",kind,1000000);
        PerfStage work("worker_start","worker_return");
        return fn();
    });
    return DispatchFuture<T>(std::move(future),id,run);
}

struct HomePerfCounters {
    std::atomic<unsigned long long> http{0}, httpBytes{0}, httpUs{0}, connections{0}, decodes{0}, decodeUs{0};
    std::atomic<unsigned long long> imageRequests{0}, apiRequests{0};
};
inline HomePerfCounters homePerf;
// Measure only the Service call, separately from image decode and lock scope.
struct ScraperServicePerf {
    SlowClock::time_point start=SlowClock::now();
    SlowLockScope *locked;
    explicit ScraperServicePerf(SlowLockScope *scope):locked(scope){homeTrace("scraper_service_begin");}
    ~ScraperServicePerf(){
        const auto elapsed=slowUs(start);
        homeTrace("scraper_service_end");
        if(locked)locked->serviceUs+=elapsed;
        else reportSlowDuration("SERVICE","tvscraper",elapsed);
    }
};
template<class F> bool measureScraperService(F &&fn,SlowLockScope *locked=nullptr){ScraperServicePerf perf(locked);return fn();}
struct DecodePerf {
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    DecodePerf(){homeTrace("decode_begin");}
    ~DecodePerf(){
        homeTrace("decode_end");
        reportSlow("DECODE","artwork",start,200000);
        ++homePerf.decodes;
        homePerf.decodeUs+=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
    }
};
}
