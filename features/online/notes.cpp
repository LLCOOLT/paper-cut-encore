// Paper notes: short messages of set phrases that players leave on the ground for everybody. Asking the relay for them,
// leaving, rating and taking back are Paper Cut's own (port/notes.h); here they lie in the room, open, and are written.
#include <imgui.h>
#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "framework/package.h"
#include "hud/hud.h"
#include "hud/under.h"
#include "mode_kit/kit.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/pointer_place.h"
#include "online.h"
#include "port/notes.h"
#include "port/notes_game.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "settings_ui.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

const f32 NEAR_DISTANCE = 2.0f, SEEN_DISTANCE = 30.0f;
const double HOLD_SECONDS = 0.45;
const int LEAST_SCORE = -3;  // with so many votes against it a note is gone

math::Vec3 GetPlace(const PortNote& note) {
    return math::Vec3(note.x / RELAY_SCALE, note.y / RELAY_SCALE, note.z / RELAY_SCALE);
}

std::u16string GetNoteText(int phrase, int word) {
    char text[160];
    portNoteText(phrase, word, 0, text, sizeof(text));
    return features::ToWide(text);
}
/** The phrase alone, with "..." for the word it takes. */
std::u16string GetPhrase(int phrase) {
    std::string text = portTr(portNotePhrase(phrase));
    const size_t at = text.find("%s");
    if (at != std::string::npos) {
        text.replace(at, 2, "...");
    }
    return features::ToWide(text);
}

void Leave(int phrase, int word) {
    wld::fld::player::Player* const mario = tools::GetMario();
    const std::string map = GetMapName();
    if (mario == nullptr || GetRelayArea(map).empty()) {
        tools::Notify(hud::GetText("ONLINE_NOTE_NOT_HERE"));
        return;
    }
    const math::Vec3 place = mario->m_Position;
    portNotesAdd(GetRelayMap(map).c_str(), static_cast<int>(lroundf(place.get_x() * RELAY_SCALE)),
                 static_cast<int>(lroundf(place.get_y() * RELAY_SCALE)), static_cast<int>(lroundf(place.get_z() * RELAY_SCALE)), phrase,
                 word);
}

/** What the relay said to the last note that was left, rated or taken back. */
void TellAnswer() {
    static int s_Told = 0;
    int serial = 0;
    const char* const answer = portNotesAnswer(&serial);
    if (answer != nullptr && serial != s_Told) {
        s_Told = serial;
        tools::Notify(features::ToWide(portTr(answer)));
    }
}

void OpenNote(const PortNote& note) {
    tools::List list;
    list.text = [note] {
        return hud::GetText("ONLINE_NOTE_TEXT", {GetNoteText(note.phrase, note.word), hud::ToText(note.score)});
    };
    list.rows = [note] {
        std::vector<tools::List::Row> rows;
        if (note.mine) {
            rows.push_back({hud::GetText("ONLINE_NOTE_TAKE"), [note] {
                                portNotesTake(note.map, note.id);
                                tools::CloseLists();
                            }});
            return rows;
        }
        for (const int by : {1, -1}) {
            if (note.rated == 0) {
                rows.push_back({hud::GetText(by > 0 ? "ONLINE_NOTE_GOOD" : "ONLINE_NOTE_BAD"), [note, by] {
                                    portNotesRate(note.map, note.id, by);
                                    tools::CloseLists();
                                }});
            }
        }
        return rows;
    };
    tools::OpenList(list);
}

int s_Phrase = 0, s_Word = 0;  // of the page

// --- The quick wheel: eight common notes round Mario ---
const struct {
    int phrase, word;
} QUICK[] = {
    {12, 0},   // Thank you!
    {3, 3},    // Treasure here!
    {0, 2},    // A boss ahead
    {14, 0},   // Don't give up!
    {1, 18},   // Try the hammer
    {10, 32},  // Be wary of a trap
    {3, 11},   // A shortcut here!
    {13, 0},   // I did it!
};
const int QUICK_COUNT = 8;
const f32 WHEEL_WIDTH = 270.0f, WHEEL_HEIGHT = 190.0f;
const f32 SLOT_WIDTH = 260.0f, SLOT_HEIGHT = 58.0f;
const f32 STICK_REST = 0.4f;

struct Wheel {
    bool isOpen = false;
    bool isHeld = false;  // the button that opened it: letting go leaves the note pointed at
    int chosen = -1;
    int clicks = 0;
};
Wheel s_Wheel;

