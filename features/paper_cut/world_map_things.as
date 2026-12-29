// The characters of the map editor, its signs and the price over its Heart Blocks (world_map_things.cpp).
namespace map_things {

/** Puts the characters that wait into the room, one after the other. */
void Enter() {
    for (int one = Next(); one >= 0; one = Next()) {
        npc::DisposData data;
        string name = GetName(one);
        string kind = GetKind(one);
        data.m_name = name;
        data.m_npc_Id = kind;
        npc::Handle person = npc::EntryGenerate(data, GetPlace(one), GetDirection(one));
        while (IsComing(person)) {
            next_frame();
        }
        if (IsThere(person) && HasWords(one)) {
            npc::SwitchTalk(person, "map_things::Talk");
        }
    }
}

/** Mario talks to one of them. */
void Talk() {
    Speak(chr::GetName(chr::Handle(npc::GetHandle("me"))));
}

/** Mario reads a sign. */
void Read() {
    Speak(chr::GetName(chr::Handle(mobj::GetHandle("me"))));
}

/** The game's Heart Blocks have their price by their kind: this one gets another. */
void WritePrice() {
    for (uint64 plate = NextPlate(); plate != 0; plate = NextPlate()) {
        ui::model::SetText(plate, "Txt_Price", "Info_HealBlock_Price", GetPlatePrice());
    }
}

}
