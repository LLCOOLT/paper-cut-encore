/* Screamy in battle: poses, moves and numbers. Included by port/src/common/luigi_screamy_pc.c. */
/* 1 if the model of pose poseId has an animation called name (the new poses fall back to near ones until they ship) */
static int hasAnim(s32 poseId, const char* name) {
    AnimationPoseData* d;
    s32 i;
    if (poseId < 0 || (d = animPoseGetAnimBaseDataPtr(poseId)) == NULL || d->anims == NULL) {
        return 0;
    }
    for (i = 0; i < d->animCount; i++) {
        if (strcmp(d->anims[i].name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

extern BattleWeapon ItemWeaponData_Attiike_Shisshi;
extern BattleUnitKindPart unitpartsdata_Party_Vivian[];

#define SLOT 6 /* Vivian's: partyDataTbl, partyPoseTbl, pouch partyData */

/* his poses by the field pose index (party.c's partyPoseTbl columns) */
static char* const kPoses[15] = {"Z_1", "S_1", "W_1", "R_1", "J_1A", "J_1B", "N_1", "T_1",
                                 "D_1", "D_4", "S_1", "S_1", "D_2", "W_2", "R_2"};

/* the battle poses, as the partners' tables have them (docs/LUIGI_ANIMS.md, "The poses") */
static PoseTableEntry kBattlePoses[] = {
    {9, "D_5"}, {2, "D_5"}, {3, "X_1"}, {4, "D_2"}, {5, "X_1"}, {1, "N_1"}, {27, "D_3"},
    {BTL_POSE_NORMAL, "S_1"}, {37, "G_2"}, {31, "G_1"}, {BTL_POSE_DAMAGE, "D_1"},
    {BTL_POSE_WALK, "W_1"}, {BTL_POSE_RUN, "R_1"}, {BTL_POSE_PERIL, "D_2"}, {BTL_POSE_DANGER, "D_2"},
    {BTL_POSE_ESCAPE_FAIL, "D_4"}, {BTL_POSE_ESCAPE_FAIL_END, "D_2"}, {BTL_POSE_TALK, "T_1"},
    {BTL_POSE_ITEM_USE, "I_1"}, {BTL_POSE_COMMAND_WAIT, "C_1"}, {BTL_POSE_APPEAL, "O_1"},
    {BTL_POSE_ZERO_GRAVITY, "J_1B"}, {49, "J_1A"}, {BTL_POSE_DEFEND, "G_1"}, {BTL_POSE_STAY_DEFAULT, "S_1"},
};

static BattleWeapon sSwarm, sScream, sScreamWeak, sScreamLv1, sScreamLv2, sShade, sShadeUltra, sSap;
/* the party menu's list, in rank order (Scream from Super rank, Soul Sap from Ultra), as the battle menu offers them */
static BattleWeapon* sWaza[4] = {&sSwarm, &sShade, &sScream, &sSap};
static int sSapLevel PORT_STATE_DATA; /* Soul Sap's gauge level reached (0 failed .. 3 full) */
static BattleUnitKind sKind;
static BattleUnitKindPart sParts[1];
static BattleUnitDefense sDefense = {{0, 0, 0, 0, 0}};
static BattleUnitDefenseAttr sDefenseAttr = {{0, 0, 0, 0, 0}};

static void addMove(BattleCommand* command, s32* count, BattleWeapon* weapon) {
    command->weapon[*count].index = -1;
    command->weapon[*count].itemId = 0;
    command->weapon[*count].weapon = weapon;
    command->weapon[*count].enabled = 0;
    command->weapon[*count].icon = weapon->icon;
    command->weapon[*count].name = msgSearch(weapon->name);
    (*count)++;
}

/* his battle menu (unit data tag 1): Swarm, Shade, Scream from Super rank and Soul Sap from Ultra */
static void makeMenu(BattleCommand* command, s32* count) {
    addMove(command, count, &sSwarm);
    addMove(command, count, &sShade);
    if (pouchGetPtr()->partyData[SLOT].attackLevel >= 1) {
        addMove(command, count, &sScream);
    }
    if (pouchGetPtr()->partyData[SLOT].attackLevel >= 2) {
        addMove(command, count, &sSap);
    }
}

/* Soul Sap's damage: by the gauge level reached (1 failed, 2/3/4 by level) */
static s32 sapPower(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    static const s32 kByLevel[4] = {1, 2, 3, 4};
    const s32 power = kByLevel[sSapLevel < 0 ? 0 : sSapLevel > 3 ? 3 : sSapLevel];
    (void)attacker;
    (void)weapon;
    (void)part;
    printf("[screamy] Soul Sap hits unit kind %d: %d (gauge level %d)\n", target != NULL ? (int)target->currentKind : -1,
           (int)power, sSapLevel);
    fflush(stdout);
    return power;
}

/* in: the command's result word and its level output (outputParams[2]): Soul Sap's level (0 when it failed) */
static USER_FUNC(sc_sap_level) {
    const s32 result = evtGetValue(event, event->args[0]);
    const s32 lv = evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    sSapLevel = (result & 2) ? (lv < 1 ? 1 : lv > 3 ? 3 : lv) : 0;
#ifdef LUIGI_HOST_POWER /* (a game of its own around these scripts) */
    LUIGI_HOST_POWER(&sSap, 1 + sSapLevel);
#endif
    printf("[screamy] Soul Sap: RepeatedlyLv %s, level %d\n", (result & 2) ? "command ok" : "command missed",
           sSapLevel);
    fflush(stdout);
    evtSetValue(event, event->args[1], sSapLevel);
    return EVT_RETURN_DONE;
}

/* in: the foe's HP before and after the hit: out: the HP drained (what Mario gets back), logged */
static USER_FUNC(sc_sap_drained) {
    const s32 before = evtGetValue(event, event->args[0]);
    const s32 after = evtGetValue(event, event->args[1]);
    const s32 drained = before > after ? before - after : 0;
    (void)isFirstCall;
    printf("[screamy] Soul Sap: drained %d, Mario +%d HP\n", (int)drained, (int)drained);
    fflush(stdout);
    evtSetValue(event, event->args[2], drained);
    return EVT_RETURN_DONE;
}

/* out: his rank (0 normal, 1 Super, 2 Ultra) */
static USER_FUNC(sc_rank) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], pouchGetPtr()->partyData[SLOT].attackLevel);
    return EVT_RETURN_DONE;
}

/* in: a weapon slot (0 Scream full gauge, 1 Scream failed, 2 Shade, 3 Shade Ultra, 4 Scream level 1, 5 Scream
 * level 2); out: its address */
/* out: the lights answered so far in the signal command (18) and 1 while it still runs. Its output param has the
 * count only once the command is over, so a hit for each light reads the command's own running count
 * (SignalTimingWork.hits, the first word of its work) */
static USER_FUNC(sc_ac_hits) {
    const BattleActions* ac = &_battleWorkPointer->actionCommands;
    (void)isFirstCall;
    evtSetValue(event, event->args[0], *(const s32*)ac->work);
    evtSetValue(event, event->args[1], ac->maincb != NULL && ac->acState < 1002);
    return EVT_RETURN_DONE;
}

static USER_FUNC(sc_weapon) {
    static BattleWeapon* const kWeapons[] = {&sScream, &sScreamWeak, &sShade, &sShadeUltra, &sScreamLv1, &sScreamLv2};
    s32 i = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (i < 0 || i >= (s32)(sizeof(kWeapons) / sizeof(kWeapons[0]))) {
        i = 1;
    }
    evtSetValue(event, event->args[1], (EvtWord)(AddrWord)kWeapons[i]);
    return EVT_RETURN_DONE;
}

/* in: a pose name and the one to play while his model hasn't it yet: his body (part 1) plays it */
static USER_FUNC(sc_pose) {
    BattleUnitPart* part = BattleGetUnitPartsPtr(BattleTransID(event, BTL_UNIT_SELF), 1);
    const char* name = (const char*)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (part != NULL) {
        BtlUnit_SetAnim(part, hasAnim(part->poseId, name) ? name : (const char*)evtGetValue(event, event->args[1]));
    }
    return EVT_RETURN_DONE;
}

/* --- the battle unit's own events --- */

static EVT_BEGIN(sc_wait)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(sc_attack)
    RETURN
EVT_END()

static EVT_BEGIN(sc_damage)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    SET_VALUE(LW(10), -2)
    SET_VALUE(LW(11), 1)
    CALL_CHILD(btldefaultevt_Damage)
    RETURN
EVT_END()

/* he floats in from behind as the battle starts */
static EVT_BEGIN(sc_entry)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    WAIT_FRAMES(40)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -2, 0)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(sc_init)
    CALL(btlevtcmd_SetEventWait, BTL_UNIT_SELF, PTR(sc_wait))
    CALL(btlevtcmd_SetEventAttack, BTL_UNIT_SELF, PTR(sc_attack))
    CALL(btlevtcmd_SetEventDamage, BTL_UNIT_SELF, PTR(sc_damage))
    CALL(btlevtcmd_SetEventConfusion, BTL_UNIT_SELF, PTR(btldefaultevt_Confuse))
    CALL(btlevtcmd_SetWalkSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 20, 20)
    CALL(btlevtcmd_SetRunSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 11, 11)
    CALL(btlevtcmd_SetJumpSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), STRING("SFX_PARTY_BATTLE_LANDING1"))
    CALL(btlevtcmd_SetEventEntry, BTL_UNIT_SELF, PTR(sc_entry))
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Appeal (data tag 5): a tiny scream, eyes huge */
static EVT_BEGIN(sc_appeal)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(sc_pose, STRING("O_3"), STRING("O_2")) /* (startled up at 8, with the scream) */
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_MARIO_APPEAL1"), LW(0), LW(1), LW(2), 0)
    WAIT_FRAMES(8)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_AUDIENCE_PANIC_SCREAM1"), EVT_NULLPTR, 0, LW(14))
    CALL(evt_snd_sfx_pit, LW(14), 600)
    CALL(evt_snd_sfx_vol, LW(14), 110)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_AudienceAppeal, BTL_UNIT_SELF)
    WAIT_FRAMES(30)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* victory (data tag 64): a happy wobble */
