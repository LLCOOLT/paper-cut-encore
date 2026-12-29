// Peach's mail, received in another room than its own: the jingle, Mario holding the letter up, and the letter. What the
// partner says about it is the mail's own room's text, which isn't loaded here.
namespace helper {
namespace stop {
import void EventStopWait(const string &in) from "helper_stop";
import void EnableCameraRestart(int, int) from "helper_stop";
import void Restart() from "helper_stop";
}
}
namespace mail {
import void peach_mail_received_bikkuri() from "evt_mail";
import void mail_received_wait_push_button(bool, bool) from "evt_mail";
import void peach_mail_received_start_read(string, bool, bool) from "evt_mail";
import void mail_received_end() from "evt_mail";
}

namespace owed_scenes {

void Mail() {
    helper::stop::EventStopWait("owed_mail");
    mail::peach_mail_received_bikkuri();
    mail::mail_received_wait_push_button(true, false);
    mail::peach_mail_received_start_read(owed::GetLetter(), true, true);
    mail::mail_received_end();
    pouch::ReceiveMail(owed::GetMail());
    pouch::OpenMail(owed::GetMail());
    snd::bgm::ResumePause(snd::GetDefineFloat("SND_FADE_NORMAL"));
    helper::stop::EnableCameraRestart(500, math::MOVE_TYPE_SIN);
    helper::stop::Restart();
    owed::Done();
}

}
