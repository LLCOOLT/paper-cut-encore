/* Jerry in battle: poses, moves and numbers. Included by port/src/common/luigi_jerry_pc.c. */
#define FUSE_FRAMES 150   /* 2.5 s */
#define BLAST_REACH 60.0f /* the Blast points' reach around him */

/* His new animations (the pack's lit walk, swell, throw follow-through and salute); 0: the nearest older poses */
#ifndef JERRY_NEW_POSES
#define JERRY_NEW_POSES 1
#endif
#if JERRY_NEW_POSES
#define JP_LWALK "L_2"
#define JP_SWELL "A_3"
#define JP_FOLLOW "A_1C"
#define JP_APPEAL "O_2"
#else
#define JP_LWALK "L_1"
#define JP_SWELL "A_2A"
#define JP_FOLLOW "A_1B"
#define JP_APPEAL "O_1"
#endif

static char* const kPoses[15] = {"Z_1", "S_1", "W_1", "R_1", "J_1A", "J_1B", "N_1", "T_1",
                                 "D_1", "D_4", "S_1", "S_1", "D_2", "W_2", "R_2"};

static PoseTableEntry kBattlePoses[] = {
    {9, "D_5"}, {2, "D_5"}, {3, "X_1"}, {4, "D_2"}, {5, "X_1"}, {1, "N_1"}, {27, "D_3"},
    {BTL_POSE_NORMAL, "S_1"}, {37, "G_2"}, {31, "G_1"}, {BTL_POSE_DAMAGE, "D_1"},
    {BTL_POSE_WALK, "W_1"}, {BTL_POSE_RUN, "R_1"}, {BTL_POSE_PERIL, "D_2"}, {BTL_POSE_DANGER, "D_2"},
    {BTL_POSE_ESCAPE_FAIL, "D_4"}, {BTL_POSE_ESCAPE_FAIL_END, "D_2"}, {BTL_POSE_TALK, "T_1"},
    {BTL_POSE_ITEM_USE, "I_1"}, {BTL_POSE_COMMAND_WAIT, "C_1"}, {BTL_POSE_APPEAL, "O_1"},
    {BTL_POSE_ZERO_GRAVITY, "J_1B"}, {49, "J_1A"}, {BTL_POSE_DEFEND, "G_1"}, {BTL_POSE_STAY_DEFAULT, "S_1"},
};

static BattleWeapon sLitFuse, sBigBang, sShortFuse, sDemolition, sFirst;
/* the party menu's rows, in rank order (Normal: 2 rows, Super: 3, Ultra: 4): Big Bang comes with Super and
   Demolition with Ultra, as in battle */
static BattleWeapon* sWaza[4] = {&sLitFuse, &sShortFuse, &sBigBang, &sDemolition};
static BattleUnitKind sKind;
static BattleUnitKindPart sParts[1];
static BattleDataEntry sData[16];

static int inSlot(void) {
    const PortSlFriend* f = portSlFriendInSlot(SLOT);
    return f != NULL && f->id == PORT_SL_FRIEND_JERRY;
}

/* superluigi_ch02_aurora.c: Lit Fuse on a lit Hissguard (the mid-boss's gimmick) */
__attribute__((weak)) int portSlC2LitGuard(BattleUnit* target) {
    (void)target;
    return 0;
}

/* Embers off his fuse: a few of the game's fire sparks (PM64's ember effect, as a burning unit throws) rising from the
 * fuse's tip, never the electrified status's lightning ring (eff_spark), which read as an electric shock on a
 * Bob-omb. Short-lived, so a burst left behind as he moves makes a trail. */
static void embers(float x, float y, float z, int count, float spread) {
    effFireSparkN64Entry(0, count + 1, 26, x, y, z, spread, spread * 0.6f, 1.6f, 1.0f, 1.0f);
}

/* in: x y z (his fuse's tip), count, spread */
static USER_FUNC(jerry_embers) {
    (void)isFirstCall;
    embers(evtGetFloat(event, event->args[0]), evtGetFloat(event, event->args[1]), evtGetFloat(event, event->args[2]),
           evtGetValue(event, event->args[3]), evtGetFloat(event, event->args[4]));
    return EVT_RETURN_DONE;
}

/* in: self, target unit, part: out: x y z, where a bomb stops in front of it (Bobbery's own spot,
 * unit_party_sanders.c _get_bomb_hit_position: the target's slap-hit offset, so he stands at its face and not inside
 * it, as GetHitPos left him) */
