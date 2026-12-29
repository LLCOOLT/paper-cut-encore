// Opt-in online leaderboards & daily seeded randomizer boards.
// Strictly default OFF: zero network activity until the player switches on leaderboards.online (or daily_seed).
// Honors pce::host::IsKeptHere() so test runs only reach loopback test servers and gracefully fall back offline.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/shared.h"
#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "hud/hud.h"
#include "pcc/http.h"
#include "pcc/json.h"
#include "pcc/leaderboard.h"

namespace pce {
namespace host {
bool IsKeptHere();
}  // namespace host
}  // namespace pce

namespace pce {
namespace leaderboards {
namespace {

const char DEFAULT_BASE[] = "https://papercut-relay.llcoolt.workers.dev";
const char CACHE_FILE[] = "leaderboards_cache.txt";
const char DAILY_FILE[] = "leaderboards_daily.txt";
const uint64_t MAX_RESPONSE_BYTES = 256 * 1024;
const size_t MAX_BOARD_ROWS = 10;

struct OnlineEntry {
    int rank = 0;
    std::string name;
    int32_t value = 0;
    std::string day;
    std::string seed;
};

struct BoardCache {
    std::vector<OnlineEntry> entries;
    std::string seed;
    std::string status;  // "online", "cached", "offline", "blocked", "loading"
    double fetchedAt = -1000.0;
};

struct CompletedResult {
    std::string board;
    bool isSubmit = false;
    bool ok = false;
    bool blocked = false;
    int status = 0;
    std::string error;
    std::vector<OnlineEntry> entries;
    std::string seed;
};

struct BoardInfo {
    std::string key;
    const char* titleLabel;
    bool moreIsBetter;
    bool isFloor;
    bool isDaily;
};

std::mutex s_QueueMutex;
std::vector<CompletedResult> s_Finished;
std::map<std::string, BoardCache> s_Caches;
bool s_CacheLoaded = false;
std::string s_LastNotice;

double GetNowSeconds() {
    static const time_t s_Start = time(nullptr);
    return static_cast<double>(time(nullptr) - s_Start);
}

std::string GetUtcDay() {
    const time_t now = time(nullptr);
    struct tm utc = {};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buf[16] = {};
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday);
    return buf;
}

static bool AreChapterBoardsEnabled() { return pce_GetOption("leaderboards.chapter_boards") != 0; }

std::string ComputeDailySeed(const std::string& day) {
    // Deterministic 6-character alphanumeric seed derived from UTC day (matches randomizer seed format).
    uint64_t hash = 1469598103934665603ull;
    const std::string input = "PCE-DAILY-RANDO-" + day;
    for (unsigned char c : input) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    static const char ALPHABET[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::string seed;
    seed.reserve(6);
    for (int i = 0; i < 6; i++) {
        seed.push_back(ALPHABET[hash & 31]);
        hash >>= 5;
    }
    return seed;
}

std::string GetDailyBoardKey() { return "daily_rando_" + GetUtcDay(); }

std::string SanitizeField(const std::string& raw) {
    std::string out;
    out.reserve(std::min<size_t>(raw.size(), 32));
    for (unsigned char c : raw) {
        if (c == '\t' || c == '\r' || c == '\n' || c == '|') {
            out.push_back(' ');
        } else if (c >= 0x20 && c != 0x7f) {
            out.push_back(static_cast<char>(c));
        }
        if (out.size() >= 32) {
            break;
        }
    }
    return out.empty() ? "Player" : out;
}

std::string UrlEncode(const std::string& text) {
    static const char HEX[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(text.size() * 2);
    for (unsigned char c : text) {
        const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                          c == '_' || c == '.' || c == '~';
        if (safe) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(HEX[c >> 4]);
            out.push_back(HEX[c & 15]);
        }
    }
    return out;
}

std::string ResolveBaseUrl() {
    const char* envBoard = getenv("PCE_LEADERBOARDS_URL");
    if (envBoard != nullptr && envBoard[0] != '\0') {
        std::string url = envBoard;
        while (!url.empty() && url.back() == '/') {
            url.pop_back();
        }
        return url;
    }
    const char* envRelay = getenv("PCE_RELAY");
    if (envRelay != nullptr && envRelay[0] != '\0') {
        std::string url = envRelay;
        if (url.compare(0, 6, "wss://") == 0) {
            url = "https://" + url.substr(6);
        } else if (url.compare(0, 5, "ws://") == 0) {
            url = "http://" + url.substr(5);
        }
        while (!url.empty() && url.back() == '/') {
            url.pop_back();
        }
        return url;
    }
    return DEFAULT_BASE;
}

bool IsLoopbackUrl(const std::string& url) {
    return url.compare(0, 17, "http://127.0.0.1:") == 0 || url.compare(0, 17, "http://127.0.0.1/") == 0 ||
           url == "http://127.0.0.1" || url.compare(0, 18, "https://127.0.0.1:") == 0 ||
           url.compare(0, 18, "https://127.0.0.1/") == 0 || url.compare(0, 13, "http://[::1]:") == 0 ||
           url.compare(0, 14, "https://[::1]:") == 0 || url.compare(0, 17, "http://localhost:") == 0 ||
           url.compare(0, 18, "https://localhost:") == 0;
}

std::string ExtractHost(const std::string& url) {
    const size_t scheme = url.find("://");
    const size_t start = scheme == std::string::npos ? 0 : scheme + 3;
    const size_t end = url.find_first_of("/?#", start);
    return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool CanReachUrl(const std::string& url) {
    if (pce::host::IsKeptHere() && !IsLoopbackUrl(url)) {
        fprintf(stderr, "[net] refused %s (leaderboards)\n", ExtractHost(url).c_str());
        fflush(stderr);
        return false;
    }
    return true;
}

pcc::http::Options MakeHttpOptions(const std::string& baseUrl) {
    pcc::http::Options options;
    options.agent = "paper-cut-encore";
    options.accept = "application/json, text/plain";
    if (baseUrl.compare(0, 17, "http://127.0.0.1:") == 0) {
        options.localBase = baseUrl;
    }
    return options;
}

std::vector<BoardInfo> GetKnownBoards() {
    std::vector<BoardInfo> boards;
    boards.push_back({GetDailyBoardKey(), "LEADERBOARDS_DAILY_BOARD", false, false, true});
    boards.push_back({"pit_1000", "PIT_1000_TITLE", true, true, false});
    static const struct {
        const char* id;
        const char* title;
    } COURSES[] = {
        {"petal_dash", "TIME_TRIALS_PETAL_DASH"},
        {"shhwonk_road", "TIME_TRIALS_SHHWONK_ROAD"},
        {"rogueport_rush", "TIME_TRIALS_ROGUEPORT_RUSH"},
        {"sewer_sprint", "TIME_TRIALS_SEWER_SPRINT"},
        {"boggly_run", "TIME_TRIALS_BOGGLY_RUN"},
        {"twilight_trail", "TIME_TRIALS_TWILIGHT_TRAIL"},
        {"keelhaul_jungle", "TIME_TRIALS_KEELHAUL_JUNGLE"},
        {"fahr_loop", "TIME_TRIALS_FAHR_LOOP"},
    };
    for (const auto& c : COURSES) {
        boards.push_back({std::string("time_") + c.id, c.title, false, false, false});
    }
    static const struct {
        const char* id;
        const char* title;
    } TRIALS[] = {
        {"koops_grotto", "FIELD_TRIALS_KOOPS_GROTTO"},
        {"bobbery_sewers", "FIELD_TRIALS_BOBBERY_SEWERS"},
        {"vivian_palace", "FIELD_TRIALS_VIVIAN_PALACE"},
        {"goombella_meadows", "FIELD_TRIALS_GOOMBELLA_MEADOWS"},
        {"goombella_sewers", "FIELD_TRIALS_GOOMBELLA_SEWERS"},
        {"yoshi_meadows", "FIELD_TRIALS_YOSHI_MEADOWS"},
        {"yoshi_moon", "FIELD_TRIALS_YOSHI_MOON"},
        {"bobbery_moon", "FIELD_TRIALS_BOBBERY_MOON"},
        {"flurrie_sewers", "FIELD_TRIALS_FLURRIE_SEWERS"},
        {"mowz_keelhaul", "FIELD_TRIALS_MOWZ_KEELHAUL"},
    };
    for (const auto& t : TRIALS) {
        boards.push_back({std::string("field_") + t.id, t.title, false, false, false});
    }
    return boards;
}

bool IsFloorBoard(const std::string& board) { return board == "pit_1000" || board == "paper_tower"; }
bool IsDailyBoard(const std::string& board) { return board.compare(0, 12, "daily_rando_") == 0; }
bool IsMoreBetterBoard(const std::string& board) { return IsFloorBoard(board); }

std::string FormatMs(int32_t ms) {
    const int32_t safe = std::max<int32_t>(0, ms);
    char buf[32] = {};
    snprintf(buf, sizeof(buf), "%d:%02d.%02d", safe / 60000, (safe / 1000) % 60, (safe / 10) % 100);
    return buf;
}

std::string FormatScore(const std::string& board, int32_t value) {
    if (IsFloorBoard(board)) {
        return std::to_string(value);
    }
    return FormatMs(value);
}

void LoadCacheOnce() {
    if (s_CacheLoaded) {
        return;
    }
    s_CacheLoaded = true;
    for (const std::string& line : features::ReadLines(CACHE_FILE)) {
        // Format: board|rank|value|day|seed|name
        std::vector<std::string> parts;
        size_t start = 0;
        while (start <= line.size()) {
            const size_t sep = line.find('|', start);
            parts.push_back(line.substr(start, sep == std::string::npos ? std::string::npos : sep - start));
            if (sep == std::string::npos) {
                break;
            }
            start = sep + 1;
        }
        if (parts.size() < 6) {
            continue;
        }
        BoardCache& cache = s_Caches[parts[0]];
        if (cache.entries.size() >= MAX_BOARD_ROWS) {
            continue;
        }
        OnlineEntry e;
        e.rank = atoi(parts[1].c_str());
        e.value = static_cast<int32_t>(strtol(parts[2].c_str(), nullptr, 10));
        e.day = parts[3];
        e.seed = parts[4];
        e.name = parts[5];
        if (!e.seed.empty() && cache.seed.empty()) {
            cache.seed = e.seed;
        }
        cache.status = "cached";
        cache.entries.push_back(std::move(e));
    }
}

void SaveCache() {
    std::vector<std::string> lines;
    for (const auto& kv : s_Caches) {
        const std::string& board = kv.first;
        const BoardCache& cache = kv.second;
        for (size_t i = 0; i < cache.entries.size() && i < MAX_BOARD_ROWS; i++) {
            const OnlineEntry& e = cache.entries[i];
            lines.push_back(board + "|" + std::to_string(e.rank > 0 ? e.rank : static_cast<int>(i + 1)) + "|" +
                            std::to_string(e.value) + "|" + SanitizeField(e.day) + "|" +
                            SanitizeField(e.seed.empty() ? cache.seed : e.seed) + "|" + SanitizeField(e.name));
        }
    }
    features::WriteLines(CACHE_FILE, lines);
}

pcc::leaderboard::Store LoadLocalRunsStore() {
    pcc::leaderboard::Store store;
    const std::filesystem::path path = shared::GetSaveFolder() / "runs" / "results.txt";
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return store;
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    store.LoadText(ss.str());
    return store;
}

pcc::leaderboard::Store LoadDailyLocalStore() {
    pcc::leaderboard::Store store;
    std::string text;
    for (const std::string& line : features::ReadLines(DAILY_FILE)) {
        text += line + "\n";
    }
    if (!text.empty()) {
        store.LoadText(text);
    }
    return store;
}

void SaveDailyLocalStore(const pcc::leaderboard::Store& store) {
    std::vector<std::string> lines;
    std::istringstream ss(store.SaveText());
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    features::WriteLines(DAILY_FILE, lines);
}

void ParseBoardResponse(const std::vector<uint8_t>& body, std::vector<OnlineEntry>* entries, std::string* seed) {
    entries->clear();
    seed->clear();
    if (body.empty()) {
        return;
    }
    pcc::json::Json root;
    std::string error;
    if (pcc::json::Parse(body, &root, &error) && root.type == pcc::json::Json::Object) {
        *seed = root.GetString("seed");
        const pcc::json::Json* list = root.Get("entries");
        if (list != nullptr && list->type == pcc::json::Json::Array) {
            int idx = 0;
            for (const pcc::json::Json& item : list->items) {
                if (item.type != pcc::json::Json::Object || entries->size() >= MAX_BOARD_ROWS) {
                    continue;
                }
                idx++;
                OnlineEntry e;
                const pcc::json::Json* r = item.Get("rank");
                const pcc::json::Json* v = item.Get("value");
                e.rank = (r != nullptr && r->type == pcc::json::Json::Number) ? static_cast<int>(r->n) : idx;
                e.value = (v != nullptr && v->type == pcc::json::Json::Number) ? static_cast<int32_t>(v->n) : 0;
                e.name = SanitizeField(item.GetString("name"));
                e.day = item.GetString("day");
                e.seed = item.GetString("seed");
                if (e.seed.empty()) {
                    e.seed = *seed;
                }
                entries->push_back(std::move(e));
            }
        }
        return;
    }
    // Plain-text fallback: "RANK VALUE DAY NAME" (one entry per line, optional "#seed SEED")
    std::string text(body.begin(), body.end());
    std::istringstream ss(text);
    std::string line;
    int idx = 0;
    while (std::getline(ss, line) && entries->size() < MAX_BOARD_ROWS) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.compare(0, 6, "#seed ") == 0) {
            *seed = SanitizeField(line.substr(6));
            continue;
        }
        std::istringstream ls(line);
        int rank = 0;
        int32_t value = 0;
        std::string day, name;
        if (!(ls >> rank >> value >> day)) {
            continue;
        }
        std::getline(ls, name);
        if (!name.empty() && name[0] == ' ') {
            name.erase(0, name.find_first_not_of(' '));
        }
        idx++;
        OnlineEntry e;
        e.rank = rank > 0 ? rank : idx;
        e.value = value;
        e.day = SanitizeField(day);
        e.seed = *seed;
        e.name = SanitizeField(name);
        entries->push_back(std::move(e));
    }
}

void PushFinished(CompletedResult result) {
    std::lock_guard<std::mutex> lock(s_QueueMutex);
    s_Finished.push_back(std::move(result));
}

bool IsOnlineBoardEnabled(const std::string& board) {
    if (IsDailyBoard(board)) {
        return pce_GetOption("leaderboards.daily_seed") != 0 || pce_GetOption("leaderboards.online") != 0;
    }
    return pce_GetOption("leaderboards.online") != 0;
}

void StartFetchBoard(const std::string& board) {
    LoadCacheOnce();
    if (!IsOnlineBoardEnabled(board)) {
        BoardCache& cache = s_Caches[board];
        if (cache.status.empty()) {
            cache.status = "offline";
        }
        return;
    }
    const std::string base = ResolveBaseUrl();
    const std::string url = base + "/leaderboards?board=" + UrlEncode(board) +
                            (IsDailyBoard(board) ? ("&seed=" + UrlEncode(ComputeDailySeed(GetUtcDay()))) : "");
    if (!CanReachUrl(url)) {
        BoardCache& cache = s_Caches[board];
        cache.status = "blocked";
        if (IsDailyBoard(board) && cache.seed.empty()) {
            cache.seed = ComputeDailySeed(GetUtcDay());
        }
        return;
    }
    s_Caches[board].status = "loading";
    s_Caches[board].fetchedAt = GetNowSeconds();
    std::thread([board, base, url] {
        CompletedResult res;
        res.board = board;
        std::vector<uint8_t> body;
        const pcc::http::Options options = MakeHttpOptions(base);
        if (pcc::http::Fetch(url, &body, MAX_RESPONSE_BYTES, options, &res.error)) {
            res.ok = true;
            res.status = 200;
            ParseBoardResponse(body, &res.entries, &res.seed);
        }
        PushFinished(std::move(res));
    }).detach();
}

void StartSubmitLocalBest(const std::string& board) {
    if (pce_GetOption("leaderboards.online") == 0 || pce_GetOption("leaderboards.submit") == 0) {
        s_LastNotice = "LEADERBOARDS_SUBMIT_OFF";
        return;
    }
    const pcc::leaderboard::Store store = IsDailyBoard(board) ? LoadDailyLocalStore() : LoadLocalRunsStore();
    const pcc::leaderboard::Entry* best = store.Get(board, 0);
    if (best == nullptr) {
        s_LastNotice = "LEADERBOARDS_NO_LOCAL_BEST";
        return;
    }
    const std::string base = ResolveBaseUrl();
    const std::string url = base + "/leaderboards/submit";
    if (!CanReachUrl(url)) {
        s_LastNotice = "LEADERBOARDS_STATUS_BLOCKED";
        return;
    }
    const std::string seed = IsDailyBoard(board) ? ComputeDailySeed(GetUtcDay()) : "";
    const pcc::json::Json payload = pcc::json::MakeObject({
        {"board", pcc::json::MakeString(board)},
        {"value", pcc::json::MakeNumber(best->value)},
        {"day", pcc::json::MakeString(best->day.empty() ? GetUtcDay() : best->day)},
        {"seed", pcc::json::MakeString(seed)},
        {"moreIsBetter", pcc::json::MakeBool(IsMoreBetterBoard(board))},
    });
    const std::string jsonBody = pcc::json::Dump(payload);
    s_LastNotice = "LEADERBOARDS_SUBMITTING";
    std::thread([board, base, url, jsonBody] {
        CompletedResult res;
        res.board = board;
        res.isSubmit = true;
        std::vector<uint8_t> out;
        int status = 0;
        const pcc::http::Options options = MakeHttpOptions(base);
        if (pcc::http::Post(url, jsonBody, "application/json", &out, MAX_RESPONSE_BYTES, options, &status, &res.error)) {
            res.status = status;
            res.ok = (status >= 200 && status < 300);
        }
        PushFinished(std::move(res));
    }).detach();
}

void DrainFinished() {
    std::vector<CompletedResult> done;
    {
        std::lock_guard<std::mutex> lock(s_QueueMutex);
        done.swap(s_Finished);
    }
    if (done.empty()) {
        return;
    }
    LoadCacheOnce();
    bool cacheDirty = false;
    for (CompletedResult& res : done) {
        if (res.isSubmit) {
            s_LastNotice = res.ok ? "LEADERBOARDS_SUBMIT_OK" : "LEADERBOARDS_SUBMIT_FAILED";
            if (res.ok) {
                StartFetchBoard(res.board);
            }
            continue;
        }
        BoardCache& cache = s_Caches[res.board];
        if (res.ok) {
            cache.entries = std::move(res.entries);
            if (!res.seed.empty()) {
                cache.seed = res.seed;
            } else if (IsDailyBoard(res.board)) {
                cache.seed = ComputeDailySeed(GetUtcDay());
            }
            cache.status = "online";
            cacheDirty = true;
        } else {
            cache.status = cache.entries.empty() ? "offline" : "cached";
        }
    }
    if (cacheDirty) {
        SaveCache();
    }
}

std::u16string GetStatusText(const BoardCache& cache, bool isEnabled) {
    if (!isEnabled) {
        return features::GetText("LEADERBOARDS_STATUS_LOCAL");
    }
    if (cache.status == "loading") {
        return features::GetText("LEADERBOARDS_STATUS_LOADING");
    }
    if (cache.status == "online") {
        return features::GetText("LEADERBOARDS_STATUS_ONLINE");
    }
    if (cache.status == "cached") {
        return features::GetText("LEADERBOARDS_STATUS_CACHED");
    }
    if (cache.status == "blocked") {
        return features::GetText("LEADERBOARDS_STATUS_BLOCKED");
    }
    return features::GetText("LEADERBOARDS_STATUS_OFFLINE");
}

void OpenBoardDetail(const BoardInfo& info) {
    LoadCacheOnce();
    if (IsOnlineBoardEnabled(info.key)) {
        const BoardCache& c = s_Caches[info.key];
        if (GetNowSeconds() - c.fetchedAt > 30.0) {
            StartFetchBoard(info.key);
        }
    }
    features::Page page;
    page.text = [info] {
        LoadCacheOnce();
        const BoardCache& cache = s_Caches[info.key];
        const bool enabled = IsOnlineBoardEnabled(info.key);
        std::u16string text = hud::GetText(info.titleLabel);
        if (info.isDaily) {
            const std::string seed = cache.seed.empty() ? ComputeDailySeed(GetUtcDay()) : cache.seed;
            text += u"\n" + features::GetText("LEADERBOARDS_DAILY_SEED_INFO", {features::ToWide(seed)});
        }
        text += u"\n" + GetStatusText(cache, enabled);
        if (!s_LastNotice.empty()) {
            text += u" | " + features::GetText(s_LastNotice);
        }
        return text;
    };
    page.rows = [info] {
        LoadCacheOnce();
        std::vector<features::Page::Row> rows;
        const BoardCache& cache = s_Caches[info.key];
        if (IsOnlineBoardEnabled(info.key)) {
            rows.push_back({features::GetText("LEADERBOARDS_REFRESH"), [info] { StartFetchBoard(info.key); }});
            if (pce_GetOption("leaderboards.online") != 0 && pce_GetOption("leaderboards.submit") != 0) {
                rows.push_back({features::GetText("LEADERBOARDS_SUBMIT_BEST"), [info] { StartSubmitLocalBest(info.key); }});
            }
        }
        if (!cache.entries.empty() && IsOnlineBoardEnabled(info.key)) {
            for (size_t i = 0; i < cache.entries.size() && i < MAX_BOARD_ROWS; i++) {
                const OnlineEntry& e = cache.entries[i];
                const std::string rank = std::to_string(e.rank > 0 ? e.rank : static_cast<int>(i + 1));
                const std::string val = FormatScore(info.key, e.value);
                rows.push_back({features::GetText("LEADERBOARDS_ONLINE_ROW",
                                                  {features::ToWide(rank), features::ToWide(e.name),
                                                   features::ToWide(val), features::ToWide(e.day)}),
                                [] {}});
            }
        }
        const pcc::leaderboard::Store local = info.isDaily ? LoadDailyLocalStore() : LoadLocalRunsStore();
        const size_t count = local.Count(info.key);
        if (count > 0) {
            for (size_t i = 0; i < count && i < MAX_BOARD_ROWS; i++) {
                const pcc::leaderboard::Entry* e = local.Get(info.key, i);
                if (e == nullptr) {
                    continue;
                }
                const std::string rank = std::to_string(i + 1);
                const std::string val = FormatScore(info.key, e->value);
                rows.push_back({features::GetText("LEADERBOARDS_LOCAL_ROW",
                                                  {features::ToWide(rank), features::ToWide(val),
                                                   features::ToWide(e->day)}),
                                [] {}});
            }
        } else if (cache.entries.empty()) {
            rows.push_back({features::GetText("LEADERBOARDS_NONE_YET"), [] {}});
        }
        return rows;
    };
    features::OpenPage(page);
}

void OpenBoardMenu() {
    LoadCacheOnce();
    s_LastNotice.clear();
    features::Page page;
    page.text = [] {
        const std::string seed = ComputeDailySeed(GetUtcDay());
        return features::GetText("LEADERBOARDS_VIEW_HEADER", {features::ToWide(GetUtcDay()), features::ToWide(seed)});
    };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        const pcc::leaderboard::Store local = LoadLocalRunsStore();
        const pcc::leaderboard::Store daily = LoadDailyLocalStore();
        for (const BoardInfo& info : GetKnownBoards()) {
            const size_t localCount = info.isDaily ? daily.Count(info.key) : local.Count(info.key);
            const auto it = s_Caches.find(info.key);
            const size_t onlineCount = (it != s_Caches.end() && IsOnlineBoardEnabled(info.key)) ? it->second.entries.size() : 0;
            if (!info.isDaily && localCount == 0 && onlineCount == 0 && !IsOnlineBoardEnabled(info.key)) {
                continue;
            }
            const std::u16string title = hud::GetText(info.titleLabel);
            rows.push_back({features::GetText("LEADERBOARDS_BOARD_ROW",
                                              {title, features::ToWide(std::to_string(localCount)),
                                               features::ToWide(std::to_string(onlineCount))}),
                            [info] { OpenBoardDetail(info); }});
        }
        if (rows.empty()) {
            rows.push_back({features::GetText("LEADERBOARDS_NONE_YET"), [] {}});
        }
        return rows;
    };
    features::OpenPage(page);
}

void RecordDailyResult(const std::string& seed, int32_t valueMs) {
    if (valueMs <= 0) {
        return;
    }
    const std::string day = GetUtcDay();
    const std::string board = "daily_rando_" + day;
    pcc::leaderboard::Store store = LoadDailyLocalStore();
    if (store.Add(board, valueMs, day, false, MAX_BOARD_ROWS) > 0) {
        SaveDailyLocalStore(store);
    }
    if (seed == ComputeDailySeed(day) && pce_GetOption("leaderboards.online") != 0 &&
        pce_GetOption("leaderboards.submit") != 0) {
        StartSubmitLocalBest(board);
    }
}

void Done() { as::Context::current()->done(); }

bool AsIsOnlineEnabled() {
    Done();
    return pce_GetOption("leaderboards.online") != 0;
}

as::string AsGetDailySeed() {
    Done();
    return as::string(ComputeDailySeed(GetUtcDay()).c_str());
}

as::string AsGetDailyBoardKey() {
    Done();
    return as::string(GetDailyBoardKey().c_str());
}

void AsRefreshBoard(const as::string& board) {
    Done();
    StartFetchBoard(board.c_str());
}

s32 AsGetOnlineCount(const as::string& board) {
    Done();
    LoadCacheOnce();
    const auto it = s_Caches.find(board.c_str());
    return (it != s_Caches.end() && IsOnlineBoardEnabled(board.c_str())) ? static_cast<s32>(it->second.entries.size()) : 0;
}

as::string AsGetOnlineLine(const as::string& board, s32 place) {
    Done();
    LoadCacheOnce();
    const auto it = s_Caches.find(board.c_str());
    if (it == s_Caches.end() || place < 0 || static_cast<size_t>(place) >= it->second.entries.size()) {
        return as::string("");
    }
    const OnlineEntry& e = it->second.entries[static_cast<size_t>(place)];
    const int rank = e.rank > 0 ? e.rank : (place + 1);
    const std::string line = std::to_string(rank) + ". " + e.name + "  " + FormatScore(board.c_str(), e.value) +
                             (e.day.empty() ? "" : ("  " + e.day));
    return as::string(line.c_str());
}

void AsRecordDaily(const as::string& seed, s32 valueMs) {
    Done();
    RecordDailyResult(seed.c_str(), valueMs);
}

features::EachFrame s_Frame(DrainFinished);
features::OnButton s_OpenBoardView("leaderboards.board_view", OpenBoardMenu);

as::RegisterNamespace s_Ns("leaderboards");
as::RegisterGlobalFunction s_IsOnlineEnabled("leaderboards", asFUNCTION(AsIsOnlineEnabled), "bool IsOnlineEnabled()");
as::RegisterGlobalFunction s_GetDailySeed("leaderboards", asFUNCTION(AsGetDailySeed), "string GetDailySeed()");
as::RegisterGlobalFunction s_GetDailyBoardKey("leaderboards", asFUNCTION(AsGetDailyBoardKey), "string GetDailyBoardKey()");
as::RegisterGlobalFunction s_RefreshBoard("leaderboards", asFUNCTION(AsRefreshBoard), "void RefreshBoard(const string& board)");
as::RegisterGlobalFunction s_GetOnlineCount("leaderboards", asFUNCTION(AsGetOnlineCount), "int GetOnlineCount(const string& board)");
as::RegisterGlobalFunction s_GetOnlineLine("leaderboards", asFUNCTION(AsGetOnlineLine), "string GetOnlineLine(const string& board, int place)");
as::RegisterGlobalFunction s_RecordDaily("leaderboards", asFUNCTION(AsRecordDaily), "void RecordDaily(const string& seed, int milliseconds)");

}  // namespace
}  // namespace leaderboards
}  // namespace pce
