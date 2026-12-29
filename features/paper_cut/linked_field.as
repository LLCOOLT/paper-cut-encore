// The field abilities of the friends from the player's other games (linked_field.cpp), where a script has to do it: Mario waits, sounds,
// effects.
namespace linked_field {

const int BTLID_SELF = btl::unit::BTLID_SELF;

/** While linked_field.cpp sees whether X is held. */
void Wait() {
    while (true) {
        next_frame();
    }
}

/** The partner is busy, and Mario stands. linked_field.cpp gives him back when this is cut short. */
void Hold() {
    SetHeld(true);
    player::EventOn(player::EVENT_PARTY_COMMAND);
    player::BeginPartyAbilityStop();
    ui::hud::WinOpenDisable();
    player::DisableMenuForParty(true);
}

void Release() {
    SetHeld(false);
    ui::hud::WinOpenEnable();
    if (!IsThere()) {
        return;
    }
    player::DisableMenuForParty(false);
    player::EventOff(player::EVENT_PARTY_COMMAND);
    player::EndPartyAbilityStop();
}

math::Vec3 Ahead(float dist, float up) {
    math::Vec3 way = math::Vec3(IsLeft() ? -dist : dist, up, 0.2f);
    math::RotateDir(way, cam::GetResultDir());
    return chr::GetPos(chr::Handle(player::GetHandle())) + way;
}

/** The Pixl's own sound from the linked disc, else this game's. */
void Sound(const string &in own, const string &in other) {
    if (!PlayPixlSound(own) && other != "") {
        snd::se::Play("", other, 0.0f, 0.0f, 1.0f);
    }
}

/** He flies ahead, strikes there and comes back: `kind` as linked_field.cpp counts them. */
void Strike(int kind, float up, const string &in se, const string &in effect) {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::DisableHit(me);
    Sound(kind == 0 ? "SFX_F_HAMMER_SWING1" : kind == 1 ? "SE4_P_MARIO_HIPDROP_ROLL1" : "SFX_F_MEKURI_DRAW1", "");
    chr::MovePos(me, Ahead(3.0f, up), 200.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(12.0f);
    chr::ChangeAnime(me, "会話(怒り)", 0, false);
    wait_frame(8.0f);
    if (up > 0.5f) {
        chr::MovePos(me, Ahead(3.4f, 0.0f), 400.0f, math::MOVE_TYPE_LINEAR, 1.0f);
        wait_frame(4.0f);
    }
    Sound(kind == 0 ? "SFX_F_HAMMER_HIT1" : kind == 1 ? "SE4_P_MARIO_HIPDROP1" : "SFX_F_MEKURI_TURN1", se);
    eft::Entry(effect, Ahead(3.4f, 0.1f), 1.0f, math::Vec3(0.0f, -cam::GetResultDir(), 0.0f));
    Land(kind);
    if (kind == 2) {
        // What Flurrie's wind would blow off is turned over in the frame.
        party::Handle friend = party::GetFollowingPartyHandle();
        party::StartCloudWind();
        party::EnableAbilityHitShape(friend);
        for (int i = 0; i < 20; i++) {
            party::AddCloudWindTime(50.0f);
            next_frame();
        }
        party::DisableAbilityHitShape(friend);
        party::StopCloudWind();
    } else {
        wait_frame(20.0f);
    }
    chr::ChangeAnime(me, "静止", 0, false);
    chr::EnableHit(me);
    Release();
}

void Smash() { Strike(0, 3.5f, "SE_MAR_Hammer_Hit_Brick1", "Eff_CMN_FLD_Landing_Plain"); }
void Thud() { Strike(1, 5.0f, "SE_MAR_Hammer_Hit_Brick4", "Eff_CMN_FLD_Landing_Plain"); }
void Flip() { Strike(2, 0.0f, "SE_CMN_NPC_HitSwing_Small", "Eff_CMN_FLD_Landing_Plain"); }

/** To what she has found, and back to Mario. */
void Fetch() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::DisableHit(me);
    math::Vec3 home = chr::GetPos(me);
    chr::MovePos(me, math::Vec3(GetGateX(), GetGateY(), GetGateZ()), 300.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(30.0f);
    Sound("SFX_P_MARIO_CATCH_NPC1", "SE_CMN_NPC_HitSwing_Small");
    eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", chr::GetPos(me), 1.0f, math::Vec3Static::Zero());
    wait_frame(16.0f);
    OpenGate();
    chr::MovePos(me, home, 300.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(24.0f);
    chr::EnableHit(me);
    Release();
}

math::Vec3 s_PointedAt;     // the hidden thing in Tippi's light
math::Vec3 s_MarkedAt;
array<string> s_Marked;     // what she has shown on this visit, and the room
string s_MarkedMap;

bool IsMarked(const string &in id) {
    for (int i = 0; i < int(s_Marked.length()); i++) {
        if (s_Marked[i] == id) {
            return true;
        }
    }
    return false;
}

string GetPlaceName(math::Vec3 at) {
    return string(int(at.get_x() * 10.0f)) + " " + string(int(at.get_z() * 10.0f));
}

/** The nearest hidden block in her light that she hasn't shown yet. */
bool FindHidden(math::Vec3 from, float reach) {
    float best = reach;
    bool is_found = false;
    mobj::HandleList things;
    for (auto it = things.begin(); !(it == things.end()); it.opPreInc()) {
        mobj::Handle thing = it.GetHandle();
        chr::Handle body = chr::Handle(thing);
        if (chr::GetID(body).findFirst("隠→", 0) != 0 || mobj::CheckFlag(thing) || chr::GetPrivWork(body, 0).getInt() == 1) {
            continue;
        }
        math::Vec3 place = chr::GetPos(body);
        math::Vec3 way = place - from;
        if (way.get_y() > 14.0f || way.get_y() < -14.0f || place.get_y() < -1000.0f || IsMarked(GetPlaceName(place))) {
            continue;
        }
        way.set_y(0.0f);
        if (way.Length() < best) {
            best = way.Length();
            s_PointedAt = place;
            is_found = true;
        }
    }
    return is_found;
}

/** What is to be told of whoever is under her; empty: of the room. */
string GetPersonLabel(math::Vec3 from) {
    float best = 5.0f;
    string label = "";
    npc::HandleList people;
    for (auto it = people.begin(); !(it == people.end()); it.opPreInc()) {
        chr::Handle who = chr::Handle(it.GetHandle());
        if (!chr::IsShow(who) || chr::GetHelpLabel(who) == "") {
            continue;
        }
        math::Vec3 way = chr::GetPos(who) - from;
        if (way.get_y() > 2.0f || way.get_y() < -16.0f) {
            continue;
        }
        way.set_y(0.0f);
        if (way.Length() < best) {
            best = way.Length();
            s_PointedAt = chr::GetPos(who);
            label = chr::GetHelpLabel(who);
        }
    }
    return label;
}

/**
 * Tippi's Pointer: Mario and the room wait, and she flies where the stick sends her. What is hidden sparks in her light, and is shown
 * when she stays over it; A tells of the person under her, or of the room; B or X brings her back.
 */
void Point() {
    const float SPEED = 0.4f, REACH = 26.0f, LIGHT = 7.0f, HIGH = 3.8f;
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    math::Vec3 mario = chr::GetPos(chr::Handle(player::GetHandle()));
    chr::DisableHit(me);
    if (s_MarkedMap != gmap::GetMapId()) {
        s_MarkedMap = gmap::GetMapId();
        s_Marked.resize(0);
    }
    PointerSound(0);
    math::Vec3 at = Ahead(4.0f, HIGH);
    chr::MovePos(me, at, 260.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(16.0f);
    int hover = 0, time = 0;
    while (true) {
        next_frame();
        if (!IsThere()) {
            break;  // (the room has gone)
        }
        time++;
        PointerHint();
        if (hid::IsTrigB() || hid::IsTrigX()) {
            break;
        }
        float x = hid::getLStickX(), y = hid::getLStickY();
        bool is_moving = x > 0.15f || x < -0.15f || y > 0.15f || y < -0.15f;
        if (is_moving) {
            math::Vec3 way = math::Vec3(x * SPEED, 0.0f, -y * SPEED);
            math::RotateDir(way, cam::GetResultDir());
            math::Vec3 far = at + way - mario;
            far.set_y(0.0f);
            if (far.Length() < REACH && IsOnPicture(at + way)) {
                at += way;
            }
            if (x > 0.15f) {
                chr::Look(me, chr::LOOK_RIGHT, false);
            } else if (x < -0.15f) {
                chr::Look(me, chr::LOOK_LEFT, false);
            }
            hover = 0;
        }
        chr::SetPos(me, at + math::Vec3(0.0f, 0.3f * math::SinDeg(time * 6.0f), 0.0f));
        if (time % 12 == 0) {
            eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", at - math::Vec3(0.0f, HIGH - 0.4f, 0.0f), 0.4f, math::Vec3Static::Zero());
        }
        bool is_gate = FindPointed(at.get_x(), at.get_y() - HIGH, at.get_z());
        bool is_near = is_gate || FindHidden(at, LIGHT);
        PointerNear(is_near);
        if (is_near) {
            math::Vec3 place = is_gate ? math::Vec3(GetGateX(), GetGateY(), GetGateZ()) : s_PointedAt;
            if (time % 20 == 0) {
                eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", place, 1.0f, math::Vec3Static::Zero());
            }
            hover++;
            if (hover >= 45 || hid::IsTrigA()) {
                hover = 0;
                PointerSound(1);
                if (is_gate) {
                    OpenGate();
                } else {
                    s_Marked.insertLast(GetPlaceName(place));
                    s_MarkedAt = place;
                    BeginMark();
                }
                wait_frame(40.0f);
            }
            continue;
        }
        hover = 0;
        if (hid::IsTrigA()) {
            string label = GetPersonLabel(at);
            if (label != "") {
                math::Vec3 place = s_PointedAt;
                at = place + math::Vec3(at.get_x() < place.get_x() ? -2.4f : 2.4f, HIGH, 0.8f);
                chr::MovePos(me, at, 120.0f, math::MOVE_TYPE_LINEAR, 1.0f);
            } else {
                label = "msg_kuri_map_" + gmap::GetMapId();
            }
            PointerSound(1);
            wait_frame(8.0f);
            msg::pm2::Print(me, label);
            wait_frame(6.0f);
        }
    }
    PointerNear(false);
    PointerSound(2);
    if (!IsThere()) {
        Release();
        return;
    }
    chr::MovePos(me, Ahead(-2.4f, 0.5f), 300.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(20.0f);
    chr::EnableHit(me);
    Release();
}

/**
 * Tiptron's Scan Pulse: she rises over Mario, who goes on walking, and a ring sweeps out round him. The hidden blocks that it passes
 * are marked, her gates open, and foes blink. Then she reads out whoever stands beside him.
 */
void Scan() {
    const float RING = 24.0f, UP = 7.0f;
    const int FRAMES = 40;
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::Handle mario = chr::Handle(player::GetHandle());
    if (s_MarkedMap != gmap::GetMapId()) {
        s_MarkedMap = gmap::GetMapId();
        s_Marked.resize(0);
    }
    chr::DisableHit(me);
    PointerSound(0);
    math::Vec3 from = chr::GetPos(me);
    for (int i = 1; i <= 16; i++) {
        float part = float(i) / 16.0f;
        chr::SetPos(me, from + (chr::GetPos(mario) + math::Vec3(0.0f, UP, 0.0f) - from) * part);
        next_frame();
    }
    math::Vec3 middle = chr::GetPos(mario);
    for (int i = 0; i < FRAMES; i++) {
        float reach = RING * float(i + 1) / float(FRAMES);
        chr::SetPos(me, chr::GetPos(mario) + math::Vec3(0.0f, UP, 0.0f));
        if (i % 6 == 0) {
            for (int k = 0; k < 12; k++) {
                math::Vec3 way = math::Vec3(math::CosDeg(k * 30.0f) * reach, 1.0f, math::SinDeg(k * 30.0f) * reach);
                eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", middle + way, 0.5f, math::Vec3Static::Zero());
            }
        }
        if (FindHidden(middle, reach)) {
            s_Marked.insertLast(GetPlaceName(s_PointedAt));
            s_MarkedAt = s_PointedAt;
            BeginMark();
            PointerSound(1);
        }
        next_frame();
    }
    npc::HandleList people;
    for (auto it = people.begin(); !(it == people.end()); it.opPreInc()) {
        chr::Handle who = chr::Handle(it.GetHandle());
        if (chr::IsShow(who) && IsFoeHere(it.GetHandle()) && (chr::GetPos(who) - middle).Length() < RING) {
            eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", chr::GetPos(who) + math::Vec3(0.0f, 2.0f, 0.0f), 1.0f, math::Vec3Static::Zero());
        }
    }
    if (FindPointedWithin(middle.get_x(), middle.get_y(), middle.get_z(), RING)) {
        OpenGate();
    }
    PointerSound(2);
    string label = GetPersonLabel(chr::GetPos(mario) + math::Vec3(0.0f, 2.0f, 0.0f));
    if (label != "") {
        Hold();
        msg::pm2::Print(me, label);
        Release();
    }
    from = chr::GetPos(me);
    for (int i = 1; i <= 16; i++) {
        math::Vec3 home = chr::GetPos(mario) + math::Vec3(IsLeft() ? 2.4f : -2.4f, 0.0f, 0.0f);
        chr::SetPos(me, from + (home - from) * (float(i) / 16.0f));
        next_frame();
    }
    chr::EnableHit(me);
}

/** What she has shown sparks for as long as Mario is in the room and hasn't hit it. */
void Mark() {
    math::Vec3 place = s_MarkedAt;
    string map = gmap::GetMapId();
    while (IsHiddenAt(place) && map == gmap::GetMapId()) {
        eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", place, 1.0f, math::Vec3Static::Zero());
        wait_frame(40.0f);
    }
}

bool IsHiddenAt(math::Vec3 place) {
    mobj::HandleList things;
    for (auto it = things.begin(); !(it == things.end()); it.opPreInc()) {
        chr::Handle body = chr::Handle(it.GetHandle());
        if (chr::GetID(body).findFirst("隠→", 0) == 0 && (chr::GetPos(body) - place).Length() < 0.5f) {
            return !mobj::CheckFlag(it.GetHandle()) && chr::GetPrivWork(body, 0).getInt() != 1;
        }
    }
    return false;
}

/** Beside the rock his fuse burns down. */
void Blast() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::DisableHit(me);
    math::Vec3 home = chr::GetPos(me);
    math::Vec3 rock = math::Vec3(GetGateX(), GetGateY(), GetGateZ());
    chr::MovePos(me, rock, 300.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    Sound("SFX_F_BOMB_SET1", "");
    HumPixl("SFX_F_BOMB_FUSE1");
    wait_frame(60.0f);
    HumPixl("");
    Sound("SFX_F_BOMB_FIRE1", "SE_MAR_Hammer_Hit_Brick4");
    eft::Entry("Eff_chBOMB_BTL_Bakuhatu_Hit", rock, 1.0f, math::Vec3(0.0f, -cam::GetResultDir(), 0.0f));
    wait_frame(6.0f);
    OpenGate();
    wait_frame(30.0f);
    chr::MovePos(me, home, 300.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(24.0f);
    chr::EnableHit(me);
    Release();
}

/** Boomer at Mario's feet: he goes off when the button is pressed again, or by himself. Mario walks on meanwhile. */
void SetDown() {
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::DisableHit(me);
    math::Vec3 place = chr::GetPos(chr::Handle(player::GetHandle()));
    Sound("SFX_F_BOMB_SET1", "SE_CMN_NPC_HitSwing_Small");
    HumPixl("SFX_F_BOMB_FUSE1");
    float time = 0.0f;
    while (time < 180.0f && !(time > 12.0f && hid::IsTrigX())) {
        chr::SetPos(me, place);
        time += util::GetFrameCount();
        next_frame();
    }
    HumPixl("");
    Sound("SFX_F_BOMB_FIRE1", "SE_MAR_Hammer_Hit_Brick4");
    eft::Entry("Eff_chBOMB_BTL_Bakuhatu_Hit", place, 1.0f, math::Vec3(0.0f, -cam::GetResultDir(), 0.0f));
    Land(5);
    wait_frame(20.0f);
    chr::EnableHit(me);
}

/** Thoreau goes ahead, takes hold of what is there and throws it, or brings it. */
void Grab() {
    Hold();
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    chr::DisableHit(me);
    math::Vec3 home = chr::GetPos(me);
    chr::MovePos(me, Ahead(8.0f, 1.5f), 250.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(14.0f);
    Sound("SFX_P_MARIO_THROW_NPC1", "SE_CMN_NPC_HitSwing_Small");
    Land(6);
    wait_frame(8.0f);
    chr::MovePos(me, home, 250.0f, math::MOVE_TYPE_LINEAR, 1.0f);
    wait_frame(16.0f);
    chr::EnableHit(me);
    Release();
}

/** The battle that a Pixl's strike on the field has opened. */
void FirstStrike() {
    float x, y, z;
    btl::camera::SetMode(btl::camera::BTL_CAMERA_MODE_DEFAULT, 0);
    btl::unit::GetHomePosition(BTLID_SELF, x, y, z);
    btl::unit::SetPosition(BTLID_SELF, x, y, z);
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_ATTACK);
    wait_frame(12.0f);
    for (int i = 1; i <= 16; i++) {
        btl::unit::SetPosition(BTLID_SELF, x + 7.0f * i, y, z);
        next_frame();
    }
    btl::PlaySE("SE_MAR_Hammer_Hit_Brick1");
    HitFirst();
    wait_frame(24.0f);
    for (int i = 15; i >= 0; i--) {
        btl::unit::SetPosition(BTLID_SELF, x + 7.0f * i, y, z);
        next_frame();
    }
    btl::unit::AttackEndAll(BTLID_SELF);
    btl::audience::RecoveryAP();
    btl::InviteApInfoReport();
    btl::unit::AnimeChangePoseType(BTLID_SELF, 1, btl::POSETYPE_STAY);
}

/** The song: the foes near her sleep for a while, and what paper hides is blown away. */
void Song() {
    StartSong();
    chr::ChangeAnime(chr::Handle(party::GetFollowingPartyHandle()), "会話", 0, false);
    wait_frame(20.0f);
}

/** Mario walks on while Piccolo plays: notes, and each second beat what the song does round him. */
void SongOn() {
    for (int i = 0; IsSinging(); i++) {
        chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
        if (i % 2 == 0 && IsMute()) {
            chr::PlaySE(me, "SE_SYS_MSG_MRK_Sing", 1.0f);
        }
        eft::Handle note = eft::Entry("Eff_enPNS_BTL_Note", chr::GetPos(me) + math::Vec3((i % 2 == 0) ? -1.0f : 1.0f, chr::GetHitHeight(me) + 0.8f, 0.2f),
                                      1.0f, math::Vec3(0.0f, -cam::GetResultDir(), 0.0f));
        wait_frame(24.0f);
        if (i % 5 == 1 && IsSinging()) {
            Land(3);
        }
        eft::Kill(note);
    }
}

/** The ring of spikes round Mario. */
void Ring() {
    Hold();
    Sound("SFX_F_COUNTER_TURN1", "SE_CMN_NPC_HitSwing_Small");
    SetRing(true);
    for (int i = 0; i < 6; i++) {
        Land(4);
        wait_frame(8.0f);
    }
    SetRing(false);
    Release();
}

/** A change of Mario's own: he goes on at once. */
void Change() {
    Sound(GetChangeSound(), "SE_CMN_Dokan_In");
    eft::Entry("Eff_CMN_FLD_Landing_Plain", chr::GetPos(chr::Handle(player::GetHandle())), 1.0f, math::Vec3Static::Zero());
    wait_frame(10.0f);
}

/** From the water's edge onto Sushie's back. */
void Board() {
    Hold();
    math::Vec3 place = math::Vec3(GetWaterX(), GetWaterY(), GetWaterZ());
    chr::Handle mario = chr::Handle(player::GetHandle());
    chr::JumpToMSec(mario, 350.0f, place, 2.0f);
    Release();
}

void Refuse() {
    snd::se::Play("", "SE_SYS_Menu_NG", 0.0f, 0.0f, 1.0f);
    wait_frame(20.0f);
}

/** Watt lights up what is round her, for as long as she is with Mario in this room. */
void Shine() {
    chr::Handle me = chr::Handle(party::GetFollowingPartyHandle());
    gfx::PointLight light = gfx::CreatePointLight(chr::GetPos(me) + math::Vec3(0.0f, 3.0f, 1.0f), 22.0f);
    gfx::SetLightInOutRadius(light, 4.0f, 22.0f);
    gfx::SetLightColor(light, math::Vec3(1.0f, 0.9f, 0.55f));
    gfx::SetLightVisible(light, true);
    gfx::SetLightName(light, "pce_watt");
    PrepareLight();
    float time = 0.0f;
    while (IsShining()) {
        time += 1.0f;
        gfx::SetLightIntensity(light, GetGlow() * (1.0f + 0.12f * math::SinDeg(time * 4.0f)));
        gfx::SetLightPosition(light, chr::GetPos(chr::Handle(party::GetFollowingPartyHandle())) + math::Vec3(0.0f, 3.0f, 1.0f));
        next_frame();
    }
    gfx::DestroyLight(light);
}

/** The hidden blocks near Watt spark. */
void Spark() {
    math::Vec3 from = chr::GetPos(chr::Handle(player::GetHandle()));
    mobj::HandleList things;
    for (auto it = things.begin(); !(it == things.end()); it.opPreInc()) {
        mobj::Handle thing = it.GetHandle();
        chr::Handle body = chr::Handle(thing);
        if (chr::GetID(body).findFirst("隠→", 0) != 0 || mobj::CheckFlag(thing) || chr::GetPrivWork(body, 0).getInt() == 1) {
            continue;
        }
        math::Vec3 place = chr::GetPos(body);
        if (place.get_y() > -1000.0f && place.Length() > 0.01f && (place - from).Length() < 12.0f) {
            eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", place, 1.0f, math::Vec3Static::Zero());
            SaySpark();
        }
    }
}

}
