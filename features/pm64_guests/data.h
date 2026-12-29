#pragma once
// Static PM64 guest metadata tables (no copyrighted assets, sprites, text dumps, or audio).
// Sprite indices, message IDs, icon offsets, and scaling math match the PM64 ROM format.

#include <stdint.h>

namespace pce {
namespace pm64_guests {

const int PARTNER_COUNT = 8;  // 1..8
const int SPIRIT_COUNT = 7;
const int BOSS_COUNT = 12;
const int DOJO_COUNT = 5;
const int ENEMY_COUNT = 43;
const int NEWCOMER_COUNT = 7;
const int BADGE_COUNT = 17;
const int FOOD_COUNT = 29;
const int DISH_COUNT = 21;
const int INGREDIENT_COUNT = 8;
const int RECIPE_COUNT = 42;
const int SOUND_ENTRY_COUNT = 16;

struct PartnerInfo {
    int id;               // 1..8
    int ttydHost;         // pouch::PARTY_*
    int worldSprite;      // PM64 NPC sprite index (0..7)
    int battleSprite;     // PM64 NPC sprite index (8..15)
    int unlockBossIndex;  // index into Bosses table (-1: start/partner)
    const char* nameLabel;
    const char* english;
    const char* reunionLabel;
    const char* hostEnglish;
    const char* abilityLabel;
};

struct SpiritInfo {
    int index;         // 0..6
    const char* name;
    const char* moveLabel;
    const char* aboutLabel;
    int battleSprite;  // 24..30
    int spCost;
    uint32_t tint;     // 0xRRGGBBAA
};

struct BossInfo {
    const char* english;
    int nameMsg;          // 0x29
    int tattleMsg;        // 0x1C (-1 if none)
    int sprite;
    int palette;          // -1: own
    int idleAnim;
    int hp;
    int atk;
    int def;
    int homeChapter;      // 0..8
    int bringsPartner1;   // 1..8 or 0
    int bringsPartner2;   // 1..8 or 0
    const char* hostBattle;  // fallback TTYD battle group name
    bool hasEarly;
    int earlyHp;
};

struct DojoInfo {
    const char* english;
    int nameMsg;
    int tattleMsg;
    int sprite;
    int palette;
    int idleAnim;
    int hp;
    int def;
    const char* hostBattle;
    const char* rankLabel;
};

struct EnemyInfo {
    const char* english;
    const char* unitToken;  // lowercase hint for matching TTYD m_UnitName
    int nameMsg;            // 0x29
    int tattleMsg;          // 0x1C
    int sprite;
    int palette;
    int idleAnim;
    int walkAnim;
    int hurtAnim;
    int hp;
    int atk;
    int def;
    int homeChapter;
    bool fly;
    int touchFlags;  // 1=fire, 2=spike, 4=shock
};

struct NewcomerInfo {
    const char* english;
    int nameMsg;
    int sprite;
    int palette;
    int idleAnim;
    int hp;
    int homeChapter;
    const char* ownTattle;
};

struct BadgeInfo {
    const char* id;
    const char* english;
    int moveId;          // its place in PM64's table of moves
    uint32_t iconOffset; // PM64 icon archive offset (32x32 CI4 pair)
    int bp;
    int price;
    int fp;
    const char* desc;
    const char* fxSound; // Attack FX A-E sound name (or nullptr)
};

struct FoodInfo {
    const char* english;
    int pm64Id;
    uint32_t iconOffset;
    int hp;
    int fp;
    int sellValue;
    int buyPrice;
    bool isDish;
    bool isFieldUsable;
};

struct RecipeInfo {
    const char* a;
    const char* b;  // nullptr for 1-ingredient recipe
    int outFoodIndex;
};

struct SoundEntry {
    const char* key;
    const char* pm64Name;
    uint32_t soundId;
    bool isGeneral;
    bool isJump;
    bool isHammer;
};

const PartnerInfo* GetPartnerTable(int* count = nullptr);
const PartnerInfo* GetPartnerInfo(int partnerId);
const SpiritInfo* GetSpiritTable(int* count = nullptr);
const BossInfo* GetBossTable(int* count = nullptr);
const DojoInfo* GetDojoTable(int* count = nullptr);
const EnemyInfo* GetEnemyTable(int* count = nullptr);
const NewcomerInfo* GetNewcomerTable(int* count = nullptr);
const BadgeInfo* GetBadgeTable(int* count = nullptr);
const FoodInfo* GetFoodTable(int* count = nullptr);
const RecipeInfo* GetRecipeTable(int* count = nullptr);
const SoundEntry* GetSoundTable(int* count = nullptr);

/** Exact PM64 -> TTYD chapter scaling curve (hp/atk >= 1 for positive stats). */
int ScaleStat(int value, int homeChapter, int targetChapter, bool isAttack);
/** Approximate chapter depth (0..8) from Mario's level. */
int DepthOfLevel(int level);
/** Matches a TTYD unit's internal name or English display name to a PM64 enemy cousin index (-1 if none). */
int FindEnemyCousin(const char* unitName, const char* englishName, uint32_t pickSeed);

}  // namespace pm64_guests
}  // namespace pce
