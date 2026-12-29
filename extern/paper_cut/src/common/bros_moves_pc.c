/* The Bros. Attacks' scripts: the moves themselves, of the game's own commands and the beat engine's (port/team_beats.h).
 * Each game answers the engine's functions for itself: bros_attacks_pc.c, and Encore's features/gc_scripts/team_host.c. */
#include "port/bros_moves.h"
#include "port/team_beats.h"
#include "battle/battle.h"
#include "battle/battle_camera.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_event_default.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "evt/evt_audience.h"
#include "evt/evt_batstage.h"
#include "evt/evt_cmd.h"
#include "evt/evt_eff.h"
#include "evt/evt_snd.h"
#include "manager/evtmgr_cmd.h"

/* The engine's functions that only these scripts call (what each does: bros_attacks_pc.c). */
USER_FUNC(baBegin);
USER_FUNC(baCounter);
USER_FUNC(baCounterStop);
USER_FUNC(baCounterWait);
USER_FUNC(baFlower);
USER_FUNC(baHitNote);
USER_FUNC(baNotBehindHome);
USER_FUNC(baPaid);
USER_FUNC(baPillar);
USER_FUNC(baPower);
USER_FUNC(baWeapon);

/* --- The scripts --- */

/* A hit from LW(11) with weapon LW(13) on the target (LW(3), LW(4)), its press's result LW(10). */
EVT_BEGIN(ba_strike)
    CALL(baAlive, LW(3), LW(0))
    IF_INT_EQUAL(LW(0), 0)
        /* a duo move's other half on a foe its first half felled: it goes on to the next foe its hit reaches, a hop
         * over, so both halves land (each its power, as when the foe outlasts the first: the partner's hit and the
         * duo bonus were lost, coop_duo_local_*, release pass 11-23). A Bros. Attack's chain ends there. */
        CALL(baDuo, LW(0))
        IF_INT_EQUAL(LW(0), 0)
            GOTO(90)
        END_IF
        CALL(baNextFoe, LW(11), LW(3), LW(4), LW(0), LW(13))
        IF_INT_EQUAL(LW(0), 0)
            GOTO(90)
        END_IF
        CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(0))
        CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(0))
        CALL(baPose, LW(11), TP_JUMP)
        CALL(baSquash, LW(11), SQ_STRETCH)
        CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.69921875f))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 14, -1)
        CALL(baPose, LW(11), TP_FALL)
        CALL(baSquash, LW(11), SQ_LAND)
    END_IF
    CALL(btlevtcmd_PreCheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT, LW(5))
    IF_INT_NOT_EQUAL(LW(5), 1)
        IF_INT_EQUAL(LW(5), 3)
            CALL(btlevtcmd_StartAvoid, LW(3), 38)
        END_IF
        IF_INT_EQUAL(LW(5), 6)
            CALL(btlevtcmd_StartAvoid, LW(3), 39)
        END_IF
        IF_INT_EQUAL(LW(5), 2)
            CALL(btlevtcmd_StartAvoid, LW(3), 40)
        END_IF
        CALL(baHitNote, LW(3), LW(5))
        GOTO(90)
    END_IF
    /* (spikes, fire, ice, a shock: the game's counter hurts him and the move ends, baCounter) */
    CALL(baCounter, LW(11), LW(3), LW(4), LW(13), LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(baCounterStop)
        RETURN
    END_IF
    IF_INT_EQUAL(LW(10), 0)
        CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_NO_STATUS, LW(5))
        CALL(baHitNote, LW(3), 1)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(13), -1)
        GOTO(90)
    END_IF
    CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    CALL(baHitNote, LW(3), 1)
    CALL(baPrize, LW(6))
    CALL(baRatingSpot, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(baRating, LW(6), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_AudienceDeclareACResult, LW(13), LW(6))
    LABEL(90)
    RETURN
EVT_END()

/* One hit from LW(11) with weapon LW(13) on every enemy it reaches, LW(10) 1 when the presses were good. */
EVT_BEGIN(ba_strike_all)
    CALL(btlevtcmd_GetEnemyBelong, LW(11), LW(0))
    CALL(btlevtcmd_SamplingEnemy, LW(11), LW(0), LW(13))
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    LABEL(10)
    IF_INT_EQUAL(LW(3), -1)
        GOTO(90)
    END_IF
    CALL(btlevtcmd_PreCheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT, LW(5))
    SWITCH(LW(5))
        CASE_EQUAL(3)
            CALL(btlevtcmd_StartAvoid, LW(3), 38)
        CASE_EQUAL(6)
            CALL(btlevtcmd_StartAvoid, LW(3), 39)
        CASE_EQUAL(2)
            CALL(btlevtcmd_StartAvoid, LW(3), 40)
        CASE_EQUAL(1)
            IF_INT_EQUAL(LW(10), 0)
                CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_NO_STATUS, LW(5))
                CALL(baHitNote, LW(3), 1)
            ELSE
                CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
                CALL(baHitNote, LW(3), 1)
            END_IF
    END_SWITCH
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    WAIT_FRAMES(5)
    GOTO(10)
    LABEL(90)
    IF_INT_EQUAL(LW(10), 0)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(13), -1)
    ELSE
        CALL(baPrize, LW(6))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(13), LW(6))
    END_IF
    RETURN
EVT_END()

/* The good press's rating over the brother LW(11). */
EVT_BEGIN(ba_prize_here)
    CALL(baPrize, LW(6))
    CALL(baPrizeSpot, LW(11), LW(0), LW(1), LW(2))
    CALL(baRating, LW(6), LW(0), LW(1), LW(2))
    RETURN
EVT_END()

/* LW(11) runs to his spot for the move: LW(6) in front of the target (LW(3), LW(4)), LW(7) deeper; faces it. */
EVT_BEGIN(ba_ready)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetMoveSpeed, LW(11), FLOAT(5.0f))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, LW(11), EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    ADD(LW(2), LW(7))
    CALL(baNotBehindHome, LW(11), LW(0))
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(0), LW(2), 1, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(btlevtcmd_MovePosition, LW(11), LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* LW(11) hops back off the enemy to his spot (LW(6), LW(7) as ba_ready's). */
EVT_BEGIN(ba_hop_spot)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.69921875f))
    CALL(baPose, LW(11), TP_JUMP)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, LW(11), EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    ADD(LW(2), LW(7))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 14, -1) /* (20 before the "tight" bar) */
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* LW(11) hops back home. */
EVT_BEGIN(ba_hop_home)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.69921875f))
    CALL(baPose, LW(11), TP_JUMP)
    CALL(btlevtcmd_GetHomePos, LW(11), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 26, -1)
    CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    CALL(btlevtcmd_ResetFaceDirection, LW(11))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* LW(11) walks home and stands as before. */
EVT_BEGIN(ba_walk_home)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, LW(11), 0, 0, 0)
    CALL(btlevtcmd_GetHomePos, LW(11), LW(0), LW(1), LW(2))
    /* (from far down the line he runs: Pinwheel's walk home from the last foe was a 0.55 s tail, r64_ta2bros) */
    CALL(btlevtcmd_GetPos, LW(11), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    SUBTRACT(LW(5), LW(0))
    IF_INT_LESS(LW(5), 0)
        MULTIPLY(LW(5), -1)
    END_IF
    IF_INT_GREATER(LW(5), 110)
        CALL(btlevtcmd_SetMoveSpeed, LW(11), FLOAT(12.0f))
        CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_RUN)
    ELSE
        CALL(btlevtcmd_SetMoveSpeed, LW(11), FLOAT(6.0f))
        CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_WALK)
    END_IF
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(0), LW(2), 1, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(btlevtcmd_MovePosition, LW(11), LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_ResetFaceDirection, LW(11))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* A counter's tidy-up (baCounter), an event of its own: LW(0) the hurt brother, LW(1) the other. Once the hurt
 * one has landed from his hit, both walk home and stand as before. */
EVT_BEGIN(bros_attack_counter_after)
    SET_VALUE(LW(12), LW(0))
    SET_VALUE(LW(13), LW(1))
    CALL(baCounterWait, LW(12))
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_batstage_light_set_player_off)
    IF_INT_NOT_EQUAL(LW(13), LW(12))
        CALL(baBusy, LW(13), 1)
        SET_VALUE(LW(11), LW(13))
        BEGIN_SIBLING_EVENT
            CALL_CHILD(ba_walk_home)
        END_SIBLING_EVENT
    END_IF
    CALL(baBusy, LW(12), 1)
    SET_VALUE(LW(11), LW(12))
    CALL_CHILD(ba_walk_home)
    CALL(baWaitWalks)
    CALL(btlevtcmd_StartWaitEvent, LW(12))
    IF_INT_NOT_EQUAL(LW(13), LW(12))
        CALL(btlevtcmd_StartWaitEvent, LW(13))
    END_IF
    RETURN
EVT_END()

/* LW(11) stomps the target (LW(3), LW(4)), landing LW(6) frames from now. */
EVT_BEGIN(ba_stomp_in)
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_J_1B"))
    CALL(btlevtcmd_snd_se, LW(11), STRING("SFX_VOICE_MARIO_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    ADD(LW(2), 5)
    CALL(btlevtcmd_MarioJumpParam, LW(11), LW(0), LW(1), LW(2), LW(6))
    CALL(btlevtcmd_MarioJumpPosition, LW(11), LW(0), LW(1), LW(2), LW(6), 0, -1)
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_J_1D"))
    RETURN
EVT_END()

/* The finisher's camera: a punch in on the hit, a shake, and back out (a sibling: it never holds the move up). */
EVT_BEGIN(ba_punch)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 3)
    CALL(evt_btl_camera_set_zoom, 0, 120)
    CALL(evt_btl_camera_shake_h, 0, 4, 0, 16, 13)
    WAIT_FRAMES(18)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    RETURN
EVT_END()

/* Leapfrog's finisher camera: a punch IN on the hit from wherever the camera is (relative zoom: ba_punch's set
 * zoom 120 was wider than the run's 220, the picture popped out to the valance, r62_ta2e), a hard shake, and
 * back (a sibling: it never holds the move up). */
EVT_BEGIN(ba_punch_in)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 3)
    CALL(evt_btl_camera_add_zoom, 0, 60)
    CALL(evt_btl_camera_shake_h, 0, 6, 0, 18, 13)
    WAIT_FRAMES(14)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_add_zoom, 0, -60)
    RETURN
EVT_END()

/* A missed beat's stagger: LW(11), once he's done moving, wobbles a moment (the game's own M_N_7). */
EVT_BEGIN(ba_miss)
    CALL(baWaitIdle, LW(11))
    CALL(baPose, LW(11), TP_STAGGER)
    CALL(baSquash, LW(11), SQ_WINDUP)
    WAIT_FRAMES(24)
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    RETURN
EVT_END()

/* A missed stomp: LW(11) lands hard on the enemy and tumbles off to his spot (LW(6) in front of the target
 * (LW(3), LW(4)), LW(7) deeper), then gets up. */
