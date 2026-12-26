#include <algorithm>
#include "../home_layout.h"
#include "../genre_home_artwork.h"
#include "../home_perf.h"
#include "../scraper_detail.h"
#include "../web_palette.h"
#include "../vendor/zapcache/zapcache_service.h"
#include <atomic>
#include <vdr/skins.h>
#include <vdr/recording.h>
#include <memory>
/* Test-only native VDR memory OSD provider; no TV/display hardware. GPL-2.0-or-later. */
#include <vdr/device.h>
#include <vdr/osd.h>
#include <vdr/plugin.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <array>
#include <vector>
#include <string>
#include <png.h>
#include <utility>
// Optional synthetic tuner, explicitly enabled by the native hero test.
static std::atomic<bool> heroTuneFixture{false};
static std::atomic<bool> heroFrameFixture{false};
static std::atomic<uint64_t> heroFrameState{3};
static bool heroStaleRead=false; // main-thread-only injected readback
static cRect heroFixtureRect; // native OSD and ScaleVideo run on the VDR main thread
static std::atomic<bool> heroScaled{false};
static std::atomic<unsigned> heroScaleRestores{0};
class TestDevice final : public cDevice {
public:
    bool ProvidesChannel(const cChannel *,int,bool *detach) const override {
        if(detach)*detach=false;
        return heroTuneFixture.load();
    }
    int NumProvidedSystems() const override {return 1;}
    bool SetChannelDevice(const cChannel *,bool live) override {
        if(!heroTuneFixture.load())return false;
        if(live&&heroFrameFixture.load()){
            heroStaleRead=false;
            heroFrameState.store((heroFrameState.load()&~uint64_t{1})+2);
        }
        return true;
    }
    bool HasProgramme() const override {return heroTuneFixture.load()||cDevice::HasProgramme();}
    bool HasDecoder() const override {return true;}
    // Explicit synthetic device result; production SNAP uses the same API.
    uchar *GrabImage(int &size,bool jpeg,int,int,int) override {
        size=0;
        if(jpeg||!std::getenv("SUITEOSD_SCREENSHOT_DIR"))return nullptr;
        const unsigned char ppm[]={'P','6','\n','2',' ','2','\n','2','5','5','\n',
                                  255,0,0,0,255,0,0,0,255,255,255,255};
        auto *data=static_cast<uchar*>(std::malloc(sizeof(ppm)));
        if(data){std::memcpy(data,ppm,sizeof(ppm));size=sizeof(ppm);}
        return data;
    }
    bool SetPlayMode(ePlayMode) override {return true;}
    void GetOsdSize(int &w,int &h,double &aspect) override {
        w=1280;h=720;aspect=1.0;
        if(const char *size=std::getenv("SUITEOSD_TEST_SIZE")){
            int x=0,y=0;
            if(std::sscanf(size,"%dx%d",&x,&y)==2&&x>=640&&x<=3840&&y>=360&&y<=2160){w=x;h=y;}
        }
    }
    cRect CanScaleVideo(const cRect &r,int) override {return r;}
    void ScaleVideo(const cRect &rect) override {
        heroFixtureRect=rect;
        heroScaled.store(!rect.IsEmpty());
        if(rect.IsEmpty())++heroScaleRestores;
    }
};
// Explicit synthetic replay display probe, never edits a recording.
static int replayFixturePhase=0;
static bool replayFixtureSeen=false;
static std::string replayFixtureDiagnostic;
class TestOsd;
static TestOsd *lastVisualOsd=nullptr;

// Only enabled by the independent visual fixture. Keep one composited
// frame per OSD; the real provider returns dirty rectangles, not full frames.
class TestOsd final : public cOsd {
    const char *visualDir=std::getenv("SUITEOSD_SCREENSHOT_DIR");
    int frameW=0,frameH=0;
    std::vector<tColor> frame;
    std::string pendingScreen,screen;
    bool visualDrawn=false;
    bool visualHomeProgram=false;

