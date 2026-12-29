/* Your Paper Mario 64 save's badges (core/include/port/pm64_gift.h): the save's badge list read once, and one bit kept
 * for each of Rowf's. How they reach the file in play is the game's own (Rowf's parcel: port/src/common/pm64_gift_pc.c). */
#include "port/pm64_gift.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/pm64_rom_id.h"
#include "port/pm64_save.h"
#include "port/settings.h"
#include <stdio.h>
#include <string.h>

/* Paper Mario 64's save block: its magic, then at 0x40 the player's data, whose level is at 0x09 and whose badges
 * list (128 item ids, big-endian) at 0xB4 */
#define SAVE_PLAYER 0x40
#define PLAYER_LEVEL 0x09
#define PLAYER_BADGES 0xB4
#define BADGES_OWNED 128
#define GIFT_BADGES PORT_PM64_GIFT_BADGES

int portPm64GiftOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("pm64_save_gift", 0, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

static int* owned(void) {
    static int* sOwned;
    static int sNone;
    if (sOwned == NULL) {
        sOwned = portSettingsDeclare("achievements_pm64_save_badges", 0, 0, (1 << GIFT_BADGES) - 1);
    }
    return sOwned != NULL ? sOwned : &sNone; /* (never NULL: a read of none, a write kept nowhere) */
}

/* the save's byte q in the byte order whose swap is s (pm64_rom_id.c's map: data[q ^ s]) */
static unsigned byteAt(const uint8_t* data, size_t q, size_t s) {
    return data[q ^ s];
}

int portPm64GiftScan(const uint8_t* data, size_t size) {
    static const char kMagic[] = PM64_SAVE_MAGIC;
    static const size_t kSwap[3] = {0, 1, 3};
    const size_t len = sizeof(kMagic) - 1;
    const size_t whole = size & ~(size_t)3;
    unsigned mask = 0;
    int o, blocks = 0, n = 0, b;
    if (portPm64Linked() == PM64_NONE) {
        printf("[pm64] save: its badges need the ROM linked to be read\n");
        fflush(stdout);
        return -1;
    }
    for (o = 0; o < 3 && data != NULL; o++) {
        const size_t s = kSwap[o];
        size_t p, k;
        for (p = 0; p + SAVE_PLAYER + PLAYER_BADGES + BADGES_OWNED * 2 <= whole; p += 4) {
            const size_t list = p + SAVE_PLAYER + PLAYER_BADGES;
            unsigned level;
            int i;
            for (k = 0; k < len && byteAt(data, p + k, s) == (uint8_t)kMagic[k]; k++) {
            }
            if (k < len) {
                continue;
            }
            level = byteAt(data, p + SAVE_PLAYER + PLAYER_LEVEL, s);
            if (level < 1 || level > 27) {
                continue; /* (not a file's block: the globals', or an empty one) */
            }
            blocks++;
            for (i = 0; i < BADGES_OWNED; i++) {
                const int id = (int)((byteAt(data, list + i * 2, s) << 8) | byteAt(data, list + i * 2 + 1, s));
                Pm64Item item;
                int badge;
                if (id <= 0 || !portPm64Item(id, &item) || item.moveId <= 0 ||
                    (badge = portPm64BadgeByMove(item.moveId)) < 0 || badge >= GIFT_BADGES) {
                    continue;
                }
                mask |= 1u << badge;
            }
        }
    }
    for (b = 0; b < GIFT_BADGES; b++) {
        n += (mask >> b) & 1;
    }
    printf("[pm64] save: %d file block%s, %d of Rowf's badges owned\n", blocks, blocks == 1 ? "" : "s", n);
    fflush(stdout);
    if (*owned() != (int)mask) {
        *owned() = (int)mask;
        portSettingsSave();
    }
    return n;
}

void portPm64GiftForget(void) {
    if (*owned() != 0) {
        *owned() = 0;
        portSettingsSave();
    }
}

int portPm64GiftCount(void) {
    int b, n = 0;
    for (b = 0; b < GIFT_BADGES; b++) {
        n += ((unsigned)*owned() >> b) & 1;
    }
    return n;
}

int portPm64GiftOwned(void) {
    return *owned();
}
