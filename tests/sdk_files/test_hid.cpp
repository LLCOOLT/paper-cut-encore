#include <math.h>

#include <vector>

#include "check.h"
#include "nn/hid/hid_Vibration.h"
#include "nn/vi/vi_Api.h"
#include "pce/input.h"

namespace hid = nn::hid;

static void TestPads() {
    hid::InitializeNpad();
    const hid::NpadIdType one = hid::NpadId_No1;
    const hid::NpadIdType held = hid::NpadId_Handheld;
    const hid::NpadIdType two = 1;
    const hid::NpadIdType ids[] = {one, held};
    hid::SetSupportedNpadIdType(ids, 2);
    hid::SetSupportedNpadStyleSet(7);
    hid::SetNpadJoyHoldType(hid::NpadJoyHoldType_Horizontal);

    CHECK((hid::GetNpadStyleSet(one) & 7) == 1);
    CHECK((hid::GetNpadStyleSet(held) & 7) == 0);
    CHECK((hid::GetNpadStyleSet(two) & 7) == 0);
    hid::NpadFullKeyState state = {};
    hid::GetNpadState(&state, one);
    CHECK(state.attributes == hid::NpadAttribute_IsConnected && state.buttons == 0);
    const int64_t first = state.samplingNumber;

    pce::input::SetPlayerState(0, {true, pce::input::Style_Pro, pce::input::Button_A | pce::input::Button_Down,
                                   -32767, 40000, 100, -20000});
    hid::GetNpadState(&state, one);
    CHECK(state.samplingNumber > first);
    CHECK(state.analogStickL.x == -32767 && state.analogStickL.y == 32767 && state.analogStickR.y == -20000);
    // A, down, left stick left and up, right stick down.
    CHECK(state.buttons == (1u | 1u << 15 | 1u << 16 | 1u << 17 | 1u << 23));

    pce::input::SetPlayerState(0, {true, pce::input::Style_Handheld, 2, 0, 0, 0, 0});
    CHECK((hid::GetNpadStyleSet(one) & 7) == 0);
    CHECK((hid::GetNpadStyleSet(held) & 7) == 2);
    hid::NpadHandheldState handheld = {};
    hid::GetNpadState(&handheld, held);
    CHECK(handheld.buttons == 2 && (handheld.attributes & hid::NpadAttribute_IsConnected));

    pce::input::SetPlayerState(0, {true, pce::input::Style_JoyPair, 0, 0, 0, 0, 0});
    hid::NpadJoyDualState pair = {};
    hid::GetNpadState(&pair, one);
    CHECK((hid::GetNpadStyleSet(one) & 7) == 4);
    CHECK((pair.attributes & hid::NpadAttribute_IsLeftConnected) &&
          (pair.attributes & hid::NpadAttribute_IsRightConnected));

    hid::ControllerSupportArg arg;
    arg.SetDefault();
    CHECK(arg.playerCountMax == 4 && !arg.enableSingleMode);
    CHECK(hid::ShowControllerSupport(arg) == 0);
    pce::input::SetPlayerState(0, {});
    CHECK(hid::ShowControllerSupport(arg) != 0);
    hid::GetNpadState(&state, one);
    CHECK(state.attributes == 0);
}

static std::vector<pce::input::Vibration> s_Sent;

/** A .bnvib of `samples` samples, the i-th with low amplitude 51 * (i + 1). */
static std::vector<uint8_t> MakeVibration(int samples) {
    std::vector<uint8_t> file = {4, 0, 0, 0, 3, 0, 200, 0, static_cast<uint8_t>(samples * 4), 0, 0, 0};
    for (int i = 0; i < samples; i++) {
        const uint8_t sample[4] = {static_cast<uint8_t>(51 * (i + 1)), 128, 255, 160};
        file.insert(file.end(), sample, sample + 4);
    }
    return file;
}

