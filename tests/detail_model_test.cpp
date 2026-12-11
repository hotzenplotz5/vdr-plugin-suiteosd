#include "../detail_model.h"
#include "../scraper_episode.h"
#include "../search_navigation.h"
#include <cassert>

struct EpisodeService {
    bool found = true;
    bool hasDetails = true;
    bool getEpisode(std::string *name, std::string *overview, int *absoluteNumber,
                    std::string *firstAired, int *runtime, float *voteAverage,
                    int *voteCount, std::string *imdbId)
    {
        assert(name && overview && absoluteNumber && firstAired && runtime &&
               voteAverage && voteCount && imdbId);
        *name = "no name found";
        if (hasDetails) { *overview = "Episode overview"; *runtime = 42; }
        return found;
    }
};

static void CheckScraperEpisode()
{
    EpisodeService service;
    std::string overview = "EPG fallback";
    int runtime = 30;
    service.found = false;
    suiteosd::ReadScraperEpisode(service, overview, runtime);
    assert(overview == "EPG fallback" && runtime == 30);
    service.found = true;
    service.hasDetails = false;
    suiteosd::ReadScraperEpisode(service, overview, runtime);
    assert(overview == "EPG fallback" && runtime == 30);
    service.hasDetails = true;
    suiteosd::ReadScraperEpisode(service, overview, runtime);
    assert(overview == "Episode overview" && runtime == 42);
}

