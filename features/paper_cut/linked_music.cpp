// The music of the player's linked games in place of this game's: Paper Mario 64's songs, played from their notes, and the
// streams of Super Paper Mario and Sticker Star. Which song plays for which track, and the switches, are Paper Cut's own
// (src/common/pm64_music_pc.c, spm_pc.c, sticker_star_pc.c; Audio > Soundtrack). Here are this game's names for the tracks and
// the readers that its mixer asks for sound.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>

#include "framework/kit.h"
#include "hud/hud.h"
#include "device_music_files.h"
#include "linked_music.h"
#include "pce/music.h"
#include "port/brstm.h"
#include "port/file_pc.h"
#include "port/gameplus.h"
#include "port/more_music.h"
#include "port/nx_audio.h"
#include "port/nx_opus.h"
#include "port/pm64.h"
#include "port/pm64_music.h"
#include "port/remake_tracks.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "pouch/pouch.h"
#include "snd/custom_bgm.h"
#include "snd/gogo_s.h"
#include "soundtrack/soundtrack.h"

namespace {

using pce::audio::MusicFile;
using pce::audio::MusicReplacement;

const int RATE = 48000;    // the mixer's
const int PM64_RATE = 32000;
const char SONG_PREFIX[] = "pm64:", SPM_PREFIX[] = "spm:", SS_PREFIX[] = "ss:", SILENCE_PREFIX[] = "silence:", MORE_PREFIX[] = "more:";
const char* const PREFIXES[] = {SONG_PREFIX, SPM_PREFIX, SS_PREFIX, SILENCE_PREFIX, MORE_PREFIX};
// Behind a path: it plays through once.
const char ONCE[] = "|once";

// ---- The names ----

bool StartsWith(const char* text, const char* start) { return strncmp(text, start, strlen(start)) == 0; }

/** A fanfare, which doesn't begin again. */
bool IsJingle(const char* track) { return StartsWith(track, "BGM_FF_") || StartsWith(track, "BGM_BATTLE_"); }

/** The track whose file in this game is `file`: that of the map's area before the one for everywhere. */
const char* FindTrack(const std::string& file, const char* map) {
    const char* found = nullptr;
    bool isPlain = false;
    for (int i = 0; i < portRemakeTrackCount(); i++) {
        const PortRemakeTrack* const row = portRemakeTrackAt(i);
        if (row == nullptr || row->bgm == nullptr || row->file == nullptr || !portRemakeNameIs(row, file.c_str())) {
            continue;
        }
        if (row->areas != nullptr && portRemakeAreaHas(row->areas, map)) {
            return row->bgm;
        }
        if (found == nullptr || (!isPlain && row->areas == nullptr)) {
            found = row->bgm;
            isPlain = row->areas == nullptr;
        }
    }
    return found;
}

/** Takes `end` from the end of `name`. */
bool Strip(std::string* name, const char* end) {
    const size_t length = strlen(end);
    if (name->size() <= length || name->compare(name->size() - length, length, end) != 0) {
        return false;
    }
    name->resize(name->size() - length);
    return true;
}

// ---- The place, for the thread that starts a sound ----

std::mutex s_Mutex;
char s_Map[0x40] = "";

std::string GetMap() {
    const std::lock_guard<std::mutex> lock(s_Mutex);
    return s_Map;
}

// ---- Paper Mario 64's songs ----

// A song is opened where the stream starts and played on the streams' thread, which finds it here by its number.
struct Waiting {
    int number;
    Pm64Song* song;
};
std::vector<Waiting> s_Waiting;
int s_Number = 0;

std::string OpenSong(int song) {
    char name[80];
    if (portPm64SongFileName(song, name, sizeof(name))) {
        const std::string yours = pce::soundtrack::FindLinked(name);
        if (!yours.empty()) {
            return yours;
        }
    }
    Pm64Song* const opened = portPm64SongOpen(song);
    if (opened == nullptr) {
        return "";
    }
    const std::lock_guard<std::mutex> lock(s_Mutex);
    // One that nobody came for (its sound was stopped before it began) goes with the eighth after it.
    if (s_Waiting.size() >= 8) {
        portPm64SongClose(s_Waiting.front().song);
        s_Waiting.erase(s_Waiting.begin());
    }
    s_Waiting.push_back({++s_Number, opened});
    return SONG_PREFIX + std::to_string(s_Number);
}

// ---- The readers ----

/** What a linked game's reader gives: stereo at a rate of its own. */
class Decoder {
public:
    virtual ~Decoder() {}
    virtual int Read(short* out, int frames) = 0;
    virtual bool Seek(unsigned frame) = 0;
    int rate = RATE;
    // Where it begins again; an end of 0 for one that plays through, or that begins again by itself.
    unsigned loopStart = 0, loopEnd = 0;
};

class SongDecoder : public Decoder {
public:
    explicit SongDecoder(Pm64Song* song) : m_Song(song) { rate = PM64_RATE; }
    ~SongDecoder() override { portPm64SongClose(m_Song); }
    int Read(short* out, int frames) override { return portPm64SongRender(m_Song, out, frames); }
    bool Seek(unsigned) override { return false; }

private:
    Pm64Song* m_Song;
};

size_t ReadSpm(void* path, uint64_t offset, void* out, size_t size) { return portSpmReadAt(static_cast<const char*>(path), offset, out, size); }

class SpmDecoder : public Decoder {
public:
    explicit SpmDecoder(const std::string& path) : m_Path(path) {
        BrstmInfo info = {};
        char why[96] = "";
        m_Stream = brstmOpen(ReadSpm, &m_Path[0], &info, why, sizeof(why));
        if (m_Stream == nullptr) {
            printf("[music] %s can't be played: %s\n", path.c_str(), why);
            return;
        }
        // That game plays its streams marked 44100 Hz at half their speed.
        rate = info.rate == 44100 ? 22050 : info.rate;
        loopStart = info.loopStart;
        loopEnd = info.loops ? info.length : 0;
    }
    ~SpmDecoder() override {
        if (m_Stream != nullptr) {
            brstmClose(m_Stream);
        }
    }
    bool IsOpen() const { return m_Stream != nullptr && rate > 0; }
    int Read(short* out, int frames) override { return brstmRead(m_Stream, out, frames); }
    bool Seek(unsigned frame) override { return brstmSeek(m_Stream, frame) != 0; }

private:
    std::string m_Path;
    Brstm* m_Stream = nullptr;
};

class SsDecoder : public Decoder {
public:
    explicit SsDecoder(const std::string& path) {
        PortSsStreamInfo info = {};
        char why[96] = "";
        m_Stream = portSsStreamOpen(path.c_str(), &info, why, sizeof(why));
        if (m_Stream == nullptr) {
            printf("[music] %s can't be played: %s\n", path.c_str(), why);
            return;
        }
        portSsStreamLoop(m_Stream, 0);
        rate = info.rate;
        loopStart = info.loopStart;
        loopEnd = info.loops ? info.loopEnd : 0;
    }
    ~SsDecoder() override {
        if (m_Stream != nullptr) {
            portSsStreamClose(m_Stream);
        }
    }
    bool IsOpen() const { return m_Stream != nullptr && rate > 0; }
    int Read(short* out, int frames) override { return portSsStreamRead(m_Stream, out, frames); }
    bool Seek(unsigned frame) override { return portSsStreamSeek(m_Stream, frame) != 0; }

private:
    PortSsStream* m_Stream = nullptr;
};

/** The streams of Color Splash, The Origami King and Sticker Star, as those games keep them. */
class NxDecoder : public Decoder {
public:
    explicit NxDecoder(const std::string& path) {
        FILE* const file = portFopen(path.c_str(), "rb");
        unsigned char head[0x20] = {};
        if (file == nullptr) {
            return;
        }
        const size_t size = fread(head, 1, sizeof(head), file);
        rewind(file);
        char why[96] = "";
        if (portNxAudioProbe(head, size) != NX_AUDIO_NONE) {
            NxAudioInfo info = {};
            m_Stream = portNxAudioOpen(file, 0, 0, &info, why, sizeof(why));
            SetPlace(info.rate, info.hasLoop, info.loopStart, info.loopEnd);
        } else if (portNxOpusProbe(head, size)) {
            NxOpusInfo info = {};
            m_Opus = portNxOpusOpen(file, &info, why, sizeof(why));
            SetPlace(info.rate, info.hasLoop, info.loopStart, info.loopEnd);
        } else {
            fclose(file);
            return;
        }
        if (!IsOpen()) {
            printf("[music] %s can't be played: %s\n", path.c_str(), why);
        }
    }
    ~NxDecoder() override {
        if (m_Stream != nullptr) {
            portNxAudioClose(m_Stream);
        }
        if (m_Opus != nullptr) {
            portNxOpusClose(m_Opus);
        }
    }
    bool IsOpen() const { return (m_Stream != nullptr || m_Opus != nullptr) && rate > 0; }
    int Read(short* out, int frames) override {
        return m_Stream != nullptr ? portNxAudioRead(m_Stream, out, frames) : portNxOpusRead(m_Opus, out, frames);
    }
    bool Seek(unsigned frame) override { return (m_Stream != nullptr ? portNxAudioSeek(m_Stream, frame) : portNxOpusSeek(m_Opus, frame)) != 0; }

private:
    void SetPlace(int newRate, int hasLoop, unsigned start, unsigned end) {
        rate = newRate;
        loopStart = start;
        loopEnd = hasLoop != 0 ? end : 0;
    }

