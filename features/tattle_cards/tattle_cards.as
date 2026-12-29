// Tattle cards: duels with a deck made of the enemies in the Tattle Log. What it does is in tattle_cards.cpp; this passes its steps on, as curtain_call.as does.
namespace tattle_cards {

void start() {
    modes::Begin("tattle_cards");
    wait(run("mode_kit::mode"));
}

int s_NextEnemy = 0;

/** An enemy that nobody sees, where Mario stands: the game begins a battle by one. */
npc::Handle MakeEnemy() {
    npc::DisposData data;
    string name = "cards_enemy_" + (++s_NextEnemy);
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    return npc::EntryGenerate(data, player::GetAveragePos());
}

/** The battle whose stage a duel is played on; it ends without a winner. */
void stage() {
    npc::Handle enemy = MakeEnemy();
    npc::WaitIsReady(enemy);
    if (mode::PrepareBattle(enemy, modes::Get("cards.battle"))) {
        btl::Start(enemy, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
    }
    npc::Delete(enemy, true);
    next_frame();
    next_frame();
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
