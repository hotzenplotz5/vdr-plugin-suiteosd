#ifndef SUITEOSD_VIDEO_BROWSER_H
#define SUITEOSD_VIDEO_BROWSER_H

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <tuple>
#include <regex>
#include <string>
#include <string_view>
#include <set>
#include <vector>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <map>
#include "mediaplayer-bookmarks-v1.h"
#include "vendor/vdr-suite/CanonicalGenreRegistry.h"

namespace suiteosd {

namespace video_fs = std::filesystem;


inline const char *VideoArtworkTrace(std::string_view variant, bool hit)
{
    if(variant=="poster")return hit?"video_poster_hit":"video_poster_miss";
    if(variant=="portrait")return hit?"video_portrait_hit":"video_portrait_miss";
    if(variant=="backdrop")return hit?"video_backdrop_hit":"video_backdrop_miss";
    return "video_variant_unknown";
}

struct VideoMetadata {
    std::string title;
    std::string language;
    int year = 0;
};

inline VideoMetadata ParseVideoMetadata(
    const video_fs::path &path)
{
    VideoMetadata result;
    result.title = path.stem().string();

    auto trim = [](std::string &value) {
        const auto first =
            value.find_first_not_of(" \t\r\n");

        if(first == std::string::npos) {
            value.clear();
            return;
        }

        const auto last =
            value.find_last_not_of(" \t\r\n");

        value = value.substr(first, last-first+1);
    };

    trim(result.title);

    static const std::regex languagePattern(
        R"(^([A-Z]{2,3})[ \t]*┃[ \t]*)"
    );

    static const std::regex yearPattern(
        R"([ \t]+(?:\(([12][0-9]{3})\)|-[ \t]*([12][0-9]{3}))$)"
    );

    std::smatch match;

    if(std::regex_search(
            result.title, match, languagePattern)) {
        result.language = match[1].str();
        result.title.erase(0, match.length());
    }

    if(std::regex_search(
            result.title, match, yearPattern)) {

        const auto yearText = match[1].matched
            ? match[1].str()
            : match[2].str();

        const int year = std::stoi(yearText);

        if(year >= 1888 && year <= 2100) {
            result.year = year;
            result.title.erase(match.position());
        }
    }

    std::replace(
        result.title.begin(),
        result.title.end(),
        '_', ' '
    );

    trim(result.title);

    if(result.title.empty())
        result.title = path.stem().string();

    return result;
}

// List rows show titles only. A detail view needs just its selected poster.
inline bool VideoPosterNeeded(bool grid, bool details, bool selected)
{
    return grid || (details && selected);
}

inline bool ReuseVideoViewMatch(const std::string &priorScope,
    const std::string &currentScope, const std::string &status,
    std::chrono::steady_clock::duration age)
{
    return !priorScope.empty() && priorScope == currentScope &&
           status == "matched" && age >= std::chrono::seconds(0) &&
           age < std::chrono::minutes(30);
}

// The local file candidate view is not a recording-SSE projection.
// Recording revisions (including the reconnect hello) are intentionally absent.
struct VideoMetadataScope {
    unsigned long profile=0;
    std::uint64_t artworkEpoch=0;
    bool update(unsigned long nextProfile,std::uint64_t nextEpoch){
        if(profile==nextProfile && artworkEpoch==nextEpoch)return false;
        profile=nextProfile;artworkEpoch=nextEpoch;
        return true;
    }
};

enum class VideoMetadataWork { None, Resolve, Poster };

// A missing raster has a short retry interval, not a short metadata lifetime.
// Retained results are scoped to this open view; actual resolver reuse still
// requires ReuseVideoViewMatch (credential equality and a fresh match).
inline VideoMetadataWork NextVideoMetadataWork(bool ok,bool matched,bool hasReference,
    bool hasPoster,bool deferred,bool wantPoster,
    std::chrono::steady_clock::duration matchAge,
    std::chrono::steady_clock::duration attemptAge){
    using namespace std::chrono;
    if(!ok)return attemptAge>=seconds(30)?VideoMetadataWork::Resolve:VideoMetadataWork::None;
    if(matchAge>=(matched?minutes(30):minutes(5)))
        return attemptAge>=seconds(30)?VideoMetadataWork::Resolve:VideoMetadataWork::None;
    if(matched&&hasReference&&!hasPoster&&wantPoster&&(deferred||attemptAge>=seconds(30)))
        return VideoMetadataWork::Poster;
    return VideoMetadataWork::None;
}

// A series key is a presentation identity, never a playback URI. Keep
// identical titles in distinct library roots separate (e.g. remakes).
struct VideoEpisode {
    bool known=false;
    std::string seriesTitle, title, seriesKey;
    int season=-1, number=-1;
    bool groupable()const{return known&&!seriesKey.empty()&&season>=0&&number>=0;}
};
enum class VideoSeriesGroup { None, Series, Season };

inline int VideoEpisodeNumber(std::string_view text,int max){
    if(text.empty()||text.size()>4)return -1;
    int value=0;
    for(char c:text){if(c<'0'||c>'9')return -1;value=value*10+c-'0';}
    return value<=max?value:-1;
}
inline std::string VideoSeriesKey(const video_fs::path& path,const std::string& title,int season){
    if(title.empty()||season<0)return {};
    auto folder=path.parent_path();
    const auto name=folder.filename().string();
    static const std::regex seasonFolder(R"(^(?:season|staffel|s)[ _.-]*([0-9]{1,3})$)",std::regex::icase);
    std::smatch m;
    if(std::regex_match(name,m,seasonFolder)&&VideoEpisodeNumber(m[1].str(),999)==season)
        folder=folder.parent_path();
    return folder.native()+std::string(1,'\0')+title;
}
inline VideoEpisode ParseVideoEpisodeName(const video_fs::path& path,const std::string& title){
    VideoEpisode result;
    // Only explicit SxxEyy markers, never infer an episode from a movie title
    // containing a year or a bare number. Multi-episode files are not grouped
    // as a single episode.
    static const std::regex marker(R"((^|[ ._-])[sS]([0-9]{1,3})[eE]([0-9]{1,4})(?=$|[ ._-]|[eE][0-9]))");
    std::smatch m;
    if(!std::regex_search(title,m,marker))return result;
    result.known=true;
    const auto trim=[](std::string v){
        const auto first=v.find_first_not_of(" ._-");
        return first==std::string::npos?std::string{}:v.substr(first,v.find_last_not_of(" ._-")-first+1);
    };
    result.seriesTitle=trim(title.substr(0,m.position()));
    std::replace(result.seriesTitle.begin(),result.seriesTitle.end(),'.',' ');
    result.season=VideoEpisodeNumber(m[2].str(),999);
    result.number=VideoEpisodeNumber(m[3].str(),9999);
    auto tail=title.substr(m.position()+m.length());
    const auto tailLabel=trim(tail);
    if(!tailLabel.empty()&&(tailLabel.front()=='e'||tailLabel.front()=='E')&&tailLabel.size()>1&&std::isdigit(static_cast<unsigned char>(tailLabel[1]))){
        result.number=-1;return result;
    }
    result.title=trim(std::move(tail));
    result.seriesKey=VideoSeriesKey(path,result.seriesTitle,result.season);
    return result;
}
inline std::string VideoEpisodeLabel(const VideoEpisode& episode){
    if(!episode.groupable())return {};
    const auto padded=[](int n){return (n<10?"0":"")+std::to_string(n);};
    return "S"+padded(episode.season)+"E"+padded(episode.number);
}
struct VideoEntry {
    video_fs::path path;
    std::string title;
    bool directory;
    VideoMetadata metadata{};
    // Worker snapshot only. Never used to authorize playback or Core access.
    std::string inventoryKey{};
    std::int64_t modified=0;
    std::vector<std::string> genres{};
    std::string collection{};
    // Explicit NFO has precedence per field; provider facts are separate.
    std::vector<std::string> onlineGenres{};
    std::string onlineCollection{};
    VideoEpisode episode{};
    VideoSeriesGroup seriesGroup=VideoSeriesGroup::None;
    std::size_t episodeCount=0;
    video_fs::path artworkFolder{};
    std::string seriesEvidenceKey{};
    std::string nfoTitle{},nfoOriginalTitle{};
};
// Group identity for navigation stays stable; online metadata follows the
// exact representative episode (including replacement-file identity).
inline std::string VideoMetadataIdentity(const VideoEntry& entry){
    return entry.seriesGroup==VideoSeriesGroup::None?entry.inventoryKey:
        entry.inventoryKey+std::string(1,'\0')+entry.seriesEvidenceKey;
}
struct VideoSeriesLookup {
    std::string title,episodeTitle;
    int year=0,season=0,episode=0;
    bool valid()const{return title.size()>=2&&title.size()<=160&&season>0&&episode>0;}
    bool operator==(const VideoSeriesLookup& other)const{
        return title==other.title&&episodeTitle==other.episodeTitle&&year==other.year&&season==other.season&&episode==other.episode;
    }
};
inline VideoSeriesLookup VideoSeriesLookupFor(const VideoEntry& entry){
    if(!entry.episode.groupable())return {};
    VideoSeriesLookup result{entry.episode.seriesTitle,entry.episode.title,0,
        entry.episode.season,entry.episode.number};
    // Only an explicit year in the series title is a series-start year.
    // The video's own trailing release year can be the episode's air year.
    static const std::regex yearSuffix(R"([ ]+\(([12][0-9]{3})\)$)");
    std::smatch m;
    if(std::regex_search(result.title,m,yearSuffix)){
        const int year=VideoEpisodeNumber(m[1].str(),2100);
        if(year>=1888){result.year=year;result.title.erase(m.position());}
    }
    if(result.episodeTitle.size()>512)result.episodeTitle.clear();
    return result;
}
inline bool IsVideoPlaylist(const video_fs::path &path){
    auto ext=path.extension().string();
    for(char &c:ext)c=char(std::tolower(static_cast<unsigned char>(c)));
    return ext==".m3u"||ext==".m3u8";
}
inline bool VideoPlaylistEntry(const VideoEntry &entry){
    return !entry.directory&&IsVideoPlaylist(entry.path);
}
inline bool VideoMetadataEligible(const VideoEntry& entry){
    return (!entry.directory&&!VideoPlaylistEntry(entry))||entry.seriesGroup!=VideoSeriesGroup::None;
}
// Existing local artwork only, with the same bounded/no-symlink read policy
// as sidecar NFOs. No external URL, image generation or recursive search.
inline std::string ReadVideoSeriesArtwork(const VideoEntry& entry){
    if(!entry.episode.groupable())return {};
    const auto separator=entry.episode.seriesKey.find(char(0));
    if(separator==std::string::npos)return {};
    const video_fs::path seriesFolder=entry.episode.seriesKey.substr(0,separator);
    std::vector<video_fs::path> candidates;
    const auto add=[&](const video_fs::path& folder,const std::string& stem){
        if(folder.empty())return;
        candidates.push_back(folder/(stem+".jpg"));
        candidates.push_back(folder/(stem+".png"));
    };
    if(entry.seriesGroup==VideoSeriesGroup::Season){
        const auto season=entry.episode.season;
        add(seriesFolder,"season"+(season<10?std::string("0"):std::string{})+std::to_string(season)+"-poster");
        if(entry.artworkFolder!=seriesFolder)add(entry.artworkFolder,"poster");
    }else if(!entry.directory){
        add(entry.path.parent_path(),entry.path.stem().native()+"-thumb");
        add(entry.path.parent_path(),entry.path.stem().native()+"-poster");
    }
    add(seriesFolder,"poster");
    for(const auto& path:candidates){
        std::error_code ec;
        if(!path.is_absolute()||video_fs::canonical(path.parent_path(),ec)!=path.parent_path()||ec)continue;
        const int fd=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        if(fd<0)continue;
        struct stat st{};
        if(::fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>8*1024*1024){::close(fd);continue;}
        std::string bytes(std::size_t(st.st_size),'\0');
        std::size_t done=0;
        while(done<bytes.size()){
            const auto count=::read(fd,&bytes[done],bytes.size()-done);
            if(count<=0)break;
            done+=std::size_t(count);
        }
        ::close(fd);
        if(done==bytes.size())return bytes;
    }
    return {};
}
inline std::string VideoDisplayTitle(const VideoEntry& entry,bool inSeries=false){
    if(entry.directory)return entry.title;
    if(VideoPlaylistEntry(entry))return entry.path.stem().string();
    const auto label=VideoEpisodeLabel(entry.episode);
    if(!label.empty())return (inSeries?std::string{}:entry.episode.seriesTitle+" · ")+label+(entry.episode.title.empty()?std::string{}:" · "+entry.episode.title);
    return entry.metadata.title.empty()?entry.title:entry.metadata.title;
}
struct VideoOnlineFacets {
    std::vector<std::string> genres;
    std::string collection;
};
// Compact facts only, shared by the existing native Home owner across menu
// instances. Never use as playback authorization. Fixed freshness, no HTTP
// or artwork work on open, render or focus.
class VideoFacetMemory {
    using Clock=std::chrono::steady_clock;
    struct Item{VideoOnlineFacets facts;Clock::time_point expires;};
    std::map<std::string,Item> entries_;
    VideoMetadataScope scope_{};
    std::string source_;
public:
    bool scope(unsigned long profile,std::uint64_t epoch,const std::string& source){
        const bool changed=scope_.update(profile,epoch)||source_!=source;
        if(changed){entries_.clear();source_=source;}
        return changed;
    }
    const VideoOnlineFacets* get(const std::string& key,Clock::time_point now=Clock::now())const{
        const auto it=entries_.find(key);
        return it!=entries_.end()&&now<it->second.expires?&it->second.facts:nullptr;
    }
    void expire(Clock::time_point now=Clock::now()){
        for(auto it=entries_.begin();it!=entries_.end();)
            if(now>=it->second.expires)it=entries_.erase(it);else ++it;
    }
    void put(const std::string& key,const VideoOnlineFacets& facts,Clock::time_point now=Clock::now()){
        entries_[key]={facts,now+std::chrono::minutes(30)};
    }
};
inline void ApplyVideoOnlineFacets(VideoEntry& e,const VideoOnlineFacets& facts){
    static const CanonicalGenreRegistry registry;
    e.onlineGenres.clear();
    for(const auto& raw:facts.genres){
        const auto label=registry.classify(raw).labelDe;
        if(std::find(e.onlineGenres.begin(),e.onlineGenres.end(),label)==e.onlineGenres.end())
            e.onlineGenres.push_back(label);
    }
    e.onlineCollection=facts.collection;
}
inline const std::vector<std::string>& VideoGenres(const VideoEntry& e){
    return e.genres.empty()?e.onlineGenres:e.genres;
}
inline const std::string& VideoCollection(const VideoEntry& e){
    return e.collection.empty()?e.onlineCollection:e.collection;
}

inline std::string VideoInventoryKey(const video_fs::path &path,const struct stat &st){
    std::string key=path.native();
    key.push_back(char(0));
    return key+std::to_string(st.st_dev)+":"+std::to_string(st.st_ino)+":"+
        std::to_string(st.st_size)+":"+std::to_string(st.st_mtim.tv_sec)+":"+
        std::to_string(st.st_mtim.tv_nsec)+":"+std::to_string(st.st_ctim.tv_sec)+":"+
        std::to_string(st.st_ctim.tv_nsec);
}

// Read only explicitly labelled local movie metadata. No inference from film
// titles, no provider calls, no NFO writes. The worker calls this on demand.
inline std::string VideoXmlText(std::string value){
    const std::pair<const char*,const char*> entities[]={{"&lt;","<"},{"&gt;",">"},{"&quot;","\""},{"&apos;","'"},{"&amp;","&"}};
    if(value.find('<')!=std::string::npos||value.size()>512)return {};
    for(const auto &entity:entities){
        std::size_t p=0;
        while((p=value.find(entity.first,p))!=std::string::npos){value.replace(p,std::strlen(entity.first),entity.second);p+=std::strlen(entity.second);}
    }
    const auto first=value.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return {};
    value=value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
    if(std::any_of(value.begin(),value.end(),[](unsigned char c){return c<32||c==127;}))return {};
    return value;
}
inline void ParseVideoNfo(std::string_view xml,VideoEntry &entry){
    entry.genres.clear();entry.collection.clear();entry.nfoTitle.clear();entry.nfoOriginalTitle.clear();
    if(xml.size()>128*1024||xml.find("<!DOCTYPE")!=std::string_view::npos||
       xml.find("<!ENTITY")!=std::string_view::npos)return;
    std::string clean(xml);
    std::size_t comment=0;
    while((comment=clean.find("<!--",comment))!=std::string::npos){
        const auto close=clean.find("-->",comment+4);
        if(close==std::string::npos)return;
        clean.erase(comment,close+3-comment);
    }
    xml=clean;
    auto values=[](std::string_view source,std::string_view open,std::string_view close){
        std::vector<std::string> result;
        std::size_t from=0;
        while(result.size()<64){
            const auto start=source.find(open,from);
            if(start==std::string_view::npos)break;
            const auto stop=source.find(close,start+open.size());
            if(stop==std::string_view::npos)break;
            auto value=VideoXmlText(std::string(source.substr(start+open.size(),stop-start-open.size())));
            if(!value.empty()&&std::find(result.begin(),result.end(),value)==result.end())result.push_back(std::move(value));
            from=stop+close.size();
        }
        return result;
    };
    const auto episodeBegin=xml.find("<episodedetails>"),episodeEnd=xml.rfind("</episodedetails>");
    if(episodeBegin!=std::string_view::npos){
        entry.episode.known=true;
        if(episodeEnd==std::string_view::npos||episodeEnd<episodeBegin||
           xml.find("<episodedetails>",episodeBegin+16)!=std::string_view::npos)return;
        const auto body=xml.substr(episodeBegin+16,episodeEnd-episodeBegin-16);
        const auto field=[&](std::string_view name){
            const auto open="<"+std::string(name)+">",close="</"+std::string(name)+">";
            const auto found=values(body,open,close);
            return found.size()==1?found.front():std::string{};
        };
        const auto show=field("showtitle"),title=field("title");
        const int season=VideoEpisodeNumber(field("season"),999),number=VideoEpisodeNumber(field("episode"),9999);
        if(!show.empty()&&season>=0&&number>=0){
            entry.episode={true,show,title,VideoSeriesKey(entry.path,show,season),season,number};
        }
        // Never feed an episode NFO into the movie facet parser.
        return;
    }
    const auto begin=xml.find("<movie>"),end=xml.rfind("</movie>");
    if(begin==std::string_view::npos||end==std::string_view::npos||end<begin)return;
    const auto film=xml.substr(begin+7,end-begin-7);
    const auto titles=values(film,"<title>","</title>");
    const auto originals=values(film,"<originaltitle>","</originaltitle>");
    if(titles.size()==1)entry.nfoTitle=titles.front();
    if(originals.size()==1)entry.nfoOriginalTitle=originals.front();
    static const CanonicalGenreRegistry registry;
    for(const auto &raw:values(film,"<genre>","</genre>")){
        const auto genre=registry.classify(raw);
        if(std::find(entry.genres.begin(),entry.genres.end(),genre.labelDe)==entry.genres.end())
            entry.genres.push_back(genre.labelDe);
    }
    const auto set=film.find("<set>"),setEnd=film.find("</set>");
    if(set!=std::string_view::npos&&setEnd!=std::string_view::npos&&setEnd>set){
        auto content=film.substr(set+5,setEnd-set-5);
        auto names=values(content,"<name>","</name>");
        entry.collection=names.empty()?VideoXmlText(std::string(content)):names.front();
    }
}
inline void ReadVideoNfo(VideoEntry &entry){
    if(entry.directory||VideoPlaylistEntry(entry))return;
    auto path=entry.path;path.replace_extension(".nfo");
    const int fd=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return;
    struct stat st{};
    if(::fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>128*1024){::close(fd);return;}
    std::string body(std::size_t(st.st_size),'\0');
    std::size_t done=0;
    while(done<body.size()){
        const auto n=::read(fd,&body[done],body.size()-done);
        if(n<=0)break;
        done+=std::size_t(n);
    }
    ::close(fd);
    if(done==body.size())ParseVideoNfo(body,entry);
}

enum class VideoSort { Title,TitleDescending,Newest,Year };
enum class VideoWatch { All,Resume,NoBookmark };
struct VideoLibraryQuery {
    VideoSort sort=VideoSort::Title;
    VideoWatch watch=VideoWatch::All;
    std::string genre,collection,language;
    int year=0;
    bool allFolders=false;
    bool seriesView=false;
    std::string seriesKey;
    int season=-1;
    bool needsFacets()const{return seriesView||!genre.empty()||!collection.empty();}
    bool filtered()const{return needsFacets()||!language.empty()||year||watch!=VideoWatch::All;}
};
inline std::string VideoSeriesGroupKey(const std::string& series,int season=-1){
    return std::string(1,'\0')+(season<0?"series:":"season:"+std::to_string(season)+":")+series;
}
inline std::string VideoSelectionKey(const VideoEntry &e){return e.directory&&e.seriesGroup==VideoSeriesGroup::None?e.path.native():e.inventoryKey;}
inline bool OpenVideoSeriesGroup(VideoLibraryQuery& q,const VideoEntry& group){
    if(!q.seriesView)return false;
    if(group.seriesGroup==VideoSeriesGroup::Series&&q.seriesKey.empty()){
        q.seriesKey=group.episode.seriesKey;q.season=-1;return true;
    }
    if(group.seriesGroup==VideoSeriesGroup::Season&&q.season<0&&q.seriesKey==group.episode.seriesKey){
        q.season=group.episode.season;return true;
    }
    return false;
}
inline std::string BackVideoSeriesGroup(VideoLibraryQuery& q){
    if(q.season>=0){const auto key=VideoSeriesGroupKey(q.seriesKey,q.season);q.season=-1;return key;}
    if(!q.seriesKey.empty()){const auto key=VideoSeriesGroupKey(q.seriesKey);q.seriesKey.clear();return key;}
    q.seriesView=false;return {};
}
inline std::string_view VideoSortTitle(const VideoEntry &e){return e.directory||e.metadata.title.empty()?e.title:e.metadata.title;}
inline int CompareVideoTitle(std::string_view a,std::string_view b){
    const auto fold=[](unsigned char c){return c>='A'&&c<='Z'?c-'A'+'a':int(c);};
    for(std::size_t i=0;i<std::min(a.size(),b.size());++i){
        const int cmp=fold(a[i])-fold(b[i]);if(cmp)return cmp;
    }
    return a.size()<b.size()?-1:a.size()>b.size()?1:0;
}
inline std::vector<VideoEntry> ProjectVideoLibrary(const std::vector<VideoEntry> &all,
    const VideoLibraryQuery &query,const std::set<std::string> &resume){
    std::vector<VideoEntry> result;
    result.reserve(all.size());
    std::map<std::string,std::size_t> groups;
    for(const auto &e:all){
        if(query.seriesView&&(e.directory||!e.episode.groupable()||
           (!query.seriesKey.empty()&&e.episode.seriesKey!=query.seriesKey)||
           (query.season>=0&&e.episode.season!=query.season)))continue;
        // Directory navigation remains available even when no movie matches.
        if(!e.directory){
            if(VideoPlaylistEntry(e)&&query.filtered())continue;
            if(!query.genre.empty()&&std::find(VideoGenres(e).begin(),VideoGenres(e).end(),query.genre)==VideoGenres(e).end())continue;
            if(!query.collection.empty()&&VideoCollection(e)!=query.collection)continue;
            if(!query.language.empty()&&e.metadata.language!=query.language)continue;
            if(query.year&&e.metadata.year!=query.year)continue;
            const bool bookmarked=resume.count(e.inventoryKey)!=0;
            if((query.watch==VideoWatch::Resume&&!bookmarked)||(query.watch==VideoWatch::NoBookmark&&bookmarked))continue;
        }
        if(query.seriesView&&query.season<0){
            const bool series=query.seriesKey.empty();
            const auto key=VideoSeriesGroupKey(e.episode.seriesKey,series?-1:e.episode.season);
            auto it=groups.find(key);
            if(it==groups.end()){
                VideoEntry group{};
                group.directory=true;
                group.seriesGroup=series?VideoSeriesGroup::Series:VideoSeriesGroup::Season;
                group.title=series?e.episode.seriesTitle:"Staffel "+std::to_string(e.episode.season);
                group.inventoryKey=key;
                group.episode=e.episode;
                group.seriesEvidenceKey=e.inventoryKey;
                group.artworkFolder=e.path.parent_path();
                group.episodeCount=1;
                groups.emplace(key,result.size());
                result.push_back(std::move(group));
            }else ++result[it->second].episodeCount;
        }else result.push_back(e);
    }
    std::sort(result.begin(),result.end(),[&](const auto &a,const auto &b){
        if(query.seriesView){
            if(a.seriesGroup==VideoSeriesGroup::Season&&b.seriesGroup==VideoSeriesGroup::Season)
                return a.episode.season<b.episode.season;
            if(query.season>=0&&a.episode.number!=b.episode.number)
                return a.episode.number<b.episode.number;
        }
        if(a.directory!=b.directory)return a.directory;
        if(!a.directory&&!b.directory){
            if(query.sort==VideoSort::Newest&&a.modified!=b.modified)return a.modified>b.modified;
            if(query.sort==VideoSort::Year&&a.metadata.year!=b.metadata.year)return a.metadata.year>b.metadata.year;
        }
        const int cmp=CompareVideoTitle(VideoSortTitle(a),VideoSortTitle(b));
        if(cmp)return query.sort==VideoSort::TitleDescending&&!a.directory?cmp>0:cmp<0;
        return a.seriesGroup==VideoSeriesGroup::None&&b.seriesGroup==VideoSeriesGroup::None?a.path<b.path:VideoSelectionKey(a)<VideoSelectionKey(b);
    });
    return result;
}
struct VideoLibraryFacets {
    std::vector<std::string> genres,collections,languages;
    std::vector<int> years;
};
inline VideoLibraryFacets VideoFacets(const std::vector<VideoEntry> &entries){
    std::set<std::string> genres,collections,languages;
    std::set<int,std::greater<int>> years;
    for(const auto &e:entries)if(!e.directory&&!VideoPlaylistEntry(e)){
        genres.insert(VideoGenres(e).begin(),VideoGenres(e).end());
        if(!VideoCollection(e).empty())collections.insert(VideoCollection(e));
        if(!e.metadata.language.empty())languages.insert(e.metadata.language);
        if(e.metadata.year>0)years.insert(e.metadata.year);
    }
    return {{genres.begin(),genres.end()},{collections.begin(),collections.end()},{languages.begin(),languages.end()},{years.begin(),years.end()}};
}
inline int FindVideoSelection(const std::vector<VideoEntry> &entries,const std::string &key,int fallback){
    if(!key.empty())for(int i=0;i<int(entries.size());++i)if(VideoSelectionKey(entries[i])==key)return i;
    return std::clamp(fallback,0,std::max(0,int(entries.size())-1));
}

// One playback return only. The provider owns resume and completion.
struct VideoPosition {
    int position=0,duration=0;
    void observe(unsigned session,unsigned owner,bool sameUri,int ms,int total){
        if(!owner || session!=owner)return;
        if(!sameUri || ms<0 || (total>0 && ms>total)){
            position=duration=0;
            return;
        }
        position=ms;
        duration=std::max(0,total);
    }
    // Upstream idle event: endPositionMs is exact, 0 means nothing to resume.
    // A failure without a position keeps the last one seen.
    void finish(bool finished,bool failed,int endMs){
        if(finished){position=duration=0;return;}
        if(endMs<=0){
            if(!failed)position=duration=0;
            return;
        }
        position=duration>0?std::min(endMs,duration):endMs;
    }
    std::string label()const{
        if(position<=0)return {};
        auto format=[](int ms){
            const int seconds=ms/1000;
            auto two=[](int n){return (n<10?"0":"")+std::to_string(n);};
            return (seconds>=3600?std::to_string(seconds/3600)+":":"")+
                (seconds>=3600?two(seconds/60%60):std::to_string(seconds/60))+":"+two(seconds%60);
        };
        return duration>0?format(position)+" / "+format(duration):
            "Fortsetzen bei "+format(position);
    }
};

// Separate native state from account-scoped Core metadata and artwork revisions.
class VideoBookmarkSnapshot {
    MediaplayerBookmarksV1 value{};
    bool available_=false;
public:
    bool available()const{return available_;}
    void replace(bool supported,const MediaplayerBookmarksV1 &next){
        available_=supported && next.size==sizeof(next) && next.count<=5;
        value=available_?next:MediaplayerBookmarksV1{};
    }
    std::vector<video_fs::path> paths()const{
        std::vector<video_fs::path> out;
        if(!available_)return out;
        for(uint32_t i=0;i<value.count;++i){
            const auto &b=value.entries[i];
            const size_t n=strnlen(b.uri,sizeof(b.uri));
            if(n&&n<sizeof(b.uri)&&b.positionMs>0)out.emplace_back(std::string(b.uri,n));
        }
        return out;
    }
    bool needsDurations()const{
        if(!available_)return false;
        for(uint32_t i=0;i<value.count;++i)
            if(value.entries[i].positionMs>0 && value.entries[i].durationMs<=0)return true;
        return false;
    }
    bool mergeDurations(const MediaplayerBookmarksV1 &other){
        if(!available_ || other.size!=sizeof(other) || other.count>5)return false;
        bool changed=false;
        for(uint32_t i=0;i<value.count;++i){
            auto &a=value.entries[i];
            if(a.positionMs<=0 || a.durationMs>0)continue;
            const size_t len=strnlen(a.uri,sizeof(a.uri));
            if(!len || len==sizeof(a.uri))continue;
            for(uint32_t j=0;j<other.count;++j){
                const auto &b=other.entries[j];
                if(b.positionMs!=a.positionMs || b.durationMs<a.positionMs ||
                   strnlen(b.uri,sizeof(b.uri))!=len || std::memcmp(a.uri,b.uri,len)!=0)continue;
                a.durationMs=b.durationMs;
                changed=true;
                break;
            }
        }
        return changed;
    }
    VideoPosition position(const VideoEntry &entry)const{
        if(!available_ || entry.directory || VideoPlaylistEntry(entry) || entry.inventoryKey.empty())return {};
        for(uint32_t i=0;i<value.count;++i){
            const auto &b=value.entries[i];
            const auto length=strnlen(b.uri,sizeof(b.uri));
            if(length==sizeof(b.uri) || !length || b.positionMs<=0 ||
               entry.path.native()!=std::string_view(b.uri,length))continue;
            return {b.positionMs,b.durationMs>=b.positionMs?b.durationMs:0};
        }
        return {};
    }
};

// Preserve the six-column viewport; use Home's full-bleed portrait style.
struct VideoCardLayout {
    static constexpr int width=238,height=440,step=254,left=40,top=155;
    static constexpr int posterWidth=width-2,posterHeight=posterWidth*3/2;
    static constexpr int inset=10,titleY=370,timeY=402,progressY=height-9;
    static constexpr int x(int cell){return left+cell*step;}
};
static_assert(VideoCardLayout::posterHeight<VideoCardLayout::titleY);
static_assert(VideoCardLayout::titleY+23<VideoCardLayout::timeY);
static_assert(VideoCardLayout::timeY+19<VideoCardLayout::progressY);
static_assert(VideoCardLayout::progressY+4<VideoCardLayout::height);

struct VideoPlaybackActions {
    const char *primary="";
    bool restart=false,info=false;
};
inline VideoPlaybackActions VideoPlaybackActionsFor(bool directory,bool resume,bool playlist=false){
    if(directory)return {"OK: Öffnen",false,false};
    if(playlist)return {"OK: Abspielen",true,false};
    return {resume?"OK: Fortsetzen":"OK: Abspielen",resume,true};
}

// MediaPlayer-Bookmark-v1.0, copied from the provider's 16-byte wire ABI.
struct VideoBookmarkEvent {
    std::uint32_t size,session;
    std::int32_t positionMs,durationMs;
};
static_assert(sizeof(VideoBookmarkEvent)==16);

class VideoBookmarkReturn {
    unsigned owner=0;
    bool received=false;
    VideoPosition value{};
public:
    void begin(unsigned session){owner=session;received=false;value={};}
    bool accept(const void *payload){
        if(!payload || !owner || received)return false;
        std::uint32_t size=0;
        std::memcpy(&size,payload,sizeof(size));
        if(size!=sizeof(VideoBookmarkEvent))return false;
        VideoBookmarkEvent e{};
        std::memcpy(&e,payload,sizeof(e));
        if(e.session!=owner || e.positionMs<0 || e.durationMs<0 ||
           (e.durationMs && e.positionMs>e.durationMs))return false;
        value.observe(e.session,owner,true,e.positionMs,e.durationMs);
        received=true;
        return true;
    }
    bool take(unsigned session,VideoPosition &out){
        if(!received || !owner || session!=owner)return false;
        out=value;
        begin(0);
        return true;
    }
};

struct VideoPlaybackReturnKey {
    std::string inventory;
    unsigned long profile=0,accountRevision=0;
    bool current(unsigned long actor,unsigned long account)const{
        return !inventory.empty() && profile==actor && accountRevision==account;
    }
    bool currentLocal(unsigned long actor)const{
        return !inventory.empty() && profile==actor;
    }
    bool matchesLocal(const VideoEntry &entry,unsigned long actor)const{
        return currentLocal(actor) && !entry.directory && inventory==entry.inventoryKey;
    }
    bool matches(const VideoEntry &entry,unsigned long actor,unsigned long account)const{
        return current(actor,account) && !entry.directory && inventory==entry.inventoryKey;
    }
};

inline bool VideoGridNeedsPaint(const VideoEntry &entry,
    const std::set<std::string> *changed)
{
    return !changed || (VideoMetadataEligible(entry) && changed->count(VideoMetadataIdentity(entry)) != 0);
}

inline bool IsVideoFile(const video_fs::path &path)
{
    auto ext = path.extension().string();

    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

    return ext == ".mkv" ||
           ext == ".mp4" ||
           ext == ".m4v" ||
           ext == ".avi" ||
           ext == ".mov" ||
           ext == ".ts"  ||
           ext == ".m2ts" ||
           ext == ".webm" ||
           ext == ".mpg" ||
           ext == ".mpeg" ||
           ext == ".wmv";
}

inline bool IsVideoPlayableFile(const video_fs::path &path){return IsVideoFile(path)||IsVideoPlaylist(path);}

class VideoBrowser {
private:
    video_fs::path root_;
    video_fs::path current_;

