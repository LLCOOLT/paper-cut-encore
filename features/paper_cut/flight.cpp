// The flight recorder (extern/paper_cut, port/flight.h), as Paper Cut has it: a small file with what the game did in its last
// seconds, written every five of them. When the system ends the program, or the whole device goes down, there is no crash report;
// this file is what is left, and the next start keeps it as flight_record_last.txt, for the offer after such an end and for Report
// a problem. The same file says where every part of the program stood when no picture has come for half a minute.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include "encore/version.h"
#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "pce/gfx.h"
#include "port/flight.h"
#include "port/settings.h"
#include "shared/shared.h"

/** host/src/freeze.cpp: a line for each part of the program, with the places in it that lead to where it stands. */
std::string pce_TellThreads();

extern "C" int portCrashReportFound(void);

namespace {

using Clock = std::chrono::steady_clock;

const char NEWEST[] = "flight_record.txt", LAST[] = "flight_record_last.txt";
const char CLEAN[] = "a clean exit", AWAY[] = "in the background";
const int SECONDS_A_WRITE = 5, SECONDS_FROZEN = 30;
const size_t EVENTS = 24, SECONDS = 30;

std::string GetPath(const char* name) { return std::string(portSettingsUserPath()) + "/" + name; }

/** What the run before this one left. */
struct LastRun {
    bool isThere = false, hasStopped = false;
    long long endedAt = 0;
    std::string path = GetPath(LAST);

    LastRun() {
        const std::string newest = GetPath(NEWEST);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(newest.c_str(), &info)) {
            size_t size = 0;
            char* const text = static_cast<char*>(SDL_LoadFile(newest.c_str(), &size));
            hasStopped = text != nullptr && strstr(text, CLEAN) == nullptr && strstr(text, AWAY) == nullptr;
            SDL_free(text);
            endedAt = info.modify_time / 1000000000;
            SDL_RemovePath(path.c_str());
            SDL_RenamePath(newest.c_str(), path.c_str());
        }
        isThere = SDL_GetPathInfo(path.c_str(), &info);
    }
};

const LastRun& GetLastRun() {
    static const LastRun s_LastRun;
    return s_LastRun;
}

class Recorder {
public:
    void AddEvent(const char* text) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Events.push_back(GetTime() + " " + text);
        if (m_Events.size() > EVENTS) {
            m_Events.pop_front();
        }
    }

    void AddFrame(const std::string& room) {
        const Clock::time_point now = Clock::now();
        m_Frames++;
        if (!m_IsStarted) {
            m_IsStarted = true;
            GetLastRun();  // (kept before this run's takes its place)
            portCrashReportFound();  // (written now: the next start has no log of that run any more)
            SDL_AddEventWatch(OnEvent, this);
            atexit([] { Get().End(CLEAN); });
            std::thread([this] { Watch(); }).detach();
            m_Before = m_Second = now;
            return;
        }
        const float time = std::chrono::duration<float, std::milli>(now - m_Before).count();
        m_Before = now;
        m_Longest = std::max(m_Longest, time);
        m_InSecond++;
        if (now - m_Second >= std::chrono::seconds(1)) {
            const pce::gfx::Statistics card = pce::gfx::GetStatistics();
            char line[240];
            snprintf(line, sizeof(line), "%s %s: %d frames, the longest %.0f ms; %u draws, %.1f ms of work, %.1f ms waiting for the card, %u MB of pictures",
                     GetTime().c_str(), room.c_str(), m_InSecond, m_Longest, card.draws, card.recordMilliseconds, card.waitMilliseconds,
                     static_cast<unsigned>(card.textureMemory >> 20));
            m_Second = now;
            m_InSecond = 0;
            m_Longest = 0.0f;
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Seconds.push_back(line);
            if (m_Seconds.size() > SECONDS) {
                m_Seconds.pop_front();
            }
        }
    }

    void End(const char* why) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_IsStarted && !m_IsEnded) {
            m_State = why;
            WriteLocked();
            m_IsEnded = true;
        }
    }

    std::string GetLastSeconds(size_t count) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::string text;
        for (size_t i = m_Seconds.size() > count ? m_Seconds.size() - count : 0; i < m_Seconds.size(); i++) {
            text += m_Seconds[i] + "\n";
        }
        return text;
    }

    /** The launcher is over the game, which stands still then. */
    void ShowLauncher(bool isUp) { m_IsLauncherUp = isUp; }

    /** The game stands still on purpose and is well: said again and again, so that a freeze in the middle of it is still seen. */
    void NoteWait() { m_Waits++; }

    static Recorder& Get() {
        static Recorder* const s_Recorder = new Recorder;  // (lives until the very end)
        return *s_Recorder;
    }

