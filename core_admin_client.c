#include "core_admin_client.h"
#include <charconv>
#include "home_perf.h"
#include "home_cache.h"

#include <curl/curl.h>
#include <openssl/evp.h>
#include <json-c/json.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <strings.h>
#include <memory>
#include <mutex>
#include <map>
#include <set>
#include <utility>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <iterator>

namespace suiteosd {
namespace {

using Document = std::unique_ptr<json_object, decltype(&json_object_put)>;
void initializeCurl() { static std::once_flag once; std::call_once(once, []{curl_global_init(CURL_GLOBAL_DEFAULT);}); }

Document parse(const std::string &data) {
    if (data.empty()) return Document(nullptr, &json_object_put);
    json_tokener *tok = json_tokener_new();
    if (!tok) return Document(nullptr, &json_object_put);
    json_object *result = json_tokener_parse_ex(tok, data.data(), int(data.size()));
    const bool valid = json_tokener_get_error(tok) == json_tokener_success &&
                       json_object_is_type(result, json_type_object);
    json_tokener_free(tok);
    if (!valid) {
        if (result) json_object_put(result);
        result = nullptr;
    }
    return Document(result, &json_object_put);
}
json_object *field(json_object *obj, const char *name) {
    json_object *value = nullptr;
    return obj && json_object_object_get_ex(obj, name, &value) ? value : nullptr;
}
std::string stringOf(json_object *obj, const char *name) {
    json_object *value = field(obj, name);
    if (!value || !json_object_is_type(value, json_type_string)) return {};
    const char *text = json_object_get_string(value);
    return text ? text : "";
}
bool boolOf(json_object *obj, const char *name) {
    json_object *value = field(obj, name);
    return value && json_object_is_type(value, json_type_boolean) &&
           json_object_get_boolean(value);
}
std::int64_t integerOf(json_object *obj, const char *name, std::int64_t fallback = -1) {
    json_object *value = field(obj, name);
    return value && json_object_is_type(value, json_type_int)
           ? json_object_get_int64(value) : fallback;
}
void readPairingTiming(json_object *obj,DevicePairing &pairing) {
    const auto seconds=integerOf(obj,"pollIntervalSeconds",pairing.pollIntervalSeconds);
    if(seconds>0&&seconds<=std::numeric_limits<int>::max())pairing.pollIntervalSeconds=int(seconds);
    const auto expires=stringOf(obj,"expiresAt");
    if(!expires.empty()){
        std::tm utc{};
        const char *end=strptime(expires.c_str(),"%Y-%m-%dT%H:%M:%S",&utc);
        if(end&&(*end=='Z'||(*end=='.'&&expires.back()=='Z')))
            pairing.expiresAtEpoch=timegm(&utc);
    }
}
std::string jsonText(json_object *obj) {
    return obj ? json_object_to_json_string_ext(obj, JSON_C_TO_STRING_PLAIN) : "{}";
}
bool safeId(const std::string &id) {
    return !id.empty() && id.size() <= 160 &&
           std::all_of(id.begin(), id.end(), [](unsigned char c) {
               return std::isalnum(c) != 0 || c == '.' || c == '_' ||
                      c == ':' || c == '-';
           });
}
std::string readNativeMatchProof(json_object *obj) {
    auto *value=field(obj,"nativeMatchProof");
    if(!value||!json_object_is_type(value,json_type_string)||json_object_get_string_len(value)!=64)return {};
    const std::string proof(json_object_get_string(value),64);
    return proof.find_first_not_of("0123456789abcdef")==std::string::npos?proof:std::string{};
}
bool safeOrigin(const std::string &origin) {
    if (origin.empty() || origin.size() > 250 || origin.back() == '/' ||
        origin.find('@') != std::string::npos ||
        origin.find('#') != std::string::npos ||
        origin.find('?') != std::string::npos ||
        origin.find('\\') != std::string::npos ||
        origin.find('\r') != std::string::npos ||
        origin.find('\n') != std::string::npos)
        return false;
    const bool tls = origin.compare(0, 8, "https://") == 0 &&
                     origin.size() > 8;
    const bool http = origin.compare(0, 7, "http://") == 0 &&
                      origin.size() > 7;
    // Use the operator-configured Core origin; do not add an independent
    // activation gate. The UI warns about unencrypted remote HTTP.
    return tls || http;
}
std::string headerTrim(std::string s) {
    const auto begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}
int privateArtworkMaxAge(const std::string &cacheControl) {
        // Honor the actual image response, not just the documented default.
        std::string control=cacheControl;
        std::transform(control.begin(),control.end(),control.begin(),[](unsigned char ch){return char(std::tolower(ch));});
        bool isPrivate=false,noStore=false;int age=0;
        size_t from=0;
        while(from<control.size()){
            const auto end=control.find(',',from);
            const auto part=headerTrim(control.substr(from,end-from));
            if(part=="private")isPrivate=true;
            else if(part=="no-store"||part=="no-cache")noStore=true;
            else if(part.rfind("max-age=",0)==0){
                const auto seconds=part.substr(8);
                if(!seconds.empty()&&seconds.size()<=9&&seconds.find_first_not_of("0123456789")==std::string::npos)
                    age=std::min(300,std::stoi(seconds));
            }
            if(end==std::string::npos)break;
            from=end+1;
        }
        return isPrivate&&!noStore?age:0;
}
struct Transfer {
    std::string body;
    std::string etag;
    std::string cookie;
    std::string cacheControl;
    std::string homeBackend,homeRecordingScope;
    bool sawHomeBackend=false,sawHomeRecordingScope=false;
    std::string serverTiming;
    bool timing=false;
    bool tooLarge = false;
    size_t limit = 1024U * 1024U;
};
size_t receiveBody(char *bytes, size_t n, size_t size, void *ctx) {
    auto &x = *static_cast<Transfer *>(ctx);
    const size_t count = n * size;
    if (count > x.limit || x.body.size() > x.limit - count) {
        x.tooLarge = true;
        return 0;
    }
    x.body.append(bytes, count);
    return count;
}
size_t receiveHeader(char *bytes, size_t n, size_t size, void *ctx) {
    auto &x = *static_cast<Transfer *>(ctx);
    const size_t count = n * size;
    if (count > 8192) {
        x.homeBackend.clear();x.homeRecordingScope.clear();
        x.sawHomeBackend=true;x.sawHomeRecordingScope=true;
        return count;
    }
    const std::string line(bytes, count);
    // Only the final HTTP response may authorize a presentation cache.
    if(line.rfind("HTTP/",0)==0){
        x.homeBackend.clear();x.homeRecordingScope.clear();
        x.sawHomeBackend=false;x.sawHomeRecordingScope=false;
    }
    const auto col = line.find(':');
    if (col == std::string::npos) return count;
    const std::string name = line.substr(0, col);
    if (name.size() == 4 && strncasecmp(name.c_str(), "ETag", 4) == 0) {
        const std::string value = headerTrim(line.substr(col + 1));
        if (value.size() <= 256 && value.find_first_of("\r\n") == std::string::npos)
            x.etag = value;
    } else if (strcasecmp(name.c_str(), "Server-Timing") == 0 && x.timing) {
        if(x.serverTiming.size()+count<=8192)x.serverTiming+=","+headerTrim(line.substr(col+1));
    } else if (strcasecmp(name.c_str(), "X-VDR-Suite-Home-Backend") == 0 ||
               strcasecmp(name.c_str(), "X-VDR-Suite-Home-Recording-Scope") == 0) {
        const bool backend=strcasecmp(name.c_str(), "X-VDR-Suite-Home-Backend")==0;
        auto &seen=backend?x.sawHomeBackend:x.sawHomeRecordingScope;
        auto &value=backend?x.homeBackend:x.homeRecordingScope;
        const auto candidate=headerTrim(line.substr(col+1));
        if(seen||candidate.size()>128||candidate.find_first_of("\r\n")!=std::string::npos)
            value.clear();
        else value=candidate;
        seen=true;
    } else if (strcasecmp(name.c_str(), "Cache-Control") == 0) {
        x.cacheControl += "," + headerTrim(line.substr(col+1));
    } else if (name.size() == 10 &&
               strncasecmp(name.c_str(), "Set-Cookie", 10) == 0) {
        const std::string value = headerTrim(line.substr(col + 1));
        const auto semicolon = value.find(';');
        const std::string pair = value.substr(0, semicolon);
        if (pair.compare(0, 18, "vdr_suite_session=") == 0 &&
            pair.size() > 18 && pair.size() <= 1024 &&
            pair.find_first_of("\r\n\t ;") == std::string::npos)
            x.cookie = pair;
    }
    return count;
}

// Log only numeric timings from known Core metrics, never response headers,
 // URL parameters or credentials. Convert decimal milliseconds to microseconds.
long long serverTimingUs(const std::string &value,const char *label){
    const std::string key=std::string(label)+";dur=";
    const auto pos=value.find(key);
    if(pos==std::string::npos)return -1;
    long long whole=0,frac=0;int digits=0;bool point=false,any=false;
    for(size_t i=pos+key.size();i<value.size();++i){
        const char ch=value[i];
        if(ch==','||ch==';'||ch==' '||ch=='\t')break;
        if(ch=='.'&&!point){point=true;continue;}
        if(ch<'0'||ch>'9')return -1;
        any=true;
        if(!point){whole=whole*10+(ch-'0');if(whole>3600000)return -1;}
        else if(digits<3){frac=frac*10+(ch-'0');++digits;}
    }
    if(!any)return -1;
    while(digits++<3)frac*=10;
    return whole*1000+frac;
}
const char *homeHttpRoute(const std::string &path,bool image){
    if(path.rfind("/api/v1/recordings/",0)==0)return image?"recording_artwork":"recording_detail";
    if(path.rfind("/api/v1/genres/recordings",0)==0)return "genre_recordings";
    if(path.rfind("/api/v1/genres",0)==0)return "genres";
    if(path.rfind("/api/v1/recordings",0)==0)return "recording_list";
    if(path.rfind("/api/v1/recording-playback-sessions/",0)==0)return "recording_history";
    if(path.rfind("/api/v1/addons/music/",0)==0)return image?"music_artwork":"music";
    if(path.rfind("/api/v1/epg",0)==0)return image?"epg_artwork":"epg";
    return image?"other_artwork":"other_api";
}
CoreStatus toStatus(long http, const std::string &error,
                    const std::string &body) {
    CoreStatus result;
    result.http = http;
    result.ok = http >= 200 && http < 300 && error.empty();
    if (result.ok) return result;
    if (!error.empty()) { result.message = error; return result; }
    const auto obj = parse(body);
    std::string code = stringOf(obj.get(), "code");
    if (code.empty()) {
        json_object *problem = field(obj.get(), "error");
        code = json_object_is_type(problem, json_type_object)
               ? stringOf(problem, "code") :
               json_object_is_type(problem, json_type_string)
               ? json_object_get_string(problem) : "";
    }
    result.message = code.empty()
        ? "Core-Antwort HTTP " + std::to_string(http) : code;
    return result;
}
bool parseItems(const std::string &body, std::vector<CoreItem> &items,
                const char *idName) {
    auto root = parse(body);
    json_object *array = field(root.get(), "items");
    if (!json_object_is_type(array, json_type_array)) return false;
    std::vector<CoreItem> next;
    const size_t n = json_object_array_length(array);
    if (n > 100U) return false;
    for (size_t i = 0; i < n; ++i) {
        json_object *entry = json_object_array_get_idx(array, i);
        CoreItem item;
        item.id = stringOf(entry, idName);
        item.name = stringOf(entry, "displayName");
        if (item.name.empty()) item.name = stringOf(entry, "name");
        item.active = boolOf(entry, "active");
        item.revoked = boolOf(entry, "revoked");
        if (!safeId(item.id)) return false;
        if (item.name.empty()) item.name = item.id;
        next.push_back(std::move(item));
    }
    items.swap(next); // failed reads preserve the previous successful listing
    return true;
}
std::string queryEncode(const std::string &value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            result.push_back(char(c));
        else {
            result.push_back('%');
            result.push_back(hex[c >> 4]);
            result.push_back(hex[c & 15]);
        }
    }
    return result;
}
std::string searchImage(json_object *entry, const char *key) {
    auto *image = field(entry, key);
    return boolOf(image, "available") ? stringOf(image, "url") : "";
}
bool validPublicArtworkId(const std::string &id) {
    return id.size()==32&&id.find_first_not_of("0123456789abcdef")==std::string::npos;
}
bool validSeriesCoverArtworkId(const std::string &id) {
    return id.rfind("sc1_",0)==0&&validPublicArtworkId(id.substr(4));
}
CoreSearchRecording readSearchRecording(json_object *entry) {
    CoreSearchRecording row;
    row.id = stringOf(entry, "id");
    if (row.id.empty()) row.id = stringOf(entry,"recordingId");
    row.backendId = stringOf(entry, "backendId");
    row.nativeId = stringOf(entry, "backendNativeId");
    row.title = stringOf(entry, "title");
    row.subtitle = stringOf(entry, "subtitle");
    row.startTime = stringOf(entry, "startTime");
    row.person = stringOf(entry, "matchedPerson");
    row.role = stringOf(entry, "matchedRole");
    row.matchReason = stringOf(entry, "matchReason");
    row.personKey = stringOf(entry, "personKey");
    row.artworkUrl = searchImage(entry, "artwork");
    row.description=stringOf(entry,"description");
    const auto id=stringOf(entry,"preferredArtworkId");
    if(validPublicArtworkId(id))row.preferredArtworkId=id;
    row.artworkAvailable=boolOf(entry,"artworkAvailable");
    auto *portrait=field(entry,"personPortrait");
    const auto portraitRecording=stringOf(portrait,"recordingId"),portraitAsset=stringOf(portrait,"artworkId");
    if(portraitRecording.rfind("rec_",0)==0&&validPublicArtworkId(portraitRecording.substr(4))&&validPublicArtworkId(portraitAsset)){
        row.portraitRecordingId=portraitRecording;row.portraitArtworkId=portraitAsset;
    }
    auto *metadata = field(entry, "metadata");
    auto *presentation = field(metadata, "presentation");
    const auto title = stringOf(presentation, "title");
    const auto subtitle = stringOf(presentation, "subtitle");
    if (!title.empty()) {row.title=title;row.canonicalTitle=true;}
    if (!subtitle.empty()) row.subtitle = subtitle;
    if (row.artworkUrl.empty())
        row.artworkUrl = stringOf(field(metadata, "artwork"), "preferredUrl");
    // Public-v1 compact card presentation is the Core's canonical title.
    auto *card=field(entry,"cardMetadata");
    const auto cardTitle=stringOf(card,"title");
    const auto episode=stringOf(card,"episodeName");
    if(!cardTitle.empty()){row.title=cardTitle;row.canonicalTitle=true;}
    if(!episode.empty())row.subtitle=episode;
    return row;
}
bool parsePersonSearch(const std::string &body, CorePersonSearch &output) {
    auto root = parse(body);
    auto *matches = field(root.get(), "matches");
    if (!json_object_is_type(matches, json_type_array)) return false;
    CorePersonSearch next;
    next.total = integerOf(root.get(), "totalCount");
    next.limit = int(integerOf(root.get(), "limit"));
    next.offset = int(integerOf(root.get(), "offset"));
    if (next.total < 0 || next.limit < 0 || next.offset < 0) return false;
    for (size_t i = 0; i < json_object_array_length(matches); ++i) {
        auto *entry = json_object_array_get_idx(matches, i);
        auto *recording = field(entry, "recording");
        if (!json_object_is_type(recording, json_type_object)) continue;
        auto row = readSearchRecording(recording);
        auto *person = field(entry, "person");
        row.person = stringOf(person, "originalName");
        row.role = stringOf(person, "role");
        row.character = stringOf(person, "characterName");
        next.recordings.push_back(std::move(row));
    }
    output = std::move(next);
    return true;
}
bool parseGlobalSearch(const std::string &body, CoreGlobalSearch &output) {
    auto root = parse(body);
    auto *recordings = field(root.get(), "recordings");
    auto *epg = field(root.get(), "epg");
    auto *people = field(root.get(), "people");
    if (!json_object_is_type(recordings, json_type_array) ||
        !json_object_is_type(epg, json_type_array) ||
        !json_object_is_type(people, json_type_array)) return false;
    CoreGlobalSearch next;
    next.query = stringOf(root.get(), "query");
    next.backendId = stringOf(root.get(), "backendId");
    next.status = stringOf(root.get(), "status");
    next.limit = int(integerOf(root.get(), "limit"));
    next.offset = int(integerOf(root.get(), "offset"));
    next.recordingTotal = integerOf(root.get(), "recordingTotal");
    next.epgTotal = integerOf(root.get(), "epgTotal");
    next.recordingHasMore = boolOf(root.get(), "recordingHasMore");
    next.epgHasMore = boolOf(root.get(), "epgHasMore");
    if (next.limit < 0 || next.offset < 0 || next.recordingTotal < 0 || next.epgTotal < 0)
        return false;
    for (size_t i = 0; i < json_object_array_length(recordings); ++i)
        next.recordings.push_back(readSearchRecording(json_object_array_get_idx(recordings, i)));
    for (size_t i = 0; i < json_object_array_length(epg); ++i) {
        auto *entry = json_object_array_get_idx(epg, i);
        CoreSearchEvent row;
        row.eventId = stringOf(entry, "eventId");
        row.backendId = stringOf(entry, "backendId");
        row.channelId = stringOf(entry, "channelId");
        row.channelName = stringOf(entry, "channelName");
        row.title = stringOf(entry, "title");
        row.subtitle = stringOf(entry, "subtitle");
        row.description = stringOf(entry, "description");
        row.startTime = stringOf(entry, "startTime");
        row.endTime = stringOf(entry, "endTime");
        row.person = stringOf(entry, "matchedPerson");
        row.role = stringOf(entry, "matchedRole");
        row.matchReason = stringOf(entry, "matchReason");
    row.personKey = stringOf(entry, "personKey");
        row.artworkUrl = searchImage(entry, "artwork");
        next.epg.push_back(std::move(row));
    }
    for (size_t i = 0; i < json_object_array_length(people); ++i) {
        auto *entry = json_object_array_get_idx(people, i);
        CoreSearchPerson row;
        row.name = stringOf(entry, "name");
        row.role = stringOf(entry, "role");
        row.imageUrl = searchImage(entry, "image");
        row.recordingCount = integerOf(entry, "recordingCount", 0);
        row.epgCount = integerOf(entry, "epgCount", 0);
        next.people.push_back(std::move(row));
    }
    output = std::move(next);
    return true;
}

json_object *homeArray(json_object *root,const char *name) {
    auto *array=field(root,name);
    if(!json_object_is_type(array,json_type_array)) array=field(root,"items");
    return json_object_is_type(array,json_type_array)?array:nullptr;
}
CoreHomeCard homeRecording(json_object *rec) {
    CoreHomeCard card;
    card.recording=readSearchRecording(rec);
    card.key=card.recording.id;
    card.title=card.recording.title;
    card.subtitle=card.recording.subtitle;
    card.posterUrl=stringOf(field(field(rec,"metadata"),"presentation"),"posterUrl");
    return card;
}
bool parseHomePage(const std::string &body,const std::string &backend,HomeKind kind,
                   const std::string &key,int offset,CoreHomePage &output) {
    auto root=parse(body); if(!root)return false;
    CoreHomePage page;
    auto append=[&](CoreHomeCard card){
        if(card.recording.backendId.empty())card.recording.backendId=backend;
        if(card.recording.backendId!=backend || card.key.empty())return;
        if(std::none_of(page.cards.begin(),page.cards.end(),[&](const CoreHomeCard &c){
            return c.kind==card.kind&&c.key==card.key;}))page.cards.push_back(std::move(card));
    };
    if(kind==HomeKind::Continue||kind==HomeKind::Recent) {
        auto *items=homeArray(root.get(),"items");if(!items)return false;
        for(size_t i=0;i<json_object_array_length(items);++i){
            auto *item=json_object_array_get_idx(items,i);
            auto card=homeRecording(field(item,"recording"));
            if(card.recording.id.empty()) card.recording.id=stringOf(item,"recordingId");
            if(card.recording.nativeId.empty())card.recording.nativeId=stringOf(item,"backendNativeId");
            if(card.recording.backendId.empty())card.recording.backendId=stringOf(item,"backendId");
            const auto title=stringOf(item,"title"); if(!title.empty())card.title=title;
            const auto subtitle=stringOf(item,"subtitle");if(!subtitle.empty())card.subtitle=subtitle;
            const auto poster=stringOf(item,"posterUrl");if(!poster.empty())card.posterUrl=poster;
            card.key=card.recording.id;
            if(kind==HomeKind::Continue) {
                card.position=integerOf(item,"resumePositionSeconds",0);
                if(boolOf(item,"durationKnown"))card.duration=integerOf(item,"durationSeconds",0);
                if(card.position<=0||(card.duration>0&&card.position>=card.duration))continue;
            }else{
                if(boolOf(item,"positionKnown"))card.position=integerOf(item,"positionSeconds",0);
                card.completed=boolOf(item,"completionKnown")&&boolOf(item,"completed");
            }
            append(std::move(card));
        }
        page.total=page.cards.size();
    }else if(kind==HomeKind::Genres){
        auto *items=homeArray(root.get(),"genres");if(!items)return false;
        for(size_t i=0;i<json_object_array_length(items);++i){
            auto *item=json_object_array_get_idx(items,i);
            CoreHomeCard card;card.kind=CoreHomeCard::Kind::Genre;
            card.key=stringOf(item,"id");card.title=stringOf(item,"label");
            if(card.title.empty())card.title=stringOf(item,"labelDe");
            if(card.title.empty())card.title=card.key;
            card.count=integerOf(item,"count",0);
            if(!card.key.empty()&&card.count>0){card.subtitle=std::to_string(card.count)+" Aufnahmen";page.cards.push_back(std::move(card));}
        }
        page.total=page.cards.size();
    }else if(kind==HomeKind::Folders||kind==HomeKind::Root){
        auto *folders=field(root.get(),"folders"), *records=field(root.get(),"recordings");
        if(!json_object_is_type(folders,json_type_array)||!json_object_is_type(records,json_type_array))return false;
        const auto n=json_object_array_length(records);
        const auto total=integerOf(root.get(),"recordingCount",n);
        if(offset==0){
            std::vector<CoreHomeCard> leaves;
            for(size_t i=0;i<json_object_array_length(folders);++i){
                auto *folder=json_object_array_get_idx(folders,i);
                if(boolOf(folder,"singleRecordingLeaf")){
                    auto card=homeRecording(field(folder,"singleRecording"));
                    if(!card.key.empty()&&std::none_of(leaves.begin(),leaves.end(),[&](const CoreHomeCard &c){return c.key==card.key;}))leaves.push_back(std::move(card));
                    continue;
                }
                if(kind==HomeKind::Root)continue;
                CoreHomeCard card;card.kind=CoreHomeCard::Kind::Folder;
                card.key=stringOf(folder,"path");card.title=stringOf(folder,"name");
                if(card.title.empty())card.title=card.key;
                card.count=integerOf(folder,"recordingCount",0);
                card.subtitle=std::to_string(card.count)+" Aufnahmen";
                if(!card.key.empty())page.cards.push_back(std::move(card));
            }
            if(kind==HomeKind::Folders&&key.empty()){
                // The Web root rail groups direct recordings and embedded leaves.
                // Count duplicate leaves only once within the returned page.
                const auto additional=std::count_if(leaves.begin(),leaves.end(),[&](const CoreHomeCard &leaf){
                    for(size_t i=0;i<n;++i)
                        if(homeRecording(json_object_array_get_idx(records,i)).key==leaf.key)return false;
                    return true;
                });
                if(total+additional>0){
                    CoreHomeCard card;card.kind=CoreHomeCard::Kind::Root;card.key="root";
                    card.title="Hauptverzeichnis";card.count=total+additional;
                    card.subtitle=std::to_string(card.count)+" Aufnahmen";
                    page.cards.insert(page.cards.begin(),std::move(card));
                }
                page.total=page.cards.size();output=std::move(page);return true;
            }
            for(auto &card:leaves)append(std::move(card));
        }
        for(size_t i=0;i<n;++i)append(homeRecording(json_object_array_get_idx(records,i)));
        page.total=total;
        page.nextOffset=offset+int(n);page.hasMore=n>0&&page.nextOffset<total;
    }else{
        auto *items=homeArray(root.get(),"recordings");if(!items)return false;
        const auto n=json_object_array_length(items);
        for(size_t i=0;i<n;++i) {
            auto *item=json_object_array_get_idx(items,i);auto card=homeRecording(item);
            if(kind==HomeKind::Movies){
                auto *provider=field(field(item,"metadata"),"provider");
                auto date=stringOf(provider,"releaseDate");
                if(stringOf(provider,"contentKind")!="movie"||date.size()<4)continue;
                card.subtitle=date.substr(0,4);
            }
            append(std::move(card));
        }
        page.nextOffset=offset+int(n);
        page.total=integerOf(root.get(),"total",integerOf(root.get(),"totalCount",page.nextOffset));
        page.hasMore=n>0&&(boolOf(root.get(),"hasMore")||page.nextOffset<page.total);
    }
    output=std::move(page);return true;
}

bool parseAddon(const std::string &body, CoreAddon &state) {
    auto root = parse(body);
    if (!root || !field(root.get(), "desiredEnabled") ||
        !field(root.get(), "revision")) return false;
    CoreAddon result;
    result.backendId = stringOf(root.get(), "backendId");
    result.enabled = boolOf(root.get(), "desiredEnabled");
    result.revision = integerOf(root.get(), "revision");
    if (!safeId(result.backendId) || result.revision < 0) return false;
    state = std::move(result);
    return true;
}
bool parseEncoding(const std::string &body, CoreEncoding &state) {
    auto root = parse(body);
    if (!root) return false;
    CoreEncoding result;
    result.backendId = stringOf(root.get(), "backendId");
    result.revision = stringOf(root.get(), "revision");
    result.importCrf = int(integerOf(root.get(), "importCrf"));
    result.shrinkCrf = int(integerOf(root.get(), "shrinkCrf"));
    result.importPreset = stringOf(root.get(), "importPreset");
    result.shrinkPreset = stringOf(root.get(), "shrinkPreset");
    if (!safeId(result.backendId) || result.revision.size() != 16 ||
        result.revision.find_first_not_of("0123456789abcdef") != std::string::npos ||
        result.importCrf < 0 || result.importCrf > 51 ||
        result.shrinkCrf < 0 || result.shrinkCrf > 51 ||
        result.importPreset.empty() || result.shrinkPreset.empty()) return false;
    state = std::move(result);
    return true;
}
std::string encodeBody(const std::vector<std::pair<std::string, std::string>> &strings,
                       const std::vector<std::pair<std::string, bool>> &flags,
                       const std::vector<std::pair<std::string, std::int64_t>> &numbers = {}) {
    json_object *root = json_object_new_object();
    if (!root) return {};
    for (const auto &entry : strings)
        json_object_object_add(root, entry.first.c_str(),
                               json_object_new_string(entry.second.c_str()));
    for (const auto &entry : flags)
        json_object_object_add(root, entry.first.c_str(),
                               json_object_new_boolean(entry.second));
    for (const auto &entry : numbers)
        json_object_object_add(root, entry.first.c_str(),
                               json_object_new_int64(entry.second));
    std::string output = jsonText(root);
    json_object_put(root);
    return output;
}

} // namespace

