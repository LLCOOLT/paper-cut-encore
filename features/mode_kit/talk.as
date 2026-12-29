// Passes on the steps that C++ sets (steps.cpp).
namespace mode_kit {

/** `stop`: the name that Mario has been stopped by. */
void Pass(const string& stop) {
    for (int step = modes::Next(); step != 0; step = modes::Next()) {
        if (step == 1) {
            modes::Choose(msg::Print("MODE_KIT_SCREEN"));
        } else if (step == 2) {
            next_frame();
        } else if (step == 3) {
            player::Restart(stop);
        } else if (step == 4) {
            player::StopWait(stop);
        } else {
            wait(run(modes::GetFunction()));
            modes::Choose(0);
        }
    }
}

/** In a mode, where framework/run.as has stopped Mario. */
void mode() {
    Pass("mode");
}

/** Outside of one. */
void main() {
    player::StopWait("mode_kit");
    player::AutoRestart("mode_kit");
    Pass("mode_kit");
}

}