static EVT_BEGIN(sc_win)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
    WAIT_FRAMES(56)
    RETURN
EVT_END()

/* --- Swarm: darts at one foe; the signal command (18), one A per light ---
 * Each light answered is a hit as it lands; one more hit finishes the move. */
EVT_BEGIN(sc_swarm)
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
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    /* gathering himself (a wind-up), then a glide over to the foe: in front of it at its body's height, never below
     * the floor (Vivian's Shade Fist's spot), eased in and out on a low arc. MovePosition only moved him across the
     * floor and popped him up to the foe's height as he arrived */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_SUBHANG1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    WAIT_FRAMES(12)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(6), LW(7), LW(8))
    CALL(btlevtcmd_TransStageFloorPosition, LW(6), LW(7), LW(8))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 34)
    SUBTRACT(LW(1), 20)
    IF_INT_LESS(LW(1), LW(7))
        SET_VALUE(LW(1), LW(7))
    END_IF
    ADD(LW(2), 6)
    CALL(sc_pose, STRING("A_1D"), STRING("A_1B")) /* (leaning in, feet paddling) */
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_MOVE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 26, 10, 11, 0, -1)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(13), LW(14), LW(9))
    /* the lights: 3, 4 from Super rank */
    CALL(sc_rank, LW(0))
    SET_VALUE(LW(7), 3)
    IF_INT_GREATER_OR_EQUAL(LW(0), 1)
        SET_VALUE(LW(7), 4)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcSetParamAll, LW(7), 1, 26, 1, 0, 0, 1, 2)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 18, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    CALL(sc_pose, STRING("A_1D"), STRING("A_1B"))
    /* while it runs: a dart for each light the moment it's answered (the command's own running count; its output
     * param has them only at the end, which bunched every hit into the last frames): his dart clip (A_1B: he gapes
     * as he lunges, chomps shut on contact at its 4th frame) over an eased 4-frame lunge into the foe, the hit on
     * contact, a beat there, then his recover clip (A_1C) as he floats back, and the ready lean (A_1D) again */
    SET_VALUE(LW(10), 0)
    SET_VALUE(LW(8), 0)
    LOOP(0)
        CALL(sc_ac_hits, LW(6), LW(11))
        IF_INT_GREATER(LW(6), LW(10))
            ADD(LW(10), 1)
            CALL(btlevtcmd_GetHp, LW(3), LW(5))
            IF_INT_GREATER(LW(5), 0)
                CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1B"))
                CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_ATTACK1"), EVT_NULLPTR, 0, EVT_NULLPTR)
                CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
                CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 14)
                CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(14), LW(9), 4, 0, 4, 0, -1)
                CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_ALWAYS_HIT, LW(5))
                IF_INT_EQUAL(LW(5), 1)
                    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_AC_SUCCESS, LW(5))
                END_IF
                WAIT_FRAMES(2)
                CALL(sc_pose, STRING("A_1C"), STRING("A_1B"))
                CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_MOVE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
                CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(13), LW(14), LW(9), 9, 4, 11, 0, -1)
                CALL(sc_pose, STRING("A_1D"), STRING("A_1B"))
            END_IF
        ELSE
            IF_INT_EQUAL(LW(11), 0)
                BREAK_LOOP
            END_IF
        END_IF
        /* (a guard: the command always ends well before this) */
        ADD(LW(8), 1)
        IF_INT_GREATER(LW(8), 900)
            BREAK_LOOP
        END_IF
        WAIT_FRAMES(1)
    END_LOOP
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(6))
    /* the finishing hit: a deeper, harder lunge, a hit-stop on contact, then the float back. For a foe a dart took to
     * 0 HP too, as the game's own multi-hit moves do: only a move's last hit knocks out (skipped, it left the foe
     * standing at 0 HP and still attacking, with no Nice for the player) */
    IF_INT_NOT_EQUAL(LW(3), -1)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1B"))
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_ATTACK1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 8)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(14), LW(9), 5, 0, 5, 0, -1)
        CALL(btlevtcmd_GetHp, LW(3), LW(5))
        IF_INT_GREATER(LW(5), 0)
            CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        ELSE
            CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_ALWAYS_HIT, LW(5))
        END_IF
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
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
            GOTO(90)
        END_IF
        IF_BITS_SET(LW(6), 2)
            CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
            CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
            CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
        ELSE
            CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        END_IF
        WAIT_FRAMES(4)
    END_IF
    LABEL(90)
    CALL(portKoAt0, LW(3), LW(4))
    CALL(btlevtcmd_StopAC)
    CALL(sc_pose, STRING("A_1C"), STRING("A_1B"))
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(13), LW(14), LW(9), 12, 6, 11, 0, -1)
    WAIT_MS(200)
    /* home, gliding down from the foe's height on an eased arc (with a stylish as he turns) */
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_ACRStart, BTL_UNIT_SELF, 6, 18, 18, 0)
    END_SIBLING_EVENT
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 12, 11, 0, -1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF) /* (home: to the foes for his Stylish) */
    CALL(btlevtcmd_ACRGetResult, LW(6), LW(7))
    IF_INT_EQUAL(LW(6), 2)
        CALL(btlevtcmd_AudienceDeclareAcrobatResult, LW(12), 1, 0, 0, 0)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
        WAIT_FRAMES(40)
    END_IF
    LABEL(99)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* --- Scream: hold A while he draws himself in, filling the gauge (Lip Lock's
 * graded command, 17: holding while the button pops up drains it). Every foe may
 * be frightened off, more with each level; a full gauge may freeze them. --- */
