#ifndef SUITEOSD_VIDEO_BROWSER_H
#define SUITEOSD_VIDEO_BROWSER_H

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <regex>
#include <string>
#include <string_view>
#include <set>
#include <vector>
#include <sys/stat.h>
#include "mediaplayer-bookmarks-v1.h"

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

struct VideoEntry {
    video_fs::path path;
    std::string title;
    bool directory;
    VideoMetadata metadata{};
    // Worker snapshot only. Never used to authorize playback or Core access.
    std::string inventoryKey{};
};

inline std::string VideoInventoryKey(const video_fs::path &path,const struct stat &st){
    std::string key=path.native();
    key.push_back(char(0));
    return key+std::to_string(st.st_dev)+":"+std::to_string(st.st_ino)+":"+
        std::to_string(st.st_size)+":"+std::to_string(st.st_mtim.tv_sec)+":"+
        std::to_string(st.st_mtim.tv_nsec)+":"+std::to_string(st.st_ctim.tv_sec)+":"+
        std::to_string(st.st_ctim.tv_nsec);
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
        if(!available_ || entry.directory || entry.inventoryKey.empty())return {};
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
inline VideoPlaybackActions VideoPlaybackActionsFor(bool directory,bool resume){
    if(directory)return {"OK: Öffnen",false,false};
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
    return !changed || (!entry.directory && changed->count(entry.inventoryKey) != 0);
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
                if(dir || (S_ISREG(st.st_mode) && IsVideoFile(path))) {
                    VideoEntry entry{path, name, dir};

                    if(!dir) {
                        entry.metadata = ParseVideoMetadata(path);
                        entry.inventoryKey = VideoInventoryKey(path,st);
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
        if(!path.is_absolute()||!contained(path)||!IsVideoFile(path))return false;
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
        entry={path,path.filename().string(),false,ParseVideoMetadata(path),VideoInventoryKey(path,st)};
        return true;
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
           !IsVideoFile(entry.path))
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
        if(browser.InspectVideo(path,entry)&&bookmarks.position(entry).position>0&&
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
