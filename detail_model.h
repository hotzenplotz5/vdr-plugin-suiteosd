#ifndef SUITEOSD_DETAIL_MODEL_H
#define SUITEOSD_DETAIL_MODEL_H

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <cstdint>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace suiteosd {

// A neutral presentation fallback, not an artwork asset or metadata claim.
inline const char* MissingArtworkLabel(bool loading=false)
{
    return loading ? "Artwork wird geladen …" : "No Artwork";
}

// A native player observation is neither elapsed wall time nor a saved resume
// file. Unknown/invalid frame data must never become an explicit zero reset.
struct NativeReplayPosition {
    int positionSeconds=0, durationSeconds=0;
    bool lastFrame=false;
};
inline std::optional<NativeReplayPosition> ObserveNativeReplayPosition(
    bool observed,int currentFrame,int totalFrame,double framesPerSecond)
{
    if(!observed||currentFrame<0||totalFrame<0||currentFrame>totalFrame||
       !std::isfinite(framesPerSecond)||framesPerSecond<=0.0)return std::nullopt;
    const double position=std::floor(currentFrame/framesPerSecond);
    const double duration=std::ceil((static_cast<double>(totalFrame)+1.0)/framesPerSecond);
    if(position>std::numeric_limits<int>::max()||
       duration>std::numeric_limits<int>::max())return std::nullopt;
    return NativeReplayPosition{static_cast<int>(position),static_cast<int>(duration),currentFrame==totalFrame};
}
// Last frame alone is not completion. Require the native control's automatic
// terminal result, normal forward playback and a finished recording.
inline std::optional<NativeReplayPosition> NativeTerminalProgress(
    std::optional<NativeReplayPosition> sample,bool automaticEnd,bool normalForward,bool finishedRecording)
{
    if(sample&&sample->lastFrame&&automaticEnd&&normalForward&&finishedRecording)
        sample->positionSeconds=sample->durationSeconds;
    return sample;
}

// A stop must not discard an already-started baseline read merely because
// its worker is still running. Never start a replacement baseline at stop.
enum class NativeReplayWriteDecision {Discard,Wait,Ready};
inline NativeReplayWriteDecision NativeReplayWriteState(
    const std::optional<NativeReplayPosition> &position,bool currentProfile,bool validBaseline,bool ready)
{
    if(!position||position->positionSeconds<=0||position->positionSeconds>position->durationSeconds||
       (position->positionSeconds==position->durationSeconds&&!position->lastFrame)||
       !currentProfile||!validBaseline)return NativeReplayWriteDecision::Discard;
    return ready?NativeReplayWriteDecision::Ready:NativeReplayWriteDecision::Wait;
}

struct PersonCredit {
    std::string name, role, character, portraitPath;
    std::string portraitArtworkId{};
};

struct DetailArtwork {
    std::string id,label,orientation;
};

// Circular selection shared by recording and replay galleries. Empty
// collections have no selectable image; never index an empty vector.
inline int NextDetailArtworkIndex(int current,int count,int direction)
{
    if(count<=0)return 0;
    current=std::clamp(current,0,count-1);
    if(direction<0)return current==0?count-1:current-1;
    if(direction>0)return current==count-1?0:current+1;
    return current;
}

// Own values only. No borrowed VDR or TVScraper pointers survive a service call.
struct DetailMetadata {
    std::string title, episode, overview, release, fanartPath, posterPath;
    std::vector<std::string> genres;
    std::vector<PersonCredit> people;
    int runtime = 0, season = 0, episodeNumber = 0;
    float rating = 0;
    std::string state, source, firstAired, originalTitle, tagline;
    bool settlementKnown=false, settled=false, loading=false;
    std::string collectionName, statusText;
    std::vector<std::string> productionCountries, networks;
    std::int64_t voteCount=0, recordingDurationSeconds=0, sizeMb=0, absoluteEpisodeNumber=0;
    std::vector<DetailArtwork> gallery;
};

// Source evidence, not a local enrichment job or an invented provider state.
inline std::string MetadataStatus(const DetailMetadata &data)
{
    if(data.loading)return "Suite-Metadaten werden geladen …";
    if(data.settlementKnown&&!data.settled)return "Metadaten noch nicht abschließend ermittelt";
    if(data.state=="absent")return "Keine erweiterten Metadaten vorhanden";
    if(data.state=="partial")return "Metadaten teilweise verfügbar";
    return {};
}
inline std::string EmptyCreditsText(const DetailMetadata &data)
{
    if(data.loading)return "Mitwirkende werden geladen …";
    if(data.settlementKnown&&!data.settled)return "Mitwirkende noch nicht ermittelt";
    return "Keine Mitwirkenden verfügbar";
}
// Display labels only; keep the exact provider/API role for identity and search.
inline std::string CreditRoleLabel(const std::string &role)
{
    if(role=="actor")return "Schauspiel";
    if(role=="director")return "Regie";
    if(role=="writer")return "Drehbuch";
    if(role=="producer")return "Produktion";
    return role;
}
// Clip at UTF-8 character boundaries, never through a glyph or a byte sequence.
template<class Measure> inline std::string EllipsizeUtf8(std::string value,int maxWidth,Measure measure)
{
    if(maxWidth<=0)return {};
    if(measure(value)<=maxWidth)return value;
    const std::string ellipsis="…";
    if(measure(ellipsis)>maxWidth)return {};
    while(!value.empty()&&measure(value+ellipsis)>maxWidth){
        size_t end=value.size()-1;
        while(end>0&&(static_cast<unsigned char>(value[end])&0xC0)==0x80)--end;
        value.resize(end);
    }
    return value+ellipsis;
}

inline std::string RecordingDisplayTitle(const DetailMetadata &data,const std::string &fallback)
{
    return data.title.empty()?fallback:data.title;
}
inline std::string RecordingEpisodeLabel(const DetailMetadata &data)
{
    std::string label;
    if(data.season>0&&data.episodeNumber>0)
        label="S"+std::to_string(data.season)+" E"+std::to_string(data.episodeNumber);
    if(!data.episode.empty()&&data.episode!=data.title)
        label+=(label.empty()?"":" · ")+data.episode;
    return label;
}

// History captions use explicit canonical series metadata, never file paths.
inline std::string HistoryEpisodeLabel(const DetailMetadata &data)
{
    const auto number=[](int n){return (n<10?std::string("0"):std::string{})+std::to_string(n);};
    std::string label;
    if(data.season>0&&data.episodeNumber>0)label="S"+number(data.season)+" E"+number(data.episodeNumber);
    if(!data.episode.empty()&&data.episode!=data.title)label+=(label.empty()?"":" · ")+data.episode;
    return label;
}

inline std::string HeroFacts(const DetailMetadata &data)
{
    std::string result;
    auto add=[&](const std::string &value) {
        if (!value.empty()) result += (result.empty() ? "" : "  ·  ") + value;
    };
    const auto &date=data.release.empty()?data.firstAired:data.release;
    if (date.size() >= 4 &&
        std::all_of(date.begin(),date.begin()+4,[](char c){return c>='0'&&c<='9';}))
        add(date.substr(0,4));
    else add(date);
    if (data.runtime > 0) add(std::to_string(data.runtime)+" Min.");
    for (const auto &genre:data.genres) add(genre);
    if (data.season>0) {
        std::string episode="Staffel "+std::to_string(data.season);
        if (data.episodeNumber>0) episode+=", Folge "+std::to_string(data.episodeNumber);
        add(episode);
    }
    return result;
}

// Additional canonical facts share the existing scrollable text area. Keep
// provider runtime and measured recording duration distinct, and omit unknowns.
inline std::string RecordingDetailText(const DetailMetadata &data,const std::string &description)
{
    std::string result=description.empty()?"Keine Beschreibung vorhanden.":description;
    std::string facts;
    auto add=[&](const std::string &label,const std::string &value){
        if(!value.empty())facts+="\n"+label+": "+value;
    };
    auto join=[](const std::vector<std::string> &values){
        std::string out;
        for(const auto &value:values)if(!value.empty())out+=(out.empty()?"":", ")+value;
        return out;
    };
    add("Filmreihe",data.collectionName);
    add("Originaltitel",data.originalTitle!=data.title?data.originalTitle:std::string{});
    add("Tagline",data.tagline);
    add("Veröffentlichung",data.release);
    add("Erstausstrahlung",data.firstAired!=data.release?data.firstAired:std::string{});
    add("Produktionsländer",join(data.productionCountries));
    add("Sendernetzwerke",join(data.networks));
    add("Status",data.statusText);
    if(data.absoluteEpisodeNumber>0)add("Absolute Episodennummer",std::to_string(data.absoluteEpisodeNumber));
    if(data.voteCount>0)add("Anzahl Bewertungen",std::to_string(data.voteCount));
    if(data.recordingDurationSeconds>0){
        const auto seconds=data.recordingDurationSeconds;
        std::string duration;
        if(seconds>=3600)duration=std::to_string(seconds/3600)+" Std. ";
        duration+=std::to_string(seconds/60%60)+" Min.";
        if(seconds%60)duration+=" "+std::to_string(seconds%60)+" Sek.";
        add("Aufnahmedauer",duration);
    }
    if(data.sizeMb>0)add("Aufnahmegröße",std::to_string(data.sizeMb)+" MB");
    if(!facts.empty())result+="\n\nWEITERE INFORMATIONEN"+facts;
    return result;
}

// Native programme text remains available even when the optional scraper
// returns no rich data. Do not mix Recording-only duration/size into EPG.
inline std::string EpgDetailText(const DetailMetadata &data,const std::string &description)
{
    const auto facts=HeroFacts(data);
    std::string result=facts.empty()?"":facts+"\n\n";
    result+=data.overview.empty()?(description.empty()?"Keine EPG-Beschreibung vorhanden.":description):data.overview;
    if(!data.overview.empty()&&!description.empty()&&description!=data.overview)
        result+="\n\nEPG: "+description;
    return result;
}

inline void AddCredit(DetailMetadata &data, PersonCredit credit)
{
    if (credit.name.empty()) return;
    for (auto &existing : data.people) {
        if (std::tie(existing.name, existing.role, existing.character) !=
            std::tie(credit.name, credit.role, credit.character)) continue;
        if (existing.portraitPath.empty()) existing.portraitPath = credit.portraitPath;
        if (existing.portraitArtworkId.empty()) existing.portraitArtworkId = credit.portraitArtworkId;
        return;
    }
    data.people.push_back(std::move(credit));
}

inline std::string CreditText(const DetailMetadata &data)
{
    std::string result;
    for (const auto &credit : data.people) {
        if (!result.empty()) result += "\n";
        result += credit.name + " · " + credit.role;
        if (!credit.character.empty()) result += " · " + credit.character;
    }
    return result;
}

// Bounded, horizontally scrollable cast rail; no fixed total cast limit.
struct CreditNavigation {
    bool active = false;
    int selected = 0;
    int first = 0;
    static constexpr int visible = 6;
    void Open() { active = true; selected = first = 0; }
    void Close() { active = false; selected = first = 0; }
    void Reconcile(int count) { if(count<=0)Close();else Move(0,count); }
    void Move(int delta, int count)
    {
        selected = std::clamp(selected + delta, 0, std::max(0, count - 1));
        if (selected < first) first = selected;
        if (selected >= first + visible) first = selected - visible + 1;
        first = std::clamp(first, 0, std::max(0, count - visible));
    }
};
} // namespace suiteosd
#endif
