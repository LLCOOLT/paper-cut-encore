// Shows the pages of the list one after the other.
namespace list_window {

void main() {
    player::StopWait("list_window");
    player::AutoRestart("list_window");
    while (ShowPage()) {
        ChooseRow(msg::Print("LIST_WINDOW_TEXT"));
    }
}

}
