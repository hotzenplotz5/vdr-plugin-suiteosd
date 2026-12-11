// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
namespace vdrsuite::musicaddon {
// Exact native catalog source identity, like the existing recording native
// match proof. Not authentication, a grant, a host identity or a content hash.
inline std::string MusicNativeMatch(std::int64_t id,const std::string &root,const std::string &path,
        const std::string &title,const std::string &artist,const std::string &album,const std::string &albumArtist){
    if(id<=0||root.empty()||root.front()!='/'||path.empty()||path.front()=='/')return {};
    std::uint64_t a=14695981039346656037ULL,b=7809847782465536322ULL;
    auto add=[&](const std::string &v){
        const auto field=std::to_string(v.size())+":"+v;
        for(unsigned char c:field){a=(a^c)*1099511628211ULL;b=(b^c)*1099511628211ULL;}
    };
    add("vdr-suite-music-native-source-v1");add(std::to_string(id));add(root);add(path);
    add(title);add(artist);add(album);add(albumArtist);
    constexpr char hex[]="0123456789abcdef";
    std::string out;
    for(auto v:{a,b})for(int shift=60;shift>=0;shift-=4)out+=hex[(v>>shift)&15];
    return out;
}
}
