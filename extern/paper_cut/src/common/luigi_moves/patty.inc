/* Patty in battle: poses, moves and numbers. Included by port/src/common/luigi_patty_pc.c, which has say(), rank() and the flung ring
 * (patty_ring_fly, patty_rings_hide, patty_ring_done). */
static PoseTableEntry kBattlePoses[] = {
    {1, "N_1"}, {2, "Y_1"}, {9, "Y_1"}, {5, "K_1"}, {4, "X_1"}, {3, "X_1"}, {27, "D_1"},
    {BTL_POSE_NORMAL, "S_1"}, {29, "Q_1"}, {30, "Q_1"}, {37, "S_1"}, {31, "S_1"}, {BTL_POSE_DAMAGE, "D_1"},
    {BTL_POSE_WALK, "W_1"}, {BTL_POSE_RUN, "R_1"}, {BTL_POSE_PERIL, "X_1"}, {BTL_POSE_DANGER, "X_1"},
    {BTL_POSE_ESCAPE_FAIL, "D_1"}, {BTL_POSE_ESCAPE_FAIL_END, "S_1"}, {BTL_POSE_TALK, "T_1"},
    {BTL_POSE_ITEM_USE, "S_1"}, {BTL_POSE_COMMAND_WAIT, "S_1"}, {BTL_POSE_APPEAL, "O_1"},
    {BTL_POSE_ZERO_GRAVITY, "S_1"}, {49, "S_1"}, {BTL_POSE_DEFEND, "S_1"}, {BTL_POSE_STAY_DEFAULT, "S_1"},
};

static BattleWeapon sHop, sSpin, sSpinFull, sToss, sBun, sFirst, sOrder;
/* the party menu's rows, in rank order (Normal: Spin Hop, Top Spin; Super: Layer Toss; Ultra: Tall Order) */
static BattleWeapon* sWaza[4] = {&sHop, &sSpin, &sToss, &sOrder};
static int sOrderLayers PORT_STATE_DATA; /* Tall Order: the buttons of the order pressed (0 .. 4) */
static BattleUnitKind sKind;
static BattleUnitKindPart sParts[1];
static BattleDataEntry sData[16];
static int sSpinLevel PORT_STATE_DATA; /* Top Spin's gauge level reached (0 missed .. 3 full) */

static const char* moveName(const BattleWeapon* w) {
    return w == NULL ? "?" : w == &sHop ? "Spin Hop" : w == &sSpin || w == &sSpinFull ? "Top Spin"
                           : w == &sToss ? "Layer Toss" : w == &sBun ? "Layer Toss (the bun)"
                           : w == &sFirst ? "first strike" : w == &sOrder ? "Tall Order" : "?";
}

/* a (fail, success) pair per rank (Normal, Super, Ultra): the command's success bit and his own rank */
static s32 pattyPower(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    const int ok = _battleWorkPointer != NULL && ((_battleWorkPointer->actionCommands.result >> 1) & 1);
    const int r = rank();
    const s32 power = weapon->hpDamageWork[ok + 2 * r];
    (void)attacker;
    (void)part;
    say("%s hits unit kind %d: %d (rank %d, command %s)", moveName(weapon), target != NULL ? (int)target->currentKind : -1,
        (int)power, r, ok ? "ok" : "missed");
    return power;
}

