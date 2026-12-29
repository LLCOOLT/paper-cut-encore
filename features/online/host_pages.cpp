// Two pages of the host's game on the screens of those who play in it or watch it: the name entry, and the ranking at the Pianta
// Parlor's board. As in Paper Cut (docs/STATE_SYNC.md) the host's game says what stands there as it changes, and the guest's shows it
// with the game's own window. The buttons of whoever works them reach the host's game by his seat (paper_cut/online_seats.cpp).
//
// The ranking is a layout that a script fills. What the script does to it is told step by step, by the names of its natives.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "encore/online_lists.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "math/vector.h"
#include "mode_kit/kit.h"
#include "online.h"
#include "paper_cut/online_seats.h"
#include "tool_kit/tools.h"
#include "ui/hud/items.h"
#include "ui/manager.h"

namespace pce {
namespace online {
namespace {

using namespace ::ui::hud;

enum Page : u8 {
    PAGE_KEYBOARD = 1,
    PAGE_LAYOUT,
};
const char* const LAYOUTS[] = {"Game_Ranking"};
const double AGAIN_SECONDS = 2.0, LOST_SECONDS = 6.0;
const int MAX_STEPS = 200, MAX_CHANNEL = 8;
/** The names of this file's windows among the game's: an address alone may belong to another one by now. */
const char KEYBOARD_NAME[] = "room's name entry", LAYOUT_NAME[] = "room's layout";

struct Step {
    u8 act = 0;
    std::string a, b, c;
    s32 numbers[3] = {}, count = 0;
    f32 place[3] = {};
};

// The host.
const Model* s_Told = nullptr;  // the layout that is told of
Writer s_Steps;
int s_StepCount = 0;
u32 s_Serial = 0;

// A guest.
Keyboard* s_Keyboard = nullptr;
pce_KeyboardState s_Letters;
bool s_IsKeyboardOpen = false;
double s_KeyboardAt = -100.0;
Model* s_Layout = nullptr;
std::string s_LayoutFile;
u32 s_LayoutSerial = 0;
std::vector<Step> s_Waiting;  // steps for a layout that is still loading

/** Whether the game still has this window: leaving the field for the title takes them all. */
bool IsAlive(const Item* item, const char* name) {
    if (item == nullptr || ::ui::g_Manager == nullptr) {
        return false;
    }
    for (const Item& one : ::ui::g_Manager->m_Items) {
        if (&one == item) {
            return name == nullptr || one.m_Name == name;
        }
    }
    return false;
}

bool IsTold(const std::string& file) {
    return std::any_of(std::begin(LAYOUTS), std::end(LAYOUTS), [&file](const char* one) { return file == one; });
}

void SendSteps() {
    if (s_StepCount == 0) {
        return;
    }
    Writer writer;
    writer.put(PAGE_LAYOUT).put(s_Serial).put<u8>(static_cast<u8>(s_StepCount));
    writer.bytes.insert(writer.bytes.end(), s_Steps.bytes.begin(), s_Steps.bytes.end());
    GetRoom().send(MESSAGE_PAGE, writer.bytes, EVERYONE, true);
    s_Steps = Writer();
    s_StepCount = 0;
}

void AddStep(const pce_ModelStep& step) {
    s_Steps.put<u8>(step.act).text(step.a).text(step.b).text(step.c).put(step.x).put(step.y).put(step.z).put(step.count).put(step.place);
    if (++s_StepCount >= MAX_STEPS) {
        SendSteps();
    }
}

void PackKey(Writer& writer, const pce_KeyText& key) {
    writer.put<u8>(static_cast<u8>(key.length));
    for (s32 i = 0; i < key.length; i++) {
        writer.put(key.text[i]);
    }
}

pce_KeyText ReadKey(Reader& reader) {
    pce_KeyText key;
    const s32 length = reader.get<u8>();
    reader.isGood = reader.isGood && length <= PCE_KEY_LENGTH;
    for (s32 i = 0; i < length && reader.isGood; i++) {
        key.text[i] = reader.get<u16>();
    }
    key.length = reader.isGood ? length : 0;
    return key;
}

void TellKeyboard() {
    static Bytes s_ToldBytes;
    static double s_ToldAt = 0.0;
    pce_KeyboardState state;
    const bool isOpen = ::ui::g_Manager != nullptr && pce_ReadKeyboard(::ui::g_Manager->m_Keyboard, &state);
    if (!isOpen && s_ToldBytes.empty()) {
        return;
    }
    Writer writer;
    writer.put(PAGE_KEYBOARD).put<u8>(isOpen);
    if (isOpen) {
        writer.put(state.type).put(state.decisionDir).put(state.slot).put<u8>(state.isConfirming);
        PackKey(writer, state.cursor);
        for (const pce_KeyText& key : state.keys) {
            PackKey(writer, key);
        }
    }
    if (writer.bytes != s_ToldBytes || GetTime() - s_ToldAt > AGAIN_SECONDS) {
        GetRoom().send(MESSAGE_PAGE, writer.bytes, EVERYONE, true);
        s_ToldBytes = isOpen ? writer.bytes : Bytes();
        s_ToldAt = GetTime();
    }
}

void TakeKeyboard(Reader& reader) {
    const bool isOpen = reader.get<u8>() != 0;
    pce_KeyboardState state;
    if (isOpen) {
        state.type = reader.get<s32>();
        state.decisionDir = reader.get<u32>();
        state.slot = reader.get<s32>();
        state.isConfirming = reader.get<u8>() != 0;
        state.cursor = ReadKey(reader);
        for (pce_KeyText& key : state.keys) {
            key = ReadKey(reader);
        }
    }
    if (reader.isGood) {
        s_IsKeyboardOpen = isOpen;
        s_Letters = state;
        s_KeyboardAt = GetTime();
    }
}

void TakeLayout(Reader& reader) {
    const u32 serial = reader.get<u32>();
    const int count = reader.get<u8>();
    std::vector<Step> steps;
    for (int i = 0; i < count && reader.isGood; i++) {
        Step step;
        step.act = reader.get<u8>();
        step.a = reader.text();
        step.b = reader.text();
        step.c = reader.text();
        for (s32& number : step.numbers) {
            number = reader.get<s32>();
        }
        step.count = std::clamp<s32>(reader.get<s32>(), 0, 3);
        for (f32& value : step.place) {
            value = reader.get<f32>();
        }
        steps.push_back(step);
    }
    if (!reader.isGood) {
        return;
    }
    for (const Step& step : steps) {
        if (step.act == PCE_MODEL_CREATE && IsTold(step.a)) {
            s_LayoutFile = step.a;
            s_LayoutSerial = serial;
            s_Waiting.clear();
        } else if (step.act == PCE_MODEL_CLOSE && serial == s_LayoutSerial) {
            s_LayoutFile.clear();
        } else if (serial == s_LayoutSerial && !s_LayoutFile.empty() && s_Waiting.size() < 2000) {
            s_Waiting.push_back(step);
        }
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u8 page = reader.get<u8>();
    if (message.from != 0 || GetRoom().isHost()) {
        return;
    }
    if (page == PAGE_KEYBOARD) {
        TakeKeyboard(reader);
    } else if (page == PAGE_LAYOUT) {
        TakeLayout(reader);
    }
}

/** What the script's native does. Parts and texts that this game's layout doesn't have are left out. */
void Apply(Model* model, const Step& step) {
    ::ui::Layer& layer = model->m_Layer;
    const bool isPart = !step.a.empty() && step.act != PCE_MODEL_NAME;
    ::ui::BindModel* const target = isPart ? layer.findPartModel(step.a.c_str()) : layer.m_Model;
    const s32 channel = step.numbers[0];
    if (target == nullptr) {
        return;
    }
    switch (step.act) {
    case PCE_MODEL_VISIBLE:
        model->m_Visible = step.numbers[0] != 0;
        break;
    case PCE_MODEL_POS:
        target->m_Translate = math::Vec3(step.place[0], step.place[1], step.place[2])._v;
        break;
    case PCE_MODEL_SCALE:
        target->m_Scale = math::Vec3(step.place[0], step.place[1], step.place[2])._v;
        break;
    case PCE_MODEL_LOCATOR:
        target->m_Obj->m_Locators->createLocator(step.b.c_str());
        break;
    case PCE_MODEL_ANIME:
        if (channel < 0 || channel >= MAX_CHANNEL) {
            break;
        }
        model->m_Visible = true;
        if (isPart) {
            layer.playPartAnim(step.a.c_str(), step.b.c_str(), channel, step.numbers[1] != 0, false, false);
        } else {
            layer.playAnim(step.b.c_str(), channel, step.numbers[1] != 0, false, false);
        }
        break;
    case PCE_MODEL_SPEED:
    case PCE_MODEL_FRAME: {
        const auto& anims = target->m_Obj->m_AnimSet->m_Anims;
        ::gfx::ModelAnim* const anim = channel >= 0 && channel < static_cast<s32>(anims.size()) ? anims[channel].get() : nullptr;
        if (anim == nullptr) {
            break;
        }
        if (step.act == PCE_MODEL_SPEED) {
            anim->m_Speed = step.place[0];
        } else if (isPart) {
            layer.setPartAnimFrame(step.a.c_str(), channel, step.place[0]);
        } else {
            layer.setAnimFrame(channel, step.place[0]);
        }
        break;
    }
    case PCE_MODEL_TEXT:
    case PCE_MODEL_NAME: {
        if (features::FindText(step.c.c_str()) == nullptr || (isPart ? layer.findUI(step.a.c_str(), step.b.c_str()) : layer.findUI(step.b.c_str())) == nullptr) {
            break;
        }
        const s32(&values)[3] = step.numbers;
        if (step.act == PCE_MODEL_NAME) {
            model->setText(step.b.c_str(), step.c.c_str(), step.a.c_str(), values[0]);
        } else if (isPart) {
            model->setBindText(step.a.c_str(), step.b.c_str(), step.c.c_str(), values[0], values[1], values[2]);
        } else if (step.count == 0) {
            model->setText(step.b.c_str(), step.c.c_str());
        } else {
            model->setText(step.b.c_str(), step.c.c_str(), values[0], values[1], values[2]);
        }
        break;
    }
    default:
        break;
    }
}

void ShowKeyboard(bool isWanted) {
    const bool isAlive = IsAlive(s_Keyboard, KEYBOARD_NAME);
    if (!isWanted || !isAlive) {
        if (s_Keyboard != nullptr) {
            pce_SetKeyboardCopy(nullptr);
            if (isAlive) {
                s_Keyboard->close();
            }
            s_Keyboard = nullptr;
        }
        if (!isWanted) {
            return;
        }
        s_Keyboard = new Keyboard(::ui::g_Manager);
        s_Keyboard->m_Name = KEYBOARD_NAME;
        s_Keyboard->m_CloseOnMapChange = true;
        s_Keyboard->m_Type = std::clamp<s32>(s_Letters.type, KEYBOARD_TYPE_KEY_LOCKED, KEYBOARD_TYPE_OTHER);
        ::ui::g_Manager->m_Items.push_back(*s_Keyboard);
        pce_SetKeyboardCopy(s_Keyboard);
    }
    pce_ShowKeyboard(s_Letters);
}

void ShowLayout(bool isWanted) {
    static u32 s_ShownSerial = 0;
    const bool isAlive = IsAlive(s_Layout, LAYOUT_NAME);
    if (s_Layout != nullptr && (!isWanted || !isAlive || s_ShownSerial != s_LayoutSerial)) {
        if (isAlive) {
            s_Layout->close();
        }
        s_Layout = nullptr;
        if (!isAlive) {
            s_LayoutFile.clear();
        }
    }
    if (!isWanted || s_LayoutFile.empty()) {
        return;
    }
    if (s_Layout == nullptr) {
        s_Layout = new Model(::ui::g_Manager);
        s_Layout->setup(s_LayoutFile.c_str(), false);
        s_Layout->m_Name = LAYOUT_NAME;
        ::ui::g_Manager->m_Items.push_back(*s_Layout);
        s_ShownSerial = s_LayoutSerial;
    }
    if (s_Layout->prepare()) {
        for (const Step& step : s_Waiting) {
            Apply(s_Layout, step);
        }
        s_Waiting.clear();
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_PAGE, Take);
        return true;
    }();
    (void)s_IsListening;
    if (GetRoom().isHost() && HasRiders() && tools::IsInGame()) {
        TellKeyboard();
        if (s_Told != nullptr && !IsAlive(s_Told, nullptr)) {
            // (the map was left with the layout open: no script closed it)
            AddStep({PCE_MODEL_CLOSE});
            s_Told = nullptr;
        }
        SendSteps();
    } else {
        s_Told = nullptr;
        s_Steps = Writer();
        s_StepCount = 0;
    }
    if (::ui::g_Manager == nullptr) {
        return;
    }
    const bool isShown = IsRiding() && tools::IsInGame() && !tools::IsInBattle();
    ShowKeyboard(isShown && s_IsKeyboardOpen && GetTime() - s_KeyboardAt < LOST_SECONDS);
    ShowLayout(isShown && !s_LayoutFile.empty());
    if (!IsRiding()) {
        s_LayoutFile.clear();
        s_IsKeyboardOpen = false;
    }
});

}  // namespace
}  // namespace online
}  // namespace pce

void pce_TellModel(ui::hud::Model* model, const pce_ModelStep& step) {
    using namespace pce::online;
    if (step.act == PCE_MODEL_CREATE && GetRoom().isHost() && HasRiders() && IsTold(step.a)) {
        s_Told = model;
        s_Serial++;
    }
    if (model == nullptr || model != s_Told) {
        return;
    }
    AddStep(step);
    if (step.act == PCE_MODEL_CLOSE) {
        s_Told = nullptr;
    }
}