EVT_BEGIN(sc_scream)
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
    /* the camera in on him while he draws the air in (the whole stage at once left his body language a speck); it pulls out
     * to him and the foes as he screams, so they're on screen when it hits them */
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, 1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2A"))
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    /* the fill rate and leak, as Lip Lock's */
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-3)
            SET_VALUE(LW(0), 120)
            SET_VALUE(LW(1), 0)
        CASE_EQUAL(-2)
            SET_VALUE(LW(0), 100)
            SET_VALUE(LW(1), 0)
        CASE_EQUAL(-1)
            SET_VALUE(LW(0), 80)
            SET_VALUE(LW(1), 1)
        CASE_EQUAL(0)
            SET_VALUE(LW(0), 70)
            SET_VALUE(LW(1), 2)
        CASE_EQUAL(1)
            SET_VALUE(LW(0), 66)
            SET_VALUE(LW(1), 2)
        CASE_EQUAL(2)
            SET_VALUE(LW(0), 62)
            SET_VALUE(LW(1), 2)
        CASE_DEFAULT
            SET_VALUE(LW(0), 58)
            SET_VALUE(LW(1), 2)
    END_SWITCH
    /* three levels (a full gauge one more), level 1 a success */
    CALL(btlevtcmd_AcSetParamAll, 0, LW(0), LW(1), 3, 1, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetGaugeParam, 34, 68, 100, 100)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 17, 1, 60)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    /* the breath held while the gauge fills (A_2A, the draw-in, has played over the setup) */
    CALL(sc_pose, STRING("A_2D"), STRING("A_2A"))
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(6))
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(8))
    CALL(btlevtcmd_StopAC)
    /* the scream: by the gauge's level, or a squeak. The camera pulls out to him and the foes as it goes off */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 3)
    CALL(evt_btl_camera_set_zoom, 0, 150)
    IF_BITS_SET(LW(6), 2)
        SWITCH(LW(8))
            CASE_LESS_OR_EQUAL(1)
                CALL(sc_weapon, 4, LW(12))
            CASE_EQUAL(2)
                CALL(sc_weapon, 5, LW(12))
            CASE_DEFAULT
                CALL(sc_weapon, 0, LW(12))
        END_SWITCH
        /* (its id kept: the panic sample runs seconds past the move, so it stops with the move) */
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_AUDIENCE_PANIC_SCREAM1"), EVT_NULLPTR, 0, LW(11))
        CALL(evt_btl_camera_shake_h, 0, 4, 0, 40, 13)
        /* the flash at his mouth */
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        ADD(LW(1), 20)
        CALL(evt_eff, 0, STRING("toge_flush"), 0, LW(0), LW(1), LW(2), 60, 0, 0, 0, 0, 0, 0, 0)
    ELSE
        CALL(sc_weapon, 1, LW(12))
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_BTL_VIVIAN_MAGIC1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    END_IF
    /* every foe, as the scream reaches them (it used to land only after his recoil, a second after the scream) */
    WAIT_FRAMES(8)
    LABEL(10)
    IF_INT_EQUAL(LW(3), -1)
        GOTO(20)
    END_IF
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    SWITCH(LW(5))
        CASE_EQUAL(3)
            CALL(btlevtcmd_StartAvoid, LW(3), 38)
        CASE_EQUAL(6)
            CALL(btlevtcmd_StartAvoid, LW(3), 39)
        CASE_EQUAL(2)
            CALL(btlevtcmd_StartAvoid, LW(3), 40)
        CASE_EQUAL(1)
            CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    END_SWITCH
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    GOTO(10)
    LABEL(20)
    WAIT_FRAMES(22)
    /* the scream throws him back: his recoil clip, to its end */
    CALL(sc_pose, STRING("A_2C"), STRING("A_2B"))
    WAIT_FRAMES(28)
    IF_BITS_SET(LW(6), 2)
        SUBTRACT(LW(8), 1)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_NONE, LW(8), LW(7))
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(7), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(7))
    ELSE
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    WAIT_MS(800)
    IF_BITS_SET(LW(6), 2)
        CALL(evt_snd_sfxoff, LW(11)) /* the scream ends with the move */
    END_IF
    LABEL(99)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* --- Shade: he settles over Luigi; press the buttons shown (10) --- */