EVT_BEGIN(ba_tumble)
    CALL(baBusy, LW(11), 1)
    /* (the miss reads at once, as the other moves' misses: the crowd's groan and a puff off him; Catapult's and
     * Piggyback's missed drop showed no miss, r64_ta2bros) */
    CALL(evt_snd_sfxon, STRING("SFX_BTL_ACROBAT_MISS1"), 0)
    CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
    ADD(LW(1), 30)
    CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.5f), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_snd_se, LW(11), STRING("SFX_VOICE_MARIO_LAND_DAMAGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(baPose, LW(11), TP_HURT)
    CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, LW(11), 0, 0, 0)
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.69921875f))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, LW(11), EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    ADD(LW(2), LW(7))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 16, -1)
    CALL(baSquash, LW(11), SQ_LAND)
    WAIT_FRAMES(14)
    CALL(baPose, LW(11), TP_GETUP)
    WAIT_FRAMES(12)
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* A good hit's hit-stop: LW(11) and the target (LW(3), LW(4)) held LW(5) frames, a small shake. */
EVT_BEGIN(ba_hitstop)
    CALL(baFreeze, LW(11), 1, 1)
    CALL(baFreeze, LW(3), LW(4), 1)
    CALL(evt_btl_camera_shake_h, 0, 2, 0, 8, 13)
    WAIT_FRAMES(LW(5))
    CALL(baFreeze, LW(11), 1, 0)
    CALL(baFreeze, LW(3), LW(4), 0)
    RETURN
EVT_END()

/* The camera on LW(11) in motion and the target LW(3), in a step for every two good beats (baZoom). */
EVT_BEGIN(ba_cam)
    CALL(baCamLive)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(11), LW(3))
    CALL(baKeep, LW(3))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(baZoom, LW(0))
    CALL(evt_btl_camera_set_zoom, 0, LW(0))
    RETURN
EVT_END()

/* LW(11)'s half of the shared victory: a crouch, a hop where he stands, the landing, the victory pose. */
EVT_BEGIN(ba_hop_pose)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    CALL(btlevtcmd_ResetFaceDirection, LW(11))
    CALL(baPose, LW(11), TP_CROUCH)
    CALL(baSquash, LW(11), SQ_WINDUP)
    WAIT_FRAMES(5)
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL(baPose, LW(11), TP_JUMP)
    CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.8f))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 16, -1)
    CALL(baSquash, LW(11), SQ_LAND)
    CALL(baPose, LW(11), TP_VICTORY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* The shared victory of a run with every beat good: both brothers hop together where they stand and hold the
 * victory pose a moment. */
/* A framed shot (the line moves, the quake, Ember's trail): one glide (10 frames, decelerating) to a frame from x
 * LW(5) to x LW(6) (LW(9) the eye's nearest distance), never wider than the stage's default and never past the set
 * at either side (Pinwheel's camera homed on the far foe showed the wing, the wall and the black beyond, r62_ta2d).
 * The battle camera sees ~0.3 x the distance to each side in 4:3 and ~0.39 in 16:9, the set ~295 each side of the
 * middle. Uses LW(0)-LW(2), LW(9). */
EVT_BEGIN(ba_frame_cam)
    SET_VALUE(LW(0), LW(6))
    SUBTRACT(LW(0), LW(5))
    MULTIPLY(LW(0), 17)
    DIVIDE(LW(0), 10)
    ADD(LW(0), 40)
    IF_INT_GREATER(LW(0), LW(9))
        SET_VALUE(LW(9), LW(0))
    END_IF
    IF_INT_GREATER(LW(9), 750)
        SET_VALUE(LW(9), 750)
    END_IF
    SET_VALUE(LW(0), LW(5))
    ADD(LW(0), LW(6))
    DIVIDE(LW(0), 2)
    SET_VALUE(LW(2), LW(9))
    MULTIPLY(LW(2), 39)
    DIVIDE(LW(2), 100)
    SET_VALUE(LW(1), 295)
    SUBTRACT(LW(1), LW(2)) /* (the farthest the middle may go each way) */
    IF_INT_LESS(LW(1), 0)
        SET_VALUE(LW(1), 0)
    END_IF
    IF_INT_GREATER(LW(0), LW(1))
        SET_VALUE(LW(0), LW(1))
    END_IF
    SET_VALUE(LW(2), 0)
    SUBTRACT(LW(2), LW(1))
    IF_INT_LESS(LW(0), LW(2))
        SET_VALUE(LW(0), LW(2))
    END_IF
    CALL(evt_btl_camera_set_mode, 0, 3)
    CALL(baFrameNote, LW(0), LW(9))
    CALL(evt_btl_camera_set_moveto, 0, LW(0), 110, LW(9), LW(0), 60, 0, 10, 5)
    RETURN
EVT_END()

/* ba_cheer: the shared victory's hop and pose alone, the camera left where it is (Ember Fan: its wide shot holds
 * on the damage stars while the brothers pose in it; ba_victory's cut to them snapped off the stars, r62_ta2d) */
EVT_BEGIN(ba_cheer)
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_MARIO_APPEAL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    SET_VALUE(LW(11), LW(15))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_hop_pose)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_hop_pose)
    CALL(baWaitIdle, -1)
    WAIT_FRAMES(12) /* (the shot already holds on the pose's stage: a shorter hold) */
    RETURN
EVT_END()

EVT_BEGIN(ba_victory)
    CALL(baWaitIdle, -1)
    CALL(baCamLive)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(14), LW(15))
    CALL(baKeep, -1)
    CALL(evt_btl_camera_set_zoom, 0, 220)
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_MARIO_APPEAL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    SET_VALUE(LW(11), LW(15))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_hop_pose)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_hop_pose)
    CALL(baWaitIdle, -1)
    WAIT_FRAMES(18) /* (30 before the "tight" bar: the pose reads in a third of a second) */
    RETURN
EVT_END()

/* ba_home_cam: a frame over both brothers and both home spots (the walk home out of the picture: Luigi off the left
 * edge after Fault's miss, r62_ta2f3). Uses LW(0)-LW(2), LW(5), LW(6), LW(9). */
EVT_BEGIN(ba_home_cam)
    CALL(btlevtcmd_GetHomePos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    SET_VALUE(LW(6), LW(5))
    CALL(btlevtcmd_GetHomePos, LW(15), LW(0), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(14), LW(1), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(15), LW(2), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_LESS(LW(0), LW(5))
        SET_VALUE(LW(5), LW(0))
    END_IF
    IF_INT_GREATER(LW(0), LW(6))
        SET_VALUE(LW(6), LW(0))
    END_IF
    IF_INT_LESS(LW(1), LW(5))
        SET_VALUE(LW(5), LW(1))
    END_IF
    IF_INT_GREATER(LW(1), LW(6))
        SET_VALUE(LW(6), LW(1))
    END_IF
    IF_INT_LESS(LW(2), LW(5))
        SET_VALUE(LW(5), LW(2))
    END_IF
    IF_INT_GREATER(LW(2), LW(6))
        SET_VALUE(LW(6), LW(2))
    END_IF
    SUBTRACT(LW(5), 40)
    ADD(LW(6), 40)
    SET_VALUE(LW(9), 540)
    CALL_CHILD(ba_frame_cam)
    RETURN
EVT_END()

/* ba_pose_end: both strike the battle's victory pose where they landed (M_V_2, the fist up; ba_hop_pose's M_V_1
 * didn't read at Leapfrog's distance, "both just stand", r62_ta2f3), the camera left as it is (ba_victory's homing
 * on the pair panned Piggyback's picture past the left curtain into the backstage wall, r62_ta2g4), a short hold. */
EVT_BEGIN(ba_pose_end)
    CALL(baWaitIdle, -1)
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_MARIO_APPEAL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
    CALL(btlevtcmd_SetRotate, LW(15), 0, 0, 0)
    CALL(btlevtcmd_ResetFaceDirection, LW(14))
    CALL(btlevtcmd_ResetFaceDirection, LW(15))
    CALL(baPose, LW(14), TP_FIST)
    CALL(baPose, LW(15), TP_FIST)
    CALL(baSquash, LW(14), SQ_LAND)
    CALL(baSquash, LW(15), SQ_LAND)
    WAIT_FRAMES(26) /* (16: the fist up didn't read, Leapfrog and Piggyback r64_ta2bros) */
    RETURN
EVT_END()

/* A mash press's pump: LW(11) crouches and hops where he stands, the Fire Flower up again as he lands. */
EVT_BEGIN(ba_pump)
    CALL(baBusy, LW(11), 1)
    CALL(baPose, LW(11), TP_CROUCH)
    CALL(baSquash, LW(11), SQ_WINDUP)
    WAIT_FRAMES(3)
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL(baPose, LW(11), TP_JUMP)
    CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(1.4f))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 12, -1) /* (1.4 x 12^2 / 8, 25 high: the 8-frame one,
                                                                        * 11 high, never showed in r62_ta2c) */
    CALL(baSquash, LW(11), SQ_LAND)
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_ITEM_USE)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* BA_JOLT: LW(12) jolts: a small hop where he stands, his pose kept (a slam's ground bounce, a cheer for his
 * brother's pose). Inline (a macro, not a child script): a sibling ends with the script that started it, so it must
 * be the move's own; the move waits for it (baWaitIdle) before it ends. */
#define BA_JOLT                                                                                                        \
    CALL(baBusy, LW(12), 1)                                                                                            \
    BEGIN_SIBLING_EVENT                                                                                                \
        CALL(baSquash, LW(12), SQ_STRETCH)                                                                             \
        CALL(btlevtcmd_GetPos, LW(12), LW(0), LW(1), LW(2))                                                            \
        CALL(btlevtcmd_SetFallAccel, LW(12), FLOAT(1.4f))                                                              \
        CALL(btlevtcmd_JumpPosition, LW(12), LW(0), LW(1), LW(2), 10, -1)                                              \
        CALL(baSquash, LW(12), SQ_LAND)                                                                                \
        CALL(baBusy, LW(12), 0)                                                                                        \
    END_SIBLING_EVENT

/* LW(11) runs a stride (FAULT_STRIDE) forward of his home, toward the enemies, and faces them. */
EVT_BEGIN(ba_step_in)
    CALL(baBusy, LW(11), 1)
    CALL(btlevtcmd_SetMoveSpeed, LW(11), FLOAT(5.0f))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, LW(11), LW(0), LW(1), LW(2))
    ADD(LW(0), FAULT_STRIDE)
    CALL(btlevtcmd_MovePosition, LW(11), LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_ResetFaceDirection, LW(11))
    CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
    CALL(baBusy, LW(11), 0)
    RETURN
EVT_END()

/* Both brothers to their spots for the move (baSpot), the other in a sibling. */
EVT_BEGIN(ba_both_ready)
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    CALL(baSpot, LW(11), LW(6), LW(7))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_ready)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL(baSpot, LW(11), LW(6), LW(7))
    CALL_CHILD(ba_ready)
    CALL(baWaitIdle, -1)
    RETURN
EVT_END()

#define LEAP_NEAR 50 /* Leapfrog's two spots in front of the target: the ducker's, the vaulter's */
#define LEAP_FAR 92

/* Leapfrog Stomp: the brothers line up before the enemy; on each beat the one behind dashes, springs off his
 * crouched brother's back and stomps the enemy (his press as he lands), each beat sooner than the last (up to
 * five); a good stomp freezes a moment (the hit-stop), bounces him back to the near spot, crouched: the brother he
 * vaulted, who stood up and hopped back, is the next to vault. A miss: he lands hard and tumbles off. A fifth
 * stomp landed punches in; every beat good: the shared victory. */
