// The twin of time_trials.as. The run itself is in features/paper_cut/fights_trials.cpp: here Mario is taken to the start and let go.
namespace field_trials {

void start() {
    if (!trials::HasChoice()) {
        wait(run("field_trials::AskWhich"));
    }
    runs::SetSafe(true);
    while (trials::Begin()) {
        if (!mode::GoTo(trials::GetRoom(), trials::GetWay())) {
            trials::Stop();
            wait(run("runs::SayNoWay"));
            return;
        }
        runs::LoadGhost(trials::GetGhost());
        trials::Ready();
        player::Restart("mode");
        while (trials::IsReady() && !player::IsMoving()) {
            next_frame();
        }
        trials::Go();
        runs::StartRecording();
        if (runs::StartGhost()) {
            run("runs::ShowGhost");
        }
        while (trials::IsRunning()) {
            next_frame();
            if (btl::IsBattleNow()) {
                while (btl::IsBattleNow()) {
                    next_frame();
                }
                if (btl::GetResult() == btl::BATTLERESULT_LOSE) {
                    trials::Stop();
                }
            }
        }
        player::StopWait("mode");
        runs::StopRecording();
        runs::StopGhost();
        Keep(true);
        Keep(false);
        if (!trials::IsAgain()) {
            return;
        }
    }
}

/** Begun in the world and not on the page: which one? */
void AskWhich() {
    array<int> open;
    runs::SetQuestion(msg::GetText("FIELD_TRIALS_WHICH"), msg::GetText("FIELD_TRIALS_NOT_NOW"));
    for (int i = 0; i < trials::GetCount(false); i++) {
        if (trials::IsOpen(false, i)) {
            open.insertLast(i);
            runs::AddRow(trials::GetName(false, i));
        }
    }
    if (open.length() == 0) {
        msg::Print("FIELD_TRIALS_NONE");
        return;
    }
    wait(run("runs::Ask"));
    int answer = runs::GetAnswer();
    if (answer >= 0) {
        trials::Choose(false, open[answer]);
    }
}

/** Keeps the way that was run for a ghost. */
void Keep(bool is_last) {
    string name = trials::GetKept(is_last);
    if (name != "") {
        runs::KeepRecording(name);
        trials::TellKept(is_last);
    }
}

void leave() {
    runs::SetSafe(false);
}

}