EVT_BEGIN(sc_shade)
    SET_VALUE(LW(3), -3)
    CALL(btlevtcmd_GetBodyId, LW(3), LW(4))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, 1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    /* up over Luigi on an eased arc (MovePosition only crossed the floor and popped him up 42 at the end), then he
     * turns to face the foes over him */
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    ADD(LW(1), 42)
    ADD(LW(2), 4)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 28, 10, 11, 0, -1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3"))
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
    CALL(btlevtcmd_AcSetParamAll, LW(0), 1, 2, -2, 2, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 10, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(6))
    CALL(btlevtcmd_StopAC)
    IF_BITS_CLEAR(LW(6), 2)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("E_1"))
        WAIT_FRAMES(40)
        GOTO(90)
    END_IF
    /* a dark cloud settles over him: Screamy lowers onto Luigi with his settle clip (A_3B: the feet swinging out
     * round him, leaning down over him, eyes closing), and the smoke blooms as he lands */
    CALL(sc_rank, LW(0))
    IF_INT_GREATER_OR_EQUAL(LW(0), 2)
        CALL(sc_weapon, 3, LW(12))
    ELSE
        CALL(sc_weapon, 2, LW(12))
    END_IF
    CALL(sc_pose, STRING("A_3B"), STRING("A_3"))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    SUBTRACT(LW(1), 10)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 8, 0, 4, 0, -1)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    ADD(LW(1), 20)
    CALL(evt_eff, STRING(""), STRING("kemuri_test"), 8, LW(0), LW(1), LW(2), FLOAT(1.0f), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_VIVIAN_SHADOW1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_NONE, 0, LW(6))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    WAIT_FRAMES(46)
    LABEL(90)
    /* home on an eased arc (the floor-only move dropped him from over Luigi's head at the end) */
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 10, 11, 0, -1)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* --- Soul Sap (Ultra): he glides onto one foe and latches on; mash A to fill the gauge (RepeatedlyLv, 6) while he
 * drinks. The hit pierces Defense, by the level reached; Mario gets back what the foe lost. --- */