/** 0 at the top, then round to the right; -1 with the stick at rest. */
int GetSlotAt(f32 x, f32 y) {
    if (x * x + y * y < STICK_REST * STICK_REST) {
        return -1;
    }
    const f32 turn = atan2f(x, y) / (2.0f * static_cast<f32>(M_PI)) + 1.0f;
    return static_cast<int>(turn * QUICK_COUNT + 0.5f) % QUICK_COUNT;
}

/** The middle of a slot in the picture; false while Mario isn't in it. */
bool GetSlotPlace(int slot, hud::Point* place) {
    if (tools::GetMario() == nullptr || !hud::Project(tools::GetMario()->m_Position, place)) {
        return false;
    }
    const f32 roomX = WHEEL_WIDTH + SLOT_WIDTH * 0.5f + 20.0f, roomY = WHEEL_HEIGHT + SLOT_HEIGHT * 0.5f + 20.0f;
    const f32 angle = 2.0f * static_cast<f32>(M_PI) * static_cast<f32>(slot) / QUICK_COUNT;
    place->x = std::clamp(place->x, roomX, hud::WIDTH - roomX) + sinf(angle) * WHEEL_WIDTH;
    place->y = std::clamp(place->y, roomY, hud::HEIGHT - roomY) - cosf(angle) * WHEEL_HEIGHT;
    return true;
}

/** Whether the mouse or a finger was pressed since the last time, and where in the picture. */
bool TakeClick(int* seen, hud::Point* at) {
    const pce::paper_cut::PointerPlace place = pce::paper_cut::GetPointerPlace();
    const bool isNew = place.clicks != *seen;
    *seen = place.clicks;
    at->x = place.x * hud::WIDTH;
    at->y = place.y * hud::HEIGHT;
    return isNew;
}

void OpenWheel() {
    s_Wheel = Wheel();
    s_Wheel.isOpen = s_Wheel.isHeld = true;
    s_Wheel.clicks = pce::paper_cut::GetPointerPlace().clicks;
}

void StepWheel(const Controls& controls) {
    KeepWheel();
    const int pointed = GetSlotAt(controls.leftX, controls.leftY);
    // (the stick back at rest keeps the last one only once the button is let go: then A takes it)
    s_Wheel.chosen = pointed >= 0 || s_Wheel.isHeld ? pointed : s_Wheel.chosen;
    int taken = -1;
    hud::Point click, place;
    if (TakeClick(&s_Wheel.clicks, &click)) {
        for (int slot = 0; slot < QUICK_COUNT; slot++) {
            if (GetSlotPlace(slot, &place) && fabsf(click.x - place.x) < SLOT_WIDTH * 0.5f && fabsf(click.y - place.y) < SLOT_HEIGHT * 0.5f) {
                taken = slot;
            }
        }
    }
    if (s_Wheel.isHeld && !controls.isNoteHeld) {
        s_Wheel.isHeld = false;
        taken = taken >= 0 ? taken : s_Wheel.chosen;
    } else if (!s_Wheel.isHeld && controls.isAPressed) {
        taken = s_Wheel.chosen;
    } else if (controls.isBPressed || (!s_Wheel.isHeld && controls.isNotePressed)) {
        s_Wheel.isOpen = false;
        return;
    }
    if (taken >= 0) {
        s_Wheel.isOpen = false;
        Leave(QUICK[taken].phrase, QUICK[taken].word);
    }
}

void DrawWheel(hud::Canvas& canvas) {
    for (int slot = 0; slot < QUICK_COUNT; slot++) {
        hud::Point place;
        if (!GetSlotPlace(slot, &place)) {
            return;
        }
        const bool isChosen = slot == s_Wheel.chosen;
        const f32 width = isChosen ? SLOT_WIDTH + 24.0f : SLOT_WIDTH, height = isChosen ? SLOT_HEIGHT + 8.0f : SLOT_HEIGHT;
        canvas.window(place.x - width * 0.5f, place.y - height * 0.5f, width, height, isChosen ? 0xffe9a8ff : hud::WHITE);
        hud::TextStyle style;
        style.size = 24.0f;
        style.align = hud::ALIGN_CENTER;
        style.color = hud::INK;
        const std::u16string text = GetNoteText(QUICK[slot].phrase, QUICK[slot].word);
        const f32 room = SLOT_WIDTH - 30.0f, wide = hud::Canvas::Measure(text, style).x;
        style.size = wide > room ? style.size * room / wide : style.size;
        canvas.text(place.x, place.y - style.size * 0.75f, text, style);
    }
}

const size_t MOST_NOTES = 8;  // as in Paper Cut: more would hide the map