    bool contained(const video_fs::path &path) const
    {
        if(root_.empty() || path.empty())
            return false;

        auto r = root_.begin();
        auto p = path.begin();

        for(; r != root_.end(); ++r, ++p)
            if(p == path.end() || *r != *p)
                return false;

        return true;
    }

public:
    bool Open(const video_fs::path &root)
    {
        std::error_code ec;

        root_.clear();
        current_.clear();

        auto resolved = video_fs::canonical(root, ec);

        if(ec || !video_fs::is_directory(resolved, ec)
              || ec)
            return false;

        root_ = resolved;
        current_ = root_;

        return true;
    }

    const video_fs::path &Current() const
    {
        return current_;
    }

    bool AtRoot() const
    {
        return current_ == root_;
    }

    bool Back()
    {
        if(AtRoot())
            return false;

        current_ = current_.parent_path();
        return true;
    }

    bool Enter(const VideoEntry &entry)
    {
        if(!entry.directory ||
           entry.path.parent_path() != current_)
            return false;

        std::error_code ec;

        auto st = video_fs::symlink_status(
            entry.path, ec);

        if(ec || !video_fs::is_directory(st))
            return false;

        auto path = video_fs::canonical(entry.path, ec);

        if(ec || !contained(path))
            return false;

        current_ = path;
        return true;
    }