EVT_BEGIN(sc_sap)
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
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    /* the wind-up, then the glide over (Swarm's: in front of it at its body's height, never below the floor), the
     * ready lean on the way */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_SUBHANG1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    WAIT_FRAMES(12)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(6), LW(7), LW(8))
    CALL(btlevtcmd_TransStageFloorPosition, LW(6), LW(7), LW(8))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 30)
    SUBTRACT(LW(1), 20)
    IF_INT_LESS(LW(1), LW(7))
        SET_VALUE(LW(1), LW(7))
    END_IF
    ADD(LW(2), 6)
    CALL(sc_pose, STRING("A_1D"), STRING("A_1B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_MOVE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 26, 10, 11, 0, -1)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(13), LW(14), LW(9)) /* (the spot he lets go back to) */
    /* the latch: a gape, then onto it (his clip's lunge lands at its 6th frame, with the unit's short dive) */
    CALL(sc_pose, STRING("A_4A"), STRING("A_1B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_ATTACK1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(3)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 12)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(14), LW(9), 4, 0, 4, 0, -1)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_BOSS_BPCH_DRAIN1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(7)
    /* the drink, while A is mashed */
    CALL(sc_pose, STRING("A_4B"), STRING("A_2D"))
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    /* the time, the gain a press and the drain (Big Bang's, a little shorter) */
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
            SET_VALUE(LW(0), 240)
            SET_VALUE(LW(1), 20)
            SET_VALUE(LW(2), 20)
        CASE_EQUAL(-1)
            SET_VALUE(LW(0), 210)
            SET_VALUE(LW(1), 17)
            SET_VALUE(LW(2), 23)
        CASE_EQUAL(0)
            SET_VALUE(LW(0), 180)
            SET_VALUE(LW(1), 16)
            SET_VALUE(LW(2), 24)
        CASE_DEFAULT
            SET_VALUE(LW(0), 150)
            SET_VALUE(LW(1), 14)
            SET_VALUE(LW(2), 28)
    END_SWITCH
    /* A; the time; the gauge's width; the gain; the drain; 34 a level; level 1 a success */
    CALL(btlevtcmd_AcSetParamAll, 1, LW(0), 178, LW(1), LW(2), 34, 34, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetGaugeParam, 34, 68, 100, 100)
    CALL(btlevtcmd_AcSetFlag, 64)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_BOSS_BPCH_DRAIN2"), EVT_NULLPTR, 0, LW(11))
    /* wisps of the foe's life rising off it as he drinks */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        LOOP(0)
            CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(5), LW(6), LW(7))
            CALL(evt_eff, STRING(""), STRING("stardust"), 2, LW(5), LW(6), LW(7), 16, 16, 10, 30, 0, 0, 0, 0)
            WAIT_FRAMES(8)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    DELETE_EVENT(LW(15))
    CALL(evt_snd_sfxoff, LW(11))
    CALL(btlevtcmd_GetResultAC, LW(6))
    CALL(btlevtcmd_AcGetOutputParam, 2, LW(8))
    CALL(sc_sap_level, LW(6), LW(8))
    /* the hit: the HP it takes is the HP Mario gets back */
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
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
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        SET_VALUE(LW(10), 0)
        GOTO(50)
    END_IF
    CALL(btlevtcmd_GetHp, LW(3), LW(7))
    IF_BITS_SET(LW(6), 2)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        /* the sign follows the level (1-3: each short of full a step lower) */
        SUBTRACT(LW(8), 3)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(8), LW(8))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(8), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(8))
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    CALL(btlevtcmd_GetHp, LW(3), LW(8))
    CALL(sc_sap_drained, LW(7), LW(8), LW(10))
    LABEL(50)
    CALL(btlevtcmd_StopAC)
    /* he lets go: a full hiccup hop back to where he latched from */
    CALL(sc_pose, STRING("A_4C"), STRING("A_2C"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TELESA_MOVE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(13), LW(14), LW(9), 10, 6, 11, 0, -1)
    /* what he drank, to Mario: the recovery sparkle over him and his HP back */
    IF_INT_GREATER(LW(10), 0)
        SET_VALUE(LW(3), BTL_UNIT_MARIO)
        CALL(btlevtcmd_GetBodyId, LW(3), LW(4))
        CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
        ADD(LW(1), 50)
        CALL(evt_eff, STRING(""), STRING("recovery"), 4, LW(0), LW(1), LW(2), LW(10), 0, 0, 0, 0, 0, 0, 0)
        CALL(btlevtcmd_RecoverHp, LW(3), LW(4), LW(10))
    END_IF
    WAIT_FRAMES(18) /* (the rest of A_4C: he settles) */
    WAIT_MS(200)
    /* home, gliding down on an eased arc, with a Stylish as he turns (Swarm's) */
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_ACRStart, BTL_UNIT_SELF, 6, 18, 18, 0)
    END_SIBLING_EVENT
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 12, 11, 0, -1)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_ACRGetResult, LW(6), LW(7))
    IF_INT_EQUAL(LW(6), 2)
        CALL(btlevtcmd_AudienceDeclareAcrobatResult, LW(12), 1, 0, 0, 0)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
        WAIT_FRAMES(40)
    END_IF
    LABEL(99)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static BattleDataEntry sData[] = {
    {5, sc_appeal},
    {6, portSlFriendAudienceAttack},
    {1, (void*)makeMenu},
    {48, btldefaultevt_Dummy},
    {64, sc_win},
    {7, subset_attack_ready_jump_event},
    {47, btldefaultevt_avoid_counter_event},
    {0, NULL},
};

