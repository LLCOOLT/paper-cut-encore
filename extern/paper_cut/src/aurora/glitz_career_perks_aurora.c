/* The Glitz Pit career's sponsors (core/include/port/glitz_career.h): the fans each needs and its badge's name. The badges
 * themselves and the career: port/src/aurora/glitz_career_aurora.c kPerks, in this order. */
#include "port/glitz_career_perks.h"

/* its badge as the game calls it (UTF-8), once the game's side has read them */
char gPortGlitzCareerPerkNames[GLITZ_CAREER_PERKS][48];

static const struct {
    int fans;
    const char* english;
} kPerks[GLITZ_CAREER_PERKS] = {
    {100, "Happy Heart"},
    {300, "Super Appeal"},
    {600, "Charge"},
    {1000, "Flower Saver"},
    {1600, "Damage Dodge"},
    {2500, "Power Plus"},
    {3500, "HP Plus"},
    {4500, "Pretty Lucky"},
};

int portGlitzCareerPerkFans(int i) {
    return i >= 0 && i < GLITZ_CAREER_PERKS ? kPerks[i].fans : 0;
}

const char* portGlitzCareerPerkName(int i) {
    if (i < 0 || i >= GLITZ_CAREER_PERKS) {
        return "";
    }
    return gPortGlitzCareerPerkNames[i][0] != 0 ? gPortGlitzCareerPerkNames[i] : kPerks[i].english;
}
