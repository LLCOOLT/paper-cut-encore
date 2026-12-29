// What champion_pass.cpp does to the hall and the rooms of the Glitz Pit.
namespace visits {

/** The guard goes to the side of his door, and the door can be opened. */
void MoveAside(const string& guard, const string& door, float x, float z) {
    npc::Handle handle = npc::GetHandle(guard);
    chr::Handle character = chr::Handle(handle);
    math::Vec3 place = chr::GetPos(character) + math::Vec3(x, 0.0f, z);
    chr::SetPos(character, place);
    npc::SetOriginalPos(handle, place);
    chr::EnableAccess(chr::Handle(mobj::GetHandle(door)));
}

void OpenDoors() {
    if (IsGuardWanted(2)) {
        MoveAside("ガードマン１", "Mobj_DoorColiseumPlayer_4", 0.0f, 6.0f);
    }
    if (IsGuardWanted(1)) {
        MoveAside("ガードマン３", "Mobj_DoorColiseumPlayer_3", 0.0f, 6.0f);
    }
    if (IsGuardWanted(0)) {
        MoveAside("ガードマン６", "Mobj_DoorColiseumChampion_1", 6.0f, 0.0f);
    }
    // The office, whose way in the game shuts as well.
    MoveAside("ガードマン４", "Mobj_DoorColiseumChampion_2", 6.0f, 0.0f);
    cases::Uncancel("s_bero_5", "");
}

/** The terminal books matches: in the room of a league Mario isn't in, its announcer sends him away. */
void ShutTerminal() {
    SilenceTerminal();
    cases::Cancel("match_make_default", "");
    cases::EntryAccess("pce_terminal", "Mobj_GBAG", "visits::RefuseMatch", chr::ActionBalloonType_access, hit::HIT_PLACE_ACCESS_RANGE);
}

void RefuseMatch() {
    // (the game's own helpers for this are only loaded with the scripts that import them)
    player::StopWait("visits_terminal");
    player::AutoRestart("visits_terminal");
    chr::Handle mario = chr::Handle(player::GetHandle());
    math::Vec3 place = chr::GetPos(chr::Handle(mobj::GetHandle("Mobj_GBAG"))) + math::Vec3(0.0f, 0.0f, 1.5f);
    if (math::Vec3Static::XZ_DistanceSquared(chr::GetPos(mario), place) > 0.25f) {
        chr::WalkTo(mario, place);
    }
    chr::Look(mario, chr::LOOK_RIGHT_BACK, false);
    chr::WaitPeraEnd(mario);
    chr::ChangeAnime(mario, "スイッチを押す", 0, false);
    chr::WaitAnimeEnd(mario, 0);
    chr::PlaySE(chr::Handle(mobj::GetHandle("Mobj_GBAG")), "SE_EVT_tou_Monitor_Switch", 1.0f);
    wait_msec(200.0f);
    chr::ChangeAnime(mario, "静止", 0, false);
    chr::PlaySE(chr::Handle(mobj::GetHandle("Mobj_GBAG")), "SE_EVT_tou_Monitor_StartUp", 1.0f);
    msg::pm2::Print(IsSignedUp() ? "VISITS_TERMINAL_LEAGUE" : "VISITS_TERMINAL_SIGN_UP");
}

}
