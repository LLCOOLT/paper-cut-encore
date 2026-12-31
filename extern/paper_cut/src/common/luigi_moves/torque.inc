/* Torque in battle: poses, moves and numbers. Included by port/src/common/luigi_torque_pc.c. */
#define MODEL "c_lp_met"

/* 1 if the model on pose poseId has the animation `name` (the pack adds poses over time) */
static int hasAnim(s32 poseId, const char* name) {
    AnimationPoseData* d;
    int i;
    if (poseId < 0 || name == NULL) {
        return 0;
    }
    d = animPoseGetAnimBaseDataPtr(poseId);
    for (i = 0; d != NULL && i < d->animCount; i++) {
        if (!strcmp(d->anims[i].name, name)) {
            return 1;
        }
    }
    return 0;
}

/* his pose `want`, or the nearest one the pack has till it's drawn */
static const char* ownPose(s32 poseId, const char* want, const char* fallback) {
    return hasAnim(poseId, want) ? want : fallback;
}

/* field poses, partyPoseTbl's columns (docs/LUIGI_ANIMS.md, "The poses") */
static char* const kPoses[15] = {"Z_1", "S_1", "W_1", "R_1", "J_1A", "J_1B", "N_1", "T_1",
                                 "D_1", "D_4", "S_1", "S_1", "D_2", "W_2", "R_2"};

/* battle poses, as the partners' tables have them; 50 is the Shell Slide's spin */
static PoseTableEntry kBattlePoses[] = {
    {9, "D_5"}, {2, "D_5"}, {3, "X_1"}, {4, "D_2"}, {5, "X_1"}, {1, "N_1"}, {27, "D_3"},
    {BTL_POSE_NORMAL, "S_1"}, {37, "G_2"}, {31, "G_1"}, {BTL_POSE_DAMAGE, "D_1"},
    {BTL_POSE_WALK, "W_1"}, {BTL_POSE_RUN, "R_1"}, {50, "A_1B"}, {BTL_POSE_PERIL, "D_2"}, {BTL_POSE_DANGER, "D_2"},
    {BTL_POSE_ESCAPE_FAIL, "D_4"}, {BTL_POSE_ESCAPE_FAIL_END, "D_2"}, {BTL_POSE_TALK, "T_1"},
    {BTL_POSE_ITEM_USE, "I_1"}, {BTL_POSE_COMMAND_WAIT, "C_1"}, {BTL_POSE_APPEAL, "O_1"},
    {BTL_POSE_ZERO_GRAVITY, "J_1B"}, {49, "J_1A"}, {BTL_POSE_DEFEND, "G_1"}, {BTL_POSE_STAY_DEFAULT, "S_1"},
};
/* while Spike Guard is up: braced, bristling */
static PoseTableEntry kGuardPoses[] = {
    {9, "D_5"}, {2, "D_5"}, {3, "X_1"}, {4, "D_2"}, {5, "X_1"}, {1, "N_1"}, {27, "D_3"},
    {BTL_POSE_NORMAL, "A_3B"}, {37, "G_2"}, {31, "G_1"}, {BTL_POSE_DAMAGE, "D_1"},
    {BTL_POSE_WALK, "W_1"}, {BTL_POSE_RUN, "R_1"}, {50, "A_1B"}, {BTL_POSE_PERIL, "A_3B"}, {BTL_POSE_DANGER, "A_3B"},
    {BTL_POSE_ESCAPE_FAIL, "D_4"}, {BTL_POSE_ESCAPE_FAIL_END, "D_2"}, {BTL_POSE_TALK, "T_1"},
    {BTL_POSE_ITEM_USE, "I_1"}, {BTL_POSE_COMMAND_WAIT, "C_1"}, {BTL_POSE_APPEAL, "O_1"},
    {BTL_POSE_ZERO_GRAVITY, "J_1B"}, {49, "J_1A"}, {BTL_POSE_DEFEND, "G_1"}, {BTL_POSE_STAY_DEFAULT, "A_3B"},
};

static BattleWeapon sSlide, sWrench, sSpike, sDrop, sFirst;
/* the party menu's rows, in rank order (Spike Guard from Super, Shell Drop from Ultra) */
static BattleWeapon* sWaza[4] = {&sSlide, &sWrench, &sSpike, &sDrop};
static BattleUnitKind sKind;
static BattleUnitKindPart sParts[1];
static BattleDataEntry sData[12];
static BattleUnitDefense kDefense = {{1, 1, 1, 1, 1}};