/* Top Spin: by the gauge level reached (hpDamageWork[level]), his rank added */
static s32 pattyLevelPower(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    const int lv = sSpinLevel < 0 ? 0 : sSpinLevel > 3 ? 3 : sSpinLevel;
    const int r = rank();
    const s32 power = weapon->hpDamageWork[lv] + r;
    (void)attacker;
    (void)part;
    say("%s hits unit kind %d: %d (rank %d, gauge level %d)", moveName(weapon),
        target != NULL ? (int)target->currentKind : -1, (int)power, r, lv);
    return power;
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

/* Tall Order: 2 with nothing built, + 1 a layer (6 with the whole order of four) */
static s32 pattyOrderPower(BattleUnit* attacker, BattleWeapon* weapon, BattleUnit* target, BattleUnitPart* part) {
    const int layers = sOrderLayers < 0 ? 0 : sOrderLayers > 4 ? 4 : sOrderLayers;
    const s32 power = 2 + layers;
    (void)attacker;
    (void)part;
    say("%s hits unit kind %d: %d (rank %d, %d layers)", moveName(weapon), target != NULL ? (int)target->currentKind : -1,
        (int)power, rank(), layers);
    return power;
}

/* his battle menu (unit data tag 1): Spin Hop and Top Spin, Layer Toss from Super, Tall Order from Ultra (as the
   party menu) */
static void makeMenu(BattleCommand* command, s32* count) {
    addMove(command, count, &sHop);
    addMove(command, count, &sSpin);
    if (rank() >= 1) {
        addMove(command, count, &sToss);
    }
    if (rank() >= 2) {
        addMove(command, count, &sOrder);
    }
}

/* his body (part 1) plays "A_4<kind><n>" (Tall Order's clips by the order's height) */
static void orderPose(EventEntry* event, char kind, int n) {
    BattleUnitPart* part = BattleGetUnitPartsPtr(BattleTransID(event, BTL_UNIT_SELF), 1);
    char name[8];
    snprintf(name, sizeof(name), "A_4%c%d", kind, n < 0 ? 0 : n > 4 ? 4 : n);
    if (part != NULL) {
        BtlUnit_SetAnim(part, name);
    }
}

/* Tall Order's command while it runs (blocks until it is over): each button pressed springs him a layer taller
   (A_4B<n>), then he teeters there (A_4C<n>); out: the buttons pressed */
static USER_FUNC(patty_order_build) {
    static int sShown PORT_STATE_DATA, sSince PORT_STATE_DATA;
    const BattleActions* ac = &_battleWorkPointer->actionCommands;
    const int running = ac->maincb != NULL && ac->acState < 1002;
    int n = *(const s32*)&ac->outputParams[0];
    if (isFirstCall) {
        sShown = 0;
        sSince = 0;
    }
    if (n < 0) {
        n = 0;
    }
    if (n > sShown && n <= 4) {
        sShown = n;
        sSince = 0;
        orderPose(event, 'B', n);
        psndSFXOn("SFX_ENM_HANNYA_MOVE2");
        say("Tall Order: layer %d", n);
    } else if (++sSince == 10) {
        orderPose(event, 'C', sShown);
    }
    if (running) {
        return EVT_RETURN_BLOCK;
    }
    evtSetValue(event, event->args[0], sShown);
    return EVT_RETURN_DONE;
}

/* in: the command's result word, the buttons pressed: out (the second): the layers built (0 when it failed), and the
   topple from that height started (A_4D<n>) */
static USER_FUNC(patty_order_topple) {
    const int result = evtGetValue(event, event->args[0]);
    const int n = evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    sOrderLayers = (result & 2) ? (n < 0 ? 0 : n > 4 ? 4 : n) : 0;
    say("Tall Order: ButtonDown %s, %d layers", (result & 2) ? "command ok" : "command missed", sOrderLayers);
#ifdef LUIGI_HOST_POWER
    LUIGI_HOST_POWER(&sOrder, 2 + sOrderLayers);
#endif
    evtSetValue(event, event->args[1], sOrderLayers);
    orderPose(event, 'D', sOrderLayers);
    return EVT_RETURN_DONE;
}

/* out: Spin Hop's most hops (2, 3 at Ultra); Layer Toss's shots (3, 5 at Ultra) */
static USER_FUNC(patty_counts) {
    const int r = rank();
    (void)isFirstCall;
    evtSetValue(event, event->args[0], r >= 2 ? 3 : 2);
    evtSetValue(event, event->args[1], r >= 2 ? 5 : 3);
    return EVT_RETURN_DONE;
}

/* in: the move's name, which (hop, shot), the command's result word, its output 0: logged (the rows read it) */
static USER_FUNC(patty_ac_log) {
    const char* move = (const char*)evtGetValue(event, event->args[0]);
    const int which = evtGetValue(event, event->args[1]);
    const int result = evtGetValue(event, event->args[2]);
    const int out = evtGetValue(event, event->args[3]);
    (void)isFirstCall;
    say("%s %d: %s, result %d, output %d", move != NULL ? move : "?", which,
        result & 2 ? "command ok" : "command missed", result, out);
    return EVT_RETURN_DONE;
}

/* in: the gauge level Top Spin's command reached (0 missed): out: the weapon it hits with (at full, the Dizzy) */
static USER_FUNC(patty_spin_level) {
    const int lv = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    sSpinLevel = lv < 0 ? 0 : lv > 3 ? 3 : lv;
#ifdef LUIGI_HOST_POWER /* (a game of its own around these scripts) */
    LUIGI_HOST_POWER(sSpinLevel >= 3 ? &sSpinFull : &sSpin, 1 + sSpinLevel + rank());
#endif
    evtSetValue(event, event->args[1], (EvtWord)(sSpinLevel >= 3 ? &sSpinFull : &sSpin));
    say("Top Spin: PowerGaugeLv level %d", sSpinLevel);
    return EVT_RETURN_DONE;
}

/* in: the gauge level, the sign level it earned (the tests read the log) */
static USER_FUNC(patty_sign_log) {
    (void)isFirstCall;
    say("Top Spin: gauge level %d, sign level %d", (int)evtGetValue(event, event->args[0]),
        (int)evtGetValue(event, event->args[1]));
    return EVT_RETURN_DONE;
}

/* in: the shot (0..), the shots: out: its weapon (the last one, the bun's, lowers Defense) and its ring's colour
   (0 the bun .. 8: wa.1 .. wa.9 in his texture; the layers under the bun first) */
static USER_FUNC(patty_toss_shot) {
    const int i = evtGetValue(event, event->args[0]);
    const int n = evtGetValue(event, event->args[1]);
    const int last = i + 1 >= n;
    (void)isFirstCall;
    evtSetValue(event, event->args[2], (EvtWord)(last ? &sBun : &sToss));
    evtSetValue(event, event->args[3], last ? 0 : 1 + i % 8);
    return EVT_RETURN_DONE;
}

/* his unit's work word for Top Spin's whirl sound while it plays (patty_damage stops it) */
#define UW_PATTY_SPIN_SFX 15
/* and Layer Toss's ring-hiding sibling's event id while the move runs */
#define UW_PATTY_RINGS_EVT 14

/* a foe out of the way (LW(5): PreCheckDamage's answer): its own dodge */
#define PATTY_AVOID                                   \
    IF_INT_EQUAL(LW(5), 3)                            \
        CALL(btlevtcmd_StartAvoid, LW(3), 38)         \
    END_IF                                            \
    IF_INT_EQUAL(LW(5), 6)                            \
        CALL(btlevtcmd_StartAvoid, LW(3), 39)         \
    END_IF                                            \
    IF_INT_EQUAL(LW(5), 2)                            \
        CALL(btlevtcmd_StartAvoid, LW(3), 40)         \
    END_IF

/* his landing puff is kemuri_test 5 (Koops's shell puff), never 4: that is the enemies' KO smoke, and read as him
   being knocked out on every landing (12-11 clips) */

/* back to his place in a spinning hop: A as he lands for a Stylish (A_1E: he tips his bun like a hat); no Stylish,
   his landing (A_1D). (No whole-unit squash or spin as a pose; every look is a clip of his.) */
static EVT_BEGIN(patty_hop_home)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1C"))
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, FLOAT(0.5f)) /* (0.7 took him out of the top of the shot) */
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL_CHILD(portSlFriendFaceTo)
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 26, -1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_ACRStart, BTL_UNIT_SELF, 0, 25, 25, 15)
    CALL(btlevtcmd_ACRGetResult, LW(6), LW(7))
    CALL(btlevtcmd_WaitEventEnd, LW(15))
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF) /* (home: to the foes for his landing and Stylish) */
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(0.7f), 0, 0, 0, 0, 0, 0, 0)
    IF_INT_GREATER_OR_EQUAL(LW(6), 2)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1E"))
        /* (the move's own weapon, LW(12), which every caller sets, his first strike too: that has no command menu
           to ask) */
        CALL(btlevtcmd_AudienceDeclareAcrobatResult, LW(12), 1, 0, 0, 0)
        WAIT_FRAMES(42)
    ELSE
        CALL(evt_audience_acrobat_notry)
        CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1D"))
        WAIT_FRAMES(20)
    END_IF
    RETURN