EVT_BEGIN(ba_leapfrog)
    CALL(baWeapon, 0, LW(13))
    CALL(baFinale, 1)
    /* the line: the other near the enemy (the first to duck), the one who picked it behind him */
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    SET_VALUE(LW(6), LEAP_NEAR)
    SET_VALUE(LW(7), 0)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_ready)
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(6), LEAP_FAR)
    SET_VALUE(LW(7), 0)
    CALL_CHILD(ba_ready)
    CALL(baWaitIdle, -1)
    /* (one camera for the whole run, on the enemy and the line: homing on each beat's vaulter in steps jolted the
     * stage sideways every stomp and threw the ratings from side to side, r62_ta2c) */
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(3), LW(14))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 220)
    /* (every rating in one slot at the top of the picture: over the foe the stars rose into GREAT and WONDERFUL and
     * the finisher's EXCELLENT sat across Mario with the "4" star on it, r62_ta2f2) */
    CALL(baRatingSide, 3)
    SET_VALUE(LW(8), 0)
    LABEL(10)
    /* LW(11) the vaulter, LW(12) the ducker */
    CALL(baWhose, LW(8), LW(11))
    IF_INT_EQUAL(LW(11), LW(14))
        SET_VALUE(LW(12), LW(15))
    ELSE
        SET_VALUE(LW(12), LW(14))
    END_IF
    CALL(baWaitIdle, LW(11))
    CALL(baWaitIdle, LW(12))
    CALL(baCamNote) /* (the slot from the camera as it stands, before this beat's punch-in) */
    CALL(btlevtcmd_CalculateFaceDirection, LW(12), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(12), LW(9))
    CALL(btlevtcmd_AnimeChangePose, LW(12), 1, STRING("M_I_Y"))
    CALL(baSquash, LW(12), SQ_WINDUP)
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_I_Y"))
    CALL(baSquash, LW(11), SQ_WINDUP)
    WAIT_FRAMES(3)
    /* onto his brother's back; the last stomp's rating goes as he springs (the vaulter and his cue flew through
     * it, r62_ta2e) */
    CALL(btlevtcmd_GetPos, LW(12), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, LW(12), LW(5))
    ADD(LW(1), LW(5))
    ADD(LW(1), -10)
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_J_1B"))
    CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(0.69921875f))
    CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 7, -1)
    CALL(baRatingOff)
    /* the springboard: the ducker squashes under him, he springs at the enemy; the ducker stands up and hops
     * back behind (the next vaulter) */
    CALL(baSquash, LW(12), SQ_LAND)
    CALL(baBusy, LW(12), 1)
    BEGIN_SIBLING_EVENT
        SET_VALUE(LW(11), LW(12))
        SET_VALUE(LW(6), LEAP_FAR)
        SET_VALUE(LW(7), 0)
        WAIT_FRAMES(6)
        CALL_CHILD(ba_hop_spot)
        CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
        CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    END_SIBLING_EVENT
    CALL(baLead, LW(8), LW(6))
    CALL(baArm, LW(11), LW(6))
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL_CHILD(ba_stomp_in)
    CALL(baSquash, LW(11), SQ_LAND)
    CALL(baWaitJudged, LW(11), LW(10))
    ADD(LW(8), 1)
    CALL(baPower, HIT_LEAP, LW(11))
    IF_INT_EQUAL(LW(8), BEATS_LEAP)
        IF_INT_NOT_EQUAL(LW(10), 0)
            /* the finisher reads apart from the stomps before it (r62_ta2e: only its number differed): the punch
             * in, a hard shake, the ground-pound thud, a burst of dust off the enemy and a longer hit-stop */
            BEGIN_SIBLING_EVENT
                CALL_CHILD(ba_punch_in)
            END_SIBLING_EVENT
            CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
            CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
            CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(1.2f), 0, 0, 0, 0, 0, 0, 0)
        END_IF
        /* (the finisher's rating its own, bigger, in the slot: over him it sat on Mario's head as he landed the
         * punch, r62_ta2f; beside him, across Mario and the dust, r62_ta2f2) */
        CALL(baFinale, 2)
    END_IF
    CALL_CHILD(ba_strike)
    IF_INT_EQUAL(LW(10), 0)
        /* the miss: he lands hard and tumbles off; the chain is over */
        SET_VALUE(LW(6), LEAP_NEAR)
        SET_VALUE(LW(7), 0)
        CALL_CHILD(ba_tumble)
        CALL(baWaitIdle, -1)
        RETURN
    END_IF
    SET_VALUE(LW(5), 4)
    IF_INT_EQUAL(LW(8), BEATS_LEAP)
        SET_VALUE(LW(5), 10)
    END_IF
    CALL_CHILD(ba_hitstop)
    /* the bounce back to the near spot, landing crouched: the next ducker */
    CALL(baBusy, LW(11), 1)
    SET_VALUE(LW(6), LEAP_NEAR)
    SET_VALUE(LW(7), 0)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_hop_spot)
        CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
        CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    END_SIBLING_EVENT
    CALL(baGoOn, LW(8), BEATS_LEAP, LW(3), LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        GOTO(10)
    END_IF
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        /* the cheer on the run's one steady camera: once the bounce lands both strike the pose, no hop (the bounce,
         * then ba_cheer's own hop: 0.6 s after they were back, 5.03 s on the pad, r62_ta2f2) */
        CALL_CHILD(ba_pose_end)
    END_IF
    CALL(baWaitIdle, -1) /* (a script's end ends its siblings: the hop's baBusy 0 never came, the move hung) */
    RETURN
EVT_END()

#define CAT_LAUNCH 112 /* Catapult: the launcher's spot in front of the target, and the flyer's (just before him) */
#define CAT_FLYER 88
#define CAT_LAND 80    /* where the flyer comes down after his bounce */

/* Catapult Hammer: the brothers run up; the flyer crouches with his back to the launcher, who winds his hammer
 * (a charge: hold, let go as the meter fills) and swings: the hammer smacks the flyer (the hit-stop) and flings him
 * spinning high over the enemy, the camera following him up. At the top he dives onto it (a timed press as he
 * lands: the hit-stop, the punch-in when both were good); a good drop bounces him up off it and a Stylish press at
 * the top flips him (the crowd's Star Power), landing beside his brother, who ran in under him. A weak swing (let
 * go early, late or never) only lobs him and the launcher staggers; a missed drop lands hard. One fling: the
 * bar is 4-5 s (the swap and the bat took it to ~9). Floating and ceiling foes in
 * reach; a winged one comes down. */
EVT_BEGIN(ba_catapult)
    /* (the dive's rating in the fixed slot at the top of the fling's frame (beside the enemy GREAT's T was cut at
     * the edge, the "5" star on its G, r62_ta2d2), the swing's behind the launcher, "Stylish!" toward the middle:
     * GREAT came up over Mario and sat over the brothers once home, r62_ta2d) */
    CALL(baRatingSide, 3)
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    SET_VALUE(LW(6), CAT_LAUNCH)
    SET_VALUE(LW(7), 0)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_ready)
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(6), CAT_FLYER)
    SET_VALUE(LW(7), -2)
    CALL_CHILD(ba_ready)
    CALL(baWaitIdle, -1)
    /* the wind-up: the camera close on the pair, the flyer crouched, the launcher's hammer back */
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(15), LW(14))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    CALL(baKeep, LW(3)) /* (the foe in the wind-up's close-up: it left him out and saw past the left curtain) */
    /* (balled up, the dive's tuck: M_I_Y read as Mario standing beside Luigi, r62_ta2b; deep-squashed and still,
     * the ball read as Mario lying face-down at Luigi's feet for 0.7-0.9 s, r62_ta2d; bouncing, still face-down,
     * r62_ta2d2. Now he hops on the spot in the jump's tuck, knees up, as eager as a ball tossed for the bat) */
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1B"))
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(1.0f))
        CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 10, -1)
        CALL(baSquash, LW(14), SQ_LAND)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_I_Y"))
        CALL(baBusy, LW(14), 0)
    END_SIBLING_EVENT
    CALL(baHammerPose, 0, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    CALL(baSquash, LW(15), SQ_WINDUP)
    CALL(btlevtcmd_snd_se, LW(15), STRING("SFX_VOICE_MARIO_POWER2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(baArmHold, LW(15), 32) /* (40 before: the wind-up was the slowest part, r62_ta2d) */
    BEGIN_SIBLING_EVENT
        /* (the charge builds: the launcher held squashed while the hammer's held back, the flyer hopping on the
         * spot, a crouch and an 8-frame hop in the tuck; it stops the moment the charge is let go) */
        CALL(baWaitIdle, LW(14))
        LOOP(12)
            CALL(baArmed, LW(15), LW(0))
            IF_INT_EQUAL(LW(0), 0)
                BREAK_LOOP
            END_IF
            CALL(baSquash, LW(15), SQ_WINDUP)
            CALL(baSquash, LW(14), SQ_WINDUP)
            WAIT_FRAMES(2)
            CALL(baArmed, LW(15), LW(0))
            IF_INT_EQUAL(LW(0), 0)
                BREAK_LOOP
            END_IF
            CALL(baBusy, LW(14), 1)
            CALL(baSquash, LW(14), SQ_STRETCH)
            CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1B"))
            CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_GetHomePos, LW(14), EVT_NULLPTR, LW(1), EVT_NULLPTR)
            CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(1.0f))
            CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 8, -1)
            CALL(baSquash, LW(14), SQ_LAND)
            CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_I_Y"))
            CALL(baBusy, LW(14), 0)
        END_LOOP
    END_SIBLING_EVENT
    CALL(baWaitMark, LW(15), -26)
    CALL(baHammerPose, 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    CALL(baWaitJudged, LW(15), LW(10))
    SET_VALUE(LW(12), LW(10)) /* (the swing's result) */
    /* the swing */
    IF_INT_EQUAL(LW(12), 0)
        WAIT_FRAMES(6) /* (late and limp) */
    END_IF
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_SWING1"), 0)
    CALL(baHammerPose, 2, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    WAIT_FRAMES(4)
    IF_INT_NOT_EQUAL(LW(12), 0)
        /* the smack: both held a moment */
        CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
        CALL(baFreeze, LW(15), 1, 1)
        CALL(baFreeze, LW(14), 1, 1)
        CALL(evt_btl_camera_shake_h, 0, 3, 0, 8, 13)
        WAIT_FRAMES(4)
        CALL(baFreeze, LW(15), 1, 0)
        CALL(baFreeze, LW(14), 1, 0)
        /* (the rating behind the launcher, low (baRatingSide): over the flyer toward the enemy, he dove through
         * its letters, r62_ta2d; over the launcher it came up half off the left edge, "OOD", r62_ta2b) */
        SET_VALUE(LW(11), LW(15))
        CALL_CHILD(ba_prize_here)
    END_IF
    /* the fling: spinning up over the enemy; a fixed frame from behind the launcher to past the enemy, tall
     * enough for the top of the arc (homing on the flyer took it up to the stage's valance, r62_ta2b; homing on
     * the enemy and the launcher at 320 cut his head off at the top and the cue with it, r62_ta2d) */
    CALL(btlevtcmd_GetPos, LW(15), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(3), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(5), LW(6))
        SET_VALUE(LW(0), LW(5))
        SET_VALUE(LW(5), LW(6))
        SET_VALUE(LW(6), LW(0))
    END_IF
    SUBTRACT(LW(5), 90)
    ADD(LW(6), 118) /* (the rating beside the enemy, baRatingSide) */
    SET_VALUE(LW(9), 660)
    CALL_CHILD(ba_frame_cam)
    CALL(baWaitIdle, LW(14)) /* (his last hop of the wind-up down first) */
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_A_1A"))
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetRotateOffset, LW(14), 0, 12, 0)
    BEGIN_SIBLING_EVENT
        LOOP(24)
            CALL(btlevtcmd_AddRotate, LW(14), 0, 30, 0)
            WAIT_FRAMES(1)
        END_LOOP
        CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
        CALL(btlevtcmd_SetRotateOffset, LW(14), 0, 0, 0)
    END_SIBLING_EVENT
    IF_INT_EQUAL(LW(12), 0)
        /* (a weak swing: the launcher overswings and staggers) */
        CALL(baBusy, LW(15), 1)
        BEGIN_SIBLING_EVENT
            CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_N_7"))
            WAIT_FRAMES(24)
            CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
            CALL(baBusy, LW(15), 0)
        END_SIBLING_EVENT
    ELSE
        /* (the launcher runs in under the enemy's side, to be beside his brother when he comes down) */
        CALL(baBusy, LW(15), 1)
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(8)
            SET_VALUE(LW(11), LW(15))
            SET_VALUE(LW(6), 52)
            SET_VALUE(LW(7), 8)
            CALL_CHILD(ba_ready)
        END_SIBLING_EVENT
    END_IF
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    IF_INT_NOT_EQUAL(LW(12), 0)
        ADD(LW(1), 64) /* (150, then 100, took his head out of the top of the picture, r62_ta2b; 76, r62_ta2d) */
    ELSE
        ADD(LW(1), 52)
    END_IF
    CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.69921875f))
    CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 24, -1)
    CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, LW(14), 0, 0, 0)
    /* the drop: a hang at the top, tucked for the dive (the anticipation), the dive, his press as he lands */
    CALL(baWeapon, 0, LW(13))
    CALL(baArm, LW(14), 24)
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_Z_11"))
    CALL(baSquash, LW(14), SQ_WINDUP)
    WAIT_FRAMES(8)
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    ADD(LW(2), 5)
    SET_VALUE(LW(6), 16)
    CALL(btlevtcmd_MarioJumpParam, LW(14), LW(0), LW(1), LW(2), LW(6))
    CALL(btlevtcmd_MarioJumpPosition, LW(14), LW(0), LW(1), LW(2), LW(6), 0, -1)
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1D"))
    CALL(baSquash, LW(14), SQ_LAND)
    CALL(baWaitJudged, LW(14), LW(10))
    CALL(baPower, HIT_CATAPULT, LW(14))
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        /* (ba_punch's shake without its zoom: the punch-in was still in as the bounce's "Stylish!" came up, its
         * letters blown up into a blob until the camera pulled out, r62_ta2b) */
        CALL(evt_btl_camera_shake_h, 0, 4, 0, 16, 13)
    END_IF
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_strike)
    IF_INT_EQUAL(LW(10), 0)
        /* (a missed drop: he lands hard and tumbles off; his brother turns to him; the move ends) */
        SET_VALUE(LW(6), CAT_LAND)
        SET_VALUE(LW(7), -6)
        CALL(btlevtcmd_CalculateFaceDirection, LW(15), -1, LW(3), LW(4), 16, LW(9))
        CALL(btlevtcmd_ChangeFaceDirection, LW(15), LW(9))
        CALL_CHILD(ba_tumble)
        CALL(baWaitIdle, -1)
        GOTO(90)
    END_IF
    SET_VALUE(LW(5), 6)
    CALL_CHILD(ba_hitstop)
    /* the bounce: up off the enemy, a Stylish press at the top flips him */
    CALL(baArmStylish, LW(14), 12)
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL(baSquash, LW(14), SQ_STRETCH)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1B"))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_GetHomePos, LW(14), EVT_NULLPTR, LW(1), EVT_NULLPTR)
        CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), CAT_LAND)
        ADD(LW(2), -6)
        CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.42f))
        CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 30, -1)
        CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
        CALL(baSquash, LW(14), SQ_LAND)
        CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
        CALL(baBusy, LW(14), 0)
    END_SIBLING_EVENT
    CALL(baWaitJudged, LW(14), LW(7))
    IF_INT_NOT_EQUAL(LW(7), 0)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_A_3A"))
        CALL(baStylish, LW(14))
        BEGIN_SIBLING_EVENT
            /* (a whole roll around his middle, slow enough to read: 18 x 20, done before he lands at 30; round his
             * feet it never showed, r62_ta2b) */
            CALL(btlevtcmd_SetRotateOffset, LW(14), 0, 14, 0)
            LOOP(18)
                CALL(btlevtcmd_AddRotate, LW(14), 0, 0, 20)
                WAIT_FRAMES(1)
            END_LOOP
            CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
            CALL(btlevtcmd_SetRotateOffset, LW(14), 0, 0, 0)
        END_SIBLING_EVENT
        /* (his brother jumps for joy under him) */
        SET_VALUE(LW(12), LW(15))
        BA_JOLT
    END_IF
    CALL(baWaitIdle, -1)
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL_CHILD(ba_cheer) /* (in the fling's frame: ba_victory's cut to the pair slid "Stylish!" off the edge,
                              * its "!" cut, r62_ta2d2) */
    END_IF
    LABEL(90)
    RETURN
