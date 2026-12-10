/* Test-only stand-in for the documented epgsearch native menu ABI.
 * VDR owns these real cOsdMenu objects. No search or conflict logic is simulated.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <vdr/osdbase.h>
#include <vdr/plugin.h>
#include <cstring>
#include "../vendor/epgsearch/conflict-info.h"

class FixtureSearchMenu final : public cOsdMenu {
public:
    explicit FixtureSearchMenu(const char *title):cOsdMenu(title) {
        Add(new cOsdItem("Fixture entry"));
        SetHelp("Edit","New","Delete","Actions");
    }
    eOSState ProcessKey(eKeys key) override {
        const auto state=cOsdMenu::ProcessKey(key);
        if(state==osUnknown&&key==kOk&&!HasSubMenu()){
            auto *menu=new cOsdMenu("Fixture native search child");
            menu->Add(new cOsdItem("Owner submenu"));
            return AddSubMenu(menu);
        }
        return state;
    }
};

// Canonical upstream menu_conflictcheck.c tab/row format; values are
// explicit fixture data, not a simulated conflict calculation.
class FixtureConflictMenu final : public cOsdMenu {
public:
    FixtureConflictMenu():cOsdMenu("Fixture native conflicts",4,12,4,5,30) {
        SetMenuCategory(mcTimerEdit);
        auto *header=new cOsdItem("Mo\t07.12. 20:15");header->SetSelectable(false);Add(header);
        auto *entry=new cOsdItem("1\tRTL\t50\t75%\tFixture conflict timer");Add(entry);SetCurrent(entry);
        SetHelp("Details",nullptr,nullptr,"Show all");
    }
};

class FixtureEpgsearch final : public cPlugin {
public:
    const char *Version() override {return "0.1-test";}
    const char *Description() override {return "Test native epgsearch owner";}
    cOsdObject *MainMenuAction() override {return new FixtureSearchMenu("Fixture general epgsearch");}
    bool Service(const char *id,void *data) override {
        const bool search=std::strcmp(id,"Epgsearch-searchmenu-v1.0")==0;
        const bool conflicts=std::strcmp(id,"Epgsearch-conflictmenu-v1.0")==0;
        if(!search&&!conflicts)return false;
        if(data)static_cast<EpgSearchMenu_v1_0 *>(data)->Menu=search?
            static_cast<cOsdMenu *>(new FixtureSearchMenu("Fixture native search timers")):
            static_cast<cOsdMenu *>(new FixtureConflictMenu());
        return true;
    }
};
VDRPLUGINCREATOR(FixtureEpgsearch);
