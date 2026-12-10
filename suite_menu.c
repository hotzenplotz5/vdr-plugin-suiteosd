/*
 * VDR Suite OSD – native VDR menu renderer (OSD.2.1).
 *
 * Only cSkinDisplayMenu drawing is replaced. VDR, epgsearch and other
 * plugins keep their own menu items, input handling, sorting and actions.
 * Optional TVScraper data is copied under VDR's caller-held list locks;
 * images are decoded only after those calls, in Flush().
 */
#include "artwork_decode.h"
#include "home_perf.h"
#include "scraper_detail.h"
#include "recording_detail_view.h"
#include "canonical_recording_skin.h"
#include "web_palette.h"
#include "pairing_dialog.h"
#include "timer_menu_view.h"
#include "vendor/epgsearch/conflict-info.h"
#include "vendor/tvscraper/services.h"

#include <vdr/channels.h>
#include <vdr/epg.h>
#include <vdr/font.h>
#include <vdr/osd.h>
#include <vdr/plugin.h>
#include <vdr/recording.h>
#include <vdr/skins.h>
#include <vdr/timers.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace suiteosd {
namespace {
constexpr tColor kBase = suiteosd::webBackground;
constexpr tColor kSurface = suiteosd::webSurface;
constexpr tColor kCard = suiteosd::webCard;
constexpr tColor kFocusBg = suiteosd::webSelection;
constexpr tColor kCyan = suiteosd::webFocus;
constexpr tColor kWhite = suiteosd::webText;
constexpr tColor kMuted = suiteosd::webMuted;
constexpr tColor kLine = suiteosd::webLine;
constexpr tColor kRed = 0xFFF6656B;
constexpr tColor kGreen = 0xFF67DEA1;
constexpr tColor kYellow = 0xFFF7CE68;
constexpr tColor kBlue = 0xFF60BDFF;

std::string timeText(time_t time)
{
    char buf[64] = {};
    tm value = {};
    if (localtime_r(&time, &value))
        std::strftime(buf, sizeof(buf), "%d.%m. %H:%M", &value);
    return buf;
}

std::string shortTime(time_t time)
{
    char buf[16] = {};
    tm value = {};
    if (localtime_r(&time, &value))
        std::strftime(buf, sizeof(buf), "%H:%M", &value);
    return buf;
}

std::string genresText(const std::vector<std::string> &genres)
{
    std::string result;
    for (const auto &genre : genres) {
        if (!result.empty()) result += " · ";
        result += genre;
    }
    return result;
}

struct Preview {
    std::string title;
    std::string subtitle;
    std::string description;
    std::string meta;
    std::string picture;
    std::string recorded;
    bool hasDetail = false;
    DetailMetadata detail;
    SkinRecordingIdentity recording;

