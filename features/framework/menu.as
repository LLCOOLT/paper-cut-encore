// Shows the pages of the menu one after the other, in the game's message window with its list.
namespace menu {

void main() {
    player::StopWait("menu");
    player::AutoRestart("menu");
    while (ShowPage()) {
        string speaker = GetSpeaker();
        if (speaker == "") {
            ChooseRow(msg::Print("FRAMEWORK_MENU"));
        } else {
            chr::Handle npc = speaker == "party" ? chr::Handle(party::GetFollowingPartyHandle()) : chr::Handle(npc::GetHandle(speaker));
            ChooseRow(msg::Print(npc, "FRAMEWORK_MENU"));
        }
    }
}

}
