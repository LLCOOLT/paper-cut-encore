#include "battle_kit.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/cards_stage.h"
#include "encore/linked_fights.h"
#include "encore/battle_kit.h"
#include "encore/open_world.h"
#include "encore/steady.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "pce/files.h"
#include "pouch/gsw_event.h"
#include "paper_cut/fights_recap.h"
#include "online/room_mode.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/btl/work.h"
#include "wld/fld/item/data.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace kit {
namespace {

namespace btl = wld::btl;
using btl::unit::BTLUNIT;

struct Page {
    std::u16string text;
    std::vector<Row> rows;
    size_t cursor;
};

/** The game's list has room for six rows. */
const size_t ROWS = 6;
const char PAGE_LABEL[] = "BATTLE_KIT_PAGE";
const char ROWS_LABEL[] = "BATTLE_KIT_ROWS";
const char NOTICE_LABEL[] = "BATTLE_KIT_NOTICE";
/** The name of a battle with enemies of the mode's own, after its area. */
const char OWN_BATTLE[] = "_own";

std::map<std::string, ModeEntry::Make>& GetEntries() {
    static std::map<std::string, ModeEntry::Make> s_Entries;
    return s_Entries;
}

std::unique_ptr<Mode> s_Mode;
std::deque<Page> s_Pages;
size_t s_First;  // the first row shown of the page that is open
bool s_HasBattle = false;
Battle s_Battle;
bool s_IsFighting = false;
std::string s_LoadedArea;  // whose battles the game holds

// The battle with the mode's own enemies, as the game's tables have them. The names are kept in s_Battle.
btl::data::BattleGroupData s_Group;
btl::data::ENTRYUNIT s_Units[5];
std::string s_GroupName;

// What is counted while a battle is on.
Result s_Result;
std::set<s32> s_Fallen;
std::map<s32, std::string> s_Kinds;
u32 s_Acts[6];
s32 s_StarPower;
s32 s_AcrobatResult;
bool s_IsStopped;
/** The enemies whose HP were changed for the battle. */
std::set<s32> s_Prepared;
/** What Announce still has to show, two lines each. */
std::deque<Text> s_Notices;
// A press that did not come in time: whether it comes in the next frames.
int s_LateFrames = 0;
bool s_IsLateGuard = false;

// What the player's file gets after the mode.
int s_HomeCoins = 0;
std::vector<std::string> s_HomeItems;

std::string GetAreaOf(const std::string& name) { return name.substr(0, name.find('_')); }

const btl::data::BattleGroupData* GetGroups() {
    wld::res::ResElf* file = btl::data::g_DisposRes.get() != nullptr ? btl::data::g_DisposRes.getAs<wld::res::ResElf>() : nullptr;
    return file != nullptr ? static_cast<const btl::data::BattleGroupData*>(file->m_File->getSymbol("wld::btl::data::btlgrp_tbl")) : nullptr;
}

/** A battle against enemies that may be run away from and are met by chance: no boss, no lesson, nothing arranged. */
bool IsOrdinary(const btl::data::BattleGroupData& group) { return group.flags == 0 && group.unitNum > 0; }

void Append(std::u16string* text, const void* data, size_t size) { text->append(static_cast<const char16_t*>(data), size / sizeof(char16_t)); }

/** The tag that opens a list with the lines of the text ROWS_LABEL. B takes the last. */
std::u16string MakeListTag(s32 count, s32 cursor) {
    if (count < 2) {
        return {};  // the game\'s list has no look for a single row: the text alone, and A goes on
    }
    const std::u16string label = features::ToWide(ROWS_LABEL);
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, cursor};
    std::u16string tag;
    for (u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                     static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    Append(&tag, numbers, sizeof(numbers));
    return tag;
}

/** The message window has three lines, and about so many letters fit on one. */
const size_t LINES = 3;
const size_t LETTERS = 44;

/** Breaks the lines that are too long for the window at a space. */
std::vector<std::u16string> BreakLines(const std::u16string& text) {
    std::vector<std::u16string> lines;
    for (size_t start = 0; start <= text.size();) {
        const size_t end = std::min(text.find(u'\n', start), text.size());
        std::u16string line = text.substr(start, end - start);
        while (line.size() > LETTERS) {
            const size_t space = line.rfind(u' ', LETTERS);
            if (space == std::u16string::npos || space == 0) {
                break;  // a language without spaces, whose texts have their own line ends
            }
            lines.push_back(line.substr(0, space));
            line.erase(0, space + 1);
        }
        lines.push_back(line);
        start = end + 1;
    }
    return lines;
}

/** Shows all pages of the text but the last, which is returned. */
std::u16string ShowAllButLast(const std::u16string& text) {
    const std::vector<std::u16string> lines = BreakLines(text);
    std::u16string page;
    for (size_t i = 0; i < lines.size(); i++) {
        if (i > 0 && i % LINES == 0) {
            s_Pages.push_back({page, {}, 0});
            page.clear();
        }
        page += (i % LINES > 0 ? u"\n" : u"") + lines[i];
    }
    return page;
}

/** How many rows are shown at once, without "more" and the last one. */
size_t GetRoom(const Page& page) { return page.rows.size() <= ROWS ? ROWS : ROWS - 2; }

void OpenPage(const Page& page) {
    std::u16string text = page.text;
    if (!page.rows.empty()) {
        std::u16string lines;
        s32 count = 0;
        if (page.rows.size() <= ROWS) {
            s_First = 0;
            for (const Row& row : page.rows) {
                lines += (count++ > 0 ? u"\n" : u"") + row.text;
            }
        } else {
            const size_t others = page.rows.size() - 1;
            s_First = std::min(page.cursor, others - 1) / GetRoom(page) * GetRoom(page);
            for (size_t i = s_First; i < others && i < s_First + GetRoom(page); i++, count++) {
                lines += page.rows[i].text + u"\n";
            }
            lines += Say("BATTLE_KIT_MORE") + u"\n" + page.rows.back().text;
            count += 2;
        }
        // The last row stands behind the one for more.
        const s32 cursor = page.cursor + 1 >= page.rows.size() ? count - 1 : static_cast<s32>(page.cursor - s_First);
        features::SetText(ROWS_LABEL, lines);
        text += MakeListTag(count, cursor < count ? cursor : 0);
    }
    features::SetText(PAGE_LABEL, text);
}

BTLUNIT* FindUnit(s32 id) { return btl::g_BattleWork != nullptr ? btl::g_BattleWork->getUnit(id) : nullptr; }

bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == btl::unit::BTL_BELONG_PLAYER &&
           (unit->m_KindId == btl::UNITKIND_MARIO || unit->m_KindId == btl::UNITKIND_PARTY);
}