EVT_END()

/* Spin Hop: he spins up before the foe and hops onto it; A just as he lands (TimingWide) and he hops again, up to
 * 2 hops (3 at Ultra) */
static EVT_BEGIN(patty_spin_hop)
    CALL(btlevtcmd_JumpSetting, BTL_UNIT_SELF, 20, FLOAT(0.0f), FLOAT(0.45f)) /* (a hop that stays in the shot) */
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
    CALL(evt_btl_camera_set_zoom, 0, 220)
    /* up to the foe, then the spin-up */
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 50)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 0, -1, 0)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(patty_counts, LW(11), LW(9))
    SET_VALUE(LW(10), 0)
    LABEL(10)
    /* the command for this hop: A in the window that closes as he lands */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-3)
        SET_VALUE(LW(5), 14)
        CASE_EQUAL(-2)
        SET_VALUE(LW(5), 12)
        CASE_EQUAL(-1)
        SET_VALUE(LW(5), 10)
        CASE_EQUAL(0)
        SET_VALUE(LW(5), 8)
        CASE_EQUAL(1)
        SET_VALUE(LW(5), 6)
        CASE_EQUAL(2)
        SET_VALUE(LW(5), 5)
        CASE_DEFAULT
        SET_VALUE(LW(5), 4)
    END_SWITCH
    SET_VALUE(LW(1), 28)
    SUBTRACT(LW(1), LW(5))
    CALL(btlevtcmd_AcSetParamAll, 5, 28, LW(1), 28, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    IF_INT_GREATER(LW(10), 0)
        CALL(btlevtcmd_AcSetFlag, 9)
    ELSE
        CALL(btlevtcmd_AcSetFlag, 8)
    END_IF
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 11, 1, 0)
    IF_INT_EQUAL(LW(10), 0)
        WAIT_FRAMES(22)
    ELSE
        WAIT_FRAMES(2)
    END_IF
    /* the hop, onto its head */
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, LW(3), LW(6))
    ADD(LW(1), LW(6))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 28, -1)
    END_SIBLING_EVENT
    IF_INT_GREATER(LW(10), 0)
        CALL(btlevtcmd_StartAC, 0)
    ELSE
        CALL(btlevtcmd_StartAC, 1)
    END_IF
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_WaitEventEnd, LW(15))
    /* he lands: the dust, the Spania's stop, his landing (the layers pile down and spring: A_1D) */
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(0.7f), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1D"))
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(8))
    CALL(patty_ac_log, PTR("Spin Hop: TimingWide, hop"), LW(10), LW(7), LW(8))
    ADD(LW(10), 1)
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), 256, LW(5))
    IF_INT_NOT_EQUAL(LW(5), 1)
        PATTY_AVOID
        GOTO(80)
    END_IF
    IF_BITS_SET(LW(7), 2)
        IF_INT_GREATER_OR_EQUAL(LW(10), LW(11))
            CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        ELSE
            CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_AC_SUCCESS, LW(5))
        END_IF
        SET_VALUE(LW(9), LW(10))
        SUBTRACT(LW(9), 1)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(9), LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CommandCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        GOTO(80)
    END_IF
    WAIT_FRAMES(4)
    /* another hop while the timing holds and the foe stands */
    CALL(btlevtcmd_GetHp, LW(3), LW(9))
    IF_INT_GREATER(LW(9), 0)
        IF_INT_LESS(LW(10), LW(11))
            GOTO(10)
        END_IF
    END_IF
    LABEL(80)
    CALL(portKoAt0, LW(3), LW(4)) /* (a hop short of the last one took it to 0 HP) */
    CALL(btlevtcmd_StopAC)
    WAIT_FRAMES(4)
    CALL_CHILD(patty_hop_home)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Top Spin: he revs his spin, faster and faster, while the gauge fills: L and R together to stop it, the higher the
 * better (PowerGaugeLv); then he whirls across the stage through every foe on the ground, a smoke trail behind him,
 * and wobbles to a stop */