    void ReadScraper(cScraperVideo *video, bool fullDetail = false)
    {
        if (!video) return;
        if (fullDetail) {
            detail = ReadScraperDetail(video);
            if (!detail.title.empty()) title = detail.title;
            if (!detail.episode.empty()) subtitle = detail.episode;
            if (!detail.overview.empty()) description = detail.overview;
            for (const auto &genre : detail.genres) meta += "  ·  " + genre;
            if (!detail.release.empty()) meta += "  ·  " + detail.release;
            if (detail.runtime > 0) meta += "  ·  " + std::to_string(detail.runtime) + " Min";
            if (detail.season > 0) meta += "  ·  S" + std::to_string(detail.season);
            if (detail.episodeNumber > 0) meta += " E" + std::to_string(detail.episodeNumber);
            if (detail.rating > 0) {
                char buffer[28];
                std::snprintf(buffer, sizeof(buffer), "  ·  %.1f/10", detail.rating);
                meta += buffer;
            }
            picture = detail.fanartPath.empty() ? detail.posterPath : detail.fanartPath;
            return;
        }
        std::string movieTitle, episodeTitle, release, overview;
        std::vector<std::string> genres;
        int runtime = 0;
        float rating = 0.0f;
        video->getOverview(&movieTitle, &episodeTitle, &release,
                           &runtime, nullptr, nullptr, nullptr);
        video->getMovieOrTv(nullptr, nullptr, nullptr, &overview, &genres,
                            nullptr, nullptr, nullptr, nullptr, nullptr,
                            &rating, nullptr, nullptr, nullptr, nullptr,
                            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        if (video->getVideoType() == tSeries) {
            std::string episodeDescription;
            int episodeDuration = 0;
            if (video->getEpisode(nullptr, &episodeDescription, nullptr, nullptr,
                                  &episodeDuration, nullptr, nullptr, nullptr)) {
                if (!episodeDescription.empty()) overview = episodeDescription;
                if (episodeDuration > 0) runtime = episodeDuration;
            }
            const int season = video->getSeasonNumber();
            const int episode = video->getEpisodeNumber();
            if (season > 0) {
                meta += "  ·  S" + std::to_string(season);
                if (episode > 0) meta += " E" + std::to_string(episode);
            }
        }
        if (subtitle.empty() && !episodeTitle.empty()) subtitle = episodeTitle;
        if (description.empty() && !overview.empty()) description = overview;
        const std::string genreLine = genresText(genres);
        if (!genreLine.empty()) meta += "  ·  " + genreLine;
        if (!release.empty()) meta += "  ·  " + release;
        if (runtime > 0) meta += "  ·  " + std::to_string(runtime) + " Min";
        if (rating > 0.0f) {
            char buf[32] = {};
            std::snprintf(buf, sizeof(buf), "  ·  %.1f/10", rating);
            meta += buf;
        }
        picture = video->getImage(
            cImageLevels(eImageLevel::episodeMovie,
                         eImageLevel::seasonMovie,
                         eImageLevel::tvShowCollection),
            cOrientations(eOrientation::landscape,
                          eOrientation::banner, eOrientation::portrait),
            true).path;
    }
};

struct Row {
    std::string text;
    bool selectable = false;
    bool current = false;
};

enum class Body { Items, Event, Recording, Text };

class SuiteMenu final : public cSkinDisplayMenu {
    cOsd *osd = nullptr;
    cFont *heading = nullptr;
    cFont *bodyFont = nullptr;
    cFont *small = nullptr;
    cFont *fixedFont = nullptr;
    int width = 1600;
    int height = 900;
    int maxRows = 10;
    std::vector<Row> rows;
    std::string title;
    std::array<std::string, 4> buttons;
    std::string message;
    eMessageType messageType = mtStatus;
    eMenuCategory category = mcUnknown;
    std::array<int,5> nativeTabs{};
    eMenuSortMode sorting = msmUnknown;
    int totalItems = 0, firstItem = 0, currentIndex = -1;
    Body mode = Body::Items;
    Preview preview;
    // The canonical VDR menu item text is generated by the original
    // cOsdItem if SetItemEvent/Timer/Recording/Channel returns false.
    // Carry only its selected item's optional details to SetItem().
    Preview pendingPreview;
    int pendingPreviewIndex = -1;
    std::string rawText;
    bool fixedText = false;
    int firstTextLine = 0;
    SkinLocalArtworkReader pictureReader;
    SkinRecordingReader recordingReader;
    std::map<std::string,Artwork> heroPortraits;

    int X(int v) const { return v * width / 1600; }
    int Y(int v) const { return v * height / 900; }

    void rect(int x, int y, int w, int h, tColor color)
    {
        if (osd && w > 0 && h > 0)
            osd->DrawRectangle(X(x), Y(y), X(x + w) - 1, Y(y + h) - 1, color);
    }

    void text(int x, int y, const std::string &value, const cFont *font,
              tColor color = kWhite, int maxWidth = 0)
    {
        if (osd && font && !value.empty())
            osd->DrawText(X(x), Y(y), value.c_str(), color, clrTransparent,
                          font, maxWidth > 0 ? X(maxWidth) : 0);
    }

    std::vector<std::string> wrap(const std::string &value, int maxPixels,
                                  const cFont *font) const
    {
        std::vector<std::string> result;
        if (!font || value.empty()) return result;
        std::istringstream input(value);
        std::string paragraph;
        while (std::getline(input, paragraph)) {
            if (paragraph.empty()) {
                result.emplace_back();
                continue;
            }
            std::istringstream words(paragraph);
            std::string line, word;
            while (words >> word) {
                std::string candidate = line.empty() ? word : line + " " + word;
                if (!line.empty() && font->Width(candidate.c_str()) > maxPixels) {
                    result.push_back(line);
                    line = std::move(word);
                } else line = std::move(candidate);
            }
            if (!line.empty()) result.push_back(line);
        }
        return result;
    }

    std::vector<std::string> contentLines() const
    {
        if (mode == Body::Recording)
            return HeroLines(RecordingDetailText(preview.detail,rawText),bodyFont,X(kHeroTextWidth));
        if (!fixedText) {
            return wrap(rawText, X(preview.picture.empty() ? 1406 : 921), bodyFont);
        }
        // Fixed-font views (e.g. technical plugin output) must preserve
        // indentation and whitespace rather than word-wrapping it.
        std::vector<std::string> lines;
        std::istringstream stream(rawText);
        std::string line;
        while (std::getline(stream, line)) lines.push_back(line);
        return lines;
    }

    void drawParagraph(const std::string &value, int x, int y, int w,
                       int bottom, const cFont *font, tColor fg,
                       int lineHeight, int offset = 0)
    {
        const auto lines = wrap(value, X(w), font);
        for (int i = std::max(0, offset); i < int(lines.size()) && y < bottom;
             ++i, y += lineHeight)
            text(x, y, lines[i], font, fg, w);
    }

