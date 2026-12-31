// A relay playthrough: friends play one file, a chapter each, and hand it on in a room. The file itself remembers who
// played which chapter and how long: as story flags with names of our own, which the game keeps with the others and never
// asks for.
//
// "PCE_RELAY.PART.STARS.SECONDS.ENEMIES.BATTLES.NAME", the name with %XX for what is not a letter or digit. Beside it, once a fight
// is won, "PCE_RELAY_BEST.PART.SCORE.ENEMIES.DAMAGE": the best one, by Paper Cut's measure.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

#include "encore/features.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online.h"
#include "paper_cut/online_rows.h"
#include "port/stats.h"
#include "port/tr.h"
#include "pouch/switch.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const char START[] = "PCE_RELAY.";
const char BEST[] = "PCE_RELAY_BEST.";
const size_t MAX_PARTS = 12;
const double WRITE_SECONDS = 20.0;

struct Part {
    int number = 0, stars = 0;
    s64 seconds = 0, enemies = 0, battles = 0;
    std::string name;
    int score = -1, bestEnemies = 0, bestDamage = 0;  // (no fight won yet)

    std::string toFlag() const {
        return START + std::to_string(number) + "." + std::to_string(stars) + "." + std::to_string(seconds) + "." +
               std::to_string(enemies) + "." + std::to_string(battles) + "." + EncodeUrl(name);
    }
    std::string toBestFlag() const {
        return BEST + std::to_string(number) + "." + std::to_string(score) + "." + std::to_string(bestEnemies) + "." +
               std::to_string(bestDamage);
    }
};

const paper_cut::Row s_IsOn("relay_play", 0);

unsigned s_Recap = 0;  // the last fight that was looked at
double s_WriteAt = 0.0, s_CountedAt = 0.0;
s64 s_Enemies = -1, s_Battles = 0;
Bytes s_Arrived;
std::u16string s_ArrivedFrom;
bool s_IsAsked = false;
double s_AskedAt = 0.0;
int s_Number = 0;  // of the file: an answer is for the one that was asked about

std::vector<Part> ReadParts() {
    std::vector<Part> parts;
    for (const auto& one : pouch::g_Switch->m_Gswf) {
        const std::string flag(one.first.data(), one.first.size());
        if (!one.second || flag.compare(0, sizeof(START) - 1, START) != 0) {
            continue;
        }
        const std::vector<std::string> words = tools::Split(flag.substr(sizeof(START) - 1), '.');
        if (words.size() < 6) {
            continue;
        }
        Part part;
        part.number = atoi(words[0].c_str());
        part.stars = atoi(words[1].c_str());
        part.seconds = atoll(words[2].c_str());
        part.enemies = atoll(words[3].c_str());
        part.battles = atoll(words[4].c_str());
        // A name may hold a dot of its own.
        std::string name = words[5];
        for (size_t i = 6; i < words.size(); i++) {
            name += "." + words[i];
        }
        part.name = CleanName(DecodeUrl(name));
        parts.push_back(part);
    }
    for (const auto& one : pouch::g_Switch->m_Gswf) {
        const std::string flag(one.first.data(), one.first.size());
        int number = 0, score = 0, enemies = 0, damage = 0;
        if (!one.second || flag.compare(0, sizeof(BEST) - 1, BEST) != 0 ||
            sscanf(flag.c_str() + sizeof(BEST) - 1, "%d.%d.%d.%d", &number, &score, &enemies, &damage) != 4) {
            continue;
        }
        for (Part& part : parts) {
            if (part.number == number) {
                part.score = score;
                part.bestEnemies = enemies;
                part.bestDamage = damage;
            }
        }
    }
    std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.number < b.number; });
    return parts;
}

void WriteParts(const std::vector<Part>& parts) {
    auto& flags = pouch::g_Switch->m_Gswf;
    for (auto it = flags.begin(); it != flags.end();) {
        const std::string flag(it->first.data(), it->first.size());
        it = flag.compare(0, sizeof(START) - 1, START) == 0 || flag.compare(0, sizeof(BEST) - 1, BEST) == 0 ? flags.erase(it) : std::next(it);
    }
    for (const Part& part : parts) {
        pouch::g_Switch->setGswf(part.toFlag().c_str(), true);
        if (part.score >= 0) {
            pouch::g_Switch->setGswf(part.toBestFlag().c_str(), true);
        }
    }
}