/** The kind itself and not the name in its label, which the Shadow Queen shares with her hands. */
bool IsUnitOfKind(const BTLUNIT* unit, const std::string& kind) {
    const btl::data::UNITFIXDATA* fix = btl::data::g_UnitFixDataTable.Find(kind.c_str());
    return unit != nullptr && fix != nullptr && unit->m_FixData == fix;
}

bool IsEnemy(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == btl::unit::BTL_BELONG_MONSTER &&
           (unit->m_Attribute & btl::unit::UNITATTR_Noncombatant) == 0;
}

/**
 * Gives the enemies that are new the HP of the battle. Many bosses bring others along only while the curtain opens, so this
 * goes on until the first turn. Those that come later keep their own HP: some are copies of one that was changed already.
 */
void PrepareEnemies(bool isBeforeFirstTurn) {
    for (BTLUNIT* enemy : GetEnemies(true)) {
        if (s_Battle.isPractice && !s_Battle.canFall) {
            enemy->m_Attribute |= btl::unit::UNITATTR_HPInfinity;
        }
        if (!isBeforeFirstTurn || !s_Prepared.insert(enemy->m_Id).second) {
            continue;
        }
        int hp = s_Battle.hp;
        for (const Foe& foe : s_Battle.foes) {
            if (IsUnitOfKind(enemy, foe.kind)) {
                hp = hp * foe.hp / 100;
                break;
            }
        }
        if (hp != 100) {
            enemy->m_MaxHp = std::max(1, enemy->m_MaxHp * hp / 100);
            enemy->m_BaseMaxHp = enemy->m_MaxHp;
            enemy->setHp(static_cast<s16>(enemy->m_MaxHp));
        }
    }
}

/** The window for the texts of Announce: one of those that show a text by its label alone and that no battle uses by itself. */
// Not sure: that none of the game's scripts shows something in it at the same time.
const s32 NOTICE_WINDOW = 7;

/** Shows the next text of Announce once the window is free. */
void ShowNotice() {
    btl::ui::Manager* manager = btl::g_BattleWork->m_UIManager;
    btl::ui::UIMessage* message = manager != nullptr ? manager->getUI<btl::ui::UIMessage>() : nullptr;
    if (s_Notices.empty() || message == nullptr || message->m_State != btl::ui::UI_STATE_READY ||
        message->m_Explains[NOTICE_WINDOW].m_State != btl::ui::UIMessage::EXPLAIN_STATE_CLOSED) {
        return;
    }
    features::SetText(NOTICE_LABEL, s_Notices.front());
    s_Notices.pop_front();
    btl::ui::Manager::Work& work = manager->m_Works[NOTICE_WINDOW];
    for (auto& value : work.m_Values) {
        value.m_Type = btl::unit::UNITWORK_INT;
        value.m_Value = 0;
    }
    work.m_Place.m_X = 0;
    work.m_Place.m_Y = 0;
    work.m_Place.m_Window = NOTICE_WINDOW;
    memset(work.m_Text, 0, sizeof(work.m_Text));
    strcpy(work.m_Text, NOTICE_LABEL);
    work.m_Frames = 90.0f;
    work.m_FramesTotal = 0.0f;
    work.m_Delay = 0.0f;
    message->announce();
}

/** Counts what is new since the last frame. */
void CountFrame() {
    btl::BattleWork* work = btl::g_BattleWork;
    s_Result.rounds = static_cast<int>(work->m_TurnCount);
    s_Result.damageTaken = static_cast<int>(work->m_MarioDamageTaken + work->m_PartyDamageTaken);
    s_Result.jumps = static_cast<int>(work->m_MarioJumpMoves);
    s_Result.hammers = static_cast<int>(work->m_MarioHammerMoves);
    s_Result.specials = static_cast<int>(work->m_MarioSpecialAttacks + work->m_MarioSpecialSupports);
    s_Result.partnerMoves = static_cast<int>(work->m_PartyAttackMoves);
    s_Result.items = static_cast<int>(work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount + work->m_PartySpItemUseCount);
    s_Result.fp = static_cast<int>(work->m_MarioFpSpent + work->m_PartyFpSpent);
    s_Result.timed = work->m_SuccessCountAC;
    const u32 acts[] = {0, work->m_MarioJumpMoves, work->m_MarioHammerMoves, work->m_MarioSpecialAttacks + work->m_MarioSpecialSupports,
                        static_cast<u32>(s_Result.items), work->m_PartyAttackMoves + work->m_PartySupportMoves};
    for (int i = ACT_JUMP; i <= ACT_PARTNER; i++) {
        if (acts[i] != s_Acts[i]) {
            s_Acts[i] = acts[i];
            s_Result.lastAct = static_cast<Act>(i);
        }
    }
    const s32 starPower = pouch::g_PouchData->ap;
    if (starPower > s_StarPower) {
        s_Result.starPower += starPower - s_StarPower;
    }
    s_StarPower = starPower;
    if (work->m_SeqStage == btl::BATTLE_STAGE_TURN && work->m_Audience != nullptr && work->m_Audience->m_Max > 0) {
        s_Result.crowd = static_cast<int>(work->m_Audience->m_TargetNum * 100 / work->m_Audience->m_Max);
    }
    if (work->m_AC != nullptr) {
        if (work->m_AC->m_AcrobatResult != s_AcrobatResult && work->m_AC->m_AcrobatResult == btl::acrobat::ACROBAT_SUCCESS) {
            s_Result.stylish++;
        }
        s_AcrobatResult = work->m_AC->m_AcrobatResult;
    }
    for (s32 id = 0; id < btl::UNIT_MAX; id++) {
        BTLUNIT* unit = FindUnit(id);
        if (IsEnemy(unit)) {
            s_Kinds[id] = unit->m_UnitData != nullptr && unit->m_UnitData->m_UnitName != nullptr ? unit->m_UnitData->m_UnitName : "";
            if (btl::IsUnitDead(unit) && s_Fallen.insert(id).second) {
                s_Result.fallen.push_back(s_Kinds[id]);
            } else if (!btl::IsUnitDead(unit) && unit->m_Hp > 0) {
                s_Fallen.erase(id);  // it has been put together again
            }
        } else if (unit == nullptr) {
            // A fallen enemy may be taken away before its state was seen here.
            const auto kind = s_Kinds.find(id);
            if (kind != s_Kinds.end()) {
                if (s_Fallen.insert(id).second) {
                    s_Result.fallen.push_back(kind->second);
                }
                s_Kinds.erase(kind);
                s_Fallen.erase(id);
            }
        } else if (IsOurs(unit) && unit->m_KindId == btl::UNITKIND_PARTY && unit->m_Hp <= 0) {
            s_Result.hasPartnerFallen = true;
        }
    }
}

