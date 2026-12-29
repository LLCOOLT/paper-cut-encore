// Screening room: scenes of the story, watched once more. What it does is in screening_room.cpp; this passes its steps on.
namespace screening_room {

void start() {
    modes::Begin("screening_room");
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

/** Somebody who stands in the room and can be talked to; the angle is as in the game's own rooms. */
void PutPerson(string name, string id, string key, string talk) {
    npc::DisposData data;
    data.m_name = name;
    data.m_npc_Id = id;
    math::Vec3 position(modes::GetNumber(key + "x"), modes::GetNumber(key + "y"), modes::GetNumber(key + "z"));
    npc::Handle person = npc::EntryGenerate(data, position, modes::GetNumber(key + "angle"));
    npc::WaitIsReady(person);
    npc::SwitchTalk(person, talk);
}

/** The projectionist and the audience. */
void place() {
    int count = int(modes::GetNumber("screening.count"));
    for (int i = 0; i < count; i++) {
        string key = "screening." + i + ".";
        PutPerson("screening_room_" + i, modes::Get(key + "model"), key, "screening_room::Talk");
    }
}

/** Mario talks to the one beside him. */
void Talk() {
    math::Vec3 mario = chr::GetPos(chr::Handle(player::GetHandle()));
    int count = int(modes::GetNumber("screening.count"));
    int nearest = 0;
    float least = 1000000.0f;
    for (int i = 0; i < count; i++) {
        math::Vec3 way = chr::GetPos(chr::Handle(npc::GetHandle("screening_room_" + i))) - mario;
        float distance = way.get_x() * way.get_x() + way.get_z() * way.get_z();
        if (distance < least) {
            nearest = i;
            least = distance;
        }
    }
    modes::Set("screening.talk", "" + nearest);
}

}
