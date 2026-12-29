// Playing together, the rules are the host's: how strong the enemies are, what a battle pays, how much the bag holds. Paper Cut's
// statesync_battle_pc.c does it so, and this follows it: the host sends every setting that isn't each player's own
// (port/online_local.h has both lists); a guest plays the field on some of them for as long as he shares the adventure, and a shared
// battle on all of them. His settings file keeps his own values meanwhile, and they are back afterwards.
#include "online_rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>

#include "framework/kit.h"
#include "framework/package.h"
#include "online/net/bytes.h"
#include "online/online.h"
#include "port/online_local.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "tool_kit/tools.h"
#include "port/tr.h"

namespace pce {
namespace online {
namespace {

const double LOOK_SECONDS = 2.0;
const double GONE_SECONDS = 60.0;  // without a host so long: his rules end. A short break keeps them
const size_t MOST_RULES = 2000, MOST_SESSION = 64;

typedef std::map<std::string, int> Values;
struct Own {
    int value = 0;
    bool isKnown = false;  // else it had none yet, and gets its default back
};

Values s_Hosts;  // as they came
Values s_Said;   // the host: as sent last
int s_SaidVersion = -1;
double s_LookAt = 0.0, s_LinkedAt = 0.0;
std::map<std::string, Own> s_Session, s_Battle;  // what the host's values took the place of
bool s_AreNew = false, s_IsInBattle = false;

bool IsShared(const std::string& key) { return !key.empty() && !portOnlineLocalKey(key.c_str()) && key != "playable_luigi"; }
bool IsOfSession(const std::string& key) {
    return IsShared(key) && (portOnlineSessionKey(key.c_str()) || key == "four_fighters" || key == "coop_moves");
}

Values ReadValues() {
    Values values;
    int value = 0;
    for (int i = 0; const char* key = portSettingsFieldAt(i, &value); i++) {
        if (IsShared(key)) {
            values[key] = value;
        }
    }
    for (int i = 0; i < portSettingsExtraCount(); i++) {
        const char* const key = portSettingsExtraAt(i, &value);
        if (key != nullptr && IsShared(key)) {
            portSettingsExtraRaw(key, &value);  // (the one played with, not the one in the file)
            values[key] = value;
        }
    }
    return values;
}

Own ReadOwn(const std::string& key) {
    Own own;
    int value = 0;
    for (int i = 0; const char* field = portSettingsFieldAt(i, &value); i++) {
        if (key == field) {
            own.value = value;
            own.isKnown = true;
            return own;
        }
    }
    own.isKnown = portSettingsExtraRaw(key.c_str(), &own.value) != 0;
    return own;
}

void Tell() {
    const double now = GetTime();
    if (!IsTogether() || !IsWorldShared()) {
        s_SaidVersion = -1;
        return;
    }
    const int version = GetRoom().getRosterVersion();
    if (version == s_SaidVersion && now < s_LookAt) {
        return;
    }
    s_LookAt = now + LOOK_SECONDS;
    const Values values = ReadValues();
    if (version == s_SaidVersion && values == s_Said) {
        return;
    }
    s_SaidVersion = version;
    s_Said = values;
    Writer writer;
    writer.put(static_cast<u32>(values.size()));
    for (const auto& one : values) {
        writer.text(one.first).put<s32>(one.second);
    }
    GetRoom().send(MESSAGE_RULES, writer.bytes, EVERYONE, true);
    fprintf(stderr, "[online] rules: %d of this game's told\n", static_cast<int>(values.size()));
}

void Take(const Room::Message& message) {
    if (message.from != 0 || GetRoom().isHost()) {
        return;
    }
    Reader reader(message.bytes);
    const u32 count = reader.get<u32>();
    Values values;
    for (u32 i = 0; i < count && i < MOST_RULES && reader.isGood; i++) {
        const std::string key = reader.text();
        const s32 value = reader.get<s32>();
        if (key.size() < 48 && key.find_first_of("=\r\n") == std::string::npos && IsShared(key)) {
            values[key] = value;
        }
    }
    if (reader.isGood && count <= MOST_RULES) {
        s_Hosts = std::move(values);
        s_AreNew = true;
    }
}

/** The host's field rules here. A value this game only gets to know later waits in its settings for that. */
void TakeSession() {
    int changed = 0;
    for (const auto& [key, value] : s_Hosts) {
        const Own own = ReadOwn(key);
        if (!IsOfSession(key) || (own.isKnown && own.value == value)) {
            continue;
        }
        const bool isNew = s_Session.count(key) == 0;
        if (isNew && s_Session.size() >= MOST_SESSION) {
            continue;
        }
        const Own& kept = s_Session.emplace(key, own).first->second;
        portSettingsExtraForce(key.c_str(), std::to_string(value).c_str());
        portSettingsExtraSaveAs(key.c_str(), kept.isKnown ? 1 : 2, kept.value);
        changed += own.isKnown || value != 0;
    }
    if (changed > 0) {
        portSettingsApply();
        fprintf(stderr, "[online] rules: %d are the host's here\n", changed);
        tools::Notify(features::ToWide(portTr("Using the host's settings")));
    }
}

void GiveSessionBack() {
    if (s_Session.empty()) {
        return;
    }
    for (const auto& [key, own] : s_Session) {
        portSettingsExtraSaveAs(key.c_str(), 0, 0);
        if (own.isKnown) {
            portSettingsExtraForce(key.c_str(), std::to_string(own.value).c_str());
        } else {
            portSettingsExtraToDefault(key.c_str());
        }
    }
    portSettingsApply();
    fprintf(stderr, "[online] rules: this player's own %d are back\n", static_cast<int>(s_Session.size()));
    s_Session.clear();
}

void BeginBattle() {
    s_IsInBattle = true;
    for (const auto& [key, value] : s_Hosts) {
        const Own own = ReadOwn(key);
        // (one that this game has never heard of changes nothing here, and would only stay in its list)
        if (own.isKnown && own.value != value) {
            s_Battle[key] = own;
        }
    }
    if (!s_Battle.empty()) {
        portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
        for (const auto& one : s_Battle) {
            portSettingsSetForRun(one.first.c_str(), std::to_string(s_Hosts[one.first]).c_str());
        }
        portSettingsApply();
        fprintf(stderr, "[online] rules: %d more are the host's for this battle\n", static_cast<int>(s_Battle.size()));
    }
}

void EndBattle() {
    s_IsInBattle = false;
    if (s_Battle.empty()) {
        return;
    }
    for (const auto& [key, own] : s_Battle) {
        portSettingsSetForRun(key.c_str(), std::to_string(own.value).c_str());
    }
    portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 0);
    portSettingsApply();
    s_Battle.clear();
}

void Stop() {
    EndBattle();
    GiveSessionBack();
    s_Hosts.clear();
    s_AreNew = false;
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_RULES, Take);
        return true;
    }();
    (void)s_IsListening;
    const bool isInRoom = GetRoom().isInRoom();
    if (isInRoom && GetRoom().isHost()) {
        Stop();
        Tell();
        return;
    }
    s_SaidVersion = -1;
    const double now = GetTime();
    s_LinkedAt = IsTogether() ? now : s_LinkedAt;
    const bool isOut = !isInRoom && portStateSyncOn() == 0;
    if (isOut || now - s_LinkedAt > GONE_SECONDS) {
        if (!s_Hosts.empty()) {
            Stop();
        }
        return;
    }
    // Any player may lead a shared battle; each other one plays it on the host's rules.
    if (IsInOthersBattle() != s_IsInBattle) {
        s_IsInBattle ? EndBattle() : BeginBattle();
    }
    if (!IsWorldShared()) {
        GiveSessionBack();
        s_AreNew = !s_Hosts.empty();
    } else if (s_AreNew && !s_IsInBattle && !tools::IsInBattle()) {
        s_AreNew = false;
        TakeSession();
    }
});

}  // namespace

