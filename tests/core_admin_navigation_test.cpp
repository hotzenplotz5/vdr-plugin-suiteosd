#include "../core_admin_navigation.h"
#include "../search_navigation.h"
#include <cstdint>
#include <cassert>

int main() {
    using namespace suiteosd;
    CoreAdminNavigation n;
    assert(n.page == CorePage::None);
    SearchNavigation search;
    assert(!search.BeginTimer());
    search.page=SearchPage::Results;
    search.selected=7;search.offset=20;
    search.OpenEvent();
    assert(search.BeginTimer()&&!search.BeginTimer());
    search.BackFromEvent();
    assert(search.page==SearchPage::Event&&!search.timerConfirm);
    assert(search.BeginTimer()&&search.FinishTimer()&&!search.FinishTimer());
    search.BackFromEvent();
    assert(search.page==SearchPage::Results&&search.selected==7&&search.offset==20);
    std::uint32_t id=0;
    assert(ParseNativeSearchEventId("default","S19.2E-1-2-3","1234",id)&&id==1234);
    for(const auto *bad:{"","0","-1","+1","01234","1234x","4294967296"})
        assert(!ParseNativeSearchEventId("default","S19.2E-1-2-3",bad,id));
    assert(!ParseNativeSearchEventId("remote","S19.2E-1-2-3","1234",id));
    assert(!ParseNativeSearchEventId("default","","1234",id));
    assert(MatchNativeSearchEventTime("1796660000","1796663600",1796660000,1796663600));
    assert(!MatchNativeSearchEventTime("1796660001","1796663600",1796660000,1796663600));
    assert(!MatchNativeSearchEventTime("1796660000","1796663601",1796660000,1796663600));
    n.page = CorePage::Rename;
    n.typeKey(); // a
    n.moveKey(1,0);
    n.uppercase = true;
    n.typeKey(); // B
    n.digit('9');
    assert(n.editingName == "aB9");
    n.backspace();
    assert(n.editingName == "aB");
    assert(n.back() && n.page == CorePage::AccountDetails && n.editingName.empty());

    n.page = CorePage::Accounts;
    n.confirmation = CoreConfirmation::ToggleAccount;
    assert(n.back() && n.page == CorePage::Accounts &&
           n.confirmation == CoreConfirmation::None);
    n.page = CorePage::AccountDetails;
    assert(n.back() && n.page == CorePage::Accounts);
    n.page = CorePage::Devices;
    n.selected = 3;
    n.page = CorePage::DeviceDetails;
    assert(n.back() && n.page == CorePage::Devices && n.selected == 3);
    n.page = CorePage::BackendSettings;
    assert(n.back() && n.page == CorePage::Backends);
    n.page = CorePage::Rename;
    n.editingName = "Test";
    n.digit('3');
    assert(n.editingName == "Test3");
    assert(n.back() && n.page == CorePage::AccountDetails);
    assert(n.editingName.empty());
    n.page = CorePage::Backends;
    assert(n.back() && n.page == CorePage::None);
}