/* --- Spike Guard's state: on Luigi's body part until Torque's next turn --- */

static int sSpikeOn PORT_STATE_DATA;

static BattleUnitPart* luigiBody(void) {
    BattleUnit* m = _battleWorkPointer != NULL ? BattleGetMarioPtr(_battleWorkPointer) : NULL;
    return m != NULL ? m->parts : NULL;
}

static BattleUnitPart* torqueBody(void) {
    BattleUnit* p = _battleWorkPointer != NULL ? BattleGetPartyPtr(_battleWorkPointer) : NULL;
    return p != NULL ? p->parts : NULL;
}

static void spikeOff(void) {
    BattleUnitPart* b;
    if (!sSpikeOn) {
        return;
    }
    sSpikeOn = 0;
    if ((b = luigiBody()) != NULL) {
        b->counterAttributes &= ~COUNTER_ATTR_TOP_SPIKY;
    }
    if ((b = torqueBody()) != NULL && b->poseTable == kGuardPoses) {
        b->poseTable = kBattlePoses;
    }
}

/* BattlePreCheckDamage: the spikes are Torque's, so they go down with him. Knocked
 * out or switched out, his next turn never came, and Luigi kept them all fight */
static int spikePreCheck(s32* result, BattleUnit** attacker, BattleUnit** target) {
    BattleUnit* t;
    (void)result, (void)attacker, (void)target;
    if (sSpikeOn) {
        t = _battleWorkPointer != NULL ? BattleGetPartyPtr(_battleWorkPointer) : NULL;
        if (t == NULL || t->currentHp <= 0 || t->currentKind != sKind.unitType) {
            spikeOff();
        }
    }
    return 0;
}

static USER_FUNC(tq_spike_on) {
    BattleUnitPart* b;
    BattleUnit* m = _battleWorkPointer != NULL ? BattleGetMarioPtr(_battleWorkPointer) : NULL;
    (void)event, (void)isFirstCall;
#ifdef LUIGI_HOST_SPIKES /* (a game of its own around these scripts) */
    LUIGI_HOST_SPIKES();
#endif
    if ((b = luigiBody()) != NULL) {
        b->counterAttributes |= COUNTER_ATTR_TOP_SPIKY;
        sSpikeOn = 1;
    }
    if ((b = torqueBody()) != NULL) {
        b->poseTable = kGuardPoses;
    }
    /* Ultra: he braces Luigi too */
    if (m != NULL && pouchGetPtr()->partyData[SLOT].attackLevel >= 2) {
        BtlUnit_SetStatus(m, STATUS_DEFENSE_UP, 1, 1);
    }
    return EVT_RETURN_DONE;
}

/* BattleCheckCounter (post): a foe landing on Luigi meets the spikes: Torque jabs up at it */
static void spikeCounterPost(s32* result, CounterWork* work, BattleUnit* attacker, BattleUnit* target,
                             BattleUnitPart* part, BattleWeapon* weapon, u32* flags) {
    BattleUnitPart* t;
    (void)result, (void)attacker, (void)target, (void)weapon, (void)flags;
    if (!sSpikeOn || work == NULL || work->type != DAMAGE_HIT_COUNTER_TOP_SPIKY || part == NULL ||
        part != luigiBody() || (t = torqueBody()) == NULL || t->poseTable != kGuardPoses) {
        return;
    }
    BtlUnit_SetAnim(t, ownPose(t->poseId, "A_3C", "A_3B"));
    /* the spikes flash as he jabs (the game's spike flash: his model has no spikes to show) */
    if (t->owner != NULL) {
        effTogeFlushEntry(0, t->owner->position.x, t->owner->position.y + 22.0f, t->owner->position.z + 2.0f, 24);
    }
}

/* in: a pose and the one to play till the pack has it: on Torque's body */
static USER_FUNC(tq_pose) {
    BattleUnitPart* t = torqueBody();
    const char* want = (const char*)evtGetValue(event, event->args[0]);
    const char* fallback = (const char*)evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    if (t != NULL) {
        BtlUnit_SetAnim(t, ownPose(t->poseId, want, fallback));
    }
    return EVT_RETURN_DONE;
}

