// The parts of people.cpp that wait: somebody comes to the map, a talk, a fight after it.
namespace people {

/** Puts the person GetName() on the map. */
void Enter() {
    npc::DisposData data;
    string name = GetName();
    string id = GetKind();
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_enemy = IsEnemy();
    float scale = GetPlace(4);
    bool isDark = IsDark();
    math::Vec3 tint(GetTint(0), GetTint(1), GetTint(2));
    float tintStrength = GetTint(3);
    npc::Handle person = npc::EntryGenerate(data, math::Vec3(GetPlace(0), GetPlace(1), GetPlace(2)), GetPlace(3));
    while (people::IsComing(person)) {
        next_frame();
    }
    if (!people::IsThere(person)) {
        return;  // Mario has left the map
    }
    chr::Handle character = person;
    if (scale != 1.0f) {
        chr::SetScale(character, math::Vec3(scale, scale, scale));
    }
    if (isDark) {
        // Six parts of ten a dark violet, so that the face stays visible.
        math::Vec3 color(0.10f, 0.03f, 0.18f);
        chr::SetAlbedoAndEmission(character, color, 0.6f, 0.0f);
    }
    if (tintStrength > 0.0f) {
        chr::SetAlbedoAndEmission(character, tint, tintStrength, 0.0f);
    }
    if (IsEnemy()) {
        SetReady(person);
    } else {
        npc::SwitchTalk(person, "people::Talk");
    }
}

/** Gives somebody of the game's own our talk. */
void TakeOver() {
    npc::SwitchTalk(npc::GetHandle(GetName()), "people::Talk");
    SetSwitched();
}

/** An enemy that nobody sees, where Mario stands: the game begins a battle by one. */
void Battle() {
    npc::DisposData data;
    string name = "people_enemy";
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    npc::Handle enemy = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(enemy);
    bool isWon = false;
    if (BeginFight(enemy)) {
        btl::Start(enemy, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
        isWon = btl::GetResult() == btl::BATTLERESULT_WIN;
    }
    npc::Delete(enemy, true);
    EndFight(isWon);
}

void Say(chr::Handle person) {
    while (pages::Show()) {
        pages::Choose(msg::Print(person, "PAGES_PAGE"));
    }
}

void Talk() {
    npc::Handle me = npc::GetHandle("me");
    chr::Handle person = me;
    player::StopWait("people");
    player::AutoRestart("people");
    Open(me);
    Say(person);
    if (HasFight()) {
        Battle();
        Say(person);
    }
    string given = TakeHandedOver();
    if (given != "") {
        // (held up and shown, as the game does it)
        item::Handle gift = item::Entry("people_gift", given, chr::GetPos(chr::Handle(player::GetHandle())));
        item::WaitIsReady(gift);
        item::GetItemManual(gift);
        item::WaitEvent(gift);
    }
    OpenAfter();
    Say(person);
    string usual = GetUsualTalk();
    if (usual != "") {
        // It stops Mario and lets him go again by itself, and has the same "me".
        player::Restart("people");
        wait(run(GetUsualScript(), usual));
    }
    if (IsDismissed()) {
        // Not deleted: this talk belongs to him.
        npc::DisableTalk(me);
        chr::Hide(person);
    }
}

}