    NxAudio* m_Stream = nullptr;
    NxOpus* m_Opus = nullptr;
};

/** A decoder at the mixer's rate. It begins again by itself, so it says no length: only here is the loop known to the frame. */
class LinkedFile : public MusicFile {
public:
    LinkedFile(std::unique_ptr<Decoder> decoder, bool isOnce) : m_Decoder(std::move(decoder)), m_IsOnce(isOnce) {
        m_Step = static_cast<double>(m_Decoder->rate) / RATE;
        Fill();
    }

    int Read(float (*out)[2], int count) override {
        for (int i = 0; i < count; i++) {
            while (m_At >= 1.0) {
                m_At -= 1.0;
                memmove(m_Points, m_Points + 1, sizeof(m_Points[0]) * 3);
                Next(m_Points[3]);
                m_Tail += m_IsOver ? 1 : 0;
            }
            if (m_Tail >= 3) {
                return i;
            }
            const float t = static_cast<float>(m_At);
            for (int side = 0; side < 2; side++) {
                // A curve through the four points around the place: a straight line between two dulls and hisses.
                const float a = m_Points[0][side], b = m_Points[1][side], c = m_Points[2][side], d = m_Points[3][side];
                const float v = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
                out[i][side] = std::clamp(v, -1.0f, 1.0f);
            }
            m_At += m_Step;
        }
        return count;
    }