/** Adds the time since the last call to this player's part; a new chapter or another player begins a new one. */
void Count() {
    const double now = GetTime();
    const s64 enemies = GetCount(COUNT_ENEMIES), battles = GetCount(COUNT_BATTLES);
    if (s_Enemies < 0 || now - s_CountedAt > WRITE_SECONDS * 3) {
        s_CountedAt = now;
        s_Enemies = enemies;
        s_Battles = battles;
        s_WriteAt = now + WRITE_SECONDS;
        PortBattleRecap recap;
        s_Recap = portBattleRecapLast(&recap);  // (of another file, or of before)
        return;
    }
    if (now < s_WriteAt) {
        return;
    }
    s_WriteAt = now + WRITE_SECONDS;
    std::vector<Part> parts = ReadParts();
    const int stars = GetStarCount();
    if (parts.empty() || parts.back().stars != stars || parts.back().name != GetOwnName()) {
        Part part;
        part.number = parts.empty() ? 1 : parts.back().number + 1;
        part.stars = stars;
        part.name = GetOwnName();
        parts.push_back(part);
        if (parts.size() > MAX_PARTS) {
            parts.erase(parts.begin());
        }
    }
    Part& part = parts.back();
    part.seconds += static_cast<s64>(now - s_CountedAt);
    part.enemies += enemies - s_Enemies;
    part.battles += battles - s_Battles;
    PortBattleRecap recap;
    if (const unsigned number = portBattleRecapLast(&recap); number != 0 && number != s_Recap) {
        s_Recap = number;
        const int score = recap.enemies * 10 + recap.stylish * 3 + recap.superguards * 5 - recap.damageTaken * 2;
        if (recap.enemies > 0 && std::max(score, 0) > part.score) {
            part.score = std::max(score, 0);
            part.bestEnemies = recap.enemies;
            part.bestDamage = recap.damageTaken;
        }
    }
    s_CountedAt = now;
    s_Enemies = enemies;
    s_Battles = battles;
    WriteParts(parts);
}

void Take(const Room::Message& message) {
    s_Arrived = message.bytes;
    s_ArrivedFrom = GetShownName(message.from);
    s_IsAsked = false;
    s_Number++;
}

void AskToTake() {
    const int number = s_Number;
    tools::List list;
    const std::u16string from = s_ArrivedFrom;
    list.text = [from] { return hud::GetText("ONLINE_FILE_ASK", {from}); };
    list.rows = [number] {
        return std::vector<tools::List::Row>{{hud::GetText("ONLINE_YES"),
                                              [number] {
                                                  tools::CloseLists();
                                                  if (number == s_Number) {
                                                      s_IsAsked = false;
                                                      s_WriteAt = -1.0;  // taken as soon as Mario stands free
                                                  }
                                              }},
                                             {hud::GetText("ONLINE_NO"), [number] {
                                                  tools::CloseLists();
                                                  if (number == s_Number) {
                                                      s_Arrived.clear();
                                                  }
                                              }}};
    };
    tools::OpenList(list);
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_FILE, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!tools::IsInGame()) {
        s_Enemies = -1;
        s_Arrived.clear();
        return;
    }
    if (s_IsOn == 0) {
        s_Arrived.clear();  // nobody gets a file who has not switched this on
        return;
    }
    if (!s_Arrived.empty() && tools::IsFieldFree() && !IsWorldShared() && !IsFileLent()) {
        if (s_WriteAt < 0.0) {
            const Bytes file = std::move(s_Arrived);
            s_Arrived.clear();
            s_WriteAt = 0.0;
            s_Enemies = -1;
            tools::Notify(hud::GetText(PlayFile(file) ? "ONLINE_FILE_TAKEN" : "ONLINE_FILE_BROKEN"));
        } else if (!s_IsAsked) {
            s_IsAsked = true;
            s_AskedAt = GetTime();
            AskToTake();
        } else if (GetTime() - s_AskedAt > 3.0) {
            s_Arrived.clear();  // the question was left without an answer
        }
        return;
    }
    if (tools::IsFieldFree() && !IsWorldShared() && !IsFileLent()) {
        Count();
    }
});

}  // namespace

bool CanHandFile(int seat) {
    return s_IsOn != 0 && IsTogether() && GetRoom().getPlayer(seat).isHere && seat != GetRoom().getSeat() && !IsWorldShared() &&
           !IsFileLent() && tools::GetMario() != nullptr;
}

void HandFile(int seat) {
    if (CanHandFile(seat)) {
        GetRoom().send(MESSAGE_FILE, PackFile(), seat, true);
        tools::Notify(hud::GetText("ONLINE_FILE_SENT", {GetShownName(seat)}));
    }
}

std::vector<std::u16string> GetRelayLines() {
    std::vector<std::u16string> lines;
    if (!tools::IsInGame() || pouch::g_Switch == nullptr) {
        return lines;
    }
    for (const Part& part : ReadParts()) {
        char best[96] = "";
        if (part.score < 0) {
            snprintf(best, sizeof(best), "%s", portTrGame("no fight won yet"));
        } else if (part.bestDamage == 0) {
            snprintf(best, sizeof(best), portTrGame("best fight: %d enemies, no damage"), part.bestEnemies);
        } else {
            snprintf(best, sizeof(best), portTrGame("best fight: %d enemies, %d damage"), part.bestEnemies, part.bestDamage);
        }
        lines.push_back(hud::GetText("ONLINE_RELAY_PART",
                                     {hud::ToText(part.number), GetShownName(part.name, part.number - 1), hud::ToText(part.stars),
                                      hud::ToText(static_cast<s32>(part.seconds / 60))}) +
                        u". " +
                        hud::GetText("ONLINE_RELAY_BEATEN", {hud::ToText(static_cast<s32>(part.enemies)),
                                                             hud::ToText(static_cast<s32>(part.battles))}) +
                        u", " + features::ToWide(best));
    }
    return lines;
}

}  // namespace online
}  // namespace pce