static s32 sWrenchRating PORT_STATE_DATA = -1;

/* Wrench Work's sign from the buttons pressed right (in: presses, the command's own level; out: the sign's level, 0-6):
 * the command's level (its difficulty) is only the top of the ladder; every button short of all three drops it two
 * steps, so the sign follows what he healed (it always showed the top sign before) */
static USER_FUNC(tq_wrench_rate) {
    const s32 presses = evtGetValue(event, event->args[0]);
    s32 lv = evtGetValue(event, event->args[1]) - (3 - (presses > 3 ? 3 : presses)) * 2;
    (void)isFirstCall;
    lv = lv < 0 ? 0 : lv;
    sWrenchRating = lv;
    evtSetValue(event, event->args[1], lv);
    return EVT_RETURN_DONE;
}

/* out: Wrench Work's healing from the presses (LW in: presses, out: HP) */
static USER_FUNC(tq_wrench_hp) {
    const s32 presses = evtGetValue(event, event->args[0]);
    const int rank = pouchGetPtr()->partyData[SLOT].attackLevel;
    s32 hp = 5 + (presses >= 2 ? presses - 1 : 0) + (rank >= 2 ? 2 : 0);
    (void)isFirstCall;
    printf("[torque] Wrench Work: %d presses, sign level %d, heals %d\n", (int)presses, (int)sWrenchRating, (int)hp);
    sWrenchRating = -1;
    evtSetValue(event, event->args[1], hp);
    return EVT_RETURN_DONE;
}

/* in: x he hops to; out: the hop's frames, from how far it is (14 for a skip, up to 30 for an arc over Luigi) */
static USER_FUNC(tq_hop_frames) {
    BattleUnit* p = _battleWorkPointer != NULL ? BattleGetPartyPtr(_battleWorkPointer) : NULL;
    const f32 x = (f32)evtGetValue(event, event->args[0]);
    s32 frames = 30;
    (void)isFirstCall;
    if (p != NULL) {
        frames = 12 + (s32)(fabsf(x - p->position.x) * 0.18f);
        frames = frames < 14 ? 14 : frames > 30 ? 30 : frames;
    }
    evtSetValue(event, event->args[1], frames);
    return EVT_RETURN_DONE;
}

static void addMove(BattleCommand* command, s32* count, BattleWeapon* weapon) {
    command->weapon[*count].index = -1;
    command->weapon[*count].itemId = 0;
    command->weapon[*count].weapon = weapon;
    command->weapon[*count].enabled = 0;
    command->weapon[*count].icon = weapon->icon;
    command->weapon[*count].name = msgSearch(weapon->name);
    (*count)++;
}

/* Torque's battle menu (unit data tag 1), made as his turn comes: his last
 * Spike Guard ends here */
static void makeMenu(BattleCommand* command, s32* count) {
    spikeOff();
    addMove(command, count, &sSlide);
    addMove(command, count, &sWrench);
    if (pouchGetPtr()->partyData[SLOT].attackLevel >= 1) { /* Super rank, as the party menu lists it */
        addMove(command, count, &sSpike);
    }
    if (pouchGetPtr()->partyData[SLOT].attackLevel >= 2) { /* Ultra */
        addMove(command, count, &sDrop);
    }
}

/* --- his moves --- */

/* His shell's spin, as Koops's (_koura_rotate_start): he holds the tucked pose (A_1A's last frame) and the whole
 * unit turns about its axis, the speed (degrees a frame, from `start`) creeping up a degree a frame to 45, a small
 * puff of dust each full turn (he's Buzzy-sized: Koops's puffs would bury him). A sibling of the move's script (so
 * "self" is Torque), its id in `id`; DELETE_EVENT(id) and tq_unspin end it. */
#define TQ_SPIN(id, start)                                                                                           \
    BEGIN_SIBLING_EVENT_GET_ID(id)                                                                                   \
        SET_VALUE(LW(5), start)                                                                                      \
        SET_VALUE(LW(6), 0)                                                                                          \
        LOOP(0)                                                                                                      \
            IF_INT_LESS(LW(5), 45)                                                                                   \
                ADD(LW(5), 1)                                                                                        \
            END_IF                                                                                                   \
            CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, LW(5), 0)                                                    \
            ADD(LW(6), LW(5))                                                                                        \
            IF_INT_GREATER_OR_EQUAL(LW(6), 360)                                                                      \
                SUBTRACT(LW(6), 360)                                                                                 \
                CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                           \
                CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(0.6f), 0, 0, 0, 0, 0, 0, 0)    \
            END_IF                                                                                                   \
            WAIT_FRAMES(1)                                                                                           \
        END_LOOP                                                                                                     \
    END_SIBLING_EVENT