static void TestVibration() {
    CHECK(hid::VibrationNode::DefaultVibrationSampleInterval.GetMilliSeconds() == 5);
    hid::VibrationDeviceHandle handles[2];
    CHECK(hid::GetVibrationDeviceHandles(handles, 2, hid::NpadId_No1, 1) == 2);
    hid::InitializeVibrationDevice(handles[0]);
    hid::VibrationDeviceInfo info;
    hid::GetVibrationDeviceInfo(&info, handles[1]);
    CHECK(info.position == hid::VibrationDevicePosition_Right);

    pce::input::SetVibrationCallback([](const pce::input::Vibration& v) { s_Sent.push_back(v); });
    const std::vector<uint8_t> file = MakeVibration(3);
    {
        hid::VibrationMixer mixer;
        hid::VibrationTarget target;
        hid::VibrationNodeConnection output;
        target.SetVibrationDeviceHandle(handles[1]);
        output.Connect(&mixer, &target);
        hid::VibrationPlayer player;
        hid::VibrationNodeConnection input;
        input.Connect(&player, &mixer);
        hid::VibrationNode::Update();
        CHECK(s_Sent.empty() && !player.IsPlaying());

        player.Load(file.data(), file.size());
        player.Play();
        hid::VibrationNode::Update();
        CHECK(s_Sent.size() == 1);
        CHECK(s_Sent[0].isRight && s_Sent[0].player == 0);
        CHECK(fabsf(s_Sent[0].lowAmplitude - 0.2f) < 1e-6f && fabsf(s_Sent[0].lowFrequency - 160) < 1e-3f);
        CHECK(s_Sent[0].highAmplitude == 1.0f && fabsf(s_Sent[0].highFrequency - 320) < 1e-3f);

        // The gain of the output and the player's own modulation multiply; amplitudes stop at 1.
        output.SetModulation({2.0f, 1.0f, 5.0f, 1.0f});
        player.SetModulationTo(&mixer, {0.5f, 2.0f, 1.0f, 1.0f});
        hid::VibrationNode::Update();
        CHECK(fabsf(s_Sent.back().lowAmplitude - 0.4f) < 1e-6f && fabsf(s_Sent.back().lowFrequency - 320) < 1e-3f);
        CHECK(s_Sent.back().highAmplitude == 1.0f);

        hid::VibrationNode::Update();  // the third sample
        CHECK(player.IsPlaying());
        hid::VibrationNode::Update();
        CHECK(!player.IsPlaying() && s_Sent.back().lowAmplitude == 0.0f);

        player.SetLoop(true);
        player.Play();
        for (int i = 0; i < 10; i++) {
            hid::VibrationNode::Update();
        }
        CHECK(player.IsPlaying());
        player.SetCurrentPosition(2);
        hid::VibrationNode::Update();
        CHECK(fabsf(s_Sent.back().lowAmplitude - 0.6f) < 1e-6f);
        player.Stop();
        hid::VibrationNode::Update();
        CHECK(!player.IsPlaying() && s_Sent.back().lowAmplitude == 0.0f);

        input.Disconnect();
        player.Play();
        const size_t sent = s_Sent.size();
        hid::VibrationNode::Update();
        CHECK(s_Sent.size() == sent);

        const uint8_t junk[16] = {9, 9, 9};
        player.Load(junk, sizeof(junk));
        player.Play();
        CHECK(!player.IsPlaying());
        player.Load(file.data(), 5);
        player.Play();
        CHECK(!player.IsPlaying());
    }
    // Everything has taken itself out of the graph.
    s_Sent.clear();
    hid::VibrationNode::Update();
    CHECK(s_Sent.empty());
    pce::input::SetVibrationCallback(nullptr);
}

static void TestVi() {
    nn::vi::Initialize();
    nn::vi::Display* display = nullptr;
    nn::vi::Layer* layer = nullptr;
    CHECK(nn::vi::OpenDefaultDisplay(&display).IsSuccess() && display != nullptr);
    CHECK(nn::vi::CreateLayer(&layer, display).IsSuccess() && layer != nullptr);
}

int main() {
    TestPads();
    TestVibration();
    TestVi();
    return Report("test_hid");
}
