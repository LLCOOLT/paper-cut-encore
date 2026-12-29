// Shows the pages one after the other, in the game's message window with its list.
namespace pages {

void Run() {
    while (Show()) {
        Choose(msg::Print("PAGES_PAGE"));
    }
}

void main() {
    player::StopWait("pages");
    player::AutoRestart("pages");
    Run();
}

}
