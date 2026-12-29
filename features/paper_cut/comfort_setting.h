#pragma once
// The value of one of Paper Cut's settings (extern/paper_cut), for the code of this game that acts on it. Paper Cut's row is
// the only switch of it, so an online host's rules, a run's or console-accurate mode hold here as they do there.

namespace pce {
namespace paper_cut {

/** A static object of this type finds the value once and reads it in place from then on. */
class Setting {
public:
    explicit constexpr Setting(const char* key) : m_Key(key) {}
    /** Quick enough for every frame. 0 while nobody has declared the setting. */
    int Get() const;
    bool IsOn() const { return Get() != 0; }
    /** As the player would on its row: kept in the file, too. */
    void Set(int value) const;

private:
    const char* m_Key;
    mutable int* m_Value = nullptr;
};

}  // namespace paper_cut
}  // namespace pce