static BattleUnitKind* screamyUnit(void) {
    /* Swarm: one foe, 1 a hit (Vivian's Shade Fist's targeting: reaches the air) */
    sSwarm = partyWeapon_VivianNormalAttack;
    sSwarm.name = "sl_sc_swarm";
    sSwarm.description = "sl_sc_swarm_h";
    sSwarm.acHelpMsg = "sl_sc_swarm_ac";
    sSwarm.baseFpCost = 0;
    sSwarm.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    memset(sSwarm.hpDamageWork, 0, sizeof(sSwarm.hpDamageWork));
    sSwarm.hpDamageWork[0] = sSwarm.hpDamageWork[1] = sSwarm.hpDamageWork[2] = 1;
    sSwarm.hpDamageWork[3] = sSwarm.hpDamageWork[4] = sSwarm.hpDamageWork[5] = 1;
    /* (ghosts through armour: his hits of 1 pierce Defense. Vivian's Shade Fist is one hit of 3/4/5; against a foe's
       Defense 1 or 2 every 1 of his took nothing, chapters 7 and 8's foes untouched, rows pfull_story_87/61a) */
    sSwarm.special = SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_USABLE_IF_CONFUSED |
                     SPECIAL_PIERCES_DEFENSE;
    sSwarm.burnChance = 0;
    sSwarm.burnTime = 0;
    sSwarm.attackEvtScript = sc_swarm;
    /* Scream: every foe; frightened (it may run), more with the gauge's level, and at a full gauge maybe frozen
     * stiff for a turn */
    sScream = ItemWeaponData_Attiike_Shisshi;
    sScream.name = "sl_sc_scream";
    sScream.description = "sl_sc_scream_h";
    sScream.acHelpMsg = "sl_sc_scream_ac";
    sScream.icon = partyWeapon_VivianMagicalPowder.icon;
    sScream.itemId = 0;
    sScream.baseFpCost = 4;
    sScream.frightChance = 60;
    sScream.stopChance = 50;
    sScream.stopTime = 1;
    sScream.attackEvtScript = sc_scream;
    sScreamLv1 = sScream;
    sScreamLv1.frightChance = 30;
    sScreamLv1.stopChance = 0;
    sScreamLv1.stopTime = 0;
    sScreamLv2 = sScreamLv1;
    sScreamLv2.frightChance = 45;
    sScreamWeak = sScreamLv1;
    sScreamWeak.frightChance = 20;
    /* Shade: Luigi, Dodgy until Screamy's next turn */
    sShade = partyWeapon_ClaudaKumogakureAttack;
    sShade.name = "sl_sc_shade";
    sShade.description = "sl_sc_shade_h";
    sShade.acHelpMsg = "sl_sc_shade_ac";
    sShade.icon = partyWeapon_VivianShadowGuard.icon;
    sShade.baseFpCost = 3;
    sShade.dodgyChance = 100;
    sShade.dodgyTime = 1;
    sShade.attackEvtScript = sc_shade;
    sShadeUltra = sShade;
    sShadeUltra.dodgyChance = 0; /* (Invisible covers it: one status, one message) */
    sShadeUltra.invisibleChance = 100;
    sShadeUltra.invisibleTime = 1;
    /* Soul Sap (Ultra): one foe, ground or air (Swarm's reach), Defense pierced, no contact; by the gauge level */
    sSap = partyWeapon_VivianNormalAttack;
    sSap.name = "sl_sc_sap";
    sSap.description = "sl_sc_sap_h";
    sSap.acHelpMsg = "sl_sc_sap_ac";
    sSap.icon = partyWeapon_VivianCharmKissAttack.icon; /* (Vivian's Ultra move's, as his is the Ultra one) */
    sSap.baseFpCost = 5;
    sSap.hpDamageFn = sapPower;
    memset(sSap.hpDamageWork, 0, sizeof(sSap.hpDamageWork));
    sSap.special = SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_UNGUARDABLE |
                   SPECIAL_PIERCES_DEFENSE;
    sSap.counterResistFlags = COUNTER_RESIST_ALL;
    sSap.burnChance = 0;
    sSap.burnTime = 0;
    sSap.attackEvtScript = sc_sap;

    sParts[0] = unitpartsdata_Party_Vivian[0];
    sParts[0].partName = "sl_name_screamy";
    sParts[0].modelName = "c_lp_moa";
    sParts[0].hitBaseOffset.y = 12.0f;
    sParts[0].hitCursorBaseOffset.y = 20.0f;
    sParts[0].hitHeight = 18;
    sParts[0].defense = &sDefense;
    sParts[0].defenseAttr = &sDefenseAttr;
    sParts[0].poseTable = kBattlePoses;
    sKind = unitdata_Party_Vivian;
    sKind.name = "sl_name_screamy";
    sKind.parts = sParts;
    sKind.numParts = 1;
    sKind.initEventCode = sc_init;
    sKind.dataTable = sData;
    return &sKind;
}