private:
    static std::string GetTime() {
        char text[32];
        const Uint64 seconds = SDL_GetTicks() / 1000;
        snprintf(text, sizeof(text), "%u:%02u", static_cast<unsigned>(seconds / 60), static_cast<unsigned>(seconds % 60));
        return text;
    }

    static bool OnEvent(void* recorder, SDL_Event* event) {
        Recorder& self = *static_cast<Recorder*>(recorder);
        if (event->type == SDL_EVENT_DID_ENTER_BACKGROUND || event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
            // (written now: the system may stop the program at any moment from here on)
            self.m_IsAway = event->type == SDL_EVENT_DID_ENTER_BACKGROUND;
            std::lock_guard<std::mutex> lock(self.m_Mutex);
            self.m_State = self.m_IsAway ? AWAY : "on screen";
            self.WriteLocked();
        } else if (event->type == SDL_EVENT_TERMINATING) {
            self.End(CLEAN);
        }
        return true;
    }

    /** Of a thread of its own, so that it goes on when the game doesn't. */
    void Watch() {
        unsigned seen = 0;  // the frames and the waits together
        int still = 0;
        bool isFrozen = false;
        for (int second = 1;; second++) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            const unsigned frames = m_Frames + m_Waits;
            still = frames != seen || m_IsAway || m_IsLauncherUp ? 0 : still + 1;
            if (still == 0 && isFrozen) {
                AddEvent("the pictures go on");
                isFrozen = false;
            }
            if (still == SECONDS_FROZEN) {
                isFrozen = true;
                const std::string threads = pce_TellThreads();
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Freeze = GetTime() + " no picture for " + std::to_string(SECONDS_FROZEN) + " seconds. Where each part stands:\n" + threads;
                fprintf(stderr, "[freeze] %s", m_Freeze.c_str());
                WriteLocked();
            }
            seen = frames;
            if (second % SECONDS_A_WRITE == 0) {
                std::lock_guard<std::mutex> lock(m_Mutex);
                WriteLocked();
            }
        }
    }

    void WriteLocked() {
        if (m_IsEnded) {
            return;
        }
        std::string text = std::string("Paper Cut Encore ") + PCE_BUILD + ", " + SDL_GetPlatform() + "\nThe card: " + pce::gfx::GetCardText() + "\nThe run: " + m_State + "\n\nWhat happened:\n";
        for (const std::string& line : m_Events) {
            text += line + "\n";
        }
        text += "\nThe last seconds:\n";
        for (const std::string& line : m_Seconds) {
            text += line + "\n";
        }
        text += m_Freeze.empty() ? "" : "\n" + m_Freeze;
        // Beside it first: an end in the middle of writing leaves the one before whole.
        const std::string path = GetPath(NEWEST), half = path + ".new";
        if (SDL_SaveFile(half.c_str(), text.data(), text.size())) {
            SDL_RenamePath(half.c_str(), path.c_str());
        }
    }

    std::mutex m_Mutex;
    std::deque<std::string> m_Events, m_Seconds;
    std::string m_State = "on screen", m_Freeze;
    std::atomic<unsigned> m_Frames{0}, m_Waits{0};
    std::atomic<bool> m_IsAway{false}, m_IsLauncherUp{false};
    bool m_IsStarted = false, m_IsEnded = false;
    Clock::time_point m_Before, m_Second;
    int m_InSecond = 0;
    float m_Longest = 0.0f;
};

pce::features::EachFrame s_Frame([] {
    static std::string s_Room;
    const std::string& room = explore_aids::GetRoom();
    if (room != s_Room) {
        s_Room = room;
        Recorder::Get().AddEvent(("room " + room).c_str());
    }
    Recorder::Get().AddFrame(room);
});

}  // namespace

void pce_NoteLauncher(bool isUp) { Recorder::Get().ShowLauncher(isUp); }
void pce_NoteWait() { Recorder::Get().NoteWait(); }
std::string pce_TellLastSeconds(size_t count) { return Recorder::Get().GetLastSeconds(count); }

extern "C" {

void portFlightMark(const char* format, ...) {
    char text[300];
    va_list values;
    va_start(values, format);
    vsnprintf(text, sizeof(text), format, values);
    va_end(values);
    fprintf(stderr, "[flight] %s\n", text);
    Recorder::Get().AddEvent(text);
}

void portFlightQuit(const char*) { Recorder::Get().End(CLEAN); }

const char* portFlightLastPath(void) { return GetLastRun().isThere ? GetLastRun().path.c_str() : nullptr; }
int portFlightStoppedOnScreen(void) { return GetLastRun().hasStopped && portCrashReportFound() == 0 ? 1 : 0; }
long long portFlightEndedAt(void) { return GetLastRun().endedAt; }

}  // extern "C"
