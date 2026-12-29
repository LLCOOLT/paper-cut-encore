// Doopliss, Beldam and Marilyn say sorry (sorry.cpp has who, where and the words).
namespace sorry {

/** Puts the person GetName() on the map. */
void Enter() {
    npc::DisposData data;
    string name = GetName();
    string id = GetKind();
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle person = npc::EntryGenerate(data, math::Vec3(GetPart(0), GetPart(1), GetPart(2)), GetPart(3));
    while (IsComing(person)) {
        next_frame();
    }
    if (!IsThere(person)) {
        return;  // Mario has left the map
    }
    if (id == "ランペル") {
        chr::ChangeAnime(chr::Handle(person), "S_2", 0, false);
    }
    npc::SwitchTalk(person, "sorry::Talk");
}

/** Doopliss sulks as he did when he was beaten, then gets up for the show. */
void TalkDoopliss(chr::Handle me) {
    if (IsSaid(0)) {
        msg::pm2::Print(me, "pc_sorry_dp_02", "T_2", "S_2");
        return;
    }
    chr::ChangeAnime(me, "D_2", 0, false);
    msg::pm2::Print(me, "pc_sorry_dp_00", "T_4", "D_2");
    chr::ChangeAnime(me, "S_2", 0, false);
    msg::pm2::Print(me, "pc_sorry_dp_01", "T_2", "S_2");
    if (IsVivianThere()) {
        msg::pm2::Print(me, "pc_sorry_dp_viv", "T_2", "S_2");
        msg::pm2::Print(chr::Handle(party::GetFollowingPartyHandle()), "pc_sorry_dp_r_viv");
    }
    SetSaid(0);
}

void TalkBeldam(chr::Handle me) {
    if (IsSaid(1)) {
        msg::pm2::Print(me, "pc_sorry_bd_02");
        return;
    }
    msg::pm2::Print(me, "pc_sorry_bd_00");
    msg::pm2::Print(me, "pc_sorry_bd_01");
    if (IsVivianThere()) {
        msg::pm2::Print(me, "pc_sorry_bd_viv");
        msg::pm2::Print(chr::Handle(party::GetFollowingPartyHandle()), "pc_sorry_bd_r_viv");
    }
    SetSaid(1);
}

void TalkMarilyn(chr::Handle me) {
    if (IsSaid(2)) {
        msg::pm2::Print(me, "pc_sorry_mr_02");
        return;
    }
    msg::pm2::Print(me, "pc_sorry_mr_00");
    if (IsVivianThere()) {
        msg::pm2::Print(chr::Handle(party::GetFollowingPartyHandle()), "pc_sorry_mr_r_viv");
    }
    SetSaid(2);
}

void Talk() {
    npc::Handle me = npc::GetHandle("me");
    chr::Handle person = me;
    player::StopWait("sorry");
    player::AutoRestart("sorry");
    int who = Begin(me);
    if (who == 0) {
        TalkDoopliss(person);
    } else if (who == 1) {
        TalkBeldam(person);
    } else if (who == 2) {
        TalkMarilyn(person);
    }
}

}