/* the spin winds down and he pops out (Koops's _restore_koura_pose): three fast quarter-turns, then the pop-out (A_1C,
 * its own hop) through the last slow quarter, square to the front again */
static EVT_BEGIN(tq_unspin)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    WAIT_FRAMES(1)
    LOOP(6)
        WAIT_FRAMES(1)
        CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 45, 0)
    END_LOOP
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1C"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    LOOP(6)
        WAIT_FRAMES(1)
        CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 15, 0)
    END_LOOP
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    RETURN
EVT_END()

/* Shell Slide: in, spin, slide through the grounded foes, out */
static EVT_BEGIN(tq_slide_evt)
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
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, 1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    CALL(evt_btl_camera_set_posoffset, 0, 20, 0, 0)
    WAIT_FRAMES(20)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    /* he pulls in head and legs, and the shell starts to turn, slowly at first */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TOGENOKO_SHELL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(12)
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_ATTACK1"), LW(13))
    /* he revs up in place: hold the stick left while the lights come on, let go after the last (the
       hammer's command); the spin builds and dust kicks up off the shell meanwhile */
    TQ_SPIN(LW(9), 0)
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcSetParamAll, 5, 15, 0, 0, 0, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 1)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 3, 1, 0)
    WAIT_FRAMES(22)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 4)
    CALL(evt_btl_camera_set_zoom, 0, 400)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(evt_snd_sfxoff, LW(13))
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_ATTACK2"), 0)
    CALL(btlevtcmd_GetResultAC, LW(14))
    CALL(btlevtcmd_StopAC)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_posoffset, 0, 0, 0, 0)
    SET_VALUE(LW(10), 0)
    /* one foe after another along the ground */
    LABEL(10)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(10.0f))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_TransStageFloorPosition, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetMoveFrame, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, LW(15))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), LW(15), 0, 0)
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
        GOTO(20)
    END_IF
    IF_BITS_SET(LW(14), 2)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        IF_INT_EQUAL(LW(10), 0)
            CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
            CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
        END_IF
    ELSE
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        IF_INT_EQUAL(LW(10), 0)
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        END_IF
    END_IF
    ADD(LW(10), 1)
    LABEL(20)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(10)
    END_IF
    /* on off the far edge of the stage, and back in from the other side to his spot, as Koops's Power Shell
       (never back on foot through the foes still reeling) */
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_TransStageFloorPosition, LW(0), LW(1), LW(2))
    SET_VALUE(LW(0), 400)
    SET_VALUE(LW(5), 0)
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(5), 1)
    IF_INT_LESS(LW(5), 0)
        SET_VALUE(LW(0), -400)
    END_IF
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, 0, 0)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    MULTIPLY(LW(0), -1)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, 0, 0)
    /* home: the spin winds down and he pops out */
    DELETE_EVENT(LW(9))
    CALL_CHILD(tq_unspin)
    WAIT_FRAMES(14) /* (A_1C's hop lands) */
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_STAY)
    WAIT_FRAMES(12)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Wrench Work: to Luigi with the wrench; the buttons shown, in order */
