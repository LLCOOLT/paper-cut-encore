// Shows the notices of the adventure options one after another.
namespace adventure_notice {

void main() {
    player::StopWait("adventure_notice");
    player::AutoRestart("adventure_notice");
    while (adventure::TakeNotice()) {
        msg::Print("ADVENTURE_CORE_NOTICE");
    }
}

}
