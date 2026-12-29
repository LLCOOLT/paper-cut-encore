// Goombella's Bonk Parade: she takes a run at the first enemy as for her Multibonk, and goes on from one head to the next as Mario does with
// a Multibounce. A press that comes too early or too late ends it.
namespace legend {

float s_JumpFrames = 0.0f;
int s_Target = 0;
int s_Part = 0;

/** The time to press: when she lands. */
void CuePress() {
    int window = btl::ac::TimingGetSuccessFrame();
    float left = s_JumpFrames + float(btl::ac::TimingGetStampFrame() - window - btl::ac::TimingGetDispFrameOffset());
    left = left < 4.0f ? 4.0f : left;
    wait_frame(left - 4.0f);
    btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
    wait_frame(4.0f);
    btl::ac::TimingFlagOff(btl::ac::AC_TIMING_FLAG_PUSH_PRETRG);
    btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_PUSH_TRG);
    wait_frame(float(window));
}

/** She turns over once in the air. */
void Tumble() {
    float left = 12.0f;
    while (left > 0.0f) {
        float step = util::GetFrameCount();
        step = step > left ? left : step;
        btl::unit::AddRotate(btl::unit::BTLID_SELF, 0.0f, 0.0f, step * -30.0f * btl::unit::GetFaceDirection(btl::unit::BTLID_SELF));
        next_frame();
        left -= step;
    }
    btl::unit::SetRotate(btl::unit::BTLID_SELF, 0.0f, 0.0f, 0.0f);
}

void PlayJump() {
    btl::unit::PlaySE(btl::unit::BTLID_SELF, "SE_BTL_KURS_JumpAttack");
    wait_frame(s_JumpFrames / 2.0f);
    btl::unit::PlaySE(btl::unit::BTLID_SELF, "SE_BTL_KURS_JumpAttack_Fall1");
}

/** The camera goes over to the next one. */
void LookOn() {
    btl::camera::SetMoveSpeedLv(2, 0);
    btl::camera::SetZoom(btl::camera::BATTLE_CAMERA_KURI_JUMP_ZOOM_2, 0);
    wait_frame(10.0f);
    btl::camera::SetHomingUnitParts(btl::unit::BTLID_SELF, 1, s_Target, s_Part, 0);
    btl::camera::SetMoveSpeedLv(btl::camera::CAMERA_SPEEDLV_NORMAL, 0);
    btl::camera::SetZoom(btl::camera::BATTLE_CAMERA_KURI_JUMP_ZOOM_1, 0);
}

/** One hop, `across` further towards her place or, with `isOn`, away from it. */
void Hop(float across, float frames, bool isOn) {
    float x, y, z, unused, ground;
    btl::unit::GetPosition(btl::unit::BTLID_SELF, x, y, z);
    btl::unit::GetHomePosition(btl::unit::BTLID_SELF, unused, ground, unused);
    if (isOn) {
        btl::unit::MoveDirectionAdd(btl::unit::BTLID_SELF, x, across);
    } else {
        btl::unit::FaceDirectionSub(btl::unit::BTLID_SELF, x, across);
    }
    btl::unit::JumpPosition(btl::unit::BTLID_SELF, x, ground, z, frames, -1);
}

void GoHome() {
    float x, y, z;
    btl::unit::AttackEndAll(btl::unit::BTLID_SELF);
    btl::audience::RecoveryAP();
    btl::InviteApInfoReport();
    btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_DEFAULT, 0);
    btl::camera::SetMoveSpeedLv(btl::camera::CAMERA_SPEEDLV_NORMAL, 0);
    btl::unit::SetMoveSpeed(btl::unit::BTLID_SELF, 6.0f);
    btl::unit::AnimeChangePoseType(btl::unit::BTLID_SELF, 1, btl::POSETYPE_WALK);
    btl::unit::GetHomePosition(btl::unit::BTLID_SELF, x, y, z);
    btl::unit::MovePosition(btl::unit::BTLID_SELF, x, y, z, 0.0f, -1, 0);
}

void Stand() {
    btl::unit::ResetFaceDirection(btl::unit::BTLID_SELF);
    btl::unit::AnimeChangePoseFromTable(btl::unit::BTLID_SELF, 1);
    DrainBadges();
    btl::unit::StartWaitEvent(btl::unit::BTLID_SELF);
}