CoreAdminClient::CoreAdminClient(std::string origin) { setOrigin(origin); }
CoreAdminClient::CoreAdminClient(std::string origin,std::string localSocket)
    : localSocket_(std::move(localSocket)) {
    setOrigin(origin);
}
CoreAdminClient::~CoreAdminClient() { logout(); resetTransport(); }
void CoreAdminClient::resetTransport() {
    if(requestHandle_)curl_easy_cleanup(static_cast<CURL*>(requestHandle_));
    requestHandle_=nullptr;
}

void CoreAdminClient::setOrigin(const std::string &value) {
    if (!localSocket_.empty()) {
        origin_ = "http://localhost";
        return;
    }
    if (origin_ != value) { logout(); forgetDevice(); resetTransport(); }
    origin_ = safeOrigin(value) ? value : "";
    if (origin_.empty()) {
        last_.ok = false;
        last_.message = "Core-URL ungültig (HTTP/HTTPS erwartet)";
    }
}

CoreAdminClient::Reply CoreAdminClient::request(
    const std::string &verb, const std::string &path, const std::string &body,
    const std::string &etag, const std::string &username, const std::string &password,
    const std::string &pairingToken, bool anonymous, bool image)
{
    Reply reply;
    if (!localSocket_.empty() && (!username.empty() || !sessionCookie_.empty())) {
        reply.error = "Lokaler Core-Transport verwendet keine Browser-Anmeldung";
        return reply;
    }
    if (origin_.empty() || path.empty() || path[0] != '/' ||
        path.find('\r') != std::string::npos ||
        path.find('\n') != std::string::npos) {
        reply.error = "Ungültige Core-URL";
        return reply;
    }
    initializeCurl();
    if(!requestHandle_)requestHandle_=curl_easy_init();
    CURL *curl=static_cast<CURL*>(requestHandle_);
    if (!curl) { reply.error = "HTTP-Client nicht verfügbar"; return reply; }
    // Reset request-specific headers, method and authentication; retain only the connection pool.
    curl_easy_reset(curl);
    struct curl_slist *headers = nullptr;
    Transfer receive;
    receive.timing=homeTraceEnabled();
    if(image)receive.limit=32U*1024U*1024U;
    const std::string url = origin_ + path;
    headers = curl_slist_append(headers, image?"Accept: image/png, image/jpeg, image/webp":"Accept: application/json");
    if(!image)headers = curl_slist_append(headers, "Cache-Control: no-store");
    if (!localSocket_.empty()) {
        // The local Core transport uses kernel peer credentials, never a
        // client-supplied identity header or the browser's credentials.
        curl_easy_setopt(curl, CURLOPT_UNIX_SOCKET_PATH, localSocket_.c_str());
        curl_easy_setopt(curl, CURLOPT_PROXY, "");
    } else if (anonymous) {
        if (!pairingToken.empty()) {
            const std::string header = "X-VDR-Suite-Pairing-Token: " + pairingToken;
            headers = curl_slist_append(headers, header.c_str());
        }
    } else if (!device_.credentialId.empty() &&
               (path == "/api/v1" || path.compare(0, 8, "/api/v1/") == 0)) {
        const std::string header = "Authorization: VDR-Suite-Device " +
            device_.credentialId + "." + device_.secret;
        headers = curl_slist_append(headers, header.c_str());
    } else if (!username.empty()) {
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
        curl_easy_setopt(curl, CURLOPT_USERNAME, username.c_str());
        curl_easy_setopt(curl, CURLOPT_PASSWORD, password.c_str());
    } else if (!sessionCookie_.empty()) {
        const std::string header = "Cookie: " + sessionCookie_;
        headers = curl_slist_append(headers, header.c_str());
    }
    if (verb == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, long(body.size()));
        if (!username.empty()) {
            // Login is a bodyless POST authenticated by Human Basic.
        } else {
            if (!anonymous || !body.empty())
                headers = curl_slist_append(headers, "Content-Type: application/json");
            else
                headers = curl_slist_append(headers, "Content-Type:");
            if (!anonymous && !csrf_.empty()) {
                const std::string csrf = "X-CSRF-Token: " + csrf_;
                headers = curl_slist_append(headers, csrf.c_str());
            }
            if (!etag.empty()) {
                const std::string match = "If-Match: " + etag;
                headers = curl_slist_append(headers, match.c_str());
            }
        }
    }
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receiveBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &receive);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, receiveHeader);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &receive);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1200L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
#if LIBCURL_VERSION_NUM >= 0x075500 // 7.85.0
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    const auto began=std::chrono::steady_clock::now();
    if(dispatchCancel){
        curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
        curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,+[](void *p,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{
            return static_cast<const std::atomic<bool>*>(p)->load()?1:0;
        });
        curl_easy_setopt(curl,CURLOPT_XFERINFODATA,const_cast<std::atomic<bool>*>(dispatchCancel));
    }
    homeTrace(image?"image_http_begin":"api_begin");
    const CURLcode code = dispatchCancelled()?CURLE_ABORTED_BY_CALLBACK:curl_easy_perform(curl);
    homeTrace(image?"image_http_end":"api_end");
    reportSlow("HTTP",image?"artwork":"api",began,1000000);
    const auto elapsed=slowUs(began);
    ++homePerf.http;homePerf.httpBytes+=receive.body.size();
    homePerf.httpUs+=elapsed;
    if(image)++homePerf.imageRequests;else ++homePerf.apiRequests;
    long connections=0;curl_easy_getinfo(curl,CURLINFO_NUM_CONNECTS,&connections);
    if(connections>0)homePerf.connections+=connections;
    if (code != CURLE_OK)
        reply.error = receive.tooLarge ? "Core-Antwort zu groß" :
                        "Core-HTTP-Verbindung fehlgeschlagen";
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &reply.http);
    if(receive.timing&&homeTraceEnabled()){
        double connect=0,firstByte=0;
        curl_easy_getinfo(curl,CURLINFO_CONNECT_TIME,&connect);
        curl_easy_getinfo(curl,CURLINFO_STARTTRANSFER_TIME,&firstByte);
        syslog(LOG_INFO,"suiteosd: HOME_HTTP run=%llu id=%llu ns=%lld route=%s duration_us=%lld connect_us=%.0f ttfb_us=%.0f http=%ld curl=%d read_us=%lld preview_us=%lld queue_us=%lld core_receive_us=%lld core_handler_us=%lld history_lease_us=%lld history_cache_us=%lld history_binding_us=%lld history_project_us=%lld history_admission_us=%lld",
            homeTraceRun,dispatchId,static_cast<long long>(monotonicNs()),homeHttpRoute(path,image),elapsed,
            connect*1000000,firstByte*1000000,reply.http,int(code),
            serverTimingUs(receive.serverTiming,"artwork-read"),serverTimingUs(receive.serverTiming,"artwork-preview"),
            serverTimingUs(receive.serverTiming,"artwork-queue"),
            serverTimingUs(receive.serverTiming,"core-receive"),serverTimingUs(receive.serverTiming,"core-handler"),
            serverTimingUs(receive.serverTiming,"history-lease"),serverTimingUs(receive.serverTiming,"history-cache"),
            serverTimingUs(receive.serverTiming,"history-binding"),serverTimingUs(receive.serverTiming,"history-project"),
            serverTimingUs(receive.serverTiming,"history-admission"));
    }
    if(elapsed>=1000000){
        double connect=0,firstByte=0;
        curl_easy_getinfo(curl,CURLINFO_CONNECT_TIME,&connect);
        curl_easy_getinfo(curl,CURLINFO_STARTTRANSFER_TIME,&firstByte);
        // Fixed categories only: no URL, credentials, recording or response body.
        syslog(LOG_WARNING,"suiteosd: SUITEOSD_SLOW_HTTP_PHASE stage=%s duration_us=%lld connect_us=%.0f ttfb_us=%.0f http=%ld curl=%d new_connections=%ld",
            image?"artwork":"api",elapsed,connect*1000000,firstByte*1000000,reply.http,int(code),connections);
    }
    reply.body = std::move(receive.body);
    reply.etag = std::move(receive.etag);
    reply.cookie = std::move(receive.cookie);
    reply.cacheControl=std::move(receive.cacheControl);
    reply.homeBackend=std::move(receive.homeBackend);
    reply.homeRecordingScope=std::move(receive.homeRecordingScope);
    curl_easy_reset(curl);
    curl_slist_free_all(headers);
    return reply;
}