    bool hasPreviewPicture() const {
        return preview.recording.fileName.empty()?!preview.picture.empty():recordingReader.value().fanart.valid();
    }
    void drawPicture(int x, int y, int w, int h)
    {
        if (!osd) return;
        if(!preview.recording.fileName.empty()){
            const auto &art=recordingReader.value().fanart;
            if(!art.valid())return;
            cImage image(cSize(art.width,art.height),art.argb.data());
            osd->DrawImage(cPoint(X(x)+(X(w)-art.width)/2,Y(y)+(Y(h)-art.height)/2),image);
            return;
        }
        const auto &cachedPicture=pictureReader.read(preview.picture,X(w),Y(h),true);
        if (!cachedPicture.valid()) return;
        cImage image(cSize(cachedPicture.width, cachedPicture.height),
                     cachedPicture.argb.data());
        osd->DrawImage(cPoint(X(x) + (X(w) - cachedPicture.width) / 2,
                              Y(y) + (Y(h) - cachedPicture.height) / 2), image);
    }

    bool tvTimerMenu() const { return category==mcTimer||category==mcTimerEdit; }

    void drawChrome()
    {
        const bool tv=tvTimerMenu();
        rect(0,0,1600,900,tv?suiteosd::tvBackground:kBase);
        if(tv){
            for(int y=0;y<80;y+=7){
                const unsigned b=0x82u-unsigned(y)*0x42u/80u;
                const unsigned g=0x3Eu-unsigned(y)*0x25u/80u;
                rect(0,y,1600,std::min(7,80-y),0xFF030000u|(g<<8)|b);
            }
        }else rect(0,0,1600,80,kSurface);
        rect(25, 18, 5, 44, kCyan);
        text(47, 24, "VDR Suite", bodyFont, kWhite, 268);
        text(356, 24, title, bodyFont, kWhite, 960);
        text(1390, 26, shortTime(time(nullptr)), bodyFont, kMuted, 175);
        rect(24, 81, 1551, 2, kLine);

        rect(18,828,1564,62,tv?suiteosd::tvSurface:kSurface);
        constexpr tColor colors[] = {kRed,kGreen,kYellow,kBlue};
        constexpr tColor tvColors[]={suiteosd::tvRed,suiteosd::tvGreen,suiteosd::tvYellow,suiteosd::tvBlue};
        constexpr int x[] = {45, 427, 811, 1195};
        for (int i = 0; i < 4; ++i) {
            if (buttons[i].empty()) continue;
            if(tv&&osd)osd->DrawEllipse(X(x[i]),Y(844),X(x[i]+22)-1,Y(866)-1,tvColors[i]);
            else rect(x[i],848,13,13,colors[i]);
            text(x[i]+(tv?34:24),838,buttons[i],small,kWhite,326);
        }
    }

    void drawMessage()
    {
        // Draw status after menu panels; previously those panels painted over it.
        if(message.empty())return;
        const tColor color=messageType==mtError?kRed:messageType==mtWarning?kYellow:kCyan;
        rect(18,780,1564,42,kSurface);
        rect(18,780,5,42,color);
        text(42,787,message,bodyFont,color,1510);
    }

    void drawTabbedRow(const std::string &value, int x, int y, int w,
                       tColor color)
    {
        size_t start = 0;
        int column = 0;
        const int nominal = X(w);
        while (start <= value.size() && column < 6) {
            const size_t pos = value.find('\t', start);
            const std::string field = value.substr(start, pos == std::string::npos ?
                                                     std::string::npos : pos - start);
            int offset = 0;
            if (column > 0) {
                // Tab() contains VDR's cumulative pixel position, including
                // negative absolute-pixel tab stops and repeated offsets.
                offset = Tab(column);
                if (offset <= 0) offset = column * nominal / 3;
                offset = std::min(offset, nominal - X(48));
            }
            text(x + offset * 1600 / width, y, field, bodyFont, color,
                 std::max(24, w - offset * 1600 / width));
            if (pos == std::string::npos) break;
            start = pos + 1;
            ++column;
        }
    }