EVT_END()

#define PIN_STAGE 46 /* Pinwheel: where a brother waits, in front of the enemy he's to spin onto */

/* Pinwheel Line: down the line front to back, each enemy spun on twice, Mario's spin then Luigi's (or the other
 * way round): the next brother takes off the moment the last one lands (the hand-off), spinning (the Spin Jump's
 * spin) onto the enemy; his press as he lands; Defense counts for nothing; a good one freezes a moment (the
 * hit-stop) and bounces him back in front of the enemy, crouched for his next turn. A foe that would counter the
 * spin is hopped over. A miss: he wobbles off hard and the line stops. Every beat good: the shared victory. */
EVT_BEGIN(ba_pinwheel)
    CALL(baWeapon, 0, LW(13))
    CALL(baRatingSide, 3)
    CALL(baRampSlow)
    CALL(btlevtcmd_GetEnemyBelong, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_SamplingEnemy, BTL_UNIT_SELF, LW(0), LW(12))
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    /* the first enemy that doesn't counter the spin */
    LABEL(5)
    IF_INT_EQUAL(LW(3), -1)
        RETURN
    END_IF
    CALL(baWouldCounter, LW(14), LW(3), LW(4), LW(13), LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
        GOTO(5)
    END_IF
    /* both run in before it, the second crouched */
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    SET_VALUE(LW(6), PIN_STAGE)
    ADD(LW(6), 30)
    SET_VALUE(LW(7), 8)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_ready)
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_I_Y"))
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(6), PIN_STAGE)
    SET_VALUE(LW(7), -4)
    CALL_CHILD(ba_ready)
    CALL(baWaitIdle, -1)
    SET_VALUE(LW(8), 0) /* beats */
    SET_VALUE(LW(7), 0) /* spins on this enemy */
    LABEL(10)
    IF_INT_EQUAL(LW(3), -1)
        GOTO(80)
    END_IF
    CALL(baWhose, LW(8), LW(11))
    CALL(baWouldCounter, LW(11), LW(3), LW(4), LW(13), LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
        SET_VALUE(LW(7), 0)
        GOTO(10)
    END_IF
    CALL(baWaitIdle, LW(11))
    /* (the camera on this enemy and the pair, moving only when the line moves on, never past the set: ba_cam's
     * steps tilted it past the set, r62_ta2c; homing on the far foe showed the wing and the black, r62_ta2d) */
    IF_INT_EQUAL(LW(7), 0)
        IF_INT_GREATER(LW(8), 0)
            CALL(baRatingFade) /* (the last foe's sign fades as it pans: killed, it vanished mid-entry, r66_ta2bros2) */
        END_IF
        CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
        CALL(btlevtcmd_GetPos, LW(15), LW(6), EVT_NULLPTR, EVT_NULLPTR)
        IF_INT_GREATER(LW(5), LW(6))
            SET_VALUE(LW(5), LW(6))
        END_IF
        SUBTRACT(LW(5), 30)
        CALL(btlevtcmd_GetPos, LW(3), LW(6), EVT_NULLPTR, EVT_NULLPTR)
        ADD(LW(6), 170) /* (the rating beside him, its near edge 46 out, baRatingSide) */
        SET_VALUE(LW(9), 480)
        CALL_CHILD(ba_frame_cam)
    END_IF
    CALL(baArm, LW(11), 22)
    CALL(btlevtcmd_CalculateFaceDirection, LW(11), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(11), LW(9))
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_A_1A"))
    CALL(btlevtcmd_snd_se, LW(11), STRING("SFX_BTL_JUMP_KURURIN1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetRotateOffset, LW(11), 0, 12, 0)
    BEGIN_SIBLING_EVENT
        /* (no sign taken off mid-spin now: GREAT and WONDERFUL vanished mid-entry, "GRE" then nothing, r66_ta2bros2;
         * the ramp climbs every two spins, two signs stack, a third replaces the oldest) */
        LOOP(12)
            CALL(btlevtcmd_AddRotate, LW(11), 0, 54, 0)
            WAIT_FRAMES(1)
        END_LOOP
        LOOP(8)
            CALL(btlevtcmd_AddRotate, LW(11), 0, 54, 0)
            WAIT_FRAMES(1)
        END_LOOP
        CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    ADD(LW(2), 5)
    SET_VALUE(LW(6), 22) /* (30 before the "tight" bar: eight spins ran ~5 s) */
    CALL(btlevtcmd_MarioJumpParam, LW(11), LW(0), LW(1), LW(2), LW(6))
    CALL(btlevtcmd_MarioJumpPosition, LW(11), LW(0), LW(1), LW(2), LW(6), 0, -1)
    CALL(btlevtcmd_SetRotate, LW(11), 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, LW(11), 0, 0, 0)
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_A_1B"))
    CALL(baSquash, LW(11), SQ_LAND)
    CALL(baWaitJudged, LW(11), LW(10))
    IF_INT_EQUAL(LW(7), 0)
        CALL(baPower, HIT_PINWHEEL, LW(11))
    ELSE
        CALL(baPower, HIT_PINWHEEL2, LW(11))
    END_IF
    CALL(baWeapon, 0, LW(13))
    CALL_CHILD(ba_strike)
    ADD(LW(8), 1)
    ADD(LW(7), 1)
    IF_INT_EQUAL(LW(10), 0)
        SET_VALUE(LW(6), PIN_STAGE)
        SET_VALUE(LW(7), -4)
        IF_INT_NOT_EQUAL(LW(11), LW(14))
            ADD(LW(6), 30)
            SET_VALUE(LW(7), 8)
        END_IF
        CALL_CHILD(ba_tumble)
        GOTO(80)
    END_IF
    SET_VALUE(LW(5), 3)
    CALL_CHILD(ba_hitstop)
    /* the bounce back before this enemy, crouched for his next turn */
    CALL(baBusy, LW(11), 1)
    BEGIN_SIBLING_EVENT
        /* (each to his own spot, as at the start: never one on top of the other) */
        SET_VALUE(LW(6), PIN_STAGE)
        SET_VALUE(LW(7), -4)
        IF_INT_NOT_EQUAL(LW(11), LW(14))
            ADD(LW(6), 30)
            SET_VALUE(LW(7), 8)
        END_IF
        CALL_CHILD(ba_hop_spot)
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_I_Y"))
    END_SIBLING_EVENT
    IF_INT_GREATER_OR_EQUAL(LW(8), BEATS_PINWHEEL)
        GOTO(80)
    END_IF
    /* two spins an enemy (or one, if the first finished it), then the next down the line */
    CALL(baAlive, LW(3), LW(0))
    IF_INT_EQUAL(LW(0), 0)
        SET_VALUE(LW(7), 2)
    END_IF
    IF_INT_GREATER_OR_EQUAL(LW(7), 2)
        CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
        SET_VALUE(LW(7), 0)
    END_IF
    GOTO(10)
    LABEL(80)
    CALL(baWaitIdle, -1) /* (the last hop is this script's sibling: it ends with the script) */
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        /* (in the line's own frame, no cut to the pair; the pose where they stand: ba_cheer's hop and hold read as
         * a 0.5 s idle tail after the EXCELLENT, r62_ta2g3) */
        CALL_CHILD(ba_pose_end)
    END_IF
    RETURN
EVT_END()

/* The line shot (Ember Fan's trail, Fault Line's quake): ba_frame_cam on the brothers and every enemy weapon LW(13)
 * reaches, the last one's damage star with room to its right, 540 the nearest (the default view cut the far foe
 * and his star at the edge, r62_ta2d/ta2e). Uses LW(0)-LW(2), LW(5), LW(6), LW(8), LW(9). */
EVT_BEGIN(ba_line_cam)
    CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(15), LW(8), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(5), LW(8))
        SET_VALUE(LW(0), LW(5))
        SET_VALUE(LW(5), LW(8))
        SET_VALUE(LW(8), LW(0))
    END_IF
    CALL(btlevtcmd_GetEnemyBelong, LW(14), LW(0))
    CALL(btlevtcmd_SamplingEnemy, LW(14), LW(0), LW(13))
    CALL(btlevtcmd_GetSelectEnemy, LW(0), LW(1))
    LABEL(10)
    IF_INT_EQUAL(LW(0), -1)
        GOTO(20)
    END_IF
    CALL(btlevtcmd_GetPos, LW(0), LW(2), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(2), LW(8))
        SET_VALUE(LW(8), LW(2))
    END_IF
    IF_INT_LESS(LW(2), LW(5))
        SET_VALUE(LW(5), LW(2))
    END_IF
    CALL(btlevtcmd_GetSelectNextEnemy, LW(0), LW(1))
    GOTO(10)
    LABEL(20)
    SUBTRACT(LW(5), 40) /* (the brothers' backs) */
    SET_VALUE(LW(6), LW(8))
    ADD(LW(6), 85) /* (the last foe's damage star: 30 put him and his star past the right edge, Ember r62_ta2f2;
                    * 60 at 540 had the front curtain half over him, r62_ta2f; 70 at 600 still had the last "4" on
                    * the right curtain, r62_ta2g4) */
    SET_VALUE(LW(9), 600)
    CALL_CHILD(ba_frame_cam)
    RETURN
EVT_END()

/* Ember Fan's fire trail, Fire Drive's (marioAttackEvent_FireNaguri_object): from in front of LW(11) a line of fire
 * pillars races along the floor (20 a step, every 2 frames: the Fire Flower's slow rain took 100 frames to reach
 * them), each enemy hit (weapon LW(13), LW(10) 1 when good) the moment it reaches him, both frozen 3 frames (the
 * hit-stop); the pillars sized by the meter LW(12) (baPillar); the first hit of a full meter shakes the stage hard
 * (ba_punch's shake). The trail runs on a little past the last one. */
EVT_BEGIN(ba_fire_trail)
    CALL(btlevtcmd_GetPos, LW(11), LW(7), LW(8), LW(9))
    CALL(btlevtcmd_FaceDirectionAdd, LW(11), LW(7), 30)
    CALL(btlevtcmd_TransStageFloorPosition, LW(7), LW(8), LW(9))
    SET_VALUE(LW(2), 0)
    CALL(btlevtcmd_FaceDirectionAdd, LW(11), LW(2), 1) /* (the way it runs: 1 or -1) */
    SET_VALUE(LW(6), 0) /* (punched in yet) */
    CALL(btlevtcmd_snd_se, LW(11), STRING("SFX_BTL_MARIO_HAMMER_FIRE4"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_GetEnemyBelong, LW(11), LW(0))
    CALL(btlevtcmd_SamplingEnemy, LW(11), LW(0), LW(13))
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    LABEL(10)
    IF_INT_EQUAL(LW(3), -1)
        GOTO(80)
    END_IF
    LABEL(20)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), EVT_NULLPTR, EVT_NULLPTR)
    SUBTRACT(LW(0), LW(7))
    MULTIPLY(LW(0), LW(2))
    IF_INT_GREATER(LW(0), 0)
        CALL(btlevtcmd_FaceDirectionAdd, LW(11), LW(7), 20)
        CALL(baPillar, LW(7), LW(8), LW(9), LW(12))
        CALL(evt_snd_sfxon_3d, STRING("SFX_ITEM_FIRE_FLOWER1"), LW(7), LW(8), LW(9), 0)
        WAIT_FRAMES(2)
        GOTO(20)
    END_IF
    CALL(btlevtcmd_PreCheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT, LW(5))
    SWITCH(LW(5))
        CASE_EQUAL(3)
            CALL(btlevtcmd_StartAvoid, LW(3), 38)
        CASE_EQUAL(6)
            CALL(btlevtcmd_StartAvoid, LW(3), 39)
        CASE_EQUAL(2)
            CALL(btlevtcmd_StartAvoid, LW(3), 40)
        CASE_EQUAL(1)
            IF_INT_EQUAL(LW(10), 0)
                CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_NO_STATUS, LW(5))
                CALL(baHitNote, LW(3), 1)
            ELSE
                CALL(btlevtcmd_CheckDamage, LW(11), LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
                CALL(baHitNote, LW(3), 1)
                IF_INT_GREATER_OR_EQUAL(LW(12), 2)
                    IF_INT_EQUAL(LW(6), 0)
                        /* (the camera stays wide on the whole line, as Fire Drive's: the punch is ba_punch's
                         * shake alone, inline: a sibling would end with this child script) */
                        SET_VALUE(LW(6), 1)
                        CALL(evt_btl_camera_shake_h, 0, 4, 0, 16, 13)
                    END_IF
                END_IF
                CALL(baFreeze, LW(3), LW(4), 1)
                CALL(evt_btl_camera_shake_h, 0, 2, 0, 8, 13)
                WAIT_FRAMES(3)
                CALL(baFreeze, LW(3), LW(4), 0)
            END_IF
    END_SWITCH
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    GOTO(10)
    LABEL(80)
    LOOP(4)
        CALL(btlevtcmd_FaceDirectionAdd, LW(11), LW(7), 20)
        CALL(baPillar, LW(7), LW(8), LW(9), LW(12))
        WAIT_FRAMES(2)
    END_LOOP
    IF_INT_EQUAL(LW(10), 0)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(13), -1)
    ELSE
        CALL(baPrize, LW(6))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(13), LW(6))
    END_IF
    RETURN
