// What the runs' scripts share. They call these with wait(run("runs::...")), and say with a function of runs.cpp what they want.
namespace runs {

/** Asks what runs::SetQuestion and runs::AddRow said. runs::GetAnswer gives the row, or -1 for the last one and for B. */
void Ask() {
    do {
        ShowRows();
    } while (!TakeRow(msg::Print("RUNS_QUESTION")));
}

/** Says that the way to a map was not found. mode::GoTo has put the names that there are into the log. */
void SayNoWay() {
    msg::Print("RUNS_NO_WAY");
}

/** Lets the loaded ghost run from now until runs::StopGhost. For run(...) without a wait. */
void ShowGhost() {
    int start = GetClock();
    while (IsGhostOn()) {
        next_frame();
        if (IsSettled()) {
            ShowRacer(GetClock() - start);
        } else {
            HideRacer();
        }
    }
    HideRacer();
}

}
