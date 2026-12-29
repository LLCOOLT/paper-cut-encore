// While this player sees another one's scene, Mario stands (online_scene.cpp).

namespace online_scene {

void Watch() {
    player::StopWait("online_scene");
    player::AutoRestart("online_scene");
    while (IsWatching()) {
        wait_frame(1.0f);
    }
}

}