int main()
{
    CheckScraperEpisode();
    {
        suiteosd::DetailMetadata rom;
        rom.title="Rom";rom.episode="Wie Titus Pullo die Republik stürzte";rom.season=1;rom.episodeNumber=2;
        assert(suiteosd::RecordingDisplayTitle(rom,"DE - Rom (2005) (US)")=="Rom");
        assert(suiteosd::RecordingEpisodeLabel(rom)=="S1 E2 · Wie Titus Pullo die Republik stürzte");
        assert(suiteosd::RecordingDisplayTitle({},"Native Aufnahme")=="Native Aufnahme");
        assert(suiteosd::RecordingEpisodeLabel({}).empty());
        const auto bytes=[](const std::string &s){return int(s.size());};
        assert(suiteosd::EllipsizeUtf8("Rom",3,bytes)=="Rom");
        assert(suiteosd::EllipsizeUtf8("Ärger",4,bytes)=="…");
        assert(suiteosd::EllipsizeUtf8("Ärger",5,bytes)=="Ä…");
        assert(suiteosd::EllipsizeUtf8("Rom",2,bytes).empty());
    }

    using namespace suiteosd;
    assert(std::string(MissingArtworkLabel())=="No Artwork");
    assert(std::string(MissingArtworkLabel(true))=="Artwork wird geladen …");
    auto pos=ObserveNativeReplayPosition(true,3000,90000,25.0);
    assert(pos&&pos->positionSeconds==120&&pos->durationSeconds==3601);
    pos=ObserveNativeReplayPosition(true,0,89999,25.0);
    assert(pos&&pos->positionSeconds==0&&pos->durationSeconds==3600);
    // NTSC/fractional rates and the last observed frame are not EOF evidence.
    pos=ObserveNativeReplayPosition(true,2997,2997,29.97);
    assert(pos&&pos->positionSeconds==100&&pos->durationSeconds==101&&pos->lastFrame);
    assert(NativeTerminalProgress(pos,true,true,true)->positionSeconds==101);
    assert(NativeTerminalProgress(pos,false,true,true)->positionSeconds==100);
    assert(NativeTerminalProgress(pos,true,false,true)->positionSeconds==100);
    assert(NativeTerminalProgress(pos,true,true,false)->positionSeconds==100);
    const auto nearEnd=ObserveNativeReplayPosition(true,2996,2997,29.97);
    assert(nearEnd&&!nearEnd->lastFrame&&NativeTerminalProgress(nearEnd,true,true,true)->positionSeconds==99);
    assert(!NativeTerminalProgress(std::nullopt,true,true,true));
    // Stop while the baseline worker is still reading: preserve the captured
    // native sample, then use the original baseline once it becomes ready.
    const auto stopped=NativeTerminalProgress(nearEnd,false,false,true);
    assert(NativeReplayWriteState(stopped,true,true,false)==NativeReplayWriteDecision::Wait);
    assert(NativeReplayWriteState(stopped,true,true,true)==NativeReplayWriteDecision::Ready);
    assert(NativeReplayWriteState(stopped,false,true,true)==NativeReplayWriteDecision::Discard);
    assert(NativeReplayWriteState(stopped,true,false,false)==NativeReplayWriteDecision::Discard);
    assert(NativeReplayWriteState(std::nullopt,true,true,true)==NativeReplayWriteDecision::Discard);
    assert(NativeReplayWriteState(NativeReplayPosition{0,100,false},true,true,true)==NativeReplayWriteDecision::Discard);
    assert(NativeReplayWriteState(NativeReplayPosition{100,100,false},true,true,true)==NativeReplayWriteDecision::Discard);
    assert(NativeReplayWriteState(NativeTerminalProgress(pos,true,true,true),true,true,true)==NativeReplayWriteDecision::Ready);
    assert(!ObserveNativeReplayPosition(false,0,89999,25.0));
    assert(!ObserveNativeReplayPosition(true,-1,89999,25.0));
    assert(!ObserveNativeReplayPosition(true,90000,89999,25.0));
    assert(!ObserveNativeReplayPosition(true,1,-1,25.0));
    assert(!ObserveNativeReplayPosition(true,1,100,0.0));
    assert(!ObserveNativeReplayPosition(true,1,100,std::numeric_limits<double>::quiet_NaN()));
    assert(!ObserveNativeReplayPosition(true,1,100,std::numeric_limits<double>::infinity()));
    assert(!ObserveNativeReplayPosition(true,1,100,1e-20));
    DetailMetadata pending;
    pending.loading=true;
    assert(MetadataStatus(pending)=="Suite-Metadaten werden geladen …");
    assert(EmptyCreditsText(pending)=="Mitwirkende werden geladen …");
    pending.loading=false;pending.state="absent";pending.settlementKnown=true;
    assert(MetadataStatus(pending)=="Metadaten noch nicht abschließend ermittelt");
    assert(EmptyCreditsText(pending)=="Mitwirkende noch nicht ermittelt");
    pending.settled=true;
    assert(MetadataStatus(pending)=="Keine erweiterten Metadaten vorhanden");
    pending.state="partial";assert(MetadataStatus(pending)=="Metadaten teilweise verfügbar");
    pending.state="available";assert(MetadataStatus(pending).empty());
    pending.firstAired="2005-01-02";assert(HeroFacts(pending)=="2005");
    assert(CreditRoleLabel("actor")=="Schauspiel"&&CreditRoleLabel("director")=="Regie");
    assert(CreditRoleLabel("Gast")=="Gast");
    DetailMetadata history;history.title="Battlestar Galactica";history.episode="Der Bauernhof";history.season=2;history.episodeNumber=5;
    assert(HistoryEpisodeLabel(history)=="S02 E05 · Der Bauernhof");
    history.season=0;assert(HistoryEpisodeLabel(history)=="Der Bauernhof");
    history.episode.clear();assert(HistoryEpisodeLabel(history).empty());
    DetailMetadata data;
    AddCredit(data, {"Will Smith", "Schauspiel", "Del Spooner", ""});
    AddCredit(data, {"Will Smith", "Schauspiel", "Del Spooner", "portrait.png"});
    AddCredit(data, {"Will Smith", "Produktion", "", ""});
    AddCredit(data, {"", "Schauspiel", "", ""});
    assert(data.people.size() == 2);
    assert(data.people[0].portraitPath == "portrait.png");
    assert(CreditText(data) == "Will Smith · Schauspiel · Del Spooner\nWill Smith · Produktion");
    CreditNavigation nav;
    nav.Open();
    for (int i = 0; i < 20; ++i) nav.Move(1, 12);
    assert(nav.selected == 11 && nav.first == 6);
    nav.Reconcile(2);assert(nav.selected==1&&nav.first==0);
    nav.Reconcile(0);assert(!nav.active&&nav.selected==0);
    nav.Open();nav.Move(11,12);
    nav.Move(-10, 12);
    assert(nav.selected == 1 && nav.first == 1);
    nav.Close();
    assert(!nav.active && nav.selected == 0 && nav.first == 0);
    nav.Open();
    nav.Move(1, 0);
    assert(nav.selected == 0 && nav.first == 0);
    data.release="2004-07-15"; data.runtime=115; data.genres={"Action","Science-Fiction"};
    assert(HeroFacts(data)=="2004  ·  115 Min.  ·  Action  ·  Science-Fiction");
    assert(RecordingDetailText({}, "Beschreibung")=="Beschreibung");
    assert(RecordingDetailText({}, "")=="Keine Beschreibung vorhanden.");
    assert(NextDetailArtworkIndex(0,0,1)==0);
    assert(NextDetailArtworkIndex(0,1,-1)==0);
    assert(NextDetailArtworkIndex(0,3,-1)==2);
    assert(NextDetailArtworkIndex(2,3,1)==0);
    assert(NextDetailArtworkIndex(1,3,1)==2);
    assert(EpgDetailText({},"Sendungstext")=="Sendungstext");
    DetailMetadata programme;programme.overview="Filminhalt";programme.release="2004-01-01";
    assert(EpgDetailText(programme,"Sendungstext")=="2004\n\nFilminhalt\n\nEPG: Sendungstext");
    assert(EpgDetailText(programme,"Filminhalt")=="2004\n\nFilminhalt");
    data.collectionName="Filmreihe";data.productionCountries={"Deutschland","Frankreich"};
    data.networks={"Arte"};data.voteCount=42;data.recordingDurationSeconds=3661;data.sizeMb=2048;
    const auto rich=RecordingDetailText(data,"Inhalt");
    assert(rich.find("Inhalt\n\nWEITERE INFORMATIONEN")==0);
    assert(rich.find("Filmreihe: Filmreihe")!=std::string::npos);
    assert(rich.find("Produktionsländer: Deutschland, Frankreich")!=std::string::npos);
    assert(rich.find("Sendernetzwerke: Arte")!=std::string::npos);
    assert(rich.find("Anzahl Bewertungen: 42")!=std::string::npos);
    assert(rich.find("Aufnahmedauer: 1 Std. 1 Min. 1 Sek.")!=std::string::npos);
    assert(rich.find("Aufnahmegröße: 2048 MB")!=std::string::npos);
    SearchNavigation search;
    search.Open("Will Smith");
    assert(search.person && search.page == SearchPage::Results);
    search.NextPage();
    assert(search.offset == 20 && search.selected == 0);
    search.CycleTab();
    assert(search.tab == SearchTab::Epg && search.offset == 0);
    search.CycleTab();
    assert(search.tab == SearchTab::Recordings);
    assert(search.query=="Will Smith");
    search.OpenEvent();search.timerConfirm=true;
    assert(search.SelectPersonTab(SearchTab::Epg));
    assert(search.page==SearchPage::Results&&!search.timerConfirm&&search.offset==0&&search.query=="Will Smith");
    assert(!search.SelectPersonTab(SearchTab::Epg)&&!search.SelectPersonTab(SearchTab::People));
    assert(search.SelectPersonTab(SearchTab::Recordings));
    search.Open();
    search.key = 26;
    search.Type();
    assert(search.query == "ä");
    search.Erase();
    assert(search.query.empty());
    search.Move(9, 12);
    assert(search.First() == 6);
    search.OpenEvent();
    search.ScrollDetailText(30,40);
    assert(search.DetailTextFirst(40)==27&&search.selected==9);
    search.ScrollDetailText(-1,40);
    assert(search.DetailTextFirst(40)==26);
    assert(search.DetailTextFirst(4)==0);
    search.OpenPublicRecording();
    assert(search.DetailTextFirst(40)==0&&search.selected==9);
    search.ScrollDetailText(1,40);
    assert(search.DetailTextFirst(40)==1);
    search.ScrollDetailText(100,40,6);
    assert(search.DetailTextFirst(40,6)==34);
    search.ScrollDetailText(-1,40,6);
    assert(search.DetailTextFirst(40,6)==33);
    search.OpenEvent();
    assert(search.DetailTextFirst(40)==0&&search.BeginTimer());
    assert(search.FinishTimer());
}
