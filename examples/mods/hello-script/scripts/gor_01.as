// Runs each time Mario comes into gor_01, in the language of the game's own scripts.
void main() {
    // Until he stands there and can walk.
    for (int i = 0; i < 60; i++) {
        next_frame();
    }
    player::StopWait("hello_script");
    msg::Print("HELLO_SCRIPT_LINE");
    player::Restart("hello_script");
}