    bool Seek(int64_t frame) override {
        int64_t place = static_cast<int64_t>(static_cast<double>(frame) * m_Step);
        if (!m_IsOnce && m_Decoder->loopEnd > m_Decoder->loopStart && place >= m_Decoder->loopEnd) {
            place = m_Decoder->loopStart + (place - m_Decoder->loopStart) % (m_Decoder->loopEnd - m_Decoder->loopStart);
        }
        if (!m_Decoder->Seek(static_cast<unsigned>(place))) {
            return false;
        }
        m_Place = static_cast<unsigned>(place);
        m_Used = m_Count = m_Tail = 0;
        m_IsOver = false;
        m_At = 0.0;
        Fill();
        return true;
    }

    int64_t GetLength() const override { return 0; }

private:
    static const int BLOCK = 512;

    void Fill() {
        for (auto& point : m_Points) {
            Next(point);
        }
        m_Tail = 0;
    }

    void Next(float (&point)[2]) {
        if (m_Used >= m_Count && !m_IsOver) {
            Decode();
        }
        if (m_Used >= m_Count) {
            point[0] = point[1] = 0.0f;
            return;
        }
        point[0] = m_Block[m_Used * 2] / 32768.0f;
        point[1] = m_Block[m_Used * 2 + 1] / 32768.0f;
        m_Used++;
    }

    void Decode() {
        m_Used = m_Count = 0;
        const unsigned end = m_IsOnce ? 0 : m_Decoder->loopEnd;
        for (int tries = 0; tries < 2; tries++) {
            int want = BLOCK;
            if (end != 0 && m_Place < end && end - m_Place < static_cast<unsigned>(want)) {
                want = static_cast<int>(end - m_Place);
            }
            if (end == 0 || m_Place < end) {
                m_Count = m_Decoder->Read(m_Block, want);
                m_Place += m_Count > 0 ? m_Count : 0;
                if (m_Count > 0) {
                    return;
                }
            }
            m_Count = 0;
            if (end == 0 || !m_Decoder->Seek(m_Decoder->loopStart)) {
                break;
            }
            m_Place = m_Decoder->loopStart;
        }
        m_IsOver = true;
    }

