// A mail in the original's way (original_comforts.cpp): the Mailbox SP rings in Mario's hand, and he stands until it is answered.
namespace original_mail {

void Ring() {
    player::EventOn(player::EVENT_EVENT);
    ui::hud::WinOpenDisable();
    chr::Handle mario = chr::Handle(player::GetHandle());
    snd::VoiceHandle tune = chr::PlaySE(mario, "BGM_EVT_Incoming_Call_2", 1.0f);
    chr::PlaySE(mario, "SE_MAR_Mail_Vibration_First", 1.0f);
    chr::ChangeAnime(mario, "メールバウンド", 0, false);
    math::Vec3 at = chr::GetPos(mario);
    at.set_y(at.get_y() + chr::GetHitHeight(mario) + 0.3f);
    at = cam::GetScreenPos(at);
    at.set_x(at.get_x() * float(cam::M_UI_RENDER_WIDTH) * 0.5f);
    at.set_y(at.get_y() * float(cam::M_UI_RENDER_HEIGHT) * 0.5f);
    as_u64 balloon = ui::model::Create("Info_Access", false);
    ui::model::SetPos(balloon, at);
    ui::model::SetText(balloon, "Txt_Action", "ActionBalloon_mail_open");
    ui::model::SetText(balloon, "Txt_Key", "Balloon_A");
    ui::model::ChangeAnime(balloon, "Info_Access_Size_Default", 0, false);
    ui::model::ChangeAnime(balloon, "Info_Access_Type_A_S", 1, false);
    ui::model::ChangeAnime(balloon, "Info_Access_In_Mail", 2, false);
    while (!hid::IsTrigA()) {
        next_frame();
    }
    snd::se::Stop(tune, 0.0f);
    ui::model::ChangeAnime(balloon, "Info_Access_Out", 2, false);
    ui::model::WaitAnimeEnd(balloon, 2);
    ui::model::Close(balloon);
    snd::se::Play("", "SE_CMN_Mail_Reception1", 0.0f, 0.0f, 1.0f);
    chr::ChangeAnime(mario, "メールを開く", 0, false);
    chr::WaitAnimeEnd(mario, 0);
    chr::ChangeAnime(mario, "静止", 0, false);
    ui::hud::WinOpenEnable();
    player::EventOff(player::EVENT_EVENT);
}
}