static EVT_BEGIN(patty_top_spin)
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
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    /* the gauge: the least for a hit at all, then levels 2 and 3 (harder, higher) */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
        SET_VALUE(LW(0), 15)
        SET_VALUE(LW(1), 45)
        SET_VALUE(LW(2), 75)
        CASE_EQUAL(-1)
        SET_VALUE(LW(0), 20)
        SET_VALUE(LW(1), 50)
        SET_VALUE(LW(2), 80)
        CASE_EQUAL(0)
        SET_VALUE(LW(0), 25)
        SET_VALUE(LW(1), 55)
        SET_VALUE(LW(2), 85)
        CASE_DEFAULT
        SET_VALUE(LW(0), 30)
        SET_VALUE(LW(1), 62)
        SET_VALUE(LW(2), 90)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, 0, 3, LW(0), LW(1), LW(2), EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 16, 1, 0)
    WAIT_FRAMES(22)
    /* he revs, spinning faster as the gauge fills */
    BEGIN_SIBLING_EVENT_GET_ID(LW(15))
        SET_VALUE(LW(8), 0)
        SET_VALUE(LW(9), 6)
        LOOP(0)
            ADD(LW(8), LW(9))
            CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, LW(8), 0)
            IF_INT_LESS(LW(9), 30) /* (faster strobed: the cards flicked edge-on, he vanished) */
                ADD(LW(9), 1)
            END_IF
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(9))
    CALL(patty_ac_log, PTR("Top Spin: PowerGaugeLv"), 0, LW(7), LW(9))
    IF_BITS_CLEAR(LW(7), 2)
        SET_VALUE(LW(9), 0)
    END_IF
    CALL(patty_spin_level, LW(9), LW(13))
    /* the whirl across: the Spania's rush, a smoke trail */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE1"), EVT_NULLPTR, 0, LW(14))
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, UW_PATTY_SPIN_SFX, LW(14))
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    BEGIN_SIBLING_EVENT_GET_ID(LW(11))
        LOOP(0)
            CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
            CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(1.0f), 0, 0, 0, 0, 0, 0, 0)
            WAIT_FRAMES(5)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(10.0f))
    LABEL(10)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 0, -1, 0)
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(13), 256, LW(5))
    IF_INT_NOT_EQUAL(LW(5), 1)
        PATTY_AVOID
        GOTO(50)
    END_IF
    CALL(evt_btl_camera_shake_h, 0, 2, 0, 6, 13)
    IF_INT_GREATER(LW(9), 0)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        /* the sign follows the gauge level it hit with (1-3: each short of full drops it a step) */
        SET_VALUE(LW(6), LW(9))
        SUBTRACT(LW(6), 3)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(6), LW(6))
        CALL(patty_sign_log, LW(9), LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(13), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(50)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(10)
    END_IF
    /* past the last: he wobbles to a stop */
    CALL(btlevtcmd_StopAC)
    DELETE_EVENT(LW(11))
    DELETE_EVENT(LW(15))
    CALL(evt_snd_sfxoff, LW(14))
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, UW_PATTY_SPIN_SFX, 0)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_2C"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(34) /* (A_2C: the spin runs down, the layers wobbling and settling) */
    /* home */
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL_CHILD(portSlFriendGoHome)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Layer Toss: his rings fan out; for each shot the sight is steered onto a foe in turn (ShotTarget) and he flings
 * one ring at it, spinning flat; the last is the bun (Defense -1 for a turn); then the rings come back */
