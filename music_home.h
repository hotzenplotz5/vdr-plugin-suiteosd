#pragma once
#include "vendor/mp3/service.h"
#include <cstring>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace suiteosd {
// Local native catalog identities only; never populate from another backend.
enum class MusicHomeRail { Albums, Genres, Favorites, Playlists, GenreTracks };
struct MusicHomeCard {
    MusicHomeRail rail;
    std::string key,title,subtitle,sourceAlias,albumArtist;
    int64_t id=0,artworkTrackId=0,count=0;
};
template<size_t N>
inline std::optional<std::string> musicField(const char (&value)[N]) {
    const auto *end=static_cast<const char*>(std::memchr(value,0,N));
    if(!end)return std::nullopt;
    return std::string(value,end);
}
template<size_t N>
inline bool musicCopy(char (&target)[N],const std::string &value) {
    if(value.size()>=N||value.find('\0')!=std::string::npos)return false;
    std::memcpy(target,value.c_str(),value.size()+1);
    return true;
}
inline std::optional<MP3CatalogQueryV1> MusicHomeQuery(MusicHomeRail rail,uint32_t caps,const std::string &genre={},int offset=0) {
    if((caps&(MP3_CAP_LIBRARY_ENABLED|MP3_CAP_CATALOG_QUERY))!=
             (MP3_CAP_LIBRARY_ENABLED|MP3_CAP_CATALOG_QUERY))return std::nullopt;
    MP3CatalogQueryV1 q{};
    q.size=sizeof(q);q.limit=12;
    if(offset<0)return std::nullopt;
    q.offset=static_cast<uint32_t>(offset);
    switch(rail){
    case MusicHomeRail::Albums:
        if((caps&(MP3_CAP_RANDOM_ALBUMS|MP3_CAP_ALBUM_SOURCE_ALIAS))!=
                 (MP3_CAP_RANDOM_ALBUMS|MP3_CAP_ALBUM_SOURCE_ALIAS))return std::nullopt;
        q.kind=MP3_CATALOG_ALBUMS;q.limit=9;
        q.flags=MP3_CATALOG_RANDOM_ALBUMS|MP3_CATALOG_ALBUM_SOURCE_ALIAS;
        if(caps&MP3_CAP_ALBUM_ARTWORK_ID)q.flags|=MP3_CATALOG_ALBUM_ARTWORK_ID;
        break;
    case MusicHomeRail::Genres:q.kind=MP3_CATALOG_GENRES;break;
    case MusicHomeRail::Favorites:q.kind=MP3_CATALOG_TRACKS;q.flags=MP3_CATALOG_FAVORITES_ONLY;break;
    case MusicHomeRail::Playlists:q.kind=MP3_CATALOG_PLAYLISTS;break;
    case MusicHomeRail::GenreTracks:
        if(genre.empty()||!musicCopy(q.genre,genre))return std::nullopt;
        q.kind=MP3_CATALOG_TRACKS;break;
    }
    return q;
}
inline std::string MusicIdentityPart(const std::string &s) {
    return std::to_string(s.size())+":"+s;
}
inline std::optional<std::vector<MusicHomeCard>> ProjectMusicHome(
    MusicHomeRail rail,const MP3CatalogQueryV1 &request,const MP3CatalogResultV1 &result) {
    if(result.size!=sizeof(result)||result.status!=MP3_CATALOG_ACCEPTED||
       !request.requestId||request.requestId!=result.requestId||request.kind!=result.kind||
       request.limit==0||request.limit>12||result.count>request.limit||
       (result.count&&!result.rows))return std::nullopt;
    std::vector<MusicHomeCard> cards;
    std::set<std::string> seen;
    for(uint32_t i=0;i<result.count;++i){
        const auto &r=result.rows[i];
        const auto title=musicField(r.title);
        if(!title||title->empty())continue;
        MusicHomeCard c{};
        c.rail=rail;c.title=*title;c.count=r.count;
        switch(rail){
        case MusicHomeRail::Albums:{
            const auto alias=musicField(r.source), artist=musicField(r.albumArtist);
            // The provider marks exact album identity separately from artwork path.
            if(!(r.flags&MP3_CATALOG_ALBUM_SOURCE_ALIAS)||!alias||alias->empty()||!artist)continue;
            c.sourceAlias=*alias;c.albumArtist=*artist;c.subtitle=*artist;
            c.key="album:"+MusicIdentityPart(*alias)+MusicIdentityPart(*title)+MusicIdentityPart(*artist);
            if((r.flags&MP3_CATALOG_ALBUM_ARTWORK_ID)&&r.id>0)c.artworkTrackId=r.id;
            break;
        }
        case MusicHomeRail::Genres:
            if(r.flags&MP3_CATALOG_TRUNCATED)continue;
            c.key="genre:"+MusicIdentityPart(*title);break;
        case MusicHomeRail::GenreTracks:
        case MusicHomeRail::Favorites:
            if(r.id<=0||(rail==MusicHomeRail::Favorites&&!r.favorite))continue;
            c.id=r.id;c.artworkTrackId=r.id;c.key="track:"+std::to_string(r.id);
            c.subtitle=musicField(r.artist).value_or("");break;
        case MusicHomeRail::Playlists:
            if(r.id<=0)continue;
            c.id=r.id;c.key="playlist:"+std::to_string(r.id);break;
        }
        if(seen.insert(c.key).second)cards.push_back(std::move(c));
    }
    return cards;
}
// Actual dispatch must stay on the VDR main thread. Admission is not playback.
inline std::optional<MP3CatalogPlayV1> MusicHomePlay(const MusicHomeCard &c,uint32_t caps) {
    if(!(caps&MP3_CAP_LIBRARY_ENABLED)||!(caps&MP3_CAP_CATALOG_PLAY))return std::nullopt;
    MP3CatalogPlayV1 p{};
    p.size=sizeof(p);
    switch(c.rail){
    case MusicHomeRail::Albums:
        if(!(caps&MP3_CAP_ALBUM_ALIAS_PLAY)||c.sourceAlias.empty()||c.title.empty()||
           !musicCopy(p.source,c.sourceAlias)||!musicCopy(p.album,c.title)||
           !musicCopy(p.albumArtist,c.albumArtist))return std::nullopt;
        p.kind=MP3_PLAY_ALBUM_ALIAS;break;
    case MusicHomeRail::GenreTracks:
    case MusicHomeRail::Favorites:
        if(c.id<=0)return std::nullopt;
        p.kind=MP3_PLAY_TRACK;p.id=c.id;break;
    case MusicHomeRail::Playlists:
        if(c.id<=0)return std::nullopt;
        p.kind=MP3_PLAY_PLAYLIST;p.id=c.id;break;
    case MusicHomeRail::Genres:return std::nullopt;
    }
    return p;
}
} // namespace suiteosd
