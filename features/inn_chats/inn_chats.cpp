// Partner chats at inns: while Mario sleeps, two partners who have joined talk about the chapter the story is in.
//
// The night is a scene of the game's scripts: Mario pays (and the count of his nights goes up), goes to bed, the screen
// goes dark around him, and the scene waits for the end of that fade. With a chat to come, the fade counts as running
// until the last line is said (pce_IsInnChatOn, asked by game/src/script/fade.cpp). Each line is a message of the game's
// own, said by inn_chats.as, which first puts a fade in place of the night's that messages show above.
//
// Each chat comes once for a file; then, now and then, one that was heard comes again.
//
// Before them come the reunions (Paper Cut's list, port/inn_chat_list.h): a partner of Paper Mario 64's who has joined, from
// the linked ROM, with the one whose place he takes. They have numbers of their own from REUNION on.
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "encore/open_world.h"
#include "as/context.h"
#include "as/register.h"
#include "encore/features.h"
#include "encore/inn_chats.h"
#include "encore/steady.h"
#include "fade/fade.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/text_tags.h"
#include "port/inn_chat_list.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "save/data/pouch.h"
#include "save/manager.h"

namespace pce {
namespace inn_chats {
namespace {

using namespace pce::features;

struct Chat {
    s32 chapter, first, second;
    std::vector<s32> speakers;
};
const std::vector<Chat>& GetChats() {
    static const std::vector<Chat> s_Chats = {
#include "chats.inc"
    };
    return s_Chats;
}

const s32 REUNION = 1000;

const char FILE_NAME[] = "inn_chats.txt";
const char LINE_LABEL[] = "INN_CHATS_LINE";
// The game has a scene of its own for this night.
const s32 SPECIAL_NIGHT = 50;
// How often a heard chat comes again when there is no new one: one night in this many.
const s32 REPEAT_ODDS = 4;
const s32 LINE_WIDTH = 32;
// The game counts the nights no further than this.
const s32 NIGHTS_MAX = 100;
// In frames: the screen takes 3 seconds to go dark at an inn, and much less on the way to another room.
const f32 NIGHT_FALL = 60.0f;
// The script has to ask for the first line within this many frames, or the morning comes without a chat.
const s32 SCRIPT_WAIT = 60;

enum State { STATE_NONE, STATE_DARKENING, STATE_TALKING };
State s_State = STATE_NONE;
s32 s_Nights = -1;  // as of the last time Mario could walk
s32 s_Chat = -1, s_Line = 0;
s32 s_Waited = 0;  // frames since the script was told to begin
std::atomic<bool> s_IsOn{false};

// --- the choice --------------------------------------------------------------------------------------------------------

/** The heard ones as lines "FILE CHAT". */
std::string GetHeardLine(s32 chat) { return std::to_string(save::g_Manager->m_Pouch->m_Slot) + " " + std::to_string(chat); }

std::set<std::string> ReadHeard() {
    const std::vector<std::string> lines = ReadLines(FILE_NAME);
    return std::set<std::string>(lines.begin(), lines.end());
}

/** The first night of a file: what was heard in an older one in the same place counts no more. */
void ForgetHeard() {
    std::vector<std::string> kept;
    const std::string start = std::to_string(save::g_Manager->m_Pouch->m_Slot) + " ";
    for (const std::string& line : ReadHeard()) {
        if (line.compare(0, start.size(), start) != 0) {
            kept.push_back(line);
        }
    }
    WriteLines(FILE_NAME, kept);
}

/** The chapter the story is in, 0 before the first: the events are called STG1_00, STG1_07 and so on. */
s32 GetChapter() {
    if (pce_IsOpenWorld()) {
        return pce_GetOpenChapter();
    }
    const char* event = pouch::g_PouchData->gswEvent;
    return strncmp(event, "STG", 3) == 0 && event[3] >= '0' && event[3] <= '8' ? event[3] - '0' : 0;
}

bool Fits(const Chat& chat) {
    const pouch::PouchParty* party = pouch::g_PouchData->party;
    return chat.chapter == GetChapter() && party[chat.first].joined && party[chat.second].joined;
}

/** The first reunion that nobody has heard yet, of two who have both joined; negative: none. */
s32 PickReunion(const std::set<std::string>& heard) {
    if (linked::GetSetting("pm64_reunions", 1, 0, 1) == 0 || !linked::HasPm64Partners()) {
        return -1;
    }
    for (s32 i = 0; portInnReunion(i) != nullptr; i++) {
        const InnChat& chat = *portInnReunion(i);
        if (linked::IsAvailable(PORT_MEMBER_PM64_FIRST + chat.a - INN_CHAT_PM64 - 1) && pouch::g_PouchData->party[chat.b].joined &&
            heard.count(GetHeardLine(REUNION + i)) == 0) {
            return REUNION + i;
        }
    }
    return -1;
}

s32 Pick() {
    static std::mt19937 s_Random{std::random_device{}()};
    static s32 s_Last = -1;
    const std::set<std::string> heard = ReadHeard();
    const s32 reunion = PickReunion(heard);
    if (reunion >= 0 || pce_GetOption("inn_chats.on") == 0) {
        return reunion;
    }
    std::vector<s32> fresh, old;
    for (size_t i = 0; i < GetChats().size(); i++) {
        const s32 chat = static_cast<s32>(i);
        if (Fits(GetChats()[i])) {
            if (heard.count(GetHeardLine(chat)) == 0) {
                fresh.push_back(chat);
            } else if (chat != s_Last) {
                old.push_back(chat);
            }
        }
    }
    if (!fresh.empty()) {
        s_Last = fresh[pce_GetSeed(s_Random()) % fresh.size()];
    } else if (!old.empty() && pce_GetSeed(s_Random()) % REPEAT_ODDS == 0) {
        s_Last = old[pce_GetSeed(s_Random()) % old.size()];
    } else {
        return -1;
    }
    return s_Last;
}

// --- the words ---------------------------------------------------------------------------------------------------------

/** The partner's own name, also while a friend from another game has the place: both may talk to each other. */
std::u16string GetName(s32 partner) { return ToWide(linked::GetName(partner)); }

/** Whether a line may be broken before or after the character by itself, and it is twice as wide as a letter. */
bool IsWide(char16_t c) { return c > 0x2e7f; }

/** Breaks the text into lines that fit into the message window. */
std::u16string Break(const std::u16string& text) {
    std::u16string broken;
    s32 width = 0;
    for (size_t i = 0; i < text.size();) {
        size_t end = i + 1;
        while (!IsWide(text[i]) && text[i] != u' ' && end < text.size() && !IsWide(text[end]) && text[end] != u' ') {
            end++;
        }
        const std::u16string word = text.substr(i, end - i);
        const s32 wordWidth = IsWide(word[0]) ? 2 : static_cast<s32>(word.size());
        // Marks that end a sentence stay with it.
        const bool isMark = std::u16string(u"。、？！」』・…，：ー").find(word[0]) != std::u16string::npos;
        if (width + wordWidth > LINE_WIDTH && width > 0 && !isMark) {
            broken += u'\n';
            width = 0;
        }
        if (width > 0 || (word != u" " && word != u"\u3000")) {
            broken += word;
            width += wordWidth;
        }
        i = end;
    }
    return broken;
}

s32 GetLineCount(s32 chat) {
    if (chat < REUNION) {
        return static_cast<s32>(GetChats()[static_cast<size_t>(chat)].speakers.size());
    }
    s32 count = 0;
    while (count < INN_CHAT_LINES && portInnReunion(chat - REUNION)->lines[count].who != 0) {
        count++;
    }
    return count;
}

std::u16string GetWords(s32 chat, s32 line) {
    const InnChatLine* const reunion = chat >= REUNION ? &portInnReunion(chat - REUNION)->lines[line] : nullptr;
    // (their names first: "{A}" is the first of them here, and a button to the game's text)
    std::string said = reunion != nullptr ? portTrMessage(reunion->text) : "";
    for (s32 partner = 1; reunion != nullptr && partner < PM64_PARTNER_COUNT; partner++) {
        const std::string mark = {'{', static_cast<char>('A' + partner - 1), '}'};
        for (size_t at = said.find(mark); at != std::string::npos; at = said.find(mark)) {
            said.replace(at, mark.size(), portPm64PartnerName(partner));
        }
    }
    std::u16string text = reunion != nullptr ? paper_cut::ToGameText(said.c_str()) : GetText("INN_CHATS_" + std::to_string(chat) + "_" + std::to_string(line));
    for (s32 partner = 1; partner < pouch::PARTY_COUNT; partner++) {
        const std::u16string mark = u"{" + ToWide(std::to_string(partner)) + u"}";
        for (size_t at = text.find(mark); at != std::u16string::npos; at = text.find(mark)) {
            text.replace(at, mark.size(), GetName(partner));
        }
    }
    if (reunion != nullptr) {
        return Break((reunion->who >= INN_CHAT_PM64 ? ToWide(portPm64PartnerName(reunion->who - INN_CHAT_PM64)) : GetName(reunion->who)) + u": " + text);
    }
    const s32 speaker = GetChats()[static_cast<size_t>(chat)].speakers[static_cast<size_t>(line)];
    return Break(GetName(speaker) + u": " + text);
}

/** For the script: the next line is ready under its label. False: the chat is over. */
bool NextLine() {
    as::Context::current()->done();
    if (s_State != STATE_TALKING || s_Line >= GetLineCount(s_Chat)) {
        s_IsOn = false;
        s_State = STATE_NONE;
        return false;
    }
    SetText(LINE_LABEL, GetWords(s_Chat, s_Line));
    s_Line++;
    return true;
}
as::RegisterNamespace s_Namespace("inn_chats");
as::RegisterGlobalFunction s_NextLine("inn_chats", asFUNCTION(NextLine), "bool NextLine()");

// --- the night ---------------------------------------------------------------------------------------------------------

/** A fade that takes over from another keeps the first one's m_Name; what draws it has the right one. */
fade::Fade* GetNight() {
    fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Field);
    fade::FadeSub* shown = fade != nullptr ? fade->getSub() : nullptr;
    return shown != nullptr && strcmp(shown->getFadeName(), "world_link_out") == 0 ? fade : nullptr;
}

/** The player skips the scene: another fade goes over it first. */
bool IsSkipped() {
    fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Skip);
    return fade != nullptr && fade->m_Type == fade::FADE_TYPE_OUT;
}

/** Whether Mario has paid for a night since he could last walk. The Excess Express counts none, and has no chats. */
bool IsNewNight(fade::Fade* night, s32 nights) {
    return nights > s_Nights || (nights >= NIGHTS_MAX && night->getTime() >= NIGHT_FALL &&
                                 strncmp(pouch::g_PouchData->mapName.c_str(), "rsh_", 4) != 0);
}

EachFrame s_Frame([] {
    if (!IsInGame() || IsFieldFree()) {
        s_Nights = IsInGame() ? pouch::g_Switch->getGsw("GSW_EVENT_KINOPIO_HOUSE_COUNT") : -1;
        s_State = STATE_NONE;
        s_IsOn = false;
        return;
    }
    fade::Fade* night = GetNight();
    // Once the talk has begun, the script has another fade in the night's place, so its end says nothing then.
    if ((s_State == STATE_DARKENING && night == nullptr) || (s_State != STATE_NONE && IsSkipped())) {
        s_State = STATE_NONE;
        s_IsOn = false;
    } else if (s_State == STATE_DARKENING && night->isEnd()) {
        s_State = STATE_TALKING;
        s_Line = 0;
        s_Waited = 0;
        pce_RunEvent("say_inn_chat", s_Chat);
    } else if (s_State == STATE_TALKING && s_Line == 0 && ++s_Waited > SCRIPT_WAIT) {
        fprintf(stderr, "[inn_chats] the script does not run\n");
        s_State = STATE_NONE;
        s_IsOn = false;
    } else if (s_State == STATE_NONE && night != nullptr && s_Nights >= 0) {
        const s32 nights = pouch::g_Switch->getGsw("GSW_EVENT_KINOPIO_HOUSE_COUNT");
        if (!IsNewNight(night, nights)) {
            return;
        }
        s_Nights = -1;  // one chat a night
        if (nights == SPECIAL_NIGHT) {
            return;
        }
        if (nights == 1) {
            ForgetHeard();
        }
        s_Chat = Pick();
        if (s_Chat >= 0) {
            std::set<std::string> heard = ReadHeard();
            heard.insert(GetHeardLine(s_Chat));
            WriteLines(FILE_NAME, std::vector<std::string>(heard.begin(), heard.end()));
            fprintf(stderr, "[inn_chats] chat %d\n", s_Chat);
            s_State = STATE_DARKENING;
            s_IsOn = true;
        }
    }
});

/** Who says the line that is up: a partner of this game by his number, 0 for nobody (a friend from Paper Mario 64 among them). */
s32 GetSpeaker() {
    if (s_State != STATE_TALKING || s_Line <= 0 || s_Line > GetLineCount(s_Chat)) {
        return 0;
    }
    const s32 line = s_Line - 1;
    const s32 who = s_Chat >= REUNION ? static_cast<s32>(portInnReunion(s_Chat - REUNION)->lines[line].who)
                                      : static_cast<s32>(GetChats()[static_cast<size_t>(s_Chat)].speakers[static_cast<size_t>(line)]);
    return who > 0 && who < pouch::PARTY_COUNT ? who : 0;
}

/** His face, as the status bar has it, at the upper left of the message. */
const f32 FACE_X = 330.0f, FACE_Y = 690.0f, FACE_SIZE = 120.0f;
hud::Painter s_Painter([](hud::Canvas& canvas) {
    const s32 speaker = s_IsOn ? GetSpeaker() : 0;
    if (speaker == 0) {
        return;
    }
    // (the Yoshi's has his colour: after the partners the layout has his other ones)
    const s32 color = speaker == pouch::PARTY_YOSHI ? pouch::g_PouchData->party[speaker].color : 0;
    char name[40];
    snprintf(name, sizeof(name), "cmn/Unit_Status/Icon_Hp.%02d", static_cast<int>(color > 0 && color < 7 ? 7 + color : speaker));
    canvas.picture(FACE_X - FACE_SIZE * 0.5f, FACE_Y - FACE_SIZE * 0.5f, FACE_SIZE, FACE_SIZE, name);
});

}  // namespace
}  // namespace inn_chats
}  // namespace pce

bool pce_IsInnChatOn() { return pce::inn_chats::s_IsOn; }