static EVT_BEGIN(patty_layer_toss)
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
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(20)
    /* the aim, held (A_3D, from where A_3A leaves the wheel): never A_3A's last frame frozen through the sight */
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3D"))
    /* (the rings he flings stay off his stack until they come back: a sibling, ended with the move) */
    CALL(patty_ring_done)
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))
        LOOP(0)
            CALL(patty_rings_hide)
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, UW_PATTY_RINGS_EVT, LW(13))
    CALL(patty_counts, LW(9), LW(11))
    SET_VALUE(LW(10), 0)
    LABEL(10)
    /* the sight onto this foe */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    CALL(btlevtcmd_AcSetParamAll, LW(3), LW(4), 80, LW(0), EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 8, 1, 0)
    WAIT_FRAMES(20)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_StopAC)
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(patty_ac_log, PTR("Layer Toss: ShotTarget, shot"), LW(10), LW(7), 0)
    /* the fling: one ring off his stack, spinning flat, at it (a miss: over its head and on) */
    CALL(patty_toss_shot, LW(10), LW(11), LW(9), LW(8))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetPos, LW(3), LW(13), LW(14), LW(15))
    IF_BITS_CLEAR(LW(7), 2)
        ADD(LW(14), 40)
    END_IF
    CALL(patty_ring_fly, LW(8), LW(10), LW(0), LW(1), LW(2), LW(13), LW(14), LW(15), 18)
    IF_BITS_SET(LW(7), 2)
        CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(9), 256, LW(5))
        IF_INT_NOT_EQUAL(LW(5), 1)
            PATTY_AVOID
            GOTO(50)
        END_IF
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(9), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(evt_eff, 0, STRING("small_star"), 3, LW(0), LW(1), LW(2), 0, -1, 0, 3, 0, 0, 0, 0)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(10), LW(6))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(50)
    ADD(LW(10), 1)
    IF_INT_LESS(LW(10), LW(11))
        /* the next foe still up (round again past the last; none left: no more rings) */
        CALL(portNextStandingTarget, LW(3), LW(4))
        IF_INT_NOT_EQUAL(LW(3), -1)
            /* (A_3D again, not A_3A: that folded the wheel back into his stack and fanned it out each shot) */
            CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3D"))
            WAIT_FRAMES(6)
            GOTO(10)
        END_IF
    END_IF
    /* the rings come back */
    CALL(btlevtcmd_GetUnitWork, BTL_UNIT_SELF, UW_PATTY_RINGS_EVT, LW(0))
    DELETE_EVENT(LW(0))
    CALL(patty_ring_done)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_3C"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(30)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* Tall Order: in front of the foes he takes the order (the buttons shown, in order: ButtonDown); each button builds
 * him a layer taller; then the tower topples and his layers tumble across the stage onto every foe; then back
 * together and home */
