/* Test-only MP3 native service owner, never installed on a real VDR. */
#include <vdr/plugin.h>
#include <cstring>
#include <mutex>
#include <string>
#include "../vendor/mp3/service.h"

class FixtureMp3 final : public cPlugin {
    std::mutex lock;
    uint64_t serial=0,active=0;
    MP3CatalogQueryV1 current{};
    uint64_t artwork=0;
    int64_t artworkTrack=0;
    unsigned submitted=0,completed=0,artworkBusy=0,artworkDelivered=0;
    std::string played;
public:
    const char *Version() override {return "0.1-test";}
    const char *Description() override {return "Test native MP3 owner";}
    bool Service(const char *id,void *data) override {
        std::lock_guard<std::mutex> guard(lock);
        const std::string name=id?id:"";
        if(name=="MP3-Capabilities-v1"){
            if(data){
                auto &c=*static_cast<MP3CapabilitiesV1*>(data);
                c.flags=MP3_CAP_LIBRARY_ENABLED|MP3_CAP_CATALOG_QUERY|MP3_CAP_CATALOG_PLAY|
                    MP3_CAP_RANDOM_ALBUMS|MP3_CAP_ALBUM_ARTWORK_ID|MP3_CAP_ALBUM_SOURCE_ALIAS|
                    MP3_CAP_ALBUM_ALIAS_PLAY|MP3_CAP_ARTWORK;
            }
            return true;
        }
        if(!data)return false;
        if(name=="MP3-CatalogReadSubmit-v1"){
            auto &q=*static_cast<MP3CatalogQueryV1*>(data);
            q.status=MP3_CATALOG_INVALID;q.requestId=0;
            if(active){q.status=MP3_CATALOG_BUSY;return true;}
            if(q.size!=sizeof(q)||q.limit>12||!q.limit)return true;
            if(q.kind==MP3_CATALOG_TRACKS&&q.flags!=MP3_CATALOG_FAVORITES_ONLY&&std::string(q.genre)!="Fixture genre")return true;
            q.requestId=active=++serial;q.status=MP3_CATALOG_ACCEPTED;current=q;++submitted;return true;
        }
        if(name=="MP3-CatalogReadTake-v1"){
            auto &t=*static_cast<MP3CatalogReadTakeV1*>(data);t.ready=2;
            if(!active||active!=t.requestId||t.capacity<12||!t.rows)return true;
            t.result={};t.result.size=sizeof(t.result);t.result.kind=current.kind;
            t.result.requestId=active;t.result.status=MP3_CATALOG_ACCEPTED;t.result.count=1;t.result.rows=t.rows;
            auto &r=t.rows[0];r={};
            if(current.kind==MP3_CATALOG_ALBUMS){
                std::strcpy(r.title,"Fixture album");std::strcpy(r.source,"fixture-alias");
                std::strcpy(r.albumArtist,"Fixture artist");r.id=701;
                r.flags=MP3_CATALOG_ALBUM_SOURCE_ALIAS|MP3_CATALOG_ALBUM_ARTWORK_ID;
            }else if(current.kind==MP3_CATALOG_GENRES){
                std::strcpy(r.title,"Fixture genre");r.count=1;
            }else if(current.kind==MP3_CATALOG_PLAYLISTS){
                std::strcpy(r.title,"Fixture playlist");r.id=903;r.count=1;
            }else{
                std::strcpy(r.title,"Fixture track");r.id=current.flags==MP3_CATALOG_FAVORITES_ONLY?702:703;
                r.favorite=current.flags==MP3_CATALOG_FAVORITES_ONLY;
            }
            active=0;t.ready=1;++completed;return true;
        }
        if(name=="MP3-CatalogReadCancel-v1"){
            if(static_cast<MP3CatalogReadCancelV1*>(data)->requestId==active)active=0;
            return true;
        }
        if(name=="MP3-CatalogArtworkReadSubmit-v1"){
            auto &q=*static_cast<MP3CatalogArtworkV1*>(data);
            // Shared native owner is transiently busy on the first album read.
            if(q.trackId==701&&!artworkBusy){++artworkBusy;q.requestId=0;q.status=MP3_CATALOG_BUSY;return true;}
            q.requestId=artwork=++serial;artworkTrack=q.trackId;q.status=MP3_CATALOG_ACCEPTED;return true;
        }
        if(name=="MP3-CatalogArtworkReadTake-v1"){
            auto &t=*static_cast<MP3CatalogArtworkReadTakeV1*>(data);
            t.ready=(t.requestId==artwork&&t.trackId==artworkTrack)?1:2;
            t.status=MP3_CATALOG_ACCEPTED;t.bytes=0;
            // Small valid RGB PNG; the production decoder and scaling path
            // must deliver real artwork, not just an accepted request.
            static const unsigned char png[]={0x89,0x50,0x4e,0x47,0xd,0xa,0x1a,0xa,0x0,0x0,0x0,0xd,0x49,0x48,0x44,0x52,0x0,0x0,0x0,0x2,0x0,0x0,0x0,0x2,0x8,0x2,0x0,0x0,0x0,0xfd,0xd4,0x9a,0x73,0x0,0x0,0x0,0x10,0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xb8,0xe3,0x26,0x7,0x44,0xc,0x10,0xa,0x0,0x26,0x6,0x5,0x1,0xce,0x36,0x4e,0x19,0x0,0x0,0x0,0x0,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
            if(t.ready==1&&t.trackId==701&&t.png&&t.capacity>=sizeof(png)){
                std::memcpy(t.png,png,sizeof(png));t.bytes=sizeof(png);++artworkDelivered;
            }
            artwork=0;return true;
        }
        if(name=="MP3-CatalogArtworkReadCancel-v1"){artwork=0;return true;}
        if(name=="MP3-CatalogPlay-v1"){
            auto &p=*static_cast<MP3CatalogPlayV1*>(data);
            p.status=MP3_CATALOG_INVALID;p.requestId=0;
            if(p.kind==MP3_PLAY_ALBUM_ALIAS&&std::string(p.source)=="fixture-alias"&&std::string(p.album)=="Fixture album"&&std::string(p.albumArtist)=="Fixture artist"&&!p.id)
                played="album";
            else if(p.kind==MP3_PLAY_TRACK&&(p.id==702||p.id==703))
                played="track:"+std::to_string(p.id);
            else if(p.kind==MP3_PLAY_PLAYLIST&&p.id==903)played="playlist:903";
            else return true;
            p.status=MP3_CATALOG_ACCEPTED;p.requestId=++serial;return true;
        }
        return false;
    }
    const char **SVDRPHelpPages() override {
        static const char *pages[]={"STAT\n    Return fixture service counters.",nullptr};return pages;
    }
    cString SVDRPCommand(const char *cmd,const char *,int &code) override{
        if(std::strcmp(cmd,"STAT"))return nullptr;
        std::lock_guard<std::mutex> guard(lock);code=250;
        return cString::sprintf("submitted=%u completed=%u played=%s busy=%u artwork=%u",submitted,completed,played.c_str(),artworkBusy,artworkDelivered);
    }
};
VDRPLUGINCREATOR(FixtureMp3);
