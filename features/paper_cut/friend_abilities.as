// What Luigi's partners do on the field and as the first strike of a battle, in the place of the partner whose body they use.
namespace friend_abilities {

/** Mario waits, as for any partner's ability. friend_abilities.cpp gives him back when this is cut short. */
void Hold() {
    SetHeld(true);
    player::EventOn(player::EVENT_PARTY_COMMAND);
    player::BeginPartyAbilityStop();
    ui::hud::WinOpenDisable();
    player::DisableMenuForParty(true);
}

bool s_IsDim = false;  // Screamy has dimmed the room

void Release() {
    if (s_IsDim) {
        s_IsDim = false;
        gfx::FilterFillAlpha(0.0f);
    }
    SetHeld(false);
    ui::hud::WinOpenEnable();
    player::DisableMenuForParty(false);
    player::EventOff(player::EVENT_PARTY_COMMAND);
    player::EndPartyAbilityStop();
}

/** While friend_abilities.cpp sees whether X is held. */
void Wait() {
    while (true) {
        next_frame();
    }
}

/** What he can't do yet. */
void Nothing() {
    wait_frame(20.0f);
}

/** Blooey squirts ink ahead: a foe that it meets is struck first. */
void Ink() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::Handle hero = chr::Handle(player::GetHandle());
    AimInk();
    bool isLeft = IsInkLeft();
    // To the side of the foe first: never through Mario.
    math::Vec3 aside = math::Vec3(isLeft ? -2.5f : 2.5f, 0.0f, 0.2f);
    math::RotateDir(aside, cam::GetResultDir());
    chr::DisableHit(me);
    chr::MovePos(me, chr::GetPos(hero) + aside, 200.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    chr::EnableHit(me);
    chr::Look(me, isLeft ? chr::LOOK_LEFT : chr::LOOK_RIGHT, false);
    wait_frame(8.0f);  // (quick: a foe who has seen Mario is quick as well)
    chr::ChangeAnime(me, "会話(怒り)", 0, false);
    wait_frame(4.0f);
    AimInk();  // (the foe has moved meanwhile)
    math::Vec3 mouth = chr::GetPos(me) + math::Vec3(0.0f, chr::GetHitHeight(me) * 0.5f, 0.0f) + aside * 2.0f;  // (it begins behind its place)
    // The jet goes up by itself: turned over to the side, and then about that side to where the camera has left and right.
    math::Vec3 facing = math::Vec3(-cam::GetResultDir() + (isLeft ? 180.0f : 0.0f), 0.0f, 90.0f);
    eft::Entry("Eff_end_EVT_GES_Ink", mouth, 0.5f, facing);
    chr::PlaySE(me, "SE_BTL_GES_SquidInkAttack", 1.0f);
    wait_frame(6.0f);
    eft::EntryNoSound("Eff_end_EVT_GES_Ink_Hit", GetInkEnd(), 0.5f, math::Vec3(0.0f, -cam::GetResultDir() + (isLeft ? 0.0f : 180.0f), 0.0f));
    LandInk();
    wait_frame(24.0f);
    chr::ChangeAnime(me, "静止", 0, false);
    Release();
}

/** Hayzee sings: the foes near him dance where they are. */
void Sing() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::ChangeAnime(me, "会話", 0, false);
    for (int i = 0; i < 4; i++) {
        chr::PlaySE(me, "SE_SYS_MSG_MRK_Sing", 1.0f);
        float side = (i % 2 == 0) ? -1.0f : 1.0f;
        eft::Handle note = eft::Entry("Eff_enPNS_BTL_Note", chr::GetPos(me) + math::Vec3(side, chr::GetHitHeight(me) + 0.8f, 0.2f), 1.0f,
                                      math::Vec3(0.0f, -cam::GetResultDir(), 0.0f));
        wait_frame(30.0f);
        eft::Kill(note);
    }
    chr::ChangeAnime(me, "静止", 0, false);
    BeginDance();
    Release();
}

/** Hayzee sings on for as long as his gust blows. */
void BeltOn() {
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::PlaySE(me, "SE_BTL_PNS_Attack", 1.0f);
    eft::Handle notes = eft::AutoEntry("Eff_enPNS_BTL_Attack", me, "Lct_EF", 1.0f, 0.0f, 0.0f, 0.0f);
    eft::SetRotation(notes, math::Vec3(0.0f, -cam::GetResultDir() + (chr::CheckLookLeft(me) ? 0.0f : 180.0f), 0.0f));
}

/** Screamy looks: what is hidden near Mario sparkles for five seconds. */
void Look() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::ChangeAnime(me, "会話(怒り)", 0, false);
    chr::PlaySE(me, "SE_VVA_Ripple_In", 1.0f);
    eft::Entry("Eff_chVVA_GEN_Ripple", chr::GetPos(me), 1.0f, math::Vec3Static::Zero());
    gfx::FilterFillColor(0.02f, 0.0f, 0.06f);
    s_IsDim = true;
    for (int i = 1; i <= 21; i++) {
        gfx::FilterFillAlpha(0.45f * float(i) / 21.0f);
        wait_frame(2.0f);
    }
    // his eyes glow in the dimmed room
    eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", chr::GetPos(me) + math::Vec3(0.0f, chr::GetHitHeight(me) * 0.6f, 0.3f), 0.6f, math::Vec3Static::Zero());
    run("friend_abilities::Sparkle");
    wait_frame(34.0f);
    for (int i = 20; i >= 0; i--) {
        gfx::FilterFillAlpha(0.45f * float(i) / 20.0f);
        next_frame();
    }
    s_IsDim = false;
    chr::ChangeAnime(me, "静止", 0, false);
    Release();
}

const float SIGHT = 20.0f;