static USER_FUNC(jerry_bomb_hit_pos) {
    BattleUnit* u = BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, event->args[1])));
    f32 x = 0.0f, y = 0.0f, z = 0.0f;
    (void)isFirstCall;
    if (u != NULL) {
        BtlUnit_GetPos(u, &x, &y, &z);
        x += u->faceDirection * (u->bintaHitOffset.x * u->sizeMultiplier);
        y += u->bintaHitOffset.y * u->sizeMultiplier;
        z += u->bintaHitOffset.z * u->sizeMultiplier;
    }
    evtSetFloat(event, event->args[3], x);
    evtSetFloat(event, event->args[4], y);
    evtSetFloat(event, event->args[5], z);
    return EVT_RETURN_DONE;
}

/* A sibling's child while his fuse burns in battle: embers off the tip every few frames, until the sibling is deleted
 * (LW(8) the gap; LW(9) how many a burst) */
static EVT_BEGIN(jerry_fizz)
    LOOP(0)
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(3))
        ADD(LW(1), LW(3))
        CALL(jerry_embers, LW(0), LW(1), LW(2), LW(9), FLOAT(6.0f))
        WAIT_FRAMES(LW(8))
    END_LOOP
    RETURN
EVT_END()

/* ======================================================================
 * Battle
 * ====================================================================== */

static void addMove(BattleCommand* command, s32* count, BattleWeapon* weapon) {
    command->weapon[*count].index = -1;
    command->weapon[*count].itemId = 0;
    command->weapon[*count].weapon = weapon;
    command->weapon[*count].enabled = 0;
    command->weapon[*count].icon = weapon->icon;
    command->weapon[*count].name = msgSearch(weapon->name);
    (*count)++;
}

/* His battle menu (unit data tag 1): Lit Fuse and Short Fuse, Big Bang from Super and Demolition from Ultra (as
   the party menu) */
static void makeMenu(BattleCommand* command, s32* count) {
    const short rank = pouchGetPtr()->partyData[SLOT].attackLevel;
    addMove(command, count, &sLitFuse);
    addMove(command, count, &sShortFuse);
    if (rank >= 1) {
        addMove(command, count, &sBigBang);
    }
    if (rank >= 2) {
        addMove(command, count, &sDemolition);
    }
}

/* in: a unit: out: 1 if it is a lit Hissguard Lit Fuse sets off on the spot */
static USER_FUNC(jerry_lit_guard) {
    BattleUnit* u = BattleGetUnitPtr(_battleWorkPointer, evtGetValue(event, event->args[0]));
    (void)isFirstCall;
    evtSetValue(event, event->args[1], u != NULL ? portSlC2LitGuard(u) : 0);
    return EVT_RETURN_DONE;
}

/* After a blast: thrown off the top of the screen, he falls back to his
 * place; A as he lands for a Stylish bounce (as Bobbery's) */
static EVT_BEGIN(jerry_blown_home)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1A"))
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(30)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1B"))
    END_SIBLING_EVENT
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.4f))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL_CHILD(portSlFriendFaceTo)
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 90, -1)
    END_SIBLING_EVENT
    WAIT_FRAMES(60)
    DELETE_EVENT(LW(15))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(5), LW(6), LW(7))
    CALL(btlevtcmd_GetStageSize, EVT_NULLPTR, LW(8), EVT_NULLPTR)
    ADD(LW(6), LW(8))
    DIVIDE(LW(6), 2)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(5), LW(6), LW(7))
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.25f))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, -1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF) /* (down at his place: to the foes for the bounce) */
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.7f))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 16, -1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_ACRStart, BTL_UNIT_SELF, 0, 15, 15, 15)
    CALL(btlevtcmd_ACRGetResult, LW(6), LW(7))
    CALL(btlevtcmd_WaitEventEnd, LW(15))
    IF_INT_GREATER_OR_EQUAL(LW(6), 2)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
        /* (the move's own weapon, LW(12), which every caller sets: the first strike has no command menu, and asking
           it for the weapon gave NULL, a crash as the Stylish was declared: 0.7.1, the Pit) */
        CALL(btlevtcmd_AudienceDeclareAcrobatResult, LW(12), 1, 0, 0, 0)
        /* (his hops for joy are the clip's own: no squash of the unit) */
        WAIT_FRAMES(42)
    ELSE
        /* bowled over by the landing and back up onto his feet (his own clips) */
        CALL(evt_audience_acrobat_notry)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("D_3"))
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_BTL_THUNDERS_DOWN1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        WAIT_FRAMES(24)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("D_4"))
        WAIT_FRAMES(24)
    END_IF
    RETURN
EVT_END()

/* Lit Fuse (Bobbery's Bomb's choreography, his own sounds): he rears back
 * with the fuse lit while the meter fills (hold A, let go as it lights), walks
 * up to the foe with it fizzing, swells, and goes off on it; the blast throws
 * him up and he falls back to his place. Explosive: a spiky foe is hit safely. */
