// Glitz Pit Showdown: a set or a night of versus battles. What a bout is and who is next, versus.cpp knows.
namespace showdown {

/** An enemy that nobody sees, where Mario stands: the game begins a battle by one. */
npc::Handle MakeRival() {
    npc::DisposData data;
    string name = "versus_rival";
    string id = "NPCクリボー";
    data.m_name = name;
    data.m_npc_Id = id;
    data.m_invisible = true;
    return npc::EntryGenerate(data, player::GetAveragePos());
}

/** One bout. A lost one is no end of the mode, as it would be with mode::Fight: the other side has won, that is all. */
void Bout() {
    npc::Handle rival = MakeRival();
    npc::WaitIsReady(rival);
    bool is_won = false;
    if (mode::PrepareBattle(rival, versus::GetBattle())) {
        btl::Start(rival, false, true);
        while (btl::IsBattleNow()) {
            next_frame();
        }
        is_won = btl::GetResult() == btl::BATTLERESULT_WIN;
        versus::EndBout(is_won);
    } else {
        versus::Stop();
    }
    npc::Delete(rival, true);
}

/** The next bout, once it is settled: in a room the host's game says which it is. False: there is none. */
bool WaitForBout() {
    while (!versus::IsBoutKnown()) {
        next_frame();
    }
    return versus::NextBout();
}

/** All bouts of what Begin was asked for, with a word before each and the result at the end. */
void Play() {
    mode::SetFree(false);
    while (WaitForBout()) {
        mode::SetStarPoints(0);
        versus::SetTexts();
        msg::Print("VERSUS_BOUT");
        Bout();
    }
    if (versus::HasResult()) {
        versus::SetTexts();
        msg::Print("VERSUS_RESULT");
    }
}

void play() {
    if (!versus::Begin(true)) {
        msg::Print("VERSUS_ALONE");
        return;
    }
    Play();
}

void leave() {
    versus::End();
}

}