EVT_END()

/* Ember Fan: the brothers run to the middle of the stage side by side and raise the Fire Flower; both mash into one
 * meter (one player A Mario, B Luigi; two players each their A) and each press makes that brother pump (a crouch
 * and a hop, the flower up again). Then the verdict: a good meter, both thrust the flower and Fire Drive's trail of
 * fire pillars races along the floor (ba_fire_trail), every ground enemy hit the moment it reaches him; a full meter
 * twin pillars, burns, a hard shake and the shared victory; a low one fizzles: both reel dizzy while a flicker of a
 * trail gives the enemies only the heat. (The Fire Flower's slow rain kept everyone waiting 100 frames.) */
EVT_BEGIN(ba_ember)
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    SET_VALUE(LW(6), 176)
    SET_VALUE(LW(7), 14)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_ready)
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(6), 150)
    SET_VALUE(LW(7), -10)
    CALL_CHILD(ba_ready)
    CALL(baWaitIdle, -1)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(14), LW(15))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 210)
    CALL(baKeep, LW(3)) /* (the near foe in the close-up: it left the foes out and saw past the left curtain) */
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_ITEM_USE)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_ITEM_USE)
    CALL(baFlower, 1)
    CALL(evt_snd_sfxon, STRING("SFX_ITEM_FIRE_FLOWER1"), 0)
    WAIT_FRAMES(6)
    CALL(baArmMash, 80) /* (100 before the "tight" bar) */
    /* the pumps: each brother hops for his own presses. This script watches for them itself: a sibling can't start
     * siblings of its own (evt_brother_evt takes the FIRST END_SIBLING_EVENT: no nesting; the nested watcher split
     * wrong and the game ran a NULL script on the first press). baScriptsSound checks every script for it. */
    LOOP(0)
        CALL(baTakePump, LW(14), LW(0))
        IF_INT_NOT_EQUAL(LW(0), 0)
            SET_VALUE(LW(11), LW(14))
            BEGIN_SIBLING_EVENT
                CALL_CHILD(ba_pump)
            END_SIBLING_EVENT
        END_IF
        CALL(baTakePump, LW(15), LW(0))
        IF_INT_NOT_EQUAL(LW(0), 0)
            SET_VALUE(LW(11), LW(15))
            BEGIN_SIBLING_EVENT
                CALL_CHILD(ba_pump)
            END_SIBLING_EVENT
        END_IF
        CALL(baMashOn, LW(0))
        IF_INT_EQUAL(LW(0), 0)
            BREAK_LOOP
        END_IF
        WAIT_FRAMES(1)
    END_LOOP
    CALL(baWaitMash, LW(10))
    SET_VALUE(LW(12), LW(10)) /* (the meter: 0 low, 1 good, 2 full) */
    CALL(baWaitIdle, -1)
    CALL(btlevtcmd_ResetFaceDirection, LW(14))
    CALL(btlevtcmd_ResetFaceDirection, LW(15))
    CALL(btlevtcmd_CalculateFaceDirection, LW(14), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(14), LW(9))
    CALL(btlevtcmd_CalculateFaceDirection, LW(15), -1, LW(3), LW(4), 16, LW(9))
    CALL(btlevtcmd_ChangeFaceDirection, LW(15), LW(9))
    CALL(baPower, HIT_EMBER, LW(14))
    CALL(baWeapon, 0, LW(13))
    IF_INT_EQUAL(LW(10), 0)
        /* the fizzle, read on the pair up close (the wide shot made it a weak hit, r62_ta2d): both flowers sputter out
         * in a puff of smoke over their hands, both stagger back (the acrobat-miss sound, M_D_2, as Encore's miss),
         * then reel dizzy while the line shot shows a flicker of a trail lick the enemies (the heat alone) */
        CALL(baFlower, 0)
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ACROBAT_MISS1"), 0)
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        ADD(LW(1), 34)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.7998047f), 0, 0, 0, 0, 0, 0, 0)
        CALL(btlevtcmd_GetPos, LW(15), LW(0), LW(1), LW(2))
        ADD(LW(1), 34)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.7998047f), 0, 0, 0, 0, 0, 0, 0)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_D_2"))
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_D_2"))
        CALL(baSquash, LW(14), SQ_WINDUP)
        CALL(baSquash, LW(15), SQ_WINDUP)
        WAIT_FRAMES(16)
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ATTACK_MISS3"), 0)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_N_7"))
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_N_7"))
        /* (the stagger up close before the heat: the camera went wide at once and the "2"s read as a weak hit,
         * no stagger seen, r62_ta2f) */
        CALL(baSquash, LW(14), SQ_LAND)
        CALL(baSquash, LW(15), SQ_LAND)
        WAIT_FRAMES(16)
        CALL_CHILD(ba_line_cam)
        SET_VALUE(LW(11), LW(14))
        CALL_CHILD(ba_fire_trail)
        WAIT_FRAMES(6)
        CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
        CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
        RETURN
    END_IF
    /* the thrust: both flowers forward, the camera wide on the line (as Fire Drive's), and the fire trail races
     * from the front brother through every ground enemy (ba_fire_trail): twin pillars on a full meter */
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_prize_here)
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(baSquash, LW(15), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_ITEM_USE)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_ITEM_USE)
    CALL_CHILD(ba_line_cam) /* (glides out over the thrust: the line in frame before the fire reaches the far foe) */
    CALL(baGoodAny, LW(10))
    WAIT_FRAMES(4) /* (the flowers thrust a beat before the fire leaves them) */
    CALL(baFlower, 0)
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_fire_trail)
    /* the line shot holds on the damage stars till they clear (the cut back to the pair snapped off them, and the
     * pair stood idle 0.6 s, r62_ta2d): a full meter's victory pose plays inside it, a good one a short hold */
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
    /* (a good meter cheers too: the 1/1 runs just stood there after the fire, r62_ta2f) */
    CALL_CHILD(ba_cheer)
    RETURN