static EVT_BEGIN(jerry_lit_fuse)
    CALL(btlevtcmd_JumpSetting, BTL_UNIT_SELF, 20, FLOAT(0.0f), FLOAT(0.69921875f))
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_AttackDeclare, BTL_UNIT_SELF, LW(3), LW(4))
    CALL(btlevtcmd_WaitGuardMove)
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    /* the fuse meter: hold A and let go as it lights */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
        SET_VALUE(LW(1), 50)
        CASE_EQUAL(-1)
        SET_VALUE(LW(1), 32)
        CASE_EQUAL(0)
        SET_VALUE(LW(1), 26)
        CASE_EQUAL(1)
        SET_VALUE(LW(1), 20)
        CASE_DEFAULT
        SET_VALUE(LW(1), 12)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, 2, 100, LW(1), 0, 100, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 15)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 15, 1, 0)
    /* the fuse catches and he sets himself, lit and planted (L_1, Bobbery's Bomb: no wind-up, no throw) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("L_1"))
    WAIT_FRAMES(22)
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
    /* the fuse catches: embers off it from here to the blast (the held pose isn't a still picture) */
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        SET_VALUE(LW(8), 8)
        SET_VALUE(LW(9), 3)
        CALL_CHILD(jerry_fizz)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        LOOP(0)
            CALL(btlevtcmd_AcGetOutputParam, 0, LW(1))
            IF_INT_NOT_EQUAL(LW(1), 0)
                BREAK_LOOP
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_WaitEventEnd, LW(15))
    CALL(btlevtcmd_ResultAC)
    /* off he goes, fuse fizzing, up to the foe (a spiky one that hurts first: the move still lands) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_LWALK))
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_WAIT1"), LW(13))
    /* (he stops at the foe's face, Bobbery's spot: from GetHitPos he walked half into it) */
    CALL(jerry_bomb_hit_pos, BTL_UNIT_SELF, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetStatusMg, BTL_UNIT_SELF, LW(6))
    MULTIPLY_FLOAT(LW(6), 20)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    CALL(btlevtcmd_TransStageFloorPosition, LW(0), LW(1), LW(2))
    ADD(LW(2), 5)
    CALL(btlevtcmd_SetMoveSoundDataWork, BTL_UNIT_SELF, STRING("SFX_ENM_BOMB_MOVE1"), 0, 0, -1, -1, 0, 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 90, -2, 1)
    /* there: he swells, shaking, the camera in close; the fuse spits faster as it runs out */
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_SWELL))
    DELETE_EVENT(LW(14))
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        SET_VALUE(LW(8), 4)
        SET_VALUE(LW(9), 4)
        CALL_CHILD(jerry_fizz)
    END_SIBLING_EVENT
    WAIT_FRAMES(40)
    DELETE_EVENT(LW(14))
    CALL(evt_snd_sfxoff, LW(13))
    /* the blast: his own (the enemy Bob-omb's burst, bigger on a good command) */
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_ATTACK2"), 0)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(6))
    DIVIDE(LW(6), 2)
    ADD(LW(1), LW(6))
    CALL(btlevtcmd_GetResultAC, LW(6))
    IF_BITS_SET(LW(6), 2)
        CALL(evt_eff64, STRING(""), STRING("bomb_n64"), 1, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
    ELSE
        CALL(evt_eff64, STRING(""), STRING("bomb_n64"), 0, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
    END_IF
    CALL(evt_btl_camera_shake_h, 0, 4, 0, 10, 13)
    CALL(btlevtcmd_StageDispellFog)
    CALL(jerry_lit_guard, LW(3), LW(9))
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), 256, LW(5))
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
        GOTO(90)
    END_IF
    CALL(btlevtcmd_GetResultAC, LW(6))
    IF_BITS_SET(LW(6), 2)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(90)
    CALL(btlevtcmd_StopAC)
    /* thrown up by his own blast, he comes down at his place (A as he lands: a Stylish bounce) */
    CALL_CHILD(jerry_blown_home)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Big Bang: he winds himself up (faster as the gauge nears full) while it is mashed, and bursts
 * where he stands: every foe is caught in it. */
