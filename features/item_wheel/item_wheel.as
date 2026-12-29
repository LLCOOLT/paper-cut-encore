// Asks who gets the item, as the pause menu does.
namespace item_wheel {

void main() {
    player::StopWait("item_wheel");
    player::AutoRestart("item_wheel");
    ui::hud::UseItemOpen(GetItem());
    ui::hud::UseItemWait();
    if (ui::hud::UseItemGetResult() == ui::hud::UseItemResult_Decide) {
        TakeItem();
    }
    ui::hud::UseItemClose();
    ui::hud::UseItemWait();
}

}
