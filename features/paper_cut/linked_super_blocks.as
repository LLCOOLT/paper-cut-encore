// A Super Block about the world, and the Ultra Stone (linked_super_blocks.cpp).

namespace super_blocks {

/** The block of this room, over the floor as the game's Shine Sprite blocks are. */
void EnterBlock() {
    AddBlock();
}

/** Mario hits it. */
void Hit() {
    mobj::Handle block = mobj::GetHandle("linked_super_block");
    chr::Handle body = chr::Handle(block);
    if (!block.IsValid()) {
        return;
    }
    chr::ChangeAnime(body, "C1_J_Butting", 0, false);
    player::StopWait("linked_super_block");
    player::AutoRestart("linked_super_block");
    chr::WaitAnimeEnd(body, 0);
    chr::ChangeAnime(body, "静止", 0, false);
    BeginPick();
    while (pages::Show()) {
        pages::Choose(msg::Print("PAGES_PAGE"));
    }
    if (IsPicked()) {
        // The block glows and goes, and the one who grows is glad.
        snd::ff::Play("FF_Party_LevelUp", 0.0f, 0.0f, 1.0f);
        eft::Handle glow = eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", chr::GetPos(body), 1.0f, math::Vec3Static::Zero());
        chr::ChangeAnime(body, "C2", 0, false);
        chr::WaitAnimeEnd(body, 0);
        chr::Hide(body);
        chr::DisableHit(body);
        eft::Fade(glow);
        party::Handle partner = party::GetFollowingPartyHandle();
        if (partner.IsValid() && IsPickedOut()) {
            chr::ChangeAnime(chr::Handle(partner), "会話(驚き弱)", 0, false);
            eft::Handle light = eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", chr::GetPos(chr::Handle(partner)), 1.0f,
                                           math::Vec3Static::Zero());
            wait_frame(90.0f);
            eft::Fade(light);
            chr::ChangeAnime(chr::Handle(partner), "静止", 0, false);
        } else {
            wait_frame(60.0f);
        }
        while (pages::Show()) {
            pages::Choose(msg::Print("PAGES_PAGE"));
        }
    }
}

/** The Ultra Stone lies there as the game's items do, until Mario takes it. */
void EnterStone() {
    // (an item that a script enters waits, hidden, until the script says what it does)
    item::Handle stone = item::EntryForEvent("linked_ultra_stone", GetStoneItem(), GetStonePlace());
    if (stone.IsValid()) {
        item::GotoWaitState(stone);
    }
}

/** After it: what it is for. */
void SayWhatFor() {
    player::StopWait("linked_ultra_stone");
    player::AutoRestart("linked_ultra_stone");
    while (pages::Show()) {
        pages::Choose(msg::Print("PAGES_PAGE"));
    }
}

}