    void identifyScreen(int x,int y,const char *s){
        if(!visualDir||!s)return;
        auto at=[&](int a,int b){return x==a*Width()/1600&&y==b*Height()/900;};
        auto eq=[&](const char *v){return std::strcmp(s,v)==0;};
        auto starts=[&](const char *v){return std::strncmp(s,v,std::strlen(v))==0;};
        if(at(104,15)&&eq("VDR Suite")){pendingScreen="home";visualHomeProgram=false;}
        // Match a real synthetic programme drawn by the Home renderer,
        // not an API response or merely the first empty Home flush.
        if((pendingScreen=="home"||screen=="home")&&
            (eq("Morgenmagazin")||eq("Natur und Reisen")||eq("Wissenschaft heute")||
             eq("Krimi am Vormittag")||eq("Kultur und Gesellschaft")||eq("Nachrichten")))
            visualHomeProgram=true;
        if(at(276,24)){
            if(eq("Senderprogramm"))pendingScreen="schedule";
            else if(eq("Sendungsdetails"))pendingScreen="details";
            else if(eq("Timer anlegen"))pendingScreen="confirm";
            else if(eq("Sendergruppen"))pendingScreen="groups";
            else if(eq("Aufnahmen"))pendingScreen="recordings";
            else if(eq("Suche"))pendingScreen="search";
        }
        if(at(168,96)){
            if(starts("Zeit horizontal")){
                pendingScreen=std::strstr(s,"Kanäle 1–2 / 2")&&std::strstr(s,"Gruppe: ARD und ZDF")?
                    "horizontal-ard-zdf":"horizontal";
            }
            else if(starts("Zeit vertikal"))pendingScreen="vertical";
            else if(starts("Live-Liste"))pendingScreen="live";
            else if(starts("Läuft jetzt"))pendingScreen="now";
            else if(starts("Als nächstes"))pendingScreen="next";
        }
        if(at(724,117)&&eq("ARD und ZDF"))pendingScreen="groups-ard-zdf";
        if(at(154,110)&&eq("Aufnahmen, EPG und Personen"))pendingScreen="search";
        if(at(157,108)&&eq("a"))pendingScreen="search-pending";
        if(at(1080,192)&&std::strstr(s," Treffer"))pendingScreen="results";
        if(eq("Edit timer"))pendingScreen="editor";
        if(eq("Fixture native conflicts"))pendingScreen="conflicts";
    }

    void collectVisual(cPixmapMemory &memory){
        if(!visualDir)return;
        int w=0,h=0;double aspect=1.0;
        if(auto *device=cDevice::PrimaryDevice())device->GetOsdSize(w,h,aspect);
        if(w<=0||h<=0)return;
        if(w!=frameW||h!=frameH){
            frameW=w;frameH=h;frame.assign(size_t(w)*h,0);
        }
        const auto &r=memory.ViewPort();
        const int x=Left()+r.X(),y=Top()+r.Y();
        const int x0=std::max(0,x),y0=std::max(0,y);
        const int x1=std::min(w,x+r.Width()),y1=std::min(h,y+r.Height());
        if(x1<=x0||y1<=y0)return;
        for(int row=y0;row<y1;++row){
            const auto offset=(size_t(row-y)*r.Width()+x0-x)*sizeof(tColor);
            std::memcpy(frame.data()+size_t(row)*w+x0,memory.Data()+offset,size_t(x1-x0)*sizeof(tColor));
        }
        visualDrawn=true;
    }

    const char *fixtureTitle=nullptr;
    const char *fixtureSearch=nullptr;
    const char *fixtureTimerMenu=nullptr;
    const char *fixtureHomeAction=nullptr;
    const char *fixtureSchedule=nullptr;
    const char *fixtureScheduleTimer=nullptr;
    bool fixtureGroups=false;
    bool fixtureConflictPreview=false;
    bool fixtureZapReady=false;
    bool fixtureHeroHole=false,fixtureHeroPending=false;
    bool fixtureHomeCurrent=false;
    const char *fixtureHomeRecordingTitle=nullptr;
    bool fixtureHistoryEpisode=false;
    bool fixtureConflictUnavailable=false;
    // Sample actual composited dirty rectangles from RenderPixmaps(), not
    // draw calls or HTTP/worker counters. Keep the last displayed pixels.
    std::array<tColor,7> moviePixels{};
    std::array<bool,7> movieKnown{};
    bool movieReported=false;
    struct GenrePixelProbe {
        std::array<int,2> x{},y{};
        std::array<tColor,2> expected{},actual{};
        std::array<bool,2> known{};
        bool ready=false,reported=false;
    };
    std::array<GenrePixelProbe,2> genreProbes;
    bool genrePrepared=false;
    void prepareGenreProbes(){
        if(genrePrepared)return;
        genrePrepared=true;
        if(!std::getenv("SUITEOSD_TEST_GENRE_PIXELS"))return;
        using HL=suiteosd::HomeLayout;
        const auto X=[&](int n){return n*Width()/1600;};
        const auto Y=[&](int n){return n*Height()/900;};
        const int x=HL::cardX(0),top=HL::headingY(HL::rows-1)+HL::titleHeight;
        for(int i=0;i<2;++i){
            const auto asset=i?suiteosd::MusicGenreHomeMotif("Fixture genre"):suiteosd::GenreHomeMotif("drama");
            const auto art=suiteosd::ReadGenreHomeArtwork(asset,X(HL::posterW),Y(i?HL::posterW:HL::posterH));
            if(!art.valid())continue;
            auto &probe=genreProbes[i];
            const int left=X(x)+(X(HL::cardWidth)-art.width)/2;
            const int originY=i?Y(top)+(Y(HL::cardWidth)-art.height)/2:Y(top+1);
            for(int j=0;j<2;++j){
                const int ax=art.width*(j+1)/3,ay=art.height/2;
                probe.x[j]=left+ax;probe.y[j]=originY+ay;
                probe.expected[j]=art.argb[size_t(ay)*art.width+ax];
            }
            probe.ready=true;
        }
    }
public:
    TestOsd(int x,int y,uint level):cOsd(x,y,level){}
    ~TestOsd() override {if(lastVisualOsd==this)lastVisualOsd=nullptr;}
    void SetActive(bool on) override {
        cOsd::SetActive(on);
        if(!on&&lastVisualOsd==this)lastVisualOsd=nullptr;
        if(on&&visualDir&&!frame.empty()&&!screen.empty())lastVisualOsd=this;
    }

