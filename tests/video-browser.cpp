#include "../video_browser.h"
#include "../home_cache.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <future>
#include <atomic>
#include <stdexcept>
#include <type_traits>

using namespace suiteosd;

int main(int argc, char **argv)
{
    assert(argc == 2);
    {
        VideoBookmarkReturn bookmark;
        VideoPosition view{9000,20000};
        VideoBookmarkEvent e{16,42,12000,20000};
        assert(!bookmark.accept(&e));
        bookmark.begin(42);
        assert(!bookmark.take(42,view)); // Idle before the bookmark
        unsigned shortPayload=4;
        assert(!bookmark.accept(&shortPayload));
        e.session=41; assert(!bookmark.accept(&e));
        e.session=42; e.positionMs=22000; assert(!bookmark.accept(&e));
        e.positionMs=12000; assert(bookmark.accept(&e));
        assert(!bookmark.accept(&e) && !bookmark.take(41,view));
        assert(bookmark.take(42,view) && view.position==12000);
        assert(!bookmark.take(42,view));
        bookmark.begin(43);
        e={16,43,0,0};
        assert(bookmark.accept(&e) && bookmark.take(43,view));
        assert(view.label().empty());
        bookmark.begin(44); e={16,44,5000,0}; assert(bookmark.accept(&e));
        bookmark.begin(45); assert(!bookmark.take(44,view));
        std::cout<<"MP7_BOOKMARK_RETURN=PASS\n";
    }
    {
        VideoPosition pos;
        pos.observe(0,0,true,5000,9000);
        assert(pos.label().empty());
        pos.observe(5,5,true,65000,120000);
        pos.observe(7,5,true,3000,4000);
        assert(pos.label()=="1:05 / 2:00");
        pos.observe(5,5,true,9000,-1);
        assert(pos.label()=="Fortsetzen bei 0:09");
        pos.observe(5,5,true,11000,10000);
        assert(pos.label().empty());
        pos.observe(5,5,true,10000,10000);
        assert(pos.label()=="0:10 / 0:10");
        pos.observe(5,5,true,3661000,7200000);
        assert(pos.label()=="1:01:01 / 2:00:00");
        pos.observe(5,5,false,5000,6000);
        assert(pos.label().empty());
        std::cout<<"MP7_POSITION_EVENT=PASS\n";
    }
    {
        ScheduleRefresh refresh;
        using namespace std::chrono;
        const auto start=steady_clock::time_point{};
        assert(!refresh.take(false,false,start));
        assert(refresh.take(true,false,start));
        for(int ms=1;ms<750;++ms)
            assert(!refresh.take(true,false,start+milliseconds(ms)));
        assert(refresh.take(false,false,start+milliseconds(750)));
        assert(!refresh.take(true,false,start+milliseconds(751)));
        assert(refresh.take(false,true,start+milliseconds(752)));
        assert(!refresh.take(false,false,start+seconds(3)));
        assert(refresh.take(true,false,start+seconds(4)));
        assert(refresh.take(true,false,start+milliseconds(4750)));
        std::cout << "NATIVE_SCHEDULE_COALESCING=PASS\n";
    }
    for(const std::string variant : {"poster","portrait","backdrop"}){
        assert(VideoArtworkTrace(variant,true)=="video_"+variant+"_hit");
        assert(VideoArtworkTrace(variant,false)=="video_"+variant+"_miss");
    }
    assert(std::string(VideoArtworkTrace("private",true))=="video_variant_unknown");
    std::cout << "VIDEO_ARTWORK_VARIANTS=PASS\n";
    assert(VideoPosterNeeded(true,false,false));
    assert(!VideoPosterNeeded(false,false,true));
    assert(!VideoPosterNeeded(false,true,false));
    assert(VideoPosterNeeded(false,true,true));
    const auto freshAge=std::chrono::seconds(45);
    assert(ReuseVideoViewMatch("a","a","matched",freshAge));
    assert(!ReuseVideoViewMatch("a","b","matched",freshAge));
    assert(!ReuseVideoViewMatch("","","matched",freshAge));
    assert(!ReuseVideoViewMatch("a","a","ambiguous",freshAge));
    assert(!ReuseVideoViewMatch("a","a","matched",std::chrono::minutes(30)));
    std::cout << "VIDEO_VIEW_POSTER_REUSE=PASS\n";
    assert(RecordingCardReadAllowed(true,0,false));
    assert(RecordingCardReadAllowed(true,3,false));
    assert(!RecordingCardReadAllowed(true,4,false));
    assert(!RecordingCardReadAllowed(true,0,true));
    assert(RecordingCardReadAllowed(false,0,false));
    assert(!RecordingCardReadAllowed(false,1,false));
    const auto recId="rec_"+std::string(32,'a');
    assert(ReuseRecordingCardDetail("default",recId));
    assert(!ReuseRecordingCardDetail("foreign",recId));
    assert(!ReuseRecordingCardDetail("default","rec_invalid"));
    assert(!ReuseRecordingCardDetail("default",recId+"\nsc1_"+std::string(32,'a')));
    std::cout<<"NATIVE_RECORDING_CARD_WORKERS=PASS\n";

    // The existing NativeHome owner may reuse only a current, bounded,
    // device-authorized projection in the same live recording SSE epoch.
    {
        struct Page {
            std::string recordingScope,historyScope;
            std::vector<int> cards;
        };
        RecordingProjectionFence fence;
        HomeProjectionCache<int,Page> pages;
        auto at=HomeProjectionCache<int,Page>::Clock::now();
        Page page{"scope-a","",{1,2,3}};
        auto put=[&](int key,const Page &p,unsigned long profile=7,const std::string &credential="cred-a"){
            const auto stream=fence.capture();
            pages.put(key,p,credential,profile,stream,stream,pages.version(),at,at);
        };
        put(1,page);assert(!pages.get(1,7,fence.capture(),at));
        fence.connected();const auto live=fence.capture();assert(live);
        put(1,page);put(2,page);
        auto warm=pages.get(1,7,live,at);assert(warm&&warm->page.cards==page.cards&&warm->credential=="cred-a");
        assert(pages.current(warm->stamp,7,live,at+std::chrono::seconds(4)));
        assert(!pages.current(warm->stamp,7,live,at+std::chrono::seconds(5)));
        assert(!pages.get(1,8,live,at)); // profile change
        put(1,page);put(3,page);put(4,page);put(5,page);put(6,page);
        assert(!pages.get(2,7,live,at)); // at most five, LRU
        auto before=pages.get(1,7,live,at);assert(before);
        Page drift{"scope-b","",{9}};put(3,drift);
        assert(!pages.current(before->stamp,7,live,at)&&!pages.get(1,7,live,at));
        auto same=pages.get(3,7,live,at);assert(same);
        put(1,drift,7,"cred-b");assert(!pages.current(same->stamp,7,live,at)); // credential partition
        Page privateHistory{"scope-b","account",{4}};put(2,privateHistory,7,"cred-b");
        assert(!pages.get(2,7,live,at));
        Page large{"scope-b","",std::vector<int>(13,1)};put(2,large,7,"cred-b");
        assert(!pages.get(2,7,live,at));
        auto version=pages.version();
        put(1,Page{},7,"cred-b");assert(!pages.get(1,7,live,at)); // missing live proof
        pages.put(1,drift,"cred-b",7,live,live,version,at,at);
        assert(!pages.get(1,7,live,at)); // retired request cannot resurrect
        put(1,page);fence.changed();
        assert(!pages.get(1,7,fence.capture(),at));
        pages.put(1,page,"cred-a",7,live,fence.capture(),pages.version(),at,at);
        assert(!pages.get(1,7,fence.capture(),at)); // racing update
        put(1,page);fence.disconnected();assert(!fence.capture()&&!pages.get(1,7,0,at));
        fence.connected();assert(fence.capture()!=live&&!pages.get(1,7,fence.capture(),at));
        // Expired proof never authorizes a retained projection. An
        // independently authorized page may renew the same live domain.
        put(1,page);const auto nextLive=fence.capture();
        assert(!pages.get(1,7,nextLive,at+std::chrono::seconds(6)));
        assert(pages.needsProof(7,nextLive,at+std::chrono::seconds(6)));
        pages.put(2,page,"cred-a",7,nextLive,nextLive,pages.version(),at+std::chrono::seconds(6),at+std::chrono::seconds(6));
        assert(pages.get(1,7,nextLive,at+std::chrono::seconds(6)));
        assert(!pages.get(1,7,nextLive,at+std::chrono::seconds(60)));
        const auto renewed=at+std::chrono::seconds(7);
        pages.put(3,Page{"scope-a","",std::vector<int>(20,1)},"cred-a",7,nextLive,nextLive,pages.version(),renewed,renewed,200,256);
        assert(pages.get(3,7,nextLive,renewed));
        pages.put(4,page,"cred-a",7,nextLive,nextLive,pages.version(),renewed,renewed,257,256);
        assert(!pages.get(4,7,nextLive,renewed));
        pages.put(5,page,"cred-a",7,nextLive,nextLive,pages.version(),renewed,renewed,100,256);
        assert(!pages.get(3,7,nextLive,renewed)&&pages.get(5,7,nextLive,renewed));
        const auto oldVersion=pages.version();
        const auto oldStream=fence.capture();
        fence.disconnected();
        assert(!pages.get(5,7,fence.capture(),renewed));
        pages.clear(); // profile switch while offline
        fence.connected();
        const auto active=fence.capture();
        pages.put(5,drift,"cred-b",8,active,active,pages.version(),renewed,renewed);
        pages.put(5,page,"cred-a",7,oldStream,active,oldVersion,renewed,renewed);
        auto fresh=pages.get(5,8,active,renewed);
        assert(fresh && fresh->credential=="cred-b" && fresh->page.recordingScope=="scope-b");
        assert(!pages.get(5,7,active,renewed));
        fence.disconnected();
        assert(!pages.current(fresh->stamp,8,fence.capture(),renewed));
        fence.connected();
        assert(!pages.get(5,8,fence.capture(),renewed));
        std::cout<<"NP5C_OFFLINE_RECONNECT_PROFILE=PASS\n";
        std::cout<<"NATIVE_HOME_PROJECTION_CACHE=PASS\n";
    }


    // Reopening an OSD uses the same process-owned raster cache. Verify its
    // real key construction, TTL, bounded LRU and variant/scope separation.
    struct Pixels {
        std::vector<uint32_t> argb;
        bool valid() const {return !argb.empty();}
    };
    {
        VideoPortraits<Pixels> worker;
        Pixels source{{1,2,3,4}};
        const auto *pixels=source.argb.data();
        const auto bytes=source.argb.capacity()*sizeof(uint32_t);
        assert(worker.add(0,Pixels{}).empty());
        const auto id=worker.add(1,std::move(source));
        assert(id=="1" && worker.images.size()==1);
        auto view=std::move(worker);
        for(int frame=0;frame<100;++frame){
            const auto &image=view.images.at("api:"+id);
            assert(image.argb.data()==pixels && view.bytes()==bytes);
        }
        view.images.clear();
        assert(view.bytes()==0);
        std::cout << "VIDEO_PORTRAIT_STORAGE=PASS\n";
    }
    const auto key=MovieArtworkCacheKey("device-a","default",1,"poster","movie:13:/cover.jpg",2,2);
    using Key=std::decay_t<decltype(key)>;
    PrivateArtworkCache<Key,Pixels> cache(32);
    const auto now=std::chrono::steady_clock::now();
    const auto expiry=now+std::chrono::seconds(5);
    const auto other=MovieArtworkCacheKey("device-b","default",1,"poster","movie:13:/cover.jpg",2,2);
    const auto next=MovieArtworkCacheKey("device-a","default",2,"poster","movie:13:/cover.jpg",2,2);
    const auto backdrop=MovieArtworkCacheKey("device-a","default",1,"backdrop","movie:13:/cover.jpg",2,2);
    const auto portrait=MovieArtworkCacheKey("device-a","default",1,"portrait","movie:13:/cover.jpg",2,2);
    const auto foreign=MovieArtworkCacheKey("device-a","foreign",1,"poster","movie:13:/cover.jpg",2,2);
    cache.put(key,{"movie:13:/cover.jpg",{{1,2,3,4}},expiry},now);
    assert(cache.get(key,now).pixels.valid());
    assert(cache.tryGetFor(cache.epoch(),key,"movie:13:/cover.jpg",now).pixels.valid());
    assert(!cache.tryGetFor(cache.epoch(),key,"another-asset",now).pixels.valid());
    assert(!cache.tryGetFor(cache.epoch(),key,"movie:13:/cover.jpg",expiry).pixels.valid());
    cache.put(key,{"movie:13:/cover.jpg",{{1,2,3,4}},expiry},now);
    for(const auto &miss:{other,next,backdrop,portrait,foreign})
        assert(!cache.get(miss,now).pixels.valid());
    cache.put(backdrop,{"movie:13:/cover.jpg",{{1,2,3,4}},expiry},now);
    assert(cache.get(key,now).pixels.valid()); // keep poster most recent
    cache.put(portrait,{"movie:13:/cover.jpg",{{1,2,3,4}},expiry},now);
    assert(!cache.get(backdrop,now).pixels.valid()&&cache.pixelBytes()<=32);
    assert(!cache.get(key,expiry).pixels.valid());
    const auto retiredEpoch=cache.epoch();
    cache.clear();
    assert(cache.pixelBytes()==0&&!cache.get(portrait,now).pixels.valid());
    assert(!cache.tryGetFor(retiredEpoch,portrait,"movie:13:/cover.jpg",now).pixels.valid());
    std::cout << "VIDEO_PRIVATE_ARTWORK_CACHE=PASS\n";

    // Cacheable identical requests share a load, including simultaneous OSD
    // worker calls; a no-store response never becomes a shared cache entry.
    using Cache=PrivateArtworkCache<Key,Pixels>;
    Cache concurrent(32);
    const auto epoch=concurrent.epoch();
    const std::string asset="movie:13:/cover.jpg";
    std::atomic<int> loads{0};
    std::promise<void> started,release;
    auto ready=release.get_future().share();
    auto loader=[&]{
        ++loads;started.set_value();ready.wait();
        return Cache::Entry{asset,{{1,2,3,4}},Cache::Clock::now()+std::chrono::seconds(30)};
    };
    auto first=std::async(std::launch::async,[&]{return concurrent.getOrLoad(epoch,key,asset,loader);});
    started.get_future().wait();
    auto second=std::async(std::launch::async,[&]{return concurrent.getOrLoad(epoch,key,asset,loader);});
    assert(second.wait_for(std::chrono::milliseconds(20))==std::future_status::timeout);
    release.set_value();
    assert(first.get().pixels.valid()&&second.get().pixels.valid()&&loads==1);

    auto transient=[&]{++loads;return Cache::Entry{asset,{{1}}, {}};};
    assert(concurrent.getOrLoad(epoch,portrait,asset,transient).pixels.valid());
    assert(concurrent.getOrLoad(epoch,portrait,asset,transient).pixels.valid());
    assert(loads==3&&!concurrent.getFor(epoch,portrait).pixels.valid());
    std::cout << "VIDEO_CACHE_SINGLE_FLIGHT=PASS\n";

    // A prior worker must never repopulate the cache after invalidation,
    // including when a new worker owns the exact same key.
    std::promise<void> oldStarted,oldRelease;
    auto oldReady=oldRelease.get_future().share();
    auto old=std::async(std::launch::async,[&]{
        return concurrent.getOrLoad(epoch,other,asset,[&]{
            oldStarted.set_value();oldReady.wait();
            return Cache::Entry{asset,{{9}},Cache::Clock::now()+std::chrono::seconds(30)};
        });
    });
    oldStarted.get_future().wait();
    auto waiter=std::async(std::launch::async,[&]{return concurrent.getOrLoad(epoch,other,asset,transient);});
    assert(waiter.wait_for(std::chrono::milliseconds(20))==std::future_status::timeout);
    concurrent.clear();
    assert(waiter.wait_for(std::chrono::seconds(2))==std::future_status::ready&&!waiter.get().pixels.valid());
    const auto newEpoch=concurrent.epoch();
    assert(newEpoch!=epoch);
    concurrent.putFor(epoch,other,{asset,{{9}},Cache::Clock::now()+std::chrono::seconds(30)});
    assert(!concurrent.get(other).pixels.valid());
    auto fresh=concurrent.getOrLoad(newEpoch,other,asset,[&]{
        return Cache::Entry{asset,{{7}},Cache::Clock::now()+std::chrono::seconds(30)};
    });
    assert(fresh.pixels.argb==std::vector<uint32_t>{7});
    oldRelease.set_value();
    assert(!old.get().pixels.valid());
    assert(concurrent.get(other).pixels.argb==std::vector<uint32_t>{7});
    concurrent.revoke(newEpoch);
    assert(!concurrent.get(other).pixels.valid());
    const auto deniedEpoch=concurrent.epoch();
    concurrent.revoke(deniedEpoch);
    assert(concurrent.epoch()==deniedEpoch);
    concurrent.authorized(deniedEpoch);
    concurrent.revoke(deniedEpoch);
    assert(concurrent.epoch()!=deniedEpoch);
    const auto finalEpoch=concurrent.epoch();
    try{
        concurrent.getOrLoad(finalEpoch,key,asset,[]()->Cache::Entry{throw std::runtime_error("fixture");});
        assert(false);
    }catch(const std::runtime_error &){}
    assert(concurrent.getOrLoad(finalEpoch,key,asset,transient).pixels.valid());
    std::cout << "VIDEO_CACHE_INVALIDATION=PASS\n";

    std::map<int,std::size_t> rasters{{1,8},{2,8},{3,8}};
    const auto weight=[](std::size_t value){return value;};
    const auto visible=[](int key){return key==1;};
    assert(MakeVideoRasterRoom(rasters,8,24,3,weight,visible));
    assert(rasters.count(1)&&!rasters.count(2)&&rasters.count(3));
    assert(!MakeVideoRasterRoom(rasters,25,24,3,weight,visible));
    assert(!MakeVideoRasterRoom(rasters,24,24,3,weight,visible)&&rasters.count(1));
    std::cout << "VIDEO_VIEW_RASTER_BUDGET=PASS\n";

    struct MetadataCase {
        const char *filename;
        const char *title;
        const char *language;
        int year;
    };

    const MetadataCase cases[] = {
        {
            "DE┃ District 9 - 2009.mp4",
            "District 9", "DE", 2009
        },
        {
            "DE┃ Hansel & Gretel_ Witch Hunters (2013).mp4",
            "Hansel & Gretel  Witch Hunters",
            "DE", 2013
        },
        {
            "DE┃ The Hunchback, Soul of Paris - 2026.mp4",
            "The Hunchback, Soul of Paris",
            "DE", 2026
        },
        {
            "DE┃ The Witches of Eastwick - 1987.mp4",
            "The Witches of Eastwick",
            "DE", 1987
        },
        {
            "DE┃ Wild at Heart - 1990.mp4",
            "Wild at Heart", "DE", 1990
        },
        {
            "FR┃ Titanic (1997).mp4",
            "Titanic", "FR", 1997
        },
        {
            "2001 A Space Odyssey.mp4",
            "2001 A Space Odyssey", "", 0
        },
        {
            "Film.MKV",
            "Film", "", 0
        }
    };

    for(const auto &item : cases) {
        const auto metadata =
            ParseVideoMetadata(item.filename);

        assert(metadata.title == item.title);
        assert(metadata.language == item.language);
        assert(metadata.year == item.year);

        std::cout << "METADATA=PASS "
                  << metadata.title << " | "
                  << metadata.year << " | "
                  << metadata.language << "\n";
    }

    std::cout << "METADATA_PARSER=PASS\n";



    const video_fs::path root = argv[1];

    video_fs::create_directories(root / "Filme");
    video_fs::create_directories(root / "Serien");

    std::ofstream(root / "Film.MKV").put('x');
    std::ofstream(root / "Dokument.txt").put('x');
    std::ofstream(root / ".hidden.mp4").put('x');
    std::ofstream(root / "Filme" / "Test.mp4").put('x');

    video_fs::create_directory_symlink(
        "/etc", root / "External");

    video_fs::create_symlink(
        "/etc/passwd", root / "External.mp4");

    VideoBrowser browser;

    assert(browser.Open(root));
    assert(browser.AtRoot());

    auto entries = browser.Entries();

    assert(entries.size() == 3);
    assert(entries[0].title == "Filme");
    assert(entries[1].title == "Serien");
    assert(entries[2].title == "Film.MKV");

    std::cout << "VIDEO_FILTER=PASS\n";
    std::cout << "SYMLINK_FILTER=PASS\n";
    std::cout << "DIRECTORY_SORT=PASS\n";

    std::string uri;

    assert(browser.PlaybackPath(entries[2], uri));
    assert(uri == (root / "Film.MKV").string());

    const auto original = entries[2].inventoryKey;
    assert(!original.empty() && browser.Entries()[2].inventoryKey == original);
    const auto file = entries[2].path;
    const auto renamed = root / "Film.mp4";
    video_fs::rename(file, renamed);
    auto moved = browser.Entries()[2];
    assert(moved.metadata.title == entries[2].metadata.title);
    assert(moved.inventoryKey != original);
    const VideoPlaybackReturnKey playback{original,7,9};
    assert(playback.matches(entries[2],7,9));
    assert(!playback.matches(entries[2],8,9));
    assert(!playback.matches(entries[2],7,10));
    assert(!playback.matches(moved,7,9));
    assert(!VideoPlaybackReturnKey{}.matches(entries[2],7,9));
    const std::set<std::string> dirty{original};
    assert(VideoGridNeedsPaint(entries[0],nullptr));
    assert(!VideoGridNeedsPaint(entries[0],&dirty));
    assert(VideoGridNeedsPaint(entries[2],&dirty));
    assert(!VideoGridNeedsPaint(moved,&dirty));
    std::cout << "VIDEO_GRID_PARTIAL_PAINT=PASS\n";
    video_fs::resize_file(renamed, video_fs::file_size(renamed) + 1);
    auto edited = browser.Entries()[2];
    assert(edited.inventoryKey != moved.inventoryKey);
    video_fs::copy_file(renamed, file);
    video_fs::last_write_time(file, video_fs::last_write_time(renamed));
    video_fs::rename(file, renamed);
    assert(browser.Entries()[2].inventoryKey != edited.inventoryKey);
    video_fs::rename(renamed, file);
    assert(!playback.matches(browser.Entries()[2],7,9));
    std::cout << "MP7_PLAYBACK_RETURN_IDENTITY=PASS\n";
    std::cout << "VIDEO_INVENTORY_IDENTITY=PASS\n";

    assert(browser.Enter(entries[0]));
    assert(!browser.AtRoot());

    auto films = browser.Entries();

    assert(films.size() == 1);
    assert(browser.PlaybackPath(films[0], uri));

    assert(browser.Back());
    assert(browser.AtRoot());
    assert(!browser.Back());

    std::cout << "DIRECTORY_NAVIGATION=PASS\n";
    std::cout << "PLAYBACK_PATH=PASS\n";
    std::cout << "ROOT_BOUNDARY=PASS\n";

    VideoEntry outside{"/etc", "External", true};

    assert(!browser.Enter(outside));

    VideoEntry linked{
        root / "External.mp4", "External", false
    };

    assert(!browser.PlaybackPath(linked, uri));

    std::cout << "EXTERNAL_PATH_REJECTED=PASS\n";

    assert(!browser.Open(root / "missing"));

    std::cout << "MISSING_SOURCE=PASS\n";
    std::cout << "VIDEO_BROWSER_TEST=PASS\n";
}