    std::vector<VideoEntry> Entries() const
    {
        std::vector<VideoEntry> result;

        if(current_.empty())
            return result;

        std::error_code ec;

        auto resolved = video_fs::canonical(current_, ec);

        if(ec || !contained(resolved) ||
           resolved != current_)
            return result;

        video_fs::directory_iterator it(current_, ec);
        video_fs::directory_iterator end;

        while(!ec && it != end) {
            const auto path = it->path();
            const auto name = path.filename().string();
            struct stat st{};

            if(!name.empty() && name.front() != '.' &&
               ::lstat(path.c_str(), &st) == 0) {
                const bool dir = S_ISDIR(st.st_mode);
                if(dir || (S_ISREG(st.st_mode) && IsVideoPlayableFile(path))) {
                    VideoEntry entry{path, name, dir};

                    if(!dir) {
                        if(VideoPlaylistEntry(entry))entry.metadata.title=path.stem().string();
                        else {entry.metadata=ParseVideoMetadata(path);entry.episode=ParseVideoEpisodeName(path,entry.metadata.title);}
                        entry.inventoryKey = VideoInventoryKey(path,st);
                        entry.modified=st.st_mtim.tv_sec;
                    }

                    result.push_back(entry);
                }
            }

            it.increment(ec);
        }

        std::sort(result.begin(), result.end(),
            [](const VideoEntry &a,
               const VideoEntry &b) {
                if(a.directory != b.directory)
                    return a.directory > b.directory;

                return a.title < b.title;
            });

        return result;
    }

