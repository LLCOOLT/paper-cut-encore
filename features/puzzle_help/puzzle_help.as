// What the partner does in a puzzle's room (puzzle_help.cpp): the floors of the X-Naut Fortress, and the Riddle Tower's bones.
namespace puzzle_help {

/** Mario stands still while the room shows something with a function of its own script. */
void Wait() {
    player::StopWait("puzzle_help");
    player::AutoRestart("puzzle_help");
    while (IsShowing()) {
        next_frame();
    }
}

/** The safe panels light up for a moment. */
void ShowPanels() {
    player::StopWait("puzzle_help");
    player::AutoRestart("puzzle_help");
    SetPanels("C2", false);
    wait_msec(2500.0);
    SetPanels("C1", false);
}

/** Every panel stays lit: none of them shocks anybody. */
void LightPanels() {
    next_frame();
    SetPanels("C2", true);
}

void SetPanels(const string& anime, bool isAll) {
    for (int i = 1; i <= GetPanelCount(); i++) {
        if (isAll || IsPanelSafe(i)) {
            chr::ChangeAnime(chr::Handle(mobj::GetHandle(GetPanelName(i))), anime, 0, false);
        }
    }
}

/** The four of the tower are gone, as when Mario comes back after he beat them. */
void HideEnemies() {
    for (int i = 0; i < 4; i++) {
        chr::Handle enemy = npc::GetHandle(GetEnemyName(i));
        if (enemy.IsValid()) {
            chr::Hide(enemy);
            chr::DisableHit(enemy);
        }
    }
}

}
