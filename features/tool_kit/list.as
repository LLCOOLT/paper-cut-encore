// Shows the lists of the tools one after the other, in the game's message window with its list.
namespace tools {

void main() {
    player::StopWait("tools");
    player::AutoRestart("tools");
    while (ShowList()) {
        ChooseRow(msg::Print("TOOL_KIT_LIST"));
    }
}

}
