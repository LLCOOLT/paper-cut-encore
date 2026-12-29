// For the test: goes to another map, changes what no save holds, and falls on the way.
namespace wanderer {

void start() {
    mode::Log("nowhere " + mode::GoTo("no_such_map", "") + mode::GoTo("hei_00", "no_such_entrance"));
    mode::Log("there " + mode::GoTo("hei_00", "") + " " + pouch::GetMapName());
    mode::Log("on " + mode::GoTo("hei_01", ""));
    sys::SetFieldTimeStepScale(0.5f);
    pouch::RemoveParty(1);
    player::GameOver();
    wait_frame(600);
    mode::Log("the game goes on, which it should not");
}

}
