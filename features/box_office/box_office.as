// Box Office: tickets for what the other modes give to do, and what they buy. What it does is in box_office.cpp; this passes its steps on.
namespace box_office {

void start() {
    modes::Begin("box_office");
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
