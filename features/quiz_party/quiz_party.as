// Quiz party: Thwomp's Quiz Show for one to four players. What it does is in quiz_party.cpp; this waits for it, and has the
// Thwomp stand beside Mario while the show lasts (modes::Get("quiz.host") is "on").
namespace quiz_party {

void start() {
    modes::Begin("quiz_party");
    wait(run("mode_kit::mode"));
}

/** Up and down again, and the ground shakes. */
void stomp(chr::Handle thwomp, const math::Vec3& place, float height) {
    const int FRAMES = 8;
    for (int i = 1; i <= FRAMES; i++) {
        float way = 1.0f - float(i) / FRAMES;
        chr::SetPos(thwomp, math::Vec3(place.x, place.y + height * (1.0f - (1.0f - way) * (1.0f - way)), place.z));
        next_frame();
    }
    snd::se::Play("", "SE_EVT_hei_DSN_Start_Quake");
    cam::StartShake_Msec(0.3f, 0.6f, 300.0f);
}

void host() {
    math::Vec3 place = math::Vec3(modes::GetNumber("quiz.x"), modes::GetNumber("quiz.y"), modes::GetNumber("quiz.z"));
    float scale = modes::GetNumber("quiz.scale");
    mobj::Handle thwomp = mobj::Entry("quiz_party_thwomp", "Mobj_DSN", math::Vec3(place.x, place.y + 60.0f * scale, place.z));
    mobj::WaitIsReady(thwomp);
    chr::SetScale(thwomp, math::Vec3(scale, scale, scale));
    chr::ChangeAnime(thwomp, "C1_NormalEyes", 0);
    string stomps = "";
    while (modes::Get("quiz.host") == "on") {
        string now = modes::Get("quiz.stomp");
        if (now != stomps) {
            stomp(thwomp, place, (stomps == "" ? 60.0f : 6.0f) * scale);
            stomps = now;
        }
        next_frame();
    }
    mobj::Delete(thwomp, true);
}

}
