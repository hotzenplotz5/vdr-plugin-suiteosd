#ifndef SUITEOSD_CORE_ADMIN_CLIENT_H
#define SUITEOSD_CORE_ADMIN_CLIENT_H
#include <cstdint>
#include <atomic>
#include <string>
#include <vector>
#include <tuple>
#include "detail_model.h"
#include "music_home.h"
#include "photo_home.h"

namespace suiteosd {
class RecordingProjectionFence;

// Suite-owned operations use existing backend grants and owner contracts.
// Browser-only administration retains Browser Session + CSRF; supported
// Public-v1 Device operations use the existing explicitly granted credentials.
// Native VDR-root privileges do not authorize Core mutations.
struct CoreStatus {
    bool ok = false;
    long http = 0;
    std::string message;

    // Only fixed, known API codes may cross into the native replay log.
    const char *nativeReplayDiagnosticCode() const {
        if(message=="recording_playback_account_revision_conflict") return "recording_playback_account_revision_conflict";
        if(message=="recording_native_evidence_unmatched") return "recording_native_evidence_unmatched";
        if(message=="recording_native_identity_changed") return "recording_native_identity_changed";
        if(message=="recording_progress_revision_conflict") return "recording_progress_revision_conflict";
        if(message=="recording_progress_session_not_owned") return "recording_progress_session_not_owned";
        if(message=="recording_native_evidence_unavailable") return "recording_native_evidence_unavailable";
        if(message=="recording_native_history_write_failed") return "recording_native_history_write_failed";
        if(message=="recording_progress_context_forbidden") return "recording_progress_context_forbidden";
        if(message=="recording_progress_context_unavailable") return "recording_progress_context_unavailable";
        return "unclassified";
    }
};
// Presentation only: an HTTP response is not a failed network connection.
inline std::string HomeReadStatusText(const CoreStatus &status) {
    if(status.http==502||status.http==503||status.http==504)
        return "Core vorübergehend nicht verfügbar (HTTP "+std::to_string(status.http)+")";
    return status.message.empty()?"Daten vorübergehend nicht verfügbar":status.message;
}
struct CoreItem {
    std::string id;
    std::string name;
    bool active = false;
    bool revoked = false;
};
struct CoreAddon {
    std::string backendId;
    bool enabled = false;
    std::int64_t revision = -1;
};
struct CoreEncoding {
    std::string backendId;
    std::string revision;
    int importCrf = 23;
    int shrinkCrf = 25;
    std::string importPreset;
    std::string shrinkPreset;
};

// Read-only projections of the existing Web search contracts. Preserve the
// server's ordering, counts, identities and match reasons; no second index.
struct CoreSearchRecording {
    std::string id, backendId, nativeId, title, subtitle, startTime;
    std::string person, role, character, matchReason, artworkUrl, personKey;
    std::string preferredArtworkId, description;
    bool artworkAvailable=false;
    std::string portraitRecordingId,portraitArtworkId;
    bool canonicalTitle=false;
    // Only populated from authenticated compact recording cards (not search or groups).
    std::string nativeMatchProof;
    int cardSeason=0,cardEpisode=0;
};
struct CoreMetadataCandidate {
    std::string kind,providerId,externalNamespace,externalId,parentExternalId;
    std::string title,originalTitle,overview,releaseDate,posterReference;
    std::string backdropReference;
    int season=0,episode=0;
    bool facetsAvailable=false;
    std::vector<std::string> genres;
    std::string collectionId,collectionName;
};
struct CoreMovieCastMember {
    std::string externalId;
    std::string name;
    std::string role;
    std::string characterName;
    std::string profileReference;
    int order = 0;
};

struct CoreMovieResolution {
    std::string status;
    CoreMetadataCandidate movie;
    bool castAvailable = false;
    std::vector<CoreMovieCastMember> cast;
};

struct CoreSeriesResolution {
    std::string status;
    CoreMetadataCandidate series,episode,season;
};

struct CoreMetadataPage {
    std::vector<CoreMetadataCandidate> candidates;
    bool truncated=false;
};
struct CoreManualMetadata {
    bool found=false;
    int revision=0;
    CoreMetadataCandidate candidate;
};
struct CoreRecordingGenre {
    std::string recordingId, backendId, selectedGenreId;
    std::vector<CoreItem> genres;
};
struct CoreSearchEvent {
    std::string eventId, backendId, channelId, channelName, title, subtitle;
    std::string description, startTime, endTime, person, role, matchReason, artworkUrl, personKey;
    std::string nativeMatchProof;
    DetailMetadata recordingMetadata;
    std::string posterArtworkId, fanartArtworkId;
    std::string metadataSeriesTitle,metadataProviderTitle,metadataContentKind;
    bool artworkAvailable=false;
};
struct CoreSearchPerson {
    std::string name, role, imageUrl;
    std::int64_t recordingCount = 0, epgCount = 0;
    std::string portraitRecordingId,portraitArtworkId;
};
// Existing authoritative Device progress read, including zero tombstone revision.
struct CoreRecordingProgress {
    std::int64_t revision=-1, playbackAccountRevision=-1;
    int positionSeconds=0, durationSeconds=-1;
    bool hasProgress=false;
};
struct CorePersonSearch {
    std::vector<CoreSearchRecording> recordings;
    std::int64_t total = 0;
    int limit = 0, offset = 0;
};
struct CoreGlobalSearch {
    std::string query, backendId, status;
    std::vector<CoreSearchRecording> recordings;
    std::vector<CoreSearchEvent> epg;
    std::vector<CoreSearchPerson> people;
    std::int64_t recordingTotal = 0, epgTotal = 0;
    int limit = 0, offset = 0;
    bool recordingHasMore = false, epgHasMore = false;
    bool personProjection = false;
    bool recordingsReady = false, epgReady = false;
};

// Exact correlation only; no title/date/folder heuristics or second index.
std::string matchNativeRecording(const CoreSearchRecording &recording, const std::string &proof,
                                 const std::vector<std::string> &nativeNames);

enum class HomeKind { Continue, Recent, New, Genres, Genre, Folders, Root, Movies, Series, MovieCollection, MusicAlbums, MusicGenres, MusicFavorites, MusicPlaylists, MusicGenreTracks, Photos, MusicHistory };
inline bool IsMusicHome(HomeKind k){return k>=HomeKind::MusicAlbums&&k<=HomeKind::MusicGenreTracks;}
// Server history and native VDR resume are distinct, explicitly labelled sources.
inline bool IsPersonalHistory(HomeKind kind) {
    return kind==HomeKind::Continue||kind==HomeKind::Recent;
}
inline bool MayRetainHomeProjectionOnError(HomeKind kind,long http) {
    return !IsPersonalHistory(kind)&&kind!=HomeKind::MusicHistory&&http!=401&&http!=403;
}
// A confirmed shared account is authoritative even when empty. A nonempty
// independent device history is also authoritative: never replace its
// canonical cards, ordering and progress with a native resume projection.
// Native playback remains available with no Core or an empty device history.
inline bool UseNativeHomeHistory(HomeKind kind,bool coreOk,const std::string &scope,
                                 std::int64_t total,bool localCollection=false) {
    if(!IsPersonalHistory(kind))return false;
    if(localCollection||!coreOk)return true;
    if(scope=="account")return false;
    return total==0;
}
struct CoreSeriesHierarchy {
    bool available=false;
    std::string groupType,groupLabel;
    int season=0,episodeStart=0,episodeEnd=0,sortOrder=0,revision=0;
};
struct CoreHomeCard {
    enum class Kind { Recording, Genre, Folder, Root, Series, Season, MovieCollection, Music, MusicLibrary, Photo, PhotoLibrary, MusicHistory };
    Kind kind = Kind::Recording;
    CoreSearchRecording recording;
    MusicHomeCard music{};
    PhotoHomeCard photo{};
    std::int64_t historyTrackId=0;
    std::string historyAlbumId;
    bool historyAlbum=false;
    std::string key, title, subtitle, posterUrl;
    std::int64_t count = 0, position = -1, duration = -1, displayOrder = -1;
    bool completed = false;
    // Read-only public-v1 series presentation. Group/season keys are for UI
    // navigation only; recording IDs remain the sole recording action identity.
    std::string seriesKey, seriesTitle, episodeTitle, seasonKey, seasonTitle;
    std::string seriesCoverArtworkId, seriesCoverGroupKey;
    std::string movieCollectionKey, movieCollectionTitle;
    std::int64_t seasonOrder=1000000, episodeOrder=0, episodeEnd=0;
    bool nativeSeriesMetadata=false;
    int nativeSeason=0,nativeEpisode=0;
    CoreSeriesHierarchy hierarchy;
    std::vector<CoreHomeCard> children;
};
struct CoreHomePage {
    std::vector<CoreHomeCard> cards;
    std::int64_t total = 0;
    int nextOffset = 0;
    bool hasMore = false;
    std::string historyScope; // account, device, local (native projection), or empty (older Core)
    std::string recordingScope; // current authorized projection proof; empty = online only
};
// Only Home card presentation groups movies. Raw recording pages remain
// available to the native recording browser and all recording actions.
void GroupMovieCollectionCards(CoreHomePage &page);
// Compare the actual displayed Home projection, not the arrival of a new
// HTTP response. Unchanged readbacks need no rail replacement or redraw.
inline bool SameHomeCards(const std::vector<CoreHomeCard> &a,const std::vector<CoreHomeCard> &b){
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i){
        const auto &x=a[i],&y=b[i];
        auto projection=[](const CoreHomeCard &c){
            return std::tie(c.kind,c.key,c.title,c.subtitle,c.posterUrl,c.count,c.position,c.duration,c.completed,
                c.recording.id,c.recording.backendId,c.recording.nativeId,c.recording.title,c.recording.subtitle,
                c.recording.startTime,c.recording.artworkUrl,c.recording.preferredArtworkId,c.recording.description,c.recording.canonicalTitle,
                c.recording.nativeMatchProof,c.recording.cardSeason,c.recording.cardEpisode,
                c.movieCollectionKey,c.movieCollectionTitle,c.music.rail,c.music.key,c.music.id,c.music.artworkTrackId,c.music.sourceAlias,c.music.albumArtist,c.photo.source,c.photo.sourceTitle,c.photo.path,c.historyTrackId,c.historyAlbumId,c.historyAlbum);
        };
        if(projection(x)!=projection(y)||!SameHomeCards(x.children,y.children))return false;
    }
    return true;
}
inline bool SameHomePage(const CoreHomePage &a,const CoreHomePage &b){
    return a.total==b.total&&a.nextOffset==b.nextOffset&&a.hasMore==b.hasMore&&a.historyScope==b.historyScope&&SameHomeCards(a.cards,b.cards);
}
struct DevicePairing {
    std::string origin, requestId, userCode, token, state;
    int pollIntervalSeconds = 5;
    std::int64_t expiresAtEpoch = 0;
};
struct DeviceCredential {
    std::string origin, deviceId, credentialId, secret;
};
// Local, private credential vault keyed by the exact configured server URL.
// Pairing bootstrap tokens and Human credentials are never persisted here.
bool loadDeviceProfile(const std::string &path, const std::string &origin,
                       DeviceCredential &credential);