CoreStatus CoreAdminClient::status(const Reply &reply) {
    last_ = toStatus(reply.http, reply.error, reply.body);
    if (reply.http == 401) {
        sessionCookie_.clear();
        csrf_.clear();
    }
    return last_;
}
std::string CoreAdminClient::idPath(const std::string &id) {
    return safeId(id) ? id : "";
}

CoreStatus CoreAdminClient::login(const std::string &username,
                                  const std::string &password) {
    forgetDevice();
    sessionCookie_.clear();
    csrf_.clear();
    if (username.empty() || username.size() > 128 ||
        username.find(':') != std::string::npos || password.empty() ||
        password.size() > 1024) {
        last_ = {false, 0, "Benutzername oder Passwort ungültig"};
        return last_;
    }
    const Reply r = request("POST", "/api/security/browser-sessions", "", "",
                            username, password);
    const CoreStatus result = status(r);
    if (!result.ok) return result;
    const auto root = parse(r.body);
    const std::string token = stringOf(root.get(), "csrfToken");
    if (r.cookie.empty() || token.empty() || token.size() > 1024 ||
        token.find_first_of("\r\n") != std::string::npos) {
        last_ = {false, r.http, "Browser-Sitzung unvollständig"};
        return last_;
    }
    sessionCookie_ = r.cookie;
    csrf_ = token;
    return last_;
}

void CoreAdminClient::logout() {
    if (!sessionCookie_.empty() && !csrf_.empty())
        (void)request("POST", "/api/security/browser-sessions/logout", "{}");
    csrf_.clear();
    sessionCookie_.clear();
}

namespace {
bool wireSecret(const std::string &value) {
    return !value.empty() && value.size() <= 1024 &&
        std::all_of(value.begin(), value.end(), [](unsigned char c) {
            return c > 32 && c < 127;
        });
}
}
namespace {
constexpr size_t kProfileFileLimit = 256U * 1024U;
Document readProfiles(const std::string &path) {
    if (path.empty()) return Document(nullptr,&json_object_put);
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        if (errno == ENOENT)
            return Document(json_object_new_object(),&json_object_put);
        return Document(nullptr,&json_object_put);
    }
    struct stat st{};
    if (fstat(fd,&st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != geteuid() || (st.st_mode & 077) != 0 ||
        st.st_size < 0 || size_t(st.st_size) > kProfileFileLimit) {
        close(fd);
        return Document(nullptr,&json_object_put);
    }
    std::string bytes;
    char buffer[4096];
    bool ok = true;
    for (;;) {
        const auto n = read(fd,buffer,sizeof(buffer));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || (n > 0 && bytes.size()+size_t(n)>kProfileFileLimit)) {
            ok = false; break;
        }
        if (!n) break;
        bytes.append(buffer,size_t(n));
    }
    close(fd);
    return ok ? parse(bytes) : Document(nullptr,&json_object_put);
}
bool writeProfiles(const std::string &path,json_object *root) {
    const std::string bytes = jsonText(root);
    if (bytes.size() > kProfileFileLimit) return false;
    std::string temp = path + ".XXXXXX";
    const int fd = mkstemp(&temp[0]); // mode 0600; same directory for atomic rename
    if (fd < 0) return false;
    size_t offset = 0;
    while (offset < bytes.size()) {
        const auto n = write(fd,bytes.data()+offset,bytes.size()-offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        offset += size_t(n);
    }
    bool ok = offset == bytes.size() && fsync(fd) == 0;
    if (close(fd) != 0) ok = false;
    if (ok) ok = rename(temp.c_str(),path.c_str()) == 0;
    if (!ok) unlink(temp.c_str());
    return ok;
}
bool validDevice(const DeviceCredential &c) {
    return safeOrigin(c.origin) && safeId(c.deviceId) &&
           safeId(c.credentialId) && wireSecret(c.secret);
}
}
bool loadDeviceProfile(const std::string &path,const std::string &origin,
                       DeviceCredential &credential) {
    auto root = readProfiles(path);
    auto *item = field(root.get(),origin.c_str());
    DeviceCredential next{origin,stringOf(item,"deviceId"),
        stringOf(item,"credentialId"),stringOf(item,"secret")};
    if (!validDevice(next)) return false;
    credential = std::move(next);
    return true;
}
bool saveDeviceProfile(const std::string &path,const DeviceCredential &credential) {
    if (!validDevice(credential)) return false;
    auto root = readProfiles(path);
    if (!root) return false;
    auto *item = json_object_new_object();
    if (!item) return false;
    json_object_object_add(item,"deviceId",json_object_new_string(credential.deviceId.c_str()));
    json_object_object_add(item,"credentialId",json_object_new_string(credential.credentialId.c_str()));
    json_object_object_add(item,"secret",json_object_new_string(credential.secret.c_str()));
    json_object_object_add(root.get(),credential.origin.c_str(),item);
    return writeProfiles(path,root.get());
}
bool removeDeviceProfile(const std::string &path,const std::string &origin) {
    auto root = readProfiles(path);
    if (!root) return false;
    if (!field(root.get(),origin.c_str())) return true;
    json_object_object_del(root.get(),origin.c_str());
    return writeProfiles(path,root.get());
}

CoreStatus CoreAdminClient::beginPairing(const std::string &name,
        const std::string &version, DevicePairing &pairing) {
    const auto r = request("POST", "/api/v1/device-pairings",
        encodeBody({{"displayName", name}, {"clientKind", "suiteosd"},
                    {"appVersion", version}}, {}), "", "", "", "", true);
    if (!status(r).ok) return last_;
    const auto root = parse(r.body);
    DevicePairing next{origin_, stringOf(root.get(),"pairingRequestId"),
        stringOf(root.get(),"userCode"), stringOf(root.get(),"pairingToken"),
        stringOf(root.get(),"status")};
    if (r.http != 201 || !safeId(next.requestId) || next.userCode.empty() ||
        !wireSecret(next.token) || next.state != "pending")
        return (last_ = {false,r.http,"Kopplungsantwort unvollständig"});
    readPairingTiming(root.get(),next);
    pairing = std::move(next);
    return last_;
}
CoreStatus CoreAdminClient::readPairing(DevicePairing &pairing) {
    if (pairing.origin != origin_ || !safeId(pairing.requestId) ||
        !wireSecret(pairing.token))
        return (last_ = {false,0,"Keine gültige Kopplungsanfrage für diesen Server"});
    const auto r = request("GET", "/api/v1/device-pairings/" + pairing.requestId,
        "", "", "", "", pairing.token, true);
    if (!status(r).ok) return last_;
    const auto root = parse(r.body);
    const auto state = stringOf(root.get(),"status");
    if (state != "pending" && state != "approved" && state != "rejected")
        return (last_ = {false,r.http,"Ungültiger Kopplungsstatus"});
    pairing.state = state;
    readPairingTiming(root.get(),pairing);
    return last_;
}
CoreStatus CoreAdminClient::issuePairing(DevicePairing &pairing,
        DeviceCredential &credential) {
    if (pairing.origin != origin_ || pairing.state != "approved" ||
        !safeId(pairing.requestId) || !wireSecret(pairing.token))
        return (last_ = {false,0,"Kopplung noch nicht bestätigt"});
    // Issuance is a one-shot mutation; never automatically retry even after
    // transport failure. A lost response requires a new pairing request.
    const auto approvedId = pairing.requestId;
    const auto token = std::move(pairing.token);
    pairing = {};
    const auto r = request("POST", "/api/v1/device-pairings/" +
        approvedId + "/credential", "", "", "", "", token, true);
    if (!status(r).ok) return last_;
    const auto root = parse(r.body);
    DeviceCredential next{origin_, stringOf(root.get(),"deviceId"),
        stringOf(root.get(),"credentialId"), stringOf(root.get(),"credentialSecret")};
    if (r.http != 201 || !safeId(next.deviceId) || !safeId(next.credentialId) ||
        !wireSecret(next.secret))
        return (last_ = {false,r.http,"Geräteberechtigung unvollständig"});
    credential = std::move(next);
    return last_;
}
CoreStatus CoreAdminClient::completePairing(DevicePairing &pairing,DeviceCredential &issued,
                                           const std::string &profilePath) {
    // A consumed bootstrap request is not an unpaired device. Reuse the
    // saved exact-origin credential for all subsequent status checks.
    if(issued.secret.empty() && pairing.requestId.empty() && pairing.token.empty()){
        DeviceCredential saved;
        if(!loadDeviceProfile(profilePath,origin_,saved)||!setDeviceCredential(saved))
            return {false,0,"Keine gespeicherte Kopplung für diesen Server"};
        const auto verified=testDevice();
        return verified.ok?CoreStatus{true,200,"Erfolgreich gekoppelt"}:verified;
    }
    if(issued.secret.empty()){
        const auto result=readPairing(pairing);
        if(!result.ok){
            // Terminal bootstrap outcomes must not start another issuance or continue polling.
            if(result.http==401||result.http==404||result.http==409||result.http==410)pairing={};
            return result;
        }
        if(pairing.state=="pending")return {true,200,"Warte auf Freigabe im Webfrontend"};
        if(pairing.state=="rejected"){
            pairing={};
            return {false,200,"Kopplung abgelehnt"};
        }
        const auto resultIssue=issuePairing(pairing,issued);
        if(!resultIssue.ok)return resultIssue; // no repeat of one-shot POST
    }
    if(issued.origin!=origin_)return {false,0,"Berechtigung gehört zu einem anderen Server"};
    if(!saveDeviceProfile(profilePath,issued))
        return {false,0,"Speichern fehlgeschlagen – Kopplung abschließen erneut wählen"};
    setDeviceCredential(issued);
    issued={};
    const auto verified=testDevice();
    return verified.ok?CoreStatus{true,201,"Erfolgreich gekoppelt"}:
        CoreStatus{true,201,"Kopplung gespeichert – Verbindungstest: "+verified.message};
}
bool CoreAdminClient::setDeviceCredential(const DeviceCredential &credential) {
    if (!localSocket_.empty() || credential.origin != origin_ ||
        !safeId(credential.deviceId) || !safeId(credential.credentialId) ||
        !wireSecret(credential.secret)) return false;
    logout();
    device_ = credential;
    compactNativeMatchUnsupported_=false;
    return true;
}
CoreStatus CoreAdminClient::testDevice() {
    if (device_.credentialId.empty())
        return (last_ = {false,0,"Gerät nicht gekoppelt"});
    const auto r = request("GET","/api/v1");
    if (!status(r).ok) return last_;
    const auto root = parse(r.body);
    if (!boolOf(field(root.get(),"authentication"),"authenticated"))
        return (last_ = {false,r.http,"Geräteanmeldung nicht bestätigt"});
    return last_;
}

long CoreAdminClient::recordingEvents(const std::string &backend,const std::atomic<bool> &stop,
                                      std::atomic<bool> &changed,const std::string &domain,
                                      RecordingProjectionFence *projectionFence) {
    if(projectionFence)projectionFence->disconnected();
    if(stop.load()||device_.credentialId.empty()||!localSocket_.empty())return 0;
    initializeCurl();
    CURL *curl=curl_easy_init();if(!curl)return 0;
    struct Stream {
        const std::string &backend;
        const std::string &domain;
        const std::atomic<bool> &stop;
        std::atomic<bool> &changed;
        RecordingProjectionFence *projectionFence;
        std::string buffer,event,data,epoch;
        bool admitted=false;
        std::int64_t sequence=0;
        void frame(){
            const auto priorSequence=sequence;
            if(event=="resync"&&admitted){
                changed.store(true);
                if(projectionFence){admitted=false;projectionFence->disconnected();}
            }
            else if(event=="hello"||event=="update"){
                const auto root=parse(data);
                if(stringOf(root.get(),"backendId")==backend){
                    const bool hello=event=="hello";
                    const auto incomingEpoch=stringOf(root.get(),"daemonEpoch");
                    const auto incomingSequence=integerOf(root.get(),"subscriptionSequence");
                    if(hello){
                        admitted=false;epoch=incomingEpoch;sequence=0;
                        if(projectionFence)projectionFence->disconnected();
                    }else if(incomingEpoch!=epoch||incomingSequence<=sequence||
                             (projectionFence&&incomingSequence!=sequence+1)){
                        if(projectionFence){
                            admitted=false;projectionFence->disconnected();changed.store(true);
                        }
                        event.clear();data.clear();return;
                    }
                    auto *domains=field(root.get(),hello?"authorizedDomains":"changedDomains");
                    if(json_object_is_type(domains,json_type_array))
                        for(size_t i=0;i<json_object_array_length(domains);++i){
                            auto *d=json_object_array_get_idx(domains,i);
                            if(json_object_is_type(d,json_type_string)&&
                               std::string(json_object_get_string(d))==domain){
                                if(hello)admitted=!epoch.empty()&&incomingSequence==0;
                                if(admitted){
                                    sequence=incomingSequence;
                                    if(projectionFence){
                                        if(hello)projectionFence->connected();
                                        else projectionFence->changed();
                                    }
                                    changed.store(true);
                                }
                            }
                        }
                }
            }
            if(projectionFence&&((event=="hello"&&!admitted)||
                (event=="update"&&(!admitted||sequence==priorSequence)))){
                admitted=false;projectionFence->disconnected();changed.store(true);
            }
            event.clear();data.clear();
        }
        size_t feed(const char *bytes,size_t count){
            if(stop.load()||count>65536||buffer.size()+count>65536)return 0;
            buffer.append(bytes,count);
            size_t pos;
            while((pos=buffer.find('\n'))!=std::string::npos){
                auto line=buffer.substr(0,pos);buffer.erase(0,pos+1);
                if(!line.empty()&&line.back()=='\r')line.pop_back();
                if(line.empty())frame();
                else if(line.compare(0,6,"event:")==0)event=headerTrim(line.substr(6));
                else if(line.compare(0,5,"data:")==0){
                    if(data.size()+line.size()>65536)return 0;
                    if(!data.empty())data+='\n';
                    data+=headerTrim(line.substr(5));
                }
            }
            return count;
        }
    } stream{backend,domain,stop,changed,projectionFence,{},{},{},{},false,0};
    const auto url=origin_+"/api/v1/events?backendId="+queryEncode(backend)+"&domain="+queryEncode(domain);
    const auto auth="Authorization: VDR-Suite-Device "+device_.credentialId+"."+device_.secret;
    curl_slist *headers=nullptr;
    headers=curl_slist_append(headers,"Accept: text/event-stream");
    headers=curl_slist_append(headers,auth.c_str());
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,+[](char *p,size_t n,size_t s,void *u)->size_t{
        return static_cast<Stream*>(u)->feed(p,n*s);
    });
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&stream);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,+[](void *u,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{
        return static_cast<Stream*>(u)->stop.load()?1:0;
    });
    curl_easy_setopt(curl,CURLOPT_XFERINFODATA,&stream);
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,1200L);
    curl_easy_setopt(curl,CURLOPT_LOW_SPEED_LIMIT,1L);
    curl_easy_setopt(curl,CURLOPT_LOW_SPEED_TIME,35L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,150000L);
    curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