/** A press of the frames after a command that was missed tells how late it was. */
void WatchLatePress() {
    if (s_LateFrames == 0) {
        return;
    }
    s_LateFrames++;
    const u32 buttons = btl::BTLPAD_A | (s_IsLateGuard ? btl::BTLPAD_B : 0);
    if (btl::g_BtlPads[0].m_Trigger[0] & buttons) {
        s_Mode->Timed(s_IsLateGuard, false, false, true, s_LateFrames - 1);
        s_LateFrames = 0;
    } else if (s_LateFrames > 20) {
        s_Mode->Timed(s_IsLateGuard, false, false, false, 0);
        s_LateFrames = 0;
    }
}

void PayHome() {
    if (features::IsModeOn() || (s_HomeCoins == 0 && s_HomeItems.empty())) {
        return;
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->coin = static_cast<s16>(std::min<int>(pouch->coin + s_HomeCoins, pouch::COIN_MAX));
    for (const std::string& item : s_HomeItems) {
        // With the bag full it goes to the storage.
        if (!pouch->getItem(item.c_str())) {
            pouch->addKeepItem(item.c_str());
        }
    }
    s_HomeCoins = 0;
    s_HomeItems.clear();
}

// ---------------------------------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------------------------------

const char RECORDS_FILE[] = "battle_records.txt";
bool s_AreRecordsNew = false;  // they are not in the file yet

std::filesystem::path GetPath(const std::string& file) { return std::filesystem::u8path(files::GetSaveDirectory()) / std::filesystem::u8path(file); }

std::map<std::string, int>& GetRecords() {
    static std::map<std::string, int> s_Records;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : ReadLines(RECORDS_FILE)) {
            const size_t equals = line.find(" = ");
            if (equals != std::string::npos) {
                s_Records[line.substr(0, equals)] = atoi(line.c_str() + equals + 3);
            }
        }
    }
    return s_Records;
}

