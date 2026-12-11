#pragma once
#include "core_admin_client.h"
#include "artwork_decode.h"
#include <vdr/plugin.h>
#include <chrono>
#include <thread>

namespace suiteosd {
inline CoreStatus ReadNativePhotoHome(CoreHomePage &page,const std::atomic<bool> &cancel){
    auto *owner=cPluginManager::GetPlugin("image_next");
    if(!owner)return {false,0,"image_next ist nicht installiert"};
    std::vector<PhotoHomeCard> photos;
    std::mt19937 rng(std::random_device{}());
    // image_next sources are loaded at startup, Browse reads their fixed
    // configuration and creates its own cDirList. Existing path validation
    // and extension handling remain in the provider.
    if(!SamplePhotoHome([&](imagenext::Browse &r){return owner->Service(imagenext::kBrowse,&r);},
            [&]{return cancel.load();},rng,photos))return {false,0,"Bildquellen nicht erreichbar"};
    page={};
    CoreHomeCard shortcut;shortcut.kind=CoreHomeCard::Kind::PhotoLibrary;
    shortcut.key="photo:library";shortcut.title="Bildergalerie";
    page.cards.push_back(std::move(shortcut));
    for(auto &p:photos){
        CoreHomeCard card;card.kind=CoreHomeCard::Kind::Photo;
        card.key=PhotoHomeKey(p);card.title=p.title;card.subtitle=p.sourceTitle;
        card.photo=std::move(p);page.cards.push_back(std::move(card));
    }
    page.total=page.nextOffset=int(page.cards.size());
    return {true,0,"Lokale image_next-Bildquellen"};
}
inline CoreStatus ReadNativePhotoArtwork(const PhotoHomeCard &p,int w,int h,Artwork &out,const std::atomic<bool> &cancel){
    auto *owner=cPluginManager::GetPlugin("image_next");
    if(!owner)return {false,0,"image_next nicht verfügbar"};
    imagenext::Thumbnail r;r.source=p.source;r.path=p.path;
    r.maxWidth=std::clamp(w,1,896);r.maxHeight=std::clamp(h,1,896);
    // The existing Thumbnail ABI has no terminal failure state. Bounded
    // take attempts for this one cache request, not a periodic Home scan.
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(!cancel.load()&&std::chrono::steady_clock::now()<until){
        if(!owner->Service(imagenext::kThumbnail,&r))break;
        if(r.ready){
            Artwork art{r.width,r.height,std::move(r.argb)};
            if(!art.valid()||art.width>r.maxWidth||art.height>r.maxHeight)return {false,0,"Ungültiges Foto-Thumbnail"};
            out=std::move(art);return {true,0,"image_next Thumbnail"};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
    }
    return {false,0,"Foto-Thumbnail noch nicht verfügbar"};
}
}
