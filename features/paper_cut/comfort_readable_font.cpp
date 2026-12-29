// Readable text (Settings > Accessibility): the game's messages in Atkinson Hyperlegible. The game draws them with a font of
// pictures, and one font of outlines beside it; here the readable one, of outlines too, is asked for each letter first, and
// what it hasn't (Japanese, the button pictures) comes from the game's own. The letters of titles are drawn ones and stay.
#include <algorithm>

#include "font/font_file.h"
#include "font/manager.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "mem/manager.h"
#include "comfort_setting.h"
#include "outline_font.h"

extern "C" const unsigned char* portReadableFontData(int bold, unsigned int* size);  // readable_font.cpp

namespace {

const pce::paper_cut::Setting s_IsOn("readable_font");

const s32 GAME_SIZE = 50;  // at which the game's own letters were drawn into their pictures
const s32 SMALLEST = 36, LARGEST = 58;

/** The SDK's font of outlines, with the room behind it that font::ScalableFontFile gives it as members of its own. */
struct OutlineFont {
    nn::font::TextureCache cache;
    alignas(16) nn::font::ScalableFont font;
    u8 rest[sizeof(font::ScalableFontFile) - offsetof(font::ScalableFontFile, m_UsesLanguageFont)];
};

void* Allocate(size_t size, size_t alignment, void*) { return mem::g_Manager->Alloc(size, alignment, 0); }

bool AddTexture(nn::gfx::DescriptorSlot* slot, const nn::gfx::TTextureView<nn::gfx::DefaultApi>& view, void*) {
    gfx::Manager* const manager = gfx::g_Manager;
    s32 index;
    {
        std::lock_guard<nn::os::Mutex> lock(manager->m_DescriptorMutex);
        index = manager->m_TextureSlotBits.acquire(manager->m_TextureSlotBase);
    }
    nn::gfx::DescriptorPool& pool = manager->m_TexturePool;
    pool.BeginUpdate();
    pool.SetTextureView(index, &view);
    pool.EndUpdate();
    pool.GetDescriptorSlot(slot, index);
    return true;
}

void SetSize(OutlineFont* readable, s32 size) {
    nn::font::ScalableFont::InitializeArg arg;
    arg.SetDefault();
    arg.textureCache = &readable->cache;
    arg.fontSize = size;
    readable->font.Initialize(arg);
}

int GetWidth(const nn::font::Font& font) {
    int width = 0;
    for (const char* letter = "etaoinshrdlucmfwypvbgk ETAOINS"; *letter != '\0'; letter++) {
        width += font.GetCharWidth(static_cast<u32>(*letter));
    }
    return width;
}

}  // namespace

nn::font::Font* pce::paper_cut::MakeOutlineFont(const unsigned char* data, unsigned int size, const nn::font::Font& own) {
    if (data == nullptr || size == 0) {
        return nullptr;
    }
    // Kept until the program ends, as the game's fonts are.
    OutlineFont* const readable = new OutlineFont();
    nn::font::TextureCache::InitArg* const arg = new nn::font::TextureCache::InitArg();
    arg->SetDefault();
    arg->allocate = Allocate;
    arg->threadCount = 1;
    arg->fontData[0] = const_cast<unsigned char*>(data);
    arg->fontDataSize[0] = size;
    arg->characterSet[0] = nn::font::TextureCache::InitArg::CHARACTER_SET_WESTERN;
    arg->fontFormat[0] = nn::font::TextureCache::InitArg::FONT_FORMAT_TTF;
    const bool isMade = readable->cache.Initialize(gfx::g_Manager->getDevice(), arg, nullptr, 0, 0);
    delete arg;
    if (!isMade) {
        return nullptr;
    }
    readable->cache.RegisterTextureViewToDescriptorPool(AddTexture, nullptr);
    SetSize(readable, GAME_SIZE);
    const int width = GetWidth(readable->font), ownWidth = GetWidth(own);
    if (width > 0 && ownWidth > 0) {
        SetSize(readable, std::clamp(GAME_SIZE * ownWidth / width, SMALLEST, LARGEST));
    }
    return &readable->font;
}

namespace {

void Update() {
    static bool s_IsShown = false, s_IsTried = false;
    static nn::font::Font* s_Font = nullptr;
    font::Manager* const fonts = font::g_Manager;
    if (fonts == nullptr || !fonts->m_IsReady || s_IsOn.IsOn() == s_IsShown) {
        return;
    }
    nn::font::Font* const own = fonts->m_Files[0]->getFont();
    if (!s_IsTried) {
        s_IsTried = true;
        unsigned int size = 0;
        const unsigned char* const data = portReadableFontData(0, &size);
        s_Font = pce::paper_cut::MakeOutlineFont(data, size, *own);
    }
    s_IsShown = s_IsOn.IsOn();
    if (s_Font == nullptr) {
        return;
    }
    // Ours before the game's; the game's font of button pictures stays before both.
    static nn::font::PairFont s_Pair;
    s_Pair.SetFont(s_Font, own);
    fonts->pairFont(0).SetFont(fonts->m_Files[7]->getFont(), s_IsShown ? static_cast<nn::font::Font*>(&s_Pair) : own);
}

pce::features::EachFrame s_Frame(Update);

}  // namespace
