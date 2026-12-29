// The lines of the linked games' bosses, said in the battle's own message window (linked_fights.cpp).
namespace linked_fights {

void Say() {
    if (GetSpeaker() < 0) {
        msg::pm2::Print("LINKED_FIGHT_LINE");  // nobody's: the Star Spirits' words
    } else {
        msg::pm2::PrintBattle(GetSpeaker(), "LINKED_FIGHT_LINE");
    }
}

}
