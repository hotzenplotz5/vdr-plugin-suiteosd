#include "../music_home.h"
#include <cassert>
#include <iostream>
using namespace suiteosd;
int main() {
    constexpr uint32_t caps=MP3_CAP_LIBRARY_ENABLED|MP3_CAP_CATALOG_QUERY|
        MP3_CAP_RANDOM_ALBUMS|MP3_CAP_ALBUM_SOURCE_ALIAS|MP3_CAP_ALBUM_ARTWORK_ID|
        MP3_CAP_CATALOG_PLAY|MP3_CAP_ALBUM_ALIAS_PLAY;
    assert(!MusicHomeQuery(MusicHomeRail::Albums,0));
    assert(!MusicHomeQuery(MusicHomeRail::Albums,caps&~MP3_CAP_RANDOM_ALBUMS));
    auto q=*MusicHomeQuery(MusicHomeRail::Albums,caps);
    assert(q.limit==9&&q.offset==0&&(q.flags&MP3_CATALOG_RANDOM_ALBUMS));
    q.requestId=12;
    MP3CatalogRowV1 rows[3]{};
    for(auto &r:rows){
        musicCopy(r.title,"Album:1");musicCopy(r.albumArtist,"Artist");
        musicCopy(r.source,"opaque:source");r.flags=MP3_CATALOG_ALBUM_SOURCE_ALIAS|MP3_CATALOG_ALBUM_ARTWORK_ID;
        r.id=42;
    }
    musicCopy(rows[2].source,"other:source");
    MP3CatalogResultV1 r{};
    r.size=sizeof(r);r.kind=q.kind;r.requestId=q.requestId;r.count=3;r.rows=rows;
    auto cards=ProjectMusicHome(MusicHomeRail::Albums,q,r);
    assert(cards&&cards->size()==2&&(*cards)[0].key!=(*cards)[1].key);
    assert((*cards)[0].id==0&&(*cards)[0].artworkTrackId==42);
    auto play=MusicHomePlay((*cards)[0],caps);
    assert(play&&play->kind==MP3_PLAY_ALBUM_ALIAS&&play->id==0&&std::string(play->source)=="opaque:source");
    assert(!MusicHomePlay((*cards)[0],caps&~MP3_CAP_ALBUM_ALIAS_PLAY));
    for(auto &row:rows)row.flags=0;
    assert(ProjectMusicHome(MusicHomeRail::Albums,q,r)->empty());
    r.status=MP3_CATALOG_BUSY;
    assert(!ProjectMusicHome(MusicHomeRail::Albums,q,r));
    r.status=MP3_CATALOG_ACCEPTED;r.requestId=99;
    assert(!ProjectMusicHome(MusicHomeRail::Albums,q,r));
    r.requestId=q.requestId;r.count=0;r.rows=nullptr;
    assert(ProjectMusicHome(MusicHomeRail::Albums,q,r)->empty());
    r.count=10;
    assert(!ProjectMusicHome(MusicHomeRail::Albums,q,r));
    for(auto rail:{MusicHomeRail::Favorites,MusicHomeRail::Playlists,MusicHomeRail::Genres}){
        auto query=*MusicHomeQuery(rail,caps);query.requestId=5;
        assert(query.limit==12);
        if(rail==MusicHomeRail::Favorites)assert(query.flags==MP3_CATALOG_FAVORITES_ONLY);
        MP3CatalogRowV1 row{};musicCopy(row.title,"Exact");row.id=9223372036854775806LL;row.favorite=1;
        r.kind=query.kind;r.requestId=5;r.count=1;r.rows=&row;
        auto page=ProjectMusicHome(rail,query,r);
        assert(page&&page->size()==1);
        auto action=MusicHomePlay(page->front(),caps);
        if(rail==MusicHomeRail::Genres)assert(!action);
        else assert(action&&action->id==row.id&&action->kind==
            (rail==MusicHomeRail::Favorites?MP3_PLAY_TRACK:MP3_PLAY_PLAYLIST));
    }
    auto genre=MusicHomeQuery(MusicHomeRail::GenreTracks,caps,"Post-Rock",12);
    assert(genre&&genre->offset==12&&std::string(genre->genre)=="Post-Rock"&&genre->flags==0);
    assert(!MusicHomeQuery(MusicHomeRail::GenreTracks,caps,""));
    genre->requestId=27;
    MP3CatalogRowV1 track{};musicCopy(track.title,"Not a favorite");track.id=123;
    r.kind=genre->kind;r.requestId=27;r.count=1;r.rows=&track;
    auto filtered=ProjectMusicHome(MusicHomeRail::GenreTracks,*genre,r);
    assert(filtered&&filtered->size()==1&&MusicHomePlay(filtered->front(),caps)->id==123);
    std::cout<<"music-home identity fixtures passed\n";
}