static EVT_BEGIN(jerry_big_bang)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_AttackDeclareAll, BTL_UNIT_SELF)
    CALL(btlevtcmd_WaitGuardMove)
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    /* to the middle of the stage, in front of the foes */
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(5.0f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    SET_VALUE(LW(0), 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2A"))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    /* mash A to fill the blast gauge */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
        SET_VALUE(LW(0), 300)
        SET_VALUE(LW(1), 20)
        SET_VALUE(LW(2), 20)
        CASE_EQUAL(-1)
        SET_VALUE(LW(0), 255)
        SET_VALUE(LW(1), 17)
        SET_VALUE(LW(2), 23)
        CASE_EQUAL(0)
        SET_VALUE(LW(0), 225)
        SET_VALUE(LW(1), 16)
        SET_VALUE(LW(2), 24)
        CASE_DEFAULT
        SET_VALUE(LW(0), 180)
        SET_VALUE(LW(1), 14)
        SET_VALUE(LW(2), 28)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, 1, LW(0), 178, LW(1), LW(2), 15, 46, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetGaugeParam, 45, 75, 100, 100)
    CALL(btlevtcmd_AcSetFlag, 64)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)
    WAIT_FRAMES(22)
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK2"), LW(13))
    /* he winds himself up hard while the gauge fills (A_2A: his key cranking round, a stamp each half turn, the
       fuse spitting), the fizz climbing in pitch as it fills (Bobbery's Bob-ombast climb), embers off the fuse; his
       own clip only: no swell or wobble of the unit */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        SET_VALUE(LW(7), 0)
        SET_VALUE(LW(8), 0)
        LOOP(0)
            CALL(btlevtcmd_AcGetOutputParam, 1, LW(0))
            /* nearly full: the second stage (A_2C: cranking twice as fast, stamping on every quarter turn), once */
            IF_INT_EQUAL(LW(8), 0)
                IF_INT_GREATER_OR_EQUAL(LW(0), 70)
                    SET_VALUE(LW(8), 1)
                    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2C"))
                END_IF
            END_IF
            MULTIPLY(LW(0), 40)
            CALL(evt_snd_sfx_pit, LW(13), LW(0))
            ADD(LW(7), 1)
            SET_VALUE(LW(0), LW(7))
            MODULO(LW(0), 5)
            IF_INT_EQUAL(LW(0), 0)
                CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
                CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(6))
                ADD(LW(1), LW(6))
                CALL(jerry_embers, LW(0), LW(1), LW(2), 4, FLOAT(10.0f))
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    DELETE_EVENT(LW(15))
    CALL(evt_snd_sfxoff, LW(13))
    /* the burst: he crouches to spring (A_2B) and goes off */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
    WAIT_FRAMES(4)
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK4"), 0)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetResultAC, LW(6))
    IF_BITS_SET(LW(6), 2)
        CALL(evt_eff, STRING(""), STRING("sandars"), 3, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
    ELSE
        CALL(evt_eff, STRING(""), STRING("sandars"), 4, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
    END_IF
    CALL(btlevtcmd_StageDispellFog)
    CALL(evt_btl_camera_shake_h, 0, 10, 0, 20, 13)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    /* every foe in turn */
    LABEL(10)
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(6))
    IF_INT_NOT_EQUAL(LW(6), 1)
        IF_INT_EQUAL(LW(6), 3)
            CALL(btlevtcmd_StartAvoid, LW(3), 38)
        END_IF
        IF_INT_EQUAL(LW(6), 6)
            CALL(btlevtcmd_StartAvoid, LW(3), 39)
        END_IF
        IF_INT_EQUAL(LW(6), 2)
            CALL(btlevtcmd_StartAvoid, LW(3), 40)
        END_IF
        GOTO(50)
    END_IF
    CALL(btlevtcmd_GetResultAC, LW(0))
    IF_BITS_SET(LW(0), 2)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(50)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(10)
    END_IF
    CALL(btlevtcmd_StopAC)
    CALL_CHILD(jerry_blown_home)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Short Fuse: hunkered down, he winds himself up with his key (rotate the
 * stick until the fuse catches), springs up charged and passes it to Luigi:
 * his next attack does more (a charge) */
static EVT_BEGIN(jerry_short_fuse)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3A"))
    /* rotate the stick: the game's stick-rotate command */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-1)
        SET_VALUE(LW(1), 3)
        CASE_EQUAL(0)
        SET_VALUE(LW(1), 4)
        CASE_DEFAULT
        SET_VALUE(LW(1), 5)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, 8, 150, 0, LW(1), 3, 5, 120, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 9, 1, 0)
    WAIT_FRAMES(22)
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK2"), LW(13))
    CALL(btlevtcmd_StartAC, 1)
    /* each turn of the key, a spark off his fuse: the command shows no count of its own */
    BEGIN_SIBLING_EVENT
        SET_VALUE(LW(8), 1)
        LOOP(0)
            CALL(btlevtcmd_GetResultAC, LW(6))
            IF_BITS_CLEAR(LW(6), 1)
                BREAK_LOOP
            END_IF
            CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
            IF_INT_GREATER(LW(7), LW(8))
                SET_VALUE(LW(8), LW(7))
                /* (embers off the fuse, not the colored stars: a fuse catching, not a reward) */
                CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
                CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(9))
                ADD(LW(1), LW(9))
                CALL(jerry_embers, LW(0), LW(1), LW(2), 6, FLOAT(10.0f))
                CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_ResultAC)
    CALL(evt_snd_sfxoff, LW(13))
    CALL(btlevtcmd_StopAC)
    /* he springs up, charged */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3B"))
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK3"), 0)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    ADD(LW(1), 20)
    CALL(evt_eff, 0, STRING("sandars"), 5, LW(0), LW(1), LW(2), 60, 0, 0, 0, 0, 0, 0, 0)
    WAIT_FRAMES(20)
    /* and hops over to Luigi to hand the spark on (the charge lands as he lands beside him), then hops back: the
       charge reads as his, not as something that happens to Luigi on its own */
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(9), LW(10), LW(11))
    IF_INT_GREATER(LW(9), LW(0))
        ADD(LW(0), 26)
    ELSE
        SUBTRACT(LW(0), 26)
    END_IF
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.7f))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(8)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1B"))
    END_SIBLING_EVENT
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 16, -1)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("S_1"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_LANDING1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(9))
    ADD(LW(1), LW(9))
    CALL(jerry_embers, LW(0), LW(1), LW(2), 10, FLOAT(16.0f))
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
    CALL(btlevtcmd_GetResultAC, LW(6))
    IF_BITS_SET(LW(6), 2)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), PTR(&sShortFuse), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    WAIT_FRAMES(24)
    /* back to his place */
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL_CHILD(portSlFriendFaceTo)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(8)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1B"))
    END_SIBLING_EVENT
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 16, -1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_LANDING1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    WAIT_FRAMES(10)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Demolition: the charges packed (in: the buttons pressed right, 0-3): the foe's Defense drops 1 a charge for 2
   turns (the weapon's own Defense change, applied as it hits; none on a miss) */
static USER_FUNC(jerry_demo_charges) {
    s32 n = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    n = n < 0 ? 0 : n > 3 ? 3 : n;
    sDemolition.defChangeChance = n > 0 ? 100 : 0;
    sDemolition.defChangeTime = n > 0 ? 2 : 0;
    sDemolition.defChangeStrength = (s8)-n;
    printf("[jerry] Demolition: %d charge(s) packed, Defense -%d for %d turns\n", (int)n, (int)n, n > 0 ? 2 : 0);
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* Demolition (Ultra; the design is at the top of the file): fuse lit, he marches up to the foe's face, sets his
 * shoulder to its armour and packs the charge (the buttons in order, a tamp for each), and goes off on it */
static EVT_BEGIN(jerry_demolition)
    CALL(btlevtcmd_JumpSetting, BTL_UNIT_SELF, 20, FLOAT(0.0f), FLOAT(0.69921875f))
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_AttackDeclare, BTL_UNIT_SELF, LW(3), LW(4))
    CALL(btlevtcmd_WaitGuardMove)
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    /* the fuse catches: he sets himself, lit (L_1), embers off it from here to the blast */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("L_1"))
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        SET_VALUE(LW(8), 8)
        SET_VALUE(LW(9), 3)
        CALL_CHILD(jerry_fizz)
    END_SIBLING_EVENT
    WAIT_FRAMES(24)
    /* up to the foe's face on his lit march (Bobbery's spot, as Lit Fuse) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_LWALK))
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_WAIT1"), LW(13))
    CALL(jerry_bomb_hit_pos, BTL_UNIT_SELF, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetStatusMg, BTL_UNIT_SELF, LW(6))
    MULTIPLY_FLOAT(LW(6), 14)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    CALL(btlevtcmd_TransStageFloorPosition, LW(0), LW(1), LW(2))
    ADD(LW(2), 5)
    CALL(btlevtcmd_SetMoveSoundDataWork, BTL_UNIT_SELF, STRING("SFX_ENM_BOMB_MOVE1"), 0, 0, -1, -1, 0, 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 90, -2, 1)
    /* there: his shoulder to its armour, feet dug in, heaving (A_4A); the camera in close */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_4A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_LANDING1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    /* each button pressed right: one hard tamp of the charge (A_4B), a clank and a spit of embers off the fuse (the
       press count, live from the command: a count left from an earlier command followed down first) */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
        LOOP(0)
            CALL(btlevtcmd_AcGetOutputParam, 0, LW(6))
            IF_INT_LESS(LW(6), LW(7))
                SET_VALUE(LW(7), LW(6))
            END_IF
            IF_INT_GREATER(LW(6), LW(7))
                SET_VALUE(LW(7), LW(6))
                CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_4B"))
                WAIT_FRAMES(6) /* (the ram lands) */
                CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_STG7_CRANE_BUTTON_PUSH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
                CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
                CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
                CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(9))
                ADD(LW(1), LW(9))
                CALL(jerry_embers, LW(0), LW(1), LW(2), 7, FLOAT(12.0f))
                WAIT_FRAMES(8)
                CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_4A"))
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    /* the buttons shown, in order (Vivian's Veil's command), three of them; the time by difficulty */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
        SET_VALUE(LW(0), 300)
        CASE_EQUAL(-1)
        SET_VALUE(LW(0), 240)
        CASE_EQUAL(0)
        SET_VALUE(LW(0), 200)
        CASE_EQUAL(1)
        SET_VALUE(LW(0), 160)
        CASE_DEFAULT
        SET_VALUE(LW(0), 120)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, LW(0), 1, 3, -3, 3, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 2)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 10, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(10))
    CALL(btlevtcmd_GetResultAC, LW(0))
    WAIT_FRAMES(14) /* (the last tamp lands) */
    DELETE_EVENT(LW(15))
    IF_BITS_CLEAR(LW(0), 2)
        SET_VALUE(LW(10), 0)
    END_IF
    CALL(jerry_demo_charges, LW(10))
    /* the last of the fuse: he draws himself up against it (A_3), the fuse spitting faster as it runs out */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_SWELL))
    DELETE_EVENT(LW(14))
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        SET_VALUE(LW(8), 4)
        SET_VALUE(LW(9), 4)
        CALL_CHILD(jerry_fizz)
    END_SIBLING_EVENT
    WAIT_FRAMES(40)
    DELETE_EVENT(LW(14))
    CALL(evt_snd_sfxoff, LW(13))
    /* the blast: the big burst once any charge went in */
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_ATTACK2"), 0)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(6))
    DIVIDE(LW(6), 2)
    ADD(LW(1), LW(6))
    IF_INT_GREATER(LW(10), 0)
        CALL(evt_eff64, STRING(""), STRING("bomb_n64"), 1, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
        CALL(evt_btl_camera_shake_h, 0, 8, 0, 16, 13)
    ELSE
        CALL(evt_eff64, STRING(""), STRING("bomb_n64"), 0, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
        CALL(evt_btl_camera_shake_h, 0, 4, 0, 10, 13)
    END_IF
    CALL(btlevtcmd_StageDispellFog)
    CALL(jerry_lit_guard, LW(3), LW(9))
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), 256, LW(5))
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
        GOTO(90)
    END_IF
    IF_INT_GREATER(LW(10), 0)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(90)
    CALL(btlevtcmd_StopAC)
    /* thrown up by his own blast, he comes down at his place (A as he lands: a Stylish bounce) */
    CALL_CHILD(jerry_blown_home)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* His field first strike (the Blast caught a foe): he runs in, fuse lit, and goes off on it */
