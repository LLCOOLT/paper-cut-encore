#include "pcc/leaderboard.h"

#include "check.h"

using namespace pcc::leaderboard;

int main() {
    Store store;
    CHECK(store.Count("pit") == 0);
    CHECK(store.Get("pit", 0) == nullptr);
    CHECK(store.GetBoardNames().empty());

    // Higher is better: descending sort and 1-based rank.
    CHECK(store.Add("score", 100, "2026-01-01", true, 3) == 1);
    CHECK(store.Add("score", 50, "2026-01-02", true, 3) == 2);
    CHECK(store.Add("score", 75, "2026-01-03", true, 3) == 2);
    CHECK(store.Add("score", 10, "2026-01-04", true, 3) == 0);  // below top 3
    CHECK(store.Count("score") == 3);
    CHECK(store.Get("score", 0)->value == 100);
    CHECK(store.Get("score", 1)->value == 75);
    CHECK(store.Get("score", 1)->day == "2026-01-03");
    CHECK(store.Get("score", 2)->value == 50);
    CHECK(store.Get("score", 3) == nullptr);

    // Lower is better (speedruns): ascending sort.
    CHECK(store.Add("time", 1200, "2026-01-01", false, 3) == 1);
    CHECK(store.Add("time", 900, "2026-01-02", false, 3) == 1);
    CHECK(store.Add("time", 1500, "2026-01-03", false, 3) == 3);
    CHECK(store.Add("time", 2000, "2026-01-04", false, 3) == 0);
    CHECK(store.Get("time", 0)->value == 900);
    CHECK(store.Get("time", 1)->value == 1200);
    CHECK(store.Get("time", 2)->value == 1500);

    // Tie keeps earlier entry ahead of later entry.
    CHECK(store.Add("tie", 42, "2026-01-01", true, 3) == 1);
    CHECK(store.Add("tie", 42, "2026-01-02", true, 3) == 2);
    CHECK(store.Get("tie", 0)->day == "2026-01-01");
    CHECK(store.Get("tie", 1)->day == "2026-01-02");

    // Round-trip serialization.
    const std::string saved = store.SaveText();
    Store loaded;
    loaded.LoadText(saved);
    CHECK(loaded.GetBoardNames().size() == 3);
    CHECK(loaded.Count("score") == 3);
    CHECK(loaded.Get("score", 0)->value == 100);
    CHECK(loaded.Get("score", 2)->value == 50);
    CHECK(loaded.Get("time", 0)->value == 900);
    CHECK(loaded.Get("tie", 1)->day == "2026-01-02");

    // Clear resets everything.
    loaded.Clear();
    CHECK(loaded.GetBoardNames().empty());
    CHECK(loaded.Count("score") == 0);

    return Finish();
}
