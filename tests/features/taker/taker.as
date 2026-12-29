// For the test: spoils the player's file, saves, and loses a battle that does not exist. All of it has to be undone.
namespace taker {

void start() {
    pouch::SetCoin(999);
    pouch::SetHP(1);
    pouch::SetFP(0);
    pouch::RemoveItem("ITEM_USE_KINOKO");
    pouch::AddKeepItem("ITEM_USE_FIRE_FLOWER");
    pouch::JoinParty(5);
    pouch::RemoveParty(1);
    pouch::SetStarPiece(50);
    pouch::ReceiveMail("mail_test");
    msg::SetReadFlag("TAKER_TITLE");
    sw::gswf flag("GSWF_TAKER");
    flag.v = true;
    sw::gsw number("GSW_TAKER");
    number.v = 7;
    mode::Log("coins " + pouch::GetCoin() + ", title " + msg::GetText("TAKER_TITLE"));
    save::Save();
}

void battle() {
    mode::Fight("gor_no_such_battle");
}

void lose() {
    mode::Log("lost, as it should be");
}

}