/** Writes the records if some are new. */
void KeepRecords() {
    if (!s_AreRecordsNew) {
        return;
    }
    s_AreRecordsNew = false;
    std::vector<std::string> lines;
    for (const auto& record : GetRecords()) {
        lines.push_back(record.first + " = " + std::to_string(record.second));
    }
    WriteLines(RECORDS_FILE, lines);
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, for kit.as
// ---------------------------------------------------------------------------------------------------------------------

void Begin(const as::string& id) {
    as::Context::current()->done();
    s_Pages.clear();
    s_HasBattle = false;
    s_IsFighting = false;
    s_LoadedArea = GetAreaOf(pouch::g_PouchData->mapName);
    const auto entry = GetEntries().find(id.c_str());
    s_Mode.reset(entry != GetEntries().end() ? entry->second() : nullptr);
    if (s_Mode != nullptr) {
        online::BeginRoomMode(id.c_str());
        s_Mode->Begin();
    } else {
        fprintf(stderr, "[feature] %s has no rules\n", id.c_str());
    }
}

/** Writes the next page into its texts. False: there is none, and a battle follows or the end. */
bool NextPage() {
    as::Context::current()->done();
    if (s_Mode != nullptr && s_Pages.empty() && !s_HasBattle) {
        s_Mode->Next();
    }
    if (s_Pages.empty()) {
        return false;
    }
    OpenPage(s_Pages.front());
    return true;
}

void ChooseRow(s32 choice) {
    as::Context::current()->done();
    if (s_Pages.empty()) {
        return;
    }
    Page& page = s_Pages.front();
    size_t row = static_cast<size_t>(choice);
    if (page.rows.size() > ROWS) {
        const size_t others = page.rows.size() - 1;
        const size_t shown = std::min(GetRoom(page), others - s_First);
        if (row == shown) {
            page.cursor = s_First + shown < others ? s_First + shown : 0;
            return;
        }
        row = row < shown ? s_First + row : others;
    }
    std::function<void()> choose;
    if (row < page.rows.size()) {
        choose = page.rows[row].choose;
    }
    s_Pages.pop_front();
    if (choose) {
        choose();
    }
}

as::string TakeBattle() {
    as::Context::current()->done();
    if (!s_HasBattle) {
        return as::string("");
    }
    s_HasBattle = false;
    s_IsFighting = true;
    s_Result = Result();
    s_GroupName = s_Battle.foes.empty() ? s_Battle.name : s_Battle.name + OWN_BATTLE;
    s_LoadedArea = GetAreaOf(s_Battle.name);
    online::BeginRoomModeBattle();
    return as::string(s_GroupName.c_str());
}

/** `text` in lines of at most `width` letters. */
std::u16string Wrap(const std::u16string& text, size_t width) {
    std::u16string lines;
    size_t start = 0, word = 0;  // of the line and of the word, in `lines`
    for (const char16_t letter : text) {
        lines += letter;
        if (letter == u' ') {
            word = lines.size();
        } else if (lines.size() - start > width && word > start) {
            lines[word - 1] = u'\n';
            start = word;
        }
    }
    return lines;
}

void SetRules(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    if (wld::fld::npc::Npc* enemy = handle.get()) {
        enemy->m_BattleSetData.m_RuleType = s_Battle.rule;
        enemy->m_BattleSetData.m_RuleParam0 = s_Battle.ruleFrom;
        enemy->m_BattleSetData.m_RuleParam1 = s_Battle.ruleTo;
        enemy->m_BattleSetData.m_Flags |= s_Battle.flags;
        if (s_Battle.isPractice) {
            // Running away is the only end of a practice.
            enemy->m_BattleSetData.m_Flags &= ~btl::BATTLESET_FLAG_NO_ESCAPE;
        }
    }
}

void EndBattle(s32 result, s32 rule) {
    as::Context::current()->done();
    s_IsFighting = false;
    s_Result.isWon = result == btl::BATTLERESULT_WIN || result == btl::BATTLERESULT_WIN_WITHOUT_BATTLE;
    s_Result.isFled = result == btl::BATTLERESULT_ESCAPE;
    s_Result.isInterrupted = result == btl::BATTLERESULT_INTERRUPT;
    s_Result.isRuleKept = s_Battle.rule == 0 || (rule & (btl::BATTLERULE_KEEP | btl::BATTLERULE_PERFECT_KEEP)) != 0;
    if (s_Mode != nullptr) {
        s_Mode->End();
    }
}

as::RegisterNamespace s_Namespace("kit");
as::RegisterGlobalFunction s_Begin("kit", asFUNCTION(Begin), "void Begin(const string& id)");
as::RegisterGlobalFunction s_NextPage("kit", asFUNCTION(NextPage), "bool NextPage()");
as::RegisterGlobalFunction s_ChooseRow("kit", asFUNCTION(ChooseRow), "void ChooseRow(int choice)");
as::RegisterGlobalFunction s_TakeBattle("kit", asFUNCTION(TakeBattle), "string TakeBattle()");
as::RegisterGlobalFunction s_SetRules("kit", asFUNCTION(SetRules), "void SetRules(npc::Handle enemy)");
as::RegisterGlobalFunction s_EndBattle("kit", asFUNCTION(EndBattle), "void EndBattle(int result, int rule)");

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Texts and pages
// ---------------------------------------------------------------------------------------------------------------------

Text Say(const std::string& label, std::initializer_list<Text> args) {
    const std::u16string* own = features::FindText(label.c_str());
    Text text = own != nullptr ? *own : Text(msg::AsChar16(msg::g_Manager->getText(label.c_str())));
    size_t from = 0;
    for (const Text& arg : args) {
        const size_t place = text.find(u"%s", from);
        if (place == Text::npos) {
            break;
        }
        text.replace(place, 2, arg);
        from = place + arg.size();
    }
    return text;
}

Text Number(int number) { return features::ToWide(std::to_string(number)); }
Text Plain(const std::string& text) { return features::ToWide(text); }

Text Join(const std::vector<Text>& names) {
    Text text;
    for (const Text& name : names) {
        text += (text.empty() ? u"" : u", ") + name;
    }
    return text;
}

void Show(const Text& text) { s_Pages.push_back({ShowAllButLast(text), {}, 0}); }

void Ask(const Text& text, const std::vector<Row>& rows, size_t cursor) { s_Pages.push_back({ShowAllButLast(text), rows, cursor}); }

void Log(const std::string& text) { fprintf(stderr, "[mode] %s\n", text.c_str()); }

// ---------------------------------------------------------------------------------------------------------------------
// Battles
// ---------------------------------------------------------------------------------------------------------------------

void Fight(const Battle& battle) {
    s_Battle = battle;
    s_HasBattle = true;
}

const Result& GetResult() { return s_Result; }

bool IsEnemyActing() {
    const btl::BattleWork* work = btl::g_BattleWork;
    return s_IsFighting && work != nullptr && IsEnemy(FindUnit(work->m_AttackUnitId));
}

bool GiveStatus(BTLUNIT* unit, int status, int turns, int power) {
    if (!s_IsFighting || unit == nullptr || btl::IsUnitDead(unit) || unit->m_Hp <= 0) {
        return false;
    }
    unit->setStatus(status, turns, power);
    return true;
}

void Refill() {
    if (!s_IsFighting || btl::g_BattleWork == nullptr) {
        return;
    }
    for (s32 id = 0; id < btl::UNIT_MAX; id++) {
        BTLUNIT* unit = FindUnit(id);
        if (IsOurs(unit) && unit->m_Hp > 0) {
            unit->setHp(static_cast<s16>(unit->m_MaxHp));
            unit->m_Fp = unit->m_MaxFp;
        }
    }
    pouch::g_PouchData->ap = pouch::g_PouchData->maxAp;
}

int GetActingPartner() {
    const BTLUNIT* unit = s_IsFighting && btl::g_BattleWork != nullptr ? FindUnit(btl::g_BattleWork->m_AttackUnitId) : nullptr;
    return !IsOurs(unit) ? -1 : unit->m_KindId == btl::UNITKIND_PARTY ? btl::g_BattleWork->getPartyId(unit->m_Kind) : 0;
}

bool IsDefending() {
    for (s32 id = 0; s_IsFighting && btl::g_BattleWork != nullptr && id < btl::UNIT_MAX; id++) {
        const BTLUNIT* unit = FindUnit(id);
        if (IsOurs(unit) && (unit->m_StatusFlags & btl::unit::STATUSFLAG_DEFEND)) {
            return true;
        }
    }
    return false;
}

void StopBattle() {
    if (s_IsFighting && btl::g_BattleWork != nullptr) {
        s_IsStopped = true;
        btl::g_BattleWork->m_BattleFlags |= btl::BATTLEFLAG_INTERRUPT;
    }
}

void Announce(const Text& text) {
    s_Notices.clear();
    // The window has two lines.
    const std::vector<std::u16string> lines = BreakLines(text);
    for (size_t i = 0; i < lines.size(); i += 2) {
        s_Notices.push_back(i + 1 < lines.size() ? lines[i] + u"\n" + lines[i + 1] : lines[i]);
    }
    btl::BattleWork* work = btl::g_BattleWork;
    if (work == nullptr || work->m_UIManager == nullptr || s_Notices.empty()) {
        return;
    }
    btl::ui::Manager::Work& shown = work->m_UIManager->m_Works[NOTICE_WINDOW];
    if (work->m_SeqStage == btl::BATTLE_STAGE_TURN && shown.m_Frames > 0.0f) {
        // The one that is on makes room at once.
        features::SetText(NOTICE_LABEL, s_Notices.front());
        s_Notices.pop_front();
        shown.m_Frames = shown.m_FramesTotal = 90.0f;
    }
}

bool IsKind(const std::string& kind) { return btl::data::g_UnitFixDataTable.Find(kind.c_str()) != nullptr; }

Text GetKindName(const std::string& kind) {
    const btl::data::UNITFIXDATA* fix = btl::data::g_UnitFixDataTable.Find(kind.c_str());
    const btl::data::UNITDATA* data = fix != nullptr ? btl::data::g_UnitDataTable.Find(fix->m_BasicParam) : nullptr;
    return data != nullptr && data->m_UnitName != nullptr ? Say(std::string("btl_un_") + data->m_UnitName) : Plain("?");
}

std::string GetKindLabel(const std::string& kind) {
    const btl::data::UNITFIXDATA* fix = btl::data::g_UnitFixDataTable.Find(kind.c_str());
    const btl::data::UNITDATA* data = fix != nullptr ? btl::data::g_UnitDataTable.Find(fix->m_BasicParam) : nullptr;
    return data != nullptr && data->m_UnitName != nullptr ? data->m_UnitName : "";
}

bool IsOfKind(const BTLUNIT* unit, const std::string& kind) { return IsUnitOfKind(unit, kind); }

std::string GetLabel(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_UnitData != nullptr && unit->m_UnitData->m_UnitName != nullptr ? unit->m_UnitData->m_UnitName : "";
}

std::vector<BTLUNIT*> GetEnemies(bool all) {
    std::vector<BTLUNIT*> enemies;
    for (s32 id = 0; id < btl::UNIT_MAX; id++) {
        BTLUNIT* unit = FindUnit(id);
        if (IsEnemy(unit) && (all || !btl::IsUnitDead(unit))) {
            enemies.push_back(unit);
        }
    }
    return enemies;
}

bool AddEnemy(const std::string& kind) {
    if (!s_IsFighting || !IsKind(kind)) {
        return false;
    }
    // The first place in the enemies' half that nobody stands near.
    // Not sure: that the models and scripts of a kind the battle did not begin with are always loaded in time.
    f32 place = 0.0f;
    for (f32 x : {150.0f, 110.0f, 70.0f, 30.0f, 170.0f}) {
        bool isFree = true;
        for (const BTLUNIT* enemy : GetEnemies()) {
            const f32 distance = enemy->m_HomePosition.get_x() - x;
            isFree = isFree && (distance > 25.0f || distance < -25.0f);
        }
        if (isFree) {
            place = x;
            break;
        }
    }
    if (place == 0.0f) {
        return false;
    }
    btl::data::ENTRYUNIT entry = {};
    entry.m_Name = kind.c_str();
    entry.m_Alliance = btl::unit::BTL_BELONG_MONSTER;
    entry.m_AttackPhase = btl::seq::UNITMOVEPHASE_MONSTER;
    entry.m_Position = math::Vec3(place, 0.0f, place / 10.0f - 9.0f);
    BTLUNIT* unit = btl::unit::BattleUnitEntry(&entry);
    if (unit == nullptr) {
        return false;
    }
    unit->m_PossessionItem = "ITEM_NULL";
    unit->m_StolenItem = "ITEM_NULL";
    unit->m_MaxHp = std::max(1, unit->m_MaxHp * s_Battle.hp / 100);
    unit->m_BaseMaxHp = unit->m_MaxHp;
    unit->setHp(static_cast<s16>(unit->m_MaxHp));
    unit->m_Fp = unit->m_MaxFp;
    unit->m_MultiItemState = btl::UNIT_MOVE_STATE_NORMAL;
    for (s32& id : btl::g_BattleWork->m_UnitOrder) {
        if (id == -1) {
            id = unit->m_Id;
            break;
        }
    }
    return true;
}

const Area& GetArea(const std::string& name) {
    static std::map<std::string, Area> s_Areas;
    const auto known = s_Areas.find(name);
    if (known != s_Areas.end()) {
        return known->second;
    }
    Area& area = s_Areas[name];
    // The game holds the battles of one area: afterwards those that the framework believes to be loaded come back.
    btl::data::LoadMapDispos(name.c_str());
    std::set<std::string> stages, kinds;
    for (const btl::data::BattleGroupData* group = GetGroups(); group != nullptr && group->name != nullptr; group++) {
        // The Glitz Pit's matches have flags that say no more than that.
        if (!IsOrdinary(*group) && !(name == "tou" && strncmp(group->name, "tou_rank_", 9) == 0)) {
            continue;
        }
        if (stages.insert(group->stageName).second) {
            area.stages.push_back({group->name, group->stageName});
        }
        for (s32 i = 0; i < group->unitNum; i++) {
            if (kinds.insert(group->units[i].kindName).second) {
                area.kinds.push_back(group->units[i].kindName);
            }
        }
    }
    btl::data::LoadMapDispos(s_LoadedArea.c_str());
    return area;
}

// ---------------------------------------------------------------------------------------------------------------------
// Mario
// ---------------------------------------------------------------------------------------------------------------------

void WearBadges(const std::vector<std::string>& badges) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        const bool isWorn = i < static_cast<s32>(badges.size());
        pouch->haveBadges[i] = isWorn ? badges[i] : pouch::ITEM_NULL;
        pouch->equipBadges[i] = pouch->haveBadges[i];
        pouch->newBadge[i] = false;
    }
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
}

