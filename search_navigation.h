#ifndef SUITEOSD_SEARCH_NAVIGATION_H
#define SUITEOSD_SEARCH_NAVIGATION_H
#include <algorithm>
#include <charconv>
#include <ctime>
#include <string>
#include <vector>
namespace suiteosd {
enum class SearchPage { Query, Login, Results, Recording, Event, PublicRecording };
enum class SearchTab { Recordings, Epg, People, Videos };
// The existing Core EPG projection preserves the native channel string,
// decimal event ID and epoch seconds. Never match a title or channel number.
template<class EventId>
bool ParseNativeSearchEventId(const std::string &backend, const std::string &channel,
                              const std::string &value, EventId &id) {
    if(backend!="default"||channel.empty()||value.empty())return false;
    EventId parsed{};
    const auto r=std::from_chars(value.data(),value.data()+value.size(),parsed);
    if(r.ec!=std::errc{}||r.ptr!=value.data()+value.size()||!parsed||
       std::to_string(parsed)!=value)return false;
    id=parsed;
    return true;
}
inline bool MatchNativeSearchEventTime(const std::string &start,const std::string &end,
                                      std::time_t nativeStart,std::time_t nativeEnd) {
    return nativeStart>0&&nativeEnd>nativeStart&&
        start==std::to_string(nativeStart)&&end==std::to_string(nativeEnd);
}
struct SearchNavigation {
    static constexpr int pageSize = 20, visibleRows = 6, columns = 10;
    SearchPage page = SearchPage::Query;
    SearchTab tab = SearchTab::Recordings;
    std::string query;
    bool person = false, uppercase = false, timerConfirm = false;
    static constexpr int detailVisibleLines=13;
    int detailTextOffset=0;
    void OpenEvent() { page=SearchPage::Event; timerConfirm=false; detailTextOffset=0; }
    void OpenPublicRecording() { page=SearchPage::PublicRecording; detailTextOffset=0; }
    int DetailTextFirst(int count,int visible=detailVisibleLines) const {
        return std::clamp(detailTextOffset,0,std::max(0,count-visible));
    }
    void ScrollDetailText(int delta,int count,int visible=detailVisibleLines) {
        detailTextOffset=std::clamp(DetailTextFirst(count,visible)+delta,0,std::max(0,count-visible));
    }
    bool BeginTimer() {
        if(page!=SearchPage::Event||timerConfirm)return false;
        timerConfirm=true;return true;
    }
    bool FinishTimer() {
        if(page!=SearchPage::Event||!timerConfirm)return false;
        timerConfirm=false;return true;
    }
    void BackFromEvent() {
        if(timerConfirm)timerConfirm=false;
        else page=SearchPage::Results;
    }
    int key = 0, offset = 0, selected = 0;
    void Open(const std::string &name = "") {
        *this = SearchNavigation{};
        query = name; person = !name.empty();
        if (person) page = SearchPage::Results;
    }
    static const std::vector<std::string> &Keys() {
        static const std::vector<std::string> keys = {
            "a","b","c","d","e","f","g","h","i","j",
            "k","l","m","n","o","p","q","r","s","t",
            "u","v","w","x","y","z","ä","ö","ü","ß",
            "0","1","2","3","4","5","6","7","8","9",
            " ","-",".","&","'","!",":",",","/","?"
        };
        return keys;
    }
    std::string KeyLabel(int index) const {
        std::string s = Keys()[index];
        if (uppercase) {
            if (s == "ä") return "Ä";
            if (s == "ö") return "Ö";
            if (s == "ü") return "Ü";
            if (s == "ß") return "ẞ";
            if (s.size() == 1 && s[0] >= 'a' && s[0] <= 'z')
                s[0] = char(s[0] - 'a' + 'A');
        }
        return s;
    }
    void MoveKey(int dx, int dy) {
        int col = std::clamp(key % columns + dx, 0, columns - 1);
        int row = std::clamp(key / columns + dy, 0, int(Keys().size()) / columns - 1);
        key = row * columns + col;
    }
    void Type() { query += KeyLabel(key); }
    void Erase() {
        if (query.empty()) return;
        size_t i = query.size() - 1;
        while (i && (static_cast<unsigned char>(query[i]) & 0xC0) == 0x80) --i;
        query.erase(i);
    }
    void Move(int delta, int count) {
        selected = std::clamp(selected + delta, 0, std::max(0, count-1));
    }
    int First() const { return selected / visibleRows * visibleRows; }
    // A named-person search has two domains even when one has no hits.
    // Switching domains must not open the keyboard or lose the query.
    bool SelectPersonTab(SearchTab target) {
        if(!person||(target!=SearchTab::Recordings&&target!=SearchTab::Epg)||tab==target)return false;
        tab=target;page=SearchPage::Results;timerConfirm=false;detailTextOffset=0;
        offset=selected=0;
        return true;
    }
    void CycleTab() {
        if(person){SelectPersonTab(tab==SearchTab::Recordings?SearchTab::Epg:SearchTab::Recordings);return;}
        tab = static_cast<SearchTab>((int(tab) + 1) % 4);
        offset = selected = 0;
    }
    void NextPage() { offset += pageSize; selected = 0; }
    void PreviousPage() { offset = std::max(0, offset-pageSize); selected = 0; }
};
} // namespace suiteosd
#endif