EVT_END()

/* Fault Line: the brothers slam the ground in turn, each slam sooner (up to four), then both at once: a quake on
 * every enemy on the ground and the ceiling that flips shells, the stronger for every good slam and the together
 * press. */
EVT_BEGIN(ba_fault)
    /* (both run in a stride from home, side by side, the camera close on them: their act is the slams) */
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_step_in)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_step_in)
    CALL(baWaitIdle, -1)
    CALL(baRatingSide, 3)
    CALL(baFinale, 1)
    /* one fixed frame on the pair for the slams and the leap (homing on Mario rose with every jolt and with the
     * leap into the valance, the cues on it, r62_ta2e): they rise toward its top; room in front for the ratings
     * and above for the leap (the 2p apex's cues on the top edge, Luigi's hammer cut, at 540, r62_ta2f) */
    CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(15), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(5), LW(6))
        SET_VALUE(LW(0), LW(5))
        SET_VALUE(LW(5), LW(6))
        SET_VALUE(LW(6), LW(0))
    END_IF
    SUBTRACT(LW(5), 50)
    ADD(LW(6), 150)
    SET_VALUE(LW(9), 600)
    CALL_CHILD(ba_frame_cam)
    CALL(baHammerPose, 0, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_POWER2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    SET_VALUE(LW(7), 0) /* (the together press was played) */
    SET_VALUE(LW(8), 0)
    /* each slam's beat is armed as the last one is judged, so the leads ARE the rhythm: 30, 24, 18, 14 (armed after
     * the jolt and the hit-stop, four slams ran evenly ~0.5 s apart, r62_ta2e) */
    CALL(baWhose, 0, LW(11))
    CALL(baLeadFault, 0, LW(6))
    CALL(baArm, LW(11), LW(6))
    LABEL(10)
    CALL(baWhose, LW(8), LW(11))
    CALL(baWaitIdle, LW(11)) /* (still in the air from his brother's jolt) */
    CALL(baSquash, LW(11), SQ_WINDUP)
    CALL(baWaitMark, LW(11), -8)
    CALL(baHammerPose, 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, LW(5))
    CALL(baWaitJudged, LW(11), LW(10))
    IF_INT_EQUAL(LW(10), 0)
        /* the missed slam: the hammer comes down off the beat and glances off the boards (the miss sound, a puff
         * where it hit), he reels back (M_D_2), dizzy a moment (ba_miss's M_N_7 alone read as standing still
         * 0.7 s, r62_ta2f2) */
        CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_SWING1"), 0)
        CALL(baHammerPose, 3, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, LW(5))
        WAIT_FRAMES(4)
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ACROBAT_MISS1"), 0)
        CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
        ADD(LW(0), 28)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.5f), 0, 0, 0, 0, 0, 0, 0)
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_D_2"))
        CALL(baSquash, LW(11), SQ_WINDUP)
        WAIT_FRAMES(12)
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ATTACK_MISS3"), 0)
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_N_7"))
        CALL(baSquash, LW(11), SQ_LAND)
        WAIT_FRAMES(10)
        CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
        GOTO(40)
    END_IF
    SET_VALUE(LW(1), LW(8))
    ADD(LW(1), 1)
    IF_INT_LESS(LW(1), BEATS_FAULT)
        CALL(baWhose, LW(1), LW(2))
        CALL(baLeadFault, LW(1), LW(6))
        CALL(baArm, LW(2), LW(6))
    END_IF
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_SWING1"), 0)
    CALL(baHammerPose, 3, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, LW(5))
    WAIT_FRAMES(4)
    CALL(baSquash, LW(11), SQ_LAND)
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
    CALL(evt_btl_camera_shake_h, 0, 3, 0, 10, 13)
    CALL_CHILD(ba_prize_here)
    /* the slam's hit-stop on the slammer, and the jolt: the ground bounces his brother up a hop, hammer high */
    CALL(baFreeze, LW(11), 1, 1)
    IF_INT_EQUAL(LW(11), LW(14))
        SET_VALUE(LW(12), LW(15))
    ELSE
        SET_VALUE(LW(12), LW(14))
    END_IF
    BA_JOLT
    WAIT_FRAMES(4)
    CALL(baFreeze, LW(11), 1, 0)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(8)
        CALL(baHammerPose, 0, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, LW(5))
    END_SIBLING_EVENT
    ADD(LW(8), 1)
    IF_INT_LESS(LW(8), BEATS_FAULT)
        GOTO(10)
    END_IF
    /* together: both crouch and leap high, hammers up, and come down slamming as one (both press as they land) */
    CALL(baWaitIdle, -1)
    /* (no baRatingOff here now: the slams' sign is in front of the pair (baRatingSide 2), clear of the leap; taking
     * it off as they crouched cut the last WONDERFUL as it came in, r62_ta2f2) */
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_I_Y"))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_I_Y"))
    CALL(baSquash, LW(14), SQ_WINDUP)
    CALL(baSquash, LW(15), SQ_WINDUP)
    WAIT_FRAMES(8)
    CALL(baArmTogether, FAULT_LEAP)
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(baBusy, LW(15), 1)
    BEGIN_SIBLING_EVENT
        CALL(baSquash, LW(15), SQ_STRETCH)
        CALL(baHammerPose, 0, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
        CALL(btlevtcmd_GetPos, LW(15), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_SetFallAccel, LW(15), FLOAT(0.6f)) /* (0.7: the apex past the top edge, r62_ta2f) */
        CALL(btlevtcmd_JumpPosition, LW(15), LW(0), LW(1), LW(2), FAULT_LEAP, -1)
        CALL(baBusy, LW(15), 0)
    END_SIBLING_EVENT
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(baHammerPose, 0, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    BEGIN_SIBLING_EVENT
        /* (the hammers back as they come down: the hold, 8 before the landing) */
        WAIT_FRAMES(FAULT_LEAP - 8)
        CALL(baHammerPose, 1, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.6f))
    CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), FAULT_LEAP, -1)
    CALL(baWaitTogether, LW(10))
    CALL(baWaitIdle, -1)
    SET_VALUE(LW(7), 1)
    LABEL(40)
    CALL(baWaitIdle, -1)
    IF_INT_EQUAL(LW(7), 0)
        WAIT_FRAMES(2) /* (14: they stood idle 0.6 s after the missed slam, r62_ta2e) */
        CALL(baHammerPose, 1, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
        WAIT_FRAMES(8)
    END_IF
    CALL(baHammerPose, 3, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, LW(5))
    CALL(baSquash, LW(14), SQ_LAND)
    CALL(baSquash, LW(15), SQ_LAND)
    /* the quake as the Quake Hammer's: the line shot on the brothers and every enemy (camera 1 cut the far foe and
     * his star, r62_ta2e), shaking; a line of dust bursts runs from the brothers along the floor to the enemies
     * (the game's kemuri_test), the shockwave. After a missed slam, a weak one: a thud, a little shake, one puff
     * (the full quake read as a hit, r62_ta2e). */
    CALL(baWeapon, 0, LW(13))
    CALL(evt_btl_camera_off_posoffset_manual, 0)
    CALL_CHILD(ba_line_cam)
    IF_INT_EQUAL(LW(7), 0)
        CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
        CALL(evt_btl_camera_shake_h, 0, 2, 0, 10, 13)
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        ADD(LW(0), 24)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.5f), 0, 0, 0, 0, 0, 0, 0)
        GOTO(50)
    END_IF
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_ULTRAQUAKE1"), 0)
    CALL(evt_btl_camera_shake_h, 0, 8, 0, 42, 13)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        ADD(LW(0), 16)
        LOOP(12)
            CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.7998047f), 0, 0, 0, 0, 0, 0, 0)
            ADD(LW(2), 24)
            CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.7998047f), 0, 0, 0, 0, 0, 0, 0)
            ADD(LW(2), -24)
            ADD(LW(0), 26)
            WAIT_FRAMES(2)
        END_LOOP
    END_SIBLING_EVENT
    /* (the quake's hit-stop: both held over their hammers a moment) */
    CALL(baFreeze, LW(14), 1, 1)
    CALL(baFreeze, LW(15), 1, 1)
    WAIT_FRAMES(6)
    CALL(baFreeze, LW(14), 1, 0)
    CALL(baFreeze, LW(15), 1, 0)
    LABEL(50)
    CALL(baPower, HIT_FAULT, LW(14))
    CALL(baWeapon, 0, LW(13))
    CALL(baGoodAny, LW(10))
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_strike_all)
    /* (the quake crowned: its own big EXCELLENT in front of the pair when every press was good; it had no word,
     * the slams' EXCELLENTs before it, r62_ta2f) */
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        /* (high over the brothers' side of the line shot: in front of them, head high, the foes' three "5" stars
         * rose onto its letters, r62_ta2f2) */
        CALL(baRatingSide, 5)
        CALL(baFinale, 2)
        SET_VALUE(LW(11), LW(14))
        CALL_CHILD(ba_prize_here)
    END_IF
    IF_INT_EQUAL(LW(7), 0)
        WAIT_FRAMES(16) /* (the weak quake's "1" stars were still up as the menu came back, r62_ta2f2) */
    END_IF
    WAIT_FRAMES(12)
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL_CHILD(ba_cheer) /* (in the quake's line shot: no cut to the pair) */
    ELSE
        IF_INT_NOT_EQUAL(LW(7), 0)
            /* (every slam good but the landing out of step: the jolt rattles both, dizzy a moment) */
            CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_N_7"))
            CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_N_7"))
            CALL(baSquash, LW(14), SQ_WINDUP)
            CALL(baSquash, LW(15), SQ_WINDUP)
            WAIT_FRAMES(30)
            CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
            CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
        END_IF
    END_IF
    RETURN
