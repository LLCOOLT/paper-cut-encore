// Steps the scripts of Paper Cut's own moves (gc_scripts.cpp): each call that such a script makes of the GameCube game's functions is made here
// with this game's own, which are the same under other names. A call that waits there waits here too.
namespace gcevt {

const int NONE = -250000000;  // an argument that isn't given

// The calls, in the order of features/gc_scripts/natives.inc.
enum Call {
    btlevtcmd_ACSuccessEffect = 1,
    btlevtcmd_AcGetDifficulty,
    btlevtcmd_AcGetOutputParam,
    btlevtcmd_AcSetDifficulty,
    btlevtcmd_AcSetFlag,
    btlevtcmd_AcSetGaugeParam,
    btlevtcmd_AcSetOutputParam,
    btlevtcmd_AcSetParamAll,
    btlevtcmd_AddRotate,
    btlevtcmd_AnimeChangePose,
    btlevtcmd_AnimeChangePoseType,
    btlevtcmd_AttackDeclare,
    btlevtcmd_AttackDeclareAll,
    btlevtcmd_AudienceDeclareACResult,
    btlevtcmd_CalculateFaceDirection,
    btlevtcmd_ChangeFaceDirection,
    btlevtcmd_CheckDamage,
    btlevtcmd_CheckStatus,
    btlevtcmd_CommandCheckDamage,
    btlevtcmd_CommandGetWeaponActionLv,
    btlevtcmd_CommandGetWeaponAddress,
    btlevtcmd_CommandPayWeaponCost,
    btlevtcmd_CommandPreCheckDamage,
    btlevtcmd_DamageDirect,
    btlevtcmd_DivePosition,
    btlevtcmd_FaceDirectionAdd,
    btlevtcmd_FaceDirectionSub,
    btlevtcmd_GetBodyId,
    btlevtcmd_GetEnemyBelong,
    btlevtcmd_GetExp,
    btlevtcmd_GetFirstAttackTarget,
    btlevtcmd_GetHeight,
    btlevtcmd_GetHitPos,
    btlevtcmd_GetHomePos,
    btlevtcmd_GetMoveFrame,
    btlevtcmd_GetPos,
    btlevtcmd_GetResultAC,
    btlevtcmd_GetResultPrizeLv,
    btlevtcmd_GetSelectEnemy,
    btlevtcmd_GetSelectNextEnemy,
    btlevtcmd_GetStageSize,
    btlevtcmd_GetTakeoffPosition,
    btlevtcmd_GetUnitWork,
    btlevtcmd_GetWidth,
    btlevtcmd_InviteApInfoReport,
    btlevtcmd_JumpPosition,
    btlevtcmd_JumpSetting,
    btlevtcmd_KillUnit,
    btlevtcmd_MarioJumpPosition,
    btlevtcmd_MovePosition,
    btlevtcmd_PreCheckDamage,
    btlevtcmd_RecoverFp,
    btlevtcmd_RecoverHp,
    btlevtcmd_ResetFaceDirection,
    btlevtcmd_ResultAC,
    btlevtcmd_RunDataEventChild,
    btlevtcmd_SamplingEnemy,
    btlevtcmd_SetFallAccel,
    btlevtcmd_SetMoveSoundDataWork,
    btlevtcmd_SetMoveSpeed,
    btlevtcmd_SetPos,
    btlevtcmd_SetRotate,
    btlevtcmd_SetScale,
    btlevtcmd_SetUnitWork,
    btlevtcmd_SetupAC,
    btlevtcmd_StageDispellFog,
    btlevtcmd_StartAC,
    btlevtcmd_StartAvoid,
    btlevtcmd_StartWaitEvent,
    btlevtcmd_StopAC,
    btlevtcmd_StoreExp,
    btlevtcmd_WaitGuardMove,
    btlevtcmd_WeaponAftereffect,
    btlevtcmd_snd_se,
    evt_audience_ap_recovery,
    evt_btl_camera_off_posoffset_manual,
    evt_btl_camera_set_homing_unit,
    evt_btl_camera_set_homing_unitparts,
    evt_btl_camera_set_mode,
    evt_btl_camera_set_moveSpeedLv,
    evt_btl_camera_set_posoffset,
    evt_btl_camera_set_zoom,
    evt_btl_camera_shake_h,
    evt_cam_shake,
    evt_eff,
    evt_eff64,
    evt_mario_key_onoff,
    evt_msg_print,
    gcSuitoruBadgeEffect,
    gcTattleCard,
    gcTattleCardOpen,
    pixlBtlAcPress,
    btlevtcmd_ACRGetResult,
    btlevtcmd_AudienceDeclareAcrobatResult,
    btlevtcmd_CheckActStatus,
    btlevtcmd_GetCoin,
    btlevtcmd_GetFaceDirection,
    btlevtcmd_GetPartyTechLv,
    btlevtcmd_GetResultCountAC,
    btlevtcmd_GetRotate,
    btlevtcmd_GetUnitId,
    btlevtcmd_OffAttribute,
    btlevtcmd_OnAttribute,
    btlevtcmd_SetAlpha,
    btlevtcmd_SetDispOffset,
    btlevtcmd_SetRotateOffset,
    btlevtcmd_StoreCoin,
    btlevtcmd_ac_timing_flag_onoff,
    btlevtcmd_ac_timing_get_success_frame,
    evt_audience_acrobat_notry,
    evt_snd_sfxoff,
    evt_snd_sfxon,
    mario_get_renzoku_count_max,
    btlevtcmd_AudienceAppeal,
    btlevtcmd_MarioJumpParam,
    btlevtcmd_StopWaitEvent,
    btlevtcmd_TransStageFloorPosition,
    evt_batstage_light_set_player_off,
    evt_batstage_light_set_player_on,
    evt_btl_camera_add_zoom,
    evt_btl_camera_set_moveto,
    evt_snd_sfxon_3d
}

/** The action command's number in this game. */
int GetCommand(int type) {
    switch (type) {
        case 1: return btl::ac::ACTYPE_TIMING_A;
        case 3: return btl::ac::ACTYPE_STICK_KEEP_LEFT;
        case 5: return btl::ac::ACTYPE_REPEATEDLY;
        case 6: return btl::ac::ACTYPE_REPEATEDLY_LV;
        case 7: return btl::ac::ACTYPE_SHOT;
        case 8: return btl::ac::ACTYPE_SHOT_TARGET;
        case 9: return btl::ac::ACTYPE_REPEATEDLY;  // (the stick turned round and round: no command of this game has it)
        case 10: return btl::ac::ACTYPE_BUTTON_DOWN;
        case 11: return btl::ac::ACTYPE_TIMING_WIDE;
        case 12: return btl::ac::ACTYPE_PENDULUM_CRANE_TIMING;
        case 14: return btl::ac::ACTYPE_AIR_GAUGE;
        case 15: return btl::ac::ACTYPE_POWER_GAUGE;
        case 17: return btl::ac::ACTYPE_POWER_GAUGE_LV2;
        case 18: return btl::ac::ACTYPE_SIGNAL_TIMING;
        case 19: return btl::ac::ACTYPE_GAUGE_TIMING;
        case 20: return btl::ac::ACTYPE_GAUGE_TIMING2;
        case 16: return btl::ac::ACTYPE_POWER_GAUGE;  // (one gauge with several levels: the same gauge, and SetUpCommand)
        case 21: return btl::ac::ACTYPE_MONOSIRI_TARGET;
    }
    return type;
}

/** The kinds of poses from "normal" on have five more before them in this game. */
int GetPoseType(int type) {
    return type >= 28 ? type + 5 : type;
}
/** Why a hit goes past: this game has two more reasons before these. */
int GetAvoidCode(int code) {
    return code >= 38 ? code + 2 : code;
}
/** This game has one more way for the camera, the sixth. */
int GetCameraMode(int mode) {
    return mode >= 6 ? mode + 1 : mode;
}

int s_P0 = NONE, s_P1 = NONE, s_P2 = NONE, s_P3 = NONE, s_P4 = NONE, s_P5 = NONE, s_P6 = NONE, s_P7 = NONE;
int s_Flags = 0;
string s_Weapon = "";
int s_Middle = 0, s_High = 0;  // of command 16, how full the gauge has to be for its second and its third level
int s_Type = 0;  // the command set up last, by the GameCube game's number

/** The frames in which a signal's answer counts, by the difficulty. */
int GetSignalWindow(int difficulty, bool isWide) {
    if (isWide) {
        return difficulty <= 3 ? 30 : 45 - 5 * difficulty;
    }
    switch (difficulty) {
        case 0: return 20;
        case 1: return 16;
        case 2: return 12;
        case 3: return 10;
        case 4: return 6;
        case 5: return 4;
    }
    return 2;
}

/** Sets the command up with what the script gave. What this game's commands ask beyond that is as for the game's own moves. */
void SetUpCommand(int unit, int type, int property, int frame) {
    s_Type = type;
    int command = GetCommand(type);
    btl::ac::SetupUI(command);
    btl::ac::AutoUnsetUI(command);
    btl::ac::WaitReadyUI(command);
    int p5 = s_P5, p6 = s_P6, p7 = s_P7, p8 = NONE, p9 = NONE;
    if (type == 3) {
        p5 = 16 - 2 * btl::ac::GetDifficulty();
    } else if (type == 8) {
        int a, b, range;
        btl::weapon::GetACParam3("PARTY_WEAPON_PWD_NORMAL", btl::ac::GetDifficulty(), 0, a, b, range);
        btl::weapon::GetACParam("PARTY_WEAPON_PWD_NORMAL", 0, 3, p5);
        s_P4 = range;
    } else if (type == 9) {
        s_P0 = btl::ac::ACBUTTONTYPE_A;
        s_P2 = 70;
        s_P3 = s_P4 = 0;
        p5 = 36 - 3 * btl::ac::GetDifficulty();
        p6 = 27;
        p7 = 0;
    } else if (type == 14) {
        // The GameCube game's gauge: how fast it falls by the difficulty, in hundredths a frame, and how fast it rises while A is held.
        const array<int> FALL = {30, 33, 36, 40, 44, 47, 50};
        p7 = FALL[btl::ac::GetDifficulty()];
        p8 = p9 = 100;
    } else if (type == 15) {
        int a, b;
        btl::weapon::GetACParam3("PARTY_WEAPON_PBM_NORMAL", btl::ac::GetDifficulty(), 0, a, b, p5);
    } else if (type == 16) {
        s_Middle = s_P3;
        s_High = s_P4;
        s_P4 = s_P2;  // the least that counts
        s_P0 = btl::ac::ACPOWERGAUGE_INPUTTYPE_LR_TRIGGER;
        s_P1 = 100;  // frames till it is full
        s_P2 = 0;
        s_P3 = 2;  // ever faster, as the GameCube game's
        p5 = 100;
    } else if (type == 17) {
        // The GameCube game's gauge: how much of its rise counts while A is held, and is lost in a pause, in percent.
        const array<int> RISE = {300, 200, 150, 100, 80, 60, 40}, LOSS = {100, 100, 100, 100, 110, 120, 130};
        p5 = RISE[btl::ac::GetDifficulty()];
        p6 = LOSS[btl::ac::GetDifficulty()];
    } else if (type == 18) {
        p8 = p7;
        p7 = GetSignalWindow(btl::ac::GetDifficulty(), s_P1 == 1);
        // (this game's row of keys has three places: more signals come one by one on its single key, still all A)
        if (s_P0 > 3 && s_P4 == 0) {
            s_P4 = 3;
            s_Flags |= btl::ac::ACFLAG_SIGNALTIMING_BUTTON_DISP_OKTIMINGAFTER;
        }
        p9 = s_P4 == 0 ? 0 : 200000;
    } else if (type == 19) {
        btl::weapon::GetACParam2("PARTY_WEAPON_PNK_NORMAL_ATTACK", 0, 2, p5, p6);
        p7 = 0;  // no rest at the top of the wave
    } else if (type == 20) {
        // Mini-Egg's own values: how long after a light a press counts, in tenths of a hundredth of its gauge, and how far ahead
        // the gauge is drawn. The script has its own length, so the same time is another part of it.
        int frames, window;
        btl::weapon::GetACParam2("PARTY_WEAPON_PYS_LV2_MINIMINI", btl::ac::GetDifficulty(), 0, frames, window);
        btl::weapon::GetACParam("PARTY_WEAPON_PYS_LV2_MINIMINI", 0, 2, s_P3);
        s_P4 = s_P1 > 0 ? window * frames / s_P1 : window;
    } else if (type == 21) {
        btl::weapon::GetACParam2("PARTY_WEAPON_PKR_MONOSIRI", btl::ac::GetDifficulty(), 0, s_P2, s_P3);
    }
    if (s_P0 != NONE) {
        btl::ac::SetParamAll(s_P0, s_P1, s_P2, s_P3, s_P4, p5, p6, p7, p8, p9);
    } else if (type == 1) {
        btl::ac::SetParamAll(20, 20, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE);
    }
    btl::ac::SetFlag(s_Flags);
    btl::ac::Setup(unit, command, property, float(frame), s_Weapon);
    s_P0 = NONE;
    s_Flags = 0;
    // The command shows itself first.
    wait_frame(22.0);
}

/**
 * A press of A as the move hits: it waits there, the button lights, and for as long as it does a press counts. (The game's own timed
 * presses are jumps, where the landing tells when.)
 */
void WaitForPress() {
    int unit, part;
    float x, y, z;
    btl::command::GetSelectEnemy(unit, part);
    if (unit >= 0) {
        btl::unit::GetHitPosition(unit, part, x, y, z);
        btl::ac::TargetPosition(x, y, z + 5.0);  // where the button shows
    }
    wait_frame(26.0);
    btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
    wait_frame(4.0);
    btl::ac::TimingFlagOff(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
    btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_PUSH_TRG);
    wait_frame(float(btl::ac::TimingGetSuccessFrame()));
    btl::ac::TimingFlagOff(btl::ac::AC_TIMING_FLAG_PUSH_TRG);
}

void Effect(const string& name, float x, float y, float z) {
    btl::disp::ConvertToDispPosition(x, y, z);
    btl::effect::Entry("", name, x, y, z);
}

void Make(int e, int call) {
    float x, y, z, f;
    int a, b;
    switch (call) {
        case btlevtcmd_ACSuccessEffect:
            btl::ac::SuccessEffect(gc::I(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_AcGetDifficulty:
            gc::SetI(e, 0, btl::ac::GetDifficulty());
            break;
        case btlevtcmd_AcGetOutputParam:
            if (s_Type == 16 && gc::I(e, 0) == 0) {
                int fill = gc::GetGauge();
                gc::SetI(e, 1, btl::ac::GetResult() != btl::ac::ACSTATUS_SUCCESS ? 0 : fill < s_Middle ? 1 : fill < s_High ? 2 : 3);
            } else {
                gc::SetI(e, 1, btl::ac::GetOutputParam(gc::I(e, 0)));
            }
            break;
        case btlevtcmd_AcSetDifficulty:
            btl::ac::SetDifficulty(gc::U(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_AcSetFlag:
            s_Flags = gc::I(e, 0);
            break;
        case btlevtcmd_AcSetGaugeParam:
            btl::ac::SetGaugeParam(gc::I(e, 0), gc::I(e, 1), gc::I(e, 2), gc::I(e, 3));
            break;
        case btlevtcmd_AcSetOutputParam:
            btl::ac::SetOutputParam(gc::I(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_AcSetParamAll:
            s_P0 = gc::I(e, 0);
            s_P1 = gc::I(e, 1);
            s_P2 = gc::I(e, 2);
            s_P3 = gc::I(e, 3);
            s_P4 = gc::I(e, 4);
            s_P5 = gc::I(e, 5);
            s_P6 = gc::I(e, 6);
            s_P7 = gc::I(e, 7);
            break;
        case btlevtcmd_AddRotate:
            btl::unit::AddRotate(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_AnimeChangePose:
            // (else the poses are of a partner of the GameCube's who isn't seen)
            if (gc::IsTeam()) {
                btl::unit::AnimeChangePose(gc::U(e, 0), gc::I(e, 1), gc::S(e, 2));
            } else if (gc::GetNamedPose(e, 2) != 0) {
                btl::unit::AnimeChangePoseType(gc::U(e, 0), gc::I(e, 1), gc::GetNamedPose(e, 2));
            }
            break;
        case btlevtcmd_AnimeChangePoseType:
            gc::EndNamedPose();
            btl::unit::AnimeChangePoseType(gc::U(e, 0), gc::I(e, 1), GetPoseType(gc::I(e, 2)));
            break;
        case btlevtcmd_AttackDeclare:
            a = gc::U(e, 1);
            b = gc::I(e, 2);
            btl::unit::AttackDeclare(gc::U(e, 0), a, b);
            gc::SetI(e, 1, a);
            gc::SetI(e, 2, b);
            break;
        case btlevtcmd_AttackDeclareAll:
            btl::unit::AttackDeclareAll(gc::U(e, 0));
            break;
        case btlevtcmd_AudienceDeclareACResult:
            btl::audience::DeclareACResult(gc::W(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_CalculateFaceDirection:
            gc::SetF(e, 5, btl::unit::CalculateFaceDirection(gc::U(e, 0), gc::I(e, 1), gc::U(e, 2), gc::I(e, 3), gc::I(e, 4)));
            break;
        case btlevtcmd_ChangeFaceDirection:
            btl::unit::ChangeFaceDirection(gc::U(e, 0), gc::F(e, 1));
            break;
        case btlevtcmd_CheckDamage:
            // (a foe that an earlier hit has beaten may be gone: nothing to hit, and nobody who dodges)
            gc::SetI(e, 5, gc::IsThere(gc::U(e, 1)) ? btl::weapon::CheckDamage(gc::U(e, 0), gc::U(e, 1), gc::I(e, 2), gc::W(e, 3), gc::I(e, 4)) : 4);
            break;
        case btlevtcmd_CheckStatus:
            gc::SetI(e, 2, btl::unit::CheckStatus(gc::U(e, 0), gc::I(e, 1)) ? 1 : 0);
            break;
        case btlevtcmd_CommandCheckDamage:
            gc::SetI(e, 4, gc::IsThere(gc::U(e, 1)) ? btl::command::CheckDamage(gc::U(e, 0), gc::U(e, 1), gc::I(e, 2), gc::I(e, 3)) : 4);
            break;
        case btlevtcmd_CommandGetWeaponActionLv:
            gc::SetI(e, 0, btl::command::GetWeaponActionLv());
            break;
        case btlevtcmd_CommandGetWeaponAddress:
            s_Weapon = btl::command::GetWeaponAddress(gc::U(e, 0));
            gc::SetChosenWeapon(e, 1);
            break;
        case btlevtcmd_CommandPayWeaponCost:
            btl::command::PayWeaponCost(gc::U(e, 0));
            break;
        case btlevtcmd_CommandPreCheckDamage:
            gc::SetI(e, 4, gc::IsThere(gc::U(e, 1)) ? btl::command::PreCheckDamage(gc::U(e, 0), gc::U(e, 1), gc::I(e, 2), gc::I(e, 3)) : 4);
            break;
        case btlevtcmd_DamageDirect:
            btl::unit::DamageDirect(gc::U(e, 0), gc::I(e, 1), gc::I(e, 2), gc::I(e, 3), gc::I(e, 4), gc::I(e, 5) != 0);
            break;
        case btlevtcmd_DivePosition:
            btl::unit::DivePosition(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4), gc::I(e, 5), gc::I(e, 6), gc::I(e, 7), gc::I(e, 8));
            break;
        case btlevtcmd_FaceDirectionAdd:
            f = gc::F(e, 1);
            btl::unit::FaceDirectionAdd(gc::U(e, 0), f, gc::F(e, 2));
            gc::SetI(e, 1, int(f));
            break;
        case btlevtcmd_FaceDirectionSub:
            f = gc::F(e, 1);
            btl::unit::FaceDirectionSub(gc::U(e, 0), f, gc::F(e, 2));
            gc::SetI(e, 1, int(f));
            break;
        case btlevtcmd_GetBodyId:
            gc::SetI(e, 1, btl::unit::GetBodyId(gc::U(e, 0)));
            break;
        case btlevtcmd_GetEnemyBelong:
            gc::SetI(e, 1, btl::unit::GetEnemyBelong(gc::U(e, 0)));
            break;
        case btlevtcmd_GetExp:
            gc::SetI(e, 1, btl::unit::GetExp(gc::U(e, 0)));
            break;
        case btlevtcmd_GetFirstAttackTarget:
            btl::GetFirstAttackTarget(a, b);
            gc::SetI(e, 0, a);
            gc::SetI(e, 1, b);
            break;
        case btlevtcmd_GetSelectEnemy:
            btl::command::GetSelectEnemy(a, b);
            gc::SetI(e, 0, a);
            gc::SetI(e, 1, b);
            break;
        case btlevtcmd_GetHeight:
            gc::SetI(e, 1, int(btl::unit::GetHeight(gc::U(e, 0))));
            break;
        case btlevtcmd_GetHitPos:
            btl::unit::GetHitPosition(gc::U(e, 0), gc::I(e, 1), x, y, z);
            gc::SetI(e, 2, int(x));
            gc::SetI(e, 3, int(y));
            gc::SetI(e, 4, int(z));
            break;
        case btlevtcmd_GetHomePos:
            btl::unit::GetHomePosition(gc::U(e, 0), x, y, z);
            gc::SetI(e, 1, int(x));
            gc::SetI(e, 2, int(y));
            gc::SetI(e, 3, int(z));
            break;
        case btlevtcmd_GetMoveFrame:
            gc::SetI(e, 5, int(btl::unit::GetMoveFrame(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4))));
            break;
        case btlevtcmd_GetPos:
            btl::unit::GetPosition(gc::U(e, 0), x, y, z);
            gc::SetI(e, 1, int(x));
            gc::SetI(e, 2, int(y));
            gc::SetI(e, 3, int(z));
            break;
        case btlevtcmd_GetResultAC:
            // (1 still going, 2 done, 0 not. This game's own GetResultAC has 2 for a press that came too late, or not at all.)
            gc::SetI(e, 0, btl::ac::GetResult());
            break;
        case btlevtcmd_GetResultPrizeLv:
            gc::SetI(e, 2, btl::ac::GetResultPrizeLv(gc::U(e, 0), gc::I(e, 1)));
            break;
        case btlevtcmd_GetSelectNextEnemy:
            a = gc::I(e, 0);
            b = gc::I(e, 1);
            btl::command::GetSelectNextEnemy(a, b);
            gc::SetI(e, 0, a);
            gc::SetI(e, 1, b);
            break;
        case btlevtcmd_GetStageSize:
            gc::SetI(e, 0, int(btl::stage::GetWidth()));
            gc::SetI(e, 1, int(btl::stage::GetHeight()));
            break;
        case btlevtcmd_GetTakeoffPosition:
            btl::unit::GetTakeoffPosition(gc::U(e, 0), gc::U(e, 1), gc::I(e, 2), x, y, z);
            gc::SetI(e, 3, int(x));
            gc::SetI(e, 4, int(y));
            gc::SetI(e, 5, int(z));
            break;
        case btlevtcmd_GetUnitWork:
            gc::SetI(e, 2, btl::unit::GetUnitWorkInt(gc::U(e, 0), gc::I(e, 1)));
            break;
        case btlevtcmd_GetWidth:
            gc::SetI(e, 1, int(btl::unit::GetWidth(gc::U(e, 0))));
            break;
        case btlevtcmd_InviteApInfoReport:
            btl::InviteApInfoReport();
            break;
        case btlevtcmd_JumpPosition:
            btl::unit::JumpPosition(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4), gc::I(e, 5));
            break;
        case btlevtcmd_JumpSetting:
            btl::unit::JumpSetting(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_KillUnit:
            btl::KillUnit(gc::U(e, 0), btl::UNITKILL_MONSTER_DEFAULT);
            break;
        case btlevtcmd_MarioJumpPosition:
            btl::unit::mario::JumpPosition(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4), gc::I(e, 5), gc::I(e, 6));
            break;
        case btlevtcmd_MovePosition:
            btl::unit::MovePosition(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4), gc::I(e, 5), gc::I(e, 6));
            break;
        case btlevtcmd_PreCheckDamage:
            gc::SetI(e, 5, gc::IsThere(gc::U(e, 1)) ? btl::weapon::PreCheckDamage(gc::U(e, 0), gc::U(e, 1), gc::I(e, 2), gc::W(e, 3), gc::I(e, 4)) : 4);
            break;
        case btlevtcmd_RecoverFp:
            btl::unit::RecoverFP(gc::U(e, 0), gc::I(e, 2));
            break;
        case btlevtcmd_RecoverHp:
            btl::unit::RecoverHP(gc::U(e, 0), gc::I(e, 2));
            break;
        case btlevtcmd_ResetFaceDirection:
            btl::unit::ResetFaceDirection(gc::U(e, 0));
            break;
        case btlevtcmd_ResultAC:
            btl::ac::Result();
            break;
        case btlevtcmd_RunDataEventChild:
            btl::unit::RunDataEventChild(gc::U(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_SamplingEnemy:
            btl::weapon::SamplingEnemy(gc::U(e, 0), gc::I(e, 1), gc::W(e, 2));
            break;
        case btlevtcmd_SetFallAccel:
            btl::unit::SetFallAccel(gc::U(e, 0), gc::F(e, 1));
            break;
        case btlevtcmd_SetMoveSpeed:
            btl::unit::SetMoveSpeed(gc::U(e, 0), gc::F(e, 1));
            break;
        case btlevtcmd_SetPos:
            btl::unit::SetPosition(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_SetRotate:
            btl::unit::SetRotate(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_SetScale:
            btl::unit::SetScale(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_SetUnitWork:
            btl::unit::SetUnitWork(gc::U(e, 0), gc::I(e, 1), gc::I(e, 2));
            break;
        case btlevtcmd_SetupAC:
            SetUpCommand(gc::U(e, 0), gc::I(e, 1), gc::I(e, 2), gc::I(e, 3));
            break;
        case btlevtcmd_StageDispellFog:
            btl::stage::DispellFog();
            break;
        case btlevtcmd_StartAC:
            if (s_Type == 1) {
                // The button shows at the one the leap goes to, and tells that the press comes.
                btl::command::GetSelectEnemy(a, b);
                if (a >= 0) {
                    btl::unit::GetHitPosition(a, b, x, y, z);
                    btl::ac::TargetPosition(x, y, z + 5.0);
                }
                btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
            }
            btl::ac::Start(gc::I(e, 0) != 0);
            break;
        case btlevtcmd_StartAvoid:
            btl::unit::StartAvoid(gc::U(e, 0), GetAvoidCode(gc::I(e, 1)));
            break;
        case btlevtcmd_StartWaitEvent:
            // This game's own moves end with these.
            btl::unit::AttackEndAll(gc::U(e, 0));
            btl::unit::StartWaitEvent(gc::U(e, 0));
            break;
        case btlevtcmd_StopAC:
            btl::ac::Stop();
            break;
        case btlevtcmd_StoreExp:
            btl::StoreExp(gc::I(e, 0));
            break;
        case btlevtcmd_WaitGuardMove:
            btl::WaitGuardMove();
            break;
        case btlevtcmd_WeaponAftereffect:
            btl::weapon::Aftereffect(gc::W(e, 0));
            break;
        case evt_audience_ap_recovery:
            btl::audience::RecoveryAP();
            break;
        case evt_btl_camera_off_posoffset_manual:
            btl::camera::OffPosOffsetManual(gc::I(e, 0));
            break;
        case evt_btl_camera_set_homing_unit:
            btl::camera::SetHomingUnit(gc::U(e, 1), gc::U(e, 2), gc::I(e, 0));
            break;
        case evt_btl_camera_set_homing_unitparts:
            btl::camera::SetHomingUnitParts(gc::U(e, 1), gc::I(e, 2), gc::U(e, 3), gc::I(e, 4), gc::I(e, 0));
            break;
        case evt_btl_camera_set_mode:
            btl::camera::SetMode(GetCameraMode(gc::I(e, 1)), gc::I(e, 0));
            break;
        case evt_btl_camera_set_moveSpeedLv:
            btl::camera::SetMoveSpeedLv(gc::I(e, 1), gc::I(e, 0));
            break;
        case evt_btl_camera_set_posoffset:
            btl::camera::SetPosOffset(gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::I(e, 0));
            break;
        case evt_btl_camera_set_zoom:
            btl::camera::SetZoom(gc::I(e, 1), gc::I(e, 0));
            break;
        case evt_btl_camera_shake_h:
            btl::camera::ShakeH(gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::I(e, 4), gc::I(e, 0));
            break;
        case evt_eff:
            if (gc::S(e, 1) == "recovery") {
                Effect("Eff_CMN_BTL_Recovery", gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            } else if (gc::S(e, 1) == "kemuri_test") {
                Effect("Eff_CMN_GEN_Smoke_Emy", gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            } else if (gc::S(e, 1) == "ripple") {
                Effect("Eff_chVVA_GEN_Ripple", gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            } else if (gc::S(e, 1) == "toge_flush" || gc::S(e, 1) == "stardust" || gc::S(e, 1) == "small_star") {
                Effect("Eff_enKAG_BTL_Kirakira", gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            } else if (gc::S(e, 1) == "sandars") {
                Effect("Eff_CMN_BTL_Hit_Thunder", gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            }
            break;
        case evt_eff64:
            Effect(gc::S(e, 1) == "kemuri2_n64" ? "Eff_enBOMHY_BTL_Smoke" : gc::S(e, 1) == "onpu_n64" ? "Eff_chYOSB_BTL_Note" : "Eff_chBOMB_BTL_Bakuhatu_Hit",
                   gc::F(e, 3), gc::F(e, 4), gc::F(e, 5));
            break;
        case evt_msg_print:
            msg::pm2::PrintBattle(gc::I(e, 0) == 2 ? gc::U(e, 3) : btl::unit::BTLID_PARTY, gc::S(e, 1));
            break;
        case gcSuitoruBadgeEffect:
            gc::DrainBadges(e);
            break;
        case gcTattleCard:
            btl::unit::party::_dictionary(gc::I(e, 0), gc::I(e, 1));
            break;
        case gcTattleCardOpen:
            btl::ac::SetupUI(btl::ac::ACTYPE_MONOSIRI_VIEW);
            btl::ac::AutoUnsetUI(btl::ac::ACTYPE_MONOSIRI_VIEW);
            btl::ac::WaitReadyUI(btl::ac::ACTYPE_MONOSIRI_VIEW);
            break;
        case pixlBtlAcPress:
            WaitForPress();
            break;
        case btlevtcmd_ACRGetResult:
            a = 0;
            gc::SetI(e, 0, btl::acrobat::GetResult(a));
            break;
        case btlevtcmd_AudienceDeclareAcrobatResult:
            btl::audience::DeclareAcrobatSuccess(gc::W(e, 0));
            break;
        case btlevtcmd_CheckActStatus:
            gc::SetI(e, 1, btl::unit::CheckActStatus(gc::U(e, 0)) ? 1 : 0);
            break;
        case btlevtcmd_GetCoin:
            gc::SetI(e, 1, btl::unit::GetCoin(gc::U(e, 0)));
            break;
        case btlevtcmd_GetFaceDirection:
            gc::SetI(e, 1, int(btl::unit::GetFaceDirection(gc::U(e, 0))));
            break;
        case btlevtcmd_GetPartyTechLv:
            gc::SetI(e, 1, gc::GetRank(e));
            break;
        case btlevtcmd_GetResultCountAC:
            gc::SetI(e, 0, btl::ac::GetResultCountAC());
            break;
        case btlevtcmd_GetRotate:
            btl::unit::GetRotate(gc::U(e, 0), x, y, z);
            gc::SetI(e, 1, int(x));
            gc::SetI(e, 2, int(y));
            gc::SetI(e, 3, int(z));
            break;
        case btlevtcmd_GetUnitId:
            gc::SetI(e, 1, btl::unit::GetUnitId(gc::U(e, 0)));
            break;
        case btlevtcmd_OffAttribute:
            btl::unit::OffAttribute(gc::U(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_OnAttribute:
            btl::unit::OnAttribute(gc::U(e, 0), gc::I(e, 1));
            break;
        case btlevtcmd_SetAlpha:
            btl::unit::SetAlpha(gc::U(e, 0), btl::unit::GetBodyId(gc::U(e, 0)), gc::I(e, 2));
            break;
        case btlevtcmd_SetDispOffset:
            btl::unit::SetDispOffset(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_SetRotateOffset:
            btl::unit::SetRotateOffset(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3));
            break;
        case btlevtcmd_StoreCoin:
            btl::StoreCoin(gc::I(e, 0));
            break;
        case btlevtcmd_ac_timing_flag_onoff:
            if (gc::I(e, 0) != 0) {
                btl::ac::TimingFlagOff(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
                btl::ac::TimingFlagOn(gc::I(e, 1));
            } else {
                btl::ac::TimingFlagOff(gc::I(e, 1));
            }
            break;
        case btlevtcmd_ac_timing_get_success_frame:
            gc::SetI(e, 0, btl::ac::TimingGetSuccessFrame());
            break;
        case evt_audience_acrobat_notry:
            btl::audience::AcrobatNoTry();
            break;
        case btlevtcmd_snd_se:
            gc::Sound(e, 1);
            break;
        case evt_snd_sfxon:
            gc::Sound(e, 0);
            break;
        case mario_get_renzoku_count_max:
            gc::SetI(e, 2, btl::unit::GetRenzokuJumpCountMax(gc::U(e, 0), gc::I(e, 1)));
            break;
        case btlevtcmd_AudienceAppeal:
            btl::audience::Appeal(gc::U(e, 0));
            break;
        case btlevtcmd_MarioJumpParam:
            f = 0.0;
            btl::unit::mario::JumpParam(gc::U(e, 0), gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), f);
            gc::SetI(e, 4, int(f));
            break;
        case btlevtcmd_StopWaitEvent:
            btl::unit::StopWaitEvent(gc::U(e, 0));
            break;
        case btlevtcmd_TransStageFloorPosition:
            // (this game's stage doesn't lie at a slant to its floor)
            break;
        case evt_batstage_light_set_player_on:
            btl::stage::ChangeSubRenderParams("C12", 200.0);
            break;
        case evt_batstage_light_set_player_off:
            btl::stage::ChangeSubRenderParams("default", 500.0);
            break;
        case evt_btl_camera_add_zoom:
            btl::camera::AddZoom(gc::I(e, 1), gc::I(e, 0));
            break;
        case evt_btl_camera_set_moveto:
            btl::camera::SetMoveTo(gc::F(e, 1), gc::F(e, 2), gc::F(e, 3), gc::F(e, 4), gc::F(e, 5), gc::F(e, 6), gc::F(e, 7), gc::I(e, 8), gc::I(e, 0));
            break;
        case evt_snd_sfxon_3d:
            gc::Sound(e, 0);
            break;
    }
}

void main() {
    int e = gc::Take();
    while (true) {
        int call = gc::Step(e);
        if (call < 0) {
            return;
        }
        if (call == 0) {
            next_frame();
        } else {
            Make(e, call);
        }
    }
}

}
