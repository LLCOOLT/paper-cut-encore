// The guide in Rogueport's plaza. guide.cpp calls "enter" when the room is new.
namespace guide {

void enter() {
    npc::DisposData data;
    string name = "paper_cut_guide";
    string id = "キノピオ";
    string talk = "guide::talk";
    data.m_name = name;
    data.m_npc_Id = id;
    // Unproven: an open place in the plaza, going by where the game puts its own people there (between the Goombas at
    // -14.5 0 -10 and 20 0 -30).
    npc::Handle toad = npc::EntryGenerate(data, math::Vec3(6.0f, 0.0f, -14.0f), 270.0f);
    npc::WaitIsReady(toad);
    npc::SwitchTalk(toad, talk);
}

void talk() {
    // His list opens when the talk is over: the game's own has room for few lines.
    StartAsking();
}

}