void SetItems(const std::vector<std::string>& items) {
    for (s32 i = 0; i < pouch::HAVE_ITEM_COUNT; i++) {
        pouch::g_PouchData->haveItems[i] = i < static_cast<s32>(items.size()) ? items[i] : pouch::ITEM_NULL;
    }
}

void SetPartner(int partner) {
    pouch::g_PouchData->followingParty = partner;
    pouch::g_PouchData->followerPartyId = partner;
}

void SetPoints(int hp, int fp, int starPower, int partnerHp) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const auto set = [](s16* value, int wanted, s32 most) {
        if (wanted >= 0 && wanted <= most) {
            *value = static_cast<s16>(wanted);
        }
    };
    set(&pouch->hp, hp, pouch->maxHp);
    set(&pouch->fp, fp, pouch->maxFp);
    set(&pouch->ap, starPower, pouch->maxAp);
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        set(&pouch->party[i].hp, partnerHp, pouch->party[i].maxHp);
    }
}

Text GetItemName(const std::string& item) {
    const wld::fld::item::ItemData* data = wld::fld::item::GetData(item.c_str());
    return data != nullptr && data->labelName != nullptr ? Say(data->labelName) : Plain("?");
}

void AddCoins(int coins) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->coin = static_cast<s16>(std::max(0, std::min<int>(pouch->coin + coins, pouch::COIN_MAX)));
}