bool saveDeviceProfile(const std::string &path, const DeviceCredential &credential);
bool removeDeviceProfile(const std::string &path, const std::string &origin);

class CoreAdminClient {
    std::string origin_;
    std::string localSocket_;
    std::string sessionCookie_;
    std::string csrf_;
    DeviceCredential device_;
    CoreStatus last_;
    void *requestHandle_ = nullptr;
    bool compactNativeMatchUnsupported_ = false;
    void resetTransport();
    struct Reply {
        long http = 0;
        std::string body;
        std::string etag;
        std::string cookie;
        std::string cacheControl;
        std::string homeBackend,homeRecordingScope;
        std::string error;
        bool ok() const { return http >= 200 && http < 300 && error.empty(); }
    };
    Reply request(const std::string &verb, const std::string &path,
                  const std::string &body = "", const std::string &etag = "",
                  const std::string &login = "", const std::string &password = "",
                  const std::string &pairingToken = "", bool anonymous = false, bool image = false);
    CoreStatus status(const Reply &reply);
    static std::string idPath(const std::string &id);
public:
    explicit CoreAdminClient(std::string origin = "http://127.0.0.1:18080");
    // Native TV data transport: no Browser cookie, no password, no TCP fallback.
    CoreAdminClient(std::string origin, std::string localSocket);
    ~CoreAdminClient();
    CoreAdminClient(const CoreAdminClient &) = delete;
    CoreAdminClient &operator=(const CoreAdminClient &) = delete;