/** The notes of this map, those of the players' votes against left out: the best liked ones, this player's own before them. */
std::vector<PortNote> GetNotesHere() {
    std::vector<PortNote> notes;
    const std::string map = GetRelayMap(GetMapName());
    PortNote note;
    for (int i = 0; !map.empty() && portNotesGet(map.c_str(), i, &note); i++) {
        if (note.score > LEAST_SCORE || note.mine) {
            notes.push_back(note);
        }
    }
    std::stable_sort(notes.begin(), notes.end(), [](const PortNote& a, const PortNote& b) { return a.mine != b.mine ? a.mine != 0 : a.score > b.score; });
    notes.resize(std::min(notes.size(), MOST_NOTES));
    return notes;
}

f32 GetDistance(const math::Vec3& a, const math::Vec3& b) {
    const f32 x = a.get_x() - b.get_x(), y = a.get_y() - b.get_y(), z = a.get_z() - b.get_z();
    return sqrtf(x * x + y * y + z * z);
}

/** The one Mario stands at, by its place in `notes`; -1 for none. */
int FindNearNote(const std::vector<PortNote>& notes) {
    wld::fld::player::Player* const mario = tools::GetMario();
    int nearest = -1;
    f32 least = NEAR_DISTANCE;
    for (size_t i = 0; mario != nullptr && i < notes.size(); i++) {
        const f32 distance = GetDistance(GetPlace(notes[i]), mario->m_Position);
        if (distance < least) {
            least = distance;
            nearest = static_cast<int>(i);
        }
    }
    return nearest;
}

/** Whether A has something else to do where Mario stands: someone to talk to, a sign, a door. */
bool HasAccess() {
    const wld::fld::player::PlayerParam* param = wld::fld::player::g_Manager->m_Param.get();
    return !param->m_AccessName.empty() || param->isYAccessWalk();
}

/** The note whose sheet was clicked or tapped; -1 for none. */
int FindClickedNote(const std::vector<PortNote>& notes) {
    static int s_Clicks = 0;
    hud::Point click, place;
    if (!TakeClick(&s_Clicks, &click)) {
        return -1;
    }
    const f32 REACH_X = 45.0f, REACH_Y = 55.0f;  // a finger is broader than the sheet
    for (size_t i = 0; i < notes.size(); i++) {
        if (GetDistance(GetPlace(notes[i]), tools::GetMario()->m_Position) <= SEEN_DISTANCE && hud::Project(GetPlace(notes[i]), &place) &&
            fabsf(click.x - place.x) < REACH_X && fabsf(click.y - (place.y - 29.0f)) < REACH_Y) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

double s_HeldSince = 0.0;

bool s_IsAsked = false;  // on the page, which is drawn beside the game

tools::Task s_Task([] {
    TellAnswer();
    if (s_IsAsked && tools::IsInGame()) {
        s_IsAsked = false;
        Leave(s_Phrase, portNotePhraseTakesWord(s_Phrase) ? s_Word : 0);
    }
    if (!portNotesOn() || !tools::IsFieldFree()) {
        s_HeldSince = 0.0;
        s_Wheel.isOpen = false;
        return;
    }
    const std::string map = GetMapName();
    if (GetRelayArea(map).empty()) {
        return;
    }
    const math::Vec3& at = tools::GetMario()->m_Position;
    portNotesTestAnchor(GetRelayMap(map).c_str(), at.get_x() * RELAY_SCALE, at.get_y() * RELAY_SCALE, at.get_z() * RELAY_SCALE);  // (tests only)
    portNotesWant(GetRelayMap(map).c_str());
    const Controls& controls = GetControls();
    if (s_Wheel.isOpen) {
        StepWheel(controls);
        return;
    }
    const std::vector<PortNote> notes = GetNotesHere();
    const int near = FindNearNote(notes);
    if (const int clicked = FindClickedNote(notes); clicked >= 0) {
        OpenNote(notes[clicked]);
        return;
    }
    if (near >= 0 && portNotesReadByA() && !HasAccess()) {
        KeepA();
        if (controls.isAPressed) {
            OpenNote(notes[near]);
            return;
        }
    }
    if (near >= 0) {
        KeepL();
    }
    if (controls.isNotePressed) {
        s_HeldSince = GetTime();
    }
    if (s_HeldSince == 0.0) {
        return;
    }
    if (controls.isNoteHeld && GetTime() - s_HeldSince >= HOLD_SECONDS) {
        s_HeldSince = 0.0;
        OpenWheel();
    } else if (!controls.isNoteHeld) {
        s_HeldSince = 0.0;
        if (near >= 0) {
            OpenNote(notes[near]);
        }
    }
});

hud::UnderPainter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsFieldCovered()) {
        return;
    }
    if (!portNotesOn() || !tools::IsFieldFree()) {
        return;
    }
    if (s_Wheel.isOpen) {
        DrawWheel(canvas);
        return;
    }
    const math::Vec3 from = tools::GetMario()->m_Position;
    const std::vector<PortNote> notes = GetNotesHere();
    const int near = FindNearNote(notes);
    for (size_t i = 0; i < notes.size(); i++) {
        const PortNote& note = notes[i];
        const f32 distance = GetDistance(GetPlace(note), from);
        hud::Point point;
        if (distance > SEEN_DISTANCE || !hud::Project(GetPlace(note), &point) || point.x < 0.0f || point.x > hud::WIDTH ||
            point.y < 0.0f || point.y > hud::HEIGHT) {
            continue;
        }
        // As in Paper Cut: the game's Vital Paper, smaller when it is far; golden once it is liked, blue for one's own.
        const f32 size = 58.0f * (1.0f - 0.6f * distance / SEEN_DISTANCE), top = point.y - size;
        const hud::Color tint = note.score >= 3 ? 0xffe070ff : note.mine ? 0xb8d8ffff : hud::WHITE;
        canvas.icon(point.x, point.y - size * 0.5f, size, "ITEM_KEY_DAIJISOUNA_KAMI", tint);
        if (static_cast<int>(i) == near) {
            hud::TextStyle style;
            style.size = 28.0f;
            style.align = hud::ALIGN_CENTER;
            style.color = hud::INK;
            canvas.plate(point.x, top - 60.0f, GetNoteText(note.phrase, note.word), style, hud::PAPER);
        }
    }
});

