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
    assert(OpenReplayPipMenu(true,false,false,false));
    assert(!OpenReplayPipMenu(false,false,false,false));
    assert(!OpenReplayPipMenu(true,true,false,false));
    assert(!OpenReplayPipMenu(true,false,true,false));
    assert(!OpenReplayPipMenu(true,false,false,true));
    const std::array<std::string,7> replayExpected{{"C-1-2-3","toggle","up","down","corner","off","show"}};
    for(size_t i=0;i<replayExpected.size();++i)
        assert(ReplayPipOption(int(i),"C-1-2-3")==replayExpected[i]);
    assert(ReplayPipOption(0,"").empty());
    assert(ReplayPipOption(-1,"C-1-2-3").empty());
    assert(ReplayPipOption(99,"C-1-2-3").empty());
    assert(ReplayPipStatusLabel({900,"Picture in picture: off"})=="PiP: Aus");
    assert(ReplayPipStatusLabel({900,"Picture in picture: on -- channel='4 NDR FS HH HD' position='top right' video='none yet'"})=="PiP: 4 NDR FS HH HD");
    assert(ReplayPipStatusLabel({550,"No free tuner"})=="No free tuner");
    std::cout<<"REPLAY_PIP_ACTIONS=PASS\n";
    std::cout<<"NATIVE_PIP_CONTROL=PASS\n";
}