    void drawPairingDialog()
    {
        rect(248,120,1104,684,kSurface);
        rect(278,145,1044,2,kLine);
        text(296,164,"GERÄT VERBINDEN",small,kCyan,980);
        const auto &code=rows[PairCode].text;
        const std::string prefix=kPairingCodePrefix;
        const bool hasCode=code.compare(0,prefix.size(),prefix)==0;
        text(296,212,hasCode?"Kopplungscode":"Gerätestatus",bodyFont,kMuted,980);
        rect(296,254,1008,106,kCard);
        const auto value=hasCode?code.substr(prefix.size()):code;
        const cFont *codeFont=hasCode?heading:bodyFont;
        const int codeWidth=codeFont?codeFont->Width(value.c_str())*1600/std::max(1,width):0;
        text(std::max(312,800-codeWidth/2),hasCode?273:290,value,codeFont,kWhite,976);
        drawParagraph(rows[PairStatus].text,296,382,1008,456,bodyFont,kCyan,34);
        drawParagraph(rows[PairHelp1].text,296,468,1008,512,small,kWhite,27);
        drawParagraph(rows[PairHelp2].text,296,512,1008,574,small,kMuted,27);
        for(int i=PairCheck;i<=PairBack;++i){
            const int y=586+(i-PairCheck)*57;
            const auto &row=rows[i];
            rect(296,y,1008,49,row.current?kCyan:kCard);
            if(row.current)rect(299,y+3,1002,43,kFocusBg);
            text(318,y+9,row.text,bodyFont,kWhite,963);
        }
    }
    void drawTimerColumns(const TimerMenuCells &cells,int y,bool selectable)
    {
        for(size_t i=0;i<cells.size();++i){
            const int x=73+timerMenuColumns[i],w=timerMenuColumns[i+1]-timerMenuColumns[i]-8;
            tColor color=selectable?kWhite:kMuted;
            if(i==0&&selectable)
                color=cells[i]=="REC"?kRed:cells[i]=="Aktiv"?kGreen:cells[i]=="Wartet"?kYellow:kMuted;
            text(x,y,cells[i],small,color,w);
        }
    }

    void drawTimerConflictSummary(int x,int y,int w)
    {
        text(x,y,"TIMERKONFLIKTE",small,kCyan,w);
        Epgsearch_lastconflictinfo_v1_0 info{};
        cPlugin *owner=cPluginManager::GetPlugin("epgsearch");
        // This service returns epgsearch's last cached check, not a new
        // conflict calculation. No periodic query and no mutation.
        if(!owner||!owner->Service("Epgsearch-lastconflictinfo-v1.0",&info)){
            text(x,y+31,"Konfliktprüfung nicht verfügbar",small,kMuted,w);
            return;
        }
        if(info.totalConflicts>0){
            text(x,y+31,std::to_string(info.relevantConflicts)+" relevant · "+
                std::to_string(info.totalConflicts)+" gesamt",small,kYellow,w);
            if(info.nextConflict>0)
                text(x,y+59,"Nächster: "+timeText(info.nextConflict),small,kYellow,w);
        }else text(x,y+31,"Keine Konflikte gemeldet",small,kMuted,w);
        text(x,y+87,"Letzter epgsearch-Stand",small,kMuted,w);
    }

    NativeConflictKind conflictKind() const {
        return category==mcTimerEdit?NativeConflictMenu(nativeTabs):NativeConflictKind::None;
    }
    void drawConflictColumns(NativeConflictKind kind,const TimerMenuCells &cells,int y){
        const bool list=kind==NativeConflictKind::List;
        const int count=list?5:6;
        for(int i=0;i<count;++i){
            const int a=list?conflictListColumns[i]:conflictDetailColumns[i];
            const int b=list?conflictListColumns[i+1]:conflictDetailColumns[i+1];
            const auto color=list&&i==3?suiteosd::tvYellow:!list&&i==4?suiteosd::tvMeta:kWhite;
            text(73+a,y,cells[i],small,color,b-a-8);
        }
    }
    void drawConflictPreview(NativeConflictKind kind){
        text(1100,126,"TIMERKONFLIKTE",small,suiteosd::tvMeta,443);
        rect(1100,165,443,2,suiteosd::tvFocus);
        TimerMenuCells cells;
        if(currentIndex<0||currentIndex>=int(rows.size())||
            !NativeConflictCells(kind,rows[currentIndex].text,cells)){
            drawParagraph(title,1100,185,443,330,bodyFont,kWhite,37);
            text(1100,380,"Details über das native Menü",small,suiteosd::tvMeta,443);
            return;
        }
        const bool list=kind==NativeConflictKind::List;
        drawParagraph(cells[list?4:5],1100,192,443,325,bodyFont,kWhite,37);
        if(list){
            text(1100,337,"Kanal "+cells[0]+" · "+cells[1],bodyFont,suiteosd::tvMeta,443);
            text(1100,385,"Priorität: "+cells[2],bodyFont,kWhite,443);
            rect(1100,439,443,92,suiteosd::tvCard);
            std::string share=cells[3];
            const auto percent=share.find('%');
            if(percent!=std::string::npos&&percent>0&&share[percent-1]!=' ')share.insert(percent," ");
            text(1112,454,"Aufnahmeanteil: "+share,bodyFont,suiteosd::tvYellow,420);
            text(1112,492,"Wert der epgsearch-Konfliktprüfung",small,kWhite,420);
        }else{
            text(1100,337,"Kanal "+cells[1],bodyFont,suiteosd::tvMeta,443);
            text(1100,385,cells[2],bodyFont,kWhite,443);
            text(1100,433,"Priorität: "+cells[3],bodyFont,kWhite,443);
            text(1100,481,"Gerät / Status: "+cells[4],bodyFont,suiteosd::tvYellow,443);
            text(1100,529,cells[0]==">"?"Aktiv":"Nicht aktiv",bodyFont,kWhite,443);
        }
        text(1100,735,"Konfliktberechnung: epgsearch",small,suiteosd::tvMeta,443);
    }