EVT_END()

/* Piggyback Smash: the other crouches a run back from the enemy and the one who picked it hops onto his shoulders
 * (the carrier's timed press as he lands); the carrier runs in under the enemy with him up there while the rider
 * charges his hammer (let go as the meter fills, once they're there) and brings it down from above. A good smash
 * goes on: the carrier crouches and springs (his press on the take-off), the rider hammers at the top (his press),
 * twice, the second higher (the finisher); then the rider flips off his shoulders (a Stylish press) and lands
 * beside him. Spiked foes without the spikes, floating ones in reach. A missed hoist: the rider falls back; a weak
 * smash: no ride on; a missed take-off: the carrier buckles and the rider topples off; a missed top: the hammer
 * whiffs and they come down. */
EVT_BEGIN(ba_piggyback)
    /* (ratings in the fixed slot at the top right of the frame, clear of the rider's springs: beside the enemy and
     * behind the carrier they ran off both edges, "OOD", "WONDERFU", under the damage stars, r62_ta2g2) */
    CALL(baRatingSide, 4)
    CALL_CHILD(ba_both_ready)
    /* the hoist and the ride in: one fixed frame from behind the pair to past the enemy (ba_cam homing on the rider
     * tilted up into the valance, ~20% of the picture, r62_ta2g2) */
    CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(15), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(5), LW(6))
        SET_VALUE(LW(5), LW(6))
    END_IF
    SUBTRACT(LW(5), 60)
    CALL(btlevtcmd_GetPos, LW(3), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    ADD(LW(6), 118)
    SET_VALUE(LW(9), 640)
    CALL_CHILD(ba_frame_cam)
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_I_Y"))
    CALL(baSquash, LW(15), SQ_WINDUP)
    CALL(baArm, LW(15), 24)
    CALL(btlevtcmd_GetPos, LW(15), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, LW(15), LW(5))
    ADD(LW(1), LW(5))
    ADD(LW(1), -6)
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1B"))
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.69921875f))
    CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 24, -1)
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY) /* (he stands up as he catches him) */
    CALL(baSquash, LW(15), SQ_LAND)
    CALL(baSquash, LW(14), SQ_LAND)
    CALL(baWaitJudged, LW(15), LW(10))
    IF_INT_EQUAL(LW(10), 0)
        /* (he doesn't catch him: the miss reads at once, the groan and a puff off the rider, who hops home while
         * the carrier staggers; the rider hopped home and posed with no read at all, r66_ta2bros2 piggyback_miss) */
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ACROBAT_MISS1"), 0)
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        ADD(LW(1), 30)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.5f), 0, 0, 0, 0, 0, 0, 0)
        CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_LAND_DAMAGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        SET_VALUE(LW(11), LW(14))
        CALL(baBusy, LW(14), 1)
        BEGIN_SIBLING_EVENT
            CALL_CHILD(ba_hop_home)
        END_SIBLING_EVENT
        SET_VALUE(LW(11), LW(15))
        CALL_CHILD(ba_miss)
        CALL(baWaitIdle, -1)
        RETURN
    END_IF
    SET_VALUE(LW(11), LW(15))
    CALL_CHILD(ba_prize_here)
    /* the ride in: the carrier runs in under the enemy, his brother up on his shoulders charging his hammer (the
     * two moved together: the same speed over the same run) */
    CALL(baHammerPose, 0, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_VOICE_MARIO_POWER2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(baArmHold, LW(14), 36) /* (48 before the "tight" bar; the ride in at 2.5 still arrives first) */
    CALL(baBusy, LW(15), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_GetHomePos, LW(15), EVT_NULLPTR, LW(1), EVT_NULLPTR)
        CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), PIG_UNDER)
        CALL(btlevtcmd_GetPos, LW(15), EVT_NULLPTR, EVT_NULLPTR, LW(2))
        CALL(btlevtcmd_SetMoveSpeed, LW(15), FLOAT(2.5f))
        CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_RUN)
        CALL(btlevtcmd_MovePosition, LW(15), LW(0), LW(1), LW(2), 0, -1, 0)
        CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
        CALL(baBusy, LW(15), 0)
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), PIG_UNDER)
        CALL(btlevtcmd_GetPos, LW(14), EVT_NULLPTR, LW(1), LW(2))
        CALL(btlevtcmd_SetMoveSpeed, LW(14), FLOAT(2.5f))
        CALL(btlevtcmd_MovePosition, LW(14), LW(0), LW(1), LW(2), 0, -1, 0)
        CALL(baBusy, LW(14), 0)
    END_SIBLING_EVENT
    CALL(baWaitMark, LW(14), -12)
    CALL(baHammerPose, 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(baWaitJudged, LW(14), LW(10))
    CALL(baWaitIdle, -1) /* (let go early: the swing comes as they arrive) */
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_SWING1"), 0)
    CALL(baHammerPose, 2, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    WAIT_FRAMES(5)
    CALL(baSquash, LW(15), SQ_LAND)
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
    CALL(baWeapon, 0, LW(13))
    CALL(baPower, HIT_PIGGYBACK, LW(14))
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_strike)
    IF_INT_EQUAL(LW(10), 0)
        /* (a weak smash: he slips off and the carrier staggers under him) */
        WAIT_FRAMES(10)
        CALL(baBusy, LW(14), 1)
        BEGIN_SIBLING_EVENT
            CALL_CHILD(ba_hop_home)
        END_SIBLING_EVENT
        SET_VALUE(LW(11), LW(15))
        CALL_CHILD(ba_miss)
        CALL(baWaitIdle, -1)
        RETURN
    END_IF
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(5), 6)
    CALL_CHILD(ba_hitstop)
    /* the jumps: the carrier springs (his press on the take-off), the rider hammers at the top (his) */
    SET_VALUE(LW(8), 0)
    LABEL(20)
    CALL(baAlive, LW(3), LW(0))
    IF_INT_EQUAL(LW(0), 0)
        GOTO(70)
    END_IF
    /* (a fixed frame on the pair and the enemy, tall enough for the second spring's rider: ba_cam homing on the
     * carrier rose with him past the top of the set, the rider out of the picture, r62_ta2d) */
    CALL(btlevtcmd_GetPos, LW(15), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    SUBTRACT(LW(5), 60)
    CALL(btlevtcmd_GetPos, LW(3), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    ADD(LW(6), 118)
    SET_VALUE(LW(9), 700) /* (620: the second spring's rider and hammer touched the top edge, r62_ta2g2) */
    CALL_CHILD(ba_frame_cam)
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_I_Y"))
    CALL(baSquash, LW(15), SQ_WINDUP)
    CALL(baSquash, LW(14), SQ_WINDUP)
    CALL(baHammerPose, 0, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(baArm, LW(15), 12)
    CALL(baWaitJudged, LW(15), LW(10))
    IF_INT_EQUAL(LW(10), 0)
        /* (the take-off missed: he buckles under his brother, who topples off and tumbles) */
        CALL(btlevtcmd_snd_se, LW(15), STRING("SFX_VOICE_MARIO_LAND_DAMAGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_N_7"))
        CALL(baSquash, LW(15), SQ_LAND)
        SET_VALUE(LW(11), LW(14))
        SET_VALUE(LW(6), PIG_UNDER + 34)
        SET_VALUE(LW(7), 6)
        CALL_CHILD(ba_tumble)
        CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
        CALL(baWaitIdle, -1)
        RETURN
    END_IF
    /* the spring: both up together (the same arc), the rider's hammer back for the top */
    CALL(baArm, LW(14), PIG_JUMP / 2)
    CALL(btlevtcmd_snd_se, LW(15), STRING("SFX_VOICE_MARIO_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(baSquash, LW(15), SQ_STRETCH)
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(15), 1, STRING("M_J_1B"))
    SET_VALUE(LW(6), PIG_JUMP)
    IF_INT_EQUAL(LW(8), 1)
        SET_VALUE(LW(6), PIG_JUMP2) /* (the second jump higher: longer, the same fall) */
        CALL(baArm, LW(14), PIG_JUMP2 / 2)
    END_IF
    CALL(baBusy, LW(15), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, LW(15), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_SetFallAccel, LW(15), FLOAT(0.69921875f))
        CALL(btlevtcmd_JumpPosition, LW(15), LW(0), LW(1), LW(2), LW(6), -1)
        CALL(baSquash, LW(15), SQ_LAND)
        CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
        CALL(baBusy, LW(15), 0)
    END_SIBLING_EVENT
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, LW(14), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.69921875f))
        CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), LW(6), -1)
        CALL(baSquash, LW(14), SQ_LAND)
        CALL(baBusy, LW(14), 0)
    END_SIBLING_EVENT
    CALL(baWaitMark, LW(14), -8)
    CALL(baHammerPose, 1, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    CALL(baWaitJudged, LW(14), LW(10))
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_SWING1"), 0)
    CALL(baHammerPose, 2, LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(14), 1, LW(5))
    IF_INT_EQUAL(LW(10), 0)
        /* (the top missed: the hammer whiffs, they come down, he slides off his brother's shoulders) */
        CALL(baWaitIdle, -1)
        SET_VALUE(LW(11), LW(14))
        SET_VALUE(LW(6), PIG_UNDER + 34)
        SET_VALUE(LW(7), 6)
        CALL_CHILD(ba_tumble)
        CALL(baWaitIdle, -1)
        RETURN
    END_IF
    WAIT_FRAMES(3)
    CALL(evt_snd_sfxon, STRING("SFX_MARIO_HAMMER_HIT_GROUND1"), 0)
    IF_INT_EQUAL(LW(8), 0)
        CALL(baPower, HIT_PIGJUMP, LW(14))
    ELSE
        CALL(baPower, HIT_PIGTOP, LW(14))
        CALL(baFinisher, LW(0))
        IF_INT_NOT_EQUAL(LW(0), 0)
            BEGIN_SIBLING_EVENT
                CALL_CHILD(ba_punch)
            END_SIBLING_EVENT
        END_IF
    END_IF
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_strike)
    SET_VALUE(LW(11), LW(14))
    SET_VALUE(LW(5), 4)
    CALL_CHILD(ba_hitstop)
    CALL(baWaitIdle, -1)
    ADD(LW(8), 1)
    IF_INT_LESS(LW(8), 2)
        GOTO(20)
    END_IF
    LABEL(70)
    /* the dismount: he flips off his brother's shoulders (a Stylish press at the top), landing beside him */
    CALL(baArmStylish, LW(14), 12)
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL(baSquash, LW(14), SQ_STRETCH)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_J_1B"))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_GetHomePos, LW(14), EVT_NULLPTR, LW(1), EVT_NULLPTR)
        CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), PIG_UNDER + 30)
        ADD(LW(2), 6)
        CALL(btlevtcmd_SetFallAccel, LW(14), FLOAT(0.42f))
        CALL(btlevtcmd_JumpPosition, LW(14), LW(0), LW(1), LW(2), 30, -1)
        CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
        CALL(baSquash, LW(14), SQ_LAND)
        CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
        CALL(baBusy, LW(14), 0)
    END_SIBLING_EVENT
    CALL(baWaitJudged, LW(14), LW(7))
    IF_INT_NOT_EQUAL(LW(7), 0)
        CALL(btlevtcmd_AnimeChangePose, LW(14), 1, STRING("M_A_3A"))
        CALL(baStylish, LW(14))
        BEGIN_SIBLING_EVENT
            LOOP(15)
                CALL(btlevtcmd_AddRotate, LW(14), 0, 0, 24)
                WAIT_FRAMES(1)
            END_LOOP
            CALL(btlevtcmd_SetRotate, LW(14), 0, 0, 0)
        END_SIBLING_EVENT
        /* (the carrier hops for joy as he comes down) */
        SET_VALUE(LW(12), LW(15))
        BA_JOLT
    END_IF
    CALL(baWaitIdle, -1)
    CALL(baFinisher, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL_CHILD(ba_pose_end) /* (ba_victory: the pan past the left curtain, then 0.4 s, r62_ta2g4) */
    END_IF
    CALL(baWaitIdle, -1)
    RETURN
EVT_END()

/* Spotlight Encore: under the stage light the brothers hop in place in turn and strike the Jump's Stylish poses
 * at the top (a press as the pose peaks, up to four): each good one is a Stylish for the crowd's Star Power. A
 * curtain call (the appeal), then a little stomp from the one who picked it. */
EVT_BEGIN(ba_encore)
    /* (the camera close on the pair: the stage's wide shot kept them ~20 pixels tall through the hops, r62_ta2b;
     * a fixed frame, room for the "Stylish!" beside them toward the middle: homing on Mario tilted up into the
     * valance with his hops, r62_ta2d) */
    /* (the stomp's rating in the top slot of its frame: beside the enemy GREAT sat against the right edge, the "2"
     * star on its G, r62_ta2g2; "Stylish!" still beside them toward the middle) */
    CALL(baRatingSide, 3)
    CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, LW(15), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(5), LW(6))
        SET_VALUE(LW(0), LW(5))
        SET_VALUE(LW(5), LW(6))
        SET_VALUE(LW(6), LW(0))
    END_IF
    SUBTRACT(LW(5), 50)
    ADD(LW(6), 200)
    SET_VALUE(LW(9), 520)
    CALL_CHILD(ba_frame_cam)
    CALL(baKeep, LW(3)) /* (the foe in the dance's picture: the pair alone left the foes out, r64_ta2bros) */
    CALL(evt_batstage_light_set_player_on, 0)
    WAIT_FRAMES(10)
    SET_VALUE(LW(8), 0)
    LABEL(10)
    CALL(baWhose, LW(8), LW(11))
    CALL(baWaitIdle, LW(11))
    /* (a hop that stays in the stage's opening: 1.0 x 24^2 / 8, about 72 high, its peak at 12 (the 30-frame one at
     * 0.7 was as high, but floaty); the 42-frame one went out of the top of the picture, r62_ta2b) */
    CALL(baArmStylish, LW(11), 12)
    CALL(baSquash, LW(11), SQ_STRETCH)
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_J_1B"))
    CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
    CALL(baBusy, LW(11), 1)
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_SetFallAccel, LW(11), FLOAT(1.0f))
        CALL(btlevtcmd_JumpPosition, LW(11), LW(0), LW(1), LW(2), 24, -1)
        CALL(baSquash, LW(11), SQ_LAND)
        CALL(btlevtcmd_AnimeChangePoseType, LW(11), 1, BTL_POSE_STAY)
        CALL(baBusy, LW(11), 0)
    END_SIBLING_EVENT
    CALL(baWaitJudged, LW(11), LW(10))
    IF_INT_EQUAL(LW(10), 0)
        /* (the miss shows at once: the crowd's groan and the flop at the top; nothing showed it, r62_ta2b) */
        CALL(evt_snd_sfxon, STRING("SFX_BTL_ACROBAT_MISS1"), 0)
        CALL(btlevtcmd_AnimeChangePose, LW(11), 1, STRING("M_D_2"))
        /* (and reads: a puff where the pose should have been and a squash as he flops; the build26 miss showed
         * ~0.8 s of nothing in the spotlight, r62_ta2d) */
        CALL(baSquash, LW(11), SQ_WINDUP)
        CALL(btlevtcmd_GetPos, LW(11), LW(0), LW(1), LW(2))
        ADD(LW(1), 30)
        CALL(evt_eff, 0, STRING("kemuri_test"), 4, LW(0), LW(1), LW(2), FLOAT(0.5f), 0, 0, 0, 0, 0, 0, 0)
        GOTO(40)
    END_IF
    CALL(baStylishPose, LW(8), LW(5))
    CALL(btlevtcmd_AnimeChangePose, LW(11), 1, LW(5))
    CALL(baStylish, LW(11))
    /* (and its rating, in the top slot: beats 1-4 showed only the one "Stylish!", r64_ta2bros) */
    CALL_CHILD(ba_prize_here)
    /* (his brother hops for him: the next one up) */
    IF_INT_EQUAL(LW(11), LW(14))
        SET_VALUE(LW(12), LW(15))
    ELSE
        SET_VALUE(LW(12), LW(14))
    END_IF
    BA_JOLT
    ADD(LW(8), 1)
    IF_INT_LESS(LW(8), BEATS_ENCORE)
        GOTO(10)
    END_IF
    LABEL(40)
    CALL(baWaitIdle, -1)
    IF_INT_EQUAL(LW(10), 0)
        CALL_CHILD(ba_miss)
    END_IF
    /* the curtain call */
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_APPEAL)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_APPEAL)
    CALL(btlevtcmd_snd_se, LW(14), STRING("SFX_MARIO_APPEAL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_AudienceAppeal, LW(14))
    WAIT_FRAMES(24)
    CALL(evt_batstage_light_set_player_off)
    CALL(btlevtcmd_AnimeChangePoseType, LW(14), 1, BTL_POSE_STAY)
    CALL(btlevtcmd_AnimeChangePoseType, LW(15), 1, BTL_POSE_STAY)
    /* (the stomp in a fixed frame on Mario and the enemy, its rating beside him: EXCELLENT over the enemy ran
     * through Mario's bounce, r62_ta2d) */
    CALL(btlevtcmd_GetPos, LW(14), LW(5), EVT_NULLPTR, EVT_NULLPTR)
    SUBTRACT(LW(5), 50)
    CALL(btlevtcmd_GetPos, LW(3), LW(6), EVT_NULLPTR, EVT_NULLPTR)
    ADD(LW(6), 180) /* (the rating beside him whole: GREAT's T cut at the edge, the star on its G, r62_ta2g) */
    SET_VALUE(LW(9), 520)
    CALL_CHILD(ba_frame_cam)
    /* the little stomp */
    SET_VALUE(LW(11), LW(14))
    CALL(baSpot, LW(11), LW(6), LW(7))
    CALL_CHILD(ba_ready)
    CALL(baWeapon, 0, LW(13))
    CALL(baArm, LW(14), 26)
    SET_VALUE(LW(6), 26)
    CALL(baSquash, LW(14), SQ_STRETCH)
    CALL_CHILD(ba_stomp_in)
    CALL(baSquash, LW(14), SQ_LAND)
    CALL(baWaitJudged, LW(14), LW(10))
    CALL(baPower, HIT_ENCORE, LW(14))
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_strike)
    IF_INT_NOT_EQUAL(LW(10), 0)
        SET_VALUE(LW(5), 4)
        CALL_CHILD(ba_hitstop)
    END_IF
    CALL(baBusy, LW(14), 1)
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_hop_home)
    END_SIBLING_EVENT
    CALL(baWaitIdle, -1)
    RETURN
