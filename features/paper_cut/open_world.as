// For the open world (world_open_scenes.cpp).

namespace open_world {

/** What party::RemoveExParty does. */
void FranklyGoes() {
    pouch::RemoveExPartyFromEventList(party::EXPARTY_FRANKLI);
    party::Handle guest = party::GetExPartyHandle();
    if (guest.IsValid()) {
        party::Delete(guest);
    }
}

/** An Archipelago slot's hidden blocks and floor panels, each marked where it is until it is found (world_slot.cpp). */
void ShowThings(const string &in kind, bool isPanel, float size) {
    int count = 0;
    mobj::HandleList things;
    for (auto it = things.begin(); !(it == things.end()); it.opPreInc()) {
        mobj::Handle thing = it.GetHandle();
        chr::Handle body = chr::Handle(thing);
        if (chr::GetID(body).findFirst(kind, 0) != 0 || mobj::CheckFlag(thing) || (!isPanel && chr::GetPrivWork(body, 0).getInt() == 1)) {
            continue;
        }
        math::Vec3 place = chr::GetPos(body);
        if (place.get_y() > -1000.0f && place.Length() > 0.01f) {
            eft::Entry("Eff_CMN_GEN_Starstone_Kirakira_Rise", place, size, math::Vec3Static::Zero());
            count++;
        }
    }
    SayMark(isPanel, count);
}
void ShowBlocks() { ShowThings("隠→", false, 1.0f); }
void ShowPanels() { ShowThings("クルリン床", true, CanFlip() ? 1.0f : 0.5f); }

/** Grubba's bribe: whoever has the office can be talked to, across the desk as well. */
void PutAtDesk(const string &in name, const string &in talk) {
    npc::Handle person = npc::GetHandle(name);
    if (person.IsValid()) {
        npc::SwitchTalk(person, talk);
    }
    cases::EntryAccess("pce_bribe", "机越し契約", talk, chr::ActionBalloonType_talk, hit::HIT_PLACE_FRONT);
}
void PutGrubba() {
    npc::Handle grubba = npc::GetHandle("ガンス");
    if (grubba.IsValid()) {
        chr::SetPos(chr::Handle(grubba), GetDeskPlace());
        chr::Look(chr::Handle(grubba), chr::LOOK_LEFT, true);
        chr::Show(chr::Handle(grubba));
    }
    PutAtDesk("ガンス", "open_world::TalkGrubba");
}
void PutJolene() { PutAtDesk("キノシコワ", "open_world::TalkJolene"); }
void TalkGrubba() { TalkBribe(0); }
void TalkJolene() { TalkBribe(1); }

/** Merluvlee's table asks for the shuffled world first (world_readings.cpp). */
void PutCards() {
    cases::Cancel("uranaisi_table_talk", "");
    cases::EntryAccess("pce_readings", "BB_Uranai", "open_world::TalkCards", chr::BalloonDir_Right, hit::HIT_PLACE_FRONT);
}
void TalkCards() { AskCards(); }

}