    void drawItems()
    {
        const bool tv=tvTimerMenu();
        rect(25,106,1035,697,tv?suiteosd::tvSurface:kSurface);
        rect(1077,106,501,697,tv?suiteosd::tvSurface:kSurface);
        text(48, 126, title.empty() ? "MENÜ" : title, bodyFont, kCyan, 955);
        if (sorting != msmUnknown)
            text(792, 135, sortLabel(), small, kMuted, 239);
        rect(49, 177, 985, 2, kLine);

        const bool timerList=category==mcTimer;
        const auto conflict=conflictKind();
        const bool conflictMenu=conflict!=NativeConflictKind::None;
        const int rowTop=timerList||conflictMenu?222:190,rowHeight=timerList||conflictMenu?52:55;
        if(timerList)
            for(size_t i=0;i<timerMenuHeadings.size();++i)
                text(73+timerMenuColumns[i],185,timerMenuHeadings[i],small,kMuted,
                     timerMenuColumns[i+1]-timerMenuColumns[i]-8);
        if(conflictMenu){
            const bool list=conflict==NativeConflictKind::List;
            for(int i=0;i<(list?5:6);++i){
                const int a=list?conflictListColumns[i]:conflictDetailColumns[i];
                const int b=list?conflictListColumns[i+1]:conflictDetailColumns[i+1];
                text(73+a,185,list?conflictListHeadings[i]:conflictDetailHeadings[i],small,suiteosd::tvMeta,b-a-8);
            }
        }
        for (int i = 0; i < maxRows; ++i) {
            const Row &row = rows[i];
            if (row.text.empty()) continue;
            const int y = rowTop + i * rowHeight;
            if(row.current){
                rect(45,y,989,rowHeight-6,tv?suiteosd::tvFocus:kCyan);
                rect(49,y+4,981,rowHeight-14,tv?suiteosd::tvSelection:kFocusBg);
            }else if(tv){
                rect(45,y,989,rowHeight-6,suiteosd::tvCard);
            }else rect(49,y+rowHeight-4,979,1,kLine);
            TimerMenuCells cells;
            if(timerList&&NativeTimerMenuCells(row.text,cells))
                drawTimerColumns(cells,y+10,row.selectable);
            else if(conflictMenu&&row.selectable&&NativeConflictCells(conflict,row.text,cells))
                drawConflictColumns(conflict,cells,y+10);
            else if(conflictMenu&&!row.selectable){
                rect(49,y+4,4,rowHeight-14,suiteosd::tvYellow);
                auto value=row.text;std::replace(value.begin(),value.end(),'\t',' ');
                text(73,y+10,value,bodyFont,suiteosd::tvMeta,935);
            }else drawTabbedRow(row.text,73,y+10,935,!row.selectable?kMuted:kWhite);
        }
        const int shown = std::min(maxRows, std::max(0, totalItems - firstItem));
        if (totalItems > maxRows) {
            text(52, 768, std::to_string(firstItem + 1) + "–" +
                 std::to_string(firstItem + shown) + " / " +
                 std::to_string(totalItems), small, kMuted, 365);
        }
        if(conflictMenu)drawConflictPreview(conflict);
        else drawPreview(1100,126,443,timerList?485:645);
        if(timerList)drawTimerConflictSummary(1100,650,443);
    }

    const char *selectionLabel() const
    {
        switch (category) {
        case mcSchedule:
        case mcScheduleNow:
        case mcScheduleNext:
        case mcEvent:         return "PROGRAMM";
        case mcTimer:
        case mcTimerEdit:     return "TIMER";
        case mcRecording:
        case mcRecordingInfo:
        case mcRecordingEdit:return "AUFNAHME";
        case mcChannel:
        case mcChannelEdit:   return "SENDER";
        case mcSetup:
        case mcPluginSetup:  return "EINSTELLUNGEN";
        default:             return "AUSWAHL";
        }
    }

    const char *sortLabel() const
    {
        switch (sorting) {
        case msmNumber: return "SORTIERT: NUMMER";
        case msmName: return "SORTIERT: NAME";
        case msmTime: return "SORTIERT: ZEIT";
        case msmProvider: return "SORTIERT: ANBIETER";
        default: return "";
        }
    }