static EVT_BEGIN(tq_wrench_evt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, LW(3))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    /* he trots up beside Luigi, on his own side of him (in front when Torque stands first: never through Luigi),
       facing the way he goes, then turns to him */
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(5), LW(6), LW(7))
    IF_INT_GREATER(LW(5), LW(0))
        ADD(LW(0), 24)
    ELSE
        SUBTRACT(LW(0), 24)
    END_IF
    ADD(LW(2), 8)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_STAY)
    WAIT_FRAMES(4)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PEACH_MACHINE_SWITCH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(18)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
    /* each button pressed right: a clank of the wrench and a jolt of Torque as he puts his back into it (the
       press count, live from the command); no sound on a timer */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_AcGetOutputParam, 0, LW(7)) /* (a count left from an earlier command: followed down) */
        LOOP(0)
            CALL(btlevtcmd_AcGetOutputParam, 0, LW(6))
            IF_INT_LESS(LW(6), LW(7))
                SET_VALUE(LW(7), LW(6))
            END_IF
            IF_INT_GREATER(LW(6), LW(7))
                SET_VALUE(LW(7), LW(6))
                CALL(tq_pose, STRING("A_2D"), STRING("A_2B"))
                WAIT_FRAMES(7) /* (the slam of the turn) */
                CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_STG7_CRANE_BUTTON_PUSH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
                WAIT_FRAMES(7)
                CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    /* the buttons shown, in order (Vivian's Veil's command), three of them */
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
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(6))
    CALL(btlevtcmd_GetResultAC, LW(0))
    DELETE_EVENT(LW(15))
    IF_BITS_SET(LW(0), 2)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_NONE, 0, LW(7))
        CALL(tq_wrench_rate, LW(6), LW(7))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(7), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(7))
    ELSE
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        SET_VALUE(LW(6), 0)
    END_IF
    CALL(btlevtcmd_StopAC)
    /* the fix: sparkles over Luigi and his HP back */
    CALL(tq_wrench_hp, LW(6), LW(5))
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    ADD(LW(1), 50)
    CALL(evt_eff, STRING(""), STRING("recovery"), 4, LW(0), LW(1), LW(2), LW(5), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_RecoverHp, LW(3), LW(4), LW(5))
    /* (the machine's hum runs on: stopped as he walks home, the move sweep's "a sound left playing") */
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PEACH_MACHINE_OPEN1"), EVT_NULLPTR, 0, LW(13))
    IF_INT_GREATER_OR_EQUAL(LW(6), 3)
        /* every button: a twirl of the wrench */
        CALL(tq_pose, STRING("A_2C"), STRING("A_2B"))
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PEACH_MACHINE_SWITCH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        WAIT_FRAMES(36)
    ELSE
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
        WAIT_FRAMES(40)
    END_IF
    CALL(evt_snd_sfxoff, LW(13))
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL_CHILD(portSlFriendGoHome) /* (turned toward home: the caller sets his speed and pose) */
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Spike Guard: a hop in front of Luigi, he braces in his shell; A in time (as his shell glints) and the spikes
 * come up. His body language is his clips (A_3A brace, A_3B braced, A_3C the jab): nothing tilts or turns him */
