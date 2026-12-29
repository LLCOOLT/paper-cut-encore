// The grand tour: goes to a map, fights there, and goes on to the next.
namespace grand_tour {

array<string> MAPS = {"tik_01", "hei_00"};
array<string> ENTRANCES = {"", ""};  // the map's first
array<string> BATTLES = {"tik_gesso", "gon_11_01_off_1"};
uint g_Stop;
bool g_IsLost;

void start() {
    g_Stop = 0;
    g_IsLost = false;
    pouch::RecoveryMario(false);
}

void battle() {
    if (g_Stop < MAPS.length() && mode::GoTo(MAPS[g_Stop], ENTRANCES[g_Stop])) {
        mode::SetStarPoints(0);
        mode::Fight(BATTLES[g_Stop]);
    }
}

void win() {
    g_Stop++;
}

void lose() {
    g_IsLost = true;
}

void leave() {
    msg::Print(g_IsLost ? "GRAND_TOUR_LOST" : "GRAND_TOUR_WON");
}

}
