// "Buy it", "Try it first" or nothing, at a badge of the shop.
namespace badge_try {

/** One battle against a Goomba that never falls. The player's file is put back afterwards. */
void Practice() {
    npc::DisposData data;
    string name = "badge_try_enemy";
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    npc::Handle enemy = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(enemy);
    if (Begin(enemy)) {
        btl::Start(enemy, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
    }
    npc::Delete(enemy, true);
    End();
}

void main() {
    for (;;) {
        Ask();
        while (pages::Show()) {
            pages::Choose(msg::Print("PAGES_PAGE"));
        }
        int choice = GetChoice();
        if (choice == 1) {
            Buy();
            while (IsBuying()) {
                next_frame();
            }
            return;
        }
        if (choice != 2) {
            return;
        }
        Practice();
    }
}

}