static EVT_BEGIN(jerry_first_attack)
    CALL(btlevtcmd_GetFirstAttackTarget, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    SET_VALUE(LW(12), PTR(&sFirst))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    WAIT_FRAMES(40)
    /* in on his lit walk (L_1 is a standing pose: it slid him across the stage), fuse spitting, to the foe's face */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_LWALK))
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        SET_VALUE(LW(8), 6)
        SET_VALUE(LW(9), 3)
        CALL_CHILD(jerry_fizz)
    END_SIBLING_EVENT
    CALL(jerry_bomb_hit_pos, BTL_UNIT_SELF, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetStatusMg, BTL_UNIT_SELF, LW(6))
    MULTIPLY_FLOAT(LW(6), 20)
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), LW(6))
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(5.0f))
    CALL(btlevtcmd_SetMoveSoundDataWork, BTL_UNIT_SELF, STRING("SFX_ENM_BOMB_MOVE1"), 0, 0, -1, -1, 0, 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 0, -2, 1)
    /* there: the last of his fuse (A_3: he sets his feet, draws himself up and the fuse burns down) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_SWELL))
    WAIT_FRAMES(40)
    DELETE_EVENT(LW(14))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
    WAIT_FRAMES(4)
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK3"), 0)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    ADD(LW(1), 12)
    CALL(evt_eff64, STRING(""), STRING("bomb_n64"), 1, LW(0), LW(1), LW(2), 0, 0, 0, 0, 0, 0, 0, 0)
    CALL(evt_btl_camera_shake_h, 0, 5, 0, 10, 13)
    CALL(btlevtcmd_StageDispellFog)
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL_CHILD(jerry_blown_home)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static EVT_BEGIN(jerry_wait)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(jerry_damage)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    SET_VALUE(LW(10), -2)
    SET_VALUE(LW(11), 1)
    CALL_CHILD(btldefaultevt_Damage)
    RETURN
EVT_END()

static EVT_BEGIN(jerry_attack)
    RETURN
EVT_END()

/* he marches in, fuse fizzing, to his place */
static EVT_BEGIN(jerry_entry)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    WAIT_FRAMES(40)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL(btlevtcmd_SetMoveSoundDataWork, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_SUBMOVE1L"), STRING("SFX_PARTY_BATTLE_SUBMOVE1R"), 0, 9, 9, 0, 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -2, 0)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(jerry_init)
    CALL(btlevtcmd_SetEventWait, BTL_UNIT_SELF, PTR(jerry_wait))
    CALL(btlevtcmd_SetEventAttack, BTL_UNIT_SELF, PTR(jerry_attack))
    CALL(btlevtcmd_SetEventDamage, BTL_UNIT_SELF, PTR(jerry_damage))
    CALL(btlevtcmd_SetEventConfusion, BTL_UNIT_SELF, PTR(btldefaultevt_Confuse))
    CALL(btlevtcmd_SetWalkSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 18, 18)
    CALL(btlevtcmd_SetRunSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 9, 9)
    CALL(btlevtcmd_SetJumpSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), STRING("SFX_PARTY_BATTLE_LANDING1"))
    CALL(btlevtcmd_SetEventEntry, BTL_UNIT_SELF, PTR(jerry_entry))
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static EVT_BEGIN(jerry_win)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
    WAIT_FRAMES(48)
    RETURN
