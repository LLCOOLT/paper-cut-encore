// Runs a battle mode whose rules are in C++ (battle_kit.h): shows its pages and fights its battles until it has no more.
namespace kit {

int s_NextEnemy = 0;
bool s_IsBlack = false;  // between two battles the room is not shown

/** An enemy that nobody sees, where Mario stands: the game begins a battle by one. */
npc::Handle MakeEnemy() {
    npc::DisposData data;
    string name = "mode_enemy_" + (++s_NextEnemy);
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    return npc::EntryGenerate(data, player::GetAveragePos());
}

void FightBattle(const string& battle) {
    npc::Handle enemy = MakeEnemy();
    npc::WaitIsReady(enemy);
    if (mode::PrepareBattle(enemy, battle)) {
        SetRules(enemy);
        mode::Log("battle " + battle + ", HP " + pouch::GetHP());
        btl::Start(enemy, false, true);
        int frames = 0;
        while (btl::IsBattleNow()) {
            if (s_IsBlack && ++frames == 30) {
                s_IsBlack = false;
                fade::Clear(fade::CH_Field);
            }
            next_frame();
        }
        if (btl::GetResult() == btl::BATTLERESULT_WIN) {
            s_IsBlack = true;  // (the messages are above this one)
            fade::Run(fade::CH_Field, "black_out_2d", fade::FADE_TIME_IMMEDIATE, math::Vec3());
        }
        EndBattle(btl::GetResult(), btl::GetBattleRuleKeepResult());
        mode::Log((btl::GetResult() == btl::BATTLERESULT_WIN ? "won, HP " : "lost, HP ") + pouch::GetHP());
    } else {
        EndBattle(0, 0);
    }
    npc::Delete(enemy, true);
    next_frame();
    next_frame();
}

void main() {
    s_IsBlack = false;
    Begin(mode::GetId());
    for (;;) {
        while (NextPage()) {
            ChooseRow(msg::Print("BATTLE_KIT_PAGE"));
        }
        string battle = TakeBattle();
        if (battle == "") {
            break;
        }
        FightBattle(battle);
    }
    if (s_IsBlack) {
        s_IsBlack = false;
        fade::Run(fade::CH_Field, "black_in", fade::FADE_TIME_NORMAL, math::Vec3());
        fade::WaitFade(fade::CH_Field);
    }
}

}
