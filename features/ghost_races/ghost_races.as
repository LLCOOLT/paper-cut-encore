// Ghost races: any way that Mario has gone can be recorded, and raced later against a ghost that goes it as he did. A race
// ends where the recording ended. A faster run takes the ghost's place.
namespace ghost_races {

const int ROUTES = 5;
// So near to the ghost's last place counts as there; Mario is about 4 high.
const float GOAL_DISTANCE = 6.0f;

string Format(const string& label, const string& a = "", const string& b = "") {
    string text;
    ::sprint(text, msg::GetText(label), a, b);
    return text;
}

void Say(const string& text) {
    mode::SetText("GHOST_RACES_MESSAGE", text);
    msg::Print("GHOST_RACES_MESSAGE");
}

void Notice(const string& label) {
    runs::Notice(msg::GetText(label), 60);
}

int Ask() {
    wait(run("runs::Ask"));
    return runs::GetAnswer();
}

string GetName(int route) { return "route_" + (route + 1); }

bool IsAtGoal() {
    if (runs::GetMap() != runs::GetGhostMap(true)) {
        return false;
    }
    math::Vec3 way = player::GetAveragePos() - runs::GetGhostEnd(true);
    return way.x * way.x + way.y * way.y + way.z * way.z < GOAL_DISTANCE * GOAL_DISTANCE;
}

/** Runs with the clock on: to the ghost's goal, or without one until L and R are held. The time, or -1. */
int Run(bool isRace) {
    player::Restart("mode");
    while (!player::IsMoving()) {
        next_frame();
    }
    int start = runs::GetClock();
    int time = -1;
    // A way may end where it began: the goal counts once Mario has been away from it.
    bool hasLeft = false;
    runs::StartRecording();
    if (isRace && runs::StartGhost()) {
        run("runs::ShowGhost");
    }
    Notice("GHOST_RACES_GO");
    for (;;) {
        next_frame();
        if (btl::IsBattleNow()) {
            while (btl::IsBattleNow()) {
                next_frame();
            }
            if (btl::GetResult() == btl::BATTLERESULT_LOSE) {
                break;
            }
        }
        if (!runs::IsSettled()) {
            continue;
        }
        time = runs::GetClock() - start;
        if (isRace) {
            bool isThere = IsAtGoal();
            if (isThere && hasLeft) {
                break;
            }
            hasLeft = hasLeft || !isThere;
        }
        if (runs::WantsToStop()) {
            if (isRace) {
                time = -1;
            }
            break;
        }
        // Recordings are kept up to ten minutes.
        if (!isRace && time > 590000) {
            break;
        }
        time = -1;
    }
    runs::StopRecording();
    runs::StopGhost();
    player::StopWait("mode");
    return time;
}

void Record(int route) {
    Say(msg::GetText("GHOST_RACES_RECORD_READY"));
    int time = Run(false);
    mode::Log("result: recorded " + time);
    if (time < 0) {
        Say(msg::GetText("GHOST_RACES_LOST"));
        return;
    }
    runs::KeepRecording(GetName(route));
    // The way without the standing still at its end.
    if (!runs::LoadGhost(GetName(route))) {
        Say(msg::GetText("GHOST_RACES_LOST"));
        return;
    }
    Say(Format("GHOST_RACES_RECORDED", "" + (route + 1), runs::GetTimeText(runs::GetGhostTime())));
}

void Race(int route) {
    if (!mode::GoTo(runs::GetGhostMap(false), runs::GetGhostStart())) {
        wait(run("runs::SayNoWay"));
        return;
    }
    int ghost = runs::GetGhostTime();
    Say(Format("GHOST_RACES_READY", runs::GetTimeText(ghost)));
    int time = Run(true);
    mode::Log("result: raced " + time + ", ghost " + ghost);
    if (time < 0) {
        Say(msg::GetText("GHOST_RACES_LOST"));
        return;
    }
    if (time < ghost) {
        runs::EndAtGoal();
        runs::KeepRecording(GetName(route));
        Say(Format("GHOST_RACES_WON", runs::GetTimeText(time), runs::GetTimeText(ghost - time)));
    } else {
        Say(Format("GHOST_RACES_BEHIND", runs::GetTimeText(time), runs::GetTimeText(time - ghost)));
    }
}

/** Which of the five; the ones that are there with their times. */
int AskRoute() {
    runs::SetQuestion(msg::GetText("GHOST_RACES_WHICH"), msg::GetText("GHOST_RACES_NOT_NOW"));
    for (int i = 0; i < ROUTES; i++) {
        bool isThere = runs::LoadGhost(GetName(i));
        runs::AddRow(Format("GHOST_RACES_ROUTE", "" + (i + 1), isThere ? runs::GetTimeText(runs::GetGhostTime()) : msg::GetText("GHOST_RACES_EMPTY")));
    }
    return Ask();
}

void start() {
    int route = AskRoute();
    if (route < 0) {
        return;
    }
    bool isRace = false;
    if (runs::LoadGhost(GetName(route))) {
        runs::SetQuestion(msg::GetText("GHOST_RACES_WHAT"), msg::GetText("GHOST_RACES_NOT_NOW"));
        runs::AddRow(msg::GetText("GHOST_RACES_RACE"));
        runs::AddRow(msg::GetText("GHOST_RACES_AGAIN"));
        int answer = Ask();
        if (answer < 0) {
            return;
        }
        isRace = answer == 0;
    }
    runs::SetSafe(true);
    if (isRace) {
        Race(route);
    } else {
        Record(route);
    }
}

void leave() {
    runs::SetSafe(false);
}

}