void BonkParade() {
    float x, y, z;
    btl::unit::JumpSetting(btl::unit::BTLID_SELF, 20.0f, 0.0f, 0.7f);
    btl::command::GetSelectEnemy(s_Target, s_Part);
    if (s_Target == btl::unit::BTLID_INVALID) {
        Stand();
        return;
    }
    string weapon = btl::command::GetWeaponAddress(btl::unit::BTLID_SELF);
    btl::unit::AttackDeclareAll(btl::unit::BTLID_SELF);
    btl::WaitGuardMove();
    btl::command::PayWeaponCost(btl::unit::BTLID_SELF);
    btl::unit::RunDataEventChild(btl::unit::BTLID_SELF, btl::BATTLEDATAINDEX_ATTACK_READY_EVENT);
    btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_HOMING_2UNITPARTS_MID, 0);
    btl::camera::SetHomingUnitParts(btl::unit::BTLID_SELF, 1, s_Target, s_Part, 0);
    btl::camera::SetMoveSpeedLv(btl::camera::CAMERA_SPEEDLV_NORMAL, 0);
    btl::camera::SetZoom(btl::camera::BATTLE_CAMERA_KURI_JUMP_ZOOM_1, 0);
    btl::camera::OffPosOffsetManual(0);
    btl::ac::SetDifficulty(btl::unit::BTLID_SELF, btl::command::GetWeaponActionLv());
    btl::ac::SetParamAll(20, 20, btl::Same, btl::Same, btl::Same, btl::Same, btl::Same, btl::Same, btl::Same, btl::Same);
    btl::ac::Setup(btl::unit::BTLID_SELF, btl::ac::ACTYPE_TIMING_A, btl::ac::ACPROPERTY_CONFUSE_ACT, 0.0f, weapon);
    btl::ac::TimingFlagOn(btl::ac::AC_TIMING_FLAG_TIMING_VARIABLE);
    // The run, and she ducks.
    btl::unit::AnimeChangePoseType(btl::unit::BTLID_SELF, 1, btl::POSETYPE_RUN);
    btl::unit::SetMoveSpeed(btl::unit::BTLID_SELF, 3.0f);
    btl::unit::GetTakeoffPosition(btl::unit::BTLID_SELF, s_Target, s_Part, x, y, z);
    btl::unit::ChangeFaceDirection(btl::unit::BTLID_SELF, btl::unit::CalculateFaceDirection(btl::unit::BTLID_SELF, btl::unit::BTLID_INVALID,
        int(x), int(z), btl::FACE_TYPE_LOOK_POSITION));
    btl::ac::WaitReadyUI(btl::ac::ACTYPE_TIMING_A);
    btl::unit::MovePosition(btl::unit::BTLID_SELF, x, y, z, 0.0f, -1, 0);
    btl::unit::ChangeFaceDirection(btl::unit::BTLID_SELF, btl::unit::CalculateFaceDirection(btl::unit::BTLID_SELF, btl::unit::BTLID_INVALID,
        s_Target, s_Part, btl::FACE_TYPE_TARGET));
    btl::unit::AnimeChangePose(btl::unit::BTLID_SELF, 1, "PKR_A_2B");
    btl::unit::GetHitPosition(s_Target, s_Part, x, y, z);
    btl::ac::TargetPosition(x, y, z + 5.0f);
    btl::ac::SetAttackAC(btl::ac::ACATTACK_ZUTUKI_JUMP);
    btl::ac::Start(true);
    wait_frame(16.0f);

    int bonks = 0;
    bool isHit = true;
    while (true) {
        int answer = btl::command::PreCheckDamage(btl::unit::BTLID_SELF, s_Target, s_Part, btl::BTL_CODE_FLAG_LASTATTACK);
        btl::unit::AnimeChangePose(btl::unit::BTLID_SELF, 1, "PKR_J_1A");
        btl::unit::GetHitHomePosition(s_Target, s_Part, x, y, z);
        z += 5.0f;
        btl::ac::TargetPosition(x, y, z);
        btl::unit::SetRotateOffset(btl::unit::BTLID_SELF, 0.0f, 14.0f, 0.0f);
        s_JumpFrames = 36.0f;
        btl::unit::mario::JumpParam(btl::unit::BTLID_SELF, x, y, z, s_JumpFrames);
        run("legend::CuePress");
        run("legend::Tumble");
        run("legend::PlayJump");
        btl::unit::mario::JumpPosition(btl::unit::BTLID_SELF, x, y, z, s_JumpFrames,
            bonks == 0 ? btl::unit::mario::BATTLE_MARIO_JUMP_MODE_NORMAL : btl::unit::mario::BATTLE_MARIO_JUMP_MODE_VERTICAL, btl::BTLSEMODE_NULL);
        if (answer != btl::BTL_CODE_PROPHECY_HIT) {
            // It got away: she falls past it.
            btl::unit::StartAvoid(s_Target, answer == btl::BTL_CODE_PROPHECY_LUCKY ? btl::BTL_CODE_AVOID_LUCKY
                : answer == btl::BTL_CODE_PROPHECY_DODGE ? btl::BTL_CODE_AVOID_DODGE : btl::BTL_CODE_AVOID_MISS);
            btl::ac::Stop();
            btl::unit::SetRotateOffset(btl::unit::BTLID_SELF, 0.0f, 0.0f, 0.0f);
            btl::unit::SetRotate(btl::unit::BTLID_SELF, 0.0f, 0.0f, 0.0f);
            btl::unit::JumpContinue(btl::unit::BTLID_SELF);
            btl::unit::AnimeChangePose(btl::unit::BTLID_SELF, 1, "PKR_S_1");
            btl::unit::SetFallAccel(btl::unit::BTLID_SELF, 0.7f);
            Hop(30.0f, 20.0f, true);
            Hop(20.0f, 10.0f, true);
            wait_msec(500.0f);
            isHit = false;
            break;
        }
        wait_frame(float(btl::ac::TimingGetStampFrame()));
        btl::ac::Result();
        bool isGood = (btl::ac::GetResult() & btl::ac::ACSTATUS_SUCCESS) != 0;
        if (!isGood) {
            btl::command::CheckDamage(btl::unit::BTLID_SELF, s_Target, s_Part, btl::BTL_CODE_FLAG_LASTATTACK);
            btl::audience::DeclareACResult(weapon,
                bonks == 0 ? btl::BTL_PRIZELV_AC_FAILED : btl::ac::GetResultPrizeLv(s_Target, bonks - 1));
            break;
        }
        if (btl::weapon::PreCheckCounter(btl::unit::BTLID_SELF, s_Target, s_Part, weapon) == 0) {
            btl::ac::InputSuccessEffect(btl::ac::GetResultPrizeLv(s_Target, 0));
        }
        btl::command::CheckDamage(btl::unit::BTLID_SELF, s_Target, s_Part,
            btl::BTL_CODE_FLAG_LASTATTACK | btl::BTL_CODE_FLAG_ATTACK_AC_SUCCESS);
        int level = btl::ac::GetResultPrizeLv(s_Target, bonks);
        btl::unit::GetHitHomePosition(s_Target, s_Part, x, y, z);
        btl::ac::SuccessEffect(level, x, y, z);
        btl::unit::PlaySE(btl::unit::BTLID_SELF, "V_BTL_KURS_Jump_AC" + string(bonks < 6 ? bonks + 1 : 7));
        int last = s_Target;
        btl::command::GetSelectNextEnemy(s_Target, s_Part);
        if (s_Target == btl::unit::BTLID_INVALID || s_Target == last) {
            btl::audience::DeclareACResult(weapon, level);
            break;
        }
        bonks++;
        run("legend::LookOn");
        btl::ac::Start2();
    }
    btl::unit::SetScale(btl::unit::BTLID_SELF, 1.0f, 1.0f, 1.0f);
    if (isHit) {
        // Down again in three hops.
        btl::ac::Stop();
        btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_DEFAULT, 0);
        btl::unit::SetRotateOffset(btl::unit::BTLID_SELF, 0.0f, 0.0f, 0.0f);
        btl::unit::SetRotate(btl::unit::BTLID_SELF, 0.0f, 0.0f, 0.0f);
        btl::unit::SetFallAccel(btl::unit::BTLID_SELF, 0.7f);
        Hop(60.0f, 30.0f, false);
        btl::unit::SetFallAccel(btl::unit::BTLID_SELF, 0.6f);
        Hop(20.0f, 12.0f, false);
        Hop(8.0f, 8.0f, false);
        btl::weapon::Aftereffect(weapon);
    }
    GoHome();
    Stand();
}

}
