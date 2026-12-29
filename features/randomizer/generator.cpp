#include "generator.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <map>

namespace pce {
namespace randomizer {
namespace {

/** xoshiro256** started by splitmix64. The random numbers of the standard library differ between systems. */
class Random {
public:
    explicit Random(uint64_t seed) {
        for (uint64_t& part : m_State) {
            seed += 0x9E3779B97F4A7C15ull;
            uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            part = z ^ (z >> 31);
        }
    }

    /** A number from 0 to `count` - 1, each as likely as the others. */
    uint64_t below(uint64_t count) {
        const uint64_t limit = UINT64_MAX - UINT64_MAX % count;
        uint64_t value;
        do {
            value = next();
        } while (value >= limit);
        return value % count;
    }

private:
    static uint64_t Rotate(uint64_t value, int bits) { return value << bits | value >> (64 - bits); }

    uint64_t next() {
        const uint64_t result = Rotate(m_State[1] * 5, 7) * 9;
        const uint64_t t = m_State[1] << 17;
        m_State[2] ^= m_State[0];
        m_State[3] ^= m_State[1];
        m_State[1] ^= m_State[2];
        m_State[0] ^= m_State[3];
        m_State[2] ^= t;
        m_State[3] = Rotate(m_State[3], 45);
        return result;
    }

    uint64_t m_State[4];
};

uint64_t GetHash(const std::string& text) {
    uint64_t hash = 0xCBF29CE484222325ull;
    for (unsigned char c : text) {
        hash = (hash ^ c) * 0x100000001B3ull;
    }
    return hash;
}

const char DIGITS[] = "0123456789abcdefghijklmnopqrstuvwxyz";

std::string ToBase36(uint32_t number) {
    std::string text;
    do {
        text.insert(text.begin(), DIGITS[number % 36]);
        number /= 36;
    } while (number != 0);
    return text;
}

bool FromBase36(const std::string& text, uint32_t* number) {
    char* end;
    const unsigned long long value = strtoull(text.c_str(), &end, 36);
    *number = static_cast<uint32_t>(value);
    return !text.empty() && text[0] != '-' && *end == '\0' && value <= UINT32_MAX;
}

}  // namespace

Result Generate(const std::vector<Place>& places, const Options& options) {
    Result result;
    result.isShuffled.resize(places.size());
    std::map<uint32_t, size_t> byNumber;
    std::vector<std::string> pool;
    for (size_t i = 0; i < places.size(); i++) {
        result.items.push_back(places[i].item);
        const bool isKept = i < options.kept.size() && options.kept[i];
        if ((places[i].pools & ~options.pools) == 0 && !isKept) {
            result.isShuffled[i] = true;
            byNumber[GetNumber(places[i].flag)] = i;
            pool.push_back(places[i].item);
        }
    }
    result.shuffled = static_cast<int>(pool.size());
    if (pool.empty()) {
        result.error = ERROR_EMPTY;
        return result;
    }

    std::vector<bool> isPlanned(places.size());
    for (const std::pair<uint32_t, uint32_t>& entry : options.plan) {
        const auto place = byNumber.find(entry.first);
        if (place == byNumber.end() || isPlanned[place->second]) {
            result.error = ERROR_PLAN_PLACE;
            return result;
        }
        const auto item = std::find_if(pool.begin(), pool.end(), [&entry](const std::string& name) { return GetNumber(name) == entry.second; });
        if (item == pool.end()) {
            result.error = ERROR_PLAN_ITEM;
            return result;
        }
        result.items[place->second] = *item;
        isPlanned[place->second] = true;
        pool.erase(item);
    }

    Random random(GetHash(options.seed + "/" + std::to_string(options.pools)));
    for (size_t i = pool.size(); i > 1; i--) {
        std::swap(pool[i - 1], pool[random.below(i)]);
    }
    for (size_t i = 0; i < places.size(); i++) {
        if (result.isShuffled[i]) {
            if (!isPlanned[i]) {
                result.items[i] = pool.back();
                pool.pop_back();
            }
            result.moved += result.items[i] != places[i].item;
        }
    }
    return result;
}

uint32_t GetNumber(const std::string& name) {
    uint32_t hash = 0x811C9DC5;
    for (unsigned char c : name) {
        hash = (hash ^ c) * 0x01000193;
    }
    return hash;
}

std::string CleanSeed(const std::string& text) {
    std::string seed;
    for (char c : text) {
        if ('a' <= c && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
        if ((('A' <= c && c <= 'Z') || ('0' <= c && c <= '9') || c == '-' || c == '~') && seed.size() < SEED_LENGTH) {
            seed += c;
        }
    }
    return seed;
}

std::string MakeSeed(uint64_t chance) {
    // Without the characters that are easily taken for others.
    const char letters[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    Random random(chance);
    std::string seed;
    for (int i = 0; i < 10; i++) {
        seed += letters[random.below(sizeof(letters) - 1)];
    }
    return seed;
}

std::string WritePlan(const Plan& plan) {
    std::string text;
    for (const std::pair<uint32_t, uint32_t>& entry : plan) {
        text += (text.empty() ? "" : ",") + ToBase36(entry.first) + "." + ToBase36(entry.second);
    }
    return text;
}

bool ReadPlan(const std::string& text, Plan* plan) {
    plan->clear();
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find(',', start), text.size());
        const size_t point = text.find('.', start);
        std::pair<uint32_t, uint32_t> entry;
        if (point >= end || !FromBase36(text.substr(start, point - start), &entry.first) ||
            !FromBase36(text.substr(point + 1, end - point - 1), &entry.second)) {
            return false;
        }
        plan->push_back(entry);
        start = end + 1;
    }
    return true;
}

std::string GetPlanId(const Plan& plan) {
    char id[16];
    snprintf(id, sizeof(id), "%08X", GetNumber(WritePlan(plan)));
    return id;
}

std::string GetSeedBase(const std::string& seed) { return seed.substr(0, seed.find('~')); }

std::string GetSeedPlanId(const std::string& seed) {
    const size_t at = seed.find('~');
    return at == std::string::npos ? "" : seed.substr(at + 1);
}

std::string WriteLink(const Options& options) {
    char start[32];
    snprintf(start, sizeof(start), "PCE%d-%X-", VERSION, options.pools);
    return start + options.seed + (options.plan.empty() ? "" : "|" + WritePlan(options.plan));
}

bool ReadLink(const std::string& text, Options* options) {
    int version, length = 0;
    unsigned pools;
    if (sscanf(text.c_str(), "PCE%d-%X-%n", &version, &pools, &length) != 2 || length == 0 || version != VERSION ||
        (pools & ~static_cast<unsigned>(POOL_ALL)) != 0) {
        return false;
    }
    const size_t bar = std::min(text.find('|'), text.size());
    Options read;
    read.pools = pools;
    read.seed = CleanSeed(text.substr(length, bar - length));
    if (read.seed.empty() || (bar < text.size() && !ReadPlan(text.substr(bar + 1), &read.plan))) {
        return false;
    }
    // A plan and the seed that names it belong together.
    const std::string id = GetSeedPlanId(read.seed);
    if (read.plan.empty() ? !id.empty() && bar < text.size() : id != GetPlanId(read.plan)) {
        return false;
    }
    *options = read;
    return true;
}

}  // namespace randomizer
}  // namespace pce