static EVT_BEGIN(tq_spike_evt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, LW(3))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    /* the hop, over and down a step in front of Luigi (clear of his feet, where a partner stands to guard him),
       facing where he hops; its length from the distance (from behind Luigi a full arc over him, from in front a
       short skip, not the same high 30 frames) */
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 44)
    ADD(LW(2), 8)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(0), LW(2), 1, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("J_1A")) /* (its first frame: the crouch) */
    WAIT_FRAMES(6)
    CALL(tq_hop_frames, LW(0), LW(8))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_MarioJumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), LW(8), 0, 0)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TOGENOKO_SHELL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    /* braced toward the foes he guards Luigi from (not turned to Luigi, his back to them) */
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, 0, -1, 4, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    /* he braces: a hitch up and down into his shell, feet planted wide (A_3A), then holds braced (A_3B) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3A"))
    WAIT_FRAMES(20)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3B"))
    /* the command: press A in time (Fire Drive's, the window at the end), the spikes ready when it opens; the
       window's width by difficulty, as Infatuate's */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-3)
        SET_VALUE(LW(5), 40)
        CASE_EQUAL(-2)
        SET_VALUE(LW(5), 32)
        CASE_EQUAL(-1)
        SET_VALUE(LW(5), 24)
        CASE_EQUAL(0)
        SET_VALUE(LW(5), 20)
        CASE_EQUAL(1)
        SET_VALUE(LW(5), 16)
        CASE_EQUAL(2)
        SET_VALUE(LW(5), 10)
        CASE_DEFAULT
        SET_VALUE(LW(5), 6)
    END_SWITCH
    CALL(evt_sub_random, LW(1), 30)
    ADD(LW(1), 50)
    SET_VALUE(LW(2), LW(1))
    SUBTRACT(LW(2), LW(5))
    CALL(btlevtcmd_AcSetParamAll, 5, LW(1), LW(2), LW(1), EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 8)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 11, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    /* the cue: as the window opens, a glint off his shell and a click (the spikes ready) */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        LOOP(0)
            CALL(btlevtcmd_AcGetOutputParam, 2, LW(0))
            IF_INT_NOT_EQUAL(LW(0), 0)
                CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TOGENOKO_SHELL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
                CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
                ADD(LW(1), 22)
                ADD(LW(2), 2)
                CALL(evt_eff, STRING(""), STRING("toge_flush"), 4, LW(0), LW(1), LW(2), 12, 0, 0, 0, 0, 0, 0, 0)
                BREAK_LOOP
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(6))
    DELETE_EVENT(LW(15))
    CALL(btlevtcmd_StopAC)
    IF_BITS_SET(LW(6), 2)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_NONE, 0, LW(7))
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        ADD(LW(1), 20)
        CALL(btlevtcmd_ACSuccessEffect, LW(7), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(7))
        /* the spikes come up: he bucks up with the wrench thrust out of his shell (A_3C), the game's spike flash
           on it (his model has no spikes of its own to show), and back into the brace */
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3C"))
        WAIT_FRAMES(8) /* (the buck: the top of the jab) */
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_MARIO_STAMP_THORN1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        ADD(LW(1), 22)
        ADD(LW(2), 2)
        CALL(evt_eff, STRING(""), STRING("toge_flush"), 0, LW(0), LW(1), LW(2), 40, 0, 0, 0, 0, 0, 0, 0)
        CALL(tq_spike_on)
        WAIT_FRAMES(16)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3B"))
        WAIT_FRAMES(30)
    ELSE
        /* he tips over: no spikes this time */
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("D_4"))
        WAIT_FRAMES(40)
    END_IF
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL_CHILD(portSlFriendGoHome) /* (turned toward home: the caller sets his speed and pose) */
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* the log's line for Shell Drop (in: the pre-check, 1 a hit; the command's result word) */
static USER_FUNC(tq_drop_log) {
    const s32 hit = evtGetValue(event, event->args[0]), ac = evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    printf("[torque] Shell Drop: %s, the command %s\n", hit == 1 ? "lands on the foe" : "the foe dodges",
           (ac & 2) ? "right" : "missed");
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* Shell Drop (Ultra; the design is at the top of the file): a spring straight up and out of sight, then down out of
 * the rafters onto the foe, tucked and spinning, as a Buzzy Beetle drops off a ceiling; A just as he hits */
static EVT_BEGIN(tq_drop_evt)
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
    /* the command: the game's timed press (the jump's), A just as he hits */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(5))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(5))
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 1, 1, 0)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    /* the spring (A_4A): a deep crouch, held a beat, then he launches, head in and feet tucking up */
    CALL(tq_pose, STRING("A_4A"), STRING("J_1A"))
    WAIT_FRAMES(9)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_MET_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    /* straight up and out of the top of the picture (a jump in place: its top is far off screen); the camera
       stays on the stage and lets him go (following him up showed the black over the set) */
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.7f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 64, -1)
    END_SIBLING_EVENT
    WAIT_FRAMES(8)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_MET_SHELL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(20)
    DELETE_EVENT(LW(15))
    /* gone; the camera on the foe, and he's over it in the rafters, tucked and spinning (A_1B) */
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(3), BTL_UNIT_NONE)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetStageSize, EVT_NULLPTR, LW(8), EVT_NULLPTR)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(8), LW(2))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1B"))
    WAIT_FRAMES(18)
    /* down he comes, whistling (the falling Buzzy's own sound) */
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(6))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_MET_FALL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.6f))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 22, -1)
    LUIGI_AC_TIMED_WINDOW
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_StopAC)
    CALL(tq_drop_log, LW(6), LW(7))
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
        SET_VALUE(LW(7), 0)
        GOTO(90)
    END_IF
    /* the hit: a thud, the dust thrown off it, the stage shaken (harder on a good press) */
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_MET_LANDING1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(1.2f), 0, 0, 0, 0, 0, 0, 0)
    IF_BITS_SET(LW(7), 2)
        CALL(evt_btl_camera_shake_h, 0, 6, 0, 12, 13)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(evt_btl_camera_shake_h, 0, 3, 0, 8, 13)
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(90)
    /* he bounces off back toward his side, still spinning, each hop lower, down to the floor */
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.7f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 40)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 22, -1)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_MET_LANDING1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.6f))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 18)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 12, -1)
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 8)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 8, -1)
    /* out of the shell (A_1C, its own hop) and, on a good press, a twirl of the wrench (A_2C) */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1C"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(20)
    IF_BITS_SET(LW(7), 2)
        CALL(tq_pose, STRING("A_2C"), STRING("A_2B"))
        CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PEACH_MACHINE_SWITCH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
        WAIT_FRAMES(36)
    ELSE
        CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_STAY)
        WAIT_FRAMES(10)
    END_IF
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL_CHILD(portSlFriendGoHome) /* (turned toward home: the caller sets his speed and pose) */
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* data tags: switched in (4), victory (64), revived (67) */
static EVT_BEGIN(tq_spawn_evt)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_PARTNER, 1)
    RETURN