void Wear(const Gear& gear) {
    static const char* const BOOTS[] = {"ITEM_KEY_BOOTS_LV1", "ITEM_KEY_BOOTS_LV2", "ITEM_KEY_BELLOWS"};
    static const char* const HAMMERS[] = {"ITEM_KEY_HAMMER_LV1", "ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3"};
    pouch::PouchData* pouch = pouch::g_PouchData;
    for (int i = 0; i < 3; i++) {
        while (pouch->removeItem(BOOTS[i]) || pouch->removeItem(HAMMERS[i])) {
        }
    }
    for (int i = 0; i < 3; i++) {
        if (i < gear.boots) {
            pouch->getItem(BOOTS[i]);
        }
        if (i < gear.hammer) {
            pouch->getItem(HAMMERS[i]);
        }
    }
    pouch->getBootsLv();
    pouch->getHammerLv();
    pouch->level = static_cast<s16>(gear.level);
    pouch->maxHpBase = static_cast<s16>(gear.hp);
    pouch->maxFpBase = static_cast<s16>(gear.fp);
    pouch->maxBp = static_cast<s16>(gear.bp);
    pouch->starPoint = 0;
    pouch->starStones = static_cast<u16>(gear.stars);
    pouch->maxAp = static_cast<s16>(gear.starPower);
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch->party[i].joined = (gear.partners >> i) & 1;
        pouch->party[i].away = false;
        pouch->party[i].lv = static_cast<s16>(gear.rank);
    }
    WearBadges(gear.badges);
    SetItems(gear.items);
    if (gear.partner >= 0) {
        SetPartner(gear.partner);
    }
    Rest(100);
}

void Rest(int percent) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const auto fill = [percent](s16* value, s32 most) { *value = static_cast<s16>(std::min<s32>(most, *value + most * percent / 100)); };
    fill(&pouch->hp, pouch->maxHp);
    fill(&pouch->fp, pouch->maxFp);
    fill(&pouch->ap, pouch->maxAp);
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        fill(&pouch->party[i].hp, pouch->party[i].maxHp);
    }
}

const Gear& GetLoadout(bool isLate) {
    static const Gear s_Middle = {15, 30, 25, 21, 2, 2, 1, 0x0f, 400, {},
                                  {"ITEM_USE_KINOKO", "ITEM_USE_KINOKO", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_SUPER_KINOKO", "ITEM_USE_HONEY_SYRUP",
                                   "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER", "ITEM_USE_KAMINARI_DOKKAN"},
                                  pouch::PARTY_CHRISTINE, 0xfe};
    static const Gear s_Late = {30, 60, 50, 51, 3, 3, 2, 0xff, 800, {},
                                {"ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_KINKYUU_KINOKO", "ITEM_USE_ROYAL_JELLY",
                                 "ITEM_USE_ROYAL_JELLY", "ITEM_USE_MAPLE_SYRUP", "ITEM_USE_KAMINARI_DOKKAN"},
                                pouch::PARTY_CHRISTINE, 0xfe};
    return isLate ? s_Late : s_Middle;
}

bool IsStoryAt(const char* event) { return pce_HasStoryReached(event); }

void SendHome(int coins, const std::vector<std::string>& items) {
    s_HomeCoins += coins;
    s_HomeItems.insert(s_HomeItems.end(), items.begin(), items.end());
}

// ---------------------------------------------------------------------------------------------------------------------
// Records
// ---------------------------------------------------------------------------------------------------------------------