bool IsNear(chr::Handle thing, math::Vec3 from) {
    math::Vec3 place = chr::GetPos(thing);
    // (what isn't placed yet waits in the middle of the room, or far below)
    return place.get_y() > -1000.0f && place.Length() > 0.01f && (place - from).Length() < SIGHT;
}

/** Hidden blocks that nobody has found, and what lies buried. */
void Sparkle() {
    math::Vec3 from = chr::GetPos(chr::Handle(player::GetHandle()));
    array<math::Vec3> places;
    mobj::HandleList things;
    for (auto it = things.begin(); !(it == things.end()); it.opPreInc()) {
        mobj::Handle thing = it.GetHandle();
        chr::Handle body = chr::Handle(thing);
        if (chr::GetID(body).findFirst("隠→", 0) == 0 && IsNear(body, from) && !mobj::CheckFlag(thing) &&
            chr::GetPrivWork(body, 0).getInt() != 1) {
            places.insertLast(chr::GetPos(body));
        }
    }
    item::HandleList finds;
    for (auto it = finds.begin(); !(it == finds.end()); it.opPreInc()) {
        item::Handle find = it.GetHandle();
        chr::Handle body = chr::Handle(find);
        if (item::IsFirstInvisible(find) && !item::IsGetItem(find) && IsNear(body, from)) {
            places.insertLast(chr::GetPos(body));
        }
    }
    SayHidden(places.length());
    for (int round = 0; round < 5 && places.length() > 0; round++) {
        for (uint i = 0; i < places.length(); i++) {
            eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", places[i], 1.0f, math::Vec3Static::Zero());  // (it ends by itself)
        }
        snd::se::Play("", "SE_TYUR_Kirakira", 0.0f, 0.0f, 1.0f);
        wait_frame(60.0f);
    }
}

const int BTLID_SELF = btl::unit::BTLID_SELF;

/** The battle after Blooey's ink: he squirts it over all who stand. */
/** Patty: up like a top and onto the foe ahead, else in place. */
void Hop() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    AimInk();
    bool hasFoe = HasFoeAhead();
    math::Vec3 home = chr::GetPos(me);
    chr::DisableHit(me);
    chr::PlaySE(me, "SE_BTL_HANN_Charge", 1.0f);
    wait_frame(8.0f);
    AimInk();  // (the foe has moved meanwhile)
    math::Vec3 to = hasFoe ? GetInkEnd() : home;
    chr::PlaySE(me, "SE_BTL_HANN_Move", 1.0f);
    chr::JumpToMSec(me, hasFoe ? 400.0f : 330.0f, to, hasFoe ? 5.0f : 3.2f);
    eft::Entry("Eff_CMN_FLD_Landing_Plain", to, 1.0f, math::Vec3Static::Zero());
    chr::PlaySE(me, "SE_BTL_HANN_Stop", 1.0f);
    if (hasFoe) {
        LandInk();
        wait_frame(4.0f);
        chr::JumpToMSec(me, 300.0f, home, 2.0f);
    }
    chr::EnableHit(me);
    chr::ChangeAnime(me, "静止", 0, false);
    Release();
}

/** His first strike in the battle: from his place onto the one in front, and back. */
void FirstHop() {
    float x, y, z;
    btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_DEFAULT, 0);
    btl::unit::GetHomePosition(BTLID_SELF, x, y, z);
    btl::unit::SetPosition(BTLID_SELF, x, y, z);
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_ATTACK);
    PoseHop("A_1A");
    btl::PlaySE("SE_BTL_HANN_Charge");
    wait_frame(16.0f);
    PoseHop("A_1B");
    btl::PlaySE("SE_BTL_HANN_Move");
    const float FAR = 150.0f, HIGH = 60.0f, HEAD = 24.0f;
    for (int i = 1; i <= 14; i++) {
        float part = float(i) / 14.0f;
        btl::unit::SetPosition(BTLID_SELF, x + FAR * part, y + HEAD * part + 4.0f * HIGH * part * (1.0f - part), z);
        next_frame();
    }
    PoseHop("A_1C");
    btl::PlaySE("SE_BTL_HANN_Stop");
    LandHop();
    for (int i = 1; i <= 14; i++) {
        float part = float(i) / 14.0f;
        btl::unit::SetPosition(BTLID_SELF, x + FAR * (1.0f - part), y + HEAD * (1.0f - part) + 4.0f * 30.0f * part * (1.0f - part), z);
        next_frame();
    }
    btl::unit::SetPosition(BTLID_SELF, x, y, z);
    wait_frame(20.0f);
    PoseHop("");
    btl::unit::AttackEndAll(BTLID_SELF);
    btl::audience::RecoveryAP();
    btl::InviteApInfoReport();
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_STAY);
}

void Strike() {
    float x, y, z;
    btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_DEFAULT, 0);
    btl::unit::GetHomePosition(BTLID_SELF, x, y, z);
    btl::unit::SetPosition(BTLID_SELF, x, y, z);
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_ATTACK);
    wait_frame(20.0f);
    btl::PlaySE("SE_BTL_GES_SquidInkAttack");
    float shownX = x, shownY = y + 20.0f, shownZ = z;
    btl::disp::ConvertToDispPosition(shownX, shownY, shownZ);
    btl::effect::EffectHandle jet = btl::effect::Entry("friend_ink", "Eff_end_EVT_GES_Ink", shownX + 1.5f, shownY, shownZ, 1.2f);
    btl::effect::SetRotate(jet, 0.0f, 0.0f, 90.0f);  // (it goes up by itself)
    wait_frame(24.0f);
    SplashInk();
    wait_frame(50.0f);
    btl::effect::Stop(jet);
    btl::unit::AttackEndAll(BTLID_SELF);
    btl::audience::RecoveryAP();
    btl::InviteApInfoReport();
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_STAY);
}

}
