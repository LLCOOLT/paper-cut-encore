// A figure in front of Mario to look at: modes::Get("figure.model") is the game's name for the character.
namespace mode_kit_figure {

npc::Handle g_Figure;
bool g_IsShown = false;
int g_Next = 0;

void hide() {
    if (g_IsShown) {
        g_IsShown = false;
        if (g_Figure.IsValid()) {
            npc::Delete(g_Figure, true);
        }
    }
}

void show() {
    hide();
    npc::DisposData data;
    string name = "mode_kit_figure_" + (++g_Next);  // (never the one before, which may still be going)
    string id = modes::Get("figure.model");
    data.m_name = name;
    data.m_npc_Id = id;
    math::Vec3 position = player::GetAveragePos();
    position.x = position.x + 7.0f;
    g_Figure = npc::EntryGenerate(data, position);
    npc::WaitIsReady(g_Figure);
    g_IsShown = g_Figure.IsValid();
}

void turn() {
    if (g_IsShown && g_Figure.IsValid()) {
        chr::SetRotY(g_Figure, chr::GetRotY(g_Figure) + 45.0f);
    }
}

/** Mario's own greeting, for this long. */
void greet(int time) {
    chr::ChangeAnime(chr::Handle(player::GetHandle()), "よろしく", 0, false);
    wait_msec(time);
    chr::ChangeAnime(chr::Handle(player::GetHandle()), "静止", 0, false);
}

/** Mario greets, before anybody else comes. The show has the music of the game's own ending. */
void open_show() {
    hide();
    snd::bgm::Pause(snd::GetDefineFloat("SND_FADE_NORMAL"));
    snd::bgm::Play("BGM_SYS_Ending_4", snd::GetDefineFloat("SND_FADE_NORMAL"), 0.0f, 1.0f, 0);
    greet(2200);
}

/** Everybody of modes::Get("figure.cast0"), "figure.cast1" ... comes out together, half to each side of Mario, and bows. */
void close_show() {
    hide();
    array<npc::Handle> everybody;
    math::Vec3 center = player::GetAveragePos();
    for (int i = 0; modes::Get("figure.cast" + i) != ""; i++) {
        npc::DisposData data;
        data.m_name = "mode_kit_figure_" + (++g_Next);
        data.m_npc_Id = modes::Get("figure.cast" + i);
        math::Vec3 position = center;
        float side = i % 2 == 0 ? 1.0f : -1.0f;
        position.x = center.x + side * (6.0f + 4.5f * (i / 2));
        npc::Handle one = npc::EntryGenerate(data, position);
        npc::WaitIsReady(one);
        everybody.insertLast(one);
    }
    wait_msec(600);
    chr::ChangeAnime(chr::Handle(player::GetHandle()), "よろしく", 0, false);
    for (int turn = 0; turn < 36; turn++) {
        for (uint i = 0; i < everybody.length(); i++) {
            if (everybody[i].IsValid()) {
                chr::SetRotY(everybody[i], chr::GetRotY(everybody[i]) + 10.0f);
            }
        }
        next_frame();
    }
    wait_msec(1800);
    chr::ChangeAnime(chr::Handle(player::GetHandle()), "静止", 0, false);
    for (uint i = 0; i < everybody.length(); i++) {
        if (everybody[i].IsValid()) {
            npc::Delete(everybody[i], true);
        }
    }
}

/** The ending's music in place of a battle's; the battle's end brings the room's own back. */
void show_music() {
    snd::bgm::Stop(snd::GetDefineFloat("SND_FADE_NORMAL"));
    wait_msec(400);
    snd::bgm::Play("BGM_SYS_Ending_4", snd::GetDefineFloat("SND_FADE_NORMAL"), 0.0f, 1.0f, 0);
}
void stop_music() {
    snd::bgm::Stop(snd::GetDefineFloat("SND_FADE_NORMAL"));
}

/** The room's own music again. */
void end_music() {
    snd::bgm::Stop(snd::GetDefineFloat("SND_FADE_NORMAL"));
    snd::bgm::ResumePause(snd::GetDefineFloat("SND_FADE_NORMAL"));
}

/** Turns once around, as a bow of someone made of paper. */
void bow() {
    if (g_IsShown && g_Figure.IsValid()) {
        float start = chr::GetRotY(g_Figure);
        for (int i = 1; i <= 36 && g_Figure.IsValid(); i++) {
            chr::SetRotY(g_Figure, start + 10.0f * i);
            next_frame();
        }
        wait_msec(700);
    }
}

}