EVT_END()

static EVT_BEGIN(tq_win_evt)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
    RETURN
EVT_END()

static EVT_BEGIN(tq_revive_evt)
    CALL(btlevtcmd_AnimeSetPoseTable, LW(10), LW(11), PTR(kBattlePoses))
    RETURN
EVT_END()

/* appeal (data tag 5): a spin of the wrench and a clank */
static EVT_BEGIN(tq_appeal_evt)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_APPEAL)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_MARIO_APPEAL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(28)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_PEACH_MACHINE_SWITCH1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(30)
    CALL(btlevtcmd_AudienceAppeal, BTL_UNIT_SELF)
    WAIT_FRAMES(30)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* His field first strike (his shell caught a foe: Koops's slot's own strike, staged as Koops's): tucked in and
 * already spinning offstage, he shoots across into the foe, bounces back three times, spins down and pops out */
static EVT_BEGIN(tq_first_attack)
    CALL(btlevtcmd_JumpSetting, BTL_UNIT_SELF, 20, FLOAT(0.0f), FLOAT(0.7f))
    CALL(btlevtcmd_GetFirstAttackTarget, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    SET_VALUE(LW(12), PTR(&sFirst))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, LW(3), BTL_UNIT_NONE)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_TOGENOKO_SHELL1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    TQ_SPIN(LW(9), 45)
    WAIT_FRAMES(24)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(5), LW(2))
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(8.0f))
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_ATTACK2"), 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, 0, 0)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(btlevtcmd_ResultACDefence, LW(3), LW(12))
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    /* he bounces off back toward his side, still spinning, each hop lower */
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.7f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    SET_VALUE(LW(1), 0)
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 30)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 18, -1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.6f))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 20)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 12, -1)
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 8)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 8, -1)
    /* the spin winds down and he pops out */
    DELETE_EVENT(LW(9))
    CALL_CHILD(tq_unspin)
    WAIT_FRAMES(14)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL_CHILD(portSlFriendGoHome) /* (turned toward home: the caller sets his speed and pose) */
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* his first strike's weapon: Koops's (always hits the front foe, 2-5 by rank), his own script */
static void makeFirst(void) {
    sFirst = partyWeapon_NokotarouFirstAttack;
    sFirst.attackEvtScript = tq_first_attack;
}

/* the Red Shells' exhibition: upright they're Defense 4, a flip lasts only till their turn, and Luigi acts
 * first: the Hammer and the Slide turned them over and back for ever with no harm. For that bout he goes through. */
static int sSlidePierce PORT_STATE_DATA;
void portTorqueSlidePierce(int on) {
    sSlidePierce = on;
    if (on) {
        sSlide.special |= SPECIAL_PIERCES_DEFENSE;
    } else {
        sSlide.special &= ~SPECIAL_PIERCES_DEFENSE;
    }
}