    std::unique_ptr<Decoder> m_Decoder;
    bool m_IsOnce;
    double m_Step = 1.0, m_At = 0.0;
    float m_Points[4][2] = {};
    short m_Block[BLOCK * 2] = {};
    int m_Used = 0, m_Count = 0, m_Tail = 0;
    unsigned m_Place = 0;
    bool m_IsOver = false;
};

class Silence : public MusicFile {
public:
    int Read(float (*out)[2], int count) override {
        // (as long as a battle's opening, which something waits for)
        const int left = std::max(0, std::min(count, LENGTH - m_Place));
        memset(out, 0, sizeof(*out) * left);
        m_Place += left;
        return left;
    }
    bool Seek(int64_t frame) override {
        m_Place = static_cast<int>(std::min<int64_t>(frame, LENGTH));
        return true;
    }
    int64_t GetLength() const override { return LENGTH; }

private:
    static const int LENGTH = 2 * RATE;
    int m_Place = 0;
};

std::unique_ptr<MusicFile> Open(const std::string& asked) {
    std::string path = asked;
    const bool isOnce = Strip(&path, ONCE);
    if (StartsWith(path.c_str(), SILENCE_PREFIX)) {
        return std::make_unique<Silence>();
    }
    if (StartsWith(path.c_str(), SONG_PREFIX)) {
        const int number = atoi(path.c_str() + strlen(SONG_PREFIX));
        const std::lock_guard<std::mutex> lock(s_Mutex);
        for (size_t i = 0; i < s_Waiting.size(); i++) {
            if (s_Waiting[i].number == number) {
                Pm64Song* const song = s_Waiting[i].song;
                s_Waiting.erase(s_Waiting.begin() + i);
                return std::make_unique<LinkedFile>(std::make_unique<SongDecoder>(song), isOnce);
            }
        }
        return nullptr;
    }
    if (StartsWith(path.c_str(), SPM_PREFIX)) {
        auto decoder = std::make_unique<SpmDecoder>(path);
        return decoder->IsOpen() ? std::make_unique<LinkedFile>(std::move(decoder), isOnce) : nullptr;
    }
    if (StartsWith(path.c_str(), MORE_PREFIX)) {
        const std::string file = path.substr(strlen(MORE_PREFIX));
        auto decoder = std::make_unique<NxDecoder>(file);
        if (decoder->IsOpen()) {
            return std::make_unique<LinkedFile>(std::move(decoder), isOnce);
        }
        return pce::paper_cut::OpenMusicFile(file);  // (one that the player has made an .ogg, .wav, .mp3 or .flac)
    }
    auto decoder = std::make_unique<SsDecoder>(path);
    return decoder->IsOpen() ? std::make_unique<LinkedFile>(std::move(decoder), isOnce) : nullptr;
}

// ---- Which song ----

/** Paper Cut's number for a track, which its lists of the linked games' streams go by; 0 while there is none. */
int GetNumber(const char* track) {
    static std::map<std::string, int> s_Numbers;
    const auto known = s_Numbers.find(track);
    if (known != s_Numbers.end()) {
        return known->second;
    }
    for (int i = 1; i < portBgmCount(); i++) {
        if (strcmp(portBgmName(i), track) == 0) {
            return s_Numbers[track] = i;
        }
    }
    return 0;
}

/**
 * Paper Cut's order: a Paper Mario 64 boss's own theme, Sticker Star, Super Paper Mario, Paper Mario 64, and the files of
 * "Other soundtracks". "" for the game's.
 */
std::string FindSong(const char* track, const char* map) {
    char path[512], name[160];
    const int number = GetNumber(track);
    if (portPm64MusicBossFor(track) >= 0) {
        const std::string song = OpenSong(portPm64MusicPick(track, map));
        if (!song.empty()) {
            return song;
        }
    }
    if (number > 0 && portSsMusicFor(number, map, path, sizeof(path), name, sizeof(name))) {
        return path;
    }
    if (number > 0 && portSpmMusicFor(number, map, path, sizeof(path), name, sizeof(name))) {
        const std::string yours = linked::FindYoursForSpm(path);
        return yours.empty() ? path : yours;
    }
    const int song = portPm64MusicPick(track, map);
    if (song >= 0) {
        return OpenSong(song);
    }
    if (number > 0 && portMoreMusicFor(number, map, path, sizeof(path), name, sizeof(name))) {
        return std::string(MORE_PREFIX) + path;
    }
    return "";
}

/** Whether FindSong gave a file of the player's and not one of the readers' names. */
bool IsYours(const std::string& song) {
    return std::none_of(std::begin(PREFIXES), std::end(PREFIXES), [&song](const char* prefix) { return StartsWith(song.c_str(), prefix); });
}

bool Find(const std::string& stream, MusicReplacement* replacement) {
    if (portPm64Linked() == PM64_NONE && !portSpmMusicOn() && !portSsLinked() && portMoreMusicGame() == nullptr) {
        return false;
    }
    const size_t slash = stream.find_last_of("/\\");
    std::string name = stream.substr(slash == std::string::npos ? 0 : slash + 1);
    name = name.substr(0, name.find('.'));
    Strip(&name, "_opus");
    if (name == "FF_Party_LevelUp") {
        // A Super Block's upgrade has Paper Mario 64's jingle (linked_super_blocks.cpp), whatever music the rest has.
        const std::string map = GetMap();
        const int jingle = portPm64Linked() != PM64_NONE ? portPm64MusicPick(PM64_JINGLE_TRACK, map.c_str()) : -1;
        const std::string song = jingle >= 0 ? OpenSong(jingle) : "";
        if (song.empty()) {
            return false;
        }
        replacement->path = IsYours(song) ? song : song + ONCE;
        replacement->loopStart = replacement->loopEnd = 0;
        printf("[music] %s: the upgrade's jingle\n", name.c_str());
        return true;
    }
    if (!StartsWith(name.c_str(), "BGM_")) {
        return false;
    }
    // A battle's opening, its music and what plays while a move is chosen start together here, one over the other. The song
    // takes the place of the last two, and the opening is quiet.
    const bool isOpening = Strip(&name, "_Intro_Enemy") || Strip(&name, "_Intro_Mario") || Strip(&name, "_intro_enemy") ||
                           Strip(&name, "_intro_mario") || (StartsWith(name.c_str(), "BGM_BTL_") && (Strip(&name, "_Intro") || Strip(&name, "_intro")));
    const std::string map = GetMap();
    const char* const track = linked::GetTrackOf(name, map.c_str());
    if (track == nullptr) {
        return false;
    }
    const std::string song = FindSong(track, map.c_str());
    if (song.empty()) {
        return false;
    }
    replacement->path = isOpening ? SILENCE_PREFIX : song;
    replacement->loopStart = replacement->loopEnd = 0;
    if (!isOpening && IsYours(song)) {
        pce::paper_cut::GetMusicLoop(song, &replacement->loopStart, &replacement->loopEnd);
    } else if (IsJingle(track)) {
        replacement->path += ONCE;
    }
    printf("[music] %s (%s): %s\n", name.c_str(), track, replacement->path.c_str());
    return true;
}

const bool s_IsAdded = [] {
    for (const char* prefix : PREFIXES) {
        pce::audio::AddMusicOpener(prefix, Open);
    }
    pce::audio::AddMusicFinder(Find);
    return true;
}();

/** What decides the soundtrack, as one number. */
unsigned GetChoice() {
    static const char* const KEYS[] = {"pm64_music", "pm64_boss_music", "spm_music", "ss_music", "place_music", "more_music"};
    unsigned choice = 2166136261u;
    const auto mix = [&choice](int value) { choice = (choice ^ static_cast<unsigned>(value)) * 16777619u; };
    for (const char* key : KEYS) {
        const int* const value = portSettingsFind(key);
        mix(value != nullptr ? *value : 0);
    }
    mix(portPm64Linked());
    mix(portSpmMusicOn());
    mix(portSsMusicOn());
    return choice;
}

pce::features::EachFrame s_Follow([] {
    if (pouch::g_PouchData != nullptr) {
        const std::lock_guard<std::mutex> lock(s_Mutex);
        snprintf(s_Map, sizeof(s_Map), "%s", pouch::g_PouchData->mapName.c_str());
    }
    static unsigned s_Seen = 0;
    static int s_Steady = -1, s_Tick = 0;
    if (++s_Tick % 6 != 0) {
        return;
    }
    const unsigned choice = GetChoice();
    if (s_Steady < 0) {
        s_Seen = choice;
        s_Steady = 3;
    } else if (choice != s_Seen) {
        s_Seen = choice;
        s_Steady = 0;
    } else if (s_Steady < 3 && ++s_Steady == 3) {
        linked::RestartMusic();  // (a row that is still being turned isn't followed at every step)
    }
});

}  // namespace

