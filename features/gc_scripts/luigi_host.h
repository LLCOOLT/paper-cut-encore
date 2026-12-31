/* In front of the battle moves of each of Luigi's partners (extern/paper_cut/src/common/luigi_moves): what they ask of the game around them.
 * Their figure is this game's own character there, so the poses that only the GameCube version's figures have are left out. */
#ifndef GC_SCRIPTS_LUIGI_HOST_H
#define GC_SCRIPTS_LUIGI_HOST_H
#include "gc.h"
#include "luigi_moves.h"
#include "pm64_host.h"

#include "battle/battle.h"
#include "battle/battle_ac.h"
#include "battle/battle_audience.h"
#include "battle/battle_break_slot.h"
#include "battle/battle_camera.h"
#include "battle/battle_damage.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_event_default.h"
#include "battle/battle_monosiri.h"
#include "battle/battle_pad.h"
#include "battle/battle_seq_command.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "battle/battle_weapon_power.h"
#include "driver/effdrv.h"
#include "evt/evt_audience.h"
#include "evt/evt_cmd.h"
#include "evt/evt_eff.h"
#include "evt/evt_map.h"
#include "evt/evt_snd.h"
#include "evt/evt_sub.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "system.h"

/* The weapons of the partners whose places they take (pm64_moves.c). */
extern BattleWeapon partyWeapon_ChristineNormalAttack, partyWeapon_ChristineMonosiri, partyWeapon_ChristineKiss, partyWeapon_NokotarouKouraAttack,
    partyWeapon_NokotarouSyubibinKoura, partyWeapon_NokotarouKouraGuard, partyWeapon_NokotarouTsuranukiKoura, partyWeapon_SandersNormalAttack,
    partyWeapon_SandersTimeBombSet, partyWeapon_SandersCounterSet, partyWeapon_SandersSuperBombAttack, partyWeapon_ClaudaNormalAttack,
    partyWeapon_ClaudaBreathAttack, partyWeapon_ClaudaPredationAttack, partyWeapon_ClaudaKumogakureAttack, partyWeapon_VivianNormalAttack,
    partyWeapon_VivianShadowGuard, partyWeapon_VivianMagicalPowder, partyWeapon_VivianCharmKissAttack, partyWeapon_YoshiNormalAttack, partyWeapon_YoshiCallGuard;
int gcPartnerWeapons(void); /* fills them; 0: the game's tables aren't there yet */

/* What they say of their units is this game's here: these are only filled in and never looked at. */
extern BattleUnitKind gcNoUnit;
extern BattleUnitKindPart gcNoParts[1];
extern EvtWord gcNoScript[];
extern BattleWeapon gcNoWeapon;
#define unitdata_Party_Christine gcNoUnit
#define unitdata_Party_Sanders gcNoUnit
#define unitdata_Party_Nokotarou gcNoUnit
#define unitdata_Party_Clauda gcNoUnit
#define unitdata_Party_Vivian gcNoUnit
#define unitdata_Party_Yoshi gcNoUnit
#define unitpartsdata_Party_Christine gcNoParts
#define unitpartsdata_Party_Clauda gcNoParts
#define unitpartsdata_Party_Vivian gcNoParts
extern BattleWeapon partyWeapon_SandersFirstAttack, partyWeapon_NokotarouFirstAttack;
#define subset_attack_ready_jump_event gcNoScript
extern EvtWord christine_dictionary_event[];
typedef struct {
    struct {
        const char* name;
    }* anims;
    int animCount;
} AnimationPoseData;
#define animPoseGetAnimBaseDataPtr(pose) ((AnimationPoseData*)NULL)
#define btlDispPoseAnime(part) ((void)0)
const char* msgSearch(const char* tag);
/* Words made while they are read: under a name of their own. */
const char* gcLuigiText(const char* text);
#define portTextOwn(text) gcLuigiText(text)
typedef struct {
    int id;
} PortSlFriend;
#define PORT_SL_FRIEND_JERRY 2
static const PortSlFriend sInSlot = {PORT_SL_FRIEND_JERRY};
#define portSlFriendInSlot(slot) (&sInSlot) /* (nobody else runs his scripts) */
EffectEntry* gcFireSpark(float x, float y, float z, float scale);
#define effFireSparkN64Entry(type, count, frames, x, y, z, ...) gcFireSpark(x, y, z, 1.0f)
EffectEntry* gcSpikeFlash(float x, float y, float z);
#define effTogeFlushEntry(type, x, y, z, frames) gcSpikeFlash(x, y, z)
#include "eff/n64/eff_opuku_jetw_n64.h"
#include "port/ko_at0.h"
USER_FUNC(evt_msg_print);

#define LUIGI_HOST_ENCORE luigiHostEncore
#define LUIGI_HOST_SPIKES luigiHostSpikes

/* A pose by its place in the unit's table is one by its kind here. */
#define btlevtcmd_AnimeChangePoseFromTable btlevtcmd_AnimeChangePoseType

extern EvtWord portSlFriendAudienceAttack[], portSlFriendFaceTo[], portSlFriendGoHome[];

/* The timed press of a move that lands on a foe (command 1), as the game's own are judged: from half the window before the hit to half after
 * it, the A shown pressed meanwhile. Judged at the hit itself, who pressed on seeing it was always too late. Uses LW(0). */
#define LUIGI_AC_TIMED_WINDOW                                \
    CALL(btlevtcmd_ac_timing_flag_onoff, 1, 1)               \
    CALL(btlevtcmd_ac_timing_get_success_frame, LW(0))       \
    DIVIDE(LW(0), 2)                                         \
    WAIT_FRAMES(LW(0))                                       \
    CALL(btlevtcmd_ac_timing_flag_onoff, 0, 1)               \
    CALL(btlevtcmd_ResultAC)

/* A partner's moves in the menu's order. */
typedef struct LuigiMoves {
    BattleWeapon* const* weapons;
    const char* const* words;    /* tag, words, ..., NULL */
    const signed char* ranks;
    void (*make)(void);
    const PoseTableEntry* poses; /* the kinds of pose and their names */
    int poseCount;
    const BattleWeapon* first;   /* what opens a battle when his field move has caught a foe; NULL: the partner's own */
} LuigiMoves;

#endif
