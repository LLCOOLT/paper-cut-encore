// Says the chat line by line over the dark screen of the night.
namespace inn_chats {

void say_inn_chat() { run("inn_chats::Talk"); }

void Talk() {
    // The night's own fade covers the messages too. This one is as dark but lies under them, as in the game's own scenes
    // that talk in the dark.
    fade::Run(fade::CH_Field, "black_out_2d", fade::FADE_TIME_IMMEDIATE);
    while (NextLine()) {
        msg::pm2::IndexSet5();
        msg::pm2::DisableVoice();
        msg::pm2::Print("INN_CHATS_LINE");
    }
}

}
