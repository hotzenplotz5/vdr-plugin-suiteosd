#include "../mediaplayer-service-v1.h"
#include "../video_browser.h"
#include "../search_navigation.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <string>

static int mode=0;            // 0 none, 1 upstream, 2 legacy
static MediaplayerServiceV1 seen{};
bool cPluginManager::CallFirstService(const char *id,void *data)
{
    const std::string name=id;
    if(mode==1&&name=="Mediaplayer-Control-v1.0"){
        auto &s=*static_cast<MediaplayerServiceV1*>(data);
        seen=s; s.session=7; s.result=0; s.endReason=1; s.endPositionMs=123; return true;
    }
    if(mode==2&&name=="MediaPlayer-Control-v1.0"){
        static_cast<SuiteMediaPlayerV1*>(data)->session=3; return true;
    }
    return false;
}

int main()
{
    SuiteMediaPlayerV1 r; bool up=true;
    assert(!suiteosd::MediaPlayerCall(r,&up)&&!up);
    r.command=1;
    std::snprintf(r.uri.data(),r.uri.size(),"/v/a.mkv");
    std::snprintf(r.title.data(),r.title.size(),"Film");
    std::snprintf(r.returnPlugin.data(),r.returnPlugin.size(),"suiteosd");
    mode=2; auto old=r;
    assert(suiteosd::MediaPlayerCall(old,&up)&&!up&&old.session==3);
    mode=1;
    assert(suiteosd::MediaPlayerCall(r,&up)&&up&&r.session==7);
    assert(std::string(seen.source)=="/v/a.mkv"&&std::string(seen.label)=="Film");
    assert(std::string(seen.returnPlugin)=="suiteosd"&&seen.startPositionMs==0);
    r.value=-1; assert(suiteosd::MediaPlayerCall(r)&&seen.startPositionMs==-1);
    r.command=2; assert(suiteosd::MediaPlayerCall(r)&&seen.onlySession==7);
    MediaplayerServiceV1 native{};
    r.command=0;
    assert(suiteosd::MediaPlayerCall(r,&up,&native)&&up);
    assert(native.session==7&&native.endReason==1&&native.endPositionMs==123);
    mode=2;
    assert(suiteosd::MediaPlayerCall(r,&up,&native)&&!up);
    assert(native.session==0&&native.endReason==0);

    suiteosd::VideoPosition p;
    auto at=[&]{p.position=5000;p.duration=60000;};
    at(); p.finish(false,false,20000); assert(p.position==20000&&p.duration==60000);
    at(); p.finish(true,false,0);      assert(p.position==0);
    at(); p.finish(false,false,0);     assert(p.position==0);
    at(); p.finish(false,true,0);      assert(p.position==5000);
    at(); p.finish(false,false,90000); assert(p.position==60000);
    // Two native bookmarks, not just the last SuiteOSD playback return.
    struct Bookmark { int positionMs; std::string uri; int durationMs; };
    std::vector<Bookmark> bookmarks{{40000,"/v/a.mkv",60000},{32000,"/v/b.mkv",0}};
    MediaplayerBookmarksV1 wire{}; wire.size=sizeof(wire);
    assert(CopyMediaplayerBookmarks(&wire,bookmarks));
    suiteosd::VideoBookmarkSnapshot snapshot;
    snapshot.replace(true,wire);
    suiteosd::VideoEntry a{"/v/a.mkv","A",false,{},"key-a"};
    suiteosd::VideoEntry b{"/v/b.mkv","B",false,{},"key-b"};
    assert(snapshot.position(a).label()=="0:40 / 1:00");
    assert(snapshot.position(b).label()=="Fortsetzen bei 0:32");
    assert(snapshot.needsDurations());
    auto legacy=wire;
    legacy.entries[1].durationMs=120000;
    legacy.entries[1].positionMs=32001; // stale response may not attach a duration
    assert(!snapshot.mergeDurations(legacy));
    legacy.entries[1].positionMs=32000;
    assert(snapshot.mergeDurations(legacy));
    assert(!snapshot.needsDurations());
    assert(snapshot.position(b).label()=="0:32 / 2:00");
    assert(snapshot.position(a).duration==60000);
    assert(!snapshot.mergeDurations(legacy));
    std::cout<<"MP7_BOOKMARK_DURATION=PASS\n";
    const auto resume=suiteosd::VideoPlaybackActionsFor(false,true);
    assert(std::string(resume.primary)=="OK: Fortsetzen"&&resume.restart&&resume.info);
    const auto folder=suiteosd::VideoPlaybackActionsFor(true,true);
    assert(std::string(folder.primary)=="OK: Öffnen"&&!folder.restart&&!folder.info);
    using VL=suiteosd::VideoCardLayout;
    static_assert(VL::posterWidth*3==VL::posterHeight*2);
    static_assert(VL::x(5)+VL::width<1600);
    static_assert(VL::x(0)+VL::width<VL::x(1));
    static_assert(VL::posterHeight<VL::titleY&&VL::titleY<VL::timeY&&VL::timeY<VL::progressY);
    std::cout<<"MP7_VIDEO_CARD_LAYOUT=PASS\n";
    // Core SSE revision changes and artwork replaces the selection model.
    suiteosd::VideoPlaybackReturnKey key{"key-a",5,8};
    assert(!key.matches(a,5,9)&&key.matchesLocal(a,5));
    assert(!key.matchesLocal(a,6));
    a.metadata.title="New compact metadata";
    std::set<std::string> changed{"key-a"};
    assert(suiteosd::VideoGridNeedsPaint(a,&changed));
    assert(snapshot.position(a).position==40000);
    a.directory=true; assert(snapshot.position(a).position==0); a.directory=false;
    // Confirmed native deletion/EOF removes only the removed bookmark.
    bookmarks.erase(bookmarks.begin());
    assert(CopyMediaplayerBookmarks(&wire,bookmarks));
    snapshot.replace(true,wire);
    assert(snapshot.position(a).position==0&&snapshot.position(b).position==32000);
    const auto start=suiteosd::VideoPlaybackActionsFor(false,false);
    assert(std::string(start.primary)=="OK: Abspielen"&&!start.restart&&start.info);
    wire.count=6; snapshot.replace(true,wire); assert(!snapshot.available());
    snapshot.replace(false,wire); assert(!snapshot.available());
    // Stable video view across normal Recording SSE hello/update/reconnect.
    suiteosd::VideoMetadataScope scope;
    assert(scope.update(5,11));
    assert(!scope.update(5,11)); // recording revision may have changed
    assert(scope.update(5,12));  // explicit artwork revocation / epoch change
    assert(scope.update(6,12));  // profile changed
    using namespace std::chrono;
    using Work=suiteosd::VideoMetadataWork;
    using suiteosd::NextVideoMetadataWork;
    // At 30, 60 and 90 seconds a resolved cover requires no work.
    for(int age:{30,60,90}){
        assert(NextVideoMetadataWork(true,true,true,true,false,true,
            seconds(age),seconds(age))==Work::None);
        // Missing cover retries only the raster, not the movie match.
        assert(NextVideoMetadataWork(true,true,true,false,false,true,
            seconds(age),seconds(30))==Work::Poster);
        assert(NextVideoMetadataWork(true,true,true,false,false,false,
            seconds(age),seconds(30))==Work::None);
    }
    assert(NextVideoMetadataWork(true,true,true,false,true,true,seconds(1),seconds(1))==Work::Poster);
    assert(NextVideoMetadataWork(true,true,true,false,false,true,seconds(60),seconds(29))==Work::None);
    assert(NextVideoMetadataWork(true,true,true,true,false,true,minutes(30),minutes(30))==Work::Resolve);
    assert(NextVideoMetadataWork(true,true,true,true,false,true,minutes(31),seconds(1))==Work::None);
    assert(NextVideoMetadataWork(true,false,false,false,false,true,minutes(5),minutes(5))==Work::Resolve);
    assert(NextVideoMetadataWork(false,false,false,false,false,true,seconds(30),seconds(30))==Work::Resolve);
    assert(NextVideoMetadataWork(false,false,false,false,false,true,seconds(29),seconds(29))==Work::None);
    assert(suiteosd::ReuseVideoViewMatch("scope","scope","matched",seconds(90)));
    assert(!suiteosd::ReuseVideoViewMatch("scope","other","matched",seconds(90)));
    assert(!suiteosd::ReuseVideoViewMatch("scope","scope","matched",minutes(30)));
    std::cout<<"VIDEO_COVER_REFRESH=PASS\n";
    std::cout<<"MP7_BOOKMARK_REFRESH=PASS\n";
    namespace fs=std::filesystem;
    char pattern[]="/tmp/suiteosd-mp8-XXXXXX";
    const auto root=fs::path(mkdtemp(pattern));
    struct Cleanup{fs::path path;~Cleanup(){fs::remove_all(path);}} cleanup{root};
    fs::create_directory(root/"nested");
    fs::create_directory(root/".hidden");
    const auto first=root/"first.mkv", second=root/"nested"/"second.mp4";
    for(const auto &path:{first,second,root/".hidden"/"secret.mkv",root/"ignore.txt"}){
        std::ofstream file(path);file<<"test";
    }
    fs::last_write_time(first,fs::file_time_type::clock::now()-hours(1));
    fs::last_write_time(second,fs::file_time_type::clock::now());
    fs::create_symlink(second,root/"alias.mp4");
    bookmarks={{32000,second.string(),120000},{1000,(root/"alias.mp4").string(),2000},
        {0,first.string(),1000},{2000,(root/".hidden"/"secret.mkv").string(),4000},
        {4000,(root/"missing.mp4").string(),10000}};
    wire={};wire.size=sizeof(wire);assert(CopyMediaplayerBookmarks(&wire,bookmarks));snapshot.replace(true,wire);
    auto home=suiteosd::ReadVideoHome(root,snapshot);
    assert(home.available&&!home.truncated&&home.resume.size()==1&&home.resume[0].path==second);
    assert(home.newest.size()==2&&home.newest[0].path==second&&home.newest[1].path==first);
    assert(snapshot.position(home.resume[0]).duration==120000);
    suiteosd::VideoBrowser browser;assert(browser.Open(root)&&browser.SelectVideoParent(home.resume[0]));
    std::string uri;assert(browser.PlaybackPath(home.resume[0],uri)&&uri==second.string());
    std::ofstream(second,std::ios::app)<<"changed";
    assert(!browser.PlaybackPath(home.resume[0],uri));
    assert(suiteosd::ReadVideoHome(root,snapshot,0).truncated);
    assert(suiteosd::ReadVideoHome(root,snapshot,4096,1).newest.size()==1);
    snapshot.replace(false,wire);
    assert(suiteosd::ReadVideoHome(root,snapshot).resume.empty());
    std::cout<<"MP8_HOME_LOCAL_PROJECTION=PASS\n";
    // MP9: explicit local genre/collection facts, no guessed metadata.
    auto filmA=home.newest[1],filmB=home.newest[0];
    filmA.metadata.title="Zulu";filmA.metadata.language="DE";filmA.metadata.year=1994;
    filmB.metadata.title="alpha";filmB.metadata.language="EN";filmB.metadata.year=2020;
    suiteosd::ParseVideoNfo(R"(<?xml version="1.0"?><movie><!-- <genre>Fake</genre> -->
        <genre>Action</genre><genre>Actionfilm</genre><genre>Science Fiction</genre>
        <set><name>Test &amp; Mehr</name><overview>text</overview></set></movie>)",filmA);
    suiteosd::ParseVideoNfo(R"(<movie><genre>Drama</genre><set>Andere Reihe</set></movie>)",filmB);
    assert(filmA.genres.size()==2&&filmA.genres[0]=="Action"&&filmA.genres[1]=="Science-Fiction");
    assert(filmA.collection=="Test & Mehr"&&filmB.collection=="Andere Reihe");
    suiteosd::VideoEntry nestedFolder{root/"nested","nested",true};
    const std::vector<suiteosd::VideoEntry> inventory{filmA,nestedFolder,filmB};
    const std::set<std::string> resumed{filmA.inventoryKey};
    suiteosd::VideoLibraryQuery query;
    auto projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected.size()==3&&projected[0].directory&&projected[1].inventoryKey==filmB.inventoryKey);
    const auto selected=suiteosd::VideoSelectionKey(projected[1]);
    query.sort=suiteosd::VideoSort::TitleDescending;
    projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected[1].inventoryKey==filmA.inventoryKey&&suiteosd::FindVideoSelection(projected,selected,0)==2);
    query.sort=suiteosd::VideoSort::Newest;
    projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected[1].inventoryKey==filmB.inventoryKey);
    query.sort=suiteosd::VideoSort::Year;
    projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected[1].inventoryKey==filmB.inventoryKey);
    query.genre="Action";query.collection="Test & Mehr";query.language="DE";query.year=1994;
    query.watch=suiteosd::VideoWatch::Resume;
    projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected.size()==2&&projected[1].inventoryKey==filmA.inventoryKey);
    query.watch=suiteosd::VideoWatch::NoBookmark;
    projected=suiteosd::ProjectVideoLibrary(inventory,query,resumed);
    assert(projected.size()==1&&projected[0].directory);
    const auto facets=suiteosd::VideoFacets(inventory);
    assert(facets.genres.size()==3&&facets.collections.size()==2&&facets.languages.size()==2&&facets.years[0]==2020);
    auto nfo=first;nfo.replace_extension(".nfo");
    {std::ofstream file(nfo);file<<"<movie><genre>Western</genre></movie>";}
    auto local=filmA;suiteosd::ReadVideoNfo(local);
    assert(local.genres==std::vector<std::string>{"Western"}&&local.collection.empty());
    fs::remove(nfo);fs::create_symlink(second,nfo);
    local.genres.clear();suiteosd::ReadVideoNfo(local);assert(local.genres.empty());
    suiteosd::ParseVideoNfo("<!DOCTYPE movie [<!ENTITY x SYSTEM 'file:///etc/passwd'>]><movie><genre>&x;</genre></movie>",local);
    assert(local.genres.empty());
    suiteosd::ParseVideoNfo("<episodedetails><genre>Drama</genre></episodedetails>",local);
    assert(local.genres.empty());
    std::vector<suiteosd::VideoEntry> large;
    for(int i=0;i<10000;++i){
        auto entry=filmA;entry.inventoryKey=std::to_string(i);entry.path=root/(std::to_string(i)+".mkv");
        entry.metadata.year=i%2?1994:2000;large.push_back(std::move(entry));
    }
    query={};query.year=1994;
    projected=suiteosd::ProjectVideoLibrary(large,query,{});
    assert(projected.size()==5000&&suiteosd::FindVideoSelection(projected,"9999",0)>=0);
    assert(projected[suiteosd::FindVideoSelection(projected,"9999",0)].inventoryKey=="9999");
    // MP.9b: recursive inventory, identity-fenced playback, provider facets
    // and independent NFO preference. Hidden and symlink entries stay excluded.
    assert(browser.Open(root));
    auto all=browser.SubtreeEntries();
    assert(all.size()==2);
    auto nested=std::find_if(all.begin(),all.end(),[&](const auto& e){return e.path==second;});
    assert(nested!=all.end());
    suiteosd::ApplyVideoOnlineFacets(*nested,{{"Action","Drama"},"Test Collection"});
    query={};query.genre="Action";query.collection="Test Collection";query.allFolders=true;
    projected=suiteosd::ProjectVideoLibrary(all,query,{});
    assert(projected.size()==1&&projected[0].path==second);
    assert(!browser.PlaybackPath(projected[0],uri));
    assert(browser.SelectVideoParent(projected[0])&&browser.PlaybackPath(projected[0],uri));
    nested->genres={"Western"};nested->collection="NFO Collection";
    assert(suiteosd::VideoGenres(*nested)==std::vector<std::string>{"Western"});
    assert(suiteosd::VideoCollection(*nested)=="NFO Collection");
    assert(suiteosd::ProjectVideoLibrary(all,query,{}).empty());
    suiteosd::VideoFacetMemory memory;
    assert(memory.scope(1,2,root.string()));
    const auto now=std::chrono::steady_clock::now();
    memory.put(nested->inventoryKey,{{"Action"},"Test Collection"},now);
    assert(!memory.scope(1,2,root.string()));
    assert(memory.get(nested->inventoryKey,now+minutes(29)));
    assert(!memory.get(nested->inventoryKey,now+minutes(30)));
    assert(memory.scope(2,2,root.string()));
    assert(!memory.get(nested->inventoryKey,now));

    // MP.10: separate real file identities from synthetic series/season
    // selections, numeric episode ordering and explicit NFO precedence.
    const auto seriesRoot=root/"series";
    fs::create_directories(seriesRoot/"Season 1");
    fs::create_directories(seriesRoot/"Season 2");
    const auto ep1=seriesRoot/"Season 1"/"Example.S01E02.Second.mkv";
    const auto ep2=seriesRoot/"Season 1"/"Example.S01E10.Tenth.mkv";
    const auto ep3=seriesRoot/"Season 2"/"opaque.mkv";
    const auto ep4=seriesRoot/"Season 2"/"Example.S02E03.Third.mkv";
    const auto movie=seriesRoot/"Film 2020.mkv";
    const auto otherRoot=root/"different";
    fs::create_directories(otherRoot/"Season 1");
    const auto other=otherRoot/"Season 1"/"Example.S01E02.Second.mkv";
    for(const auto& file:{ep1,ep2,ep3,ep4,movie,other})std::ofstream(file)<<"test";
    auto epNfo=ep3;epNfo.replace_extension(".nfo");
    std::ofstream(epNfo)<<"<episodedetails><showtitle>Example</showtitle><title>First</title><season>2</season><episode>1</episode></episodedetails>";
    assert(browser.Open(root));
    auto seriesInventory=browser.SubtreeEntries();
    for(auto& e:seriesInventory)suiteosd::ReadVideoNfo(e);
    const auto locate=[&](const fs::path& path)->const suiteosd::VideoEntry&{
        const auto it=std::find_if(seriesInventory.begin(),seriesInventory.end(),[&](const auto& e){return e.path==path;});
        assert(it!=seriesInventory.end());return *it;
    };
    assert(!locate(movie).episode.known);
    assert(locate(ep1).episode.groupable()&&locate(ep1).episode.number==2);
    assert(locate(ep3).episode.groupable()&&locate(ep3).episode.title=="First");
    assert(locate(ep1).episode.seriesKey==locate(ep3).episode.seriesKey);
    assert(locate(ep1).episode.seriesKey!=locate(other).episode.seriesKey);
    assert(suiteosd::VideoDisplayTitle(locate(ep3),true)=="S02E01 · First");
    assert(!suiteosd::ParseVideoEpisodeName(movie,"Film 2020").known);
    auto range=suiteosd::ParseVideoEpisodeName(ep1,"Example S01E02E03");
    assert(range.known&&!range.groupable());
    auto unknown=locate(movie);
    suiteosd::ParseVideoNfo("<episodedetails><title>Unknown</title></episodedetails>",unknown);
    assert(unknown.episode.known&&!unknown.episode.groupable()&&unknown.genres.empty());
    query={};query.seriesView=true;query.allFolders=true;
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(projected.size()==2);
    const auto group=std::find_if(projected.begin(),projected.end(),[&](const auto& e){return e.episode.seriesKey==locate(ep1).episode.seriesKey;});
    assert(group!=projected.end()&&group->directory&&group->episodeCount==4&&group->path.empty());
    const auto evidence=suiteosd::VideoMetadataIdentity(*group);
    auto replacement=*group;replacement.seriesEvidenceKey+="replacement";
    assert(suiteosd::VideoSelectionKey(replacement)==suiteosd::VideoSelectionKey(*group));
    assert(suiteosd::VideoMetadataIdentity(replacement)!=evidence);
    const std::set<std::string> changedSeries{evidence};
    assert(suiteosd::VideoGridNeedsPaint(*group,&changedSeries)&&!suiteosd::VideoGridNeedsPaint(replacement,&changedSeries));
    auto lookupEntry=locate(ep1);
    lookupEntry.episode.seriesTitle="Example (2021)";
    lookupEntry.metadata.year=2024;
    const auto lookup=suiteosd::VideoSeriesLookupFor(lookupEntry);
    assert(lookup.valid()&&lookup.title=="Example"&&lookup.year==2021&&lookup.season==1&&lookup.episode==2);
    assert(suiteosd::VideoSeriesLookupFor(locate(ep1)).year==0);
    lookupEntry.episode.season=0;
    assert(!suiteosd::VideoSeriesLookupFor(lookupEntry).valid());
    std::cout<<"MP10_SERIES_LOOKUP_IDENTITY=PASS\n";
    std::ofstream(seriesRoot/"poster.jpg")<<"series-poster";
    std::ofstream(seriesRoot/"season01-poster.jpg")<<"season-poster";
    std::ofstream(ep1.parent_path()/(ep1.stem().string()+"-thumb.jpg"))<<"episode-thumb";
    assert(suiteosd::ReadVideoSeriesArtwork(*group)=="series-poster");
    assert(suiteosd::ReadVideoSeriesArtwork(locate(ep1))=="episode-thumb");
    assert(suiteosd::ReadVideoSeriesArtwork(locate(ep2))=="series-poster");
    assert(suiteosd::ReadVideoSeriesArtwork(locate(other)).empty());
    fs::create_symlink(seriesRoot/"poster.jpg",otherRoot/"poster.jpg");
    assert(suiteosd::ReadVideoSeriesArtwork(locate(other)).empty());
    const auto groupKey=suiteosd::VideoSelectionKey(*group);
    assert(!browser.PlaybackPath(*group,uri));
    assert(suiteosd::OpenVideoSeriesGroup(query,*group));
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(projected.size()==2&&projected[0].episode.season==1&&projected[1].episode.season==2);
    assert(suiteosd::ReadVideoSeriesArtwork(projected[0])=="season-poster");
    const auto seasonKey=suiteosd::VideoSelectionKey(projected[0]);
    assert(suiteosd::OpenVideoSeriesGroup(query,projected[0]));
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(projected.size()==2&&projected[0].path==ep1&&projected[1].path==ep2);
    query.sort=suiteosd::VideoSort::TitleDescending;
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(projected[0].path==ep1);
    const auto exactEpisode=projected[0];
    assert(browser.SelectVideoParent(exactEpisode)&&browser.PlaybackPath(exactEpisode,uri)&&uri==ep1.string());
    query.watch=suiteosd::VideoWatch::Resume;
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{exactEpisode.inventoryKey});
    assert(projected.size()==1&&projected[0].inventoryKey==exactEpisode.inventoryKey);
    query.watch=suiteosd::VideoWatch::All;
    assert(suiteosd::BackVideoSeriesGroup(query)==seasonKey);
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(suiteosd::VideoSelectionKey(projected[suiteosd::FindVideoSelection(projected,seasonKey,0)])==seasonKey);
    assert(suiteosd::BackVideoSeriesGroup(query)==groupKey);
    assert(suiteosd::BackVideoSeriesGroup(query).empty()&&!query.seriesView);
    projected=suiteosd::ProjectVideoLibrary(seriesInventory,query,{});
    assert(std::any_of(projected.begin(),projected.end(),[&](const auto& e){return e.path==movie;}));
    std::cout<<"MP10_LOCAL_SERIES_HIERARCHY=PASS\n";
    // MP.11: query-scoped real file results, including local NFO-only identities.
    auto movieNfo=movie;movieNfo.replace_extension(".nfo");
    std::ofstream(movieNfo)<<"<movie><title>Ärger im Paradies</title><originaltitle>Trouble in Paradise</originaltitle></movie>";
    auto found=suiteosd::ReadVideoSearch(root,"ÄRGER 2020");
    assert(found.available&&!found.cancelled&&found.matches.size()==1&&found.matches[0].path==movie);
    assert(suiteosd::VideoSearchTitle(found.matches[0])=="Ärger im Paradies");
    assert(suiteosd::ReadVideoSearch(root,"trouble paradise").matches.size()==1);
    assert(suiteosd::ReadVideoSearch(root,"ärger unknown").matches.empty());
    std::ofstream(root/".Example.S01E01.mkv")<<"hidden";
    fs::create_symlink(ep1,root/"Example.S01E01.mkv");
    const auto episodes=suiteosd::ReadVideoSearch(root,"example");
    assert(episodes.available&&episodes.matches.size()==5);
    assert(episodes.restoreIndex(locate(ep1).inventoryKey)>=0);
    assert(episodes.restoreIndex(locate(ep1).inventoryKey)!=episodes.restoreIndex(locate(other).inventoryKey));
    assert(episodes.restoreIndex(locate(ep1).inventoryKey)<episodes.restoreIndex(locate(ep2).inventoryKey));
    const auto firstEpisode=suiteosd::ReadVideoSearch(root,"EXAMPLE S02E01 first");
    assert(firstEpisode.matches.size()==1&&firstEpisode.matches[0].path==ep3);
    assert(browser.Open(root)&&browser.SelectVideoParent(firstEpisode.matches[0]));
    assert(browser.PlaybackPath(firstEpisode.matches[0],uri)&&uri==ep3.string());
    assert(suiteosd::ReadVideoSearch(root/"missing","").available);
    assert(!suiteosd::ReadVideoSearch(root/"missing","example").available);
    int visits=0;
    const auto cancelled=suiteosd::ReadVideoSearch(root,"example",[&]{return ++visits>2;});
    assert(cancelled.cancelled&&cancelled.matches.empty());
    fs::remove(ep3);std::ofstream(ep3)<<"replacement file with different size";
    assert(!browser.SelectVideoParent(firstEpisode.matches[0]));
    assert(suiteosd::ReadVideoSearch(root,"example").restoreIndex(firstEpisode.matches[0].inventoryKey)==-1);
    suiteosd::SearchNavigation nav;
    nav.Open();nav.query="example";nav.page=suiteosd::SearchPage::Results;
    nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::Epg);
    nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::People);
    nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::Videos);
    nav.NextPage();assert(nav.offset==20);
    nav.Move(7,20);assert(nav.First()==6);
    nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::Recordings&&nav.offset==0&&nav.selected==0&&nav.query=="example");
    nav.Open("Person");nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::Epg);
    assert(!nav.SelectPersonTab(suiteosd::SearchTab::Videos));
    nav.CycleTab();assert(nav.tab==suiteosd::SearchTab::Recordings);
    std::cout<<"MP11_LOCAL_GLOBAL_SEARCH=PASS\n";
    // MP.12a: native playlist invocation, no provider film lookup or fake
    // aggregate progress. Only the exact real playlist file is passed.
    const auto list=root/"My S01E01 2026.M3U";
    const auto hls=seriesRoot/"stream.m3u8";
    std::ofstream(list)<<"#EXTM3U\n#EXTINF:42,Example\nhttps://example.invalid/vod/token/movie.mp4\n";
    std::ofstream(hls)<<"#EXTM3U\n#EXT-X-VERSION:3\n";
    fs::create_symlink(list,root/"linked.m3u");
    std::ofstream(root/".hidden.m3u")<<"#EXTM3U";
    assert(browser.Open(root));
    suiteosd::VideoEntry listEntry;
    assert(browser.InspectVideo(list,listEntry)&&suiteosd::VideoPlaylistEntry(listEntry));
    assert(!suiteosd::VideoMetadataEligible(listEntry)&&!listEntry.episode.known&&listEntry.metadata.year==0);
    assert(suiteosd::VideoDisplayTitle(listEntry)=="My S01E01 2026");
    assert(!suiteosd::IsVideoFile(list)&&suiteosd::IsVideoPlayableFile(list));
    assert(!browser.InspectVideo(root/"linked.m3u",listEntry));
    assert(!browser.InspectVideo(root/".hidden.m3u",listEntry));
    const auto matches=suiteosd::ReadVideoSearch(root,"my s01e01");
    assert(matches.matches.size()==1&&suiteosd::VideoPlaylistEntry(matches.matches[0]));
    assert(browser.SelectVideoParent(matches.matches[0])&&browser.PlaybackPath(matches.matches[0],uri)&&uri==list.string());
    auto playlistActions=suiteosd::VideoPlaybackActionsFor(false,false,true);
    assert(playlistActions.restart&&!playlistActions.info);
    const auto playlistInventory=browser.SubtreeEntries();
    assert(std::count_if(playlistInventory.begin(),playlistInventory.end(),suiteosd::VideoPlaylistEntry)==2);
    suiteosd::VideoLibraryQuery seriesOnly;seriesOnly.seriesView=true;
    const auto onlySeries=suiteosd::ProjectVideoLibrary(playlistInventory,seriesOnly,{});
    assert(std::none_of(onlySeries.begin(),onlySeries.end(),suiteosd::VideoPlaylistEntry));
    const auto playlistHome=suiteosd::ReadVideoHome(root,{});
    assert(std::none_of(playlistHome.newest.begin(),playlistHome.newest.end(),suiteosd::VideoPlaylistEntry));
    std::ofstream(list,std::ios::app)<<"new entry";
    assert(!browser.SelectVideoParent(matches.matches[0]));
    std::cout<<"MP12_NATIVE_PLAYLIST=PASS\n";
    std::cout<<"MP9_SUBTREE_PROVIDER_FACETS=PASS\n";
    std::cout<<"MP9_LOCAL_FILTER_SORT_COLLECTION=PASS\n";
    std::cout<<"MP7_UPSTREAM_API=PASS\n";
}
