#pragma once

#include "pip_control.h"
#include <functional>
#include <utility>
#include <vdr/channels.h>
#include <vdr/device.h>
#include <vdr/menuitems.h>
#include <vdr/plugin.h>

// VDR's main loop owns this menu, not the player. Menu/Back leave the active
// control intact; only the explicitly selected native "show" switches TV.
namespace suiteosd {
class ReplayPipMenu final : public cOsdMenu {
    cString channelId;
    std::function<bool()> openHome;
    cOsdItem *statusItem=nullptr;
    static constexpr int kChannelRow=1, kFirstActionRow=2;

    static cString CurrentLiveId()
    {
        LOCK_CHANNELS_READ;
        const auto *channel=Channels?Channels->GetByNumber(cDevice::CurrentChannel()):nullptr;
        return channel?channel->GetChannelID().ToString():cString("");
    }
    void ReadStatus()
    {
        const auto reply=NativePipCall(cPluginManager::GetPlugin("vaapivideo"));
        statusItem->SetText(ReplayPipStatusLabel(reply).c_str());
    }
public:
    explicit ReplayPipMenu(std::function<bool()> home)
        :cOsdMenu("Wiedergabe – Bild-in-Bild",20),
         channelId(CurrentLiveId()),openHome(std::move(home))
    {
        Add(statusItem=new cOsdItem("",osUnknown,false));
        ReadStatus();
        Add(new cMenuEditChanItem("PiP-Sender",&channelId,"Sender wählen"),true);
        for(const auto &choice:kReplayPipChoices)Add(new cOsdItem(choice.label));
        Add(new cOsdItem("VDR Suite – Startseite öffnen"));
        SetHelp(nullptr,nullptr,nullptr,"Status");
    }
    eOSState ProcessKey(eKeys key) override
    {
        // Never repeat a mutating action on a held OK key.
        if(key==(kOk|k_Repeat)||key&k_Release)return osContinue;
        if(key==kBlue){ReadStatus();Display();return osContinue;}
        const auto state=cOsdMenu::ProcessKey(key);
        if(state!=osUnknown||key!=kOk)return state;
        const int row=Current();
        if(row==kFirstActionRow+int(kReplayPipChoices.size())){
            if(openHome&&openHome())return osEnd;
            SetStatus("Startseite konnte nicht geöffnet werden");
            return osContinue;
        }
        const int action=row==kChannelRow?0:row-kFirstActionRow;
        const auto option=ReplayPipOption(action,*channelId?*channelId:"");
        if(option.empty()){SetStatus("Bitte einen Sender wählen");return osContinue;}
        const auto reply=NativePipCall(cPluginManager::GetPlugin("vaapivideo"),option);
        if(reply.ok())return osEnd;
        // A failed command does not close the menu or reissue the mutation.
        ReadStatus();
        Display();
        SetStatus(reply.text.c_str());
        return osContinue;
    }
};
} // namespace suiteosd