EVT_END()

/* Every Bros. Attack: the target, the FP, the other's move; the move's own script with the ticker beside it;
 * both brothers home. */
EVT_BEGIN(bros_attack_event)
    SET_VALUE(LW(14), BTL_UNIT_SELF)
    SET_VALUE(LW(15), BTL_UNIT_SELF)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_AttackDeclare, BTL_UNIT_SELF, LW(3), LW(4))
    CALL(btlevtcmd_WaitGuardMove)
    CALL(baBegin, LW(12), LW(14), LW(15), LW(9))
    IF_INT_EQUAL(LW(9), -1)
        SET_VALUE(LW(14), BTL_UNIT_SELF)
        SET_VALUE(LW(15), BTL_UNIT_SELF)
        GOTO(99)
    END_IF
    CALL(baPaid, BTL_UNIT_SELF, -1, LW(10))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF) /* (once the move is sure: no FP lost) */
    CALL(baPaid, BTL_UNIT_SELF, LW(10), EVT_NULLPTR)
    CALL(btlevtcmd_StopWaitEvent, LW(14))
    CALL(btlevtcmd_StopWaitEvent, LW(15))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, LW(14), 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    BEGIN_SIBLING_EVENT
        CALL(baTick)
    END_SIBLING_EVENT
    SWITCH(LW(9))
        CASE_EQUAL(BA_LEAPFROG)
            CALL_CHILD(ba_leapfrog)
        CASE_EQUAL(BA_CATAPULT)
            CALL_CHILD(ba_catapult)
        CASE_EQUAL(BA_PINWHEEL)
            CALL_CHILD(ba_pinwheel)
        CASE_EQUAL(BA_EMBER)
            CALL_CHILD(ba_ember)
        CASE_EQUAL(BA_FAULT)
            CALL_CHILD(ba_fault)
        CASE_EQUAL(BA_PIGGYBACK)
            CALL_CHILD(ba_piggyback)
        CASE_EQUAL(BA_ENCORE)
            CALL_CHILD(ba_encore)
    END_SWITCH
    CALL(baWaitIdle, -1)
    /* (the last sign goes as they head home: fading over the walk read as an idle tail, Pinwheel r62_ta2g) */
    CALL(baRatingFade)
    CALL(baHomeInView, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL_CHILD(ba_home_cam)
    END_IF
    CALL(baBusy, LW(15), 1)
    SET_VALUE(LW(11), LW(15))
    BEGIN_SIBLING_EVENT
        CALL_CHILD(ba_walk_home)
    END_SIBLING_EVENT
    SET_VALUE(LW(11), LW(14))
    CALL_CHILD(ba_walk_home)
    CALL(baWaitIdle, -1)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(baEnd)
    CALL(btlevtcmd_ResetFaceDirection, LW(14))
    CALL(btlevtcmd_ResetFaceDirection, LW(15))
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, LW(14))
    CALL(btlevtcmd_StartWaitEvent, LW(15))
    RETURN
EVT_END()