/** Below the setting: the notes of the room that Mario is in, to read, rate and take back without going there. */
void DrawPage(int) {
    if (!portNotesOn() || GetRelayArea(GetMapName()).empty()) {
        return;
    }
    const std::vector<PortNote> notes = GetNotesHere();
    ImGui::Separator();
    // The same choice as in the pause menu, for the mouse.
    if (ImGui::BeginCombo(portTrLabel("Phrase##note"), shared::ToUtf8(GetPhrase(s_Phrase)).c_str())) {
        for (int phrase = 0; phrase < portNotePhraseCount(); phrase++) {
            ImGui::PushID(phrase);
            s_Phrase = ImGui::Selectable(shared::ToUtf8(GetPhrase(phrase)).c_str(), phrase == s_Phrase) ? phrase : s_Phrase;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (portNotePhraseTakesWord(s_Phrase) && ImGui::BeginCombo(portTrLabel("Word##note"), portNoteWordShown(s_Word))) {
        for (int word = 0; word < portNoteWordCount(); word++) {
            ImGui::PushID(word);
            s_Word = portNoteWordOffered(word) && ImGui::Selectable(portNoteWordShown(word), word == s_Word) ? word : s_Word;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(portTrLabel("Leave this note here"))) {
        s_IsAsked = true;
    }
    ImGui::TextUnformatted(portTr("Notes in this room"));
    if (notes.empty()) {
        ImGui::TextDisabled("%s", portTr("None yet."));
    }
    for (const PortNote& note : notes) {
        ImGui::PushID(note.id);
        ImGui::TextWrapped("\"%s\" (%d)", shared::ToUtf8(GetNoteText(note.phrase, note.word)).c_str(), note.score);
        const auto button = [&note](const char* label, int by) {
            ImGui::SameLine();
            if (ImGui::SmallButton(shared::ToUtf8(hud::GetText(label)).c_str())) {
                by == 0 ? portNotesTake(note.map, note.id) : portNotesRate(note.map, note.id, by);
            }
        };
        if (note.mine) {
            button("ONLINE_NOTE_TAKE", 0);
        } else if (note.rated == 0) {
            button("ONLINE_NOTE_GOOD", 1);
            button("ONLINE_NOTE_BAD", -1);
        }
        ImGui::PopID();
    }
}

// --- A note of any phrase and word: the page in the pause menu's Settings tab ---
enum { ID_PHRASE = 1, ID_WORD, ID_LEAVE, ID_OFF };

int GetRows(PortPauseRow* out, int max) {
    if (max < 4) {
        return 0;
    }
    if (!portNotesOn()) {
        out[0] = portPauseRow("Paper notes are off", "Switch them on in the row above.", nullptr, ID_OFF, PORT_PAUSE_ROW_DIM);
        return 1;
    }
    const bool takesWord = portNotePhraseTakesWord(s_Phrase) != 0;
    out[0] = portPauseRow(nullptr, nullptr, nullptr, ID_OFF, PORT_PAUSE_ROW_WRAP);
    snprintf(out[0].text, sizeof(out[0].text), "\"%s\"", shared::ToUtf8(GetNoteText(s_Phrase, s_Word)).c_str());
    out[1] = portPauseRow("Phrase", "Left and right choose the phrase.", nullptr, ID_PHRASE);
    snprintf(out[1].value, sizeof(out[1].value), "%s", shared::ToUtf8(GetPhrase(s_Phrase)).c_str());
    out[2] = portPauseRow("Word", takesWord ? "Left and right choose the word." : "This phrase takes no word.", nullptr, ID_WORD,
                          takesWord ? 0 : PORT_PAUSE_ROW_DIM);
    snprintf(out[2].value, sizeof(out[2].value), "%s", takesWord ? portNoteWordShown(s_Word) : "");
    out[3] = portPauseRow("Leave this note here", "It is left where Mario stands: three of yours a room, ten a day in an area.", nullptr, ID_LEAVE);
    return 4;
}

const char* Choose(int id, int dir) {
    const int step = dir < 0 ? -1 : 1;
    if (id == ID_PHRASE) {
        s_Phrase = (s_Phrase + step + portNotePhraseCount()) % portNotePhraseCount();
    } else if (id == ID_WORD && portNotePhraseTakesWord(s_Phrase)) {
        // (words of parts of the story that aren't reached yet are passed over)
        for (int i = 0; i < portNoteWordCount(); i++) {
            s_Word = (s_Word + step + portNoteWordCount()) % portNoteWordCount();
            if (portNoteWordOffered(s_Word)) {
                break;
            }
        }
    } else if (id == ID_LEAVE && dir == 0) {
        Leave(s_Phrase, portNotePhraseTakesWord(s_Phrase) ? s_Word : 0);
        return "Leaving your note...";
    }
    return nullptr;
}

const PortPauseForm FORM = {"Multiplayer", "Paper notes", GetRows, Choose, 0};

const bool s_IsPageAdded = [] {
    portSettingsSetBelow("paper_notes", DrawPage);
    portPauseAddForm(&FORM);
    return true;
}();

}  // namespace

std::string GetRelayArea(const std::string& map) {
    const std::string name = GetRelayMap(map);
    bool isGood = name.size() > 4 && name.size() <= 17 && name[3] == '_';
    for (size_t i = 0; i < name.size() && isGood; i++) {
        const char c = name[i];
        isGood = i == 3 || (c >= 'a' && c <= 'z') || (i > 3 && ((c >= '0' && c <= '9') || c == '_'));
    }
    return isGood ? name.substr(0, 3) : "";
}

std::string GetRelayMap(const std::string& map) { return map.empty() ? "" : map + "_e"; }

}  // namespace online
}  // namespace pce