static EVT_BEGIN(patty_tall_order)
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
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 330)
    /* up to the front of the foes, then facing them */
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 60)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 0, -1, 0)
    CALL(btlevtcmd_CalculateFaceDirection, BTL_UNIT_SELF, -1, LW(3), LW(4), 16, LW(15))
    CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(15))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_4C0"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    /* the order: four buttons, in order (Torque's Wrench Work's times) */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    SUBTRACT(LW(0), 3)
    SWITCH(LW(0))
        CASE_LESS_OR_EQUAL(-2)
        SET_VALUE(LW(0), 330)
        CASE_EQUAL(-1)
        SET_VALUE(LW(0), 270)
        CASE_EQUAL(0)
        SET_VALUE(LW(0), 220)
        CASE_EQUAL(1)
        SET_VALUE(LW(0), 180)
        CASE_DEFAULT
        SET_VALUE(LW(0), 140)
    END_SWITCH
    CALL(btlevtcmd_AcSetParamAll, LW(0), 1, 4, -3, 4, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 2)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 10, 1, 0)
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    CALL(patty_order_build, LW(8))
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(8))
    CALL(patty_ac_log, PTR("Tall Order: ButtonDown"), 0, LW(7), LW(8))
    CALL(btlevtcmd_StopAC)
    WAIT_FRAMES(8)
    /* the topple: the tower tips (A_4D: the layers come off at its 12th frame and land from its 22nd) */
    CALL(patty_order_topple, LW(7), LW(8))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    WAIT_FRAMES(24) /* (the bottom ring lands at 22, the bun at 32: each foe hit as the layers come down on it) */
    SET_VALUE(LW(10), 0)
    LABEL(10)
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), 256, LW(5))
    IF_INT_NOT_EQUAL(LW(5), 1)
        PATTY_AVOID
        GOTO(50)
    END_IF
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(1.0f), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(evt_btl_camera_shake_h, 0, 3, 0, 8, 13)
    IF_INT_GREATER(LW(8), 0)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        /* the sign by what was built (the whole order the best) */
        SET_VALUE(LW(6), LW(8))
        SUBTRACT(LW(6), 4)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(6), LW(6))
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    LABEL(50)
    WAIT_FRAMES(4)
    ADD(LW(10), 4)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(10)
    END_IF
    /* the rest of the topple (44 frames, 24 + 4 a foe gone), a beat lying there, then back together */
    SET_VALUE(LW(0), 26)
    SUBTRACT(LW(0), LW(10))
    IF_INT_GREATER(LW(0), 0)
        WAIT_FRAMES(LW(0))
    END_IF
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_4E"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(26)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(10)
    /* home */
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL_CHILD(portSlFriendGoHome)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL_CHILD(btldefaultevt_SuitoruBadgeEffect)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

/* his field first strike (his hop landed on a foe): in from offstage, the spin-up, one hop onto it */
static EVT_BEGIN(patty_first_attack)
    CALL(btlevtcmd_JumpSetting, BTL_UNIT_SELF, 20, FLOAT(0.0f), FLOAT(0.45f)) /* (a hop that stays in the shot) */
    CALL(btlevtcmd_GetFirstAttackTarget, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    SET_VALUE(LW(12), PTR(&sFirst))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 220)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    WAIT_FRAMES(40)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, LW(3), LW(0), 50)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(6.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), 0, LW(2), 0, -2, 0)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1A"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_CHARGE1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    WAIT_FRAMES(12)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_GetHeight, LW(3), LW(6))
    ADD(LW(1), LW(6))
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("A_1B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE2"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 26, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_eff, 0, STRING("kemuri_test"), 5, LW(0), LW(1), LW(2), FLOAT(0.7f), 0, 0, 0, 0, 0, 0, 0)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SFX_ENM_HANNYA_MOVE3"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    CALL_CHILD(patty_hop_home)
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    LABEL(99)
    CALL(btlevtcmd_ResetFaceDirection, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static EVT_BEGIN(patty_wait)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(patty_damage)
    /* (a spike counter mid-whirl ends Top Spin's event before it stops its whirl sound) */
    CALL(btlevtcmd_GetUnitWork, BTL_UNIT_SELF, UW_PATTY_SPIN_SFX, LW(0))
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL(evt_snd_sfxoff, LW(0))
        CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, UW_PATTY_SPIN_SFX, 0)
    END_IF
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    SET_VALUE(LW(10), -2)
    SET_VALUE(LW(11), 1)
    CALL_CHILD(btldefaultevt_Damage)
    RETURN
EVT_END()

static EVT_BEGIN(patty_attack)
    RETURN
EVT_END()

/* he spins in from offstage to his place */
static EVT_BEGIN(patty_entry)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 250)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    WAIT_FRAMES(40)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_SELF, 1, BTL_POSE_RUN)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, FLOAT(4.0f))
    CALL(btlevtcmd_SetMoveSoundDataWork, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_SUBMOVE1L"), STRING("SFX_PARTY_BATTLE_SUBMOVE1R"), 0, 6, 6, 0, 0)
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -2, 0)
    CALL(btlevtcmd_AnimeChangePoseFromTable, BTL_UNIT_SELF, 1)
    RETURN
EVT_END()

