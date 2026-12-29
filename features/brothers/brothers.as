// Luigi's figure on the field. brothers.cpp moves it.
namespace brothers {

/** Puts the figure where Mario stands and hands it over. brothers.cpp runs this once for each map. */
void MakeFigure() {
    npc::DisposData data;
    string name = "brothers_luigi";
    string id = "ルイージ";
    data.m_name = name;
    data.m_npc_Id = id;
    npc::Handle figure = npc::EntryGenerate(data, player::GetAveragePos());
    npc::WaitIsReady(figure);
    if (figure.IsValid()) {
        // Nobody bumps into him or talks to him.
        chr::DisableHit(figure);
        chr::DisableAccess(figure);
        TakeFigure(figure);
    }
}

}
