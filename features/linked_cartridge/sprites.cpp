#include "sprites.h"

#include "cartridge.h"

namespace pce {
namespace cartridge {
namespace {

const uint32_t LIST_END = 0xffffffff;
const size_t MOST_PICTURES = 256, MOST_PALETTES = 64, MOST_ANIMATIONS = 256, MOST_PARTS = 32;
const size_t PALETTE_SIZE = 32;  // 16 colours of 16 bits
const size_t PART_SIZE = 12;

// The head of a sprite.
const size_t HEAD_PICTURES = 0, HEAD_PALETTES = 4, HEAD_ANIMATIONS = 0x10;

/** The high four bits of a command; the others are its number. */
enum Command {
    COMMAND_WAIT = 0x0,
    COMMAND_PICTURE = 0x1,
    COMMAND_JUMP = 0x2,
    COMMAND_MOVE = 0x3,
    COMMAND_TURN = 0x4,
    COMMAND_SCALE = 0x5,
    COMMAND_PALETTE = 0x6,
    COMMAND_LOOP = 0x7,
    COMMAND_PARENT = 0x8,
};
const int NOTHING = 0xfff;
const float FOREVER = 4095.0f;  // a wait of 0
const int MOST_COMMANDS = 1024;  // in one step: a damaged list could go round for ever

int SignedNumber(int number) { return (number & 0x800) != 0 ? number - 0x1000 : number; }

/** The table of the characters' sprites: offsets, one more than there are sprites. Empty when it is damaged. */
View GetTable(const View& section, int* count) {
    const size_t begin = static_cast<size_t>(section.U32(0x18)) + 0x10;
    const size_t end = static_cast<size_t>(section.U32(0x1c)) + 0x10;
    *count = 0;
    if (!section.Has(0, 0x20) || end <= begin) {
        return View();
    }
    const View table = section.Part(begin, end - begin);
    // The first sprite follows the table, so its offset is the table's size.
    const size_t size = table.U32(0);
    if (size < 8 || size > table.size()) {
        return View();
    }
    *count = static_cast<int>(size / 4) - 1;
    return table;
}

}  // namespace

std::vector<uint32_t> Sprite::ReadList(size_t at, size_t most) const {
    const View data(m_Data);
    std::vector<uint32_t> list;
    for (; list.size() < most && data.Has(at, 4) && data.U32(at) != LIST_END; at += 4) {
        list.push_back(data.U32(at));
    }
    return list;
}

bool Sprite::Open(Bytes&& bytes) {
    m_Data = std::move(bytes);
    const View data(m_Data);
    m_Pictures = ReadList(data.U32(HEAD_PICTURES), MOST_PICTURES);
    m_Palettes = ReadList(data.U32(HEAD_PALETTES), MOST_PALETTES);
    m_Animations = ReadList(HEAD_ANIMATIONS, MOST_ANIMATIONS);
    bool fits = data.Has(0, HEAD_ANIMATIONS + 4) && !m_Pictures.empty() && !m_Palettes.empty();
    for (uint32_t picture : m_Pictures) {
        fits = fits && data.Has(picture, 8);
    }
    for (uint32_t palette : m_Palettes) {
        fits = fits && data.Has(palette, PALETTE_SIZE);
    }
    if (!fits) {
        *this = Sprite();
    }
    return fits;
}

bool Sprite::GetPicture(int index, int palette, Picture* out) const {
    if (index < 0 || index >= GetPictureCount()) {
        return false;
    }
    const View data(m_Data);
    const size_t head = m_Pictures[index];
    const int width = data.U8(head + 4), height = data.U8(head + 5);
    if (palette < 0 || palette >= GetPaletteCount()) {
        palette = data.U8(head + 6);
    }
    const size_t count = static_cast<size_t>(width) * height;
    const View indices = data.Part(data.U32(head), (count + 1) / 2);
    if (count == 0 || palette >= GetPaletteCount() || indices.size() == 0) {
        return false;
    }
    out->width = width;
    out->height = height;
    out->pixels.resize(count * 4);
    for (size_t i = 0; i < count; i++) {
        const int index4 = i % 2 == 0 ? indices.U8(i / 2) >> 4 : indices.U8(i / 2) & 15;
        const int colour = data.U16(m_Palettes[palette] + index4 * 2);  // five bits each, and one for opaque
        uint8_t* pixel = &out->pixels[i * 4];
        pixel[0] = static_cast<uint8_t>((colour >> 11 & 31) * 255 / 31);
        pixel[1] = static_cast<uint8_t>((colour >> 6 & 31) * 255 / 31);
        pixel[2] = static_cast<uint8_t>((colour >> 1 & 31) * 255 / 31);
        pixel[3] = (colour & 1) != 0 ? 255 : 0;
    }
    return true;
}

std::vector<Sprite::Part> Sprite::GetParts(int animation) const {
    std::vector<Part> parts;
    if (animation < 0 || animation >= GetAnimationCount()) {
        return parts;
    }
    const View data(m_Data);
    for (uint32_t at : ReadList(m_Animations[animation], MOST_PARTS)) {
        // A damaged part stays in the list, without commands: the others name their parents by number.
        Part part = {data.Has(at, PART_SIZE) ? data.Part(data.U32(at), data.U16(at + 4)) : View(), data.S16(at + 6),
                     data.S16(at + 8), data.S16(at + 10)};
        parts.push_back(part);
    }
    return parts;
}

int GetSpriteCount(const View& section) {
    int count;
    GetTable(section, &count);
    return count;
}

bool OpenSprite(const View& section, int index, Sprite* out) {
    int count;
    const View table = GetTable(section, &count);
    if (index < 0 || index >= count) {
        return false;
    }
    const size_t begin = table.U32(index * 4), end = table.U32(index * 4 + 4);
    Bytes data;
    return end > begin && Unpack(table.Part(begin, end - begin), &data) && out->Open(std::move(data));
}

void AnimationPlayer::Start(const Sprite* sprite, int animation) {
    m_States.clear();
    if (sprite != nullptr) {
        for (const Sprite::Part& part : sprite->GetParts(animation)) {
            State state;
            state.source = part;
            m_States.push_back(state);
        }
    }
    m_Shown.assign(m_States.size(), Part());
    Step(0);
}

void AnimationPlayer::StepPart(State* state, Part* shown, float frames) {
    const View& commands = state->source.commands;
    const size_t count = commands.size() / 2;
    if (count == 0) {
        return;
    }
    state->wait -= frames;
    float offset[3] = {}, turn[3] = {}, scale[3] = {1, 1, 1};
    bool moved = false, turned = false, scaled = false;
    for (int done = 0; state->wait <= 0 && done < MOST_COMMANDS; done++) {
        if (state->at >= count) {
            state->at = 0;
        }
        const size_t at = state->at++;
        const auto Next = [&](size_t i) { return static_cast<float>(commands.S16((at + i) * 2)); };
        const int number = commands.U16(at * 2) & 0xfff;
        switch (commands.U16(at * 2) >> 12) {
        case COMMAND_WAIT:
            state->wait = number != 0 ? static_cast<float>(number) : FOREVER;
            // What is not set again before the next wait goes back to rest.
            for (int i = 0; i < 3; i++) {
                state->offset[i] = 0;
            }
            shown->turnX = shown->turnY = shown->turnZ = 0;
            shown->scaleX = shown->scaleY = shown->scaleZ = 1;
            break;
        case COMMAND_PICTURE:
            shown->picture = number == NOTHING ? -1 : number;
            shown->palette = -1;
            break;
        case COMMAND_JUMP:
            state->at = static_cast<size_t>(number);
            break;
        case COMMAND_MOVE:
            if ((number & 15) > 1) {  // has no numbers behind it
                break;
            }
            for (int i = 0; i < 3; i++) {
                offset[i] = Next(i + 1);
            }
            moved = true;
            state->at += 3;
            break;
        case COMMAND_TURN:
            turn[0] = static_cast<float>(SignedNumber(number));
            turn[1] = Next(1);
            turn[2] = Next(2);
            turned = true;
            state->at += 2;
            break;
        case COMMAND_SCALE: {
            const float factor = Next(1) / 100.0f;
            for (int i = 0; i < 3; i++) {
                if ((number & 15) == 0 || (number & 15) == i + 1) {
                    scale[i] = factor;
                }
            }
            scaled = true;
            state->at += 1;
            break;
        }
        case COMMAND_PALETTE:
            shown->palette = number == NOTHING ? -1 : number;
            break;
        case COMMAND_LOOP:  // so many times back to a command
            if (state->loops == 0) {
                state->loops = static_cast<int>(Next(1));
            } else {
                state->loops--;
            }
            state->at = state->loops > 0 ? static_cast<size_t>(number) : at + 2;
            break;
        case COMMAND_PARENT:
            if ((number & 0xf00) == 0x100) {
                state->parent = number & 0xff;
            }
            break;
        default:  // not a command: the list is damaged
            state->at = 0;
            state->wait = 1;
            break;
        }
    }
    if (state->wait <= 0) {
        state->wait = 1;  // a list without a wait
    }
    if (moved) {
        for (int i = 0; i < 3; i++) {
            state->offset[i] = offset[i];
        }
    }
    if (turned) {
        shown->turnX = turn[0];
        shown->turnY = turn[1];
        shown->turnZ = turn[2];
    }
    if (scaled) {
        shown->scaleX = scale[0];
        shown->scaleY = scale[1];
        shown->scaleZ = scale[2];
    }
}

void AnimationPlayer::Step(float frames) {
    for (size_t i = 0; i < m_States.size(); i++) {
        StepPart(&m_States[i], &m_Shown[i], frames);
    }
    // In the order of the list: a part before its parent follows the parent's place of the last step.
    for (size_t i = 0; i < m_States.size(); i++) {
        State& state = m_States[i];
        const bool follows = state.parent >= 0 && static_cast<size_t>(state.parent) < m_States.size();
        for (int k = 0; k < 3; k++) {
            state.place[k] = state.offset[k] + (follows ? m_States[state.parent].place[k] : 0);
        }
        m_Shown[i].x = state.place[0] + state.source.x;
        m_Shown[i].y = state.place[1] + state.source.y;
        m_Shown[i].z = state.place[2] + state.source.z;
    }
}

}  // namespace cartridge
}  // namespace pce
