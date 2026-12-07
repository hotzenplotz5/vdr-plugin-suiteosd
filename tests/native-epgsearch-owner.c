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

class FixtureEpgsearch final : public cPlugin {
public:
    const char *Version() override {return "0.1-test";}
    const char *Description() override {return "Test native epgsearch owner";}
    cOsdObject *MainMenuAction() override {return new FixtureSearchMenu("Fixture general epgsearch");}
    bool Service(const char *id,void *data) override {
        const bool search=std::strcmp(id,"Epgsearch-searchmenu-v1.0")==0;
        const bool conflicts=std::strcmp(id,"Epgsearch-conflictmenu-v1.0")==0;
        if(!search&&!conflicts)return false;
        if(data)static_cast<EpgSearchMenu_v1_0 *>(data)->Menu=new FixtureSearchMenu(
            search?"Fixture native search timers":"Fixture native conflicts");
        return true;
    }
};
VDRPLUGINCREATOR(FixtureEpgsearch);
