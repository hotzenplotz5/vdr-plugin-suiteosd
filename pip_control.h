#pragma once

#include <algorithm>
#include <array>
#include <string>

namespace suiteosd {

// VAAPIVideo remains the sole owner of tuners, decoding, and PiP lifetime.
struct PipReply {
    int code = 0;
    std::string text;
    bool ok() const { return code == 900 && text.rfind("Picture in picture:", 0) == 0; }
};

template<class Owner>
PipReply NativePipCall(Owner *owner, const std::string &option = {})
{
    if (!owner) return {0, "Bild-in-Bild nicht verfügbar"};
    int code = 0;
    const auto reply = owner->SVDRPCommand("PIP", option.empty() ? nullptr : option.c_str(), code);
    if (!*reply) return {0, "Bild-in-Bild nicht verfügbar"};
    return {code, std::string(*reply)};
}

struct PipChoice {
    const char *label;
    const char *option;
};

inline constexpr std::array<PipChoice, 8> kPipChoices{{
    {"Ausgewählten Sender als PiP anzeigen", ""},
    {"PiP einschalten (aktueller Sender, falls aus)", "on"},
    {"Nächster PiP-Sender", "up"},
    {"Vorheriger PiP-Sender", "down"},
    {"PiP-Fenster verschieben", "corner"},
    {"Hauptbild und PiP tauschen", "swap"},
    {"PiP-Sender im Hauptbild anzeigen", "show"},
    {"PiP ausschalten", "off"},
}};

// Replay deliberately has no swap: VAAPIVideo rejects swaps while a file
// or recording is playing. "show" is the explicit native live-TV handoff.
inline constexpr std::array<PipChoice, 7> kReplayPipChoices{{
    {"Gewählten Sender als PiP anzeigen", ""},
    {"PiP einschalten / ausschalten", "toggle"},
    {"Nächster PiP-Sender", "up"},
    {"Vorheriger PiP-Sender", "down"},
    {"PiP-Fenster verschieben", "corner"},
    {"PiP ausschalten", "off"},
    {"Live-TV übernehmen (beendet Wiedergabe)", "show"},
}};

inline bool OpenReplayPipMenu(bool replay,bool explicitHome,bool personSearch,bool finishedVideoReturn)
{
    return replay&&!explicitHome&&!personSearch&&!finishedVideoReturn;
}

inline std::string ReplayPipOption(int index,const std::string &channelId)
{
    if(index<0||index>=int(kReplayPipChoices.size()))return {};
    return index==0?channelId:kReplayPipChoices[index].option;
}

inline std::string ReplayPipStatusLabel(const PipReply &reply)
{
    if(!reply.ok())return reply.text.empty()?"Bild-in-Bild nicht verfügbar":reply.text;
    if(reply.text=="Picture in picture: off")return "PiP: Aus";
    const std::string prefix="Picture in picture: on -- channel='";
    if(reply.text.rfind(prefix,0)==0){
        const auto end=reply.text.find("' position='",prefix.size());
        if(end!=std::string::npos)return "PiP: "+reply.text.substr(prefix.size(),end-prefix.size());
    }
    return reply.text;
}

struct PipMenu {
    int selected = 0;
    std::string channelId, channelName;
    PipReply status;

    void Move(int delta) {
        selected = std::clamp(selected + delta, 0, int(kPipChoices.size()) - 1);
    }
    bool CanExecute() const { return selected != 0 || !channelId.empty(); }
    std::string Option() const {
        return selected == 0 ? channelId : kPipChoices[selected].option;
    }
};

} // namespace suiteosd
