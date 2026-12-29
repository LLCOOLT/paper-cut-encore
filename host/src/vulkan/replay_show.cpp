// Pictures between the game's own: when each is shown, by a thread of its own, so that the game goes on calculating meanwhile
// (docs/FRAME_INTERPOLATION.md). Tests without a window have all of them made at once and written to files.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "../display_rate.h"
#include "../window.h"
#include "finish.h"
#include "pce/window.h"
#include "present.h"
#include "replay.h"

namespace pce {
namespace gfx {
void SetWantsNames(bool wants);
}
namespace vk {

using std::chrono::duration;
using std::chrono::duration_cast;

namespace {

std::atomic<float> s_Rate{0.0f};
std::atomic<bool> s_IsHeld{false};
const int MOST_PICTURES = 8;  // for each of the game's

Replayer::Clock::duration Seconds(double seconds) { return duration_cast<Replayer::Clock::duration>(duration<double>(seconds)); }
double ToSeconds(Replayer::Clock::duration time) { return duration<double>(time).count(); }

/** The folder that tests want every shown picture in; null: none. */
const char* TestFolder() {
    static const char* const s_Folder = getenv("PCE_BETWEEN_SHOWN");
    return s_Folder;
}
/** The real clock and thread without a window, for tests of the pace. */
bool IsPaceTest() {
    static const bool s_Is = getenv("PCE_BETWEEN_PACE") != nullptr;
    return s_Is;
}

/** Where such a test writes to. */
FILE* PaceList() {
    static FILE* const s_List = IsPaceTest() ? fopen(getenv("PCE_BETWEEN_PACE"), "wb") : nullptr;
    return s_List;
}

/** Waits until `time`: asleep for most of it, as the system may wake us late. */
void WaitUntil(Replayer::Clock::time_point time) {
    const auto left = time - Replayer::Clock::now();
    if (left > std::chrono::milliseconds(3)) {
        std::this_thread::sleep_for(left - std::chrono::milliseconds(2));
    }
    while (Replayer::Clock::now() < time) {
        std::this_thread::yield();
    }
}

}  // namespace

void Replayer::SetRate(float rate) {
    s_Rate = rate;
    gfx::SetWantsNames(rate != 0.0f);
}

void Replayer::Hold() { s_IsHeld = true; }
bool Replayer::IsHeld() { return s_IsHeld; }

/** Pictures a second that are wanted now, 0 for the game's own only. */
static float GetRate() {
    float rate = s_Rate;
    if (rate == 0.0f) {
        return 0.0f;
    }
    const float display = host::GetDisplayRate();
    if (rate < 0.0f) {
        rate = display > 0.0f ? display : 60.0f;
    }
    // More than the display shows can't be seen, and with vertical sync there would be no room for them.
    if (Presenter::GetWanted().isSynced && !Presenter::GetWanted().isVariable && display > 0.0f) {
        rate = std::min(rate, display);
    }
    return rate > 31.0f ? std::min(rate, 30.0f * MOST_PICTURES) : 0.0f;
}

bool Replayer::IsOn() {
    if (IsPaceTest()) {
        m_Renderer.options.pacesFrames = true;
    }
    if (m_IsTooLarge || GetRate() == 0.0f || !m_Renderer.options.draws) {
        return false;
    }
    if (IsPaceTest()) {
        return true;
    }
    if (TestFolder() != nullptr) {
        return true;
    }
    return m_Renderer.window != nullptr && m_Renderer.options.pacesFrames;
}

Replayer::~Replayer() {}

void Replayer::Forget() {
    for (Recording& recording : m_New) {
        Release(&recording);
    }
    m_NewCount = 0;
    for (Frame& frame : m_Frames) {
        Release(&frame);
    }
    m_Frames.clear();
    for (auto& eye : m_Snapshots) {
        for (Snapshot& snapshot : eye) {
            snapshot.Clear();
        }
    }
    UpdateHeld();
    m_Changed.notify_all();
}

void Replayer::Stop() {
    {
        std::lock_guard<std::mutex> lock(m_Renderer.m_Mutex);
        m_Stops = true;
        m_Changed.notify_all();
    }
    if (m_Thread.joinable()) {
        m_Thread.join();
    }
}

void Replayer::Destroy() {
    Forget();
    m_Doubles.clear();
    for (DoubleBuffer& own : m_DoubleBuffers) {
        m_Renderer.device.DestroyBuffer(own.now);
        m_Renderer.device.DestroyBuffer(own.before);
    }
    m_DoubleBuffers.clear();
    for (Buffer& buffer : m_FreeBuffers) {
        m_Renderer.device.DestroyBuffer(buffer);
    }
    m_FreeBuffers.clear();
    for (Ref<Texture>& own : m_Own) {
        own = Ref<Texture>();
    }
}

void Replayer::NotePicture(Texture* scanBuffer, const Region& crop) {
    m_ScanBuffers[scanBuffer->id] = 1;
    if (m_NewCount == 0) {
        return;
    }
    Recording& recording = m_New[m_NewCount - 1];
    const auto it = m_Doubles.find(scanBuffer->id);
    recording.picture = it != m_Doubles.end() && it->second.frame == m_FrameNumber ? it->second.now : Ref<Texture>();
    recording.crop = crop;
}

void Replayer::Present(Texture* finished, const Region& crop, Clock::time_point due, int interval) {
    const Clock::time_point now = Clock::now();
    const double frameTime = std::max(interval, 1) / 60.0;
    const double period = 1.0 / GetRate();
    Frame frame;
    frame.number = ++m_Presented;
    frame.crop = crop;
    frame.count = m_NewCount;
    frame.isCut = m_NewCount == 0;
    for (int i = 0; i < m_NewCount; i++) {
        frame.recordings[i] = std::move(m_New[i]);
        m_New[i] = Recording();
        frame.isCut |= frame.recordings[i].isCut || frame.recordings[i].context == nullptr || !frame.recordings[i].picture;
    }
    m_NewCount = 0;
    s_IsHeld = false;

    // The game's own picture is needed until the next one is shown, and its texture is drawn over before that.
    if (finished != nullptr && finished->Prepare()) {
        for (Ref<Texture>& own : m_Own) {
            const bool isUsed = std::any_of(m_Frames.begin(), m_Frames.end(), [&](const Frame& f) { return own && f.own.get() == own.get(); });
            if (isUsed) {
                continue;
            }
            if (!own || own->Width(0) != finished->Width(0) || own->Height(0) != finished->Height(0) || own->description.format != finished->description.format) {
                TextureDescription description;
                description.format = finished->description.format;
                description.width = finished->Width(0);
                description.height = finished->Height(0);
                Texture* made = new Texture(description, nullptr, false);
                made->name = "the game's own picture";
                own = Ref<Texture>(made);
                made->Release();
            }
            if (own->Prepare()) {
                VkImageCopy copy = {};
                copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                copy.extent = {finished->Width(0), finished->Height(0), 1};
                vkCmdCopyImage(m_Renderer.Begin().commands, finished->image, VK_IMAGE_LAYOUT_GENERAL, own->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
                m_Renderer.End();
                frame.own = own;
            }
            break;
        }
    }

    if (TestFolder() != nullptr && !IsPaceTest()) {
        // Time is what it would be if everything were ready at once.
        m_TestTime += frameTime;
        const double at = m_TestTime, before = at - frameTime;
        if (!m_Frames.empty()) {
            while (m_TestSlot < at - period * 0.02) {
                const double part = (m_TestSlot - before) / frameTime;
                Region own = m_Frames.front().crop;
                if (part < 0.02) {
                    ShowForTest(m_Frames.front().own.get(), own, m_Frames.front().number, 0.0f);
                } else if (!frame.isCut) {
                    Texture* picture = MakePicture(&frame, static_cast<float>(part), &own);
                    ShowForTest(picture, own, m_Frames.front().number, static_cast<float>(part));
                }
                m_TestSlot += period;
            }
            Release(&m_Frames.front());
            m_Frames.pop_front();
        } else {
            m_TestSlot = at;
        }
        Release(&frame);
        m_Frames.push_back(std::move(frame));
        UpdateHeld();
        return;
    }

    // Late is what comes after its own time: how long a frame took says nothing, as the game waits for that time. A game that is late
    // more often with pictures in between than without has a graphics card (or a phone) that can't do so many: fewer of them, and
    // more again after a while. One that is late by itself gains nothing from having fewer. Something that is loaded makes one long gap.
    const double late = ToSeconds(now - due);
    if (late < 0.2) {
        m_LateShare += ((late > 0.003 ? 1.0 : 0.0) - m_LateShare) / 30.0;
    }
    m_SinceAllowed++;
    if (m_Allowed == 0 && m_SinceAllowed >= 45) {
        m_LateAlone = std::min(m_LateShare, 0.5);
    }
    if (m_Allowed > 0 && m_SinceAllowed >= 12 && m_LateShare > m_LateAlone + 0.1) {
        // Far too late: none at all for a moment, which also shows how late the game is by itself.
        m_Allowed = m_LateShare > m_LateAlone + 0.3 ? 0 : std::min(m_Allowed, static_cast<int>(frameTime / period + 0.5) - 1) / 2;
        m_AllowedAt = now;
        m_Pause = std::min(m_Pause * 2.0, 20.0);
        m_SinceAllowed = 0;
        m_Tally.left++;
    } else if (m_Allowed < MOST_PICTURES && m_SinceAllowed >= 45 && ToSeconds(now - m_AllowedAt) > m_Pause) {
        m_Allowed = std::min(m_Allowed * 2 + 1, MOST_PICTURES);
        m_AllowedAt = now;
        m_SinceAllowed = 0;
    } else if (ToSeconds(now - m_AllowedAt) > 30.0) {
        m_Pause = 1.0;
    }
    if (m_Allowed > 0) {
        m_LateAlone *= 0.995;  // (it may have been measured while something was loaded)
    }

    // The first picture on the way to this one can only be made now: all are shown so much later that it is in time.
    const bool isEven = fabs(frameTime / period - round(frameTime / period)) < 0.01;
    // (Not for the sake of a single frame that something was loaded in.)
    const double ready = late < 0.01 ? frameTime + late + m_Cost + 0.0015 : 0.0;
    m_NeededLatency[frame.number % 64] = std::clamp(ready - (isEven ? period : 0.0), 0.0, frameTime);
    const double needed = *std::max_element(std::begin(m_NeededLatency), std::end(m_NeededLatency));
    m_Latency = needed > m_Latency ? needed : std::max(needed, m_Latency - 0.0001);
    frame.at = std::max(due, now) + Seconds(m_Latency);
    if (!m_Frames.empty() && frame.at <= m_Frames.back().at) {
        frame.at = m_Frames.back().at + Seconds(frameTime * 0.25);
    }
    while (m_Frames.size() >= 4) {
        Release(&m_Frames.front());  // nobody has shown it: the window is gone or the display stands still
        m_Frames.pop_front();
    }
    m_Frames.push_back(std::move(frame));
    UpdateHeld();
    if (!m_Thread.joinable()) {
        m_Stops = false;
        m_Thread = std::thread([this] { Run(); });
    }
    m_Changed.notify_all();
}

bool Replayer::IsBehind() {
    uint64_t done = 0;
    vkGetSemaphoreCounterValue(m_Renderer.device.device, m_Renderer.m_Timeline, &done);
    // One may still be drawn when the next is given out, but no more waits: a longer queue makes the game's next frame late.
    // (With none waiting, a card that saves power never leaves its low speed, and half of the pictures are missing.)
    uint64_t own = 0;
    for (const Frame& frame : m_Frames) {
        for (int i = 0; i < frame.count; i++) {
            own = std::max(own, frame.recordings[i].serial);
        }
    }
    return m_LastRuns[0] > done && (m_LastRuns[1] > done || own > done);
}

void Replayer::Run() {
    std::unique_lock<std::mutex> lock(m_Renderer.m_Mutex);
    uint64_t shown = 0;  // the number of the last own picture
    while (!m_Stops) {
        if (m_Frames.empty()) {
            m_Changed.wait(lock);
            continue;
        }
        const float rate = GetRate();
        if (rate == 0.0f) {
            m_Changed.wait_for(lock, std::chrono::milliseconds(50));
            continue;
        }
        const double period = 1.0 / rate;
        Frame& front = m_Frames.front();
        const Frame* next = m_Frames.size() > 1 ? &m_Frames[1] : nullptr;
        const double way = next != nullptr ? ToSeconds(next->at - front.at) : 0.0;
        // Which picture is next, and when.
        const int parts = std::clamp(static_cast<int>(round(way * rate)), 1, MOST_PICTURES);
        const bool isGrid = fabs(rate / 30.0 - round(rate / 30.0)) > 0.01;
        Clock::time_point slot;
        double part = 0.0;
        if (isGrid) {
            slot = m_NextSlot;
            const Clock::time_point now = Clock::now();
            if (slot < now - Seconds(period) || slot > now + Seconds(0.1)) {
                slot = m_NextSlot = std::max(now, front.at);
            }
            if (slot < front.at) {
                slot = front.at;
            }
            if (next == nullptr && front.number == shown) {
                m_Changed.wait(lock);
                continue;
            }
            part = way > 0.0 ? ToSeconds(slot - front.at) / way : 0.0;
        } else if (front.number == shown) {
            if (next == nullptr) {
                m_Changed.wait(lock);
                continue;
            }
            m_Step++;
            const int most = std::min(parts, m_Allowed + 1);
            if (m_Step >= most) {
                part = 1.0;
            } else {
                part = static_cast<double>(m_Step) / most;
            }
            slot = front.at + Seconds(way * part);
        } else {
            slot = front.at;
            m_Step = 0;
        }
        if (part >= 0.995) {
            m_Step = 0;
            Release(&front);
            m_Frames.pop_front();
            UpdateHeld();
            continue;
        }
        const uint64_t number = front.number;
        const bool canMake = next != nullptr && !next->isCut && (isGrid ? m_Step : 0) < m_Allowed && !IsBehind();
        // On a grid of its own the game's picture is only met by chance: it is shown where none can be made from it, too.
        const bool isOwn = front.number != shown && (part < 0.03 || !canMake);
        const auto goOn = [&] { m_NextSlot = slot + Seconds(period); };
        if (!isOwn && (next == nullptr || next->isCut)) {
            // Nothing between them: the own one stays until the next.
            goOn();
            const Clock::time_point until = next != nullptr ? next->at : Clock::now() + std::chrono::milliseconds(20);
            m_Changed.wait_until(lock, std::min(until, slot + Seconds(period)));
            continue;
        }
        // A little before its time the picture is made, at its time it is shown.
        if (m_Changed.wait_until(lock, slot - Seconds(m_Cost + 0.001), [&] { return m_Stops || m_Frames.empty() || m_Frames.front().number != number; })) {
            continue;
        }
        const bool isSuspended = host::IsAppBackgrounded() || gfx::IsWindowClosing() || (m_Renderer.window == nullptr && !IsPaceTest());
        const Clock::time_point start = Clock::now();
        if (isSuspended || (!isOwn && (start > slot + Seconds(period * 0.7) || !canMake))) {
            m_Tally.dropped++;
            goOn();
            if (isOwn) {
                shown = number;
            }
            continue;
        }
        Region crop = m_Frames.front().crop;
        Ref<Texture> picture(isOwn ? m_Frames.front().own.get() : MakePicture(&m_Frames[1], static_cast<float>(part), &crop));
        if (!isOwn) {
            m_Step += isGrid;
            m_LastRuns[1] = m_LastRuns[0];
            for (int i = 0; i < m_Frames[1].count; i++) {
                m_LastRuns[0] = std::max(m_LastRuns[0], m_Frames[1].recordings[i].last);
            }
            m_Cost += (std::min(ToSeconds(Clock::now() - start), 0.01) - m_Cost) * 0.1;
        }
        // In a queue to the display each waits for its turn: they stand there half a turn early, and small delays don't count.
        const bool isQueued = Presenter::GetWanted().isSynced && !Presenter::GetWanted().isVariable;
        lock.unlock();
        WaitUntil(isQueued ? slot - Seconds(period * 0.5) : slot);
        lock.lock();
        goOn();
        if (isOwn) {
            shown = number;
        }
        if (m_Stops || !picture) {
            continue;
        }
        if (IsPaceTest()) {
            if (FILE* const list = PaceList()) {
                fprintf(list, "[shown] %.3f %.3f %llu %.4f %.0f\n", ToSeconds(slot.time_since_epoch()) * 1000.0,
                        ToSeconds(Clock::now().time_since_epoch()) * 1000.0, static_cast<unsigned long long>(number), part, rate);
                fflush(list);
            }
        } else if (m_Renderer.window != nullptr) {
            m_Renderer.m_Presenter->Present(picture.get(), crop, false);
        }
    }
}

void Replayer::ShowForTest(Texture* picture, const Region& crop, uint64_t number, float time) {
    if (picture == nullptr || !picture->Prepare()) {
        return;
    }
    static const int s_First = getenv("PCE_BETWEEN_FROM") != nullptr ? atoi(getenv("PCE_BETWEEN_FROM")) : 0;
    const std::string folder = TestFolder();
    // A test says by a file when it wants the pictures: there are a great many.
    FILE* wanted = fopen((folder + "/on").c_str(), "rb");
    if (wanted == nullptr || static_cast<int>(number) < s_First) {
        if (wanted != nullptr) {
            fclose(wanted);
        }
        return;
    }
    fclose(wanted);
    const uint32_t width = picture->Width(0), height = picture->Height(0);
    const VkDeviceSize size = VkDeviceSize(4) * width * height;
    Buffer buffer = m_Renderer.device.CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VkBufferImageCopy copy = {};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {width, height, 1};
    const Clock::time_point start = Clock::now();
    vkCmdCopyImageToBuffer(m_Renderer.Begin().commands, picture->image, VK_IMAGE_LAYOUT_GENERAL, buffer.buffer, 1, &copy);
    const uint64_t serial = m_Renderer.End();
    VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    wait.semaphoreCount = 1;
    wait.pSemaphores = &m_Renderer.m_Timeline;
    wait.pValues = &serial;
    {
        const DriverCall call;
        vkWaitSemaphores(m_Renderer.device.device, &wait, ~0ull);
    }
    const double waited = ToSeconds(Clock::now() - start) * 1000.0;
    // Half as large, the game's row 0 last.
    Region part = crop;
    if (part.width <= 0 || part.height <= 0) {
        part = {0, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
    }
    char name[64];
    snprintf(name, sizeof(name), "/p%06d.rgb", m_TestCount++);
    if (FILE* file = fopen((folder + name).c_str(), "wb")) {
        static const int s_Step = getenv("PCE_BETWEEN_STEP") != nullptr ? atoi(getenv("PCE_BETWEEN_STEP")) : 2;
        const int32_t head[2] = {part.width / s_Step, part.height / s_Step};
        fwrite(head, 1, sizeof(head), file);
        std::vector<uint8_t, gfx::SystemAllocator<uint8_t>> row(head[0] * 3);
        for (int y = head[1] - 1; y >= 0; y--) {
            const uint8_t* from = buffer.allocation.mapped + (size_t(part.y + y * s_Step) * width + part.x) * 4;
            for (int x = 0; x < head[0]; x++) {
                memcpy(&row[x * 3], from + size_t(x) * s_Step * 4, 3);
            }
            fwrite(row.data(), 1, row.size(), file);
        }
        fclose(file);
    }
    if (FILE* list = fopen((folder + "/shown.tsv").c_str(), "ab")) {
        fprintf(list, "%s\t%llu\t%.4f\t%.3f\n", name + 1, static_cast<unsigned long long>(number), time, waited);
        fclose(list);
    }
    m_Renderer.device.DestroyBuffer(buffer);
}

void Replayer::NoteOwn(Clock::time_point due) {
    if (FILE* list = PaceList()) {
        fprintf(list, "[own] %.3f %.3f %.0f %d\n", ToSeconds(Clock::now().time_since_epoch()) * 1000.0, ToSeconds(Clock::now() - due) * 1000.0, GetRate(), m_Allowed);
        fflush(list);
    }
}

void Replayer::LogTally() {
    static const bool s_Logs = getenv("PCE_BETWEEN_LOG") != nullptr;
    if (!s_Logs || m_Tally.frames < 120) {
        return;
    }
    const double frames = static_cast<double>(m_Tally.frames), between = std::max<double>(static_cast<double>(m_Tally.between), 1.0);
    Log("[between] %llu frames, %llu cuts, %llu pictures between, %llu left out, fewer %llu times; a frame: scan %.2f ms, plan %.2f, record %.2f, its own %.2f; "
        "a picture: %.2f ms; %.0f KB, moving %.0f KB; latency %.1f ms, allowed %d",
        static_cast<unsigned long long>(m_Tally.frames), static_cast<unsigned long long>(m_Tally.cuts), static_cast<unsigned long long>(m_Tally.between),
        static_cast<unsigned long long>(m_Tally.dropped), static_cast<unsigned long long>(m_Tally.left), m_Tally.scan / frames, m_Tally.plan / frames,
        m_Tally.record / frames, m_Tally.own / frames, m_Tally.run / between, m_Tally.bytes / frames / 1024.0, m_Tally.moved / frames / 1024.0, m_Latency * 1000.0, m_Allowed);
    m_Tally = Tally();
}

}  // namespace vk

namespace gfx {
void SetPictureRate(float rate) { vk::Replayer::SetRate(rate); }
void HoldPicture() { vk::Replayer::Hold(); }
}  // namespace gfx
}  // namespace pce
