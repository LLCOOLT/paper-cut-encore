// Special places: what the visited rooms themselves need. The visit is in special_places.cpp.
namespace special_places {

/** Mario's house as its scenes show it: the room inside, without what is before it. */
void ShowInside() {
    array<string> outside = {"BushAGrp", "BushBGrp", "Dokan", "Fence", "Ground", "MountainGrp", "Road", "Sky", "Outside", "Unfold"};
    gmap::ChangeAnime("C1", 0);
    for (uint i = 0; i < outside.length(); i++) {
        gmap::HideNode(outside[i], true);
    }
    gfx::ChangeCharaParams("aaa_00");
    gfx::ChangeRenderParams("aaa_00_Unfold", false);
    array<string> things = {"Mobj_MailboxMAR", "Mobj_CloudMAR1", "Mobj_CloudMAR2"};
    for (int i = 1; i <= 10; i++) {
        if (i <= 5) {
            things.insertLast("Mobj_TreeMAR1_" + i);
        }
        if (i <= 9) {
            things.insertLast("Mobj_BushMAR1_" + i);
        }
        things.insertLast("Mobj_BushMAR2_" + i);
    }
    for (uint i = 0; i < things.length(); i++) {
        chr::Hide(chr::Handle(mobj::GetHandle(things[i])));
    }
    chr::ChangeAnime(chr::Handle(mobj::GetHandle("Mobj_DoorMARHouse")), "C1", 0, false);
    chr::ChangeAnime(chr::Handle(mobj::GetHandle("Mobj_DoorMARHouse")), "Shadow_OFF", 1, false);
    chr::ChangeAnime(chr::Handle(mobj::GetHandle("Mobj_PhotoFrameMAR")), "C1", 0, false);
    cam::PushState_Msec(0.0f, math::MOVE_TYPE_SIN, 1.0f);
    cam::UseRoad(false);
    LookAtKitchen();
    if (modes::Get("special_places.has_bunk") == "1") {
        SetBunk();
    }
}

/** As the scenes see the room. */
void LookAtKitchen() {
    cam::SetEventParam(math::Vec3(-33.7f, 14.2f, 4.2f), math::Vec3(-2.3f, 6.9f, -27.0f));
}
/** The bedroom is behind the kitchen's left wall, where no scene looks: the same way, from inside its own front wall. */
void LookAtBedroom() {
    gmap::HideNode("Wall7", true);
    cam::SetEventParam(math::Vec3(-36.9f, 13.5f, -16.0f), math::Vec3(-14.3f, 8.8f, -38.6f));
}

/** By the way to the bedroom stands somebody whom nobody sees; to "talk" to him is to ask for the bed. */
void SetBunk() {
    npc::DisposData data;
    string name = "bunk_reader";
    string id = "キノピオ";
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle reader = npc::EntryGenerate(data, math::Vec3(-11.5f, 3.3f, -33.0f));
    npc::WaitIsReady(reader);
    chr::SetDispOffsetPos(reader, math::Vec3(0.0f, -100.0f, 0.0f));
    npc::SwitchTalk(reader, "special_places::AskForBunk");
    chr::SetAccessBalloonType(reader, chr::ActionBalloonType_read, chr::AccessType_Talk);
}
void AskForBunk() {
    modes::Set("special_places.bunk", "1");
}

/** A night as at an inn, on the upper mattress. */
void Rest() {
    chr::Handle mario = chr::Handle(player::GetHandle());
    math::Vec3 before = chr::GetPos(mario);
    math::Vec3 bed(-14.3f, 10.2f, -38.6f);
    math::Vec3 foot(-18.8f, 3.3f, -33.9f);
    chr::DisableHit(mario);
    fade::Run(fade::CH_Field, "black_out_2d", 300, math::Vec3());
    fade::WaitFade(fade::CH_Field);
    chr::SetPos(mario, foot);
    LookAtBedroom();
    // The room has no light of its own, as no scene goes there. The partner waits in the kitchen.
    gfx::PointLight lamp = gfx::CreatePointLight(math::Vec3(-21.5f, 15.0f, -31.4f), 34.0f);
    gfx::SetLightInOutRadius(lamp, 10.0f, 34.0f);
    gfx::SetLightColor(lamp, math::Vec3(1.0f, 0.86f, 0.62f));
    gfx::SetLightVisible(lamp, true);
    gfx::SetLightIntensity(lamp, 10.0f);
    chr::Handle partner = chr::Handle(party::GetFollowingPartyHandle());
    if (partner.IsValid()) {
        chr::Hide(partner);
    }
    wait_msec(100.0f);
    fade::Fadein(fade::CH_Field, 300, math::Vec3());
    fade::WaitFade(fade::CH_Field);
    chr::PlaySE(mario, "V_MAR_Jump", 1.0f);
    chr::JumpToMSec(mario, 600.0f, bed, 2.5f);
    chr::SetPos(mario, bed);
    wait_msec(200.0f);
    snd::ff::Play("FF_Bed_In", 0.0f, 0.0f, 1.0f);
    chr::Set2ndRotY(mario, -45.0f);
    chr::SetPos(mario, bed + math::Vec3(0.0f, 0.3f, 0.0f));
    chr::ChangeAnime(mario, "ベッドに入る", 0, false);
    next_frame();
    math::Vec3 middle = chr::GetLctPos(mario, "Lct_TargetA");
    fade::Run(fade::CH_Field, "world_link_out", 3000, middle);
    fade::SetCenter(fade::CH_Field, middle);
    fade::WaitFade(fade::CH_Field);
    wait_msec(1000.0f);
    chr::Set2ndRotY(mario, 0.0f);
    chr::SetPos(mario, before);
    LookAtKitchen();
    gfx::DestroyLight(lamp);
    if (partner.IsValid()) {
        chr::Show(partner);
    }
    chr::ChangeAnime(mario, "静止", 0, false);
    chr::EnableHit(mario);
    fade::Fadein(fade::CH_Field, fade::FADE_TIME_SLOW, math::Vec3());
    fade::WaitFade(fade::CH_Field);
}

/** A place of the room: so far along its back wall, from the dresser on, and so far before the wall. The house stands at an angle. */
math::Vec3 GetAtWall(float along, float before, float height) {
    const float SLANT = 0.7071f;
    return math::Vec3(-3.51f + (along - before) * SLANT, height, -31.79f + (along + before) * SLANT);
}

/**
 * What the player has earned (trophy_shelf/trophy_shelf.cpp): first on the sideboard, then on the shelf above it, on the dresser and in
 * it, last on the table. What stands there otherwise makes room when its place is needed. The items belong to the show: Mario can't
 * take them.
 */
void SetTrophies() {
    // Each: how far along the wall, how far before it, how high.
    array<float> places = {
        7.0f, 0.0f, 5.5f, 8.7f, 0.0f, 5.5f, 10.4f, 0.0f, 5.5f, 12.1f, 0.0f, 5.5f,
        7.9f, 0.0f, 11.3f, 9.45f, 0.0f, 11.3f, 11.0f, 0.0f, 11.3f, 12.55f, 0.0f, 11.3f, 14.1f, 0.0f, 11.3f, 15.65f, 0.0f, 11.3f,
        -0.3f, 0.0f, 10.9f, 1.4f, 0.0f, 10.9f, 3.1f, 0.0f, 10.9f,
        0.5f, 0.0f, 5.3f, 2.3f, 0.0f, 5.3f, 0.5f, 0.0f, 6.9f, 2.3f, 0.0f, 6.9f,
        4.2f, 11.5f, 5.5f, 6.3f, 11.5f, 5.5f, 8.4f, 11.5f, 5.5f
    };
    int count = int(modes::GetNumber("shelf.count"));
    if (count > 0) {
        gmap::HideNode("ToothBrush", true);
    }
    if (count > 4) {
        gmap::HideNode("WallShelf", true);  // the jars
    }
    if (count > 13) {
        gmap::HideNode("InShelfGrp", true);
        gmap::HideNode("BottleGrp", true);
    }
    if (count > 17) {
        gmap::HideNode("CapSetGrp", true);
    }
    for (int i = 0; i < count && i * 3 + 2 < int(places.length()); i++) {
        math::Vec3 place = GetAtWall(places[i * 3], places[i * 3 + 1], places[i * 3 + 2]);
        item::Handle trophy = item::EntryForEvent("trophy_" + i, modes::Get("shelf.item" + i), place);
        item::WaitIsReady(trophy);
        item::Display(trophy);
    }
    // To read them, somebody whom nobody sees stands before each group of trophies, and Mario "talks" to them. For each: how far along
    // the wall, how far before it, and the trophies, those above each other together.
    array<float> spots = {7.6f, 1.0f, 9.6f, 1.0f, 11.6f, 1.0f, 14.6f, 1.0f, 0.4f, 1.0f, 2.8f, 1.0f, 6.3f, 9.5f};
    array<string> groups = {"0 4", "1 5", "2 6", "3 7 8 9", "10 13 15", "11 12 14 16", "17 18 19"};
    array<int> firsts = {0, 1, 2, 3, 10, 11, 17};
    for (uint i = 0; i < groups.length(); i++) {
        if (firsts[i] >= count) {
            continue;
        }
        npc::DisposData data;
        string name = "trophy_reader_" + i;
        string id = "キノピオ";
        data.m_name = name;
        data.m_npc_Id = id;
        npc::Handle reader = npc::EntryGenerate(data, GetAtWall(spots[i * 2], spots[i * 2 + 1], 3.0f));
        npc::WaitIsReady(reader);
        chr::SetDispOffsetPos(reader, math::Vec3(0.0f, -100.0f, 0.0f));
        npc::SwitchTalk(reader, "special_places::ReadTrophies");
        chr::SetAccessBalloonType(reader, chr::ActionBalloonType_read, chr::AccessType_Talk);
        modes::Set("shelf.group" + i, groups[i]);
    }
}

/** The group that Mario stands nearest to. */
void ReadTrophies() {
    math::Vec3 mario = chr::GetPos(chr::Handle(player::GetHandle()));
    int nearest = -1;
    float least = 0.0f;
    for (int i = 0; i < 7; i++) {
        npc::Handle reader = npc::GetHandle("trophy_reader_" + i);
        if (!reader.IsValid()) {
            continue;
        }
        math::Vec3 way = chr::GetPos(chr::Handle(reader)) - mario;
        float distance = way.get_x() * way.get_x() + way.get_z() * way.get_z();
        if (nearest < 0 || distance < least) {
            nearest = i;
            least = distance;
        }
    }
    modes::Set("shelf.read", modes::Get("shelf.group" + nearest));
}

/** Bowser's hall: where the story has him set off, the visit ends. */
void KeepHall() {
    cases::Cancel("syuppatu", string());
    cases::EntryCrossCenterX("special_out", "BB_Shuppatu", "special_places::GoOut");
}

void GoOut() {
    modes::Set("special_places.out", "1");
}

void start() {
    modes::Begin("special_places");
    wait(run("mode_kit::mode"));
}

void battle() {
    string battle = modes::TakeBattle();
    if (battle != "") {
        mode::Fight(battle);
    }
}

void win() {
    modes::EndBattle(true);
    wait(run("mode_kit::mode"));
}

void lose() {
    modes::EndBattle(false);
    wait(run("mode_kit::mode"));
}

}
