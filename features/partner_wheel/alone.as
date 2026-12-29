// Mario's partner goes to rest: what the game does for a change of partners (party::ui_party_change), without a new one.

namespace partner_wheel {

void Rest() {
    player::EventOn(player::EVENT_PARTY_CHANGE);
    player::DisableCallParty(true);
    player::SetFixedSlitMode(true);
    player::EnableSilhouette();
    if (!player::IsYoshiRide()) {
        party::ForceCancelAction();
    }
    party::CancelDamage();
    party::Handle partner = party::GetFollowingPartyHandle();
    if (partner.IsValid()) {
        party::StopHammerHitScript(partner);
    }
    if (player::IsBusyPartyHello()) {
        player::CancelPartyHello();
    }
    if (!partner.IsValid() || !chr::IsShow(chr::Handle(partner)) || player::IsBackGround()) {
        Leave();
    } else {
        sys::SetSystemFlag_Event(true);
        run_ctrl(as::AS_RUNCTRL_PARTY);
        sys::SetSystemFlag(sys::ITEMGET, true);
        snd::PauseWorldIn(0.0f, 1.0f, snd::GetDefineFloat("SND_FADE_MENU_OUT"));
        if (player::IsYoshiRide()) {
            party::CancelAction();
        }
        player::StopWaitKeepUI("partner_wheel_rest");
        party::VivianTailOff();
        next_frame();
        party::Stop(false);
        wait(Bye());  // (the game's own way for him to step behind Mario)
        Leave();
        player::Restart("partner_wheel_rest", true);
        sys::SetSystemFlag(sys::ITEMGET, false);
        sys::SetSystemFlag_Event(false);
        snd::ResumeWorldOut(snd::GetDefineFloat("SND_FADE_MENU_OUT"));
    }
    player::DisableCallParty(false);
    player::SetFixedSlitMode(false);
    player::EventOff(player::EVENT_PARTY_CHANGE);
}

void Leave() {
    party::Handle partner = party::GetFollowingPartyHandle();
    if (partner.IsValid()) {
        party::Delete(partner);
    }
}

}
