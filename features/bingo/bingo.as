// Bingo: a card of 25 goals for the adventure, the same for everyone who has its code. What it does is in bingo.cpp; this passes its steps on.
namespace bingo {

void start() {
    modes::Begin("bingo");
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
