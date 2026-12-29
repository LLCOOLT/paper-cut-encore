// Shows the three badges until one is taken.
namespace badge_draft {

void main() {
    player::StopWait("badge_draft");
    player::AutoRestart("badge_draft");
    while (ShowBadges()) {
        ShowBadge(msg::Print("BADGE_DRAFT_LIST"));
        Answer(msg::Print("BADGE_DRAFT_ONE"));
    }
}

}