namespace linked {

const std::vector<const char*>& GetTrackNames() {
    static const std::vector<const char*> s_Names = [] {
        std::vector<const char*> names{""};
        for (int i = 0; i < portRemakeTrackCount(); i++) {
            const PortRemakeTrack* const row = portRemakeTrackAt(i);
            if (row == nullptr || row->bgm == nullptr) {
                continue;
            }
            if (std::none_of(names.begin(), names.end(), [row](const char* name) { return strcmp(name, row->bgm) == 0; })) {
                names.push_back(row->bgm);
            }
        }
        return names;
    }();
    return s_Names;
}

std::string FindYoursForSpm(const std::string& path) {
    std::string stream = path.substr(path.find_last_of('/') + 1);
    stream = stream.substr(0, stream.find('.'));
    char named[80], plain[120];
    if (!portSpmMusicFileNames(stream.c_str(), named, sizeof(named), plain, sizeof(plain))) {
        return "";
    }
    const std::string yours = pce::soundtrack::FindLinked(named);
    return yours.empty() ? pce::soundtrack::FindLinked(plain) : yours;
}

const char* GetTrackOf(const std::string& stream, const char* map) {
    // (the music of the old game's badge is asked for by names of its own, and stays)
    if (StartsWith(stream.c_str(), "BGM_O_")) {
        return nullptr;
    }
    std::string name = stream;
    if (const char* const track = FindTrack(name, map)) {
        return track;
    }
    // What the lists don't have: the battles without a chapter, and the harbor, whose music is the town's.
    if (name == "BGM_BTL_Normal_etc" || name == "BGM_BTL_Normal_etc_Think" || name == "BGM_BTL_Normal") {
        return "BGM_ZAKO_BATTLE1";
    }
    if (name == "BGM_FLD_Town_Harbor_S0") {
        return "BGM_STG0_GOR1";
    }
    // The fights that only this version has: Whacka and the Battle Master. Bosses beside the story, as Atomic Boo is.
    if (name == "BGM_BTL_Whacka" || name == "BGM_BTL_Whacka_Think" || name == "BGM_BTL_ACMaster") {
        return "BGM_CHUBOSS_BATTLE1";
    }
    // The layers and the parts of one piece of music are that piece. (Not a battle's fanfare, "_Win".)
    static const char* const PARTS[] = {"_Think", "_Tansaku", "_Dry", "_Filter", "_NoIntro", "_NotWarning", "_A", "_B", "_C",
                                        "_D",     "_E",       "_F",   "_1st",    "_2nd",     "_3rd"};
    for (bool isStripped = true; isStripped;) {
        isStripped = false;
        for (const char* part : PARTS) {
            if (!Strip(&name, part)) {
                continue;
            }
            isStripped = true;
            for (const char* first : {"", "_A", "_1st"}) {
                if (const char* const track = FindTrack(name + first, map)) {
                    return track;
                }
            }
        }
    }
    return nullptr;
}

void RestartMusic() {
    if (!pce::hud::IsInGame() || pce::hud::IsInBattle() || snd::g_GogoS == nullptr) {
        return;  // (a battle's music is the next one's)
    }
    snd::CustomBGM* const bgm = snd::g_GogoS->GetBGM();
    if (bgm == nullptr || bgm->m_Stack.empty()) {
        return;
    }
    const snd::BGM::Entry& top = bgm->m_Stack.back();
    if (top.m_IsTimer || top.m_IsBeat || top.m_IsTrain || top.m_IsMuted || top.m_IsMutedForFF || top.m_IsPaused || top.m_IsPaused2) {
        return;
    }
    if (const snd::data::CtrlBgmData* const ctrl = top.m_CtrlData) {
        const s32 sync = top.m_Sync, part = top.m_CtrlNo;
        bgm->Stop(300.0f, false);
        bgm->PlayCtrlBGM(ctrl->name, sync, part, 0);
        return;
    }
    // (copies: the names are in the entry that goes)
    std::string names[snd::BGM::CHANNEL_COUNT];
    f32 volumes[snd::BGM::CHANNEL_COUNT];
    snd::bgm::NameList list;
    for (s32 i = 0; i < snd::BGM::CHANNEL_COUNT && top.m_Channels[i].m_FlagName[0] != '\0'; i++) {
        names[i] = top.m_Channels[i].m_FlagName;
        volumes[i] = top.m_Channels[i].m_TrackVolume;
        list.Add(names[i].c_str());
    }
    if (list.m_Count == 0) {
        return;
    }
    bgm->Stop(300.0f, false);
    bgm->Play(list, 300.0f, 0.0f, 1.0f, 0, 0);
    for (u32 i = 0; i < list.m_Count; i++) {
        bgm->SetTrackVolume(i, volumes[i], 0.0f);
    }
}

}  // namespace linked