    void drawPreview(int x, int y, int w, int h)
    {
        text(x, y, mode == Body::Event ? "PROGRAMMINFORMATION" :
             mode == Body::Recording ? "AUFNAHMEDETAILS" :
             selectionLabel(), small, kCyan, w);
        rect(x, y + 39, w, 2, kLine);
        if (!preview.title.empty())
            drawParagraph(preview.title, x, y + 55, w, y + 147,
                          bodyFont, kWhite, 37);
        if (!preview.subtitle.empty())
            text(x, y + 139, preview.subtitle, small, kMuted, w);
        if (!preview.meta.empty())
            drawParagraph(preview.meta, x, y + 179, w, y + 275,
                          small, kCyan, 27);
        if (hasPreviewPicture()) {
            rect(x, y + 284, w, 198, kCard);
            drawPicture(x + 8, y + 291, w - 16, 183);
        }
        const int descY = !hasPreviewPicture() ? y + 299 : y + 498;
        if (!preview.description.empty())
            drawParagraph(preview.description, x, descY, w, y + h - 11,
                          small, kWhite, 26);
        else if (!preview.hasDetail)
            text(x, y + 314, "Mit OK auswählen", small, kMuted, w);
    }

    void drawDetails()
    {
        if (mode == Body::Recording) {
            auto detail=preview.detail;
            if(detail.title.empty()) detail.title=preview.title;
            if(detail.episode.empty()) detail.episode=preview.subtitle;
            const auto &art=recordingReader.value();
            DrawRecordingHero(osd,width,height,heading,bodyFont,small,detail,
                preview.title,preview.recorded,rawText,art.fanart,art.poster,
                firstTextLine,nullptr,heroPortraits);
            // The native VDR menu owns keys. Do not advertise inactive actions.
            text(48,568,"Pfeile: Text scrollen · Interaktive Personensuche im Suite-Aufnahmenbrowser",
                 small,kMuted,1480);
            return;
        }
        rect(29, 103, 1538, 701, kSurface);
        text(64, 121, mode == Body::Event ? "PROGRAMMINFORMATIONEN" :
             mode == Body::Recording ? "AUFNAHMEDETAILS" : title,
             small, kCyan, 1400);
        if (!preview.title.empty())
            text(65, 170, preview.title, heading, kWhite, 1390);
        if (!preview.subtitle.empty())
            text(67, 235, preview.subtitle, bodyFont, kMuted, 1050);
        if (!preview.meta.empty())
            text(67, 293, preview.meta, small, kCyan, 1385);
        const bool hasPicture = !preview.picture.empty();
        const int descWidth = hasPicture ? 921 : 1406;
        if (hasPicture) {
            rect(1028, 356, 493, 317, kCard);
            drawPicture(1041, 369, 468, 290);
        }
        const auto lines = contentLines();
        int y = 365;
        for (int i = firstTextLine; i < int(lines.size()) && y < 720; ++i, y += 37)
            text(67, y, lines[i], fixedText ? fixedFont : bodyFont, kWhite, descWidth);
        if (firstTextLine > 0 || int(lines.size()) > 10 + firstTextLine)
            text(69, 758, "Pfeile: Text scrollen", small, kCyan, 700);
    }

public:
    SuiteMenu()
    {
        suiteosd::SlowScope slow("MENU","native_menu_open",50000);
        width = std::max(400, cOsd::OsdWidth());
        height = std::max(300, cOsd::OsdHeight());
        // Keep rows inside the menu panel on small video modes.
        maxRows = 10;
        rows.resize(maxRows);
        osd = cOsdProvider::NewOsd(cOsd::OsdLeft(), cOsd::OsdTop());
        if (!osd) return;
        const tArea area = {0, 0, width - 1, height - 1, 32};
        if (osd->SetAreas(&area, 1) != oeOk) {
            delete osd;
            osd = nullptr;
            return;
        }
        heading = cFont::CreateFont("Sans:Bold", std::max(20, Y(44)));
        bodyFont = cFont::CreateFont("Sans", std::max(15, Y(29)));
        small = cFont::CreateFont("Sans", std::max(12, Y(22)));
        fixedFont = cFont::CreateFont("Monospace", std::max(12, Y(22)));
    }

    ~SuiteMenu() override
    {
        suiteosd::SlowScope slow("MENU","native_menu_close",50000);
        delete osd;
        delete heading;
        delete bodyFont;
        delete small;
        delete fixedFont;
    }

    bool valid() const { return osd != nullptr && bodyFont != nullptr; }
    int MaxItems() override { return maxRows; }
    int GetTextAreaWidth() const override { return X(1400); }
    const cFont *GetTextAreaFont(bool FixedFont) const override
    { return FixedFont ? fixedFont : bodyFont; }

