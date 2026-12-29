// What Bonetail leaves: six Shine Sprites, each held up and shown as the game does with every one.
namespace legend_hoard {

void Give() {
    for (int i = 0; i < 6; i++) {
        item::Handle shine = item::Entry("legend_hoard_" + string(i), "ITEM_KEY_POWERUP", chr::GetPos(chr::Handle(player::GetHandle())));
        item::WaitIsReady(shine);
        item::GetItemManual(shine);
        item::WaitEvent(shine);
        wait_frame(10.0f);
    }
}

}
