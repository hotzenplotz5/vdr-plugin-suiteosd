#include "../recording_browser.h"
#include <cassert>
#include <string>

using namespace suiteosd;
static BrowserRecording rec(const std::string &id, const std::string &name,
                            time_t start)
{
    return {id, name, "", start};
}

int main()
{
    RecordingBrowser b;
    b.source = {
        rec("one", "Action~Thriller~Film A", 10),
        rec("two", "Action~Film B", 30),
        rec("three", "Dokumentation~Reportage", 20),
        rec("four", "News", 40)
    };
    b.Refresh();
    assert(b.entries.size() == 3);
    assert(b.entries[0].title == "Action");
    assert(b.entries[0].kind == BrowserEntry::Kind::Folder);
    assert(b.entries[0].count == 2);
    assert(b.entries[1].title == "Dokumentation");
    assert(b.entries[2].fileName == "four");
    b.tabsFocused = false;
    assert(b.Open().empty());
    assert(b.folder == "Action");
    assert(b.entries.size() == 2);
    assert(b.entries[0].title == "Thriller");
    assert(b.entries[1].fileName == "two");
    assert(b.Open().empty());
    assert(b.folder == "Action~Thriller");
    assert(b.entries.size() == 1);
    assert(b.Open() == "one");
    assert(b.Back() && b.folder == "Action");
    assert(b.Back() && b.folder.empty());
    assert(!b.Back());

    b.ChangeView(RecordingBrowser::View::Genres);
    assert(b.entries.empty()); // no fabricated native genre classification
    b.genreFacets = {{BrowserEntry::Kind::Genre,"Action","","action",2},
                     {BrowserEntry::Kind::Genre,"Drama","","drama",1}};
    b.Refresh();
    assert(b.entries.size() == 2);
    assert(b.entries[0].title == "Action" && b.entries[0].count == 2);
    b.Open();
    assert(b.genre == "action" && b.entries.empty());
    b.genreMemberKey = "action";
    b.genreMembers = {{BrowserEntry::Kind::Recording,"Film A","one","",0},
                      {BrowserEntry::Kind::Recording,"Film B","two","",0},
                      {BrowserEntry::Kind::Recording,"Not local","unknown","",0}};
    b.Refresh();
    assert(b.entries.size() == 2);
    assert(b.entries[0].fileName == "two"); // newest first
    assert(b.entries[1].fileName == "one");
    b.ToggleSort();
    assert(b.sort == RecordingBrowser::Sort::Name);
    assert(b.entries[0].fileName == "one");
    assert(b.Back() && b.genre.empty());

    b.ChangeView(RecordingBrowser::View::All);
    assert(b.entries.size() == 4);
    assert(b.sort == RecordingBrowser::Sort::Name); // view change retains sort
    b.ToggleSort();
    assert(b.entries[0].fileName == "four"); // newest
    b.tabsFocused = false;
    b.Move(0, -1);
    assert(b.tabsFocused); // first grid row -> tabs

    b.ChangeView(RecordingBrowser::View::Genres);
    assert(b.entries.size() == 2);
    b.selected = 1;
    b.Open();
    assert(b.genre == "drama" && b.entries.empty());
    assert(b.Back());
    assert(b.entries.size() == 2);

    RecordingBrowser many;
    for (int i = 0; i < 25; ++i)
        many.source.push_back(rec(std::to_string(i), "Item" + std::to_string(i), i));
    many.ChangeView(RecordingBrowser::View::All);
    many.tabsFocused = false;
    for (int i = 0; i < 4; ++i) many.Move(0, 1);
    assert(many.selected == 16);
    assert(many.firstVisible == 12 && many.selected < many.firstVisible + many.kVisibleItems);
    assert(many.kVisibleItems == 8);
    assert(many.Back() == false);
}
