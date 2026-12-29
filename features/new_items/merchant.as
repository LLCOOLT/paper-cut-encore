// The badge folder: a Toad in Rogueport's plaza who sells the new badges and folds two into one.
namespace new_items {

void Enter() {
    npc::DisposData data;
    string name = "new_items_merchant";
    string id = "キノピオ";
    data.m_name = name;
    data.m_npc_Id = id;
    // In the west half of the plaza, before the houses.
    npc::Handle merchant = npc::EntryGenerate(data, math::Vec3(-37.0f, 0.0f, -10.0f), 90.0f);
    while (people::IsComing(merchant)) {
        next_frame();
    }
    if (!people::IsThere(merchant)) {
        return;  // Mario has left the map
    }
    npc::SwitchTalk(merchant, "new_items::Talk");
}

void Talk() {
    OpenStall();
    chr::Handle merchant = npc::GetHandle("new_items_merchant");
    while (pages::Show()) {
        pages::Choose(msg::Print(merchant, "PAGES_PAGE"));
    }
}

}
