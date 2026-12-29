// Shows the open pages one after the other, in the game's message window with its list.
namespace shared {

void main() {
    player::StopWait("shared");
    player::AutoRestart("shared");
    title();
}

/** The same on the title screen, where nobody has to stand still. */
void title() {
    while (ShowPage()) {
        ChooseRow(msg::Print("SHARED_PAGE"));
    }
}

}
