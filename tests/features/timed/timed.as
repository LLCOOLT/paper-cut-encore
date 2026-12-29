// For the test: a mode without a chosen battle, that is lost by its time limit on another map.
namespace timed {

void start() {
    mode::Log("there " + mode::GoTo("hei_00", ""));
    mode::SetTimeLimit(6);
}

void play() {
    mode::Log("left at first " + (mode::GetTimeLeft() > 5) + ", stopped " + player::IsStop());
    for (;;) {
        next_frame();
    }
}

void win() {
    mode::Log("win");
}

void lose() {
    mode::Log("lose, on " + pouch::GetMapName() + ", after 6 seconds " + (mode::GetTime() >= 6));
}

}