std::vector<RuleDifference> GetRuleDifferences() {
    std::vector<RuleDifference> differences;
    if (GetRoom().isHost()) {
        return differences;
    }
    for (const auto& [key, value] : s_Hosts) {
        const auto inBattle = s_Battle.find(key), inSession = s_Session.find(key);
        const Own own = inSession != s_Session.end() ? inSession->second : inBattle != s_Battle.end() ? inBattle->second : ReadOwn(key);
        if (own.isKnown && own.value != value) {
            differences.push_back({key, own.value, value});
        }
    }
    return differences;
}

namespace {

const PortSettingsControl* FindControl(const std::string& key) {
    static std::vector<PortSettingsControl> s_Controls;
    if (s_Controls.empty()) {
        s_Controls.resize(4000);
        s_Controls.resize(portSettingsControls(s_Controls.data(), static_cast<int>(s_Controls.size())));
    }
    const int* const value = portSettingsFind(key.c_str());
    for (const PortSettingsControl& control : s_Controls) {
        if (value != nullptr && control.value == value) {
            return &control;
        }
    }
    return nullptr;
}

}  // namespace

std::string GetRuleName(const std::string& key) {
    const PortSettingsControl* const control = FindControl(key);
    return control != nullptr ? portTr(control->label) : key;
}