    void SetMenuCategory(eMenuCategory value) override
    {
        cSkinDisplayMenu::SetMenuCategory(value);
        category = value;
    }
    void SetMenuSortMode(eMenuSortMode value) override { sorting = value; }
    void SetTabs(int a, int b = 0, int c = 0, int d = 0, int e = 0) override
    {
        cSkinDisplayMenu::SetTabs(a, b, c, d, e);
        nativeTabs={{a,b,c,d,e}};
        SetEditableWidth(std::max(X(160), X(930) - Tab(1)));
    }
    void Clear() override
    {
        rows.assign(maxRows, Row{});
        preview = Preview{};
        pendingPreview = Preview{};
        pendingPreviewIndex = -1;
        currentIndex = -1;
        mode = Body::Items;
        firstTextLine = 0;
        rawText.clear();
        fixedText = false;
        totalItems = firstItem = 0;
    }
    void SetTitle(const char *value) override { title = value ? value : ""; }
    void SetButtons(const char *red, const char *green = nullptr,
                    const char *yellow = nullptr, const char *blue = nullptr) override
    {
        buttons = {{red ? red : "", green ? green : "",
                    yellow ? yellow : "", blue ? blue : ""}};
    }
    void SetMessage(eMessageType type, const char *value) override
    {
        messageType = type;
        message = value ? value : "";
    }
    void SetScrollbar(int total, int offset) override
    {
        totalItems = total;
        firstItem = offset;
    }
    void SetItem(const char *value, int index, bool current, bool selectable) override
    {
        if (index < 0 || index >= maxRows) return;
        mode = Body::Items;
        rows[index] = Row{value ? value : "", selectable, current};
        if (current) {
            if (currentIndex != index || preview.title != rows[index].text) {
                preview = Preview{};
                preview.title = rows[index].text;
                std::replace(preview.title.begin(), preview.title.end(), '\t', ' ');
            }
            if (pendingPreviewIndex == index) {
                preview = std::move(pendingPreview);
                pendingPreviewIndex = -1;
            }
            currentIndex = index;
        } else if (currentIndex == index) {
            currentIndex = -1;
            preview = Preview{};
        }
    }
    bool SetItemEvent(const cEvent *event, int index, bool current, bool,
                      const cChannel *channel, bool,
                      eTimerMatch, bool timerActive) override
    {
        if (event && current) {
            Preview info;
            info.title = event->Title() ? event->Title() : "";
            info.subtitle = event->ShortText() ? event->ShortText() : "";
            info.description = event->Description() ? event->Description() : "";
            info.meta = timeText(event->StartTime()) + "–" + shortTime(event->EndTime());
            if (channel && channel->Name())
                info.meta += "  ·  " + std::string(channel->Name());
            if (timerActive) info.meta += "  ·  Timer aktiv";
            info.hasDetail = true;
            cPlugin *scraper = cPluginManager::GetPlugin("tvscraper");
            if (scraper) {
                cGetScraperVideo request(event, nullptr);
                if (suiteosd::measureScraperService([&]{return scraper->Service("GetScraperVideo",&request);}) && request.m_scraperVideo)
                    info.ReadScraper(request.m_scraperVideo.get());
            }
            pendingPreview = std::move(info);
            pendingPreviewIndex = index;
        }
        // Let cMenuScheduleItem / cMenuWhatsOnItem draw the canonical
        // VDR row, including timer-match flags and all native formatting.
        return false;
    }

    bool SetItemRecording(const cRecording *recording, int index, bool current,
                          bool, int, int total, int) override
    {
        if (recording && current && total <= 0) {
            Preview info;
            const cRecordingInfo *details = recording->Info();
            info.title = details && details->Title() ? details->Title() :
                         (recording->Name() ? recording->Name() : "");
            info.subtitle = details && details->ShortText() ? details->ShortText() : "";
            info.description = details && details->Description() ? details->Description() : "";
            info.meta = timeText(recording->Start());
            info.recorded=info.meta;info.recording=CopySkinRecording(recording);
            info.hasDetail = true;
            pendingPreview = std::move(info);
            pendingPreviewIndex = index;
        }
        // VDR keeps its folder grouping, recording/new markers, indentation,
        // dates and any other metadata it formats into the original row.
        return false;
    }

    bool SetItemTimer(const cTimer *timer, int index, bool current,
                      bool) override
    {
        if (timer && current) {
            Preview info;
            info.title = timer->File() ? timer->File() : "";
            const cChannel *channel = timer->Channel();
            info.subtitle = channel && channel->Name() ? channel->Name() : "";
            char range[32] = {};
            std::snprintf(range, sizeof(range), "%02d:%02d–%02d:%02d",
                          timer->Start() / 100, timer->Start() % 100,
                          timer->Stop() / 100, timer->Stop() % 100);
            const auto day=cTimer::PrintDay(timer->Day(),timer->WeekDays(),false);
            info.meta = std::string(*day?*day:"")+" · "+range;
            if (timer->Remote())
                info.meta += "  ·  " + std::string(timer->Remote());
            if (timer->WeekDays())
                info.meta += "  ·  Wiederholend";
            if (timer->Recording()) info.description = "Aufnahme läuft";
            else info.description = timer->HasFlags(tfActive) ?
                "Timer aktiviert" : "Timer deaktiviert";
            info.description += "\nPriorität: "+std::to_string(timer->Priority())+
                " · Lebensdauer: "+std::to_string(timer->Lifetime());
            info.hasDetail = true;
            pendingPreview = std::move(info);
            pendingPreviewIndex = index;
        }
        // VDR's canonical timer row preserves active/recording flags,
        // repeat days, day/month, channel, remote owner and pattern timers.
        return false;
    }

