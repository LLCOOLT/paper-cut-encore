// Letters from friends (port/letters_game.h): what Paper Cut's own code for them asks of the online play here.
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <random>

#include "online/online.h"
#include "port/letters_game.h"
#include "port/notes.h"
#include "port/statesync.h"

extern "C" void portCoopNotice(const char* english);

extern "C" {

int portLettersRandom(void* out, size_t n) {
    std::random_device device;
    for (size_t i = 0; i < n; i += sizeof(uint32_t)) {
        const uint32_t number = device();
        memcpy(static_cast<char*>(out) + i, &number, std::min(sizeof(number), n - i));
    }
    return 1;
}

unsigned long long portLettersMs(void) {
    return static_cast<unsigned long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

int portLettersPlayer(int p) {
    const pce::online::Room& room = pce::online::GetRoom();
    if (!room.isInRoom() || p < 1 || p > 4) {
        return 0;
    }
    return p - 1 == room.getSeat() ? -1 : room.getPlayer(p - 1).isHere ? 1 : 0;
}

void portLettersSay(const char* address) { portStateSyncMailSay(address); }

int portLettersPhrase(int phrase, int word, int* kept) {
    if (phrase < 0 || phrase >= portNotePhraseCount() || word < 0 || word >= portNoteWordCount()) {
        return 0;
    }
    *kept = portNotePhraseTakesWord(phrase) ? word : 0;
    return 1;
}

void portLettersNotice(const char* english) { portCoopNotice(english); }

int portLettersTestAsk(const char*, const char*, char*, size_t) { return 0; }

}  // extern "C"
