// Rowf of Paper Mario 64 in Rogueport's plaza or in Star Haven (linked_items.cpp draws him over the Toad that stands here).
namespace linked_items {

void Enter() {
    npc::DisposData data;
    string name = "linked_rowf";
    string id = "キノピオ";
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle rowf = npc::EntryGenerate(data, math::Vec3(38.0f, 0.0f, GetStallZ()), 270.0f);
    while (people::IsComing(rowf)) {
        next_frame();
    }
    if (!people::IsThere(rowf)) {
        return;  // Mario has left the map
    }
    npc::SwitchTalk(rowf, "linked_items::Talk");
}

void Talk() {
    chr::Handle rowf = npc::GetHandle("linked_rowf");
    bool hasParcel = Greet();
    msg::Print(rowf, "LINKED_ROWF_HELLO");
    if (hasParcel) {
        msg::Print(rowf, "LINKED_ROWF_GIFT");
        msg::Print(rowf, "LINKED_ROWF_PARCEL");
    }
    OpenStall();
    while (pages::Show()) {
        pages::Choose(msg::Print(rowf, "PAGES_PAGE"));
    }
    msg::Print(rowf, "LINKED_ROWF_BYE");
}

}
