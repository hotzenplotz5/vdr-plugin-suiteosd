#pragma once
#include "artwork_decode.h"
#include "logo_locator.h"
#include "vendor/vdr-suite/CanonicalGenreRegistry.h"
namespace suiteosd {
// Shared installed Web assets; no HTTP, copied pictures or second catalog.
// Individual SVGs are owned and installed by VDR-Suite.
struct GenreHomeAsset {
    std::string slug;
    int cell=-1;
    uint32_t matte=0xFF243247u;
    bool music=false;
};
inline GenreHomeAsset GenreHomeMotif(const std::string &key,const std::string &title={}) {
    static const CanonicalGenreRegistry registry;
    auto id=registry.find(key);
    if(!id.known)id=registry.classify(title);
    if(!id.known)return {"unclassified"};
    const auto &k=id.id;
    if(k=="documentary")return {"doku"};
    if(k=="music")return {"musik"};
    if(k=="science-fiction")return {"scifi"};
    if(k=="series")return {"serien"};
    return {k};
}
// Classification affects artwork only, never native genre identity.
inline GenreHomeAsset MusicGenreHomeMotif(const std::string &title) {
    std::string key;
    for(unsigned char c:title) {
        if(c>='A'&&c<='Z')key+=char(c-'A'+'a');
        else if(c>='a'&&c<='z')key+=char(c);
    }
    const std::pair<const char*,const char*> aliases[]={
        {"dancehall","dancehall"},{"reggae","reggae"},{"ska","ska"},{"dub","dub"},
        {"arbeiter","arbeiterlieder"},{"alternative","alternative"},{"grunge","alternative"},
        {"indie","indie"},{"punk","punk"},{"metal","metal"},{"blues","blues"},
        {"rock","rock"},{"hiphop","hip-hop"},{"rap","hip-hop"},{"funk","funk"},
        {"jazz","jazz"},{"soul","soul"},{"rnb","rnb"},{"rhythmandblues","rnb"},
        {"klassik","classical"},{"classic","classical"},{"orches","classical"},
        {"country","country"},{"folk","folk"},{"singer","singer"},{"liedermacher","singer"},
        {"soundtrack","soundtrack"},{"filmmusik","soundtrack"},{"podcast","podcast"},
        {"hrspiel","audiobook"},{"hoerspiel","audiobook"},{"hrbuch","audiobook"},{"hoerbuch","audiobook"},{"audio","audiobook"},
        {"ambient","ambient"},{"chill","ambient"},{"newage","ambient"},
        {"disco","disco"},{"electro","electronic"},{"electronic","electronic"},
        {"techno","electronic"},{"house","dance"},{"trance","dance"},{"dance","dance"},{"pop","pop"}
    };
    for(const auto &a:aliases)if(key.find(a.first)!=std::string::npos)
        return {a.second,-1,0xFF243247u,true};
    return {"generic",-1,0xFF243247u,true};
}

inline Artwork GenreSpriteCell(const Artwork &sprite,int cell) {
    if(!sprite.valid()||cell<0||cell>=6||sprite.width<3||sprite.height<2)return {};
    const int w=sprite.width/3,h=sprite.height/2,x=(cell%3)*w,y=(cell/3)*h;
    Artwork out{w,h,std::vector<uint32_t>(size_t(w)*h)};
    for(int row=0;row<h;++row)
        std::copy_n(sprite.argb.begin()+size_t(y+row)*sprite.width+x,w,out.argb.begin()+size_t(row)*w);
    return out;
}
inline Artwork ReadGenreHomeArtwork(const GenreHomeAsset &asset,int w,int h,
        const std::vector<std::string> &roots=ChannelLogoRoots()) {
    if(w<1||h<1||w>1024||h>1024)return {};
    const std::string prefix=asset.music?"music-genre-":"recording-genre-";
    const std::string fallback=asset.music?"generic":"unclassified";
    for(const auto &slug:{asset.slug,fallback})if(!slug.empty())for(const auto &root:roots){
        auto art=LoadArtwork(root+"/vdr-suite-brand/"+prefix+slug+".svg",w,h);
        if(art.valid()){
            ExpandArtwork(art,w,h);
            OpaqueArtwork(art,asset.matte);
            return art;
        }
    }
    // A restrained colour field, not a substitute movie poster.
    Artwork out{w,h,std::vector<uint32_t>(size_t(w)*h,asset.matte)};
    return CoverHomePoster(std::move(out),w,h,0);
}
}
