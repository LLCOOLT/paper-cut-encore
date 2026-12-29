// A short boss rush, for the tests and as the example of docs/FEATURES.md. mode::Fight chooses a battle; the framework keeps the player's file and puts it back.
namespace short_rush {

array<string> BOSSES = {
    "tik_gesso",        // Blooper
    "gon_11_01_off_1",  // Hooktail
    "mri_mb"            // Magnus von Grapple
};
uint g_Beaten;
bool g_IsLost;

void start() {
    g_Beaten = 0;
    g_IsLost = false;
    pouch::RecoveryMario(false);
    pouch::RecoveryPartyAll();
}

void battle() {
    if (g_Beaten < BOSSES.length()) {
        mode::SetStarPoints(0);  // a new level would fill up the HP
        mode::Fight(BOSSES[g_Beaten]);
    }
}

void win() {
    g_Beaten++;
}

void lose() {
    g_IsLost = true;
}

void leave() {
    string text;
    ::sprint(text, msg::GetText(g_IsLost ? "SHORT_RUSH_LOST" : "SHORT_RUSH_WON"), "" + g_Beaten, "" + BOSSES.length(), "" + pouch::GetHP());
    mode::SetText("SHORT_RUSH_RESULT", text);
    mode::Log("result: " + g_Beaten + " of " + BOSSES.length() + ", HP " + pouch::GetHP() + (g_IsLost ? ", lost" : ", won"));
    msg::Print("SHORT_RUSH_RESULT");
}

}