    void DrawRectangle(int x1,int y1,int x2,int y2,tColor color) override {
        if(visualDir&&x1==0&&y1==0&&x2>=Width()-1&&y2>=Height()-1)
            pendingScreen="unknown";
        if(heroFrameFixture.load()&&!heroFixtureRect.IsEmpty()&&color==clrTransparent&&
            x1==heroFixtureRect.X()&&y1==heroFixtureRect.Y()&&
            x2==x1+heroFixtureRect.Width()-1&&y2==y1+heroFixtureRect.Height()-1)
            fixtureHeroHole=true;
        cOsd::DrawRectangle(x1,y1,x2,y2,color);
    }

    // SVDRP is handled by the test VDR main loop. No filesystem writes
    // inside RenderPixmaps/LOCK_PIXMAPS or normal timing runs.
    cString SaveVisual(const char *option,int &code){
        char filename[96]={},expected[40]={},extra[2]={};
        if(!visualDir||!option||std::sscanf(option,"%95s %39s %1s",filename,expected,extra)!=2){
            code=501;return "SNAP requires name and expected screen";
        }
        const std::string name=filename;
        if(name.empty()||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos){
            code=501;return "Invalid screenshot name";
        }
        if(!Active()||frame.empty()||screen!=expected){
            code=550;return cString::sprintf("Current screen: %s",screen.c_str());
        }
        std::vector<unsigned char> rgba(frame.size()*4);
        for(size_t i=0;i<frame.size();++i){
            const tColor c=frame[i];
            rgba[i*4]=static_cast<unsigned char>(c>>16);
            rgba[i*4+1]=static_cast<unsigned char>(c>>8);
            rgba[i*4+2]=static_cast<unsigned char>(c);
            rgba[i*4+3]=static_cast<unsigned char>(c>>24);
        }
        const std::string path=std::string(visualDir)+"/"+name+".png";
        png_image image{};
        image.version=PNG_IMAGE_VERSION;image.width=frameW;image.height=frameH;image.format=PNG_FORMAT_RGBA;
        const bool ok=png_image_write_to_file(&image,path.c_str(),0,rgba.data(),0,nullptr)!=0;
        if(!ok){const std::string error=image.message;png_image_free(&image);code=550;return cString::sprintf("PNG error: %s",error.c_str());}
        png_image_free(&image);
        code=250;return cString::sprintf("%s %dx%d",screen.c_str(),frameW,frameH);
    }
    void DrawText(int x,int y,const char *s,tColor fg,tColor bg,const cFont *font,
                  int w=0,int h=0,int alignment=taDefault) override {
        cOsd::DrawText(x,y,s,fg,bg,font,w,h,alignment);
        identifyScreen(x,y,s);
        if(s&&std::strcmp(s,"Puffer bereit")==0)fixtureZapReady=true;
        if(heroFrameFixture.load()&&s&&std::strcmp(s,"Senderwechsel …")==0)fixtureHeroPending=true;
        if(s&&std::strcmp(s,"Aufnahmeanteil: 75 %")==0)fixtureConflictPreview=true;
        // Search timer markers are emitted only after the actual OSD flush.
        if(s){
            if(std::strcmp(s,"Suite timer fixture")==0){
                if(y==260*Height()/900)fixtureSearch="fixture_timer_search_result";
                else if(y==120*Height()/900)fixtureSearch="fixture_timer_detail";
            }else if(std::strcmp(s,"Actor recording fixture")==0)fixtureSearch="fixture_named_recording";
            else if(std::strcmp(s,"Fixture Actor · Schauspiel")==0)fixtureSearch="fixture_epg_cast";
            else if(std::strcmp(s,"Aufnahme programmiert")==0)fixtureSearch="fixture_timer_created";
            else if(std::strcmp(s,"Ein Timer für diese Sendung ist bereits vorhanden")==0||
                    std::strcmp(s,"Ein entsprechender Timer ist bereits vorhanden")==0)
                fixtureSearch="fixture_timer_duplicate";
            else if(std::strcmp(s,"Sendung nicht mehr im lokalen EPG vorhanden")==0)
                fixtureSearch="fixture_timer_stale";
        }
        if(s){
            // Distinguish the typed native timer row from a generic label.
            if(x==73*Width()/1600&&y==232*Height()/900){
                if(std::strcmp(s,"Aktiv")==0)fixtureTimerMenu="fixture_native_timer_active";
                else if(std::strcmp(s,"Aus")==0)fixtureTimerMenu="fixture_native_timer_inactive";
            }else if(std::strcmp(s,"Edit timer")==0)
                fixtureTimerMenu="fixture_native_timer_editor";
            if(std::strcmp(s,"Konfliktprüfung nicht verfügbar")==0)
                fixtureConflictUnavailable=true;
            if(std::strcmp(s,"Delete timer?")==0)
                fixtureTimerMenu="fixture_native_timer_delete_confirm";
            if(std::strcmp(s,"Fixture native search timers")==0)
                fixtureTimerMenu="fixture_epgsearch_direct";
            else if(std::strcmp(s,"Fixture native search child")==0)
                fixtureTimerMenu="fixture_epgsearch_child";
            else if(std::strcmp(s,"Fixture native conflicts")==0)
                fixtureTimerMenu="fixture_epgsearch_conflicts";
        }
        // Observe actual Home OSD text and native timer confirmation.
        if(s){
            // Focus context is drawn independently of transient footer notices.
            if(x==(suiteosd::HomeLayout::cardX(0)+4)*Width()/1600&&
               y==(suiteosd::HomeLayout::viewportBottom+4)*Height()/900){
                if(std::strcmp(s,"Suite current fixture")==0)fixtureHomeCurrent=true;
                else if(std::strcmp(s,"Papillon")==0)fixtureHomeRecordingTitle="fixture_home_papillon";
                else if(std::strcmp(s,"Rom")==0)fixtureHomeRecordingTitle="fixture_home_rom";
                else if(std::strcmp(s,"Battlestar Galactica")==0)fixtureHomeRecordingTitle="fixture_history_series_flushed";
            }
            if(y==(suiteosd::HomeLayout::viewportBottom+5)*Height()/900&&
               std::strncmp(s,"S02 E05 · Der Bauernhof",std::strlen("S02 E05 · Der Bauernhof"))==0)
                fixtureHistoryEpisode=true;
            if(x==(suiteosd::HomeLayout::left+14)*Width()/1600&&y==858*Height()/900){
                if(std::strcmp(s,"OK: Details")==0)fixtureHomeAction="fixture_home_next_hint";
                else if(std::strcmp(s,"OK: Live-TV")==0)fixtureHomeAction="fixture_home_live_hint";
            }else if(x==301*Width()/1600&&y==190*Height()/900){
                if(std::strcmp(s,"Suite timer fixture")==0)fixtureHomeAction="fixture_home_next_detail";
                else if(std::strcmp(s,"Suite current fixture")==0)fixtureHomeAction="fixture_home_now_detail";
            }else if(x==301*Width()/1600&&y==643*Height()/900&&
                     std::strcmp(s,"OK: Timer bestätigen · Zurück: Abbrechen")==0)
                fixtureHomeAction="fixture_home_timer_confirm";
        }
        if(s&&x==170*Width()/1600&&y==117*Height()/900&&std::strcmp(s,"VDR-Sendergruppen")==0)
            fixtureGroups=true;
        if(s&&x==984*Width()/1600&&(y==480*Height()/900||y==249*Height()/900)){
            if(std::strcmp(s,"Suite current fixture")==0)fixtureSchedule="fixture_schedule_today";
            else if(std::strcmp(s,"Suite tomorrow fixture")==0)fixtureSchedule="fixture_schedule_tomorrow";
        }
        if(s&&x==984*Width()/1600&&y==760*Height()/900){
            if(std::strcmp(s,"Timer vorhanden")==0)fixtureScheduleTimer="fixture_schedule_timer_present";
            else if(std::strcmp(s,"Rot: Aufnahme programmieren")==0)fixtureScheduleTimer="fixture_schedule_timer_absent";
        }
        if(s&&std::strcmp(s,"Aufnahme programmieren?  OK: Bestätigen  ·  Zurück: Abbrechen")==0)
            fixtureScheduleTimer="fixture_epg_timer_confirm";
        if(s&&x==306*Width()/1600&&y==120*Height()/900&&std::strcmp(s,"Suite tomorrow fixture")==0&&
           fixtureScheduleTimer==nullptr)
            fixtureScheduleTimer="fixture_epg_timer_return";
        // Fixed fixture-only title markers, never log arbitrary strings.
        // Match the detail hero title row, not Home/genre labels.
        if(s&&y==149*Height()/900&&x==350*Width()/1600){
            if(std::strcmp(s,"Papillon")==0)fixtureTitle="fixture_original_title_flushed";
            else if(std::strcmp(s,"Papillon (corrected fixture)")==0)fixtureTitle="fixture_corrected_title_flushed";
            else if(std::strcmp(s,"Synthetic 000000")==0)fixtureTitle="fixture_native_title_flushed";
        }
    }
    void Flush() override {
        prepareGenreProbes();
        std::array<tColor,4> replayPixels{};
        std::array<bool,4> replayKnown{};
        std::array<tColor,4> epgKeys{};
        std::array<bool,4> epgKnown{};
        {
            LOCK_PIXMAPS;
            while(auto *pixmap=RenderPixmaps()){
                if(auto *memory=dynamic_cast<cPixmapMemory *>(pixmap)){
                    const auto &r=memory->ViewPort();
                    collectVisual(*memory);
                    if(replayFixturePhase){
                        const int x0=369*Width()/1600;
                        const int w=1129*Width()/1600-x0+1;
                        const int y0=160*Height()/230;
                        const int y=y0+(183*Height()/230-y0+1)/2;
                        const std::array<int,4> positions{{250,600,400,800}};
                        for(size_t i=0;i<positions.size();++i){
                            const int x=x0+w*positions[i]/1000;
                            if(x>=r.X()&&x<r.X()+r.Width()&&y>=r.Y()&&y<r.Y()+r.Height()){
                                const auto offset=(size_t(y-r.Y())*r.Width()+x-r.X())*sizeof(tColor);
                                std::memcpy(&replayPixels[i],memory->Data()+offset,sizeof(tColor));
                                replayKnown[i]=true;
                            }
                        }
                    }
                    if(fixtureSchedule){
                        const std::array<int,4> positions{{431,676,871,1066}};
                        const int y=865*Height()/900;
                        for(size_t i=0;i<positions.size();++i){
                            const int x=positions[i]*Width()/1600;
                            if(x>=r.X()&&x<r.X()+r.Width()&&y>=r.Y()&&y<r.Y()+r.Height()){
                                const auto offset=(size_t(y-r.Y())*r.Width()+x-r.X())*sizeof(tColor);
                                std::memcpy(&epgKeys[i],memory->Data()+offset,sizeof(tColor));
                                epgKnown[i]=true;
                            }
                        }
                    }
                    for(auto &probe:genreProbes)if(probe.ready&&!probe.reported){
                        for(int j=0;j<2;++j){
                            const int x=probe.x[j],y=probe.y[j];
                            if(x>=r.X()&&x<r.X()+r.Width()&&y>=r.Y()&&y<r.Y()+r.Height()){
                                const auto offset=(size_t(y-r.Y())*r.Width()+x-r.X())*sizeof(tColor);
                                std::memcpy(&probe.actual[j],memory->Data()+offset,sizeof(tColor));
                                probe.known[j]=true;
                            }
                        }
                    }
                    for(int i=0;i<7;++i){
                        const int x=(suiteosd::HomeLayout::cardX(i)+suiteosd::HomeLayout::cardWidth/2)*Width()/1600;
                        const int y=(suiteosd::HomeLayout::headingY(suiteosd::HomeLayout::rows-1)+suiteosd::HomeLayout::titleHeight+45)*Height()/900;
                        if(x>=r.X()&&x<r.X()+r.Width()&&y>=r.Y()&&y<r.Y()+r.Height()){
                            const auto offset=(size_t(y-r.Y())*r.Width()+x-r.X())*sizeof(tColor);
                            std::memcpy(&moviePixels[i],memory->Data()+offset,sizeof(tColor));
                            movieKnown[i]=true;
                        }
                    }
                }
                DestroyPixmap(pixmap);
            }
        }
        if(visualDir&&visualDrawn){
            if(!pendingScreen.empty())screen=std::move(pendingScreen);
            pendingScreen.clear();visualDrawn=false;
            if(Active())lastVisualOsd=this;
            if(screen=="home"&&frameW>0&&frameH>0&&frame.size()==size_t(frameW)*frameH){
                const auto pixel=[&](int x,int y){return frame[size_t(y*frameH/900)*frameW+x*frameW/1600];};
                const auto a=pixel(10,890),b=pixel(150,890);
                if(a==suiteosd::webBackground&&b==suiteosd::webBackground)suiteosd::homeTrace("fixture_home_sidebar_hidden");
                else if(a==suiteosd::webSurface&&b==suiteosd::webBackground)suiteosd::homeTrace("fixture_home_sidebar_icons");
                else if(a==suiteosd::webSurface&&b==suiteosd::webSurface)suiteosd::homeTrace("fixture_home_sidebar_expanded");
            }
            if(screen=="home"&&visualHomeProgram){
                suiteosd::homeTrace("fixture_visual_home_program");
                visualHomeProgram=false;
            }
        }
        if(replayFixturePhase){
            using namespace suiteosd;
            const std::array<tColor,4> expected=replayFixturePhase==1?
                std::array<tColor,4>{{webText,webText,webPrimary,webLine}}:
                std::array<tColor,4>{{webLine,webLine,webLine,webLine}};
            replayFixtureSeen=replayPixels==expected;
            for(bool known:replayKnown)replayFixtureSeen=replayFixtureSeen&&known;
            if(!replayFixtureSeen){
                char diagnostic[384]={};
                std::snprintf(diagnostic,sizeof(diagnostic),
                    "NATIVE_REPLAY_PIXELS phase=%d osd=%dx%d active=%d expected=%08x,%08x,%08x,%08x actual=%08x,%08x,%08x,%08x known=%d,%d,%d,%d\n",
                    replayFixturePhase,Width(),Height(),int(Active()),
                    unsigned(expected[0]),unsigned(expected[1]),unsigned(expected[2]),unsigned(expected[3]),
                    unsigned(replayPixels[0]),unsigned(replayPixels[1]),unsigned(replayPixels[2]),unsigned(replayPixels[3]),
                    int(replayKnown[0]),int(replayKnown[1]),int(replayKnown[2]),int(replayKnown[3]));
                replayFixtureDiagnostic+=std::string(diagnostic).substr(0,std::strlen(diagnostic)-1)+"; ";
                std::fputs(diagnostic,stderr);
            }
        }
        for(int i=0;i<2;++i){
            auto &probe=genreProbes[i];
            if(probe.ready&&!probe.reported&&probe.known[0]&&probe.known[1]&&probe.actual==probe.expected){
                suiteosd::homeTrace(i?"fixture_music_genre_pixels":"fixture_film_genre_pixels");
                probe.reported=true;
            }
        }
        if(!movieReported){
            const std::array<tColor,7> expected{{0xFFE01820u,0xFF18E020u,0xFFE0E020u,0xFF1820E0u,0xFFE020E0u,0xFF20E0E0u,0xFF907030u}};
            bool matches=true;
            for(int i=0;i<7;++i){
                matches=matches&&movieKnown[i];
                if(i==2){ // failed artwork must not show any other fixture's poster
                    for(auto color:expected)matches=matches&&moviePixels[i]!=color;
                }else matches=matches&&moviePixels[i]==expected[i];
            }
            if(matches){
                if(const char *mode=std::getenv("VDR_SUITEOSD_TIMING")){
                    const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
                    std::fprintf(stderr,"HOME_TRACE mode=%s id=0 stage=fixture_movie_posters_flushed ns=%lld\n",
                                 mode,static_cast<long long>(ns));
                }
                movieReported=true;
            }
        }
        const std::array<tColor,4> expectedEpgKeys{{0xFFFF414Du,0xFF00D76Bu,0xFFFFDA28u,0xFF008CFFu}};
        const bool epgKeysMatch=fixtureSchedule&&epgKeys==expectedEpgKeys&&
            std::all_of(epgKnown.begin(),epgKnown.end(),[](bool known){return known;});
        for(const auto *marker:{fixtureTitle,fixtureSearch,fixtureTimerMenu,fixtureHomeAction,fixtureSchedule,
            fixtureScheduleTimer,epgKeysMatch?"fixture_epg_key_pixels":nullptr,
            fixtureGroups?"fixture_epg_groups":nullptr,
            fixtureConflictPreview?"fixture_epgsearch_conflict_preview":nullptr,
            fixtureConflictUnavailable?"fixture_native_timer_conflict_unavailable":nullptr,
            fixtureZapReady?"fixture_zap_ready":nullptr,
            fixtureHeroHole?"fixture_hero_frame_open":nullptr,
            fixtureHeroPending&&!fixtureHeroHole?"fixture_hero_frame_covered":nullptr,
            fixtureHeroPending&&fixtureHeroHole?"fixture_hero_frame_invalid":nullptr,
            fixtureHomeCurrent?"fixture_home_current_programme":nullptr,
            fixtureHomeRecordingTitle&&std::strcmp(fixtureHomeRecordingTitle,"fixture_history_series_flushed")==0&&!fixtureHistoryEpisode?nullptr:fixtureHomeRecordingTitle})if(marker){
            if(const char *mode=std::getenv("VDR_SUITEOSD_TIMING")){
                const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                std::fprintf(stderr,"HOME_TRACE mode=%s id=0 stage=%s ns=%lld\n",
                             mode,marker,static_cast<long long>(ns));
            }
        }
        fixtureHeroHole=false;fixtureHeroPending=false;
        fixtureTitle=nullptr;fixtureSearch=nullptr;fixtureTimerMenu=nullptr;fixtureHomeAction=nullptr;
        fixtureConflictUnavailable=false;fixtureSchedule=nullptr;fixtureScheduleTimer=nullptr;fixtureGroups=false;fixtureConflictPreview=false;fixtureZapReady=false;fixtureHomeCurrent=false;fixtureHomeRecordingTitle=nullptr;fixtureHistoryEpisode=false;
    }
};
class TestProvider final : public cOsdProvider {
    bool ProvidesTrueColor() override {return true;}
    cOsd *CreateOsd(int x,int y,uint level) override {return new TestOsd(x,y,level);}
};
// Model the TVScraper localized-name fallback that writes to name even
// when the caller only wants episode overview/runtime. No real scraper DB.
class EpisodeOutputProbe final : public cScraperVideo {
public:
    bool called=false, allOutputs=false, available=true;
    tvType getVideoType() override {return tSeries;}
    int getDbId() override {return 1;}
    int getEpisodeNumber() override {return 2;}
    int getSeasonNumber() override {return 1;}
    bool getOverview(std::string *title,std::string *episode,std::string *,int *runtime,
                     std::string *,int *,std::string *) override {
        *title="Fixture series";*episode="Original episode";*runtime=30;return true;
    }
    cTvMedia getImage(cImageLevels,cOrientations,bool) override {return {};}
    std::vector<cTvMedia> getImages(eOrientation,int,bool) override {return {};}
    std::vector<std::unique_ptr<cCharacter>> getCharacters(bool) override {return {};}
    int getDurationDeviation() override {return 0;}
    int getHD() override {return 1;}
    int getLanguage() override {return 0;}
    bool getMovieOrTv(std::string *,std::string *,std::string *,std::string *overview,
        std::vector<std::string> *,std::string *,std::string *,bool *,int *,float *,
        float *,int *,std::vector<std::string> *,std::string *,int *,int *,int *,
        std::string *,std::string *,std::vector<std::string> *,int *) override {
        *overview="Series overview";return true;
    }
    bool getEpisode(std::string *name,std::string *overview,int *absolute,
        std::string *aired,int *runtime,float *vote,int *count,std::string *imdb) override {
        called=true;allOutputs=name&&overview&&absolute&&aired&&runtime&&vote&&count&&imdb;
        if(!allOutputs||!available)return false;
        *name="no name found";*overview="Episode overview";*runtime=42;return true;
    }
};
static bool CheckScraperEpisodeOutputs(){
    EpisodeOutputProbe probe;
    const auto detail=suiteosd::ReadScraperDetail(&probe,false);
    if(!probe.called||!probe.allOutputs||detail.title!="Fixture series"||
        detail.episode!="Original episode"||detail.overview!="Episode overview"||detail.runtime!=42)
        return false;
    probe.available=false;
    const auto fallback=suiteosd::ReadScraperDetail(&probe,false);
    return fallback.episode=="Original episode"&&fallback.overview=="Series overview"&&fallback.runtime==30;
}
class TestOutput final : public cPlugin {
    std::atomic<bool> zapFixture{false};
    std::atomic<int> selectedZap{0};
public:
    bool Service(const char *id,void *data) override {
        if(!id)return false;
        if(std::strcmp(id,"VaapiVideo-FirstPicture-v1.0")==0&&heroFrameFixture.load()){
            if(data){
                auto state=heroFrameState.load();
                if(heroStaleRead&&state>=4){
                    state=((state&~uint64_t{1})-2)|uint64_t{1};
                    if(const char *mode=std::getenv("VDR_SUITEOSD_TIMING")){
                        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
                        std::fprintf(stderr,"HOME_TRACE mode=%s id=0 stage=fixture_hero_stale_read ns=%lld\n",
                                     mode,static_cast<long long>(ns));
                    }
                }
                *static_cast<uint64_t *>(data)=state;
            }
            return true;
        }
        if(!zapFixture.load())return false;
        if(std::strcmp(id,ZAPCACHE_SELECT_V1_0)==0){
            if(data)selectedZap.store(*static_cast<const int *>(data));
            return true;
        }
        if(std::strcmp(id,ZAPCACHE_CHANNELS_V1_0)==0){
            if(data){
                auto &result=*static_cast<ZapCacheChannels_v1_0 *>(data);
                result={};
                const int number=selectedZap.load();
                if(number>0){result.count=1;result.channels[0]={number,2,true,false};}
            }
            return true;
        }
        return false;
    }
    const char *Version() override{return "0.1";}
    const char *Description() override{return "Native memory OSD timing fixture";}
    bool Initialize() override {new TestDevice;new TestProvider;return true;}
    cString SVDRPCommand(const char *command,const char *option,int &code) override {
        if(std::strcmp(command,"SCRP")==0){
            const bool ok=CheckScraperEpisodeOutputs();
            code=ok?250:550;return ok?"Scraper episode output storage PASS":"Scraper episode output storage FAILED";
        }
        if(std::strcmp(command,"ZFRM")==0){
            if(option&&std::strcmp(option,"on")==0){heroFrameState.store(3);heroFrameFixture.store(true);}
            if(option&&std::strcmp(option,"stale")==0)heroStaleRead=true;
            if(option&&std::strcmp(option,"ready")==0){heroStaleRead=false;heroFrameState.fetch_or(uint64_t{1});}
            if(option&&std::strcmp(option,"off")==0){heroStaleRead=false;heroFrameFixture.store(false);}
            code=250;return cString::sprintf("%llu",static_cast<unsigned long long>(heroFrameState.load()));
        }
        if(std::strcmp(command,"ZTUN")==0){
            if(option&&std::strcmp(option,"on")==0)heroTuneFixture.store(true);
            if(option&&std::strcmp(option,"off")==0)heroTuneFixture.store(false);
            code=250;return cString::sprintf("%d %u",int(heroScaled.load()),heroScaleRestores.load());
        }
        if(std::strcmp(command,"ZSEL")==0){
            if(option&&std::strcmp(option,"on")==0){selectedZap.store(0);zapFixture.store(true);}
            if(option&&std::strcmp(option,"off")==0){zapFixture.store(false);selectedZap.store(0);}
            code=250;return cString::sprintf("%d",selectedZap.load());
        }
        if(std::strcmp(command,"SNAP")==0){
            if(!lastVisualOsd){code=550;return "No active visual frame";}
            return lastVisualOsd->SaveVisual(option,code);
        }
        if(std::strcmp(command,"REPL")!=0)return nullptr;
        if(!Skins.Current()||std::strcmp(Skins.Current()->Name(),"suiteosd")!=0){
            code=550;return "Suite replay skin not selected";
        }
        // VDR returns a dummy OSD when a default-level OSD is already open.
        // Let its own startup channel display expire before probing the skin.
        if(cOsd::IsOpen()){code=450;return "Default OSD still occupied";}
        cMarks marks;
        static_cast<cConfig<cMark>&>(marks).Add(new cMark(250));
        static_cast<cConfig<cMark>&>(marks).Add(new cMark(600));
        std::unique_ptr<cSkinDisplayReplay> display(Skins.Current()->DisplayReplay(false));
        display->SetMarks(&marks);
        display->SetTitle("Synthetic replay marks");
        display->SetProgress(100,1000);
        replayFixtureDiagnostic.clear();
        replayFixturePhase=1;
        replayFixtureSeen=false;
        display->Flush();
        const bool withMarks=replayFixtureSeen;
        marks.Del(marks.First());
        marks.Del(marks.First());
        replayFixturePhase=2;
        replayFixtureSeen=false;
        display->Flush();
        const bool withoutMarks=replayFixtureSeen;
        replayFixturePhase=0;
        if(!withMarks||!withoutMarks){
            code=550;
            return cString::sprintf("Replay mark pixel mismatch: %s",replayFixtureDiagnostic.empty()?"no provider flush observed":replayFixtureDiagnostic.c_str());
        }
        code=250;
        return "Native replay mark pixels and removal PASS";
    }
};
VDRPLUGINCREATOR(TestOutput);