namespace {

/** The notes' words (extern/paper_cut/settings/features/notes.cpp) that this game's texts have names for. */
const struct {
    int word, partner;
    const char* label;
} GAME_WORDS[] = {
    {24, pouch::PARTY_CHRISTINE, nullptr}, {25, pouch::PARTY_NOKOTARO, nullptr}, {26, pouch::PARTY_CLOUD, nullptr},
    {27, pouch::PARTY_YOSHI, nullptr},     {28, pouch::PARTY_VIVIAN, nullptr},   {29, pouch::PARTY_BARREL, nullptr},
    {30, pouch::PARTY_CHUCHULINA, nullptr}, {40, 0, "btl_un_gonbaba"},           {41, 0, "btl_un_bunbaba"},
    {42, 0, "btl_un_zonbaba"},             {43, 0, "btl_un_rampell"},            {44, 0, "btl_un_moamoa"},
    {45, 0, "ONLINE_NOTE_SHADOWS"},        {47, 0, "btl_un_cortez"},             {48, 0, "btl_un_batten_leader"},
    {50, 0, "btl_un_kanbu1"},              {51, 0, "btl_un_gesso"},              {52, 0, "btl_un_macho_gance"},
};

}  // namespace

extern "C" const char* portNoteGameWord(int word, int, char* buf, size_t size) {
    for (const auto& one : GAME_WORDS) {
        if (one.word != word || buf == nullptr || size == 0 || (one.label == nullptr && pouch::g_PouchData == nullptr)) {
            continue;
        }
        const std::string name = one.label != nullptr ? pce::modes::GetText(one.label) : pce::modes::GetPartnerName(one.partner);
        if (name.empty() || (one.label != nullptr && name == one.label)) {
            return nullptr;
        }
        snprintf(buf, size, "%s", name.c_str());
        return buf;
    }
    return nullptr;
}