    // Exact local identity, also for a nested Home card. No symlink, hidden
    // path component, escape or non-video file is accepted.
    bool InspectVideo(const video_fs::path &path,VideoEntry &entry)const{
        if(!path.is_absolute()||!contained(path)||!IsVideoPlayableFile(path))return false;
        const auto relative=path.lexically_relative(root_);
        for(const auto &part:relative){
            const auto name=part.native();
            if(name.empty()||name.front()=='.')return false;
        }
        std::error_code ec;
        const auto resolved=video_fs::canonical(path,ec);
        if(ec||resolved!=path)return false;
        struct stat st{};
        if(::lstat(path.c_str(),&st)!=0||!S_ISREG(st.st_mode))return false;
        entry={path,path.filename().string(),false,{},VideoInventoryKey(path,st)};
        entry.modified=st.st_mtim.tv_sec;
        if(VideoPlaylistEntry(entry))entry.metadata.title=path.stem().string();
        else {entry.metadata=ParseVideoMetadata(path);entry.episode=ParseVideoEpisodeName(path,entry.metadata.title);}
        return true;
    }
    // Explicit subtree view: a single worker-side traversal, no artwork or
    // provider requests here. Hidden/symlink files remain excluded.
    std::vector<VideoEntry> SubtreeEntries(const std::function<bool()> &cancel={}) const{
        std::vector<VideoEntry> result;
        if(current_.empty())return result;
        std::error_code ec;
        auto resolved=video_fs::canonical(current_,ec);
        if(ec||resolved!=current_||!contained(resolved))return result;
        video_fs::recursive_directory_iterator it(current_,video_fs::directory_options::skip_permission_denied,ec),end;
        while(!ec&&it!=end){
            if(cancel&&cancel())return {};
            const auto path=it->path();
            const auto name=path.filename().native();
            struct stat st{};
            if(name.empty()||name.front()=='.'||it.depth()>=32){
                it.disable_recursion_pending();
            }else if(::lstat(path.c_str(),&st)==0){
                if(S_ISLNK(st.st_mode))it.disable_recursion_pending();
                else if(S_ISREG(st.st_mode)&&IsVideoPlayableFile(path)){
                    VideoEntry entry;
                    if(InspectVideo(path,entry))result.push_back(std::move(entry));
                }
            }
            it.increment(ec);
        }
        return result;
    }
    bool SelectVideoParent(const VideoEntry &entry){
        VideoEntry actual;
        if(!InspectVideo(entry.path,actual)||entry.inventoryKey!=actual.inventoryKey)return false;
        current_=actual.path.parent_path();
        return true;
    }

