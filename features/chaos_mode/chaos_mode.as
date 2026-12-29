// What needs the game's own script functions: a coin that falls, and a blast beside Mario.
namespace chaos_mode {

void chaos_coin() { run("chaos_mode::DropCoin"); }

// An event can't wait, but an item takes a moment to come.
void DropCoin() {
    const math::Vec3 beside(float(util::Randi(161) - 80) * 0.1f, 16.0f, float(util::Randi(81) - 40) * 0.1f);
    item::Handle coin = item::EntryDrop("chaos_coin", "ITEM_USE_COIN", chr::GetPos(player::GetHandle()) + beside);
    if (coin.IsValid()) {
        item::GotoFallState(coin);
    }
}

void chaos_blast() {
    const math::Vec3 place = chr::GetPos(player::GetHandle());
    snd::se::PlayPos("", "SE_BOMB_Explosion", place, 0, 0, 1.0f);
    eft::Entry("Eff_chBOMB_GEN_Explosion_L1", place, 1.0f, math::Vec3());
}

}
