// The Paper Tower. What it does is in tower.cpp; this passes its steps on.
namespace paper_tower {

void start() {
    modes::Begin("paper_tower");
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

/** The floors have no enemies. */
void clear() {
    array<npc::Handle> enemies;
    for (int i = 0;; i++) {
        npc::Handle enemy = tower::GetEnemy(i);
        if (!enemy.IsValid()) {
            break;
        }
        enemies.insertLast(enemy);
    }
    for (uint i = 0; i < enemies.length(); i++) {
        npc::Delete(enemies[i], true);
    }
}

}