    bool SetItemChannel(const cChannel *channel, int index, bool current,
                        bool, bool withProvider) override
    {
        if (channel && current) {
            Preview info;
            info.title = channel->Name() ? channel->Name() : "";
            if (withProvider && channel->Provider())
                info.subtitle = channel->Provider();
            info.meta = "Kanal " + std::to_string(channel->Number());
            info.hasDetail = true;
            pendingPreview = std::move(info);
            pendingPreviewIndex = index;
        }
        return false; // Keep VDR's native channel row and provider formatting.
    }

    void SetEvent(const cEvent *event) override
    {
        suiteosd::SlowScope slow("SERVICE","native_menu_event",50000);
        mode = Body::Event;
        preview = Preview{};
        fixedText = false;
        firstTextLine = 0;
        if (!event) { rawText.clear(); return; }
        preview.title = event->Title() ? event->Title() : "";
        preview.subtitle = event->ShortText() ? event->ShortText() : "";
        preview.description = event->Description() ? event->Description() : "";
        preview.meta = timeText(event->StartTime()) + "–" + shortTime(event->EndTime());
        preview.hasDetail = true;
        rawText = preview.description;
        cPlugin *scraper = cPluginManager::GetPlugin("tvscraper");
        if (scraper) {
            cGetScraperVideo request(event, nullptr);
            if (suiteosd::measureScraperService([&]{return scraper->Service("GetScraperVideo",&request);}) && request.m_scraperVideo)
                preview.ReadScraper(request.m_scraperVideo.get(), true);
        }
        rawText = preview.description;
        if (!preview.detail.people.empty()) rawText += "\n\nMITWIRKENDE\n" + CreditText(preview.detail);
    }
    void SetRecording(const cRecording *recording) override
    {
        mode = Body::Recording;
        preview = Preview{};
        fixedText = false;
        firstTextLine = 0;
        if (!recording) { rawText.clear(); return; }
        preview.title = recording->Info() && recording->Info()->Title() ?
            recording->Info()->Title() : (recording->Name() ? recording->Name() : "");
        preview.subtitle = recording->Info() && recording->Info()->ShortText() ?
            recording->Info()->ShortText() : "";
        preview.description = recording->Info() && recording->Info()->Description() ?
            recording->Info()->Description() : "";
        preview.meta = timeText(recording->Start());
        preview.recorded = preview.meta;
        preview.recording=CopySkinRecording(recording);
        preview.hasDetail = true;
        rawText = preview.description;
        if (!preview.detail.people.empty()) rawText += "\n\nMITWIRKENDE\n" + CreditText(preview.detail);
    }
    void SetText(const char *value, bool fixedFont) override
    {
        mode = Body::Text;
        preview = Preview{};
        rawText = value ? value : "";
        fixedText = fixedFont;
        firstTextLine = 0;
    }
    void Scroll(bool up, bool page) override
    {
        if (mode == Body::Items) return;
        const int maxLines = int(contentLines().size());
        const int visible = mode == Body::Recording ? kHeroTextRows : 10;
        firstTextLine = std::clamp(firstTextLine + (up ? -1 : 1) * (page ? visible-1 : 1),
                                   0, std::max(0, maxLines - visible));
    }
    void Flush() override
    {
        suiteosd::SlowScope slow("RENDER","native_menu",50000);
        if (!osd) return;
        const bool full=mode==Body::Recording;
        const auto &canonical=recordingReader.read(preview.recording,full?X(262):0,full?Y(402):0,
            full?X(1050):X(427),full?Y(500):Y(183),!full);
        if(!preview.recording.fileName.empty()){
            preview.detail=canonical.metadata;
            preview.title=canonical.metadata.title;preview.subtitle=canonical.metadata.episode;
            preview.description=canonical.metadata.overview;
            preview.meta=preview.recorded;
            const auto facts=HeroFacts(preview.detail);
            if(!facts.empty())preview.meta+="  ·  "+facts;
            if(full){
                rawText=preview.description;
                if(!preview.detail.people.empty())rawText+="\n\nMITWIRKENDE\n"+CreditText(preview.detail);
            }
        }
        drawChrome();
        if(mode==Body::Items&&title==kPairingDialogTitle&&firstItem==0&&int(rows.size())>=PairRows)
            drawPairingDialog();
        else if (mode == Body::Items) drawItems();
        else drawDetails();
        drawMessage();
        {suiteosd::SlowScope slow("FLUSH","native_menu");osd->Flush();}
    }
};
} // namespace

cSkinDisplayMenu *CreateSuiteMenu()
{
    auto *menu = new SuiteMenu();
    if (menu->valid()) return menu;
    delete menu;
    return nullptr;
}
} // namespace suiteosd
