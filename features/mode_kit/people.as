// Puts a person of ours on the map, and tells C++ when Mario talks to him (people.cpp).
namespace mode_kit_people {

void place() {
    npc::DisposData data;
    string name = modes::Get("person.name");
    string id = modes::Get("person.model");
    data.m_name = name;
    data.m_npc_Id = id;
    math::Vec3 position(modes::GetNumber("person.x"), modes::GetNumber("person.y"), modes::GetNumber("person.z"));
    npc::Handle person = npc::EntryGenerate(data, position);
    // Mario may leave the map before the person is there, and takes everybody on it out of the game.
    while (person.IsValid() && !modes::IsReady(name)) {
        next_frame();
    }
    if (person.IsValid()) {
        npc::SwitchTalk(person, "mode_kit_people::talk");
    }
}

void talk() {
    modes::Set("person.talks", "1");
}

}
