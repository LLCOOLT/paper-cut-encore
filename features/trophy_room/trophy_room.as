// The trophy room. What it does is in trophy_room.cpp; this passes its steps on and puts the figures there.
namespace trophy_room {

void start() {
    modes::Begin("trophy_room");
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

/** The beaten bosses, small, around the pedestal. */
void place() {
    int count = int(modes::GetNumber("trophy.count"));
    for (int i = 0; i < count; i++) {
        string key = "trophy." + i + ".";
        npc::DisposData data;
        string name = "trophy_room_" + i;
        string id = modes::Get(key + "model");
        data.m_name = name;
        data.m_npc_Id = id;
        math::Vec3 position(modes::GetNumber(key + "x"), modes::GetNumber(key + "y"), modes::GetNumber(key + "z"));
        npc::Handle figure = npc::EntryGenerate(data, position);
        npc::WaitIsReady(figure);
        float scale = modes::GetNumber(key + "scale");
        chr::SetScale(figure, math::Vec3(scale, scale, scale));
        if (modes::Get("trophy.can_talk") == "1") {
            npc::SwitchTalk(figure, "trophy_room::Talk");
        }
    }
    if (modes::Get("trophy.usher.model") != "") {
        npc::DisposData data;
        string name = "trophy_room_usher";
        string id = modes::Get("trophy.usher.model");
        data.m_name = name;
        data.m_npc_Id = id;
        math::Vec3 position(modes::GetNumber("trophy.usher.x"), modes::GetNumber("trophy.usher.y"), modes::GetNumber("trophy.usher.z"));
        npc::Handle usher = npc::EntryGenerate(data, position, 90.0f);
        npc::WaitIsReady(usher);
        npc::SwitchTalk(usher, "trophy_room::TalkUsher");
    }
}

/** The Toad who shows Mario to the screening room. */
void TalkUsher() {
    modes::Set("trophy.talk", "usher");
}

/** The figure beside Mario: the one he talks to. */
void Talk() {
    math::Vec3 mario = chr::GetPos(chr::Handle(player::GetHandle()));
    int count = int(modes::GetNumber("trophy.count"));
    int nearest = -1;
    float least = 0.0f;
    for (int i = 0; i < count; i++) {
        math::Vec3 way = chr::GetPos(chr::Handle(npc::GetHandle("trophy_room_" + i))) - mario;
        float distance = way.get_x() * way.get_x() + way.get_z() * way.get_z();
        if (nearest < 0 || distance < least) {
            nearest = i;
            least = distance;
        }
    }
    modes::Set("trophy.talk", "" + nearest);
}

bool g_IsLooking = false;

/** The camera goes to the figure. */
void LookAt() {
    math::Vec3 figure(modes::GetNumber("trophy.look_x"), modes::GetNumber("trophy.look_y"), modes::GetNumber("trophy.look_z"));  // a star
    if (modes::Get("trophy.look") != "") {
        figure = chr::GetPos(chr::Handle(npc::GetHandle("trophy_room_" + modes::Get("trophy.look"))));
    }
    if (!g_IsLooking) {
        cam::PushState_Msec(500.0f, math::MOVE_TYPE_SIN, 1.0f);
        cam::UseRoad(false);
        g_IsLooking = true;
    }
    cam::SetEventParam(figure + math::Vec3(0.0f, 5.0f, 24.0f), figure + math::Vec3(0.0f, 2.0f, 0.0f));
}

void LookBack() {
    if (g_IsLooking) {
        cam::PopState_Msec(500.0f, math::MOVE_TYPE_SIN, 1.0f);
        g_IsLooking = false;
    }
}

}
