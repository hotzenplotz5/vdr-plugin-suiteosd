#pragma once
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <future>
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
inline bool fastDispatch(bool pending){return pending&&homeTimingMode()!=HomeTimingMode::Baseline;}
inline std::int64_t monotonicNs(){
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline std::atomic<unsigned long long> dispatchSerial{0};
inline thread_local unsigned long long dispatchId=0;
inline thread_local const std::atomic<bool> *dispatchCancel=nullptr;
inline bool dispatchCancelled(){return dispatchCancel&&dispatchCancel->load();}
inline void homeTrace(const char *stage,unsigned long long id=dispatchId){
    const auto mode=homeTimingMode();
    if(mode==HomeTimingMode::Off)return;
    const auto ns=static_cast<long long>(monotonicNs());
    const char *name=mode==HomeTimingMode::Baseline?"baseline":"fast";
    // Only fixed stage labels, monotonic time and process-local correlation ID.
    syslog(LOG_INFO,"suiteosd: HOME_TRACE mode=%s id=%llu stage=%s ns=%lld",name,id,stage,ns);
    std::fprintf(stderr,"suiteosd: HOME_TRACE mode=%s id=%llu stage=%s ns=%lld\n",name,id,stage,ns);
}
struct PerfStage {
    const char *end;
    PerfStage(const char *start,const char *finish):end(finish){homeTrace(start);}
    ~PerfStage(){homeTrace(end);}
};
template<class T> class DispatchFuture {
    std::future<T> future;
    unsigned long long id=0;
public:
    DispatchFuture()=default;
    DispatchFuture(std::future<T> f,unsigned long long n):future(std::move(f)),id(n){}
    DispatchFuture(DispatchFuture&&)=default;
    DispatchFuture& operator=(DispatchFuture&&)=default;
    bool valid() const noexcept{return future.valid();}
    template<class D> auto wait_for(const D &duration) const{return future.wait_for(duration);}
    void wait() const{future.wait();}
    T get(){homeTrace("take",id);return future.get();}
};
template<class F> auto dispatchAsync(const char *kind,F fn,std::shared_ptr<std::atomic<bool>> cancel={}){
    using T=std::invoke_result_t<F&>;
    const auto id=homeTimingMode()==HomeTimingMode::Off?0:++dispatchSerial;
    homeTrace(kind,id);
    auto future=std::async(std::launch::async,[id,fn=std::move(fn),cancel=std::move(cancel)]() mutable -> T{
        dispatchId=id;dispatchCancel=cancel.get();
        // This scope ends immediately before std::async publishes readiness.
        PerfStage work("worker_start","worker_return");
        return fn();
    });
    return DispatchFuture<T>(std::move(future),id);
}

struct HomePerfCounters {
    std::atomic<unsigned long long> http{0}, httpBytes{0}, httpUs{0}, connections{0}, decodes{0}, decodeUs{0};
};
inline HomePerfCounters homePerf;
// Measure only the Service call, separately from image decode and lock scope.
struct ScraperServicePerf {
    const std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    ScraperServicePerf(){homeTrace("scraper_service_begin");}
    ~ScraperServicePerf(){homeTrace("scraper_service_end");}
};
template<class F> bool measureScraperService(F &&fn){ScraperServicePerf perf;return fn();}
struct DecodePerf {
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    DecodePerf(){homeTrace("decode_begin");}
    ~DecodePerf(){
        homeTrace("decode_end");
        ++homePerf.decodes;
        homePerf.decodeUs+=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
    }
};
}