    bool configured() const { return !origin_.empty(); }
    bool authenticated() const { return !sessionCookie_.empty() && !csrf_.empty(); }
    const CoreStatus &last() const { return last_; }
    void setOrigin(const std::string &origin);
    const std::string &origin() const { return origin_; }
    CoreStatus login(const std::string &username, const std::string &password);
    void logout();
    CoreStatus beginPairing(const std::string &name, const std::string &version,
                            DevicePairing &pairing);
    CoreStatus readPairing(DevicePairing &pairing);
    CoreStatus issuePairing(DevicePairing &pairing, DeviceCredential &credential);
    // One bootstrap GET, followed by at most one credential issue and durable storage.
    // A failed local write retains the issued credential for a storage-only retry.
    CoreStatus completePairing(DevicePairing &pairing, DeviceCredential &issued,
                               const std::string &profilePath);
    bool setDeviceCredential(const DeviceCredential &credential);
    CoreStatus testDevice();
    // One authorized SSE subscription. Only publish invalidation hints, never data.
    long recordingEvents(const std::string &backend, const std::atomic<bool> &stop,
                         std::atomic<bool> &changed, const std::string &domain = "recordings",
                         RecordingProjectionFence *projectionFence=nullptr);
    void forgetDevice() { device_ = {}; }
    std::string artworkCredentialScope() const;
    bool hasDeviceCredential() const { return !device_.credentialId.empty(); }

