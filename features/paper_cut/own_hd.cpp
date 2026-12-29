// "HD textures": this game's painted textures at two or four times their size, made on the device from the game's own (none are
// shipped). Smooth is Paper Cut's edge-following scaler (hd/hd_core.h), made on threads within seconds of a texture's loading. HD is its network with the same rules
// and checks: that takes seconds for a texture, so it runs beside the game, which shows the smooth picture until then, and what it
// made is kept in cache/hd of the save folder. Where a mod or the GameCube disc has a picture, that is shown instead.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../framework/kit.h"
#include "../shared/shared.h"
#include "disc_pictures.h"
#include "hd/hd_core.h"
#include "linked_members.h"
#include "mods/pictures.h"
#include "nn/gfx/gfx_Texture.h"
#include "own_hd_net.h"
#include "port/settings.h"

extern "C" const unsigned char portHdWeights[];
extern "C" const unsigned int portHdWeights_size;

namespace linked {
namespace {

namespace stdfs = std::filesystem;

const int SMALLEST = 16, LARGEST = 512;  // of a side: larger ones are sharp enough on a 4K picture, and take long
const int LARGEST_MADE = 1024;           // so that 4x doesn't take a room's memory for its largest ones: those stay at 2x
const uintmax_t STORE_MOST = 2ull << 30;

const bool s_IsAdded = [] {
    static const char* const s_Names[] = {"Off", "2x smooth", "4x smooth", "2x HD", "4x HD"};
    portSettingsDeclare("own_hd", 0, 0, 4);
    portSettingsAddChoice("Graphics", "HD textures",
                          "The game's smaller textures at two or four times their size, made on this device from your own copy. Smooth: with smooth "
                          "edges, as a room loads. HD: redrawn sharper by a small neural network while you play. That takes minutes for a new "
                          "room and keeps the processor busy; what is done is kept, 2 GB at most.",
                          0, "own_hd", s_Names, 5, "hd textures upscale smooth sharper larger 4k neural network");
    return true;
}();

int GetChoice() { return GetSetting("own_hd", 0, 0, 4); }

struct Job {
    std::string file;               // in the store
    std::set<std::string> shownBy;  // "file/texture"
    hd::Image own;
    int scale;
};

/** What the threads and the game share. Never deleted: the threads run until the program is gone. */
struct Work {
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<Job> jobs;             // the last is the next: what was loaded last is what is looked at
    std::set<std::string> made;        // files that are in the store
    std::set<std::string> beingMade;
    std::set<std::string> plain;       // files whose HD picture was no better than the smooth one
    std::set<std::string> toShow;      // "file/texture" whose picture is there now
    uintmax_t size = 0;
    bool isStarted = false;
    std::atomic<bool> isOn{false};
    std::atomic<bool> isFull{false};
};
Work& GetWork() {
    static Work& s_Work = *new Work;
    return s_Work;
}

stdfs::path GetStore() { return pce::shared::GetSaveFolder() / "cache" / "hd"; }

const hd::Weights* GetWeights() {
    static const hd::Weights* const s_Weights = [] {
        auto* weights = new hd::Weights;
        std::string error;
        if (!weights->parse(portHdWeights, portHdWeights_size, error)) {
            fprintf(stderr, "[hd textures] no network: %s\n", error.c_str());
            weights->layers.clear();
        }
        return weights;
    }();
    return s_Weights;
}

/** How a texture goes on past its edge: repeated where its two edges fit together like any two rows inside it. */
int GetWrap(const hd::Image& image, bool isAcross) {
    const int lines = isAcross ? image.w : image.h, points = isAcross ? image.h : image.w;
    const auto differ = [&](int a, int b) {
        long sum = 0;
        for (int i = 0; i < points; i++) {
            const uint8_t* const p = isAcross ? image.at(a, i) : image.at(i, a);
            const uint8_t* const q = isAcross ? image.at(b, i) : image.at(i, b);
            for (int c = 0; c < 4; c++) {
                sum += labs(static_cast<long>(p[c]) - q[c]);
            }
        }
        return static_cast<double>(sum) / points;
    };
    double inside = 0;
    for (int i = 0; i + 1 < lines; i++) {
        inside += differ(i, i + 1);
    }
    const int CLAMP = 0, REPEAT = 1;
    return differ(lines - 1, 0) <= inside / (lines - 1) * 1.5 + 4 ? REPEAT : CLAMP;
}

/** The network's picture after Paper Cut's rules; empty: the smooth one is as good, or the work was stopped. */
hd::Image Make(const hd::Image& own, int scale, bool* isStopped) {
    const auto mayGoOn = [] { return GetWork().isOn.load(); };
    const int wrapS = GetWrap(own, true), wrapT = GetWrap(own, false);
    const auto run = [&](const hd::Image& input) {
        const hd::Image large = RunNetwork(*GetWeights(), input, mayGoOn);
        return large.w == 0 ? hd::Image() : hd::crop(large, hd::kPad * 4, hd::kPad * 4, own.w * 4, own.h * 4);
    };
    hd::Image colours = run(hd::networkInput(own, wrapS, wrapT)), alpha;
    if (colours.w != 0 && hd::hasTransparency(own)) {
        alpha = run(hd::alphaNetworkInput(own, wrapS, wrapT));
        *isStopped = alpha.w == 0;
    }
    *isStopped = *isStopped || colours.w == 0;
    if (*isStopped) {
        return hd::Image();
    }
    const bool isBinary = hd::binaryAlpha(own);
    hd::Made made = hd::networkOutput(own, std::move(colours), std::move(alpha), wrapS, wrapT, scale, isBinary);
    return hd::check(own, made.img, isBinary).ok ? std::move(made.img) : hd::Image();
}

bool Write(const stdfs::path& path, const std::vector<uint8_t>& bytes) {
    const stdfs::path unfinished = stdfs::path(path).concat(".new");
    std::error_code error;
    {
        std::ofstream file(unfinished, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file.flush()) {
            file.close();
            stdfs::remove(unfinished, error);
            return false;
        }
    }
    stdfs::rename(unfinished, path, error);
    return !error;
}

void Run() {
    StepBack();
    Work& work = GetWork();
    std::unique_lock<std::mutex> lock(work.mutex);
    while (true) {
        work.wake.wait(lock, [&] { return work.isOn && !work.isFull && !work.jobs.empty(); });
        Job job = std::move(work.jobs.back());
        work.jobs.pop_back();
        work.beingMade.insert(job.file);
        lock.unlock();
        bool isStopped = false;
        const hd::Image made = Make(job.own, job.scale, &isStopped);
        const std::vector<uint8_t> bytes = made.w == 0 ? std::vector<uint8_t>() : hd::encodePng(made);
        const bool isKept = !bytes.empty() && Write(GetStore() / job.file, bytes);
        lock.lock();
        work.beingMade.erase(job.file);
        if (isKept) {
            work.made.insert(job.file);
            work.toShow.insert(job.shownBy.begin(), job.shownBy.end());
            work.size += bytes.size();
        } else if (!isStopped) {
            work.plain.insert(job.file);
        }
        if ((!bytes.empty() && !isKept) || work.size > STORE_MOST) {
            work.isFull = true;
            fprintf(stderr, "[hd textures] nothing more can be kept in the store\n");
        }
        if (work.jobs.empty() && work.beingMade.empty()) {
            fprintf(stderr, "[hd textures] all done: %d kept, %d left smooth\n", static_cast<int>(work.made.size()), static_cast<int>(work.plain.size()));
        }
    }
}

/** With the lock held. */
void Start(Work* work) {
    if (work->isStarted) {
        return;
    }
    work->isStarted = true;
    std::error_code error;
    stdfs::create_directories(GetStore(), error);
    for (stdfs::directory_iterator it(GetStore(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->path().extension() == ".png") {
            work->made.insert(it->path().filename().string());
            const uintmax_t size = it->file_size(ignored);
            work->size += ignored ? 0 : size;
        }
    }
    work->isFull = work->size > STORE_MOST;
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 4, 1, 4);
    for (int i = 0; i < threads; i++) {
        std::thread(Run).detach();
    }
    fprintf(stderr, "[hd textures] %d kept from before, %d threads\n", static_cast<int>(work->made.size()), threads);
}

bool IsForNetwork(const std::string& name, const hd::Image& own) {
    hd::Source source;
    source.w = own.w;
    source.h = own.h;
    source.format = hd::kRGBA8;
    source.path = name;
    std::string why;
    bool isPixelArt = false;
    return hd::classify(source, own, why, isPixelArt) != hd::kSkip && !isPixelArt && !GetWeights()->layers.empty();
}

/** The kept HD picture; false: there is none yet, and it is asked for. */
bool GetRedrawn(const std::string& name, const hd::Image& own, int scale, hd::Image* made) {
    if (!IsForNetwork(name, own)) {
        return false;
    }
    char file[64];
    snprintf(file, sizeof(file), "%016llx_%dx%d_%dx_r%d.png", static_cast<unsigned long long>(hd::hashTexels(own.px.data(), own.px.size())), own.w, own.h, scale,
             hd::kRulesVersion);
    Work& work = GetWork();
    {
        const std::lock_guard<std::mutex> lock(work.mutex);
        Start(&work);
        if (work.made.count(file) == 0) {
            const auto same = std::find_if(work.jobs.begin(), work.jobs.end(), [&](const Job& job) { return job.file == file; });
            if (same != work.jobs.end()) {
                same->shownBy.insert(name);
            } else if (work.plain.count(file) == 0 && work.beingMade.count(file) == 0 && !work.isFull) {
                work.jobs.push_back({file, {name}, own, scale});
                work.wake.notify_one();
            }
            return false;
        }
    }
    std::ifstream stream(GetStore() / file, std::ios::binary);
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    if (hd::decodeFile(bytes, *made) && made->w == own.w * scale && made->h == own.h * scale) {
        return true;
    }
    const std::lock_guard<std::mutex> lock(work.mutex);
    work.made.erase(file);  // (gone or damaged: made again the next time)
    return false;
}

/** One texture for the smooth way, on its way to a thread. */
struct SmoothJob {
    std::string key, name;  // name: "file/texture"
    std::shared_ptr<const pce::mods::TextureCopy> texture;
    int scale;
};
struct SmoothPicture {
    std::shared_ptr<const pce::mods::Picture> picture;
    size_t size;
    unsigned lastUse;
    bool isShown;
};

/**
 * The smooth pictures. A room has hundreds of textures, which take many seconds: threads make them, and until then the game's own are
 * shown. What was made is kept for the way back into the room. Never deleted, as above.
 */
struct Smooth {
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<SmoothJob> jobs;  // the last is the next
    std::set<std::string> beingMade;
    std::map<std::string, SmoothPicture> made;
    std::deque<std::string> toShow;  // "file/texture": made, or to be read when there is time; the last is the next
    size_t size = 0;
    unsigned uses = 0;
    int way = 0;
    bool isStarted = false;
};
Smooth& GetSmooth() {
    static Smooth& s_Smooth = *new Smooth;
    return s_Smooth;
}

const size_t SMOOTH_MOST = 256u << 20;  // bytes
const size_t MOST_JOBS = 1000;

/** With the lock held: those that are shown already go first, the oldest of them before the others. */
void MakeRoom(Smooth* smooth) {
    while (smooth->size > SMOOTH_MOST && smooth->made.size() > 1) {
        const auto oldest = std::min_element(smooth->made.begin(), smooth->made.end(), [](const auto& a, const auto& b) {
            return a.second.isShown != b.second.isShown ? a.second.isShown : a.second.lastUse < b.second.lastUse;
        });
        if (!oldest->second.isShown) {
            return;  // (they are taken within seconds)
        }
        smooth->size -= oldest->second.size;
        smooth->made.erase(oldest);
    }
}

void RunSmooth() {
    StepBack();
    Smooth& smooth = GetSmooth();
    std::unique_lock<std::mutex> lock(smooth.mutex);
    while (true) {
        smooth.wake.wait(lock, [&] { return !smooth.jobs.empty(); });
        const SmoothJob job = std::move(smooth.jobs.back());
        smooth.jobs.pop_back();
        lock.unlock();
        hd::Image own;
        std::shared_ptr<pce::mods::Picture> picture;
        if (pce::mods::ReadTexture(job.texture->Get(), &own.px, &own.w, &own.h)) {
            hd::Image larger = hd::classicUp(own, job.scale, false);
            picture = std::make_shared<pce::mods::Picture>(pce::mods::MakePlainPicture(std::move(larger.px), larger.w, larger.h, job.texture->Get()));
            pce::mods::LayOut(picture.get());
        }
        lock.lock();
        smooth.beingMade.erase(job.key);
        if (smooth.way == 0 || picture == nullptr) {
            continue;  // switched off meanwhile, or one that can't be read
        }
        const size_t size = picture->tiled->size();
        if (smooth.made.emplace(job.key, SmoothPicture{picture, size, ++smooth.uses, false}).second) {
            smooth.size += size;
        }
        smooth.toShow.push_back(job.name);
        MakeRoom(&smooth);
    }
}

// For the network's way, which looks at a texture itself: what the game's own thread has spent on that since the last step, in microseconds.
std::atomic<int64_t> s_Spent{0};
const int64_t MOST_SPENT = 10000;

/** Counts the time it lives. */
struct Spending {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~Spending() { s_Spent += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count(); }
};

/** A room's textures all come at once: those there is no time for now are asked for again in the next steps. */
bool IsPutOff(const std::string& name) {
    if (s_Spent < MOST_SPENT) {
        return false;
    }
    Smooth& smooth = GetSmooth();
    const std::lock_guard<std::mutex> lock(smooth.mutex);
    smooth.way = GetChoice();
    smooth.toShow.push_front(name);
    return true;
}

/** The smooth picture; false: it isn't there yet, and gets made. */
bool GetSmoothPicture(const std::string& name, const nn::gfx::ResTexture& texture, int width, int height, int scale, pce::mods::Picture* picture) {
    // By its name; a file without one is told by what its texture shows.
    std::shared_ptr<const pce::mods::TextureCopy> copy;
    std::string key = name + "@" + std::to_string(width) + "x" + std::to_string(height) + "x" + std::to_string(scale);
    if (name[0] == '/') {
        copy = pce::mods::CopyTexture(texture);
        if (copy == nullptr) {
            return false;
        }
        key += "@" + std::to_string(hd::hashTexels(copy->bytes.data(), copy->bytes.size()));
    }
    Smooth& smooth = GetSmooth();
    {
        const std::lock_guard<std::mutex> lock(smooth.mutex);
        smooth.way = GetChoice();
        const auto found = smooth.made.find(key);
        if (found != smooth.made.end()) {
            found->second.lastUse = ++smooth.uses;
            found->second.isShown = true;
            *picture = *found->second.picture;
            return true;
        }
        if (smooth.beingMade.count(key) != 0) {
            return false;
        }
    }
    copy = copy != nullptr ? copy : pce::mods::CopyTexture(texture);
    if (copy == nullptr) {
        return false;
    }
    SmoothJob job{key, name, copy, scale};
    const std::lock_guard<std::mutex> lock(smooth.mutex);
    if (!smooth.isStarted) {
        smooth.isStarted = true;
        const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 8);
        for (int i = 0; i < threads; i++) {
            std::thread(RunSmooth).detach();
        }
    }
    if (smooth.jobs.size() >= MOST_JOBS) {
        smooth.beingMade.erase(smooth.jobs.front().key);
        smooth.jobs.erase(smooth.jobs.begin());
    }
    if (smooth.beingMade.insert(key).second) {
        smooth.jobs.push_back(std::move(job));
        smooth.wake.notify_one();
    }
    return false;
}

/** Puts in what the threads have made, and asks for what was put off: a little in each step, so that the game goes on evenly. */
void ShowSmooth() {
    Smooth& smooth = GetSmooth();
    s_Spent = 0;
    std::set<std::string> names;
    {
        const std::lock_guard<std::mutex> lock(smooth.mutex);
        if (GetChoice() == 0) {
            if (smooth.way != 0) {
                smooth.way = 0;
                smooth.jobs.clear();
                smooth.beingMade.clear();
                smooth.made.clear();
                smooth.toShow.clear();
                smooth.size = 0;
            }
            return;
        }
        const size_t MOST_NAMES = 8;
        while (!smooth.toShow.empty() && names.size() < MOST_NAMES) {
            names.insert(smooth.toShow.back());
            smooth.toShow.pop_back();
        }
    }
    if (!names.empty()) {
        pce::mods::AskSourcesAgain(names);
    }
}

pce::features::EachFrame s_Frame([] {
    Work& work = GetWork();
    const bool isOn = GetChoice() >= 3;
    if (isOn != work.isOn) {
        const std::lock_guard<std::mutex> lock(work.mutex);
        work.isOn = isOn;
        if (!isOn) {
            work.jobs.clear();
        }
        work.wake.notify_all();
    }
    ShowSmooth();
    static int s_Wait = 0;
    if (!isOn || ++s_Wait % 60 != 0) {
        return;
    }
    std::set<std::string> toShow;
    {
        const std::lock_guard<std::mutex> lock(work.mutex);
        // (a few at a time: each is read and put in on this thread)
        for (int i = 0; i < 4 && !work.toShow.empty(); i++) {
            toShow.insert(work.toShow.extract(work.toShow.begin()));
        }
    }
    if (!toShow.empty()) {
        pce::mods::AskSourcesAgain(toShow);
    }
});

}  // namespace

int GetHdScale() {
    static const int s_Scales[] = {0, 2, 4, 2, 4};
    return s_Scales[GetChoice()];
}

int GetHdWay() { return GetChoice(); }

bool MakeLarger(const std::string& file, const nn::gfx::ResTexture& texture, pce::mods::Picture* picture) {
    int width = 0, height = 0;
    if (!pce::mods::HasColours(texture, &width, &height) || width < SMALLEST || height < SMALLEST || width > LARGEST || height > LARGEST) {
        return false;
    }
    const int scale = std::max(width, height) * GetHdScale() > LARGEST_MADE ? 2 : GetHdScale();
    const std::string name = file + "/" + texture.GetName();
    if (GetChoice() >= 3) {
        if (IsPutOff(name)) {
            return false;
        }
        const Spending spending;
        hd::Image own, larger;
        if (!pce::mods::ReadTexture(texture, &own.px, &own.w, &own.h)) {
            return false;
        }
        if (GetRedrawn(name, own, scale, &larger)) {
            *picture = pce::mods::MakePlainPicture(std::move(larger.px), larger.w, larger.h, texture);
            return true;
        }
    }
    return GetSmoothPicture(name, texture, width, height, scale, picture);
}

}  // namespace linked
