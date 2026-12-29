// Curtain call: the cast takes a bow. What it does is in curtain_call.cpp; this passes its steps on.
namespace curtain_call {

void start() {
    modes::Begin("curtain_call");
    wait(run("mode_kit::mode"));
}

int s_NextEnemy = 0;

/** The battle whose stage has the show (stage.cpp); it ends without a winner. */
void stage() {
    npc::DisposData data;
    string name = "curtain_enemy_" + (++s_NextEnemy);
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    npc::Handle enemy = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(enemy);
    if (mode::PrepareBattle(enemy, "gor_curtain_call")) {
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