#if LIBCURL_VERSION_NUM >= 0x075500 // 7.85.0
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS,long(CURLPROTO_HTTP|CURLPROTO_HTTPS));
#endif
    (void)curl_easy_perform(curl);
    if(projectionFence)projectionFence->disconnected();
    long http=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&http);
    curl_slist_free_all(headers);curl_easy_cleanup(curl);
    return http;
}

CoreStatus CoreAdminClient::recordingPersons(const std::string &backendId,
        const std::string &name, int limit, int offset, CorePersonSearch &results) {
    // Ask the existing read owner. It decides whether this request requires
    // the existing Human session; no additional client-side permission gate.
    const Reply r = request("GET", "/api/vdr/recordings/persons/search?backend=" +
        queryEncode(backendId) + "&name=" + queryEncode(name) +
        "&limit=" + std::to_string(limit) + "&offset=" + std::to_string(offset));
    if (!status(r).ok) return last_;
    if (!parsePersonSearch(r.body, results))
        last_ = {false, r.http, "Ungültige Personensuchantwort"};
    return last_;
}
CoreStatus CoreAdminClient::globalSearch(const std::string &backendId,
        const std::string &query, int limit, int offset, CoreGlobalSearch &results) {
    const Reply r = request("GET", "/api/search?backend=" + queryEncode(backendId) +
        "&query=" + queryEncode(query) + "&limit=" + std::to_string(limit) +
        "&offset=" + std::to_string(offset));
    if (!status(r).ok) return last_;
    if (!parseGlobalSearch(r.body, results))
        last_ = {false, r.http, "Ungültige Suchantwort"};
    return last_;
}