    CoreStatus recordingPersons(const std::string &backendId, const std::string &name,
                                int limit, int offset, CorePersonSearch &results);
    CoreStatus globalSearch(const std::string &backendId, const std::string &query,
                            int limit, int offset, CoreGlobalSearch &results);
    CoreStatus publicSearch(const std::string &backendId, const std::string &query,
                            bool epg, int limit, int offset, CoreGlobalSearch &results);
    CoreStatus publicPeopleSearch(const std::string &backendId, const std::string &query,
                                  int limit, int offset, CoreGlobalSearch &results,
                                  bool requirePersonProjection=true);
    CoreStatus publicManualMetadata(const CoreSearchRecording &row,CoreManualMetadata &state);
    CoreStatus publicCandidateArtwork(
        const std::string &backend,const CoreMetadataCandidate &candidate,
        std::string &bytes,int *privateMaxAge=nullptr);
    CoreStatus publicResolveEpisode(const std::string &backend,const std::string &title,
        int season,int episode,int year,const std::string &episodeTitle,
        bool includeSeason,CoreSeriesResolution &result);
    CoreStatus publicMovieCandidateArtwork(
        const std::string &backend,
        const CoreMetadataCandidate &movie,
        std::string &bytes,int *privateMaxAge=nullptr);

    CoreStatus publicResolveMovie(
        const std::string &backend,
        const std::string &title,
        int year,
        CoreMovieResolution &result,
        bool includeCast = false, bool includeFacets = false);
    CoreStatus publicMetadataCandidates(const std::string &backend,const std::string &query,
                                       const std::string &kind,CoreMetadataPage &page);
    CoreStatus publicMetadataSeriesLevel(const std::string &backend,const CoreMetadataCandidate &series,
                                        const CoreMetadataCandidate *season,CoreMetadataPage &page);
    CoreStatus assignPublicMetadata(const CoreSearchRecording &row,const CoreMetadataCandidate &candidate,
                                    const std::string &seriesTitle,int revision);
    CoreStatus withdrawPublicMetadata(const CoreSearchRecording &row,int revision);
    CoreStatus publicRecordingGenre(const CoreSearchRecording &row, CoreRecordingGenre &state);
    CoreStatus setPublicRecordingGenre(const CoreSearchRecording &row,const std::string &genreId,
                                       CoreRecordingGenre &state);
    CoreStatus publicRecordingProgress(const CoreSearchRecording &row, CoreRecordingProgress &progress);
    CoreStatus commitNativeRecordingProgress(const CoreSearchRecording &row,const CoreRecordingProgress &baseline,
        const NativeReplayPosition &observed,const std::string &operationId);
    CoreStatus publicRecordingDetail(const CoreSearchRecording &row, CoreSearchEvent &detail,
                                     bool nativeMatch = false);
    // A compact proof is equality evidence, not an authorization token.
    // The existing authorized detail route is used only if equality cannot
    // be established from the card. Never infer a native path from a title.
    CoreStatus resolveHomeRecording(const CoreSearchRecording &row,
        const std::vector<std::string> &nativeNames,CoreSearchEvent &detail,std::string &nativeId);
    CoreStatus publicRecordingArtwork(const CoreSearchRecording &row, std::string &bytes,
        std::string *assetId=nullptr,const std::string &knownAsset={},int *privateMaxAge=nullptr,
        const std::string &kind={},bool homePreview=false,const std::string &exactArtworkId={});
    CoreStatus publicEpgArtwork(const CoreSearchEvent &event,std::string &bytes,bool homePreview=false,bool preferred=false);
    CoreStatus publicMusicHistory(const std::string &backend,CoreHomePage &page,std::int64_t matchTrackId=0,std::string *proof=nullptr);
    CoreStatus publicMusicArtwork(const std::string &backend,std::int64_t trackId,std::string &bytes);
    CoreStatus publicHomePage(const std::string &backend, HomeKind kind, const std::string &key,
                        int limit, int offset, int year, CoreHomePage &page);
    CoreStatus publicSeriesPage(const std::string &backend,CoreHomePage &page,const std::atomic<bool> &cancel);
    // Repair an incomplete compact group through one representative detail.
    CoreStatus repairPublicSeriesCard(CoreHomeCard &group);
    CoreStatus publicSeriesMember(const CoreSearchRecording &row,CoreHomeCard &member,const std::atomic<bool> &cancel);
    CoreStatus setPublicSeriesHierarchy(const CoreSearchRecording &row,const CoreSeriesHierarchy &desired,
                                       int expectedRevision,CoreSeriesHierarchy &confirmed);
    CoreStatus publicHomeDirectory(const std::string &backend,HomeKind kind,CoreHomePage &page,const std::atomic<bool> &cancel);
    CoreStatus homePage(const std::string &backend, HomeKind kind, const std::string &key,
                        int limit, int offset, int year, CoreHomePage &page);
    CoreStatus backends(std::vector<CoreItem> &items);
    CoreStatus addon(const std::string &backendId, CoreAddon &value);
    CoreStatus setAddon(const CoreAddon &previous, bool enabled, CoreAddon &updated);
    CoreStatus encoding(const std::string &backendId, CoreEncoding &value);
    CoreStatus setEncoding(const CoreEncoding &previous, const CoreEncoding &desired,
                           CoreEncoding &updated);
    CoreStatus accounts(std::vector<CoreItem> &items);
    CoreStatus changeAccount(const CoreItem &selected, const std::string &displayName,
                              bool changeActive, bool active);
    CoreStatus devices(std::vector<CoreItem> &items);
    CoreStatus revokeDevice(const CoreItem &selected);
};

} // namespace suiteosd
#endif
