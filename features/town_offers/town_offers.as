// The quiz Thwomp of Shhwonk Fortress is a statue of the room once his quiz is won, and the game gives him no talk any more.
namespace town_offers {

void LetThwompTalk() {
    cases::EntryAccess("pce_thwomp", "Mobj_DSNStand_1", "town_offers::TalkThwomp", chr::ActionBalloonType_talk, hit::HIT_PLACE_ACCESS_RANGE);
    chr::EnableAccess(chr::Handle(mobj::GetHandle("Mobj_DSNStand_1")));
}

void SilenceThwomp() {
    cases::Cancel("pce_thwomp", "");
    chr::DisableAccess(chr::Handle(mobj::GetHandle("Mobj_DSNStand_1")));
}

void TalkThwomp() {
    EndThwompTalk();
}

}
