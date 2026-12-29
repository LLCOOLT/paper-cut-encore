// Luigi's partners in Rogueport (luigi_join.cpp has who, where and the words).
namespace luigi_join {

/** Puts the one on the map who waits there after his time beside Luigi. */
void Enter() {
    npc::DisposData data;
    string name = GetWaitingName();
    string id = GetWaitingKind();
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle person = npc::EntryGenerate(data, GetWaitingPlace(), 270.0f);
    while (IsComing(person)) {
        next_frame();
    }
    if (IsThere(person)) {
        npc::SwitchTalk(person, "luigi_join::Talk");
        chr::SetHelpLabel(chr::Handle(person), GetTattle(person));
    }
}

/** His line of before; what follows comes after everybody's talk. */
void Talk() {
    npc::Handle me = npc::GetHandle("me");
    player::StopWait("luigi_join_line");
    player::AutoRestart("luigi_join_line");
    msg::pm2::Print(chr::Handle(me), GetLine(me));
}

/** After the talk with one of them or with Luigi. */
void After() {
    int what = GetWhat();
    if (what == 0) {
        return;
    }
    player::StopWait("luigi_join");
    player::AutoRestart("luigi_join");
    chr::Handle me = chr::Handle(GetTalker());
    if (what == 2) {
        msg::pm2::Print(me, "pc_lj_point");
        return;
    }
    while (pages::Show()) {
        pages::Choose(msg::Print(me, "PAGES_PAGE"));
    }
    if (IsYes()) {
        msg::pm2::Print(me, "pc_lj_go");
        msg::CloseAll();  // (his balloon would lie over the window)
        wait_frame(12.0f);
        Join();
        snd::ff::Play("FF_Party_In", 0.0f, 0.0f, 1.0f);
        while (pages::Show()) {
            pages::Choose(msg::Print("PAGES_PAGE"));
        }
    }
}

}
