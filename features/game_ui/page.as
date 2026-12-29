// Mario waits while a page of the features stands over the field (list_page.cpp).
namespace game_ui {

void main() {
    player::StopWait("game_ui");
    player::AutoRestart("game_ui");
    BeginPage();
    while (IsPageUp()) {
        next_frame();
    }
}

}
