// Chapter select: a chapter of the story once more, against the clock. What it does is in chapter_select.cpp; this passes its steps on.
namespace chapter_select {

void start() {
    modes::Begin("chapter_select");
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
