#pragma once
#include "image-next-service-v1.h"
#include <algorithm>
#include <cstddef>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace suiteosd {
struct PhotoHomeCard {
    int source=-1;
    std::string sourceTitle,path,title;
};
inline std::string PhotoHomeKey(const PhotoHomeCard &p){
    return "photo:"+std::to_string(p.source)+":"+p.path;
}
// Same bounded breadth-first/reservoir projection as the Web discovery.
// Only use the native image_next Browse owner, never enumerate files ourselves.
// The Browse ABI may return a complete folder; the projection is bounded.
template<class Browse,class Cancel,class Rng>
bool SamplePhotoHome(Browse browse,Cancel cancelled,Rng &rng,std::vector<PhotoHomeCard> &out){
    out.clear();
    imagenext::Browse roots;
    if(cancelled()||!browse(roots)||!roots.success)return false;
    struct Pending{int source;std::string title,path;unsigned depth;};
    std::vector<Pending> pending;
    std::set<int> sources;
    for(const auto &root:roots.sources)
        if(root.index>=0&&sources.insert(root.index).second)pending.push_back({root.index,root.title,{},0});
    std::shuffle(pending.begin(),pending.end(),rng);
    if(pending.size()>64)pending.resize(64);
    std::set<std::pair<int,std::string>> seenFiles,seenDirs;
    for(const auto &p:pending)seenDirs.emplace(p.source,p.path);
    std::size_t budget=8192,seen=0;
    bool anyReadable=pending.empty();
    for(std::size_t i=0;i<pending.size()&&budget&&!cancelled();++i){
        const auto folder=pending[i];
        imagenext::Browse req;req.source=folder.source;req.directory=folder.path;
        if(!browse(req)||!req.success)continue;
        anyReadable=true;
        std::shuffle(req.entries.begin(),req.entries.end(),rng);
        const auto allowance=std::min({std::size_t(1024),budget,req.entries.size()});
        budget-=allowance;
        for(std::size_t j=0;j<allowance;++j){
            if(cancelled())return false;
            const auto &entry=req.entries[j];
            if(entry.path.empty())continue;
            if(entry.directory){
                if(folder.depth<12&&pending.size()<64&&seenDirs.emplace(folder.source,entry.path).second)
                    pending.push_back({folder.source,folder.title,entry.path,folder.depth+1});
                continue;
            }
            if(!seenFiles.emplace(folder.source,entry.path).second)continue;
            PhotoHomeCard card{folder.source,folder.title,entry.path,entry.name.empty()?entry.path:entry.name};
            ++seen;
            if(out.size()<9)out.push_back(std::move(card));
            else {
                const auto pos=std::uniform_int_distribution<std::size_t>(0,seen-1)(rng);
                if(pos<9)out[pos]=std::move(card);
            }
        }
    }
    std::shuffle(out.begin(),out.end(),rng);
    return !cancelled()&&anyReadable;
}
}