std::vector<std::string> ReadLines(const std::string& file) {
    std::vector<std::string> lines;
    std::ifstream stream(GetPath(file));
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

bool WriteLines(const std::string& file, const std::vector<std::string>& lines) {
    std::error_code error;
    const std::filesystem::path path = GetPath(file);
    std::filesystem::path part = path;
    part += ".new";
    {
        std::ofstream stream(part, std::ios::binary);
        for (const std::string& line : lines) {
            stream << line << '\n';
        }
        if (!stream.flush()) {
            fprintf(stderr, "[feature] can't write %s\n", file.c_str());
            return false;
        }
    }
    std::filesystem::rename(part, path, error);
    return !error;
}

int GetRecord(const std::string& name, int standard) {
    const auto record = GetRecords().find(name);
    return record != GetRecords().end() ? record->second : standard;
}

void SetRecord(const std::string& name, int value) {
    GetRecords()[name] = value;
    s_AreRecordsNew = true;
}

bool RaiseRecord(const std::string& name, int value) {
    if (value <= GetRecord(name)) {
        return false;
    }
    SetRecord(name, value);
    return true;
}

bool LowerRecord(const std::string& name, int value) {
    if (GetRecords().count(name) != 0 && value >= GetRecord(name)) {
        return false;
    }
    SetRecord(name, value);
    return true;
}

Text Clock(int milliseconds) {
    char text[32];
    snprintf(text, sizeof(text), "%d:%02d.%d", milliseconds / 60000, milliseconds / 1000 % 60, milliseconds / 100 % 10);
    return Plain(text);
}

int GetTime() {
    static const auto s_Start = std::chrono::steady_clock::now();
    return static_cast<int>(pce_GetSteadyMilliseconds(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - s_Start).count()));
}

unsigned GetDay() {
    return static_cast<unsigned>(pce_GetTime() / (24 * 60 * 60));
}

unsigned Mix(unsigned seed) {
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    return seed ^ seed >> 16;
}

ModeEntry::ModeEntry(const char* id, Make make) { GetEntries()[id] = make; }

}  // namespace kit
}  // namespace pce

using namespace pce::kit;
namespace btl = wld::btl;

const char* pce_GetRuleLabel(const char* label) {
    // The board is small: its own texts have about so many letters in a line.
    const size_t width = 16;
    if (!s_IsFighting || s_Battle.ruleText.empty()) {
        return label;
    }
    pce::features::SetText("BATTLE_KIT_BOARD", Wrap(s_Battle.ruleText, width));
    return "BATTLE_KIT_BOARD";
}

void pce_BattleKitFrame() {
    static bool s_IsLoaded = false;
    if (!s_IsLoaded && pce::features::FindText(PAGE_LABEL) != nullptr) {
        s_IsLoaded = true;  // it stays: the modes' scripts call it by its name
        pce::features::LoadScript("battle_kit/kit.as");
    }
    // Not in a battle: writing the file takes long enough to be felt at an action command.
    if (!s_IsFighting) {
        KeepRecords();
    }
    if (!pce::features::IsModeOn()) {
        s_Mode.reset();
        s_IsFighting = false;
        s_HasBattle = false;
        s_Pages.clear();
        PayHome();
        return;
    }
    const btl::BattleWork* work = btl::g_BattleWork;
    if (s_Mode == nullptr || !s_IsFighting || work == nullptr || !work->m_Active || work->m_SeqStage < btl::BATTLE_STAGE_FIRST_ACT ||
        work->m_SeqStage > btl::BATTLE_STAGE_END) {
        return;
    }
    if (work->m_SeqStage != btl::BATTLE_STAGE_END) {
        PrepareEnemies(work->m_SeqStage == btl::BATTLE_STAGE_FIRST_ACT);
    }
    CountFrame();
    if (work->m_SeqStage == btl::BATTLE_STAGE_TURN && !s_IsStopped) {
        ShowNotice();
        if (s_Battle.isPractice && work->m_Escapes[0] + work->m_Escapes[1] > 0) {
            StopBattle();  // whether the escape works or not
            return;
        }
        WatchLatePress();
        s_Mode->Frame();
    }
}

/** Whether the battle was told to stop: nobody has to choose an action any more. */
bool pce_IsBattleStopped() { return s_IsFighting && s_IsStopped; }

const btl::data::BattleGroupData* pce_FindBattleGroup(const char* id) {
    if (const btl::data::BattleGroupData* const linked = pce_FindLinkedGroup(id)) {
        return linked;
    }
    if (const btl::data::BattleGroupData* const cards = pce_FindCardsGroup(id)) {
        return cards;
    }
    if (s_Mode == nullptr || !s_IsFighting || s_Battle.foes.empty() || s_GroupName != id) {
        return nullptr;
    }
    // The stage, the audience and the music are those of a battle of the area.
    const btl::data::BattleGroupData* base = nullptr;
    for (const btl::data::BattleGroupData* group = GetGroups(); group != nullptr && group->name != nullptr; group++) {
        if (s_Battle.stage.empty() ? IsOrdinary(*group) : s_Battle.stage == group->name) {
            base = group;
            break;
        }
    }
    if (base == nullptr) {
        fprintf(stderr, "[feature] no stage for %s\n", id);
        return nullptr;
    }
    std::vector<const char*> kinds;
    for (const Foe& foe : s_Battle.foes) {
        for (int i = 0; i < foe.count && kinds.size() < 5; i++) {
            if (IsKind(foe.kind)) {
                kinds.push_back(foe.kind.c_str());
            }
        }
    }
    if (kinds.empty()) {
        fprintf(stderr, "[feature] no enemies for %s\n", id);
        return nullptr;
    }
    // The two Iron Clefts only come together: the script with which one enters asks for the other, and ends the game without him.
    static const std::string irons[] = {"アイアンシンエモン", "アイアンシンエモン２"};
    for (int i = 0; i < 2; i++) {
        if (std::count(kinds.begin(), kinds.end(), irons[i]) != 0 && std::count(kinds.begin(), kinds.end(), irons[1 - i]) == 0) {
            const auto place = kinds.size() < 5 ? kinds.insert(kinds.end(), nullptr) : kinds[4] == irons[i] ? kinds.begin() : kinds.end() - 1;
            *place = irons[1 - i].c_str();
        }
    }
    // Where the game puts so many enemies: 40 apart, around 90, each a little nearer than the one before.
    const s32 count = static_cast<s32>(kinds.size());
    memset(s_Units, 0, sizeof(s_Units));
    for (s32 i = 0; i < count; i++) {
        const f32 step = static_cast<f32>(2 * i - count + 1) / 2.0f;
        f32 height = 0.0f;
        // One that flies has its height in the battles it is in.
        for (const btl::data::BattleGroupData* group = GetGroups(); group->name != nullptr && height == 0.0f; group++) {
            const auto* units = reinterpret_cast<const btl::data::ENTRYUNIT*>(group->units);
            for (s32 k = 0; k < group->unitNum; k++) {
                if (strcmp(units[k].m_Name, kinds[i]) == 0) {
                    height = units[k].m_Position.get_y();
                    break;
                }
            }
        }
        s_Units[i].m_Name = kinds[i];
        s_Units[i].m_Alliance = btl::unit::BTL_BELONG_MONSTER;
        s_Units[i].m_AttackPhase = btl::seq::UNITMOVEPHASE_MONSTER;
        s_Units[i].m_Position = math::Vec3(90.0f + 40.0f * step, height, 10.0f * step);
    }
    s_Group = *base;
    s_Group.name = s_GroupName.c_str();
    s_Group.unitNum = count;
    s_Group.units = reinterpret_cast<const btl::data::BattleGroupData::Unit*>(s_Units);
    return &s_Group;
}