static EVT_BEGIN(patty_init)
    CALL(btlevtcmd_SetEventWait, BTL_UNIT_SELF, PTR(patty_wait))
    CALL(btlevtcmd_SetEventAttack, BTL_UNIT_SELF, PTR(patty_attack))
    CALL(btlevtcmd_SetEventDamage, BTL_UNIT_SELF, PTR(patty_damage))
    CALL(btlevtcmd_SetEventConfusion, BTL_UNIT_SELF, PTR(btldefaultevt_Confuse))
    CALL(btlevtcmd_SetWalkSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 15, 13)
    CALL(btlevtcmd_SetRunSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_MOVE1L"), STRING("SFX_PARTY_BATTLE_MOVE1R"), 0, 6, 6)
    CALL(btlevtcmd_SetJumpSound, BTL_UNIT_SELF, STRING("SFX_PARTY_BATTLE_JUMP1"), STRING("SFX_PARTY_BATTLE_LANDING1"))
    CALL(btlevtcmd_SetEventEntry, BTL_UNIT_SELF, PTR(patty_entry))
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static EVT_BEGIN(patty_win)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("Y_1"))
    WAIT_FRAMES(48)
    RETURN
EVT_END()

/* his Appeal: he tips his bun like a hat, it turns over twice in the air (O_1), and a sesame sparkle */
static EVT_BEGIN(patty_appeal)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_SELF, 1, STRING("O_1"))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_MARIO_APPEAL1"), LW(0), LW(1), LW(2), 0)
    WAIT_FRAMES(18)
    ADD(LW(1), 48)
    CALL(evt_eff, 0, STRING("small_star"), 3, LW(0), LW(1), LW(2), 0, -1, 0, 3, 0, 0, 0, 0)
    CALL(btlevtcmd_AnimeWaitPlayComplete, BTL_UNIT_SELF, 1)
    CALL(btlevtcmd_AudienceAppeal, BTL_UNIT_SELF)
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN
EVT_END()

static void makeWeapons(void) {
    const int r = rank();
    /* Spin Hop: 0 FP, one foe (ground or air), hops: 1/1, 1/2, 2/2 (fail/success; Normal, Super, Ultra) */
    sHop = partyWeapon_YoshiNormalAttack;
    sHop.name = "sl_pa_hop";
    sHop.description = "sl_pa_hop_h";
    sHop.acHelpMsg = "sl_pa_hop_ac";
    sHop.baseFpCost = 0;
    sHop.hpDamageFn = pattyPower;
    memset(sHop.hpDamageWork, 0, sizeof(sHop.hpDamageWork));
    sHop.hpDamageWork[0] = 1, sHop.hpDamageWork[1] = 1;
    sHop.hpDamageWork[2] = 1, sHop.hpDamageWork[3] = 2;
    sHop.hpDamageWork[4] = 2, sHop.hpDamageWork[5] = 2;
    sHop.special &= ~SPECIAL_DIMINISHING_BY_HIT; /* (Yoshi's pounds lessen by the hit: his hops don't) */
    sHop.targetPropertyFlags = TARGET_PROP_NO_CEILING | TARGET_PROP_JUMPLIKE | TARGET_PROP_START_OPPOSING_SIDE;
    sHop.attackEvtScript = patty_spin_hop;
    /* Top Spin: 3 FP, every foe on the ground: by the gauge level 1/2/3/4 (missed, 1, 2, full), his rank added */
    sSpin = partyWeapon_YoshiNormalAttack;
    sSpin.name = "sl_pa_spin";
    sSpin.description = "sl_pa_spin_h";
    sSpin.acHelpMsg = "sl_pa_spin_ac";
    sSpin.baseFpCost = 3;
    sSpin.hpDamageFn = pattyLevelPower;
    memset(sSpin.hpDamageWork, 0, sizeof(sSpin.hpDamageWork));
    sSpin.hpDamageWork[0] = 1, sSpin.hpDamageWork[1] = 2;
    sSpin.hpDamageWork[2] = 3, sSpin.hpDamageWork[3] = 4;
    sSpin.targetClassFlags = TARGET_CLASS_NO_TREE_OR_SWITCH | TARGET_CLASS_NO_SYSTEM_UNIT | TARGET_CLASS_NO_OWN_ALLIANCE |
                             TARGET_CLASS_NO_SELF | TARGET_CLASS_MAIN_PARTS | TARGET_CLASS_MULTIPLE;
    sSpin.targetPropertyFlags = TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_CEILING | TARGET_PROP_START_OPPOSING_SIDE;
    sSpin.special = SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_FLIPS_SHELLED |
                    SPECIAL_UNGUARDABLE;
    sSpin.attackEvtScript = patty_top_spin;
    sSpinFull = sSpin; /* at full: Dizzy, 30% */
    sSpinFull.dizzyChance = 30;
    sSpinFull.dizzyTime = 2;
    /* Layer Toss: 4 FP, from Super, any foe, a ring a shot: 1 each (Ultra 2); a miss is a miss; no contact */
    sToss = sSpin;
    sToss.name = "sl_pa_toss";
    sToss.description = "sl_pa_toss_h";
    sToss.acHelpMsg = "sl_pa_toss_ac";
    sToss.baseFpCost = 4;
    sToss.hpDamageFn = pattyPower;
    sToss.dizzyChance = 0;
    sToss.dizzyTime = 0;
    memset(sToss.hpDamageWork, 0, sizeof(sToss.hpDamageWork));
    sToss.hpDamageWork[0] = 1, sToss.hpDamageWork[1] = 1;
    sToss.hpDamageWork[2] = 1, sToss.hpDamageWork[3] = 1;
    sToss.hpDamageWork[4] = 2, sToss.hpDamageWork[5] = 2;
    sToss.targetPropertyFlags = TARGET_PROP_START_OPPOSING_SIDE;
    sToss.special = SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_UNGUARDABLE;
    sToss.counterResistFlags = COUNTER_RESIST_ALL;
    sToss.attackEvtScript = patty_layer_toss;
    sBun = sToss; /* the last ring, the bun: Defense -1 for a turn too */
    sBun.defChangeChance = 100;
    sBun.defChangeTime = 1;
    sBun.defChangeStrength = -1;
    /* Tall Order: 6 FP, from Ultra, every foe (ground, air and ceiling), 2 + a layer built; no contact */
    sOrder = sSpin;
    sOrder.name = "sl_pa_order";
    sOrder.description = "sl_pa_order_h";
    sOrder.acHelpMsg = "sl_pa_order_ac";
    sOrder.icon = partyWeapon_YoshiCallGuard.icon;
    sOrder.baseFpCost = 6;
    sOrder.hpDamageFn = pattyOrderPower;
    sOrder.dizzyChance = 0;
    sOrder.dizzyTime = 0;
    memset(sOrder.hpDamageWork, 0, sizeof(sOrder.hpDamageWork));
    sOrder.targetPropertyFlags = TARGET_PROP_START_OPPOSING_SIDE;
    sOrder.special = SPECIAL_BADGE_BUFFABLE | SPECIAL_STATUS_BUFFABLE | SPECIAL_CHARGE_BUFFABLE | SPECIAL_FLIPS_SHELLED |
                     SPECIAL_UNGUARDABLE;
    sOrder.counterResistFlags = COUNTER_RESIST_ALL;
    sOrder.attackEvtScript = patty_tall_order;
    /* his field first strike: one hop, 1 (Super and Ultra 2) */
    sFirst = partyWeapon_YoshiNormalAttack;
    sFirst.name = "sl_pa_hop";
    sFirst.hpDamageFn = weaponGetPowerDefault;
    memset(sFirst.hpDamageWork, 0, sizeof(sFirst.hpDamageWork));
    sFirst.hpDamageWork[0] = r >= 1 ? 2 : 1;
    sFirst.special &= ~SPECIAL_DIMINISHING_BY_HIT;
    sFirst.attackEvtScript = patty_first_attack;
}

