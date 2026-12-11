#pragma once
#include "core_admin_client.h"
#include "artwork_decode.h"
#include <vdr/plugin.h>
#include <array>
#include <chrono>
#include <thread>

namespace suiteosd {
inline std::atomic<unsigned long> musicHomeRevision{0};
inline uint64_t musicProviderRevision=0; // main-thread MP3 event snapshot
inline uint64_t musicPlayRequest=0; // main-thread admission/result correlation
inline MusicHomeRail NativeMusicRail(HomeKind k){
    switch(k){
    case HomeKind::MusicAlbums:return MusicHomeRail::Albums;
    case HomeKind::MusicGenres:return MusicHomeRail::Genres;
    case HomeKind::MusicFavorites:return MusicHomeRail::Favorites;
    case HomeKind::MusicPlaylists:return MusicHomeRail::Playlists;
    default:return MusicHomeRail::GenreTracks;
    }
}
inline uint32_t NativeMusicCapabilities(cPlugin *owner){
    MP3CapabilitiesV1 caps{};caps.size=sizeof(caps);
    return owner&&owner->Service("MP3-Capabilities-v1",&caps)?caps.flags:0;
}
inline CoreStatus NativeMusicStatus(uint32_t status){
    switch(status){
    case MP3_CATALOG_DISABLED:return {false,0,"Musikbibliothek nicht verfügbar"};
    case MP3_CATALOG_BUSY:return {false,0,"Musikbibliothek beschäftigt"};
    default:return {false,0,"Musikbibliothek: Abfrage fehlgeschlagen"};
    }
}
// The owner explicitly provides these direct read services for a non-UI
// worker. Only the outstanding request is advanced, never a periodic query.
inline CoreStatus ReadNativeMusicHome(HomeKind kind,const std::string &key,int offset,
        CoreHomePage &page,const std::atomic<bool> &cancel){
    auto *owner=cPluginManager::GetPlugin("mp3");
    if(!owner)return {false,0,"MP3-Plugin nicht installiert"};
    if(cancel.load())return {false,0,"Abgebrochen"};
    const auto rail=NativeMusicRail(kind);
    auto q=MusicHomeQuery(rail,NativeMusicCapabilities(owner),key,offset);
    if(!q)return {false,0,"Musikbibliothek nicht verfügbar"};
    if(!owner->Service("MP3-CatalogReadSubmit-v1",&*q))return {false,0,"MP3-Katalogdienst nicht verfügbar"};
    if(q->status!=MP3_CATALOG_ACCEPTED||!q->requestId)return NativeMusicStatus(q->status);
    std::vector<MP3CatalogRowV1> rows(12);
    MP3CatalogReadTakeV1 take{};take.size=sizeof(take);take.capacity=rows.size();
    take.rows=rows.data();take.requestId=q->requestId;
    while(!cancel.load()){
        if(!owner->Service("MP3-CatalogReadTake-v1",&take)||take.ready==2)break;
        if(take.ready==1){
            auto cards=ProjectMusicHome(rail,*q,take.result);
            if(!cards)return NativeMusicStatus(take.result.status);
            page={};
            if(kind==HomeKind::MusicAlbums){
                CoreHomeCard shortcut;shortcut.kind=CoreHomeCard::Kind::MusicLibrary;
                shortcut.key="music:library";shortcut.title="Musikbibliothek";
                page.cards.push_back(std::move(shortcut));
            }
            for(auto &m:*cards){
                CoreHomeCard card;card.kind=CoreHomeCard::Kind::Music;
                card.key=m.key;card.title=m.title;card.subtitle=m.subtitle;card.count=m.count;
                if(card.subtitle.empty()&&m.count>0)card.subtitle=std::to_string(m.count)+" Titel";
                card.music=std::move(m);page.cards.push_back(std::move(card));
            }
            page.nextOffset=offset+take.result.count;
            page.hasMore=kind==HomeKind::MusicGenreTracks&&(take.result.flags&MP3_CATALOG_MORE);
            page.total=page.nextOffset+(page.hasMore?1:0);
            return {true,0,"Lokaler MP3-Katalog"};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    MP3CatalogReadCancelV1 stop{};stop.size=sizeof(stop);stop.requestId=q->requestId;
    owner->Service("MP3-CatalogReadCancel-v1",&stop);
    return {false,0,"Musikbibliothek: Abfrage abgebrochen"};
}
inline CoreStatus ReadNativeMusicArtwork(int64_t trackId,int w,int h,Artwork &out,const std::atomic<bool> &cancel){
    auto *owner=cPluginManager::GetPlugin("mp3");
    if(!owner||cancel.load())return {false,0,"MP3-Plugin nicht verfügbar"};
    MP3CatalogArtworkV1 q{};q.size=sizeof(q);q.trackId=trackId;
    if(!owner->Service("MP3-CatalogArtworkReadSubmit-v1",&q))return {false,0,"MP3-Artworkdienst nicht verfügbar"};
    if(q.status!=MP3_CATALOG_ACCEPTED||!q.requestId)return NativeMusicStatus(q.status);
    // Exact provider MaxArtworkBytes at the pinned service ABI.
    std::vector<unsigned char> png(8U*1024U*1024U);
    MP3CatalogArtworkReadTakeV1 take{};take.size=sizeof(take);take.capacity=png.size();
    take.png=png.data();take.trackId=trackId;take.requestId=q.requestId;
    while(!cancel.load()){
        if(!owner->Service("MP3-CatalogArtworkReadTake-v1",&take)||take.ready==2)break;
        if(take.ready==1){
            if(take.status!=MP3_CATALOG_ACCEPTED||take.bytes>png.size())return NativeMusicStatus(take.status);
            if(take.bytes)out=LoadArtworkBytes(std::string(reinterpret_cast<const char*>(png.data()),take.bytes),w,h);
            return {true,0,"Lokales MP3-Artwork"};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    MP3CatalogArtworkReadCancelV1 stop{};stop.size=sizeof(stop);stop.requestId=q.requestId;
    owner->Service("MP3-CatalogArtworkReadCancel-v1",&stop);
    return {false,0,"MP3-Artwork abgebrochen"};
}
}
