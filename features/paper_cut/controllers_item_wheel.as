// Uses the item that was chosen on the wheel, in the game's own window. Who gets it is known already.
namespace controllers_item_wheel {

void main() {
    player::StopWait("paper_cut_items");
    player::AutoRestart("paper_cut_items");
    ui::hud::UseItemOpen(paper_cut_items::GetItem());
    paper_cut_items::Choose();
    ui::hud::UseItemWait();
    if (ui::hud::UseItemGetResult() == ui::hud::UseItemResult_Decide) {
        paper_cut_items::TakeItem();
    }
    ui::hud::UseItemClose();
    ui::hud::UseItemWait();
}

}
