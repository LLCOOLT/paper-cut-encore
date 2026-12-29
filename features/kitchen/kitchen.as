// Zess T. cooks a dish that was chosen from the book: she takes the ingredients, stands at the stove and hands the dish over,
// all with the functions of her own part of Rogueport (kitchen.cpp finds them).
namespace helper {
namespace stop {
import void EventStopWait(const string &in) from "helper_stop";
import void CancelPartyStopMove() from "helper_stop";
import void CancelLookFront() from "helper_stop";
import void WaitStop(bool, bool) from "helper_stop";
import void Restart() from "helper_stop";
}
}

namespace kitchen {

void Cook() {
    // The A that said yes may have made Mario jump, and nobody is stopped in the air.
    for (int i = 0; i < 3 || !IsMarioStanding(); i++) {
        next_frame();
    }
    helper::stop::EventStopWait("kitchen_book");
    helper::stop::CancelPartyStopMove();
    helper::stop::CancelLookFront();
    helper::stop::WaitStop(true, true);
    PlayStanding();
    PlayCooking();
    helper::stop::Restart();
}

}