static BattleUnitKind* torqueUnit(void) {
    int n = 0;
    /* Shell Slide: every grounded foe in turn; flips shelled ones */
    sSlide = partyWeapon_NokotarouSyubibinKoura;
    sSlide.name = "sl_tq_slide";
    sSlide.description = "sl_tq_slide_h";
    /* his command is the hammer's lights (SetupAC 3), not Shell Toss's gauge: its help said "the gauge" (achelp MISMATCH) */
    sSlide.acHelpMsg = "msg_ac_hammer";
    sSlide.baseFpCost = 0;
    /* (Koops's Shell Toss at the same rank, 1/2, 2/3, 3/5: 2/2/3 left him behind from Super on) */
    sSlide.hpDamageWork[0] = 1, sSlide.hpDamageWork[1] = 2;
    sSlide.hpDamageWork[2] = 2, sSlide.hpDamageWork[3] = 3;
    sSlide.hpDamageWork[4] = 3, sSlide.hpDamageWork[5] = 5;
    sSlide.special |= SPECIAL_FLIPS_SHELLED | (sSlidePierce ? SPECIAL_PIERCES_DEFENSE : 0);
    sSlide.attackEvtScript = tq_slide_evt;
    /* Wrench Work: Luigi only */
    sWrench = partyWeapon_NokotarouKouraGuard;
    sWrench.name = "sl_tq_wrench";
    sWrench.description = "sl_tq_wrench_h";
    /* (his command is the buttons in turn, SetupAC 10: Shell Shield's help, inherited, told of its swing) */
    sWrench.acHelpMsg = "msg_ac_kagegakure";
    sWrench.baseFpCost = 3;
    sWrench.attackEvtScript = tq_wrench_evt;
    /* Spike Guard: Luigi only */
    sSpike = partyWeapon_NokotarouKouraGuard;
    sSpike.name = "sl_tq_spike";
    sSpike.description = "sl_tq_spike_h";
    sSpike.baseFpCost = 4;
    /* his command is a press in time (SetupAC 11), not the Shell Shield's swing: his own help line */
    sSpike.acHelpMsg = "sl_tq_spike_ac";
    sSpike.attackEvtScript = tq_spike_evt;
    /* Shell Drop (Ultra): 5 FP, one foe on the ground or in the air (Headbonk's reach, spiky foes too): 3/6 (the
       rank's own pair: he has it only at Ultra); grounds a winged foe, flips a shelled one; his shell shrugs off a
       spiky or fiery top */
    sDrop = partyWeapon_ChristineNormalAttack;
    sDrop.name = "sl_tq_drop";
    sDrop.description = "sl_tq_drop_h";
    sDrop.acHelpMsg = "sl_tq_drop_ac";
    sDrop.icon = partyWeapon_NokotarouTsuranukiKoura.icon;
    sDrop.baseFpCost = 5;
    sDrop.hpDamageFn = weaponGetPowerFromPartyAttackLv;
    memset(sDrop.hpDamageWork, 0, sizeof(sDrop.hpDamageWork));
    sDrop.hpDamageWork[0] = 3, sDrop.hpDamageWork[1] = 6;
    sDrop.hpDamageWork[2] = 3, sDrop.hpDamageWork[3] = 6;
    sDrop.hpDamageWork[4] = 3, sDrop.hpDamageWork[5] = 6;
    sDrop.targetPropertyFlags = TARGET_PROP_NO_CEILING | TARGET_PROP_START_OPPOSING_SIDE;
    sDrop.counterResistFlags |= COUNTER_RESIST_TOP_SPIKY | COUNTER_RESIST_FIERY;
    sDrop.attackEvtScript = tq_drop_evt;
    makeFirst();

    sParts[0] = unitdata_Party_Nokotarou.parts[0];
    sParts[0].partName = "sl_name_torque";
    sParts[0].modelName = MODEL;
    sParts[0].poseTable = kBattlePoses;
    sParts[0].defense = &kDefense;
    sParts[0].attributes &= ~(PART_ATTR_SHELLED | PART_ATTR_GUARD_COVER);
    sData[n].tag = 5, sData[n++].data = tq_appeal_evt;
    sData[n].tag = 6, sData[n++].data = portSlFriendAudienceAttack;
    sData[n].tag = 4, sData[n++].data = tq_spawn_evt;
    sData[n].tag = 1, sData[n++].data = (void*)makeMenu;
    sData[n].tag = 48, sData[n++].data = btldefaultevt_Dummy;
    sData[n].tag = 64, sData[n++].data = tq_win_evt;
    sData[n].tag = 7, sData[n++].data = subset_attack_ready_jump_event;
    sData[n].tag = 67, sData[n++].data = tq_revive_evt;
    sData[n].tag = 47, sData[n++].data = btldefaultevt_avoid_counter_event;
    sData[n].tag = 0, sData[n].data = NULL;
    sKind = unitdata_Party_Nokotarou;
    sKind.name = "sl_name_torque";
    sKind.parts = sParts;
    sKind.dataTable = sData;
    return &sKind;
}
