#pragma once
// Native mods' code before, after or instead of a game function (features/code_mods/hooks.cpp has the list of names).
//
// At the top of the function, with its own name in the GameCube game, which is what mods know:
//     PCE_MOD_HOOK("pouchRemoveItem", bool, removeItem(id), this, id)
// Without a mod that asked for it, that is one look at a number.

#include <type_traits>
#include <vector>

struct pce_ModHook {
    std::vector<void*> before, after;
    void* instead = nullptr;
    void* original = nullptr;  // for a replacement to call
    bool isOwn = false;        // the game's own function is to run now
    bool isWanted = false;     // a mod has asked for it

    /** Whether the mods' code has to run around this call. */
    bool takes() {
        if (isOwn) {
            isOwn = false;
            return false;
        }
        return isWanted;
    }

    /** int before(R* result, A*...): not 0 leaves the function out. void after(R* result, A...). Without a result there is no such parameter. */
    template <class Tag, class R, class Own, class... A>
    R run(const Own& ownFunction, A... a) {
        // For a replacement, too: the game's own function, past the mods' code.
        static R (*own)(A...);
        static pce_ModHook* self;
        own = ownFunction;
        self = this;
        original = reinterpret_cast<void*>(+[](A... values) -> R {
            self->isOwn = true;
            return own(values...);
        });
        if constexpr (std::is_void<R>::value) {
            bool isOut = false;
            for (size_t i = 0; i < before.size() && !isOut; i++) {
                isOut = reinterpret_cast<int (*)(A*...)>(before[i])(&a...) != 0;
            }
            if (!isOut && instead != nullptr) {
                reinterpret_cast<void (*)(A...)>(instead)(a...);
            } else if (!isOut) {
                isOwn = true;
                own(a...);
            }
            for (size_t i = 0; i < after.size(); i++) {
                reinterpret_cast<void (*)(A...)>(after[i])(a...);
            }
        } else {
            R result = R();
            bool isOut = false;
            for (size_t i = 0; i < before.size() && !isOut; i++) {
                isOut = reinterpret_cast<int (*)(R*, A*...)>(before[i])(&result, &a...) != 0;
            }
            if (!isOut && instead != nullptr) {
                result = reinterpret_cast<R (*)(A...)>(instead)(a...);
            } else if (!isOut) {
                isOwn = true;
                result = own(a...);
            }
            for (size_t i = 0; i < after.size(); i++) {
                reinterpret_cast<void (*)(R*, A...)>(after[i])(&result, a...);
            }
            return result;
        }
    }
};

/** The hook of the function with this name; null when there is none of that name. */
pce_ModHook* pce_GetModHook(const char* function);

/** `own`: the function itself, for a method a lambda that calls it. */
#define PCE_MOD_HOOK(name, R, own, ...)                      \
    {                                                        \
        struct Tag {};                                       \
        static pce_ModHook& s_Hook = *pce_GetModHook(name);  \
        if (s_Hook.takes()) {                                \
            return s_Hook.run<Tag, R>(own, __VA_ARGS__);     \
        }                                                    \
    }