std::string GetRuleValue(const std::string& key, int value) {
    const PortSettingsControl* const control = FindControl(key);
    if (control != nullptr && control->kind == 0) {
        return portTr(value != 0 ? "On" : "Off");
    }
    if (control != nullptr && control->kind == 1 && value >= 0 && value < control->count && control->choices != nullptr &&
        control->choices[value] != nullptr) {
        return portTr(control->choices[value]);
    }
    if (control != nullptr && control->kind == 2 && control->format != nullptr) {
        char text[64];
        snprintf(text, sizeof(text), control->format, value);
        return text;
    }
    return std::to_string(value);
}

}  // namespace online
}  // namespace pce

// What a file with settings of its own asks when it is loaded in a room (settings/save_files.cpp), and Paper Cut's list of the differences.
extern "C" {

int portStateSyncRuleOwn(const char* key, int* own) {
    using namespace pce::online;
    const auto rule = key != nullptr ? s_Session.find(key) : s_Session.end();
    if (rule == s_Session.end()) {
        return 0;
    }
    if (rule->second.isKnown && own != nullptr) {
        *own = rule->second.value;
    }
    return rule->second.isKnown ? 1 : 2;
}

// The value of the file is this player's own, for after the room; the host's stays meanwhile.
int portStateSyncRuleSetOwn(const char* key, int value) {
    using namespace pce::online;
    if (key == nullptr || !IsOfSession(key)) {
        return 0;
    }
    auto rule = s_Session.find(key);
    if (rule == s_Session.end()) {
        // (one that was the same as the host's until now)
        if (GetRoom().isHost() || !IsWorldShared() || s_Hosts.count(key) == 0 || s_Session.size() >= MOST_SESSION) {
            return 0;
        }
        rule = s_Session.emplace(key, Own()).first;
    }
    rule->second.value = value;
    rule->second.isKnown = true;
    portSettingsExtraSaveAs(key, 1, value);
    return 1;
}

int portStateSyncRuleDiffs(void) { return static_cast<int>(pce::online::GetRuleDifferences().size()); }

const char* portStateSyncRuleDiffAt(int i, int* own, int* host) {
    static std::string s_Key;
    const std::vector<pce::online::RuleDifference> differences = pce::online::GetRuleDifferences();
    if (i < 0 || i >= static_cast<int>(differences.size())) {
        return nullptr;
    }
    s_Key = differences[static_cast<size_t>(i)].key;
    if (own != nullptr) {
        *own = differences[static_cast<size_t>(i)].own;
    }
    if (host != nullptr) {
        *host = differences[static_cast<size_t>(i)].host;
    }
    return s_Key.c_str();
}

}  // extern "C"
