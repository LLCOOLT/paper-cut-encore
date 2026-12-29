#include "pcc/achievements.h"

#include "check.h"

using namespace pcc::achievements;

int main() {
    Record rec;
    CHECK(rec.EarnedCount() == 0);
    CHECK(rec.WornCount() == 0);
    CHECK(!rec.IsDirty());

    // Earn and unlock queue.
    CHECK(rec.Earn("chapter1", "2026-01-10"));
    CHECK(!rec.Earn("chapter1", "2026-01-11"));  // already earned
    CHECK(rec.IsEarned("chapter1"));
    CHECK(rec.GetEarnedDate("chapter1") == "2026-01-10");
    CHECK(rec.GetEarnedDate("missing").empty());
    CHECK(rec.EarnedCount() == 1);
    CHECK(rec.IsDirty());

    std::string id;
    CHECK(rec.TakeUnlocked(&id));
    CHECK(id == "chapter1");
    CHECK(!rec.TakeUnlocked(&id));

    // Counters.
    CHECK(rec.GetCounter("superguards") == 0);
    rec.AddCounter("superguards", 3);
    rec.AddCounter("superguards", 2);
    CHECK(rec.GetCounter("superguards") == 5);
    rec.SetCounter("stylish", 10);
    CHECK(rec.GetCounter("stylish") == 10);
    rec.ClearDirty();
    rec.AddCounter("superguards", 0);
    rec.SetCounter("stylish", 10);
    CHECK(!rec.IsDirty());

    // Worn items.
    CHECK(rec.AddWorn("ITEM_BADGE_POWER_BOUNCE"));
    CHECK(!rec.AddWorn("ITEM_BADGE_POWER_BOUNCE"));
    CHECK(rec.HasWorn("ITEM_BADGE_POWER_BOUNCE"));
    CHECK(rec.WornCount() == 1);
    CHECK(rec.IsDirty());

    // Round-trip serialization.
    const std::string saved = rec.SaveText();
    Record loaded;
    loaded.LoadText(saved);
    CHECK(!loaded.IsDirty());
    CHECK(loaded.EarnedCount() == 1);
    CHECK(loaded.GetEarnedDate("chapter1") == "2026-01-10");
    CHECK(loaded.GetCounter("superguards") == 5);
    CHECK(loaded.GetCounter("stylish") == 10);
    CHECK(loaded.HasWorn("ITEM_BADGE_POWER_BOUNCE"));
    CHECK(loaded.WornCount() == 1);

    // Clear resets everything.
    loaded.Clear();
    CHECK(loaded.EarnedCount() == 0);
    CHECK(loaded.GetCounter("superguards") == 0);
    CHECK(loaded.WornCount() == 0);

    return Finish();
}
