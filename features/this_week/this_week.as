// This week: what changes with the date, in one place. What it does is in this_week.cpp; this passes its steps on.
namespace this_week {

void start() {
    modes::Begin("this_week");
    wait(run("mode_kit::mode"));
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
