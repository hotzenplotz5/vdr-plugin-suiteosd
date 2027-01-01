#include "../pip_control.h"
#include <cassert>
#include <iostream>

struct Owner {
    std::string command, option;
    bool hasOption = false;
    int responseCode = 900;
    const char *response = "Picture in picture: off";
    const char *SVDRPCommand(const char *cmd, const char *arg, int &code) {
        command=cmd; hasOption=arg!=nullptr; option=arg?arg:"";
        code=responseCode; return response;
    }
};
// Model VDR's cString dereference, not a bare C string.
struct Reply {
    const char *value;
    const char *operator*() const { return value; }
};
struct Plugin : Owner {
    Reply SVDRPCommand(const char *cmd,const char *arg,int &code) {
        return {Owner::SVDRPCommand(cmd,arg,code)};
    }
};

int main()
{
    using namespace suiteosd;
    Plugin plugin;
    assert(!NativePipCall<Plugin>(nullptr).ok());
    assert(NativePipCall(&plugin).ok() && plugin.command=="PIP" && !plugin.hasOption);
    PipMenu menu;
    assert(!menu.CanExecute());
    menu.channelId="C-1-2-3";
    assert(menu.CanExecute());
    assert(NativePipCall(&plugin,menu.Option()).ok() && plugin.option==menu.channelId);
    const std::array<std::string,7> expected{{"on","up","down","corner","swap","show","off"}};
    for(const auto &option:expected){
        menu.Move(1);
        assert(menu.CanExecute() && menu.Option()==option);
        assert(NativePipCall(&plugin,menu.Option()).ok() && plugin.option==option);
    }
    menu.Move(1); assert(menu.Option()=="off");
    menu.Move(-99); assert(menu.Option()==menu.channelId);
    plugin.responseCode=550; plugin.response="No free device";
    const auto failed=NativePipCall(&plugin,"up");
    assert(!failed.ok() && failed.text=="No free device");
    plugin.responseCode=900; plugin.response=nullptr;
    assert(!NativePipCall(&plugin).ok());
    std::cout<<"NATIVE_PIP_CONTROL=PASS\n";
}