static BattleUnitKind* pattyUnit(void) {
    const BattleDataEntry* d;
    int n = 0;
    makeWeapons();
    sParts[0] = unitdata_Party_Yoshi.parts[0];
    sParts[0].partName = "sl_name_patty";
    sParts[0].modelName = MODEL;
    sParts[0].poseTable = kBattlePoses;
    /* his size, not Yoshi's: the stack stands about 17.4 model units (the recipe's rest), 32 in battle as the
       friends are drawn (Hayzee's 16.4 -> 30): the cursor, the hit and the shadow where he is */
    sParts[0].hitBaseOffset.y = 16.0f;
    sParts[0].hitCursorBaseOffset.y = 28.0f;
    sParts[0].hitHeight = 30;
    sParts[0].shadowSize = 22;
    for (d = unitdata_Party_Yoshi.dataTable; d != NULL && d->tag != 0 && n < 15; d++) {
        sData[n] = *d;
        if (d->tag == 1) {
            sData[n].data = (void*)makeMenu;
        } else if (d->tag == 5) {
            sData[n].data = patty_appeal;
        } else if (d->tag == 6) {
            sData[n].data = portSlFriendAudienceAttack; /* (his appeal there never hit the member: a softlock) */
        } else if (d->tag == 64) {
            sData[n].data = patty_win;
        }
        n++;
    }
    sData[n].tag = 0;
    sData[n].data = NULL;
    sKind = unitdata_Party_Yoshi;
    sKind.name = "sl_name_patty";
    sKind.maxHp = 10;
    sKind.height = 32;
    sKind.width = 24;
    sKind.hitOffset[1] = 26;
    sKind.centerOffset.y = 15.0f;
    sKind.numParts = 1; /* (Yoshi's six Mini-Egg parts are his) */
    sKind.parts = sParts;
    sKind.initEventCode = patty_init;
    sKind.dataTable = sData;
    return &sKind;
}