void pce_BattleKitSetup() {
    if (s_Mode == nullptr || !s_IsFighting) {
        return;
    }
    s_Fallen.clear();
    s_Kinds.clear();
    memset(s_Acts, 0, sizeof(s_Acts));
    s_StarPower = pouch::g_PouchData->ap;
    s_AcrobatResult = 0;
    s_LateFrames = 0;
    s_IsStopped = false;
    s_Prepared.clear();
    s_Notices.clear();
    PrepareEnemies(true);
    s_Mode->Setup();
}

s32 pce_BattleKitDamage(btl::unit::BTLUNIT* attacker, btl::unit::BTLUNIT* target, s32 damage, u32* result) {
    if (s_Mode == nullptr || !s_IsFighting || damage <= 0) {
        return damage;
    }
    if (IsEnemy(attacker) && IsOurs(target)) {
        int extra = s_Battle.extraAttack;
        for (const Foe& foe : s_Battle.foes) {
            if (foe.extraAttack != 0 && IsUnitOfKind(attacker, foe.kind)) {
                extra += foe.extraAttack;
                break;
            }
        }
        damage = std::max(1, damage * s_Battle.attack / 100 + extra);
        s_Mode->Hit(attacker, target);
    } else if (IsOurs(attacker) && IsEnemy(target)) {
        damage = s_Mode->Strike(target, std::max(0, damage - s_Battle.defence));
        s_Result.bestHit = std::max<int>(s_Result.bestHit, damage);
        if (damage == 0) {
            *result = (*result & ~0xffu) | btl::BTL_CODE_DMG_NOTHING;  // as when the enemy's own defence stops it all
        }
    }
    return damage;
}

bool pce_BattleKitSkipsAct(btl::unit::BTLUNIT* unit) { return s_Mode != nullptr && s_IsFighting && s_Mode->SkipsAct(unit); }

void pce_BattleKitGuard(btl::unit::BTLUNIT* unit, s32 result) {
    if (IsOurs(unit) && (result == btl::ac::DFACRESULT_COUNTER || result == btl::ac::DFACRESULT_SUCCESS)) {
        pce::fights::NoteGuard(result == btl::ac::DFACRESULT_COUNTER);
    }
    if (s_Mode == nullptr || !s_IsFighting || !IsOurs(unit)) {
        return;
    }
    const bool isSuperguard = result == btl::ac::DFACRESULT_COUNTER;
    s_Result.superguards += isSuperguard ? 1 : 0;
    s_LateFrames = 0;
    if (isSuperguard || result == btl::ac::DFACRESULT_SUCCESS) {
        s_Mode->Timed(true, isSuperguard, true, true, 0);
    } else if (result == btl::ac::DFACRESULT_FAILED_EARLY) {
        const btl::ACWork* ac = btl::g_BattleWork->m_AC;
        const f32 frames = unit->m_KindId == btl::UNITKIND_MARIO ? ac->m_MarioGuardFrames : ac->m_PartyGuardFrames;
        int offset = 0;
        for (int i = 0; i < btl::AC_GUARD_KEY_HISTORY_MAX && offset == 0; i++) {
            if (ac->m_GuardInput.m_KeyHistory[i] & (btl::BTLPAD_A | btl::BTLPAD_B)) {
                offset = std::max(1, i + 1 - static_cast<int>(frames));
            }
        }
        s_Mode->Timed(true, false, false, offset != 0, -offset);
    } else {
        s_LateFrames = 1;
        s_IsLateGuard = true;
    }
}

void pce_BattleKitTiming() {
    if (s_Mode == nullptr || !s_IsFighting) {
        return;
    }
    const btl::ACWork* ac = btl::g_BattleWork->m_AC;
    s_LateFrames = 0;
    if (ac->m_Result & btl::ac::ACSTATUS_SUCCESS) {
        s_Mode->Timed(false, false, true, true, 0);
    } else if (ac->m_ResultFunc != btl::ac::TimingAResult) {
        s_Mode->Timed(false, false, false, false, 0);
    } else if (ac->m_ResultAC != btl::ac::ACRESULT_FAILED_LATE) {
        // FAILED_EARLY, or NONE for a press still longer ago. The window gets shorter with each success, as in TimingAResult.
        const btl::TimingAEntry* entry = btl::g_TimingATables[ac->m_Difficulty];
        while ((ac->m_TimingFlags & btl::ac::AC_TIMING_FLAG_TIMING_VARIABLE) && entry->count < 99999 && ac->m_ResultCountAC > entry->count) {
            entry++;
        }
        const int window = std::max(0, entry->frames);
        int offset = 0;
        for (int i = window; i < btl::BTL_PAD_HISTORY && offset == 0; i++) {
            if (btl::g_BtlPads[0].m_Trigger[i] & btl::BTLPAD_A) {
                offset = i + 1 - window;
            }
        }
        s_Mode->Timed(false, false, false, offset != 0, -offset);
    } else {
        s_LateFrames = 1;
        s_IsLateGuard = false;
    }
}