EVT_END()

/* his Appeal: a salute with a fuse spark (his own pose; the host's kiss is Goombella's) */
static EVT_BEGIN(jerry_appeal)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING(JP_APPEAL))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_MARIO_APPEAL1"), LW(0), LW(1), LW(2), 0)
    /* a salute with a spit of embers off his fuse */
    CALL(btlevtcmd_GetHeight, BTL_UNIT_SELF, LW(3))
    ADD(LW(1), LW(3))
    CALL(jerry_embers, LW(0), LW(1), LW(2), 8, FLOAT(12.0f))
    CALL(evt_snd_sfxon, STRING("SFX_ENM_BOMB_SPARK1"), 0)
    CALL(btlevtcmd_AnimeWaitPlayComplete, BTL_UNIT_SELF, 1)
    CALL(btlevtcmd_AudienceAppeal, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static void makeWeapons(void) {
    const short rank = pouchGetPtr()->partyData[SLOT].attackLevel;
    /* Lit Fuse: 0 FP, one foe (ground or air), explosive: 2/3 (Super and Ultra 3/4) */
    sLitFuse = partyWeapon_SandersNormalAttack;
    sLitFuse.name = "sl_je_lit";
    sLitFuse.description = "sl_je_lit_h";
    sLitFuse.acHelpMsg = "sl_je_lit_ac";
    sLitFuse.baseFpCost = 0;
    /* (a success as Bobbery's Bomb at the same rank, 4/5/6: 3/4/4 left him a third short at Ultra) */
    sLitFuse.hpDamageWork[0] = 2, sLitFuse.hpDamageWork[1] = 4;
    sLitFuse.hpDamageWork[2] = 3, sLitFuse.hpDamageWork[3] = 5;
    sLitFuse.hpDamageWork[4] = 3, sLitFuse.hpDamageWork[5] = 6;
    sLitFuse.targetPropertyFlags = TARGET_PROP_START_OPPOSING_SIDE;
    sLitFuse.special |= SPECIAL_UNGUARDABLE;
    /* a bomb flips what a stomp can't touch: a Buzzy, a Spike Top (their defense 4 took it to 0, for ever) */
    sLitFuse.special |= SPECIAL_FLIPS_SHELLED | SPECIAL_FLIPS_BOMB_FLIPPABLE;
    sLitFuse.attackEvtScript = jerry_lit_fuse;
    /* Big Bang: 4 FP, every foe: 3/4 (Ultra 4/5) */
    sBigBang = partyWeapon_SandersSuperBombAttack;
    sBigBang.special |= SPECIAL_FLIPS_SHELLED | SPECIAL_FLIPS_BOMB_FLIPPABLE;
    sBigBang.name = "sl_je_bang";
    sBigBang.description = "sl_je_bang_h";
    sBigBang.acHelpMsg = "sl_je_bang_ac";
    sBigBang.baseFpCost = 4;
    sBigBang.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    memset(sBigBang.hpDamageWork, 0, sizeof(sBigBang.hpDamageWork));
    sBigBang.hpDamageWork[0] = 3, sBigBang.hpDamageWork[1] = 4;
    sBigBang.hpDamageWork[2] = 3, sBigBang.hpDamageWork[3] = 4;
    sBigBang.hpDamageWork[4] = 4, sBigBang.hpDamageWork[5] = 5;
    sBigBang.attackEvtScript = jerry_big_bang;
    /* Short Fuse: 2 FP, Luigi only: a charge of 3 (Ultra 4), the command or not */
    memset(&sShortFuse, 0, sizeof(sShortFuse));
    sShortFuse.name = "sl_je_short";
    sShortFuse.icon = partyWeapon_SandersNormalAttack.icon;
    sShortFuse.description = "sl_je_short_h";
    sShortFuse.acHelpMsg = "sl_je_short_ac";
    sShortFuse.baseAccuracy = 100;
    sShortFuse.baseFpCost = 2;
    sShortFuse.reserved_14 = 1.0f;
    sShortFuse.stylishCommandMultiplier = 1;
    sShortFuse.reserved_19 = 1;
    sShortFuse.bingoSlotChance = 100;
    sShortFuse.reserved_1B = 50;
    sShortFuse.targetClassFlags = TARGET_CLASS_ONLY_MARIO | TARGET_CLASS_NO_OPPOSING_ALLIANCE | TARGET_CLASS_NO_SELF |
                                  TARGET_CLASS_MAIN_PARTS | TARGET_CLASS_SINGLE;
    /* (on his own side, as Shell Shield: without it the Mario-only target is looked for among the foes, battle_detect.c,
       and found nowhere: the row greyed out, never usable) */
    sShortFuse.targetPropertyFlags = TARGET_PROP_START_OWN_SIDE;
    sShortFuse.acLevel = 3;
    sShortFuse.reserved_6F = 2;
    sShortFuse.special = SPECIAL_UNGUARDABLE;
    sShortFuse.counterResistFlags = COUNTER_RESIST_ALL;
    sShortFuse.chargeStrength = rank >= 2 ? 4 : 3;
    sShortFuse.attackEvtScript = jerry_short_fuse;
    /* Demolition (Ultra): 6 FP, one foe, explosive, through Defense: 3/5 (the rank's own pair: he has it only at
       Ultra), and Defense -1 a charge packed for 2 turns (jerry_demo_charges, as the command ends) */
    sDemolition = sLitFuse;
    sDemolition.name = "sl_je_demo";
    sDemolition.description = "sl_je_demo_h";
    sDemolition.acHelpMsg = "sl_je_demo_ac";
    sDemolition.baseFpCost = 6;
    sDemolition.hpDamageWork[0] = 3, sDemolition.hpDamageWork[1] = 5;
    sDemolition.hpDamageWork[2] = 3, sDemolition.hpDamageWork[3] = 5;
    sDemolition.hpDamageWork[4] = 3, sDemolition.hpDamageWork[5] = 5;
    sDemolition.special |= SPECIAL_PIERCES_DEFENSE;
    sDemolition.defChangeChance = 0, sDemolition.defChangeTime = 0, sDemolition.defChangeStrength = 0;
    sDemolition.attackEvtScript = jerry_demolition;
    /* the field first strike */
    sFirst = partyWeapon_SandersFirstAttack;
    sFirst.hpDamageWork[0] = sFirst.hpDamageWork[1] = 3;
    sFirst.hpDamageWork[2] = sFirst.hpDamageWork[3] = 4;
    sFirst.hpDamageWork[4] = sFirst.hpDamageWork[5] = 4;
}

static BattleUnitKind* jerryUnit(void) {
    const BattleDataEntry* d;
    int n = 0;
    makeWeapons();
    sParts[0] = unitdata_Party_Sanders.parts[0];
    sParts[0].partName = "sl_name_jerry";
    sParts[0].modelName = "c_lp_bom";
    sParts[0].poseTable = kBattlePoses;
    for (d = unitdata_Party_Sanders.dataTable; d != NULL && d->tag != 0 && n < 15; d++) {
        sData[n] = *d;
        if (d->tag == 1) {
            sData[n].data = (void*)makeMenu;
        } else if (d->tag == 5) {
            sData[n].data = jerry_appeal;
        } else if (d->tag == 64) {
            sData[n].data = jerry_win;
        } else if (d->tag == 6) {
            sData[n].data = portSlFriendAudienceAttack; /* (his appeal there never hit the member: a softlock) */
        }
        n++;
    }
    sData[n].tag = 0;
    sData[n].data = NULL;
    sKind = unitdata_Party_Sanders;
    sKind.name = "sl_name_jerry";
    sKind.maxHp = 10;
    sKind.parts = sParts;
    sKind.initEventCode = jerry_init;
    sKind.dataTable = sData;
    return &sKind;
}