CoreStatus CoreAdminClient::publicSearch(const std::string &backendId,const std::string &query,
        bool epg,int limit,int offset,CoreGlobalSearch &results) {
    const auto r=request("GET",std::string("/api/v1/search/")+(epg?"epg":"recordings")+
        "?backendId="+queryEncode(backendId)+"&query="+queryEncode(query)+
        "&limit="+std::to_string(limit)+"&offset="+std::to_string(offset));
    if(!status(r).ok)return last_;
    const auto root=parse(r.body);
    auto *items=field(root.get(),"items"),*page=field(root.get(),"page");
    const auto invalid=[&](){return (last_={false,r.http,"Ungültige Public-v1-Suchantwort"});};
    if(!json_object_is_type(items,json_type_array)||!json_object_is_type(page,json_type_object))
        return invalid();
    CoreGlobalSearch next;
    next.query=query;next.backendId=backendId;next.status="ready";
    next.personProjection=integerOf(root.get(),"personProjectionVersion",0)==1;
    const auto total=integerOf(page,"totalCount");
    next.limit=int(integerOf(page,"limit"));next.offset=int(integerOf(page,"offset"));
    if(total<0||next.limit!=limit||next.offset!=offset||
       json_object_array_length(items)>size_t(limit)||
       !json_object_is_type(field(page,"hasMore"),json_type_boolean))return invalid();
    for(size_t i=0;i<json_object_array_length(items);++i){
        auto *item=json_object_array_get_idx(items,i);
        if(stringOf(item,"backendId")!=backendId||stringOf(item,"kind")!=(epg?"epg":"recording"))
            return invalid();
        if(epg){
            CoreSearchEvent row;
            row.backendId=backendId;row.eventId=stringOf(item,"eventId");
            row.channelId=stringOf(item,"channelId");row.title=stringOf(item,"title");
            row.subtitle=stringOf(item,"subtitle");row.startTime=stringOf(item,"startTime");
            row.endTime=stringOf(item,"endTime");
            row.channelName=stringOf(item,"channelName");
            row.description=stringOf(item,"description");
            row.person=stringOf(item,"matchedPerson");
            row.role=stringOf(item,"matchedRole");
            row.matchReason=stringOf(item,"matchReason");
            row.personKey=stringOf(item,"personKey");
            row.artworkAvailable=boolOf(item,"artworkAvailable");
            if(row.eventId.empty()||row.channelId.empty()||row.title.empty()||
               row.startTime.empty()||row.endTime.empty())return invalid();
            next.epg.push_back(std::move(row));
        }else{
            auto row=readSearchRecording(item);
            if(row.id.empty()||!safeId(row.id)||row.title.empty())return invalid();
            row.nativeId.clear(); // Public IDs are not native VDR file names.
            next.recordings.push_back(std::move(row));
        }
    }
    if(epg){next.epgReady=true;next.epgTotal=total;next.epgHasMore=boolOf(page,"hasMore");}
    else{next.recordingsReady=true;next.recordingTotal=total;next.recordingHasMore=boolOf(page,"hasMore");}
    results=std::move(next);return last_;
}
CoreStatus CoreAdminClient::publicPeopleSearch(const std::string &backendId,const std::string &query,
        int limit,int offset,CoreGlobalSearch &results,bool requirePersonProjection) {
    CoreGlobalSearch recordings,epg;
    const auto recStatus=publicSearch(backendId,query,false,limit,offset,recordings);
    const auto epgStatus=publicSearch(backendId,query,true,limit,offset,epg);
    const bool recOk=recStatus.ok&&(!requirePersonProjection||recordings.personProjection);
    const bool epgOk=epgStatus.ok&&(!requirePersonProjection||epg.personProjection);
    if(!recOk&&!epgOk){
        if(recStatus.ok||epgStatus.ok)
            return (last_={false,0,"Personenprojektion im Core nicht verfügbar"});
        return (last_=recStatus);
    }
    CoreGlobalSearch next;
    next.query=query;next.backendId=backendId;next.limit=limit;next.offset=offset;
    next.status=recOk&&epgOk?"ready":"partial";
    next.recordingsReady=recOk;next.epgReady=epgOk;
    next.personProjection=(recOk&&recordings.personProjection)||(epgOk&&epg.personProjection);
    std::map<std::string,CoreSearchPerson> people;
    auto add=[&](const auto &row,bool recording){
        if(row.personKey.empty()||row.person.empty())return;
        auto &person=people[row.personKey];
        person.name=row.person;person.role=row.role;
        if(recording)++person.recordingCount;else ++person.epgCount;
    };
    if(recOk){
        for(const auto &row:recordings.recordings){
            add(row,true);
            if(!row.personKey.empty()&&!row.person.empty()&&!row.portraitArtworkId.empty()){
                auto &person=people[row.personKey];
                if(person.portraitArtworkId.empty()){
                    person.portraitRecordingId=row.portraitRecordingId;
                    person.portraitArtworkId=row.portraitArtworkId;
                }
            }
        }
        next.recordingTotal=recordings.recordingTotal;
        next.recordingHasMore=recordings.recordingHasMore;
        next.recordings=std::move(recordings.recordings);
    }
    if(epgOk){
        for(const auto &row:epg.epg)add(row,false);
        next.epgTotal=epg.epgTotal;next.epgHasMore=epg.epgHasMore;
        next.epg=std::move(epg.epg);
    }
    for(auto &entry:people)next.people.push_back(std::move(entry.second));
    results=std::move(next);
    if(recOk&&epgOk)return (last_={true,200,""});
    const auto &missing=recOk?epgStatus:recStatus;
    return (last_={true,200,std::string(recOk?"EPG":"Aufnahmen")+" nicht vollständig: "+
        (missing.ok?"Personenprojektion fehlt":"HTTP "+std::to_string(missing.http)+" · "+missing.message)});
}
std::string matchNativeRecording(const CoreSearchRecording &recording,const std::string &proof,
        const std::vector<std::string> &nativeNames) {
    if(!ReuseRecordingCardDetail(recording.backendId,recording.id)||proof.size()!=64||
       proof.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
    const std::string prefix="suiteosd-native-match/1\n"+recording.backendId+"\n"+recording.id+"\n";
    static constexpr char hex[]="0123456789abcdef";
    std::string matched;
    for(const auto &name:nativeNames){
        if(name.empty())continue;
        const auto input=prefix+name;
        unsigned char digest[EVP_MAX_MD_SIZE];unsigned int length=0;
        if(EVP_Digest(input.data(),input.size(),digest,&length,EVP_sha256(),nullptr)!=1||length!=32U)return {};
        std::string value;value.reserve(64);
        for(unsigned int i=0;i<length;++i){value.push_back(hex[digest[i]>>4]);value.push_back(hex[digest[i]&15]);}
        if(value==proof){if(!matched.empty()&&matched!=name)return {};matched=name;}
    }
    return matched;
}
namespace {
bool metadataIdentity(const CoreSearchRecording &row){
    return safeId(row.backendId)&&safeId(row.id)&&row.id.rfind("rec_",0)==0;
}
std::string metadataRoute(const std::string &backend,const std::string &operation){
    return "/api/v1/backends/"+backend+"/recordings/metadata/"+operation;
}
bool parseMetadataCandidate(json_object *item,CoreMetadataCandidate &next,const char *kindField){
    next.kind=stringOf(item,kindField);
    next.providerId=stringOf(item,"providerId");
    next.externalNamespace=stringOf(item,"externalNamespace");
    next.externalId=stringOf(item,"externalId");
    next.parentExternalId=stringOf(item,"parentExternalId");
    next.title=stringOf(item,"title");next.originalTitle=stringOf(item,"originalTitle");
    next.overview=stringOf(item,"overview");next.releaseDate=stringOf(item,"releaseDate");
    next.posterReference=stringOf(item,"posterReference");
    next.backdropReference=stringOf(item,"backdropReference");
    const auto season=integerOf(item,"seasonNumber",0),episode=integerOf(item,"episodeNumber",0);
    if(season<0||season>std::numeric_limits<int>::max()||episode<0||episode>std::numeric_limits<int>::max())return false;
    next.season=int(season);next.episode=int(episode);
    auto *genres=field(item,"genres");
    if(genres && json_object_is_type(genres,json_type_array) &&
       json_object_array_length(genres)<=64){
        next.facetsAvailable=true;
        for(size_t i=0;i<json_object_array_length(genres);++i){
            auto *value=json_object_array_get_idx(genres,i);
            if(!json_object_is_type(value,json_type_string)){next.facetsAvailable=false;break;}
            const std::string name=json_object_get_string(value);
            if(name.empty()||name.size()>256){next.facetsAvailable=false;break;}
            next.genres.push_back(name);
        }
        next.collectionId=stringOf(item,"collectionId");
        next.collectionName=stringOf(item,"collectionName");
        if(next.collectionName.size()>512||next.collectionId.size()>16)next.facetsAvailable=false;
        if(!next.facetsAvailable){next.genres.clear();next.collectionId.clear();next.collectionName.clear();}
    }
    return !next.title.empty()&&!next.providerId.empty()&&!next.externalNamespace.empty()&&!next.externalId.empty()&&
        (next.kind=="movie"||next.kind=="series"||next.kind=="season"||next.kind=="episode");
}
bool parseMetadataPage(const std::string &body,const std::string &kind,CoreMetadataPage &page){
    const auto root=parse(body);auto *items=field(root.get(),"candidates");
    if(!json_object_is_type(items,json_type_array)||
       integerOf(root.get(),"count")!=std::int64_t(json_object_array_length(items)))return false;
    CoreMetadataPage next;next.truncated=boolOf(root.get(),"truncated");
    for(size_t i=0;i<json_object_array_length(items);++i){
        CoreMetadataCandidate candidate;
        if(!parseMetadataCandidate(json_object_array_get_idx(items,i),candidate,"kind")||candidate.kind!=kind)return false;
        next.candidates.push_back(std::move(candidate));
    }
    page=std::move(next);return true;
}
bool parseRecordingGenre(const std::string &body,const CoreSearchRecording &row,CoreRecordingGenre &state){
    const auto root=parse(body);
    if(stringOf(root.get(),"recordingId")!=row.id||stringOf(root.get(),"backendId")!=row.backendId||
       !json_object_is_type(field(root.get(),"selectedGenreId"),json_type_string))return false;
    auto *items=field(root.get(),"genres");
    if(!json_object_is_type(items,json_type_array))return false;
    CoreRecordingGenre next;
    next.recordingId=row.id;next.backendId=row.backendId;
    next.selectedGenreId=stringOf(root.get(),"selectedGenreId");
    std::set<std::string> seen;
    for(size_t i=0;i<json_object_array_length(items);++i){
        auto *item=json_object_array_get_idx(items,i);
        CoreItem genre;genre.id=stringOf(item,"id");genre.name=stringOf(item,"label");
        if(!safeId(genre.id)||genre.name.empty()||!seen.insert(genre.id).second)return false;
        next.genres.push_back(std::move(genre));
    }
    state=std::move(next);return true;
}
}
CoreStatus CoreAdminClient::publicManualMetadata(const CoreSearchRecording &row,CoreManualMetadata &state){
    if(!metadataIdentity(row))return (last_={false,0,"Ungültige Aufnahme-ID"});
    const auto reply=request("GET",metadataRoute(row.backendId,"manual")+"?recordingId="+queryEncode(row.id));
    if(!status(reply).ok)return last_;
    const auto root=parse(reply.body);
    if(stringOf(root.get(),"backendId")!=row.backendId||stringOf(root.get(),"recordingId")!=row.id||
       !json_object_is_type(field(root.get(),"found"),json_type_boolean))
        return (last_={false,reply.http,"Ungültiger Metadaten-Readback"});
    CoreManualMetadata next;next.found=boolOf(root.get(),"found");
    if(next.found){
        const auto revision=integerOf(root.get(),"revision");
        if(revision<=0||revision>std::numeric_limits<int>::max()||
           !parseMetadataCandidate(root.get(),next.candidate,"mediaType"))
            return (last_={false,reply.http,"Ungültige Metadaten-Revision oder Zuordnung"});
        next.revision=int(revision);
    }
    state=std::move(next);return last_;
}


CoreStatus CoreAdminClient::publicCandidateArtwork(
        const std::string &backend,
        const CoreMetadataCandidate &movie,
        std::string &bytes,int *privateMaxAge)
{
    bytes.clear();
    if(privateMaxAge)*privateMaxAge=0;

    const auto &id=movie.externalId;
    const auto &poster=movie.posterReference;

    if(!hasDeviceCredential() ||
       !safeId(backend) ||
       !((movie.kind=="movie"&&movie.externalNamespace=="movie")||
         (movie.kind=="series"&&movie.externalNamespace=="tv")||
         (movie.kind=="season"&&movie.externalNamespace=="tv-season")||
         (movie.kind=="episode"&&movie.externalNamespace=="tv-episode")) ||
       id.empty() || id.size()>16 ||
       poster.size()<6 || poster.size()>256 ||
       poster.front()!='/' ||
       poster.find("..")!=std::string::npos)
        return last_={false,0,"Ungültige Kandidaten-Artwork-Identität"};

    for(const unsigned char c:id)
        if(c<'0' || c>'9')
            return last_={false,0,"Ungültige Kandidaten-ID"};

    for(size_t i=1;i<poster.size();++i){
        const unsigned char c=poster[i];

        if(!((c>='a' && c<='z') ||
             (c>='A' && c<='Z') ||
             (c>='0' && c<='9') ||
             c=='_' || c=='-' || c=='.'))
            return last_={false,0,"Ungültige Posterreferenz"};
    }

    auto r=request(
        "GET",
        "/api/v1/backends/"+backend+
        "/metadata/artwork"
        "?externalNamespace="+queryEncode(movie.externalNamespace)+"&externalId="+
        queryEncode(id)+
        "&posterReference="+queryEncode(poster),
        "","","","","",false,true);

    const auto st=status(r);

    if(!st.ok)
        return st;

    if(r.body.empty() || r.body.size()>8*1024*1024)
        return last_={false,r.http,"Ungültige Artwork-Größe"};

    if(privateMaxAge)*privateMaxAge=privateArtworkMaxAge(r.cacheControl);
    bytes=std::move(r.body);
    return st;
}

CoreStatus CoreAdminClient::publicMovieCandidateArtwork(
        const std::string &backend,const CoreMetadataCandidate &movie,
        std::string &bytes,int *privateMaxAge)
{
    if(movie.kind!="movie"||movie.externalNamespace!="movie"){
        bytes.clear();if(privateMaxAge)*privateMaxAge=0;
        return last_={false,0,"Ungültige Film-Artwork-Identität"};
    }
    return publicCandidateArtwork(backend,movie,bytes,privateMaxAge);
}

CoreStatus CoreAdminClient::publicResolveEpisode(
        const std::string &backend,const std::string &title,
        int season,int episode,int year,const std::string &episodeTitle,
        bool includeSeason,CoreSeriesResolution &result)
{
    result={};
    if(!safeId(backend)||title.size()<2||title.size()>160||
       season<1||season>10000||episode<1||episode>10000||
       (year!=0&&(year<1888||year>2100))||episodeTitle.size()>512)
        return last_={false,0,"Ungültige Episodenidentität"};
    std::vector<std::pair<std::string,std::string>> strings={{"title",title},{"kind","series"}};
    if(!episodeTitle.empty())strings.emplace_back("episodeTitle",episodeTitle);
    std::vector<std::pair<std::string,std::int64_t>> numbers={{"seasonNumber",season},{"episodeNumber",episode}};
    if(year)numbers.emplace_back("year",year);
    if(includeSeason)numbers.emplace_back("includeSeason",1);
    const auto reply=request("POST","/api/v1/backends/"+backend+"/metadata/resolve",
        encodeBody(strings,{},numbers));
    if(!status(reply).ok)return last_;
    const auto root=parse(reply.body);
    CoreSeriesResolution next;next.status=stringOf(root.get(),"status");
    const auto validId=[](const std::string &id){
        return !id.empty()&&id.size()<=16&&std::all_of(id.begin(),id.end(),[](char c){return c>='0'&&c<='9';});
    };
    const auto parseIdentity=[&](const char *name,const char *kind,const char *ns,CoreMetadataCandidate &candidate){
        return parseMetadataCandidate(field(root.get(),name),candidate,"kind")&&
            candidate.kind==kind&&candidate.externalNamespace==ns&&candidate.providerId=="tmdb"&&validId(candidate.externalId);
    };
    if(next.status=="matched"){
        if(stringOf(root.get(),"mediaType")!="episode"||
           !parseIdentity("series","series","tv",next.series)||!next.series.parentExternalId.empty()||
           !parseIdentity("episode","episode","tv-episode",next.episode)||
           next.episode.parentExternalId!=next.series.externalId||
           next.episode.season!=season||next.episode.episode!=episode)
            return last_={false,reply.http,"Ungültige Serien-Metadaten"};
        // Older cores omit the optional season; preserve the verified episode.
        CoreMetadataCandidate candidate;
        if(includeSeason&&parseIdentity("season","season","tv-season",candidate)&&
            candidate.parentExternalId==next.series.externalId&&candidate.season==season&&candidate.episode==0)
            next.season=std::move(candidate);
    }else if(next.status!="not_found"&&next.status!="ambiguous")
        return last_={false,reply.http,"Ungültiges Serien-Resolver-Ergebnis"};
    result=std::move(next);return last_;
}

CoreStatus CoreAdminClient::publicResolveMovie(
        const std::string &backend,
        const std::string &title,
        int year,
        CoreMovieResolution &result,
        bool includeCast, bool includeFacets)
{
    result = {};

    if(!safeId(backend) || title.empty() ||
       title.size() > 512 ||
       (year != 0 && (year < 1888 || year > 2100)))
        return (last_={false,0,"Ungültige Filmidentität"});

    std::vector<std::pair<std::string,std::int64_t>> flags;
    if(year>0)flags.emplace_back("year",year);
    if(includeCast)flags.emplace_back("includeCast",1);
    if(includeFacets)flags.emplace_back("includeFacets",1);
    const auto body=encodeBody({{"title",title},{"kind","movie"}},{},flags);

    const auto reply = request(
        "POST",
        "/api/v1/backends/"+backend+"/metadata/resolve",
        body);

    if(!status(reply).ok)
        return last_;

    const auto root = parse(reply.body);
    CoreMovieResolution next;
    next.status = stringOf(root.get(),"status");

    if(next.status == "matched"){
        if(stringOf(root.get(),"mediaType") != "movie" ||
           !parseMetadataCandidate(
               field(root.get(),"movie"),
               next.movie,"kind") ||
           next.movie.kind != "movie")
            return (last_={
                false,reply.http,
                "Ungültige Film-Metadaten"
            });

        if(includeCast){
            auto *available = field(
                root.get(),"castAvailable");
            next.castAvailable = available &&
                json_object_get_boolean(available);

            auto *cast = field(root.get(),"cast");

            if(next.castAvailable && cast &&
               json_object_is_type(cast,json_type_array)){
                const auto count =
                    json_object_array_length(cast);

                for(size_t i=0;i<count && i<12;++i){
                    auto *item =
                        json_object_array_get_idx(cast,i);

                    CoreMovieCastMember member;
                    member.externalId =
                        stringOf(item,"externalId");
                    member.name =
                        stringOf(item,"name");
                    member.role =
                        stringOf(item,"role");
                    member.characterName =
                        stringOf(item,"characterName");
                    member.profileReference =
                        stringOf(item,"profileReference");
                    member.order = static_cast<int>(
                        integerOf(item,"order",0));

                    if(!member.name.empty())
                        next.cast.push_back(
                            std::move(member));
                }
            }
        }
    }else if(next.status != "not_found" &&
             next.status != "ambiguous"){
        return (last_={
            false,reply.http,
            "Ungültiges Resolver-Ergebnis"
        });
    }

    result = std::move(next);
    return last_;
}

CoreStatus CoreAdminClient::publicMetadataCandidates(const std::string &backend,const std::string &query,
        const std::string &kind,CoreMetadataPage &page){
    if(!safeId(backend)||(kind!="movie"&&kind!="series")||query.empty())
        return (last_={false,0,"Ungültige Metadatensuche"});
    const auto reply=request("POST",metadataRoute(backend,"search"),
        encodeBody({{"query",query},{"kind",kind}},{},{{"limit",12}}));
    if(!status(reply).ok)return last_;
    if(!parseMetadataPage(reply.body,kind,page))return (last_={false,reply.http,"Ungültige Kandidatenliste"});
    return last_;
}
CoreStatus CoreAdminClient::publicMetadataSeriesLevel(const std::string &backend,const CoreMetadataCandidate &series,
        const CoreMetadataCandidate *season,CoreMetadataPage &page){
    if(!safeId(backend)||series.kind!="series"||series.externalId.empty()||
       (season&&(season->kind!="season"||season->season<0)))
        return (last_={false,0,"Ungültige Serienauswahl"});
    const auto body=season?encodeBody({{"seriesExternalId",series.externalId}},{},
        {{"seasonNumber",season->season},{"limit",20}}):
        encodeBody({{"seriesExternalId",series.externalId}},{},{{"limit",20}});
    const auto reply=request("POST",metadataRoute(backend,season?"episodes":"seasons"),body);
    if(!status(reply).ok)return last_;
    if(!parseMetadataPage(reply.body,season?"episode":"season",page))
        return (last_={false,reply.http,"Ungültige Serien-Kandidatenliste"});
    return last_;
}
CoreStatus CoreAdminClient::assignPublicMetadata(const CoreSearchRecording &row,const CoreMetadataCandidate &candidate,
        const std::string &seriesTitle,int revision){
    if(!metadataIdentity(row)||revision<0||candidate.externalId.empty()||
       (candidate.kind!="movie"&&candidate.kind!="series"&&candidate.kind!="episode"))
        return (last_={false,0,"Ungültige Metadaten-Auswahl"});
    const auto reply=request("POST",metadataRoute(row.backendId,"assign"),encodeBody({
        {"recordingId",row.id},{"providerId",candidate.providerId},{"externalNamespace",candidate.externalNamespace},
        {"externalId",candidate.externalId},{"mediaType",candidate.kind},{"title",candidate.title},
        {"seriesTitle",seriesTitle},{"originalTitle",candidate.originalTitle},{"overview",candidate.overview},
        {"releaseDate",candidate.releaseDate},{"posterReference",candidate.posterReference}}, {},
        {{"seasonNumber",candidate.season},{"episodeNumber",candidate.episode},{"expectedRevision",revision}}));
    return status(reply);
}
CoreStatus CoreAdminClient::withdrawPublicMetadata(const CoreSearchRecording &row,int revision){
    if(!metadataIdentity(row)||revision<=0)return (last_={false,0,"Keine manuelle Zuordnung zum Entfernen"});
    return status(request("POST",metadataRoute(row.backendId,"withdraw"),
        encodeBody({{"recordingId",row.id}},{},{{"expectedRevision",revision}})));
}

CoreStatus CoreAdminClient::publicRecordingGenre(const CoreSearchRecording &row,CoreRecordingGenre &state){
    if(!safeId(row.id)||row.id.rfind("rec_",0)!=0||!safeId(row.backendId))
        return (last_={false,0,"Ungültige Aufnahme-ID"});
    const auto reply=request("GET","/api/v1/backends/"+row.backendId+
        "/recordings/metadata/genre?recordingId="+queryEncode(row.id));
    if(!status(reply).ok)return last_;
    if(!parseRecordingGenre(reply.body,row,state))
        return (last_={false,reply.http,"Ungültiger Genre-Readback"});
    return last_;
}
CoreStatus CoreAdminClient::setPublicRecordingGenre(const CoreSearchRecording &row,const std::string &genreId,
        CoreRecordingGenre &state){
    if(!safeId(row.id)||row.id.rfind("rec_",0)!=0||!safeId(row.backendId)||
       (!genreId.empty()&&!safeId(genreId)))
        return (last_={false,0,"Ungültige Genre-Auswahl"});
    const auto reply=request("POST","/api/v1/backends/"+row.backendId+"/recordings/metadata/genre",
        encodeBody({{"recordingId",row.id},{"genreId",genreId}},{}));
    if(!status(reply).ok)return last_;
    CoreRecordingGenre next;
    if(!parseRecordingGenre(reply.body,row,next)||next.selectedGenreId!=genreId)
        return (last_={false,reply.http,"Genre-Änderung nicht bestätigt"});
    state=std::move(next);return last_;
}

CoreStatus CoreAdminClient::publicRecordingProgress(const CoreSearchRecording &row,CoreRecordingProgress &progress) {
    // In particular, a denied/invalid response cannot leave a previous valid revision
    // usable for a different recording or server context.
    progress={};
    if(!hasDeviceCredential()||!safeId(row.backendId)||row.id.rfind("rec_",0)!=0||
       !validPublicArtworkId(row.id.substr(4)))
        return (last_={false,0,"Ungültige Aufnahme-ID oder Geräteanmeldung"});
    const auto r=request("GET","/api/v1/recording-playback-sessions/progress?backendId="+
        queryEncode(row.backendId)+"&recordingId="+queryEncode(row.id));
    if(!status(r).ok)return last_;
    const auto root=parse(r.body);
    const auto revision=integerOf(root.get(),"revision"),position=integerOf(root.get(),"positionSeconds");
    const auto accountRevision=integerOf(root.get(),"playbackAccountRevision");
    json_object *accountField=nullptr;
    const bool accountPresent=root&&json_object_object_get_ex(root.get(),"playbackAccountRevision",&accountField);
    auto *has=field(root.get(),"hasProgress");
    const auto duration=integerOf(root.get(),"durationSeconds");
    json_object *durationField=nullptr;
    const bool durationPresent=root&&json_object_object_get_ex(root.get(),"durationSeconds",&durationField);
    if(stringOf(root.get(),"backendId")!=row.backendId||stringOf(root.get(),"recordingId")!=row.id||
       revision<0||position<0||position>std::numeric_limits<int>::max()||
       !has||!json_object_is_type(has,json_type_boolean)||boolOf(root.get(),"hasProgress")!=(position>0)||
       (accountPresent&&(!accountField||!json_object_is_type(accountField,json_type_int)||accountRevision<0))||
       !durationPresent||(durationField&&(!json_object_is_type(durationField,json_type_int)||
           duration<=0||duration>std::numeric_limits<int>::max())))
        return (last_={false,r.http,"Ungültiger Wiedergabefortschritt"});
    progress={revision,accountRevision,static_cast<int>(position),static_cast<int>(duration),position>0};
    return last_;
}
CoreStatus CoreAdminClient::commitNativeRecordingProgress(const CoreSearchRecording &row,
        const CoreRecordingProgress &baseline,const NativeReplayPosition &observed,const std::string &operationId) {
    if(!hasDeviceCredential()||!safeId(row.backendId)||row.id.rfind("rec_",0)!=0||
       !validPublicArtworkId(row.id.substr(4))||!safeId(operationId)||operationId.size()>128||
       baseline.revision<0||baseline.revision==std::numeric_limits<std::int64_t>::max()||
       baseline.playbackAccountRevision<0||observed.positionSeconds<=0||
       observed.positionSeconds>observed.durationSeconds||
       (observed.positionSeconds==observed.durationSeconds&&!observed.lastFrame))
        return (last_={false,0,"Ungültiger nativer Wiedergabenachweis"});
    const auto r=request("POST","/api/v1/recording-playback-sessions/progress",
        encodeBody({{"backendId",row.backendId},{"recordingId",row.id},{"operationId",operationId}}, {},
            {{"positionSeconds",observed.positionSeconds},{"nativeDurationSeconds",observed.durationSeconds},
             {"expectedRevision",baseline.revision},{"playbackAccountRevision",baseline.playbackAccountRevision}}));
    if(!status(r).ok)return last_;
    const auto root=parse(r.body);
    const bool completed=observed.positionSeconds==observed.durationSeconds;
    auto *has=field(root.get(),"hasProgress");
    if(stringOf(root.get(),"backendId")!=row.backendId||stringOf(root.get(),"recordingId")!=row.id||
       integerOf(root.get(),"positionSeconds")!=(completed?0:observed.positionSeconds)||
       integerOf(root.get(),"revision")!=baseline.revision+1||!has||
       !json_object_is_type(has,json_type_boolean)||boolOf(root.get(),"hasProgress")==completed||
       !field(root.get(),"replayed")||!json_object_is_type(field(root.get(),"replayed"),json_type_boolean)||
       boolOf(root.get(),"replayed"))
        return (last_={false,r.http,"Nativer Wiedergabefortschritt nicht bestätigt"});
    return last_;
}
CoreStatus CoreAdminClient::publicRecordingDetail(const CoreSearchRecording &row,CoreSearchEvent &detail,bool nativeMatch) {
    if(!safeId(row.id)||row.id.compare(0,4,"rec_")!=0||row.backendId.empty())
        return (last_={false,0,"Ungültige Aufnahme-ID"});
    const auto r=request("GET","/api/v1/recordings/"+row.id+"?backendId="+queryEncode(row.backendId)+
        (nativeMatch?"&nativeMatch=1":""));
    if(!status(r).ok)return last_;
    const auto root=parse(r.body);
    if(stringOf(root.get(),"recordingId")!=row.id||stringOf(root.get(),"backendId")!=row.backendId)
        return (last_={false,r.http,"Ungültige Aufnahmedetails"});
    CoreSearchEvent next;
    next.title=stringOf(root.get(),"title");
    if(next.title.empty())next.title=row.title;
    next.backendId=row.backendId;
    next.nativeMatchProof=readNativeMatchProof(root.get());
    auto *meta=field(root.get(),"metadata");
    const auto provider=stringOf(meta,"providerTitle"),series=stringOf(meta,"seriesTitle");
    next.metadataSeriesTitle=series;next.metadataProviderTitle=provider;
    next.metadataContentKind=stringOf(meta,"contentKind");
    if(!series.empty())next.title=series;else if(!provider.empty())next.title=provider;
    next.subtitle=stringOf(meta,"episodeTitle");
    if(next.subtitle.empty())next.subtitle=stringOf(meta,"subtitle");
    next.description=stringOf(meta,"overview");
    if(next.description.empty())next.description=stringOf(root.get(),"description");
    next.startTime=stringOf(root.get(),"recordedAt");
    auto &d=next.recordingMetadata;
    d.title=next.title.empty()?stringOf(root.get(),"title"):next.title;
    d.episode=next.subtitle;d.overview=next.description;
    d.release=stringOf(meta,"releaseDate");
    d.firstAired=stringOf(meta,"firstAired");
    d.originalTitle=stringOf(meta,"originalTitle");
    d.tagline=stringOf(meta,"tagline");
    d.collectionName=stringOf(meta,"collectionName");
    d.statusText=stringOf(meta,"statusText");
    d.absoluteEpisodeNumber=std::max<std::int64_t>(0,integerOf(meta,"absoluteEpisodeNumber"));
    d.voteCount=std::max<std::int64_t>(0,integerOf(meta,"voteCount"));
    d.sizeMb=std::max<std::int64_t>(0,integerOf(root.get(),"sizeMb"));
    if(boolOf(root.get(),"durationKnown"))
        d.recordingDurationSeconds=std::max<std::int64_t>(0,integerOf(root.get(),"durationSeconds"));
    const auto readStrings=[&](const char *name,std::vector<std::string> &out){
        if(auto *items=field(meta,name);json_object_is_type(items,json_type_array))
            for(size_t i=0;i<json_object_array_length(items);++i){
                auto *item=json_object_array_get_idx(items,i);
                if(json_object_is_type(item,json_type_string)){
                    std::string value=json_object_get_string(item);
                    if(!value.empty())out.push_back(std::move(value));
                }
            }
    };
    readStrings("productionCountries",d.productionCountries);
    readStrings("networks",d.networks);
    d.state=stringOf(meta,"state");d.source=stringOf(meta,"source");
    d.settlementKnown=json_object_is_type(field(meta,"settled"),json_type_boolean);
    d.settled=d.settlementKnown&&boolOf(meta,"settled");
    d.runtime=int(integerOf(meta,"providerRuntimeMinutes",0));
    if(d.runtime<=0&&boolOf(root.get(),"durationKnown")){
        const auto seconds=integerOf(root.get(),"durationSeconds");
        if(seconds>0&&seconds/60<std::numeric_limits<int>::max())d.runtime=int(seconds/60+(seconds%60!=0));
    }
    d.season=int(integerOf(meta,"seasonNumber",0));d.episodeNumber=int(integerOf(meta,"episodeNumber",0));
    if(auto *rating=field(meta,"voteAverage"))if(json_object_is_type(rating,json_type_double)||json_object_is_type(rating,json_type_int))
        d.rating=float(json_object_get_double(rating));
    if(auto *genres=field(meta,"genres");json_object_is_type(genres,json_type_array))
        for(size_t i=0;i<json_object_array_length(genres);++i){
            auto *g=json_object_array_get_idx(genres,i);
            if(json_object_is_type(g,json_type_string))d.genres.emplace_back(json_object_get_string(g));
        }
    if(d.genres.empty()){auto genre=stringOf(meta,"genreText");if(!genre.empty())d.genres.push_back(std::move(genre));}
    // The final detail contract carries authenticated opaque image IDs. URLs
    // are presentation-only: never follow arbitrary URLs or local paths.
    const auto imageId=[](json_object *image){
        const auto id=stringOf(image,"artworkId");
        return boolOf(image,"available")&&validPublicArtworkId(id)?id:std::string{};
    };
    if(auto *people=field(meta,"people");json_object_is_type(people,json_type_array))
        for(size_t i=0;i<json_object_array_length(people);++i){
            auto *p=json_object_array_get_idx(people,i);
            AddCredit(d,{stringOf(p,"name"),stringOf(p,"role"),stringOf(p,"characterName"),{},imageId(field(p,"image"))});
        }
    std::set<std::string> galleryIds;
    const auto addGallery=[&](const std::string &id,const std::string &label,const std::string &orientation){
        if(!id.empty()&&galleryIds.insert(id).second)d.gallery.push_back({id,label,orientation});
    };
    auto *preferred=field(meta,"preferredArtwork");
    const auto preferredId=imageId(preferred);
    if(!preferredId.empty()){
        const auto w=integerOf(preferred,"width",0),h=integerOf(preferred,"height",0);
        addGallery(preferredId,"Bevorzugtes Bild",w>h&&h>0?"landscape":"portrait");
    }
    if(auto *images=field(meta,"images");json_object_is_type(images,json_type_array))
        for(size_t i=0;i<json_object_array_length(images);++i){
            auto *item=json_object_array_get_idx(images,i);
            const auto orientation=stringOf(item,"orientation");
            const auto id=imageId(field(item,"image"));
            if(id.empty())continue;
            const auto label=stringOf(item,"label");
            addGallery(id,label.empty()?(orientation=="portrait"?"Poster":orientation=="landscape"?"Fanart":"Bild"):label,orientation);
            if(orientation=="portrait"&&next.posterArtworkId.empty())next.posterArtworkId=id;
            if(orientation=="landscape"&&next.fanartArtworkId.empty())next.fanartArtworkId=id;
        }
    const auto id=preferredId;
    if(!id.empty()){
        const auto w=integerOf(preferred,"width",0),h=integerOf(preferred,"height",0);
        if(w>h&&h>0)next.fanartArtworkId=id;
        else if((h>w&&w>0)||stringOf(meta,"source")=="manual"){
            if(next.posterArtworkId.empty()||stringOf(meta,"source")=="manual")next.posterArtworkId=id;
        }
    }
    detail=std::move(next);return last_;
}
std::string CoreAdminClient::artworkCredentialScope() const {
    if(!hasDeviceCredential())return {};
    std::string input;
    for(const auto *part:{&origin_,&device_.deviceId,&device_.credentialId,&device_.secret})
        input+=std::to_string(part->size())+":"+*part;
    unsigned char digest[EVP_MAX_MD_SIZE];unsigned int length=0;
    if(EVP_Digest(input.data(),input.size(),digest,&length,EVP_sha256(),nullptr)!=1||length!=32U)return {};
    return std::string(reinterpret_cast<const char*>(digest),length);
}
CoreStatus CoreAdminClient::resolveHomeRecording(const CoreSearchRecording &row,
        const std::vector<std::string> &nativeNames,CoreSearchEvent &detail,std::string &nativeId) {
    detail={};nativeId.clear();
    if(!hasDeviceCredential()||!safeId(row.id)||row.id.rfind("rec_",0)!=0)
        return last_={false,0,"Ungültige Aufnahme-ID oder Geräteanmeldung"};
    nativeId=matchNativeRecording(row,row.nativeMatchProof,nativeNames);
    if(!nativeId.empty()){
        detail.backendId=row.backendId;detail.title=row.title;detail.subtitle=row.subtitle;
        detail.description=row.description;detail.startTime=row.startTime;
        detail.nativeMatchProof=row.nativeMatchProof;
        auto &meta=detail.recordingMetadata;
        meta.title=row.title;meta.episode=row.subtitle;meta.overview=row.description;
        meta.season=row.cardSeason;meta.episodeNumber=row.cardEpisode;
        detail.posterArtworkId=row.preferredArtworkId;
        homeTrace("compact_native_match");
        return last_={true,200,""};
    }
    const auto status=publicRecordingDetail(row,detail,true);
    if(status.ok)nativeId=matchNativeRecording(row,detail.nativeMatchProof,nativeNames);
    homeTrace("compact_native_detail_fallback");
    return status;
}
CoreStatus CoreAdminClient::publicRecordingArtwork(const CoreSearchRecording &row,std::string &bytes,
    std::string *assetId,const std::string &knownAsset,int *privateMaxAge,const std::string &requestedKind,bool homePreview,const std::string &exactArtworkId) {
    bytes.clear();if(assetId)assetId->clear();if(privateMaxAge)*privateMaxAge=0;
    if(!safeId(row.id)||row.id.rfind("rec_",0)!=0||!safeId(row.backendId))
        return (last_={false,0,"Ungültige Aufnahme-ID"});
    const auto base="/api/v1/recordings/"+row.id+"/artwork";
    const auto scope="?backendId="+queryEncode(row.backendId);
    std::string id=exactArtworkId;
    if(!id.empty()){
        if(!validPublicArtworkId(id)&&!validSeriesCoverArtworkId(id))return (last_={false,0,"Ungültige Artwork-ID"});
        if(assetId)*assetId=id;
    }else{
        const auto list=request("GET",base+scope);
        if(!status(list).ok)return last_;
        const auto root=parse(list.body);
        auto *items=field(root.get(),"items");
        if(stringOf(root.get(),"recordingId")!=row.id||stringOf(root.get(),"backendId")!=row.backendId||
           !json_object_is_type(items,json_type_array))
            return (last_={false,list.http,"Ungültige Artwork-Liste"});
        int rank=99;
        for(size_t i=0;i<json_object_array_length(items);++i){
            auto *item=json_object_array_get_idx(items,i);
            const auto kind=stringOf(item,"kind"),candidate=stringOf(item,"artworkId");
            const int priority=!requestedKind.empty()?(kind==requestedKind?0:99):
                kind=="poster"?0:kind=="fanart"?1:kind=="still"?2:kind=="banner"?3:99;
            if(priority<rank&&validPublicArtworkId(candidate)){
                rank=priority;id=candidate;
            }
        }
        if(assetId)*assetId=id;
        if(id.empty()||id==knownAsset)return (last_={true,list.http,""});
    }
    // Construct only the documented same-origin opaque-ID route. Never
    // follow a server-provided arbitrary URL or attach credentials to it.
    const auto imagePath=base+"/"+id+scope;
    // Final API v1 accepts variant=home for binary artwork. One request,
    // no legacy capability probe or retry through an older contract.
    const auto image=request("GET",imagePath+(homePreview?"&variant=home":""),"","","","","",false,true);
    if(!status(image).ok)return last_;
    if(privateMaxAge){
        *privateMaxAge=privateArtworkMaxAge(image.cacheControl);
    }
    bytes=std::move(image.body);
    return last_;
}
CoreStatus CoreAdminClient::publicEpgArtwork(const CoreSearchEvent &event,std::string &bytes,bool homePreview,bool preferred){
    bytes.clear();
    if(!safeId(event.backendId)||event.channelId.empty()||event.eventId.empty())
        return (last_={false,0,"Ungültige EPG-Bildidentität"});
    const auto path=std::string(preferred?"/api/v1/epg/preferred-artwork?backendId=":"/api/v1/epg/artwork?backendId=")+queryEncode(event.backendId)+
        "&channelId="+queryEncode(event.channelId)+"&eventId="+queryEncode(event.eventId)+
        (homePreview?"&variant=home":"");
    const auto reply=request("GET",path,"","","","","",false,true);
    if(!status(reply).ok)return last_;
    bytes=reply.body;return last_;
}

namespace {
bool readHierarchy(json_object *obj,CoreSeriesHierarchy &out){
    CoreSeriesHierarchy value;
    if(!json_object_is_type(field(obj,"available"),json_type_boolean))return false;
    value.available=boolOf(obj,"available");
    if(value.available){
        value.groupType=stringOf(obj,"groupType");value.groupLabel=stringOf(obj,"groupLabel");
        const auto read=[&](const char *key,int &target,int fallback){
            const auto v=integerOf(obj,key,fallback);
            if(v<std::numeric_limits<int>::min()||v>std::numeric_limits<int>::max())return false;
            target=int(v);return true;
        };
        if(!read("seasonNumber",value.season,0)||!read("episodeStart",value.episodeStart,0)||
           !read("episodeEnd",value.episodeEnd,0)||!read("sortOrder",value.sortOrder,0)||
           !read("revision",value.revision,0))return false;
    }
    out=std::move(value);return true;
}
}
CoreStatus CoreAdminClient::publicMusicHistory(const std::string &backend,CoreHomePage &page,std::int64_t matchTrackId,std::string *proof){
    page={};if(proof)proof->clear();
    if(!hasDeviceCredential()||!safeId(backend))return last_={false,0,"Keine Geräteanmeldung"};
    auto route="/api/v1/addons/music/history?backendId="+queryEncode(backend)+"&limit=9";
    if(matchTrackId>0)route+="&nativeMatchTrackId="+std::to_string(matchTrackId);
    auto r=request("GET",route);auto st=status(r);if(!st.ok)return st;
    auto root=parse(r.body);auto *items=field(root.get(),"items");
    if(stringOf(root.get(),"backendId")!=backend||stringOf(root.get(),"playbackMode")!="local"||
       !boolOf(root.get(),"enabled")||!items||!json_object_is_type(items,json_type_array)||
       json_object_array_length(items)>9)return last_={false,r.http,"Ungültiger Musikverlauf"};
    std::set<std::int64_t> tracks;std::set<std::string> albums;
    for(size_t i=0;i<json_object_array_length(items);++i){
        auto *item=json_object_array_get_idx(items,i);
        const auto id=stringOf(item,"trackId"),title=stringOf(item,"title"),artist=stringOf(item,"artist"),
            album=stringOf(item,"album"),albumArtist=stringOf(item,"albumArtist"),albumId=stringOf(item,"albumId");
        std::int64_t track=0;
        auto parsed=std::from_chars(id.data(),id.data()+id.size(),track);
        if(parsed.ec!=std::errc{}||parsed.ptr!=id.data()+id.size()||track<=0||std::to_string(track)!=id||
           !tracks.insert(track).second)continue;
        if(proof&&track==matchTrackId){
            const auto v=stringOf(item,"nativeMatchProof");
            if(v.size()==32&&v.find_first_not_of("0123456789abcdef")==std::string::npos)*proof=v;
        }
        if(page.cards.size()>=12)continue;
        CoreHomeCard c;c.kind=CoreHomeCard::Kind::MusicHistory;c.historyTrackId=track;
        c.key="historymusic:track:"+id;c.title=title.empty()?"Titel "+id:title;
        c.subtitle="Titel";if(!artist.empty())c.subtitle+=" · "+artist;if(!album.empty())c.subtitle+=" · "+album;
        page.cards.push_back(c);
        if(page.cards.size()<12&&!album.empty()&&!albumId.empty()&&albums.insert(albumId).second){
            c.historyAlbum=true;c.historyAlbumId=albumId;c.key="historymusic:album:"+albumId;c.title=album;
            c.subtitle="Album";const auto &name=albumArtist.empty()?artist:albumArtist;if(!name.empty())c.subtitle+=" · "+name;
            page.cards.push_back(std::move(c));
        }
    }
    page.total=page.nextOffset=page.cards.size();return st;
}
CoreStatus CoreAdminClient::publicMusicArtwork(const std::string &backend,std::int64_t trackId,std::string &bytes){
    bytes.clear();
    if(!hasDeviceCredential()||!safeId(backend)||trackId<=0)return last_={false,0,"Musik-Artwork nicht verfügbar"};
    auto r=request("GET","/api/v1/addons/music/artwork?backendId="+queryEncode(backend)+"&trackId="+std::to_string(trackId),"","","","","",false,true);
    auto st=status(r);if(st.ok)bytes=std::move(r.body);return st;
}
CoreStatus CoreAdminClient::publicHomePage(const std::string &backend,HomeKind kind,
    const std::string &key,int limit,int offset,int year,CoreHomePage &page) {
    // An unsuccessful refresh must not retain an earlier authorization proof.
    page.recordingScope.clear();
    if(!hasDeviceCredential()||!safeId(backend)||limit<1||limit>((kind==HomeKind::Genre||kind==HomeKind::Folders||kind==HomeKind::Root)?100:30)||offset<0)
        return (last_={false,0,"Geräteanmeldung oder Home-Abfrage ungültig"});
    const auto scope="?backendId="+queryEncode(backend);
    const auto pagination="&limit="+std::to_string(limit)+"&offset="+std::to_string(offset);
    const bool history=IsPersonalHistory(kind);
    std::string route,requestedMovieGroup;
    switch(kind){
    case HomeKind::Continue: route="/api/v1/recording-playback-sessions/continue-watching"+scope;break;
    case HomeKind::Recent: route="/api/v1/recording-playback-sessions/recently-watched"+scope;break;
    case HomeKind::Genres: route="/api/v1/genres"+scope+pagination+"&locale=de";break;
    case HomeKind::Genre: route="/api/v1/genres/recordings"+scope+"&genreId="+queryEncode(key)+pagination+"&locale=de";break;
    case HomeKind::Folders: case HomeKind::Root:
        route="/api/v1/recordings"+scope+"&view=folders"+pagination;
        if(!key.empty())route+="&folderId="+queryEncode(key);
        break;
    case HomeKind::MovieCollection: {
        // A stable group key and its current representative rec_ identity.
        const auto slash=key.find('/');
        if(slash!=36||key.size()!=73||key.rfind("mc1_",0)!=0||
            !validPublicArtworkId(key.substr(4,32))||key.compare(37,4,"rec_")!=0||
            !validPublicArtworkId(key.substr(41)))
            return (last_={false,0,"Ungültige Filmreihen-ID"});
        requestedMovieGroup=key.substr(0,slash);
        route="/api/v1/recordings"+scope+"&view=movie-collection&movieCollectionOf="+
            queryEncode(key.substr(slash+1))+"&movieCollectionKey="+queryEncode(requestedMovieGroup)+pagination;
        break;
    }
    case HomeKind::MusicAlbums: case HomeKind::MusicGenres: case HomeKind::MusicFavorites: case HomeKind::MusicPlaylists: case HomeKind::MusicGenreTracks:
        return (last_={false,0,"Lokaler MP3-Katalog"});
    case HomeKind::MusicHistory:return publicMusicHistory(backend,page);
    case HomeKind::Photos: return (last_={false,0,"Lokale image_next-Bildquellen"});
    case HomeKind::Series: return (last_={false,0,"Serien benötigen die kanonische Gruppenprojektion"});
    case HomeKind::New: route="/api/v1/recordings"+scope+"&view=new"+pagination;break;
    case HomeKind::Movies: route="/api/v1/recordings"+scope+"&view=movies&movieReleaseYearFrom="+
        std::to_string(year-4)+"&movieReleaseYearTo="+std::to_string(year)+pagination;break;
    }
    const bool nativeMatch=backend=="default"&&(kind==HomeKind::Genre||kind==HomeKind::Folders||
        kind==HomeKind::Root||kind==HomeKind::New||kind==HomeKind::Movies||kind==HomeKind::MovieCollection);
    const bool requestedProof=nativeMatch&&!compactNativeMatchUnsupported_;
    auto r=request("GET",route+(requestedProof?"&nativeMatch=1":""));
    // Older Core query parsers reject the additive parameter as invalid_request.
    // Retry only that specific compatibility error, never 401/403 or provider
    // errors; keep the result of the same authenticated route.
    if(requestedProof&&r.http==400&&status(r).message=="invalid_request"){
        r=request("GET",route);
        if(r.ok())compactNativeMatchUnsupported_=true;
    }
    if(!status(r).ok)return last_;
    const auto root=parse(r.body);
    auto *items=field(root.get(),"items"),*paging=field(root.get(),"page");
    const auto invalid=[&](){return (last_={false,r.http,"Ungültige Public-v1-Home-Antwort"});};
    if(!json_object_is_type(items,json_type_array))return invalid();
    const auto n=json_object_array_length(items);
    CoreHomePage next;
    // The Core's opaque scoped projection proof is not an access token.
    // Older cores and ambiguous/mismatched headers leave this page online-only.
    const auto &proof=r.homeRecordingScope;
    if(!history&&r.homeBackend==backend&&proof.size()==68&&proof.rfind("vsr-",0)==0&&
       std::all_of(proof.begin()+4,proof.end(),[](unsigned char c){
           return (c>='0'&&c<='9')||(c>='a'&&c<='f');
       }))next.recordingScope=proof;
    size_t begin=0,end=n;
    if(history){
        if(stringOf(root.get(),"backendId")!=backend||n>100)return invalid();
        const auto scope=stringOf(root.get(),"historyScope");
        if(scope=="account"||scope=="device")next.historyScope=scope;
        next.total=n;begin=std::min(n,size_t(offset));end=std::min(n,begin+size_t(limit));
        next.nextOffset=int(end);next.hasMore=end<n;
    }else{
        next.total=integerOf(paging,"totalCount");
        if(next.total<0||integerOf(paging,"offset")!=offset||integerOf(paging,"limit")!=limit||
           n>size_t(limit)||!json_object_is_type(field(paging,"hasMore"),json_type_boolean))
            return invalid();
        next.nextOffset=offset+int(n);next.hasMore=boolOf(paging,"hasMore");
    }
    for(size_t i=begin;i<end;++i){
        auto *item=json_object_array_get_idx(items,i);
        CoreHomeCard card;
        if(kind==HomeKind::Genres){
            card.kind=CoreHomeCard::Kind::Genre;card.key=stringOf(item,"genreId");
            card.title=stringOf(item,"label");card.count=integerOf(item,"count");
            card.displayOrder=integerOf(item,"displayOrder",-1);
            card.subtitle=std::to_string(card.count)+" Aufnahmen";
            if(card.count<0)return invalid();
        }else if((kind==HomeKind::Folders||kind==HomeKind::Root)&&stringOf(item,"kind")=="folder"){
            card.kind=CoreHomeCard::Kind::Folder;card.key=stringOf(item,"folderId");
            card.title=stringOf(item,"name");card.count=integerOf(item,"recordingCount");
            card.subtitle=std::to_string(card.count)+" Aufnahmen";
            if(card.count<0)return invalid();
            // Folder artwork is a representative recording selected by Core,
            // not a locally guessed child or a new metadata lookup.
            auto representative=readSearchRecording(field(item,"representativeRecording"));
            if(representative.backendId==backend&&safeId(representative.id)&&
                representative.id.rfind("rec_",0)==0&&!representative.preferredArtworkId.empty())
                card.recording=std::move(representative);
        }else{
            if(!history&&stringOf(item,"backendId")!=backend)return invalid();
            card.recording=readSearchRecording(item);
            card.recording.backendId=backend;card.recording.nativeId.clear();
            card.recording.startTime=stringOf(item,"recordedAt");
            if(requestedProof&&!compactNativeMatchUnsupported_){
                card.recording.nativeMatchProof=readNativeMatchProof(item);
                auto *metadata=field(item,"cardMetadata");
                const auto number=[&](const char *key){
                    return int(std::clamp<std::int64_t>(integerOf(metadata,key,0),0,std::numeric_limits<int>::max()));
                };
                card.recording.cardSeason=number("seasonNumber");
                card.recording.cardEpisode=number("episodeNumber");
            }
            card.key=card.recording.id;card.title=card.recording.title;
            card.subtitle=card.recording.subtitle;
            card.position=integerOf(item,"positionSeconds");
            card.duration=integerOf(item,"durationSeconds");
            card.completed=boolOf(item,"completed");
            if(card.key.rfind("rec_",0)!=0)return invalid();
            if(card.title.empty())return (last_={false,r.http,"Core-Lesevertrag ohne Aufnahmetitel"});
            auto *movie=field(item,"movieCollection");
            const auto groupKey=stringOf(movie,"groupKey"),groupTitle=stringOf(movie,"title");
            if(groupKey.rfind("mc1_",0)==0&&validPublicArtworkId(groupKey.substr(4))&&!groupTitle.empty()){
                card.movieCollectionKey=groupKey;card.movieCollectionTitle=groupTitle;
            }
            if(kind==HomeKind::MovieCollection&&card.movieCollectionKey!=requestedMovieGroup)return invalid();
            if(kind==HomeKind::Genre&&key=="series"){
                auto *group=field(item,"seriesGrouping"),*meta=field(item,"cardMetadata");
                card.seriesKey=stringOf(group,"groupKey");
                if(card.seriesKey.rfind("sg1_",0)!=0||!validPublicArtworkId(card.seriesKey.substr(4)))return invalid();
                const auto cover=stringOf(item,"seriesCoverArtworkId"),coverGroup=stringOf(item,"seriesCoverGroupKey");
                if(validSeriesCoverArtworkId(cover)&&coverGroup.rfind("sg1_",0)==0&&validPublicArtworkId(coverGroup.substr(4))){
                    card.seriesCoverArtworkId=cover;card.seriesCoverGroupKey=coverGroup;
                }
                card.nativeSeriesMetadata=boolOf(group,"nativeMetadataAvailable");
                card.episodeTitle=stringOf(meta,"episodeName");
                if(card.episodeTitle.empty())card.episodeTitle=stringOf(item,"title");
                card.seriesTitle=stringOf(meta,"mediaType")=="series"?stringOf(meta,"title"):std::string{};
                if(card.seriesTitle.empty()||strcasecmp(card.seriesTitle.c_str(),card.episodeTitle.c_str())==0)
                    card.seriesTitle=stringOf(group,"folderTitle");
                if(card.seriesTitle.empty())card.seriesTitle=card.title;
                auto season=std::max<std::int64_t>(0,integerOf(meta,"seasonNumber",0));
                card.episodeOrder=std::max<std::int64_t>(0,integerOf(meta,"episodeNumber",0));
                // The Web uses the same manual hierarchy fields, including
                // named special/custom groups and episode ranges.
                auto *over=field(item,"seriesHierarchyOverride");
                card.nativeSeason=int(std::min<std::int64_t>(season,std::numeric_limits<int>::max()));
                card.nativeEpisode=int(std::min<std::int64_t>(card.episodeOrder,std::numeric_limits<int>::max()));
                if(over&&!readHierarchy(over,card.hierarchy))return invalid();
                const auto type=stringOf(over,"groupType"),label=stringOf(over,"groupLabel");
                const auto manualSeason=integerOf(over,"seasonNumber",0);
                bool applied=false;
                if(boolOf(over,"available")){
                    if(type=="season"&&manualSeason>0){season=manualSeason;applied=true;}
                    else if((type=="special"||type=="custom")&&!label.empty()){
                        card.seasonKey=type+":"+label;card.seasonTitle=label;
                        card.seasonOrder=integerOf(over,"sortOrder",0);
                        if(card.seasonOrder==0)card.seasonOrder=type=="special"?500:750;
                        applied=true;
                    }
                    if(applied){
                        const auto ep=integerOf(over,"episodeStart",0),end=integerOf(over,"episodeEnd",0);
                        if(ep>0)card.episodeOrder=ep;
                        if(end>0&&end>=ep)card.episodeEnd=end;
                    }
                }
                if(card.seasonKey.empty()){
                    card.seasonKey="season:"+std::to_string(season);
                    card.seasonTitle=season>0?"Staffel "+std::to_string(season):"Staffel unbekannt";
                    card.seasonOrder=season>0&&season<=100000?season*10:1000000;
                }
            }
        }
        if(!safeId(card.key)||card.title.empty())return invalid();
        next.cards.push_back(std::move(card));
    }
    page=std::move(next);return last_;
}

void GroupMovieCollectionCards(CoreHomePage &page) {
    std::map<std::string,size_t> groups;
    std::vector<CoreHomeCard> cards;
    cards.reserve(page.cards.size());
    for(auto &member:page.cards){
        if(member.kind!=CoreHomeCard::Kind::Recording||member.movieCollectionKey.empty()){
            cards.push_back(std::move(member));continue;
        }
        const auto placed=groups.emplace(member.movieCollectionKey,cards.size());
        if(placed.second){
            CoreHomeCard group;
            group.kind=CoreHomeCard::Kind::MovieCollection;
            group.key=member.movieCollectionKey;group.title=member.movieCollectionTitle;
            group.movieCollectionKey=member.movieCollectionKey;group.movieCollectionTitle=member.movieCollectionTitle;
            group.subtitle="Filmreihe";group.recording=std::move(member.recording);
            cards.push_back(std::move(group));
        }else{
            auto &group=cards[placed.first->second];
            // Use an actual member's authorized artwork and its exact ID.
            if(group.recording.preferredArtworkId.empty()&&!member.recording.preferredArtworkId.empty())
                group.recording=std::move(member.recording);
        }
    }
    // Preserve the authoritative recording count and next offset. The visible
    // page is grouped; opening a group fetches its complete current membership.
    for(auto &card:cards)if(card.kind==CoreHomeCard::Kind::MovieCollection)
        card.recording.nativeMatchProof.clear();
    page.cards=std::move(cards);
}

CoreStatus CoreAdminClient::publicHomeDirectory(const std::string &backend,HomeKind kind,CoreHomePage &page,const std::atomic<bool> &cancel) {
    // All facet/root pages are the existing public inventory. The UI groups
    // individual root leaves, just like Web Home; IDs and order stay canonical.
    const bool genres=kind==HomeKind::Genres;
    if(!genres&&kind!=HomeKind::Folders)return (last_={false,0,"Ungültige Home-Verzeichnisabfrage"});
    const int limit=genres?30:100;
    CoreHomePage result;
    CoreHomeCard root;root.kind=CoreHomeCard::Kind::Root;root.key="root";root.title="Hauptverzeichnis";
    std::set<std::string> seen;
    std::int64_t proofTotal=-1;
    for(int offset=0;!cancel.load();){
        CoreHomePage chunk;
        const auto status=publicHomePage(backend,kind,"",limit,offset,0,chunk);
        if(!status.ok)return status;
        if(offset==0){result.recordingScope=chunk.recordingScope;proofTotal=chunk.total;}
        else if(result.recordingScope!=chunk.recordingScope)result.recordingScope.clear();
        if(chunk.total!=proofTotal||chunk.nextOffset>proofTotal||
            chunk.hasMore!=(chunk.nextOffset<proofTotal))result.recordingScope.clear();
        const auto before=seen.size();
        for(auto &card:chunk.cards){
            if(!seen.insert(card.key).second){result.recordingScope.clear();continue;}
            if(genres){
                if(card.count>0)result.cards.push_back(std::move(card));
            }else if(card.kind==CoreHomeCard::Kind::Recording)root.children.push_back(std::move(card));
            else result.cards.push_back(std::move(card));
        }
        if(!chunk.hasMore)break;
        if(chunk.nextOffset<=offset||chunk.nextOffset>1000000||seen.size()==before)
            return (last_={false,0,"Home-Verzeichnisseiten ohne Fortschritt"});
        offset=chunk.nextOffset;
    }
    if(cancel.load())return (last_={false,0,"Home-Verzeichnisabfrage beendet"});
    if(genres){
        std::stable_sort(result.cards.begin(),result.cards.end(),[](const auto &a,const auto &b){
            if(a.displayOrder<0)return false;
            if(b.displayOrder<0)return true;
            return a.displayOrder<b.displayOrder;
        });
    }else if(!root.children.empty()){
        root.count=root.children.size();root.subtitle=std::to_string(root.count)+" Aufnahmen";
        result.cards.insert(result.cards.begin(),std::move(root));
    }
    result.total=result.nextOffset=int(result.cards.size());
    page=std::move(result);return last_;
}

CoreStatus CoreAdminClient::publicSeriesMember(const CoreSearchRecording &row,CoreHomeCard &member,const std::atomic<bool> &cancel){
    if(!metadataIdentity(row))return (last_={false,0,"Ungültige Aufnahme-ID"});
    for(int offset=0;!cancel.load();){
        CoreHomePage page;
        auto result=publicHomePage(row.backendId,HomeKind::Genre,"series",100,offset,0,page);
        if(!result.ok)return result;
        for(auto &card:page.cards)if(card.recording.id==row.id&&card.recording.backendId==row.backendId){
            if(card.hierarchy.available&&card.hierarchy.revision<=0)
                return (last_={false,0,"Revision der Serienzuordnung fehlt"});
            member=std::move(card);return last_;
        }
        if(!page.hasMore)return (last_={false,404,"Aufnahme nicht in der Serienansicht"});
        if(page.nextOffset<=offset)return (last_={false,0,"Ungültige Serienseite"});
        offset=page.nextOffset;
    }
    return (last_={false,0,"Serienabfrage beendet"});
}
CoreStatus CoreAdminClient::setPublicSeriesHierarchy(const CoreSearchRecording &row,const CoreSeriesHierarchy &desired,
        int expectedRevision,CoreSeriesHierarchy &confirmed){
    if(!metadataIdentity(row)||expectedRevision<0)return (last_={false,0,"Ungültige Serienzuordnung"});
    const auto body=desired.available?encodeBody({{"recordingId",row.id},{"operation","set"},
        {"groupType",desired.groupType},{"groupLabel",desired.groupLabel}}, {},
        {{"seasonNumber",desired.season},{"episodeStart",desired.episodeStart},{"episodeEnd",desired.episodeEnd},
         {"sortOrder",desired.sortOrder},{"expectedRevision",expectedRevision}}):
        encodeBody({{"recordingId",row.id},{"operation","clear"}},{},{{"expectedRevision",expectedRevision}});
    const auto reply=request("POST","/api/v1/backends/"+row.backendId+"/recordings/series-hierarchy",body);
    if(!status(reply).ok)return last_;
    const auto root=parse(reply.body);CoreSeriesHierarchy next;
    if(stringOf(root.get(),"recordingId")!=row.id||stringOf(root.get(),"backendId")!=row.backendId||
       !readHierarchy(root.get(),next)||next.available!=desired.available||
       (next.available&&(next.revision<=0||next.groupType!=desired.groupType||
        next.groupLabel!=desired.groupLabel||next.season!=desired.season||next.episodeStart!=desired.episodeStart||
        next.episodeEnd!=desired.episodeEnd||next.sortOrder!=desired.sortOrder)))
        return (last_={false,reply.http,"Serienzuordnung nicht bestätigt"});
    confirmed=std::move(next);return last_;
}
CoreStatus CoreAdminClient::publicSeriesPage(const std::string &backend,CoreHomePage &page,const std::atomic<bool> &cancel) {
    // Same genre membership and opaque grouping contract as the Web. Never
    // enumerate native recording paths, title-match groups or fetch rich detail
    // per member. Page until the authoritative total is complete.
    std::map<std::string,CoreHomeCard> groups;
    std::set<std::string> seen;
    std::int64_t expected=-1;
    std::string recordingScope;
    auto invalid=[&](){return (last_={false,0,"Inkonsistente öffentliche Serienseite"});};
    for(int offset=0;!cancel.load();){
        CoreHomePage members;
        const auto status=publicHomePage(backend,HomeKind::Genre,"series",100,offset,0,members);
        if(!status.ok)return status;
        if(offset==0)recordingScope=members.recordingScope;
        else if(recordingScope!=members.recordingScope)recordingScope.clear();
        if(expected<0)expected=members.total;
        if(expected!=members.total||expected>std::numeric_limits<int>::max()||offset>expected||
            members.cards.size()!=size_t(std::min<std::int64_t>(100,expected-offset))||
            members.hasMore!=(members.nextOffset<expected))return invalid();
        for(auto &member:members.cards){
            if(!seen.insert(member.recording.id).second||member.seriesKey.empty())return invalid();
            auto &group=groups[member.seriesKey];
            if(group.key.empty()){
                group.kind=CoreHomeCard::Kind::Series;group.key=member.seriesKey;group.title=member.seriesTitle;
                group.nativeSeriesMetadata=member.nativeSeriesMetadata;
            }else if(member.nativeSeriesMetadata&&!group.nativeSeriesMetadata){
                group.title=member.seriesTitle;group.nativeSeriesMetadata=true;
            }
            // A direct manual group cover takes precedence over alias matches
            // and ordinary episode posters; season and episode artwork stays separate.
            if(!member.seriesCoverArtworkId.empty()&&
               (group.seriesCoverGroupKey.empty()||
                (group.seriesCoverGroupKey!=group.key&&member.seriesCoverGroupKey==group.key))){
                group.recording=member.recording;
                group.recording.preferredArtworkId=member.seriesCoverArtworkId;
                group.seriesCoverGroupKey=member.seriesCoverGroupKey;
            }else if(group.recording.preferredArtworkId.empty()&&!member.recording.preferredArtworkId.empty())
                group.recording=member.recording;
            ++group.count;
            const auto key=group.key+"/"+member.seasonKey;
            auto season=std::find_if(group.children.begin(),group.children.end(),[&](const auto &v){return v.key==key;});
            if(season==group.children.end()){
                CoreHomeCard card;card.kind=CoreHomeCard::Kind::Season;card.key=key;
                card.title=member.seasonTitle;card.seasonOrder=member.seasonOrder;
                group.children.push_back(std::move(card));season=std::prev(group.children.end());
            }
            if(season->recording.preferredArtworkId.empty()&&!member.recording.preferredArtworkId.empty())
                season->recording=member.recording;
            member.title=member.episodeTitle.empty()?member.title:member.episodeTitle;
            member.subtitle=member.episodeOrder>0?"Folge "+std::to_string(member.episodeOrder):std::string{};
            if(member.episodeOrder>0&&member.episodeEnd>member.episodeOrder)
                member.subtitle+="–"+std::to_string(member.episodeEnd);
            ++season->count;season->children.push_back(std::move(member));
        }
        if(!members.hasMore)break;
        if(members.nextOffset<=offset)return invalid();
        offset=members.nextOffset;
    }
    if(cancel.load())return (last_={false,0,"Serienabfrage beendet"});
    auto titleLess=[](const auto &a,const auto &b){
        const int cmp=std::strcoll(a.title.c_str(),b.title.c_str());
        return cmp!=0?cmp<0:a.key<b.key;
    };
    CoreHomePage result;result.recordingScope=std::move(recordingScope);
    for(auto &entry:groups){
        auto &group=entry.second;
        group.recording.nativeMatchProof.clear();
        for(auto &season:group.children){
            season.recording.nativeMatchProof.clear();
            std::sort(season.children.begin(),season.children.end(),[&](const auto &a,const auto &b){
                if(a.episodeOrder!=b.episodeOrder){
                    if(!a.episodeOrder)return false;
                    if(!b.episodeOrder)return true;
                    return a.episodeOrder<b.episodeOrder;
                }
                return titleLess(a,b);
            });
            season.subtitle=std::to_string(season.count)+(season.count==1?" Folge":" Folgen");
        }
        std::sort(group.children.begin(),group.children.end(),[&](const auto &a,const auto &b){
            return a.seasonOrder!=b.seasonOrder?a.seasonOrder<b.seasonOrder:titleLess(a,b);
        });
        group.subtitle=std::to_string(group.children.size())+(group.children.size()==1?" Staffel":" Staffeln")+
            " · "+std::to_string(group.count)+(group.count==1?" Folge":" Folgen");
        result.cards.push_back(std::move(group));
    }
    std::sort(result.cards.begin(),result.cards.end(),titleLess);
    result.total=result.nextOffset=int(result.cards.size());
    page=std::move(result);return last_;
}

CoreStatus CoreAdminClient::repairPublicSeriesCard(CoreHomeCard &group){
    if(group.kind!=CoreHomeCard::Kind::Series)return (last_={false,0,"Keine Seriengruppe"});
    if(group.nativeSeriesMetadata&&!group.recording.preferredArtworkId.empty())
        return (last_={true,200,"Seriengruppe vollständig"});
    // Match Web's representative read without changing opaque group membership.
    CoreHomeCard *season=nullptr,*member=nullptr;
    for(auto &candidate:group.children){
        for(auto &episode:candidate.children){
            if(episode.recording.id.rfind("rec_",0)==0&&!episode.recording.backendId.empty()){
                season=&candidate;member=&episode;break;
            }
        }
        if(member)break;
    }
    if(!member)return (last_={true,200,"Keine repräsentative Folge"});
    CoreSearchEvent detail;
    const auto read=publicRecordingDetail(member->recording,detail);
    if(!read.ok)return read;
    const bool series=detail.metadataContentKind=="series"||detail.metadataContentKind=="series-episode";
    const bool available=detail.recordingMetadata.state!="absent"||!detail.recordingMetadata.gallery.empty();
    if(available){
        auto title=detail.metadataSeriesTitle;
        if(title.empty()&&detail.metadataContentKind=="series")title=detail.metadataProviderTitle;
        const auto &episode=member->episodeTitle.empty()?member->title:member->episodeTitle;
        if(!title.empty()&&strcasecmp(title.c_str(),episode.c_str())!=0)group.title=title;
        if(series)group.nativeSeriesMetadata=true;
        const auto &poster=detail.posterArtworkId;
        if(!poster.empty()){
            // Preserve explicit/manual covers and pair artwork with its owner ID.
            auto row=member->recording;row.preferredArtworkId=poster;
            if(member->recording.preferredArtworkId.empty())member->recording=row;
            row.nativeMatchProof.clear(); // representative artwork is not a recording card
            if(season->recording.preferredArtworkId.empty())season->recording=row;
            if(group.recording.preferredArtworkId.empty())group.recording=row;
        }
    }
    return read;
}

CoreStatus CoreAdminClient::homePage(const std::string &backend,HomeKind kind,
    const std::string &key,int limit,int offset,int year,CoreHomePage &page) {
    std::string route,method="GET",body;
    const auto b=queryEncode(backend);
    const auto pagination="&limit="+std::to_string(limit)+"&offset="+std::to_string(offset);
    switch(kind){
    case HomeKind::Continue: case HomeKind::Recent:
        method="POST";route=kind==HomeKind::Continue?"/api/media/continue-watching":"/api/media/recently-watched";
        body=encodeBody({{"operation","list"},{"backendId",backend}},{});
        break;
    case HomeKind::Genres:route="/api/metadata/genres?backend="+b+"&scope=recordings&locale=de";break;
    case HomeKind::Genre:route="/api/metadata/genres/recordings?backend="+b+"&genre="+queryEncode(key)+pagination;break;
    case HomeKind::Folders: case HomeKind::Root:
        route="/api/vdr/recordings/folder?backend="+b+"&path="+queryEncode(key)+pagination;break;
    case HomeKind::MovieCollection:return (last_={false,0,"Filmreihen verwenden ausschließlich Public API v1"});
    case HomeKind::MusicAlbums: case HomeKind::MusicGenres: case HomeKind::MusicFavorites: case HomeKind::MusicPlaylists: case HomeKind::MusicGenreTracks:
        return (last_={false,0,"Lokaler MP3-Katalog"});
    case HomeKind::MusicHistory:return publicMusicHistory(backend,page);
    case HomeKind::Photos:return (last_={false,0,"Lokale image_next-Bildquellen"});
    case HomeKind::Series:return (last_={false,0,"Serien verwenden ausschließlich Public API v1"});
    case HomeKind::New:route="/api/vdr/recordings/query?backend="+b+"&sort=startTime&order=desc"+pagination;break;
    case HomeKind::Movies:route="/api/vdr/recordings/query?backend="+b+"&sort=movieReleaseDate&order=desc&movieReleaseYearFrom="+
        std::to_string(year-4)+"&movieReleaseYearTo="+std::to_string(year)+pagination;break;
    }
    const auto r=request(method,route,body);
    if(!status(r).ok)return last_;
    if(!parseHomePage(r.body,backend,kind,key,offset,page))last_={false,r.http,"Ungültige Home-Antwort"};
    return last_;
}

CoreStatus CoreAdminClient::backends(std::vector<CoreItem> &items) {
    const Reply r = request("GET", "/api/v1/backends?limit=100&sort=backendId&order=asc");
    if (!status(r).ok) return last_;
    if (!parseItems(r.body, items, "backendId")) {
        last_ = {false,r.http,"Ungültige Backend-Liste"}; return last_;
    }
    return last_;
}
CoreStatus CoreAdminClient::addon(const std::string &id, CoreAddon &state) {
    if (idPath(id).empty()) return {false,0,"Ungültiges Backend"};
    const Reply r = request("GET", "/api/v1/addons/rectools/activation?backendId=" + id);
    if (!status(r).ok) return last_;
    if (!parseAddon(r.body, state) || state.backendId != id) {
        last_ = {false,r.http,"Ungültiger Addon-Status"};
    }
    return last_;
}
CoreStatus CoreAdminClient::setAddon(const CoreAddon &prev, bool enabled,
                                     CoreAddon &updated) {
    if (!safeId(prev.backendId) || prev.revision < 0)
        return {false,0,"Addon-Revision nicht verfügbar"};
    const std::string body = encodeBody({{"backendId",prev.backendId}},
        {{"desiredEnabled",enabled}},{{"expectedRevision",prev.revision}});
    const Reply r = request("POST", "/api/v1/addons/rectools/activation", body);
    if (!status(r).ok) return last_;
    if (!parseAddon(r.body, updated) || updated.backendId != prev.backendId ||
        updated.enabled != enabled) {
        last_ = {false,r.http,"Addon-Readback nicht bestätigt"};
    }
    return last_;
}
CoreStatus CoreAdminClient::encoding(const std::string &id, CoreEncoding &state) {
    if (!safeId(id)) return {false,0,"Ungültiges Backend"};
    const Reply r = request("GET", "/api/v1/addons/media-tools/encoding?backendId=" + id);
    if (!status(r).ok) return last_;
    if (!parseEncoding(r.body, state) || state.backendId != id)
        last_ = {false,r.http,"Ungültiger Encoding-Status"};
    return last_;
}
CoreStatus CoreAdminClient::setEncoding(const CoreEncoding &prev,
        const CoreEncoding &desired, CoreEncoding &updated) {
    if (!safeId(prev.backendId) || prev.backendId != desired.backendId ||
        prev.revision.size() != 16 || desired.importCrf < 0 || desired.importCrf > 51 ||
        desired.shrinkCrf < 0 || desired.shrinkCrf > 51)
        return {false,0,"Encoding-Eingaben ungültig"};
    const std::string body = encodeBody(
        {{"backendId",prev.backendId},{"revision",prev.revision},
         {"importPreset",desired.importPreset},{"shrinkPreset",desired.shrinkPreset}},
        {},{{"importCrf",desired.importCrf},{"shrinkCrf",desired.shrinkCrf}});
    const Reply r = request("POST", "/api/v1/addons/media-tools/encoding", body);
    if (!status(r).ok) return last_;
    if (!parseEncoding(r.body, updated) || updated.backendId != prev.backendId)
        last_ = {false,r.http,"Encoding-Readback nicht bestätigt"};
    return last_;
}
CoreStatus CoreAdminClient::accounts(std::vector<CoreItem> &items) {
    const Reply r = request("GET", "/api/v1/accounts?limit=100&sort=accountId&order=asc");
    if (!status(r).ok) return last_;
    if (!parseItems(r.body, items, "accountId"))
        last_ = {false,r.http,"Ungültige Kontenliste"};
    return last_;
}
CoreStatus CoreAdminClient::changeAccount(const CoreItem &item,
        const std::string &displayName, bool changeActive, bool active) {
    const std::string id = idPath(item.id);
    if (id.empty() || (!changeActive &&
        (displayName.empty() || displayName.size() > 128)))
        return {false,0,"Ungültiges Konto oder Anzeigename"};
    const std::string path = "/api/v1/accounts/" + id;
    const Reply fresh = request("GET", path);
    if (!status(fresh).ok) return last_;
    const auto root = parse(fresh.body);
    if (fresh.etag.empty() || stringOf(root.get(),"accountId") != id)
        return (last_ = {false,fresh.http,"Konto-Revision nicht verfügbar"});
    // One deliberate mutation, no retry on uncertainty, conflicts or loss.
    const std::string body = changeActive ?
        encodeBody({},{{"active",active}}) :
        encodeBody({{"displayName",displayName}},{});
    const Reply changed = request("POST", path, body, fresh.etag);
    if (!status(changed).ok) return last_;
    const auto after = parse(changed.body);
    if (stringOf(after.get(),"accountId") != id ||
        (changeActive && boolOf(after.get(),"active") != active) ||
        (!changeActive && stringOf(after.get(),"displayName") != displayName))
        return (last_ = {false,changed.http,"Kontenänderung nicht bestätigt"});
    return last_;
}
CoreStatus CoreAdminClient::devices(std::vector<CoreItem> &items) {
    const Reply r = request("GET", "/api/v1/devices?limit=100");
    if (!status(r).ok) return last_;
    if (!parseItems(r.body, items, "deviceId"))
        last_ = {false,r.http,"Ungültige Geräteliste"};
    return last_;
}
CoreStatus CoreAdminClient::revokeDevice(const CoreItem &item) {
    const std::string id = idPath(item.id);
    if (id.empty() || item.revoked)
        return {false,0,"Geräteauswahl ungültig oder bereits widerrufen"};
    const std::string path = "/api/v1/devices/" + id + "/lifecycle";
    const Reply fresh = request("GET", path);
    if (!status(fresh).ok) return last_;
    const auto root = parse(fresh.body);
    if (fresh.etag.empty() || stringOf(root.get(),"deviceId") != id)
        return (last_ = {false,fresh.http,"Geräte-Revision nicht verfügbar"});
    if (boolOf(root.get(),"revoked"))
        return (last_ = {false,fresh.http,"Gerät bereits widerrufen"});
    const Reply changed = request("POST", path, "{}", fresh.etag);
    if (!status(changed).ok) return last_;
    const auto after = parse(changed.body);
    if (stringOf(after.get(),"deviceId") != id ||
        !boolOf(after.get(),"revoked"))
        return (last_ = {false,changed.http,"Geräte-Widerruf nicht bestätigt"});
    return last_;
}

} // namespace suiteosd
