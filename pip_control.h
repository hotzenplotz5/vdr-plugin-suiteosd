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
