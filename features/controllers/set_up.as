// Asks for every button of a controller in turn. The keyboard answers the messages.
namespace controllers {

void main() {
    player::StopWait("controllers");
    player::AutoRestart("controllers");
    msg::Print("CONTROLLERS_SET_UP_START");
    msg::Print("CONTROLLERS_SET_UP_BUTTONS");
    msg::Print("CONTROLLERS_SET_UP_STICKS");
    BeginSetUp();
    while (!UpdateSetUp()) {
        next_frame();
    }
    msg::Print(EndSetUp() ? "CONTROLLERS_SET_UP_DONE" : "CONTROLLERS_SET_UP_NOTHING");
}

}
