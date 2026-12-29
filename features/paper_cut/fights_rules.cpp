// Paper Cut's rules for battles and files (fights_rules.h).
#include "fights_rules.h"

#include <stdio.h>

#include <algorithm>
#include <deque>

#include "adventure_core/core.h"
#include "framework/kit.h"
#include "port/gameplus.h"
#include "port/luigi_challenge.h"
#include "port/run_rules.h"
#include "port/settings.h"
#include "port/ui_kit.h"
#include "shared/shared.h"

namespace pce {
namespace fights {
namespace {

// The places in the setting "difficulty".
enum { DIFFICULTY_ORIGINAL, DIFFICULTY_EASY, DIFFICULTY_HARD, DIFFICULTY_CUSTOM, DIFFICULTY_LEGEND };

const int NOTICE_FRAMES = 180;  // six seconds
const size_t NOTICES_MAX = 4;   // more are left out

/** A mode's own scale, in percent; 0: none. In memory only, so no saved setting ever keeps it. */
int s_ModeHp = 0, s_ModeAttack = 0;

int GetPercent(int ofMode, int easy, int hard, const char* custom) {
    if (s_ModeHp > 0 || s_ModeAttack > 0) {
        return ofMode > 0 ? ofMode : 100;
    }
    switch (GetRule("difficulty")) {
    case DIFFICULTY_EASY:
        return easy;
    case DIFFICULTY_HARD:
        return hard;
    case DIFFICULTY_CUSTOM:
        return GetRule(custom);
    case DIFFICULTY_LEGEND:
        return 300;
    default:
        return 100;
    }
}

struct Waiting {
    int icon;
    std::string text;
};
std::deque<Waiting> s_Notices;
int s_NoticeAge = 0;

void AddNotice(int icon, const std::string& title, const std::string& body) {
    fprintf(stderr, "[rules] notice: %s: %s\n", title.c_str(), body.c_str());
    if (s_Notices.size() < NOTICES_MAX) {
        s_Notices.push_back({icon, title + "\n" + body});
    }
}

features::EachFrame s_Frame([] {
    if (s_Notices.empty()) {
        return;
    }
    if (!adventure::IsInGame()) {
        s_Notices.clear();
        s_NoticeAge = 0;
        return;
    }
    if (!features::IsFieldFree()) {
        if (s_NoticeAge == 0) {
            return;
        }
        s_NoticeAge = NOTICE_FRAMES;  // a menu or a scene over it: on to the next
    }
    if (++s_NoticeAge > NOTICE_FRAMES) {
        s_Notices.pop_front();
        s_NoticeAge = 0;
        return;
    }
    portUiPostNoticeIcon("run-rules", PORT_UI_AT_TOP, PORT_UI_TITLED | PORT_UI_SOUND, s_Notices.front().icon, s_Notices.front().text.c_str());
});

}  // namespace

int GetRule(const char* key) { return portGameplus(key); }

int GetChallenge(const char* key) { return portChallenge(key); }

bool IsRunRule(const char* key) { return portChallenge(key) != 0 && adventure::IsOwnFile(); }

bool IsLegend() { return GetRule("difficulty") == DIFFICULTY_LEGEND && s_ModeHp <= 0 && s_ModeAttack <= 0; }

int GetEnemyHpPercent() { return GetPercent(s_ModeHp, 75, 150, "difficulty_enemy_hp"); }

int GetEnemyAttackPercent() { return GetPercent(s_ModeAttack, 50, 150, "difficulty_enemy_attack"); }

void Notice(const std::string& title, const std::string& body) { AddNotice(-1, title, body); }

std::string GetPartnerName(int partner) { return shared::ToUtf8(adventure::GetPartnerName(partner)); }

}  // namespace fights
}  // namespace pce

using namespace pce::fights;

extern "C" {

void portDifficultyOverride(int hpPercent, int attackPercent) {
    s_ModeHp = std::max(0, hpPercent);
    s_ModeAttack = std::max(0, attackPercent);
}

// The rules of a run (port/run_rules.h). Which partners may fight is features/run_rules' own record in the file.
int portRunRulesNoLevels(void) { return IsRunRule("challenge_no_levels") || portRunRulesLuigi() != 0 ? 1 : 0; }
int portRunRulesNoStarPoints(void) { return portRunRulesNoLevels(); }
int portRunRulesLuigi(void) { return IsRunRule("challenge_luigi") ? 1 : 0; }
int portRunRulesNoBadges(void) { return IsRunRule("challenge_no_badges") ? 1 : 0; }
int portRunRulesOnePartner(void) { return IsRunRule("challenge_one_partner") ? 1 : 0; }
int portRunRulesPermadeath(void) { return IsRunRule("challenge_permadeath") ? 1 : 0; }
void portRunRulesNotice(int icon, const char* title, const char* body) { AddNotice(icon, title, body); }

}  // extern "C"
