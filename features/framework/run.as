// A mode from its start to its end: calls the functions that the mode's script has, and fights the battles it chooses.
namespace mode {

/** Calls the mode's function `name`, if it has one, and waits until it is done. */
void Call(const string& name) {
    string func = GetId() + "::" + name;
    if (search_function(func)) {
        wait(run(func));
    }
}

int s_NextEnemy = 0;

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

/** One battle. False: it was lost, or there is no such battle. */
bool Battle(const string& battle) {
    npc::Handle enemy = MakeEnemy();
    npc::WaitIsReady(enemy);
    bool won = false;
    if (PrepareBattle(enemy, battle)) {
        Log("battle " + battle + ", HP " + pouch::GetHP());
        btl::Start(enemy, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
        won = btl::GetResult() == btl::BATTLERESULT_WIN;
        Log((won ? "won, HP " : "lost, HP ") + pouch::GetHP());
    }
    npc::Delete(enemy, true);
    next_frame();
    next_frame();
    return won;
}

bool Has(const string& name) {
    return search_function(GetId() + "::" + name);
}

/** The battles that the mode chooses, one after the other. */
void Battles() {
    while (!IsOver()) {
        Call("battle");
        string battle = TakeBattle();
        if (battle == "" || IsOver()) {
            return;
        }
        if (!Battle(battle) || GetTimeLeft() == 0) {
            End(false);
            Call("lose");
            return;
        }
        Call("win");
    }
}

/** Mario walks freely until `play` is done, the mode says that it is over, or the time is up. */
void Play() {
    SetFree(true);
    as::ContextHandle play = run(GetId() + "::play");
    while (busy(play) && !IsOver()) {
        if (GetTimeLeft() == 0) {
            End(false);
        }
        next_frame();
    }
    if (busy(play)) {
        stop_with_all_child(play);
    }
    SetFree(false);
    if (IsOver()) {
        Call(IsWon() ? "win" : "lose");
    }
}

void main() {
    player::StopWait("mode");
    Call("start");
    if (!IsOver()) {
        if (Has("play")) {
            Play();
        } else {
            Battles();
        }
    }
    SetTimeLimit(0);
    Call("leave");
}

}
