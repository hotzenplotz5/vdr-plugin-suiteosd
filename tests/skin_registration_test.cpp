#include "../skin_registration.h"
#include "../timer_menu_view.h"
#include <cassert>
#include <memory>
#include <string>
#include <vector>

// Model the VDR cSkin constructor's self-registration and list ownership.
// This test exercises the same registration helper used by the native skin.
struct FakeSkin;
struct FakeList {
    std::vector<std::unique_ptr<FakeSkin>> items;
    FakeSkin *First();
    FakeSkin *Next(FakeSkin *skin);
    void Add(FakeSkin *skin);
};
static FakeList skins;
struct FakeSkin {
    explicit FakeSkin(const char *n) : name(n) { skins.Add(this); }
    virtual ~FakeSkin() = default;
    const char *Name() const { return name.c_str(); }
    std::string name;
};
FakeSkin *FakeList::First() { return items.empty() ? nullptr : items.front().get(); }
FakeSkin *FakeList::Next(FakeSkin *skin) {
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].get() == skin)
            return i + 1 < items.size() ? items[i + 1].get() : nullptr;
    return nullptr;
}
void FakeList::Add(FakeSkin *skin) {
    for (const auto &item : items) assert(item.get() != skin);
    items.emplace_back(skin);
}
struct TestSkin : FakeSkin { TestSkin() : FakeSkin("suiteosd") {} };
int main() {
    suiteosd::TimerMenuCells cells;
    assert(suiteosd::NativeTimerMenuCells(">\t12\tMo 7\t20:15\t21:00\t@vdr: {Serie~TITLE}",cells));
    assert(cells[0]=="Aktiv"&&cells[1]=="12"&&cells[2]=="Mo 7"&&
           cells[3]=="20:15"&&cells[4]=="21:00"&&cells[5]=="@vdr: {Serie~TITLE}");
    for(const auto &pair:std::array<std::pair<std::string,std::string>,3>{{{" ","Aus"},{"!","Wartet"},{"#","REC"}}}){
        assert(suiteosd::NativeTimerMenuCells(pair.first+"\t1\tM-W-F--\t00:00\t00:30\tOrdner~Film",cells));
        assert(cells[0]==pair.second&&cells[5]=="Ordner~Film");
    }
    assert(!suiteosd::NativeTimerMenuCells("Plugin row\tother",cells));
    assert(!suiteosd::NativeTimerMenuCells("?\t1\tMo\t00:00\t00:30\tFilm",cells));
    for(size_t i=1;i<suiteosd::timerMenuColumns.size();++i)
        assert(suiteosd::timerMenuColumns[i]>suiteosd::timerMenuColumns[i-1]);
    new FakeSkin("lcars");
    suiteosd::RegisterSkinOnce<TestSkin>(skins, "suiteosd");
    assert(skins.items.size() == 2);
    auto *registered = skins.Next(skins.First());
    assert(registered && std::string(registered->Name()) == "suiteosd");
    assert(skins.Next(registered) == nullptr);
    suiteosd::RegisterSkinOnce<TestSkin>(skins, "suiteosd");
    assert(skins.items.size() == 2);
    assert(skins.Next(skins.First()) == registered);
}
