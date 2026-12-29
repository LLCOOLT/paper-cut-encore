// The Roguelike's way through the floors. What a floor is, what a window says and what an answer does is decided in C++
// (rules.h says where); this shows the windows, fights the battles and goes to the maps.
namespace roguelike {

const string KEPT = "roguelike";

/** Shows the windows one after the other until none is open. */
void Windows() {
    while (IsWindowOpen()) {
        if (IsWindowPictured()) {  // (it asks by itself)
            next_frame();
            continue;
        }
        runs::SetQuestion(GetQuestion(), GetLast());
        for (int i = 0; i < GetRowCount(); i++) {
            runs::AddRow(GetRow(i));
        }
        wait(run("runs::Ask"));
        Answer(runs::GetAnswer());
    }
}

/** Puts the partner beside Mario who belongs there in the run: in a battle it is the one who fights. */
void PlacePartner() {
    int wanted = GetPartner();
    party::Handle now = party::GetFollowingPartyHandle();
    int current = now.IsValid() ? party::GetPartyMemberType(now) : 0;
    if (current == wanted) {
        return;
    }
    // In the order in which the game changes them: out of sight first, then away.
    if (current != 0) {
        chr::Hide(now);
        next_frame();
        party::Delete(now);
    }
    if (wanted != 0) {
        runs::TakePartner(wanted);
        party::Handle partner = party::Entry(party::GetPartyName(wanted));
        if (partner.IsValid()) {
            chr::SetPos(partner, player::GetAveragePos());
            chr::Show(partner);
            chr::ForceUpdateMatrix(partner);
            party::AddParty(partner);
        }
    }
    mode::Log("partner " + wanted);
}

int s_NextEnemy = 0;

/** One battle, with an enemy that nobody sees. How it ended (btl::BATTLERESULT_*); won when there is no such battle. */
int Battle(const string& battle) {
    npc::DisposData data;
    string name = "roguelike_enemy_" + (++s_NextEnemy);  // (never the one of the battle before, which may still be going)
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    npc::Handle enemy = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(enemy);
    int result = btl::BATTLERESULT_WIN;
    if (mode::PrepareBattle(enemy, battle)) {
        mode::Log("battle " + battle + ", HP " + pouch::GetHP());
        BeginBattle();
        btl::Start(enemy, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
        result = btl::GetResult();
        EndBattle(result);
        mode::Log("battle over: " + result + ", HP " + pouch::GetHP());
    }
    npc::Delete(enemy, true);
    next_frame();
    next_frame();
    return result;
}

/** Fights until the battle is won. False: it was lost, and with it the run. */
bool Fight(const string& battle) {
    for (;;) {
        PlacePartner();
        int result = Battle(battle);
        if (result == btl::BATTLERESULT_LOSE) {
            if (!Revive()) {
                Lose();
                return false;
            }
            Windows();
        } else if (result != btl::BATTLERESULT_ESCAPE) {
            return true;
        }
        // Who runs away meets the same enemies again.
        next_frame();
    }
    return false;  // never reached, but the compiler asks for it
}

/**
 * A room of a chapter to walk across, past the enemies who live there. False: the run was lost. A room without enemies has
 * the battle `battle` for Mario first; and so has one that doesn't let him through.
 */
bool WalkRoom(int index, const string& battle) {
    string map = GetBattleMap(index);
    if (!HasEnemies() && battle != "" && !Fight(battle)) {
        return false;
    }
    bool isLost = false;
    PlacePartner();
    runs::SetSafe(true);
    mode::SetFree(true);
    SetWalking(true);
    BeginBattle();
    for (int how = WatchWalk(index, true); how != 1; how = WatchWalk(index, false)) {
        if (btl::IsBattleNow()) {
            while (btl::IsBattleNow()) {
                next_frame();
            }
            int result = btl::GetResult();
            EndBattle(result);
            mode::Log("battle over: " + result + ", HP " + pouch::GetHP());
            if (result == btl::BATTLERESULT_LOSE) {
                mode::SetFree(false);
                if (!Revive()) {
                    isLost = true;
                    break;
                }
                Windows();
                mode::SetFree(true);
            }
            BeginBattle();
        } else if (how == 2) {
            // Back through the way in, or by another: the room again.
            if (!mode::GoTo(map, GetBattleIn(index))) {
                break;
            }
            WatchWalk(index, true);
        } else if (how == 3) {
            mode::Log("no way through " + map);
            break;
        }
        next_frame();
    }
    SetWalking(false);
    mode::SetFree(false);
    runs::SetSafe(false);
    if (isLost) {
        Lose();
    }
    return !isLost;
}

/** All battles of this floor, each on its map. */
void FightFloor() {
    ScaleFoes();
    int count = GetBattleCount();
    for (int i = 0; i < count; i++) {
        string map = GetBattleMap(i);
        bool isWalked = false;
        if (map != "") {
            EndStory();
            isWalked = GetBattleIn(i) != "" && mode::GoTo(map, GetBattleIn(i));
            if (!isWalked && !mode::GoTo(map, "")) {
                mode::Log("no way to " + map);
            }
        }
        string battle = GetBattleBoss(i);
        if (battle == "") {
            battle = runs::ChooseBattle(GetBattleArea(i), GetBattleStart(i), GetBattleNumber(i));
        }
        if (isWalked) {
            if (!WalkRoom(i, battle)) {
                return;
            }
            continue;
        }
        if (battle == "") {
            mode::Log("no battle " + i + " on floor " + GetFloor());
            continue;
        }
        if (!Fight(battle)) {
            return;
        }
    }
    WinFloor();
    Windows();
}

void start() {
    // A count-down of the story would end the run.
    mode::SetTimeLimit(0);
    Open();
    Windows();
    if (MustTakeKept()) {
        if (IsKeptOf(runs::GetKept(KEPT, 1)) && runs::TakeKept(KEPT)) {
            Resume();
        } else {
            DropKept();
            msg::Print("ROGUELIKE_KEPT_LOST");
        }
    }
}

void play() {
    mode::SetFree(false);
    while (IsRunOn()) {
        if (!HasStop()) {
            // A run goes on from the beginning of a floor.
            string rest = EnterRest();
            if (rest != "" && rest != pouch::GetMapName()) {
                EndStory();
                if (!mode::GoTo(rest, "")) {
                    mode::Log("no way to " + rest);
                }
            }
            PlacePartner();
            if (!IsFollowing() && runs::KeepRun(KEPT, GetFloor(), GetSeed())) {
                Keep();
            }
            OpenTour();
            Windows();
            next_frame();
            continue;
        }
        runs::Notice(GetNotice(), 60);
        if (GetBattleCount() > 0) {
            FightFloor();
        } else {
            OpenStop();
            Windows();
        }
        NextFloor();
        next_frame();
    }
}

void leave() {
    if (!IsKept()) {
        runs::DropKept(KEPT);
    }
}

}
