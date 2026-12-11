#pragma once
#include "artwork_decode.h"
#include "logo_locator.h"
#include "vendor/vdr-suite/CanonicalGenreRegistry.h"
namespace suiteosd {
// Shared installed Web assets; no HTTP, copied pictures or second catalog.
// The sprite's six cells follow recordings2-folder-artwork.js.
struct GenreHomeAsset {
    std::string slug;
    int cell=-1;
    uint32_t matte=0xFF243247u;
};
inline GenreHomeAsset GenreHomeMotif(const std::string &key,const std::string &title={}) {
    static const CanonicalGenreRegistry registry;
    auto id=registry.find(key);
    if(!id.known)id=registry.classify(title);
    if(!id.known)return {};
    const auto &k=id.id;
    if(k=="action")return {"action",-1,0xFF63352Au};
    if(k=="documentary")return {"doku",-1,0xFF24475Au};
    if(k=="drama")return {"drama",-1,0xFF563B50u};
    if(k=="music")return {"musik",-1,0xFF414B76u};
    if(k=="musical")return {"musical",-1,0xFF5C3A6Du};
    if(k=="mystery")return {"mystery",-1,0xFF314354u};
    if(k=="science-fiction")return {"scifi",-1,0xFF304B70u};
    if(k=="series")return {"serien",-1,0xFF36546Bu};
    if(k=="thriller")return {"thriller",-1,0xFF59373Du};
    if(k=="western")return {"western",-1,0xFF6D5035u};
    if(k=="horror")return {"sprite",0,0xFF502C39u};
    if(k=="disaster")return {"sprite",1,0xFF624A30u};
    if(k=="fantasy")return {"sprite",2,0xFF394C66u};
    if(k=="history")return {"sprite",3,0xFF615039u};
    if(k=="comedy")return {"sprite",4,0xFF675C30u};
    if(k=="war")return {"sprite",5,0xFF444B36u};
    if(k=="adventure"||k=="sports")return {"",-1,0xFF28564Eu};
    if(k=="romance"||k=="family"||k=="children")return {"",-1,0xFF614258u};
    if(k=="crime")return {"",-1,0xFF414B58u};
    return {};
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
    if(!asset.slug.empty())for(const auto &root:roots){
        auto art=LoadArtwork(root+"/vdr-suite-brand/recording-genre-"+asset.slug+".svg",
            asset.cell<0?w:std::min(1024,w*3),asset.cell<0?h:std::min(1024,h*2));
        if(asset.cell>=0)art=GenreSpriteCell(art,asset.cell);
        if(art.valid())return CoverHomePoster(std::move(art),w,h,0);
    }
    // A restrained colour field, not a substitute movie poster.
    Artwork out{w,h,std::vector<uint32_t>(size_t(w)*h,asset.matte)};
    return CoverHomePoster(std::move(out),w,h,0);
}
}
