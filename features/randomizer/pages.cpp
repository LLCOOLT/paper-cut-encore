// The randomizer's pages in the game's message window: the seed, the places, a plan of the player's own and the seeds
// played. The row "open" of the options opens them.
#include <algorithm>
#include <map>
#include <set>

#include "clipboard.h"
#include "encore/features.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "paper_cut/settings_tab.h"
#include "places.h"
#include "played.h"
#include "seed.h"
#include "tool_kit/tools.h"

namespace pce {
namespace randomizer {
namespace {

using features::ToWide;
using tools::Format;
using tools::List;
typedef std::vector<List::Row> Rows;

std::u16string GetText(const std::string& label) { return tools::GetText(label.c_str()); }
std::u16string Number(int number) { return ToWide(std::to_string(number)); }

void OpenText(const std::u16string& text) {
    List page;
    page.text = [text] { return text; };
    page.rows = [] { return Rows(); };
    tools::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// The places, area by area
// ---------------------------------------------------------------------------------------------------------------------

/** The areas with at least one of the places `takes` accepts, in the order of their names. */
std::vector<std::pair<std::u16string, std::string>> GetAreas(const std::function<bool(size_t)>& takes) {
    std::set<std::pair<std::u16string, std::string>> areas;
    const Table& table = GetTable();
    for (size_t i = 0; i < table.places.size(); i++) {
        if (takes(i)) {
            const std::string area = GetArea(table.places[i]);
            areas.insert({GetAreaName(area), area});
        }
    }
    return std::vector<std::pair<std::u16string, std::string>>(areas.begin(), areas.end());
}

std::vector<size_t> GetPlaces(const std::string& area, const std::function<bool(size_t)>& takes) {
    std::vector<size_t> places;
    const Table& table = GetTable();
    for (size_t i = 0; i < table.places.size(); i++) {
        if (takes(i) && GetArea(table.places[i]) == area) {
            places.push_back(i);
        }
    }
    std::sort(places.begin(), places.end(), [](size_t a, size_t b) { return GetPlaceName(a) < GetPlaceName(b); });
    return places;
}

bool IsInSeed(size_t place) {
    const Game* game = GetGame();
    return game != nullptr && game->result.isShuffled[place];
}

void OpenTrackerArea(const std::string& area) {
    List page;
    page.text = [area] { return Format(GetText("RANDOMIZER_TRACKER_AREA"), {GetAreaName(area)}); };
    page.rows = [area] {
        Rows rows;
        for (size_t place : GetPlaces(area, IsInSeed)) {
            const bool isFound = IsFound(place);
            const std::u16string item = isFound ? GetItemName(GetGame()->result.items[place]) : GetText("RANDOMIZER_NOT_FOUND");
            rows.push_back({GetPlaceName(place), [place, item] { OpenText(GetPlaceName(place) + u"\n" + item); }});
            if (isFound) {
                rows.back().text = Format(GetText("RANDOMIZER_FOUND"), {rows.back().text});
            }
        }
        return rows;
    };
    tools::OpenList(page);
}

void OpenTracker() {
    List page;
    page.text = [] {
        const Game* game = GetGame();
        return game == nullptr ? std::u16string() : Format(GetText("RANDOMIZER_TRACKER_ABOUT"), {Number(CountFound(*game)), Number(game->result.shuffled)});
    };
    page.rows = [] {
        Rows rows;
        for (const auto& area : GetAreas(IsInSeed)) {
            int found = 0;
            const std::vector<size_t> places = GetPlaces(area.second, IsInSeed);
            for (size_t place : places) {
                found += IsFound(place);
            }
            const std::string id = area.second;
            rows.push_back({Format(GetText("RANDOMIZER_COUNT"), {area.first, Number(found), Number(static_cast<int>(places.size()))}), [id] { OpenTrackerArea(id); }});
        }
        return rows;
    };
    tools::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// The next seed
// ---------------------------------------------------------------------------------------------------------------------

/** The options, but also the error if they make no seed. */
Options GetChecked(Error* error) {
    const Options options = GetNextOptions();
    *error = Generate(GetTable().places, options).error;
    return options;
}

void UseText(const std::string& text) {
    if (text.compare(0, 3, "PCE") == 0) {
        OpenText(GetText(UseLink(text) ? "RANDOMIZER_LINK_USED" : "RANDOMIZER_LINK_BAD"));
    } else if (!CleanSeed(text).empty()) {
        SetNextSeed(GetSeedBase(CleanSeed(text)));
    }
}

void OpenSeed() {
    List page;
    page.text = [] {
        Error error;
        const Options options = GetChecked(&error);
        return Format(GetText("RANDOMIZER_SEED_ABOUT"), {ToWide(options.seed)}) + (error != ERROR_NONE ? u"\n" + GetText(GetErrorLabel(error)) : u"");
    };
    page.rows = [] {
        return Rows{
            {GetText("RANDOMIZER_SEED_NEW"), [] { SetNextSeed(""); }},
            {GetText("RANDOMIZER_SEED_TYPE"), [] {
                std::string text;
                if (tools::AskText(GetText("RANDOMIZER_SEED_TYPE_ABOUT"), 500, &text)) {
                    UseText(text);
                }
            }},
            {GetText("RANDOMIZER_LINK_COPY"), [] {
                const std::string link = WriteLink(GetNextOptions());
                OpenText(Format(GetText(WriteClipboard(link) ? "RANDOMIZER_LINK_COPIED" : "RANDOMIZER_LINK_SHOWN"), {ToWide(link.substr(0, 60))}));
            }},
            {GetText("RANDOMIZER_LINK_PASTE"), [] {
                std::string text;
                if (ReadClipboard(&text) && text.compare(0, 3, "PCE") == 0) {
                    UseText(text.substr(0, text.find_first_of(" \r\n\t")));
                } else {
                    OpenText(GetText("RANDOMIZER_LINK_BAD"));
                }
            }},
        };
    };
    tools::OpenList(page);
}

void OpenShuffleThis() {
    List page;
    page.text = [] { return GetText("RANDOMIZER_THIS_ABOUT"); };
    page.rows = [] {
        return Rows{{GetText("RANDOMIZER_THIS_YES"), [] {
            tools::LeaveList();
            const Error error = StartGame(true);
            OpenText(GetText(error == ERROR_NONE ? "RANDOMIZER_THIS_DONE" : GetErrorLabel(error)));
        }}};
    };
    tools::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// Plan your own: places that are given their item by the player
// ---------------------------------------------------------------------------------------------------------------------

/** Whether a place takes part with the options as they are now. */
bool IsPlannable(size_t place) {
    unsigned pools = 0;
    for (const auto& choice : {std::make_pair("randomizer.badges", POOL_BADGES), std::make_pair("randomizer.items", POOL_ITEMS),
                               std::make_pair("randomizer.star_pieces", POOL_STAR_PIECES), std::make_pair("randomizer.shine_sprites", POOL_SHINE_SPRITES),
                               std::make_pair("randomizer.pit", POOL_PIT)}) {
        pools |= pce_GetOption(choice.first) != 0 ? choice.second : 0;
    }
    return (GetTable().places[place].pools & ~pools) == 0;
}

std::string FindPlanned(const Plan& plan, size_t place) {
    const uint32_t number = GetNumber(GetTable().places[place].flag);
    for (const std::pair<uint32_t, uint32_t>& entry : plan) {
        if (entry.first == number) {
            for (const Place& other : GetTable().places) {
                if (GetNumber(other.item) == entry.second) {
                    return other.item;
                }
            }
        }
    }
    return "";
}

void SetPlanned(size_t place, const std::string& item) {
    Plan plan = GetNextOptions().plan;
    const uint32_t number = GetNumber(GetTable().places[place].flag);
    plan.erase(std::remove_if(plan.begin(), plan.end(), [number](const std::pair<uint32_t, uint32_t>& entry) { return entry.first == number; }), plan.end());
    if (!item.empty()) {
        plan.push_back({number, GetNumber(item)});
    }
    SetNextPlan(plan);
}

/** The items that are still free with the plan as it is, and how many there are of each. */
std::map<std::string, int> GetFreeItems(unsigned pool) {
    const Plan plan = GetNextOptions().plan;
    std::map<std::string, int> items;
    for (size_t i = 0; i < GetTable().places.size(); i++) {
        if (IsPlannable(i)) {
            items[GetTable().places[i].item]++;
        }
    }
    for (auto item = items.begin(); item != items.end();) {
        for (const std::pair<uint32_t, uint32_t>& entry : plan) {
            item->second -= entry.second == GetNumber(item->first);
        }
        item = item->second <= 0 || GetPool(item->first) != pool ? items.erase(item) : std::next(item);
    }
    return items;
}

void OpenPlanItems(size_t place, unsigned pool) {
    List page;
    page.text = [place] { return Format(GetText("RANDOMIZER_PLAN_ITEM"), {GetPlaceName(place)}); };
    page.rows = [place, pool] {
        Rows rows;
        for (const auto& item : GetFreeItems(pool)) {
            const std::string id = item.first;
            rows.push_back({Format(GetText("RANDOMIZER_PLAN_LEFT"), {GetItemName(id), Number(item.second)}), [place, id] {
                SetPlanned(place, id);
                // Back over the kinds of items to the places.
                tools::LeaveList();
                tools::LeaveList();
            }});
        }
        std::sort(rows.begin(), rows.end(), [](const List::Row& a, const List::Row& b) { return a.text < b.text; });
        return rows;
    };
    tools::OpenList(page);
}

void OpenPlanPlace(size_t place) {
    List page;
    page.text = [place] {
        return Format(GetText("RANDOMIZER_PLAN_PLACE"), {GetPlaceName(place), GetItemName(GetTable().places[place].item)});
    };
    page.rows = [place] {
        Rows rows;
        if (!FindPlanned(GetNextOptions().plan, place).empty()) {
            rows.push_back({GetText("RANDOMIZER_PLAN_REMOVE"), [place] {
                SetPlanned(place, "");
                tools::LeaveList();
            }});
        }
        const std::pair<unsigned, const char*> pools[] = {{POOL_BADGES, "RANDOMIZER_BADGES"}, {POOL_ITEMS, "RANDOMIZER_ITEMS"},
                                                          {POOL_STAR_PIECES, "RANDOMIZER_STAR_PIECES"}, {POOL_SHINE_SPRITES, "RANDOMIZER_SHINE_SPRITES"}};
        for (const auto& pool : pools) {
            const unsigned bit = pool.first;
            if (!GetFreeItems(bit).empty()) {
                rows.push_back({GetText(pool.second), [place, bit] { OpenPlanItems(place, bit); }});
            }
        }
        return rows;
    };
    tools::OpenList(page);
}

/** The places of an area, or with none all the planned ones, each with its planned item. */
void OpenPlanPlaces(const std::string& area) {
    List page;
    page.text = [area] { return area.empty() ? GetText("RANDOMIZER_PLAN_PLANNED") : Format(GetText("RANDOMIZER_PLAN_AREA"), {GetAreaName(area)}); };
    page.rows = [area] {
        Rows rows;
        const Plan plan = GetNextOptions().plan;
        std::vector<size_t> places;
        if (!area.empty()) {
            places = GetPlaces(area, IsPlannable);
        } else {
            for (size_t i = 0; i < GetTable().places.size(); i++) {
                if (!FindPlanned(plan, i).empty()) {
                    places.push_back(i);
                }
            }
        }
        for (size_t place : places) {
            const std::string item = FindPlanned(plan, place);
            rows.push_back({GetPlaceName(place), [place] { OpenPlanPlace(place); }});
            if (!item.empty()) {
                rows.back().text += u" = " + GetItemName(item);
            }
        }
        return rows;
    };
    tools::OpenList(page);
}

void OpenPlan() {
    List page;
    page.text = [] {
        Error error;
        const Options options = GetChecked(&error);
        return Format(GetText("RANDOMIZER_PLAN_ABOUT"), {Number(static_cast<int>(options.plan.size()))}) +
               (error != ERROR_NONE ? u"\n" + GetText(GetErrorLabel(error)) : u"");
    };
    page.rows = [] {
        Rows rows;
        if (!GetNextOptions().plan.empty()) {
            rows.push_back({GetText("RANDOMIZER_PLAN_SHOW"), [] { OpenPlanPlaces(""); }});
            rows.push_back({GetText("RANDOMIZER_PLAN_CLEAR"), [] { SetNextPlan(Plan()); }});
        }
        for (const auto& area : GetAreas(IsPlannable)) {
            const std::string id = area.second;
            rows.push_back({area.first, [id] { OpenPlanPlaces(id); }});
        }
        return rows;
    };
    tools::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// Seeds you've played
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetSeedOf(const Played& played) {
    Options options;
    return ToWide(ReadLink(played.link, &options) ? options.seed : played.link.substr(0, 24));
}

void OpenPlayedSeed(const Played& played) {
    List page;
    page.text = [played] {
        char time[16];
        snprintf(time, sizeof(time), "%d:%02d", played.minutes / 60, played.minutes % 60);
        return Format(GetText(played.isFinished ? "RANDOMIZER_PLAYED_FINISHED" : "RANDOMIZER_PLAYED_SEED"),
                      {GetSeedOf(played), ToWide(played.day), Number(played.stars), Number(played.found), Number(played.places), ToWide(time)});
    };
    page.rows = [played] {
        return Rows{
            {GetText("RANDOMIZER_PLAYED_AGAIN"), [played] { OpenText(GetText(UseLink(played.link) ? "RANDOMIZER_LINK_USED" : "RANDOMIZER_LINK_BAD")); }},
            {GetText("RANDOMIZER_LINK_COPY"), [played] {
                OpenText(Format(GetText(WriteClipboard(played.link) ? "RANDOMIZER_LINK_COPIED" : "RANDOMIZER_LINK_SHOWN"), {ToWide(played.link.substr(0, 60))}));
            }},
        };
    };
    tools::OpenList(page);
}

void OpenPlayed() {
    List page;
    page.text = [] { return GetText(ReadPlayed().empty() ? "RANDOMIZER_PLAYED_NONE" : "RANDOMIZER_PLAYED_ABOUT"); };
    page.rows = [] {
        Rows rows;
        for (const Played& played : ReadPlayed()) {
            rows.push_back({ToWide(played.day + "  ") + GetSeedOf(played), [played] { OpenPlayedSeed(played); }});
        }
        return rows;
    };
    tools::OpenList(page);
}

// ---------------------------------------------------------------------------------------------------------------------

void OpenFirstPage() {
    List page;
    page.text = [] {
        const Game* game = GetGame();
        if (game != nullptr && game->isFromServer) {
            return Format(GetText("RANDOMIZER_FILE_SERVER"), {Number(CountFound(*game)), Number(game->result.shuffled)});
        }
        return game == nullptr ? GetText("RANDOMIZER_FILE_OFF") : Format(GetText("RANDOMIZER_FILE_ON"), {ToWide(game->options.seed), Number(CountFound(*game)), Number(game->result.shuffled)});
    };
    page.rows = [] {
        Rows rows;
        if (GetGame() != nullptr) {
            rows.push_back({GetText("RANDOMIZER_TRACKER"), OpenTracker});
        } else {
            rows.push_back({GetText("RANDOMIZER_THIS"), OpenShuffleThis});
        }
        rows.push_back({GetText("RANDOMIZER_SEED"), OpenSeed});
        rows.push_back({GetText("RANDOMIZER_PLAN"), OpenPlan});
        rows.push_back({GetText("RANDOMIZER_PLAYED"), OpenPlayed});
        return rows;
    };
    tools::OpenList(page);
}

void Update() {
    if (tools::IsInGame() && !features::IsModeOn() && tools::TakeAction("randomizer.open")) {
        if (GetGame() != nullptr) {  // (a file shuffled by an older version: its own list)
            OpenFirstPage();
        } else {
            pce_OpenPaperCutSettings("Randomizer", nullptr);
        }
    }
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace randomizer
}  // namespace pce
