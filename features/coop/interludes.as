// The characters of the players 2 to 4 while Peach or Bowser is played. interludes.cpp moves them.
namespace coop {

/** Puts one figure where Peach or Bowser stands and hands it over. interludes.cpp runs this for each. */
void MakeInterludeFigure() {
    int player = GetInterludePlayer();
    int look = GetInterludeLook();
    npc::DisposData data;
    string name = "coop_interlude_" + player;
    string id = "ピーチ姫";
    if (look == 1) {
        id = "NPCクリボー";
    } else if (look == 2) {
        id = "ノコノコ";
    } else if (look == 3) {
        id = "NPCカメック";
    } else if (look == 4) {
        id = "NPCボム兵";
    }
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle figure = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(figure);
    if (figure.IsValid()) {
        // Nobody bumps into them or talks to them.
        chr::DisableHit(figure);
        chr::DisableAccess(figure);
    }
    TakeInterludeFigure(player, figure);
}

}