    bool PlaybackPath(const VideoEntry &entry,
                      std::string &uri) const
    {
        uri.clear();

        if(entry.directory ||
           entry.path.parent_path() != current_ ||
           !IsVideoPlayableFile(entry.path))
            return false;

        std::error_code ec;

        auto st = video_fs::symlink_status(
            entry.path, ec);

        if(ec || !video_fs::is_regular_file(st))
            return false;

        auto path = video_fs::canonical(entry.path, ec);

        if(ec || !contained(path) ||
           path != entry.path)
            return false;

        struct stat identity{};
        if(::lstat(path.c_str(),&identity)!=0||!S_ISREG(identity.st_mode)||
           (!entry.inventoryKey.empty()&&entry.inventoryKey!=VideoInventoryKey(path,identity)))return false;
        uri = path.string();

        return !uri.empty() && uri.size() < 4096;
    }
};

// A query-scoped projection of the native browser inventory; no persistent
// search index, provider requests or additional playback identity.
inline std::string FoldVideoSearch(std::string_view text){
    std::string out;
    for(std::size_t i=0;i<text.size();++i){
        const unsigned char c=text[i];
        if(c==0xc3&&i+1<text.size()){
            const unsigned char next=text[i+1];
            if(next==0x84||next==0x96||next==0x9c){
                out+=char(c);out+=char(next+32);++i;continue;
            }
        }
        if(text.substr(i,3)=="ẞ"){out+="ß";i+=2;continue;}
        if(c<128&&(!std::isalnum(c))){if(!out.empty()&&out.back()!=' ')out+=' ';}
        else out+=char(c>='A'&&c<='Z'?c+32:c);
    }
    if(!out.empty()&&out.back()==' ')out.pop_back();
    return out;
}
inline std::vector<std::string> VideoSearchTerms(std::string_view query){
    const auto folded=FoldVideoSearch(query);
    std::vector<std::string> result;
    for(std::size_t start=0;start<folded.size();){
        const auto end=folded.find(' ',start);
        result.push_back(folded.substr(start,end==std::string::npos?end:end-start));
        if(end==std::string::npos)break;
        start=end+1;
    }
    return result;
}
inline std::string VideoSearchTitle(const VideoEntry &entry){
    return !entry.episode.known&&!entry.nfoTitle.empty()?entry.nfoTitle:VideoDisplayTitle(entry);
}
inline bool VideoSearchMatches(const VideoEntry &entry,const std::vector<std::string>& terms){
    if(entry.directory||entry.inventoryKey.empty()||terms.empty())return false;
    const auto searchable=FoldVideoSearch(VideoDisplayTitle(entry)+" "+entry.title+" "+entry.metadata.title+" "+
        entry.nfoTitle+" "+entry.nfoOriginalTitle+" "+entry.episode.seriesTitle+" "+
        entry.episode.title+" "+VideoEpisodeLabel(entry.episode)+" "+
        (entry.metadata.year?std::to_string(entry.metadata.year):std::string{}));
    return std::all_of(terms.begin(),terms.end(),[&](const auto &term){return searchable.find(term)!=std::string::npos;});
}
struct VideoSearchProjection {
    std::vector<VideoEntry> matches;
    bool available=false,cancelled=false;
    int restoreIndex(std::string_view inventory)const{
        if(inventory.empty())return -1;
        const auto it=std::find_if(matches.begin(),matches.end(),[&](const auto &entry){return entry.inventoryKey==inventory;});
        return it==matches.end()?-1:int(it-matches.begin());
    }
};
inline VideoSearchProjection ReadVideoSearch(const video_fs::path &source,std::string_view query,
    const std::function<bool()> &cancel={}){
    VideoSearchProjection out;
    const auto terms=VideoSearchTerms(query);
    if(terms.empty()){out.available=true;return out;}
    VideoBrowser browser;
    if(!browser.Open(source))return out;
    out.available=true;
    auto entries=browser.SubtreeEntries(cancel);
    const auto cancelled=[&]{return cancel&&cancel();};
    for(auto &entry:entries){
        if(cancelled()){out.matches.clear();out.cancelled=true;return out;}
        ReadVideoNfo(entry);
        if(VideoSearchMatches(entry,terms))out.matches.push_back(std::move(entry));
    }
    if(cancelled()){out.matches.clear();out.cancelled=true;return out;}
    const auto sortTitle=[](const VideoEntry &e)->std::string_view{
        if(e.episode.groupable())return e.episode.seriesTitle;
        return e.nfoTitle.empty()?VideoSortTitle(e):std::string_view(e.nfoTitle);
    };
    std::sort(out.matches.begin(),out.matches.end(),[&](const auto &a,const auto &b){
        const int cmp=CompareVideoTitle(sortTitle(a),sortTitle(b));
        if(cmp)return cmp<0;
        return std::tie(a.episode.seriesKey,a.episode.season,a.episode.number,a.inventoryKey)<
               std::tie(b.episode.seriesKey,b.episode.season,b.episode.number,b.inventoryKey);
    });
    return out;
}

// Device-local projection only; it is neither a Core history nor a catalog.
// Limit traversal and retained results independently. File mtime is explicitly
// the ordering key (there is no import timestamp in the local filesystem).
struct VideoHomeProjection {
    std::vector<VideoEntry> resume,newest;
    bool available=false,truncated=false;
};
inline VideoHomeProjection ReadVideoHome(const video_fs::path &source,
    const VideoBookmarkSnapshot &bookmarks,std::size_t budget=4096,std::size_t limit=14){
    VideoHomeProjection out;
    VideoBrowser browser;
    if(!browser.Open(source))return out;
    out.available=true;
    std::set<std::string> seen;
    for(const auto &path:bookmarks.paths()){
        VideoEntry entry;
        if(IsVideoFile(path)&&browser.InspectVideo(path,entry)&&bookmarks.position(entry).position>0&&
           seen.insert(entry.inventoryKey).second)out.resume.push_back(std::move(entry));
    }
    struct Candidate{video_fs::path path;std::int64_t sec,nsec;};
    std::vector<Candidate> candidates;
    const auto newer=[](const Candidate &a,const Candidate &b){
        if(a.sec!=b.sec)return a.sec>b.sec;
        if(a.nsec!=b.nsec)return a.nsec>b.nsec;
        return a.path<b.path;
    };
    std::error_code ec;
    video_fs::recursive_directory_iterator it(browser.Current(),
        video_fs::directory_options::skip_permission_denied,ec),end;
    while(!ec&&it!=end&&budget){
        --budget;
        const auto path=it->path();
        const auto name=path.filename().native();
        struct stat st{};
        if(name.empty()||name.front()=='.'||it.depth()>=32){
            it.disable_recursion_pending();
        }else if(::lstat(path.c_str(),&st)==0){
            if(S_ISLNK(st.st_mode))it.disable_recursion_pending();
            else if(S_ISREG(st.st_mode)&&IsVideoFile(path)&&limit){
                candidates.push_back({path,st.st_mtim.tv_sec,st.st_mtim.tv_nsec});
                std::sort(candidates.begin(),candidates.end(),newer);
                if(candidates.size()>limit)candidates.pop_back();
            }
        }
        it.increment(ec);
    }
    out.truncated=bool(ec)||it!=end;
    for(const auto &c:candidates){
        VideoEntry entry;
        if(browser.InspectVideo(c.path,entry))out.newest.push_back(std::move(entry));
    }
    return out;
}

} // namespace suiteosd
#endif
