// A run down the Pit of 100 Trials for two to four players. The Pit is the game's own; pit_together.cpp counts and keeps the best.
namespace pit_together {

bool g_IsAlone;
bool g_HasBegun;

void start() {
    g_HasBegun = false;
    g_IsAlone = GetPlayers() < 2;
    if (g_IsAlone) {
        msg::Print("PIT_TOGETHER_ALONE");
        mode::End(false);
        return;
    }
    SetIntro();
    msg::Print("PIT_TOGETHER_INTRO");
    Reset();
    // The pipe from below Rogueport; where it is called something else here, the map's first entrance.
    if (!mode::GoTo("jon_00", "dokan_2") && !mode::GoTo("jon_00", "")) {
        mode::End(false);
        return;
    }
    Begin();
    g_HasBegun = true;
}

void play() {
    while (IsInPit()) {
        next_frame();
    }
    mode::End(IsAtBottom());
}

void leave() {
    if (g_HasBegun) {
        Finish();
        msg::Print("PIT_TOGETHER_RESULT");
    }
}

}
