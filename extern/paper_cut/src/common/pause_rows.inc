/* The Settings tab's pages without a window to draw them in: the rows of the Settings home and of every tab's page
 * (its strip of sub-tabs, its groups' headings, a mode's or a setting's panel, the features' forms), what each row is
 * called, its value, its change by left, right or A, its help, the search's results, Go there, and the walk over the
 * home's keys and columns.
 *
 * Shared: each game's Settings tab includes this file once, in the one source file that draws the tab (Paper Cut's
 * port/src/aurora/pause_settings_aurora.c, Encore's features/paper_cut/settings_tab.cpp). It is a part of that file
 * and not a source file of its own, because the page shown is one state that the drawing, the pointer and the rows all
 * read. It builds as C and as C++.
 *
 * The file that includes it gives, before the include:
 *   the headers of port/include/port used here, <math.h>, <stdio.h>, <stdlib.h>, <string.h> and the types s32, u32, f32;
 *   PORT_GAME_ID          the disc's id (the JP release's marks between names)
 *   psndSFXOn(id)         a menu sound: 0x20005 the cursor, 0x20012 A, 0x20013 B, 0x20014 the buzzer
 *   fieldHere()           1 while Mario walks in a room (no battle, no title, not the second screen's menu)
 *   portConsoleAccurateLockedValue, portConsoleAccurateWhy   (console_accurate.cpp)
 *   VISIBLE               the lines of rows in view on a page
 *   HOME_MAX, HOME_TOP, HOME_KEY_H, HOME_KEY_GAP   the home's most rows, its quick keys' top, their height and gap
 * and declares, to define them after it (static, as they need Row and HomeLayout from here):
 *   typedef struct Row Row; typedef struct HomeLayout HomeLayout;
 *   void build(void)                       buildRows(), and what the drawing keeps of the page
 *   int rowSlots(const Row* r)             the lines row r takes
 *   int splitOpen(void), splitList(void)   the two-page view: a panel beside its page, a list beside its preview; 0
 *                                          in a menu without one
 *   void homeLayout(const Row* rows, int count, HomeLayout* l)   the home's places */

/* KIND_BINDINGS: the Controls page's Bindings row; KIND_FORM: a feature's Start menu form's row
 * (port/include/port/pause_forms.h), KIND_SUBHEAD its heading; KIND_SECTION: a section of the full
 * page with no form here, which opens the full page */
enum { KIND_HEADING = -1, KIND_RATE = 3, KIND_ALL = 4, KIND_RESTART = 5, KIND_PHOTO = 6, KIND_CATEGORY = 7,
       KIND_BINDINGS = 8, KIND_FORM = 9, KIND_SUBHEAD = 10, KIND_SECTION = 11, KIND_VERSUS = 12, KIND_GROUP = 13,
       KIND_MAPEDIT = 14 /* the Map editor (port/settings/features/map_editor.cpp): the menu closed, the editor */,
       KIND_TOUCHEDIT = 15 /* the on-screen controls' layout editor (port/touch): the menu closed, the editor */,
       KIND_LEAVE = 16 /* "Leave <mode>" (port/include/port/mode_leave.h): the front page's first, A twice */,
       KIND_LAUNCHER = 17 /* Back to the launcher (port/include/port/launcher_back.h): the front page's last; A
                             asks first, as General's row and its binding do */,
       KIND_REMAKELOOK = 18 /* the live remake toggle (port/include/port/remake_toggle.h): the front page's button,
                               shown while a remake look is on; A flips the look, the menu stays open */,
       KIND_SEARCH = 19 /* the search (Settings Plan 2, G1): the front page's "Search settings..." and the results
                           page's words row; A opens the game's keyboard, Done shows what it found */,
       KIND_PANEL = 20 /* layout B: a mode or a setting with rows of its own (its form's, its options': port/settings/
                          features/mode_panels.cpp) as one row, "Raid boss...": A puts them alone on the book (its
                          panel, sPanel), B comes back */,
       KIND_MODES = 21 /* the Settings home's foot: "Modes", which opens the Start menu's Modes tab
                          (port/include/port/menu3.h) */,
       KIND_PAGEKEY = 22 /* the Settings home's quick row: a page of a tab by its own name ("Language", General's
                            first page; "Mods", a page of Games and mods): A opens that page on its rows. They were
                            tabs of their own until 0.6.0, one choice from the front page, and stay so */,
       KIND_QSTATE = 23 /* the Settings home's quick row, with Quick states on: Save state (cat 0) and Load state
                           (cat 1), each opening the quick slots' page (port/include/port/quick_states.h) */,
       KIND_CLIP = 41 /* the Settings home's quick row, with Clip that on: the moments before the menu saved as a
                         video (port/include/port/clip.h) */,
       KIND_WHEREAMI = 46 /* the Settings home's quick row, with Find your way by sound on: the room read aloud once the
                             menu closes (port/include/port/sound_guide.h) */ };
/* The Settings home (the gear tab's front page; the 0.6.0 settings plan 4.2): where a row stands on it.
 * A quick row of small keys along the top (the remake look's two switches, Photo mode, the search, Leave <mode>
 * while one runs), two columns of the tabs under small headings ("The game", "This device"), and a foot row of
 * small keys on the Back button's line (Modes, the full page, Back to the launcher, Restart now when pending). */
enum { HOME_NONE = 0, HOME_QUICK = 1, HOME_GAME = 2, HOME_DEVICE = 3, HOME_FOOT = 4 };
/* layout B: the panel open (its row's English label), or NULL; the row and view to go back to */
static const char* sPanel;
static int sPanelRow, sPanelTop;

#define MAX_ROWS 1024 /* every setting listed fits, with room for the features still coming */

static int sNamesOnly; /* drawing the left page under an open panel: the rows' names, no values */

typedef struct Row {
    int kind; /* KIND_HEADING, a control's (0-2), KIND_RATE or KIND_ALL */
    const char* label;
    PortSettingsControl c;
    int form;         /* KIND_FORM: its form (sForms) */
    PortPauseRow f;   /* KIND_FORM: the form's row */
    const char* tab;  /* KIND_SECTION: the full page's tab it opens; a Modes hub page's heading: its button */
    int group;        /* KIND_SUBHEAD: a group's heading (port/settings/settings_layout.cpp), not a form's;
                       * KIND_HEADING: a Modes hub button's page (port/include/port/modes_hub.h) */
    int held;         /* the title menu's (no file in play): one that works on a file, greyed (kNoFileNote) */
    int cat;          /* KIND_CATEGORY: the category it opens (sCats) */
    int home;         /* the Settings home: where it stands (HOME_QUICK, HOME_GAME, HOME_DEVICE, HOME_FOOT) */
    const char* desc; /* KIND_SECTION: what the section is (its own note, English), shown on the right page */
    int vform;        /* KIND_PANEL: 1 + a one-row form named as the panel (Badge presets) whose row's value the panel's
                       * row shows and left and right change, as the form's own row would (f: that row); 0 none */
} Row;

/* The title menu's scopes (port/include/port/title_menu.h): over the title with no file, the rows
 * that work on the file in play are greyed (PORT_SETTING_IN_GAME) and the Modes page is the title
 * menu's own; on its temporary file, the Modes hub shows the modes that need no file of the player's */
static const char kNoFileNote[] = "This one works on the file in play: load a file, then find it in the Start menu.";

/* said as the title's Modes list opens */
static const char kTitleModesNote[] = "Modes use a ready-made Mario. Your saves aren't touched.";

static int titleNoFile(void) {
    return portTitleScope() == PORT_TITLE_NO_FILE;
}

/* a Modes page row (its section's label, its group) shown on the temporary file: the modes that need no file of
 * the player's and end by themselves (back to the title's Modes list, title_menu.h), their settings, and the
 * story's remixes (switches for the next adventure; Master Quest remixes the Pit too) */
static int titleModeShown(const char* label, const char* group) {
    static const char* const kShown[] = {
        "Versus battle",        "Raid boss",            "Quiz party",
        "Tattle cards",         "Dungeon master",       "Pit of 100 Trials in co-op",
        "Boss rush",            "Boss refights",        "Paper Mario 64 bosses",
        "Endless Glitz Pit",    "Battle puzzles",       "Action-command dojo",
        "Roguelike",            "Roguelike difficulty", "Roguelike floors",
        "Roguelike seed",       "The Paper Tower",      "Paper Tower seed",
        "Remix",                "Remix: fights",        "Remix: area traits",   "Remix: bosses",
        "Remix seed",           "Master Quest set",
        /* (the checklist of the modes shown: a setup with no mode pack, Classic+ or the Remake style tile, has every
           mode off, and without it the title's hub had no button at all, an empty page under "Modes" with the help
           box left on the home's first row. With it the hub always has Shown, and a mode ticked there is on the
           hub at once) */
        "Modes shown",
    };
    size_t i;
    if (portTitleScope() != PORT_TITLE_TEMP_FILE) {
        return 1;
    }
    if (group != NULL && strcmp(group, "Just for fun") == 0) {
        return 1; /* (switches: they go with whichever mode is played) */
    }
    for (i = 0; label != NULL && i < sizeof(kShown) / sizeof(kShown[0]); i++) {
        if (strcmp(label, kShown[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* the features' Start menu forms (portPauseAddForm: pause_forms_aurora.c, outside this file's block, so the
 * second screen's copy of the menu has them too) */
#define sForms gPortPauseForms
#define sFormCount gPortPauseFormCount
static const char* sMessage; /* a form's answer, in the help box until the cursor moves (English) */
static int sMessageN;        /* (each answer its own help tag) */
/* A start refused because another mode runs asks to leave it first (port/include/port/mode_leave.h): the ask,
 * already in the game's encoding (two names in a translated sentence), shown while sMessage points at it */
static char sSwitchAsk[256];

/* sMessage in the game's encoding */
static const char* messageText(void) {
    return sMessage == sSwitchAsk ? sSwitchAsk : portTrGame(sMessage);
}

/* a form's category: where its section is shown (port/settings/settings_layout.cpp) */
static const char* formTab(int f) {
    PortSettingsPlaceInfo p;
    portSettingsPlace(sForms[f]->tab, sForms[f]->section, &p);
    return p.tab;
}

/* a form's page of its tab (layout B): its section's group in the table (Archipelago on Adventure > Randomizer, Fuse
   badges on Extras > New badges and dishes), or "\x01", no group of the table's: the tab's last page */
static const char* formGroup(int f) {
    PortSettingsPlaceInfo p;
    if (sForms[f]->section == NULL || !portSettingsPlace(sForms[f]->tab, sForms[f]->section, &p) || p.group == NULL) {
        return "\x01";
    }
    return p.group;
}

/* a form hidden now: its section's row is (a Lab switched off: port/settings/settings_layout.cpp), or it is built-in Archipelago's page while that Lab is off */
static int formHidden(int f) {
    PortSettingsPlaceInfo p;
    portSettingsPlace(sForms[f]->tab, sForms[f]->section, &p);
    return portSettingsPlaceHidden(&p) ||
           (sForms[f]->section != NULL && strcmp(sForms[f]->section, "Archipelago") == 0 && !portLabOn("archipelago"));
}

static int selectable(int kind) {
    return kind != KIND_HEADING && kind != KIND_SUBHEAD;
}

/* A row named as its page or panel (its sub-tab or heading just above says it): on the Start menu by a short name of
 * its own, never longer, the page giving the context (playtest1 read "Volume" three times on Audio's Volume panel).
 * The rows keep their labels (tests, search, the full page); the search's results, under no such heading, keep the
 * names too. NULL: the row's own name */
static const struct {
    const char* label;
    const char* shown;
} kShownAs[] = {
    {"Volume", "Master"},         /* Audio > Volume: the whole game's, as the full page's mixer names it */
    {"Frame rate", "Rate"},       /* Display > Frame rate */
    {"Soundtrack", "Source"},     /* Audio > Soundtrack */
    {"Controllers", "Connected"}, /* Controls > Controllers: the ones plugged in */
    /* Games and mods: each game's page (its sub-tab) names the game, so its rows drop it: every row one line at one
       size ("Paper Mario 64 bosses" shrank, "Super Paper / Mario bosses" wrapped, "Everything Paper
       Mario 64" wrapped when chosen). The panels' headings on the right page keep the full names */
    {"Link the remake", "Link"},
    {"Remake sound effects", "Sound effects"},
    {"Link Paper Mario 64", "Link"},
    {"Everything Paper Mario 64", "Everything"},
    {"Paper Mario 64 partners", "Partners"},
    {"Paper Mario 64 Star Spirits", "Star Spirits"},
    {"PM64 reunions", "Reunions"},
    {"Paper Mario 64 bosses", "Bosses"},
    {"PM64 dojo", "Dojo"},
    {"Paper Mario 64 enemies", "Enemies"},
    {"Tattle Log: Paper Mario 64", "Tattle Log"},
    {"Paper Mario 64 badges", "Badges"},
    {"PM64 sounds", "Sounds"},
    {"Link Super Paper Mario", "Link"},
    {"Super Paper Mario bosses", "Bosses"},
    {"Super Paper Mario foes", "Foes"},
    {"Link Sticker Star", "Link"},
    {"Sticker Star bosses", "Bosses"},
    {"Sticker Star Things", "Things"},
    {"Sticker Star looks", "Looks"},
    /* (Games and mods > Mods and Journal > Notes keep their names) */
};

/* a sub-tab's name on the strip: short, the page's heading and the search keep the group's full name
   (Games and mods' seven names squeezed to 40% and "Mods" clipped). Never longer than the group's name */
static const struct {
    const char* group;
    const char* shown;
} kStripAs[] = {
    {"Your games", "Games"},
    {"Paper Mario 64", "PM64"},
    {"PM64: foes and more", "PM64 foes"},
    {"Super Paper Mario", "SPM"},
};
static const char* stripName(const char* name) {
    int i;
    for (i = 0; name != NULL && i < (int)(sizeof(kStripAs) / sizeof(kStripAs[0])); i++) {
        if (strcmp(name, kStripAs[i].group) == 0) {
            return kStripAs[i].shown;
        }
    }
    return name;
}
static int searchShown(void);
static const char* shownAs(const Row* r) {
    int i;
    if (r->label == NULL || r->kind == KIND_HEADING || r->kind == KIND_SUBHEAD || r->kind == KIND_CATEGORY ||
        r->kind == KIND_GROUP || r->kind == KIND_PAGEKEY || r->kind == KIND_MODES || r->kind == KIND_SEARCH ||
        searchShown()) {
        return NULL;
    }
    for (i = 0; i < (int)(sizeof(kShownAs) / sizeof(kShownAs[0])); i++) {
        if (strcmp(r->label, kShownAs[i].label) == 0) {
            return kShownAs[i].shown;
        }
    }
    return NULL;
}

/* a panel's row, heading or section named as another place's row that opens the same panel (portSettingsShownAs:
 * Audio's Remake music is Games and mods' Link the remake), search results too: that name; NULL its own. Never a
 * form's row (Link your games' "Remake music" switch keeps its name) */
static const char* linkedAs(const Row* r) {
    if (r->label == NULL || !(r->kind == KIND_PANEL || r->kind == KIND_SECTION || r->kind == KIND_HEADING ||
                              (r->kind == KIND_SUBHEAD && r->form < 0))) {
        return NULL;
    }
    return portSettingsShownAs(r->label);
}

/* a row's name for the game's text: a form's row's own text as it is */
static const char* rowLabelOf(const Row* r) {
    if (r->kind == KIND_REMAKELOOK) { /* (what A does now; the row's own label stays one, for the cursor's place) */
        return portTrGame(portRemakeLookHeld() ? "Show the remake look" : "Show the GameCube look");
    }
    if (r->kind == KIND_GROUP) { /* a Modes hub button: its name on the hub */
        return portTrGame(portModesHubName(r->label));
    }
    if (linkedAs(r) != NULL) {
        return portTrGame(linkedAs(r));
    }
    {
        const char* shown = shownAs(r);
        if (shown != NULL) {
            return portTrGame(shown);
        }
    }
    if (r->kind == KIND_PANEL) { /* layout B: a panel's row: its name (the arrow at its right edge says it opens) */
        return portTrGame(r->label);
    }
    return (r->kind == KIND_FORM || (r->kind == KIND_SUBHEAD && r->form >= 0)) && r->f.label == NULL
               ? r->f.text
               : portTrGame(r->label);
}

/* A row's text, never NULL: what measures or draws it (FontGetMessageWidth, fitText) reads it from its first letter;
 * a row with none (a feature's list gone from under it) is said once and drawn empty */
static const char* rowSaidNull(const char* what, const Row* r) {
    static int sSaid;
    if (!sSaid) {
        sSaid = 1;
        printf("[pause] a row with no %s (kind %d, '%s'): drawn empty\n", what, r->kind,
               r->label != NULL ? r->label : "");
        fflush(stdout);
    }
    return "";
}

/* text's end as a label that opens a page ("Search settings...", a form's "Choose a seed..."): the length without
 * its "..." (ASCII's three dots, the Japanese font's one), or -1 when it has none */
static int opensDots(const char* t) {
    const size_t n = t != NULL ? strlen(t) : 0;
    if (n > 3 && strcmp(t + n - 3, "...") == 0) {
        return (int)n - 3;
    }
    if (n > 2 && (unsigned char)t[n - 2] == 0x81 && (unsigned char)t[n - 1] == 0x63 &&
        strcmp(PORT_GAME_ID, "G8MJ01") == 0) {
        return (int)n - 2;
    }
    return -1;
}

static int panelValued(const Row* r);
static int panelFormValued(const Row* r);

/* a game's link row (Games and mods): "Linked" or "Not linked" as its value, NULL for any other row (the
   link rows said nothing of their state though all three games were linked) */
static const char* linkState(const Row* r) {
    int on;
    if (r->kind != KIND_PANEL || r->label == NULL || panelValued(r)) {
        return NULL;
    }
    if (strcmp(r->label, "Link Paper Mario 64") == 0) {
        on = portPm64Linked();
    } else if (strcmp(r->label, "Link Super Paper Mario") == 0) {
        on = portSpmLinked();
    } else if (strcmp(r->label, "Link Sticker Star") == 0) {
        on = portSsLinked();
    } else if (strcmp(r->label, "Link the remake") == 0) {
        on = portRemakeMusicFolder()[0] != '\0';
    } else {
        return NULL;
    }
    return on ? "Linked" : "Not linked";
}

/* where the "..." of a row that opens something begins, -1 without one. A form's dim row is only read (what a Trouble
is called: "Safe delivery..."): its dots are part of the words */
static int rowDots(const Row* r, const char* label) {
    return r->kind == KIND_FORM && (r->f.flags & PORT_PAUSE_ROW_DIM) != 0 ? -1 : opensDots(label);
}

/* a row that opens a page or a panel (never one that starts something at once: Photo mode, a mode's Start): no
 * "..." after its name, a small arrow at its right edge, where a value would be (rowOpensDisp) */
static int rowOpens(const Row* r) {
    if (r->kind == KIND_BINDINGS || (r->kind == KIND_PANEL && linkedAs(r) != NULL)) {
        return 1; /* (a panel named as another place's row: its arrow, as the links' rows read) */
    }
    if (r->kind == KIND_PANEL && !panelValued(r) && !panelFormValued(r)) {
        return 1; /* (a panel's row with no setting of its own: the arrow says A opens it, its rows on the right page;
                     Mods and the link rows read as dead rows) */
    }
    if (r->kind == KIND_PANEL && !splitList()) {
        /* (a setting with options of its own, on a page that isn't the two-page view: its value, then the arrow.
           Without it the row read as a plain On/Off and its panel was never found: playtest 3 looked for Luigi's
           partners from the start, inside Luigi's partners; Spin Dash look, Difficulty's custom numbers, New Game+
           from file and Challenge seals were as hidden) */
        return 1;
    }
    if (r->kind == KIND_HEADING || r->kind == KIND_SUBHEAD || r->kind == KIND_PHOTO || r->kind == KIND_MAPEDIT ||
        r->kind == KIND_PANEL) { /* (a panel's rows show on the right page: no arrow, the two-page view) */
        return 0;
    }
    return rowDots(r, rowLabelOf(r)) >= 0;
}

static const char* rowLabel(const Row* r) {
    static char sName[8][192];
    static int sAt;
    const char* t = rowLabelOf(r);
    int cut;
    if (t == NULL) {
        return rowSaidNull("name", r);
    }
    cut = rowDots(r, t);
    if (cut >= 0 && cut < (int)sizeof(sName[0])) {
        char* out = sName[sAt++ & 7];
        memcpy(out, t, (size_t)cut);
        out[cut] = '\0';
        return out;
    }
    return t;
}

/* choice v's text (its translation), never NULL */
static const char* rowChoice(const Row* r, int v) {
    const char* t = r->c.choices != NULL && v >= 0 && v < r->c.count ? portTrGame(r->c.choices[v]) : NULL;
    return t != NULL ? t : rowSaidNull("value", r);
}

static Row sRows[MAX_ROWS];
static int sCount;
static s32 sRow, sTop;

/* A choice row whose name and value don't fit the line side by side (a long name with a long
 * value: "Battle music: <area>" with a boss theme, "Colour-blind filter" with "Deuteranopia
 * (green-blind)", in most languages): two lines, the name on its own line at full width and the
 * value under it, so neither is narrowed. The value shown decides (value index v; the row's own
 * when v < 0): a short one ("Off") sits on the name's line, at its right, as every other row's.
 * Measured once a language and value. */
static int rowTaggedAt(const Row* r);
static void valueText(const Row* r, char* out, size_t size);

/* The two-page view's lists, kept here for the rows' measuring below (their use: splitOpen, splitList, previewBuild) */
#define SIDE_MAX 96
static Row sLeft[SIDE_MAX];  /* a panel open: the page it was opened from, drawn on the left page */
static int sLeftCount, sLeftRow, sLeftTop;
static Row sPrev[SIDE_MAX];  /* a page of panels, none open: the chosen one's rows, shown on the right page */
static int sPrevCount;

/* the lines rows a..b-1 take (a <= b) */
static int slotsBetween(const Row* rows, int a, int b) {
    int n = 0;
    for (; a < b; a++) {
        n += rowSlots(&rows[a]);
    }
    return n;
}

/* row i wholly in the view of VISIBLE lines from row top */
static int inView(const Row* rows, int top, int i) {
    return i >= top && slotsBetween(rows, top, i) + rowSlots(&rows[i]) <= VISIBLE;
}
static char sHelp[1024];
static char sPageHelp[512]; /* a form's page's help (portPausePageMain) */
static int sConfirm; /* the Restart now row's first A was pressed (2: a form's start asked to leave a mode first) */
static int sConfirmTap; /* that first A was a tap (1) or the mouse's click (2): said as such */
static int sTapMoved;   /* this frame's tap moved the cursor to the row it acts on (pointer) */
#define MAX_CATS 48
static const char* sCats[MAX_CATS]; /* the categories: the settings page's tabs, in its order */
static int sCatParent[MAX_CATS];    /* a page's category (Enhancements for Field), or -1 */
static int sCatCount;
static int sCat = -1;                          /* the category's page shown, or -1: the list */
/* the search's results (Settings Plan 2, G1; port/include/port/settings_search.h): a category of its own, last,
 * never a front page button ("Search settings..." is) */
#define SEARCH_TAB "Search settings"
static char sQuery[48]; /* the words searched for (typed on the game's keyboard, or a keyboard's keys) */
static int sSearchCat = -1;
static int searchShown(void) { /* (shownAs: the search's results page is up) */
    return sCat >= 0 && sCat == sSearchCat;
}
static int sSearchGo;  /* Done on the search's keyboard: its results' page next frame */
/* the results page shows the moment's rows, not the words' (port/include/port/settings_moment.h): the home's
 * moment key (a KIND_SEARCH row, cat 1) sets it, the search's Done clears it */
static int sMoment;
static int sSearchCalm; /* frames the results take no A (the A that chose Done still held) */
static s32 sPageRow[MAX_CATS + 1], sPageTop[MAX_CATS + 1]; /* each page's cursor and view (the list's at 0) */

static f32 sSlide, sSlideTo;
static Row sOut[MAX_ROWS]; /* the page leaving: its rows, kept while the book slides away */
static int sOutCount;
static s32 sOutRow, sOutTop;
/* The Modes page (port/include/port/modes_hub.h): a hub of picture buttons as the front page's, one
 * a group of the Modes tab, each opening its group's rows on the book. The hub's buttons come in
 * from the right as the front page's go out to the left (sSide: 0 the front page's, 1 the hub's). */
#define MAX_HUB 16
static int sGroup = -1;           /* on the Modes page: the button's page shown, or -1: the hub */
static const char* sHub[MAX_HUB]; /* the hub's buttons (each its group's English name), in the page's order */
static int sHubCount;
static s32 sGroupRow[MAX_HUB], sGroupTop[MAX_HUB]; /* each button's page's cursor and view */

static f32 sSide, sSideTo;

/* A tab's pages (layout B; from 0.6.0 one map for the launcher, the full page and the
 * Start menu, the 0.6.0 settings plan 2.2): a strip of tabs on the book's top edge in its heading's place,
 * one for each GROUP of the tab in port/settings/settings_layout.cpp, in its order, each one page of that group's
 * rows (its heading left out: the strip names it). ZL and ZR (the game's L and R) turn them from any row; the
 * keyboard's Page Up and Page Down or Shift with Left and Right (port/settings/features/pause_subtabs.cpp); a click
 * or tap on a tab, the wheel over the strip, a finger's sideways swipe on the rows; and up from the first row puts
 * the cursor on the strip, where left and right turn them. A tab with one group (or none) has a strip of one tab,
 * its own name. A row with rows of its own (a mode's form and options, a feature's list) is one row opening its
 * panel (KIND_PANEL). settings_subtabs (pause_subtabs.cpp, on, no row) is its kill-switch: off, the pages are one
 * list each again. */
#define MAX_SUBS 12
typedef struct SubTab {
    const char* name;  /* (English: portTrGame) the group's name, or the tab's on a strip of one */
    const char* group; /* the layout's group it holds (NULL on a strip of one: every row) */
} SubTab;
typedef struct SubTabs {
    const char* tab;
    int count;
    SubTab subs[MAX_SUBS];
} SubTabs;
static int sSub[MAX_CATS];                              /* each category's sub-tab shown (its table's index) */
static s32 sSubRow[MAX_CATS][MAX_SUBS], sSubTop[MAX_CATS][MAX_SUBS]; /* each sub-tab's cursor and view */
static int sSubShown[MAX_SUBS];                         /* the page's sub-tabs with rows now, in order */
static int sSubShownCount;                              /* (0: the page has none, or the prototype is off) */
static const SubTabs* sSubTabs;                         /* the page's table, while sSubShownCount */
static int sStrip;      /* the cursor on the strip (its sub-tab's tab), not on a row */

static int subGo(int to, const char* how);
static int subStep(int dir, const char* how);
/* each row's layout group (buildRows: the page row it came from), for the sub-tabs' check (TTYD_SUBTABS_DUMP) */
static const char* sRowGroup[MAX_ROWS];
static void rowGroupFill(int from, const char* group) {
    int i;
    for (i = from < 0 ? 0 : from; i < sCount && i < MAX_ROWS; i++) {
        sRowGroup[i] = group;
    }
}

static int subTabsOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsFind("settings_subtabs"); /* (declared by pause_subtabs.cpp) */
    }
    return sOn != NULL && *sOn != 0;
}

/* the sub-tab a page row goes on: its group's, else the last (a row added later shows somewhere, never lost) */
static int subOf(const SubTabs* s, const PortSettingsPageRow* p) {
    const char* group = p->group;
    int i;
    if (group == NULL) {
        return 0; /* (a page's rows before its first group: its first sub-tab) */
    }
    for (i = 0; i < s->count; i++) {
        if (s->subs[i].group != NULL && strcmp(s->subs[i].group, group) == 0) {
            return i;
        }
    }
    return s->count - 1;
}

/* The Start menu's Modes tab (port/include/port/menu3.h; src/window/win_root.c turns it on while that tab is the
 * one chosen): this file's page machinery showing the layout's "Modes" tab alone, its strip Party, Battles, Runs,
 * Story, Daily, Shown; no Settings home, and B on the page goes back to the tab row */
static int sAsModes;

/* the category is the Modes page, with its hub */
static int subTabsOn(void);
static int isModes(int cat) {
    /* (layout B: the Modes page is a page of sub-tabs like the others in a game; the title menu's Modes, over the
       title or its temporary file, keeps its hub) */
    return cat >= 0 && cat < sCatCount && strcmp(sCats[cat], "Modes") == 0 &&
           !(subTabsOn() && portTitleScope() != PORT_TITLE_TEMP_FILE && !titleNoFile());
}

/* the category has pages (Enhancements): its own buttons, a page each */
static int hasPages(int cat) {
    int i;
    for (i = 0; cat >= 0 && i < sCatCount; i++) {
        if (sCatParent[i] == cat) {
            return 1;
        }
    }
    return 0;
}

/* the category is a page of another's (Field, of Enhancements): its index, or -1 */
static int parentCat(int cat) {
    return cat >= 0 && cat < sCatCount ? sCatParent[cat] : -1;
}

/* the hub shown (rather than a button's page): the Modes page's, or a category's with pages */
static int hubShown(void) {
    return (isModes(sCat) && sGroup < 0) || hasPages(sCat);
}

/* buttons shown: the front page's or the hub's */
static int buttonsShown(void) {
    return sCat < 0 || hubShown();
}

/* a page of sub-tabs shown, its strip on the book (layout B) */
static int stripShown(void) {
    return sCat >= 0 && !hubShown() && sSubShownCount > 0 && sSubTabs != NULL && sPanel == NULL;
}

/* the page's sub-tab shown, as its place on the strip */
static int stripCur(void) {
    int i;
    for (i = 0; sSubTabs != NULL && i < sSubShownCount; i++) {
        if (sSubShown[i] == sSub[sCat]) {
            return i;
        }
    }
    return 0;
}

static const char* const kRates[] = {"60", "90", "120", "144", "165", "240", "display"};
static const char* const kRateNames[] = {"60 Hz", "90 Hz", "120 Hz", "144 Hz", "165 Hz", "240 Hz", "The display's rate"};
#define RATE_COUNT ((int)(sizeof(kRates) / sizeof(kRates[0])))

static int rateIndex(void) {
    int i;
    for (i = 0; i < RATE_COUNT; i++) {
        if (strcmp(portSettings()->framerate, kRates[i]) == 0) {
            return i;
        }
    }
    return 0;
}

/* The layout's tabs the Settings home has no button for (every other tab is a Settings category, Tools too): Modes
 * is the Start menu's own tab (and the home's foot key), the Journal's lists are read in the Journal and the
 * Wardrobe's colours picked in the Wardrobe. Their pages stay pages here (a search's Go there, a test's path, a
 * host's row in the world open them). */
static int homeHides(const char* tab) {
    return strcmp(tab, "Modes") == 0 || strcmp(tab, "Journal") == 0 || strcmp(tab, "Wardrobe") == 0;
}

/* the home's right column, "This device" (every other tab listed: the left one, "The game"), as the layout has it
 * (portSettingsTabKind), so a tab moved in the layout lands in the same column here */
static int homeDevice(const char* tab) {
    return tab != NULL && portSettingsTabKind(tab) == 2;
}

/* the category named tab (English), a tab of its own; -1 none */
static int catNamed(const char* tab) {
    int i;
    for (i = 0; tab != NULL && i < sCatCount; i++) {
        if (i != sSearchCat && strcmp(sCats[i], tab) == 0) {
            return i;
        }
    }
    return -1;
}

/* the category a path's or a caller's tab name means: the tab itself, else the old name's new tab (a tab or page
 * name from before 0.6.0's 13 tabs, "Gameplay", "Field", "Practice": port/include/port/settings.h
 * portSettingsTabAlias); -1 none */
static int catMeant(const char* tab) {
    int c = catNamed(tab);
    if (c < 0 && tab != NULL) {
        c = catNamed(portSettingsTabAlias(tab));
    }
    return c;
}

/* a form's rows on the page shown, under its section's name when it has more than one (or only a
 * note) and no heading of its own first */
#define OWN_ROW_ID (-0x0E1E) /* the one row of a device's own form online and in replays */
static const char kOwnNote[] = "This one is this device's own (its files, controllers or screen): it waits until the "
                               "online game or the replay is over.";

static int formOwnHeld(int f) {
    return (sForms[f]->flags & PORT_PAUSE_FORM_OWN) && portReplayActive();
}

static int sActing = -1; /* the form whose act runs (formAct): the second screen's tap names it */

static const char* formAct(int f, int id, int dir) {
    if (id == OWN_ROW_ID) {
        return dir == 0 ? kOwnNote : NULL;
    }
    {
        const char* said;
        sActing = f;
        said = sForms[f]->act(id, dir);
        sActing = -1;
        if (dir == 0 && said != NULL) { /* (A on a row: its answer, shown in the help box, in the log too) */
            printf("[pause] %s: %s\n", sForms[f]->section != NULL ? sForms[f]->section : sForms[f]->tab, said);
            fflush(stdout);
        }
        return said;
    }
}

/* A form row's text cut short in its buffer (the game's text, a name, can carry tags) may end inside a
 * tag: the font's measuring and drawing read past a '<' with no '>' (a crash), so the open tag goes. */
static void cutOpenTag(char* text) {
    char* open = strrchr(text, '<');
    if (open != NULL && strchr(open, '>') == NULL) {
        *open = '\0';
    }
}

/* A form row's text or value that filled its buffer was cut there, mid-word or mid-number ("..., 18, 19, 2"):
 * it ends in "..." instead, after its last whole letter (a Shift-JIS letter's two bytes kept together; on the
 * Latin-1 releases an accented letter can pass for a first byte, which only ends it a letter sooner). */
static void cutShort(char* text, size_t size) {
    size_t i = 0, keep = 0;
    if (strlen(text) + 1 < size) {
        cutOpenTag(text);
        return;
    }
    cutOpenTag(text);
    while (text[i] != '\0') {
        const unsigned char c = (unsigned char)text[i];
        const size_t n = ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && text[i + 1] != '\0' ? 2 : 1;
        if (i + n + 3 >= size) {
            break;
        }
        i += n;
        keep = i;
    }
    while (keep > 0 && (text[keep - 1] == ' ' || text[keep - 1] == ',')) {
        keep--; /* ("19..." rather than "19, ...") */
    }
    snprintf(text + keep, size - keep, "...");
}

/* a form's section is a feature still tagged Experimental (port/include/port/labs.h) */
static int formExperimental(int f) {
    PortSettingsPlaceInfo p;
    portSettingsPlace(sForms[f]->tab, sForms[f]->section, &p);
    return sForms[f]->section != NULL && p.experimental;
}

/* tag: the form's own heading (or, with none, its first row) carries the Experimental tag when its feature is
   tagged (0: its control's row above already does) */
static void addForm(int f, int tag) {
    static PortPauseRow got[48];
    const int from = sCount;
    const char* above = sCount > 0 ? sRows[sCount - 1].label : NULL;
    int m, k, named;
    if (formOwnHeld(f)) {
        memset(&got[0], 0, sizeof(got[0]));
        got[0].label = "Not during online play or a replay";
        got[0].note = kOwnNote;
        got[0].id = OWN_ROW_ID;
        got[0].flags = PORT_PAUSE_ROW_DIM;
        m = 1;
    } else {
        m = sForms[f]->rows(got, 48);
    }
    /* the row right above already says the form's name (its switch, or its control): no heading under it of the
       same name (Party games had "Glitz Pit Showdown" twice); the Experimental tag goes on that row */
    named = above != NULL && sForms[f]->section != NULL && strcmp(above, sForms[f]->section) == 0;
    if (named && m > 0 && (got[0].flags & PORT_PAUSE_ROW_HEADING) && got[0].label != NULL &&
        strcmp(got[0].label, above) == 0) {
        memmove(&got[0], &got[1], (size_t)(m - 1) * sizeof(got[0]));
        m--;
    }
    if (named && tag && m > 0 && formExperimental(f)) {
        sRows[sCount - 1].c.experimental = 1;
        tag = 0;
    }
    if (!named && (m > 1 || (m == 1 && (got[0].flags & PORT_PAUSE_ROW_DIM))) &&
        !(got[0].flags & PORT_PAUSE_ROW_HEADING) && sForms[f]->section != NULL && sCount < MAX_ROWS - 3) {
        Row* r = &sRows[sCount++];
        memset(r, 0, sizeof(*r));
        r->kind = KIND_SUBHEAD;
        r->label = sForms[f]->section;
        r->form = -1;
    }
    for (k = 0; k < m && sCount < MAX_ROWS - 3; k++) {
        Row* r = &sRows[sCount++];
        memset(r, 0, sizeof(*r));
        r->kind = (got[k].flags & PORT_PAUSE_ROW_HEADING) ? KIND_SUBHEAD : KIND_FORM;
        r->label = got[k].label != NULL ? got[k].label : "";
        r->c.note = got[k].note;
        r->form = f;
        r->f = got[k];
        r->c.experimental = (got[k].flags & PORT_PAUSE_ROW_EXPERIMENTAL) != 0;
        cutShort(r->f.text, sizeof(r->f.text));
        cutShort(r->f.value, sizeof(r->f.value));
    }
    if (tag && sCount > from && formExperimental(f)) {
        sRows[from].c.experimental = 1;
    }
}

static int pageRowHidden(const PortSettingsPageRow* p);

/* layout B: the labels of the page's own rows, as its layout lists them (buildRows), and whether one is there */
static const char* sOrig[MAX_ROWS];
static int sOrigCount;
static int origHas(const char* label) {
    int i;
    for (i = 0; i < sOrigCount; i++) {
        if (sOrig[i] != NULL && strcmp(sOrig[i], label) == 0) {
            return 1;
        }
    }
    return 0;
}

/* layout B: a group whose rows are one row of the page opening their panel (Audio's ten battle musics) */
static int groupPanel(const char* group) {
    static const char* const kGroupPanels[] = {"Battle music"};
    size_t i;
    for (i = 0; group != NULL && i < sizeof(kGroupPanels) / sizeof(kGroupPanels[0]); i++) {
        if (strcmp(kGroupPanels[i], group) == 0) {
            return 1;
        }
    }
    return 0;
}

/* layout B: the page has a row (shown) labelled label */
static int pageHasRow(const PortSettingsPageRow* page, int m, const char* label) {
    int k;
    for (k = 0; k < m; k++) {
        if (!pageRowHidden(&page[k]) && page[k].c.label != NULL && strcmp(page[k].c.label, label) == 0) {
            return 1;
        }
    }
    return 0;
}

/* layout B: the rows page row p would show with its own: itself (a control), its forms' rows and the rows drawn
 * inside it (mode_panels.cpp); more than one makes it a panel's row */
static int panelRowsOf(const PortSettingsPageRow* page, int m, const PortSettingsPageRow* p, const char* tab) {
    static PortPauseRow got[48];
    int n = p->c.kind != 3, forms = 0, f, k;
    for (f = 0; f < sFormCount && n < 2; f++) {
        if (sForms[f]->section != NULL && strcmp(sForms[f]->section, p->c.label) == 0 && strcmp(formTab(f), tab) == 0 &&
            !formHidden(f)) {
            const int rows = formOwnHeld(f) ? 1 : sForms[f]->rows(got, 48);
            n += rows + (rows == 1 && (got[0].flags & PORT_PAUSE_ROW_DIM) != 0); /* (a dimmed one: its heading too) */
            forms = 1;
        }
    }
    /* a section with no form here is still a row (the full page's link): with a row drawn inside it, a panel of
       the two, else that row is lost here (settings merge 8: Character packs held the pack's pick, and the Start
       menu showed only the link) */
    n += p->c.kind == 3 && !forms;
    for (k = 0; k < m && n < 2; k++) {
        const char* in = page[k].c.label != NULL ? portSettingsInsideOf(page[k].c.tab, page[k].c.label) : NULL;
        n += in != NULL && strcmp(in, p->c.label) == 0 && !pageRowHidden(&page[k]);
    }
    return n;
}

/* (and on the title's Modes hub: its Fight! is kept for the hold room, port/include/port/title_menu.h) */
static int versusHere(void) {
    return fieldHere() || (portTitleModesOverTitle() && !gPortCompanionMenu);
}

/* a row of General's the Settings home shows itself (the layout's home mark, port/include/port/settings.h: Photo
 * mode on its quick row, Back to the launcher on its foot): not listed on General > More here */
static int homeOwnRow(const PortSettingsPageRow* p) {
    PortSettingsPlaceInfo at;
    if (p->c.label == NULL || p->c.tab == NULL || strcmp(p->c.tab, "General") != 0) {
        return 0;
    }
    return portSettingsPlaceByLabel(p->c.tab, p->c.label, &at) && at.home != 0;
}

/* a page's row not shown in the Start menu: Photo mode (on the front page), and Versus battle where
 * it can't start */
static int pageRowHidden(const PortSettingsPageRow* p) {
    return (p->c.kind == 3 && ((strcmp(p->c.label, "Photo mode") == 0 && !portPhotoAvailable()) ||
                               (strcmp(p->c.label, "Versus battle") == 0 && !versusHere()))) ||
           /* (as buildRows leaves it out: a hub button whose only row it is isn't shown either) */
           /* (the editor's own row only, a section: its switch of the same name stays, or once off it could never be
              turned back on from the Start menu) */
           (strcmp(p->c.label, "Map editor") == 0 && p->c.kind == 3 &&
            (!fieldHere() || portReplayActive() || portStateSyncOn() || !portLabOn("map_editor") ||
             !portModeOn("map_editor"))) ||
           (p->c.tab != NULL && strcmp(p->c.tab, "Modes") == 0 && !titleModeShown(p->c.label, p->group)) ||
           homeOwnRow(p);
}

/* a page row's hub button (port/include/port/modes_hub.h): its group's, or "More" with none */
static const char* hubButton(const PortSettingsPageRow* p) {
    return portModesHubButton(p->group != NULL ? p->group : "More");
}

/* the Modes hub's buttons from its page's rows, in their order: the buttons with a row shown */
static int hubButtons(const PortSettingsPageRow* page, int m, const char** out) {
    int k, i, n = 0;
    for (k = 0; k < m; k++) {
        const char* b = hubButton(&page[k]);
        int have = 0;
        if (pageRowHidden(&page[k])) {
            continue;
        }
        for (i = 0; i < n && !have; i++) {
            have = strcmp(out[i], b) == 0;
        }
        if (!have && n < MAX_HUB) {
            out[n++] = b;
        }
    }
    return n;
}

/* a Modes form with no section of the page's (a row to another tab's setting): the hub button of
 * the group its section is placed in (port/settings/settings_layout.cpp), or the last one */
static int formHubPage(int f) {
    PortSettingsPlaceInfo p;
    int i;
    portSettingsPlace(sForms[f]->tab, sForms[f]->section, &p);
    for (i = 0; i < sHubCount; i++) {
        if (strcmp(sHub[i], portModesHubButton(p.group != NULL ? p.group : "More")) == 0) {
            return i;
        }
    }
    return sHubCount - 1;
}

/* a category, once (a page's after its category: Field after Enhancements, which has no settings of its own) */
static void addCat(const char* tab) {
    const char* parent;
    int k, p = -1;
    for (k = 0; k < sCatCount; k++) {
        if (strcmp(sCats[k], tab) == 0) {
            return;
        }
    }
    parent = portSettingsTabParent(tab);
    if (parent != NULL) {
        addCat(parent);
        for (k = 0; k < sCatCount && p < 0; k++) {
            p = strcmp(sCats[k], parent) == 0 ? k : -1;
        }
    }
    if (sCatCount < MAX_CATS) {
        sCatParent[sCatCount] = p;
        sCats[sCatCount++] = tab;
    }
}

/* the home as the tab opens (portPauseSettingsInit, or back to it for the first time): its cursor on the first
 * tab, set once its rows are built */
static int sHomeFresh;

static Row* homeAdd(int kind, const char* label, const char* note, int zone) {
    Row* r = &sRows[sCount < MAX_ROWS - 1 ? sCount++ : MAX_ROWS - 1];
    memset(r, 0, sizeof(*r));
    r->form = -1;
    r->kind = kind;
    r->label = label;
    r->c.note = note;
    r->home = zone;
    return r;
}

/* a quick key that is a page of a tab (KIND_PAGEKEY): the page's name on it; none when the tab isn't shown or the
 * page has no row to show now */
__attribute__((unused)) static void homePageKey(const char* tab, const char* page) {
    static PortSettingsPageRow rows[MAX_ROWS];
    const int cat = catNamed(tab);
    const int m = cat >= 0 ? portSettingsPageRows(tab, rows, MAX_ROWS - 24) : 0;
    int k, any = 0;
    for (k = 0; k < m && !any; k++) {
        any = rows[k].group != NULL && strcmp(rows[k].group, page) == 0 && !pageRowHidden(&rows[k]);
    }
    if (any) {
        Row* r = homeAdd(KIND_PAGEKEY, page, NULL, HOME_QUICK);
        r->cat = cat;
        r->tab = tab;
    }
}

/* The Settings home's rows, in the order they are walked: the quick row (the live look swap while a remake look
 * is on; Photo mode; the search; the Language and Mods pages' keys; Leave <mode> while one runs), the left column's tabs ("The game") and the right one's ("This device") in the
 * layout's order, and the foot (Modes, the full page, Back to the launcher, Restart now when pending). */
static void homeRows(const PortSettingsControl* controls, int n, int pending) {
    static const char* order[MAX_CATS];
    int added[MAX_CATS] = {0};
    const int tabs = portSettingsTabOrder(order, MAX_CATS);
    int zone, j;
    /* (the remake look's two switches are not here: on their own page, Graphics > Remake look and HD; they were
       too prominent on this row) */
    (void)controls;
    (void)n;
    if (portRemakeLookAvailable() && !titleNoFile()) { /* (port/settings/features/remake_toggle.cpp) */
        homeAdd(KIND_REMAKELOOK, "Remake look",
                "Swaps between the remake's look and the GameCube's, to compare them. Only for "
                "now: your settings stay as they are, and play is the same either way.",
                HOME_QUICK)
            ->c.experimental = 1;
    }
    /* (Photo mode is a row of Tools > Streaming now, not a key here, a home of fewer keys) */
    /* Settings for this moment (port/include/port/settings_moment.h): first, while a moment applies and one of its
       rows shows; its rows on the search's results page */
    if (!titleNoFile() && !sAsModes && portSettingsMomentKey() != NULL) {
        static PortSettingsPageRow moment[4];
        const int m = portSettingsMomentRows(moment, 4);
        int k, shown = 0;
        for (k = 0; k < m; k++) {
            shown += !pageRowHidden(&moment[k]);
        }
        if (shown > 0) {
            homeAdd(KIND_SEARCH, portSettingsMomentKey(),
                    "The few settings that fit what you're doing now, to change right here.", HOME_QUICK)
                ->cat = 1; /* (the moment's key, not the search's) */
        }
    }
    /* the search (Settings Plan 2, G1): the game's keyboard, then what it found, changed right there */
    homeAdd(KIND_SEARCH, "Search settings...",
            "Find any setting by its name, or by where it used to be: type, then change it right "
            "here or go to its page.",
            HOME_QUICK);
    if (portQuickStatesShown()) { /* Quick states on (Tools > Practice states): its two keys, each the slots' page */
        homeAdd(KIND_QSTATE, "Save state",
                "Saves the whole game in one of three quick slots, for this run. Your save file stays as it is.",
                HOME_QUICK)
            ->cat = 0;
        homeAdd(KIND_QSTATE, "Load state",
                "Puts the game back as a quick slot kept it: what you played since is lost. Counts as practice: "
                "no achievements until a file is loaded.",
                HOME_QUICK)
            ->cat = 1;
    }
    if (portClipShown() && !titleNoFile()) { /* Clip that on (Tools > Streaming): the moments before the menu, saved */
        homeAdd(KIND_CLIP, "Clip that",
                "Saves the moments before this menu opened as a video in the Videos folder. The menu closes while "
                "it is made.",
                HOME_QUICK);
    }
    if (portSoundGuideOn() && !titleNoFile()) { /* Find your way by sound on (Accessibility): the room read aloud */
        homeAdd(KIND_WHEREAMI, "Where am I?",
                "Closes the menu and says where you are: the place, the ways out, who and what is near, and the way "
                "on.",
                HOME_QUICK);
    }
    if (!titleNoFile() && portModeLeaveLabel() != NULL) { /* a mode runs: leaving it (A twice) */
        homeAdd(KIND_LEAVE, portModeLeaveLabel(),
                "Ends it as its own Stop does: the lent loadout given back and Mario back where it "
                "started. Press {A} twice.",
                HOME_QUICK);
    }
    for (zone = HOME_GAME; zone <= HOME_DEVICE; zone++) {
        for (j = 0; j < tabs + sCatCount; j++) {
            /* (the layout's order first; then any category it doesn't list, in the categories' own) */
            const int c = j < tabs ? catNamed(order[j]) : j - tabs;
            Row* r;
            if (c < 0 || c >= sCatCount || c == sSearchCat || added[c] || sCatParent[c] >= 0 ||
                homeHides(sCats[c]) || homeDevice(sCats[c]) != (zone == HOME_DEVICE)) {
                continue;
            }
            added[c] = 1;
            r = homeAdd(KIND_CATEGORY, sCats[c], NULL, zone);
            r->cat = c;
        }
    }
    if (catNamed("Modes") >= 0 && !portMenu3ModesTabShown()) {
        /* (only where the tab row has no Modes tab, the title's menu and a guest's: there this key is the one way
           to the Modes pages; with the tab in the row the key was a second Modes on the same screen) */
        homeAdd(KIND_MODES, "Modes",
                "Party games, battles, runs, the story's extras and the daily ones: every mode, each on its own "
                "page. Opens the Modes tab.",
                HOME_FOOT);
    }
    homeAdd(KIND_ALL, "Full settings page...",
            "Paper Cut's full settings page, over the game: every setting, and remapping, mods "
            "and practice.",
            HOME_FOOT);
    if (portLauncherBackAvailable()) { /* (General's row too: launcher_back.cpp) */
        homeAdd(KIND_LAUNCHER, "Back to the launcher",
                "The launcher's screen, without closing Paper Cut: it asks first, and says if there is "
                "progress since your last save.",
                HOME_FOOT);
    }
    if (pending) {
        homeAdd(KIND_RESTART, "Restart now", "Press {A} twice to restart; quick resume brings you back.", HOME_FOOT);
    }
}

/* The rows of the page shown: the Settings home (sCat -1: homeRows); or a category's page: its name,
 * its controls (Display's frame rate, a string, first), and Restart now when
 * one is pending and the page has a next-start setting. The cursor kept on
 * the same row. */
static void buildRows(void) {
    static PortSettingsControl controls[MAX_ROWS];
    /* (by label and kind: a tab and its only setting can share a name, and one string) */
    const char* was = sCount > 0 && sRow < sCount ? sRows[sRow].label : NULL;
    const int wasKind = sCount > 0 && sRow < sCount ? sRows[sRow].kind : 0;
    const int wasForm = sCount > 0 && sRow < sCount ? sRows[sRow].form : -1;
    const int wasId = sCount > 0 && sRow < sCount ? sRows[sRow].f.id : 0;
    /* which of the form's rows with that id (a list's text rows share id -1: the cursor stays on its own one,
       not the first, so it can go down past them) */
    int wasNth = 0, nth = 0, at = -1;
    const int n = portSettingsControls(controls, MAX_ROWS - 24);
    const int pending = portRestartSupported() && portRestartPending();
    int i, nextStart = 0;
    for (i = 0; was != NULL && wasKind == KIND_FORM && i < sRow; i++) {
        wasNth += sRows[i].kind == KIND_FORM && sRows[i].form == wasForm && sRows[i].f.id == wasId;
    }
    sCatCount = 0;
    sSubShownCount = 0; /* (a page of sub-tabs says so below) */
    sSubTabs = NULL;
    for (i = 0; i < n; i++) {
        if (titleNoFile() && strcmp(controls[i].tab, "Modes") == 0) {
            continue; /* (over the title: the title menu's own Modes) */
        }
        if (sCatCount == 0 || strcmp(sCats[sCatCount - 1], controls[i].tab) != 0) {
            addCat(controls[i].tab);
        }
    }
    /* and a tab with only forms, after them */
    for (i = 0; i < sFormCount; i++) {
        if (!formHidden(i) && !(titleNoFile() && strcmp(formTab(i), "Modes") == 0)) {
            addCat(formTab(i));
        }
    }
    addCat(SEARCH_TAB); /* (last; never a front page button: "Search settings..." is) */
    sSearchCat = sCatCount - 1;
    if (sCat >= sCatCount) {
        sCat = -1;
    }
    sCount = 0;
    if (sCat < 0) {
        homeRows(controls, n, pending); /* the Settings home: its quick row, the two columns, its foot */
    } else if (hasPages(sCat)) { /* a category's pages' buttons */
        for (i = 0; i < sCatCount; i++) {
            if (sCatParent[i] != sCat || i == sSearchCat) {
                continue;
            }
            memset(&sRows[sCount], 0, sizeof(Row));
            sRows[sCount].kind = KIND_CATEGORY;
            sRows[sCount].label = sCats[i];
            sRows[sCount].form = -1;
            sRows[sCount++].cat = i;
        }
    } else {
        /* the category's rows in the page's order (port/settings/settings_layout.cpp), each group
         * under its heading: its plain controls, and for each of the full page's sections its form
         * (a heading over it when it has more than one row) or a row to the full page; then any
         * form of no section */
        static PortSettingsPageRow page[MAX_ROWS];
        const char* tab = sCats[sCat];
        const int search = sCat == sSearchCat; /* (its rows: what the words found, each under its page's name) */
        /* (the moment's: its two or three rows, port/include/port/settings_moment.h) */
        const char* momentKey = search && sMoment ? portSettingsMomentKey() : NULL;
        int m = momentKey != NULL ? portSettingsMomentRows(page, MAX_ROWS - 24)
                : search          ? portSettingsSearchRows(sQuery, page, MAX_ROWS - 24)
                                  : portSettingsPageRows(tab, page, MAX_ROWS - 24);
        const char* group = NULL;
        int done[PORT_PAUSE_FORMS_MAX] = {0};
        int k, f;
        /* the Modes page: its hub's buttons, a group each (a small one folded into another's), in
         * the page's order; on the hub only they are its rows, on a button's page only its groups' */
        const int modes = isModes(sCat);
        /* the tab's pages: a sub-tab for each of its layout groups with a row to show now, in the layout's order, and
           only the shown one's rows; none while a panel is open, on the search's results or on the title's hub */
        const SubTabs* subs = NULL;
        for (k = 0, sOrigCount = 0; k < m && k < MAX_ROWS; k++) {
            sOrig[sOrigCount++] = page[k].c.label; /* (every row of the page's: origHas) */
        }
        if (!modes && !search && sPanel == NULL && subTabsOn()) {
            static SubTabs sAutoTabs;
            memset(&sAutoTabs, 0, sizeof(sAutoTabs));
            sAutoTabs.tab = tab;
            for (k = 0; k < m; k++) {
                const char* g = page[k].group;
                int seen = 0, j;
                for (j = 0; j < sAutoTabs.count; j++) {
                    seen |= g != NULL && sAutoTabs.subs[j].group != NULL && strcmp(sAutoTabs.subs[j].group, g) == 0;
                }
                if (g != NULL && !seen && sAutoTabs.count < MAX_SUBS) {
                    sAutoTabs.subs[sAutoTabs.count].name = g;
                    sAutoTabs.subs[sAutoTabs.count++].group = g;
                }
            }
            if (sAutoTabs.count < 2) {
                /* (one group, or none: its strip is one tab, the tab's name, in the heading's place, so the page has
                   the strip's room too) */
                memset(&sAutoTabs, 0, sizeof(sAutoTabs));
                sAutoTabs.tab = tab;
                sAutoTabs.count = 1;
                sAutoTabs.subs[0].name = tab;
            }
            subs = &sAutoTabs;
        }
        if (subs != NULL) {
            int has[MAX_SUBS] = {0};
            for (k = 0; k < m; k++) {
                if (!pageRowHidden(&page[k])) {
                    has[subOf(subs, &page[k])] = 1;
                }
            }
            for (f = 0; f < sFormCount; f++) { /* (a form of no row of the page: as the trailing loop below places it) */
                if (!formHidden(f) && strcmp(formTab(f), tab) == 0 &&
                    (sForms[f]->section == NULL || !origHas(sForms[f]->section))) {
                    PortSettingsPageRow as;
                    memset(&as, 0, sizeof(as));
                    as.c.label = sForms[f]->section;
                    as.group = formGroup(f);
                    has[subOf(subs, &as)] = 1;
                }
            }
            for (k = 0; k < subs->count; k++) {
                if (has[k]) {
                    sSubShown[sSubShownCount++] = k;
                }
            }
            if (sSubShownCount > 0 && !has[sSub[sCat]]) {
                sSub[sCat] = sSubShown[0];
            }
            sSubTabs = sSubShownCount > 0 ? subs : NULL;
        }
        if (modes) {
            /* the button's page shown stays, by its name: a mode shown or left out on it moves the buttons */
            const char* shown = sGroup >= 0 && sGroup < sHubCount ? sHub[sGroup] : NULL;
            int at = sGroup;
            sHubCount = hubButtons(page, m, sHub);
            if (shown != NULL) {
                for (at = 0; at < sHubCount && strcmp(sHub[at], shown) != 0; at++) {
                }
            }
            sGroup = at < sHubCount ? at : -1;
        }
        if (modes && sGroup < 0) {
            for (i = 0; i < sHubCount; i++) {
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].kind = KIND_GROUP;
                sRows[sCount].form = -1;
                sRows[sCount++].label = sHub[i];
            }
            m = 0; /* (no rows of the page's own) */
        }
        if (modes && sGroup >= 0) { /* the button's name and picture heading its page */
            memset(&sRows[sCount], 0, sizeof(Row));
            sRows[sCount].kind = KIND_HEADING;
            sRows[sCount].label = portModesHubName(sHub[sGroup]);
            sRows[sCount].tab = sHub[sGroup];
            sRows[sCount].form = -1;
            sRows[sCount++].group = 1;
        } else if (!modes) {
            memset(&sRows[sCount], 0, sizeof(Row)); /* (not the last page's row's held, form or tab) */
            sRows[sCount].kind = KIND_HEADING;
            sRows[sCount].form = -1;
            sRows[sCount].group = 0;
            sRows[sCount++].label = tab;
        }
        if (sPanel != NULL && !search) {
            /* layout B: a panel: its name heading the book, its rows alone (panelHas below) */
            int has = 0;
            for (k = 0; k < m; k++) {
                has |= !pageRowHidden(&page[k]) &&
                       ((page[k].c.label != NULL && strcmp(page[k].c.label, sPanel) == 0) ||
                        (groupPanel(page[k].group) && strcmp(page[k].group, sPanel) == 0));
            }
            for (f = 0; f < sFormCount && !has; f++) { /* (a form of no row of the page: its own panel) */
                has = sForms[f]->section != NULL && strcmp(sForms[f]->section, sPanel) == 0 &&
                      strcmp(formTab(f), tab) == 0 && !formHidden(f);
            }
            if (has) {
                sRows[sCount - 1].label = sPanel;
            } else {
                sPanel = NULL; /* (its row gone: the page as it is) */
            }
        }
        if (search) { /* the words searched for: A types them again; then the rows found, under their pages' names */
            static char sQueryRow[96];
            memset(&sRows[sCount], 0, sizeof(Row));
            sRows[sCount].kind = KIND_SEARCH;
            sRows[sCount].form = -1;
            snprintf(sQueryRow, sizeof(sQueryRow), "%s %s", portTrGame("Search:"), sQuery);
            sRows[sCount].label = sQueryRow;
            sRows[sCount++].c.note = m > 0 ? "Change a setting right here, or {X} Go there for its own page. {A} here: "
                                             "search again."
                                           : "Nothing found for these words. {A}: search again.";
            if (momentKey != NULL) { /* the moment's name heading its rows; A on it: the search, as on the home */
                sRows[sCount - 1].label = momentKey;
                sRows[sCount - 1].c.note = "Settings that fit what you're doing now: change them right here, or {X} Go "
                                           "there for their page. {A} here: search every setting.";
            }
        }
        int gFrom = sCount;
        for (k = 0; k < m && sCount < MAX_ROWS - 6; rowGroupFill(gFrom, page[k].group), gFrom = sCount, k++) {
            const PortSettingsPageRow* p = &page[k];
            const char* label = p->c.label;
            /* (the tab the row's forms are on: the search's row's own, else this page's) */
            const char* rowTab = search ? p->c.tab : tab;
            int any = 0;
            if (pageRowHidden(p)) {
                continue;
            }
            if (modes && strcmp(hubButton(p), sHub[sGroup]) != 0) {
                continue; /* (another button's) */
            }
            if (sSubTabs != NULL && subOf(sSubTabs, p) != sSub[sCat]) {
                continue; /* (another sub-tab's) */
            }
            if (sSubTabs != NULL) {
                group = p->group; /* (no group's heading on a sub-tab's page: its tab names it) */
            }
            if (subTabsOn() && !search && (!modes || sGroup >= 0) && label != NULL) {
                /* layout B's panels: a row drawn inside another's (mode_panels.cpp) is in that one's panel; a row
                   with rows of its own beside it is one row opening its panel; in a panel, only its rows. The title
                   menu's Modes hub too, on a button's page: each mode one row on the left page, its rows on the
                   right (its forms were one list across both pages, the highlight over the spine) */
                const char* in = portSettingsInsideOf(p->c.tab, label);
                const int gp = groupPanel(p->group);
                if (sPanel != NULL) {
                    if (strcmp(label, sPanel) != 0 && (in == NULL || strcmp(in, sPanel) != 0) &&
                        !(gp && strcmp(p->group, sPanel) == 0)) {
                        continue;
                    }
                    group = p->group; /* (no group's heading in a panel) */
                } else if (in != NULL && (pageHasRow(page, m, in) || origHas(in) || portSettingsInsideOnly(p->c.tab, label))) {
                    continue;
                } else if (gp || panelRowsOf(page, m, p, rowTab) > 1 ||
                           /* (the Modes tab: every mode's row opens its own page, a one-row mode's and Versus
                              battle's too: its rows, then what it needs, where else it is and Hide this mode) */
                           (strcmp(tab, "Modes") == 0 && portModeIdOfRow(label) != NULL)) {
                    const char* pl = gp ? p->group : label; /* (a group whose rows are one panel: its name) */
                    Row* r = &sRows[sCount];
                    int seen = 0, j;
                    for (j = 1; j < sCount; j++) {
                        seen |= sRows[j].kind == KIND_PANEL && strcmp(sRows[j].label, pl) == 0;
                    }
                    if (seen) {
                        continue; /* (its panel's row already here: a group's, or a row listed twice) */
                    }
                    sCount++;
                    memset(r, 0, sizeof(*r));
                    r->kind = KIND_PANEL;
                    r->label = pl;
                    r->form = -1;
                    r->c.experimental = p->c.experimental;
                    r->held = titleNoFile() && (p->c.flags & PORT_SETTING_IN_GAME);
                    r->c.note = "Its rows are on the right page: {A} goes to them, {B} comes back.";
                    if (!gp && (p->c.kind == 0 || p->c.kind == 1 || p->c.kind == 2) && p->c.value != NULL) {
                        /* a setting with options of its own (Difficulty and its two custom numbers, Rumble and its
                           strength): its value on its row and changed there, as any setting's (left and right, a
                           click or tap on the value); A opens the options. Before, the panel had to be opened to
                           change the setting itself: one press more than when it was a plain row. */
                        r->c = p->c;
                        nextStart |= (p->c.flags & PORT_SETTING_NEXT_START) != 0;
                    }
                    continue;
                }
            }
            if (modes && p->group != NULL && strcmp(p->group, sHub[sGroup]) == 0) {
                group = p->group; /* (the button's own group: its name heads the page) */
            }
            if (p->group != NULL && (group == NULL || strcmp(p->group, group) != 0)) {
                Row* r = &sRows[sCount++];
                memset(r, 0, sizeof(*r));
                r->kind = KIND_SUBHEAD;
                r->label = p->group;
                r->form = -1;
                r->group = 1;
                group = p->group;
            }
            if (modes && label != NULL) {
                /* the title's Modes hub: an option of a mode whose own row isn't shown here (Paper Tower seed, The
                   Paper Tower needing a finished file) under the mode's name, never alone as if it were the mode
                   (the polish pass, 11-23: Runs listed "Paper Tower seed" where "The Paper Tower" belongs) */
                const char* host = portSettingsInsideOf(p->c.tab, label);
                if (host != NULL && portModeIdOfRow(host) != NULL && !pageHasRow(page, m, host)) {
                    int seen = 0, j;
                    for (j = 1; j < sCount; j++) {
                        seen |= sRows[j].kind == KIND_SUBHEAD && !sRows[j].group && sRows[j].form < 0 &&
                                sRows[j].label != NULL && strcmp(sRows[j].label, host) == 0;
                    }
                    if (!seen) {
                        Row* r = &sRows[sCount++];
                        memset(r, 0, sizeof(*r));
                        r->kind = KIND_SUBHEAD;
                        r->label = host;
                        r->form = -1;
                    }
                }
            }
            if (p->c.kind != 3) {
                if (strcmp(rowTab, "Display") == 0 && strcmp(label, "VSync") == 0 && /* (a string: its own row) */
                    (gPortSettingNotHere == NULL || !gPortSettingNotHere("Display", "Frame rate"))) {
                    memset(&sRows[sCount], 0, sizeof(Row));
                    sRows[sCount].form = -1;
                    sRows[sCount].kind = KIND_RATE;
                    sRows[sCount].label = "Frame rate";
                    sRows[sCount++].c.note = "Smoother motion on high-refresh screens; uses more power.";
                }
                nextStart |= (p->c.flags & PORT_SETTING_NEXT_START) != 0;
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = p->c.kind;
                sRows[sCount].label = label;
                sRows[sCount].held = titleNoFile() && (p->c.flags & PORT_SETTING_IN_GAME);
                sRows[sCount++].c = p->c;
                /* a control's own form (its section named as the control: what the full page draws under
                   its row, portSettingsSetBelow): its rows right under it (not the Modes hub's: its links) */
                for (f = 0; f < sFormCount && !modes; f++) {
                    if (!done[f] && sForms[f]->section != NULL && strcmp(sForms[f]->section, label) == 0 &&
                        strcmp(formTab(f), rowTab) == 0 && !formHidden(f)) {
                        done[f] = 1;
                        addForm(f, 0);
                    }
                }
                continue;
            }
            if (strcmp(rowTab, "Controls") == 0 && strcmp(label, "Bindings") == 0) {
                /* the Bindings page's row (pause_bindings_aurora.c) */
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = KIND_BINDINGS;
                sRows[sCount].label = "Bindings...";
                sRows[sCount++].c.note = "Every key and controller button: the game's, and Paper Cut's own shortcuts.";
                continue;
            }
            if (strcmp(label, "Versus battle") == 0) { /* (port/include/port/versus.h) */
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = KIND_VERSUS;
                sRows[sCount].label = "Versus battle";
                /* (short sentences: the help box gives each its own page, so the first reads whole) */
                sRows[sCount++].c.note = "Mario's team against Luigi's. Two players, one screen. "
                                         "Set up both sides, then fight in the Glitz Pit.";
                continue;
            }
#if defined(PORT_TOUCH_OVERLAY) || defined(ENCORE)
            if (strcmp(label, "Move the on-screen controls") == 0) { /* (port/include/port/touch_overlay.h) */
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = KIND_TOUCHEDIT;
                sRows[sCount].label = label;
                sRows[sCount++].c.note = "Closes the menu: over the paused game, drag the on-screen controls where you "
                                         "like and size them.";
                continue;
            }
#endif
            if (strcmp(label, "Photo mode") == 0) { /* (port/settings/features/photo_mode.cpp: A starts it) */
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = KIND_PHOTO;
                sRows[sCount].label = "Photo mode";
                sRows[sCount++].c.note = "Closes the menu and holds the game: the sticks move the camera, "
                                         "{OK:Return} takes a picture, {NORTH:H} hides the HUD, {BACK:Escape} goes "
                                         "back.";
                continue;
            }
            if (strcmp(label, "Map editor") == 0) { /* (port/include/port/map_edits.h) */
                if (!fieldHere() || portReplayActive() || portStateSyncOn() || !portLabOn("map_editor") ||
                    !portModeOn("map_editor")) {
                    continue; /* (in the field, not online or in a replay; not turned off: port/labs.h) */
                }
                memset(&sRows[sCount], 0, sizeof(Row));
                sRows[sCount].form = -1;
                sRows[sCount].kind = KIND_MAPEDIT;
                sRows[sCount].label = "Map editor";
                sRows[sCount].c.experimental = p->c.experimental; /* (its Experimental tag, port/labs.h) */
                sRows[sCount++].c.note = "Closes the menu: place pipes, blocks, NPCs and doors in this room, and save "
                                         "them as a mod.";
                continue;
            }
            {
                const int from = sCount;
                for (f = 0; f < sFormCount; f++) {
                    if (!done[f] && sForms[f]->section != NULL && strcmp(sForms[f]->section, label) == 0 &&
                        strcmp(formTab(f), rowTab) == 0 && !formHidden(f)) {
                        done[f] = any = 1;
                        addForm(f, 1);
                    }
                }
                if (!any) {
                    Row* r = &sRows[sCount++];
                    memset(r, 0, sizeof(*r));
                    r->kind = KIND_SECTION;
                    r->label = label;
                    {
                        /* (a section named as its group or a row above it in the group, Audio's Volume mixer under the
                           Volume heading and its Volume row: "More" (On the full page), never the name again; it
                           opens by its tab and group, not its name) */
                        int j;
                        if (p->group != NULL && strcmp(p->group, label) == 0) {
                            r->label = "More";
                        }
                        for (j = sCount - 2; j >= 0 && sRows[j].kind != KIND_SUBHEAD && sRows[j].kind != KIND_HEADING;
                             j--) {
                            if (sRows[j].label != NULL && strcmp(sRows[j].label, label) == 0) {
                                r->label = "More";
                            }
                        }
                    }
                    r->tab = rowTab; /* (a search's result: the full page on its own tab) */
                    r->form = -1;
                    r->c.experimental = p->c.experimental;
                    r->c.note = "Opens Paper Cut's full settings page on this category: this one isn't in the Start menu.";
                    r->desc = p->c.note; /* (the two-page view's right page says what it is, not left blank) */
                    r->c.label = label;  /* (its own name, "More" or not: the full page opens its fold) */
                }
                if (titleNoFile() && (p->c.flags & PORT_SETTING_IN_GAME) && strcmp(label, "Mods") != 0) {
                    /* (the title menu: no file to work on; the mod manager's needs none) */
                    int k2;
                    for (k2 = from; k2 < sCount; k2++) {
                        sRows[k2].held = sRows[k2].kind != KIND_SUBHEAD;
                    }
                }
            }
        }
        for (f = 0; f < sFormCount && sCount < MAX_ROWS - 6 && !search; f++) {
            if (subTabsOn() && !modes) {
                /* layout B: a form of no row of the page (its section not in the layout): on the last sub-tab, one
                   row opening its panel when it has more than one; a form whose section is a row of the page (on
                   another sub-tab, in a panel, lent away) never here */
                static PortPauseRow got[48];
                const char* sec = sForms[f]->section;
                if (done[f] || formHidden(f) || strcmp(formTab(f), tab) != 0 || (sec != NULL && origHas(sec))) {
                    continue;
                }
                if (sPanel != NULL) {
                    if (sec != NULL && strcmp(sec, sPanel) == 0) {
                        addForm(f, 1);
                    }
                    continue;
                }
                if (sSubTabs != NULL) {
                    /* (on the sub-tab naming its section, else the last) */
                    PortSettingsPageRow as;
                    memset(&as, 0, sizeof(as));
                    as.c.label = sec;
                    as.group = formGroup(f); /* (its section's page; no group of the table's: the last) */
                    if (subOf(sSubTabs, &as) != sSub[sCat]) {
                        continue;
                    }
                }
                const int rows = sec != NULL && !formOwnHeld(f) ? sForms[f]->rows(got, 48) : 0;
                if (rows > 1 || (rows == 1 && (got[0].flags & PORT_PAUSE_ROW_DIM) != 0)) {
                    Row* r = &sRows[sCount++];
                    memset(r, 0, sizeof(*r));
                    r->kind = KIND_PANEL;
                    r->label = sec;
                    r->form = f;
                    r->c.experimental = formExperimental(f);
                    r->c.note = "Its rows are on the right page: {A} goes to them, {B} comes back.";
                    for (k = 0; k < m; k++) {
                        /* (a form named as its own switch, the switch folded under a row not shown now: "Fuse
                           badges" with Badge presets off. The switch's value on this row and changed there, as any
                           setting with options of its own: else its row could only be reached inside the panel) */
                        if (page[k].c.label != NULL && strcmp(page[k].c.label, sec) == 0 &&
                            (page[k].c.kind == 0 || page[k].c.kind == 1 || page[k].c.kind == 2) &&
                            page[k].c.value != NULL &&
                            !pageRowHidden(&page[k])) {
                            const int tag = r->c.experimental;
                            r->c = page[k].c;
                            r->c.experimental = tag || page[k].c.experimental;
                            break;
                        }
                    }
                } else {
                    addForm(f, 1);
                }
                continue;
            }
            if (modes && subTabsOn() && sForms[f]->section != NULL && origHas(sForms[f]->section)) {
                continue; /* (a mode's form whose row is on the hub's pages: its panel's, never loose in the list) */
            }
            if (!done[f] && !formHidden(f) && strcmp(formTab(f), tab) == 0 && (!modes || formHubPage(f) == sGroup) &&
                (!modes || titleModeShown(sForms[f]->section, NULL)) &&
                (!modes || sPanel == NULL || (sForms[f]->section != NULL && strcmp(sForms[f]->section, sPanel) == 0))) {
                addForm(f, 1);
            }
        }
        if (sPanel != NULL && !search && !modes && strcmp(tab, "Modes") == 0 && portModeIdOfRow(sPanel) != NULL) {
            /* a mode's own page (port/include/port/modes_hub.h): after its start buttons and options, Needs, Also at
               and Hide this mode, rows of mode_pages.cpp's form */
            static PortPauseRow got[4];
            const int rows = portModePageRows(sPanel, got, 4);
            int form = -1;
            for (f = 0; f < sFormCount && form < 0; f++) {
                form = sForms[f] == portModePageForm() ? f : -1;
            }
            for (k = 0; form >= 0 && k < rows && sCount < MAX_ROWS - 3; k++) {
                Row* r = &sRows[sCount++];
                memset(r, 0, sizeof(*r));
                r->kind = KIND_FORM;
                r->label = got[k].label != NULL ? got[k].label : "";
                r->c.note = got[k].note;
                r->form = form;
                r->f = got[k];
                cutShort(r->f.text, sizeof(r->f.text));
                cutShort(r->f.value, sizeof(r->f.value));
            }
        }
    }
    /* a panel named as a form with one row of a value (Badge presets: Original, New badges, New and balanced): that
       value on the panel's row, and left or right changes it there, by any input, as the form's comment promises;
       A still opens the panel. Before, the preset could only be changed inside the panel, and right on the row did
       nothing (sp_tag_badge_presets_look_*, _mouse, _touch) */
    for (i = 0; i < sCount; i++) {
        Row* r = &sRows[i];
        int f;
        if (r->kind != KIND_PANEL || r->label == NULL || panelValued(r)) {
            continue;
        }
        for (f = 0; f < sFormCount; f++) {
            static PortPauseRow one[2];
            if (sForms[f]->section == NULL || strcmp(sForms[f]->section, r->label) != 0 || formHidden(f) ||
                formOwnHeld(f) || sForms[f]->act == NULL) {
                continue;
            }
            if (sForms[f]->rows(one, 2) == 1 && (one[0].value[0] != '\0' || one[0].valueTr != NULL) &&
                !(one[0].flags & (PORT_PAUSE_ROW_HEADING | PORT_PAUSE_ROW_DIM | PORT_PAUSE_ROW_CONFIRM))) {
                r->vform = f + 1;
                r->f = one[0];
                cutShort(r->f.value, sizeof(r->f.value));
            }
            break;
        }
    }
    if (pending && sCat >= 0 && nextStart) { /* (the home has its own, on its foot: homeRows) */
        memset(&sRows[sCount], 0, sizeof(Row));
        sRows[sCount].form = -1;
        sRows[sCount].kind = KIND_RESTART;
        sRows[sCount].label = "Restart now";
        sRows[sCount].c.flags = 0;
        sRows[sCount++].c.note = "Press {A} twice to restart; quick resume brings you back.";
    }
    if (sCat < 0 && sHomeFresh && was == NULL) {
        /* the home as the tab opens: the cursor on its first tab (Adventure), not on the quick row over it */
        sHomeFresh = 0;
        for (i = 0; i < sCount; i++) {
            if (sRows[i].home == HOME_GAME || sRows[i].home == HOME_DEVICE) {
                sRow = i;
                break;
            }
        }
    }
    for (i = 0; was != NULL && i < sCount; i++) {
        if (sRows[i].kind == wasKind &&
            (wasKind == KIND_FORM ? sRows[i].form == wasForm && sRows[i].f.id == wasId : sRows[i].label == was)) {
            at = i;
            if (wasKind != KIND_FORM || nth++ == wasNth) {
                break;
            }
        }
    }
    if (at >= 0) { /* (the n-th such row, else the last of them when fewer are left) */
        sRow = at;
        return; /* (the same row: a first A on it, Restart now's or a form row's, still waits for the second) */
    }
    sConfirm = 0; /* (the row asking is gone: Restart now once nothing is pending) */
    if (sRow >= sCount || !selectable(sRows[sRow].kind)) {
        sRow = buttonsShown() ? 0 : 1;
        while (sRow + 1 < sCount && !selectable(sRows[sRow].kind)) {
            sRow++;
        }
    }
}

static const SubTabs* sLeftSubs; /* ... and that page's strip (none is kept while a panel is open) */
static int sLeftSubN, sLeftSubShown[MAX_SUBS];
static const char* sPrevOf;  /* the panel sPrev was built for, */
static int sPrevCat, sPrevSub; /* on this tab and page, */
static u32 sPrevAt;          /* at this rows' build (built again when the settings changed: sRowsGen) */
/* The rows are built again (build) only when what they come from changed: the settings' values (another's
   setting shows or hides a row: widescreen's HUD), the language, the game's state the home reads. Every page
   turn, panel, sub-tab and search builds its own. Built every frame before, the whole settings table each time,
   the Settings ran at a few frames a second (an iPhone 17 Pro in a playtest: 9 fps). */
static unsigned sRowsSig;
static u32 sRowsGen;
static unsigned rowsSig(void) {
    const unsigned char* p = (const unsigned char*)portSettings();
    unsigned h = 2166136261u;
    size_t i;
    for (i = 0; i < sizeof(PortSettings); i++) {
        h = (h ^ p[i]) * 16777619u;
    }
    h = portSettingsValuesHash(h);
    /* (rows shown by state no setting holds: Remaster's Custom picked on its row changes no value, and its parts
       stayed hidden in the Start menu until another row changed one) */
    h = portSettingsShownHash(h);
    h = (h ^ (unsigned)portTrLanguage()) * 16777619u;
    h = (h ^ (unsigned)titleNoFile()) * 16777619u;
    h = (h ^ (unsigned)(size_t)portModeLeaveLabel()) * 16777619u;
    h = (h ^ (unsigned)portRemakeLookAvailable()) * 16777619u;
    h = (h ^ (unsigned)portLauncherBackAvailable()) * 16777619u;
    /* (a game linked or unlinked from a row: Link your games' rows read it, not a setting; they stayed
       "Not linked" until another row's A, the link itself landing after the press) */
    h = (h ^ (unsigned)portSpmLinked()) * 16777619u;
    h = (h ^ (unsigned)portPm64Linked()) * 16777619u;
    /* the forms on the page: their rows are the game's state as it is now (pause_forms.h: rows() each frame), not
       a setting's. Left out, a form's rows stayed as first built: the Raid page kept Quick join and Open a lobby
       once a lobby had opened (no Start now, no Leave the lobby; A on them "You're in a raid lobby already"),
       its clock stood still. Only the forms shown are asked, not the settings table */
    {
        static PortPauseRow got[48];
        unsigned char asked[PORT_PAUSE_FORMS_MAX];
        int r, k, m;
        memset(asked, 0, sizeof(asked));
        for (r = 0; r < sCount; r++) {
            const int f = sRows[r].form;
            if (sRows[r].kind != KIND_FORM || f < 0 || f >= sFormCount || f >= PORT_PAUSE_FORMS_MAX || asked[f] ||
                formOwnHeld(f)) {
                continue;
            }
            asked[f] = 1;
            m = sForms[f]->rows(got, 48);
            h = (h ^ (unsigned)m) * 16777619u;
            for (k = 0; k < m; k++) {
                const char* s;
                h = (h ^ (unsigned)got[k].id) * 16777619u;
                h = (h ^ got[k].flags) * 16777619u;
                h = (h ^ (unsigned)(size_t)got[k].label) * 16777619u;
                h = (h ^ (unsigned)(size_t)got[k].valueTr) * 16777619u;
                for (s = got[k].text; *s != '\0' && s < got[k].text + sizeof(got[k].text); s++) {
                    h = (h ^ (unsigned char)*s) * 16777619u;
                }
                for (s = got[k].value; *s != '\0' && s < got[k].value + sizeof(got[k].value); s++) {
                    h = (h ^ (unsigned char)*s) * 16777619u;
                }
            }
        }
    }
    return h;
}

typedef struct HomeRect {
    f32 x, y, w, h; /* its middle and its size (the columns': the row's whole band, for the pointer) */
    f32 s;          /* a key's letters; a column button's size against the Journal's */
    f32 kx;         /* a key: how much narrower than its words wanted (1: as wide; a crowded line's less) */
    int shown;      /* in view (a column's row scrolled away is not) */
} HomeRect;

typedef struct HomeLayout {
    HomeRect r[HOME_MAX];
    int lines;              /* the quick keys' lines (0-2) */
    f32 headY;              /* the headings' top */
    f32 step, lift;         /* the columns' rows apart; how far up the cursor's button stands */
    int rows, shown, first; /* the longer column's rows, those in view, the first of them */
} HomeLayout;

static int sHomeFirst; /* the columns' first row in view */

/* a key's words (the game's encoding): a switch's name and its value, a button's name */
static void homeKeyText(const Row* r, char* out, size_t size) {
    if (r->kind == 0 || r->kind == 1) {
        char name[96];
        snprintf(name, sizeof(name), "%s", portTrGame(r->label));
        snprintf(out, size, "%s: %s", name, portTrGame(r->c.value != NULL && *r->c.value != 0 ? "On" : "Off"));
    } else {
        snprintf(out, size, "%s", rowLabel(r));
    }
    for (; *out != '\0'; out++) { /* ('<' starts a tag in the game's text) */
        *out = *out == '<' ? '(' : *out == '>' ? ')' : *out;
    }
}

/* row k's place in its column (0 on), or its place among its line's keys; -1 for another zone's */
static int homeIndex(const Row* rows, int count, int k, int zone) {
    int i, at = 0;
    if (k < 0 || k >= count || rows[k].home != zone) {
        return -1;
    }
    for (i = 0; i < k; i++) {
        at += rows[i].home == zone;
    }
    return at;
}

/* the zone's at-th row (-1: its last), or -1 */
static int homeNth(const Row* rows, int count, int zone, int at) {
    int i, n = 0, last = -1;
    for (i = 0; i < count; i++) {
        if (rows[i].home == zone) {
            if (n++ == at) {
                return i;
            }
            last = i;
        }
    }
    return at < 0 ? last : -1;
}

/* the columns' view moved so row k (a column's) is in it */
static void homeShow(const Row* rows, int count, int k) {
    HomeLayout l;
    int at;
    if (k < 0 || k >= count || (rows[k].home != HOME_GAME && rows[k].home != HOME_DEVICE)) {
        return;
    }
    homeLayout(rows, count, &l);
    at = homeIndex(rows, count, k, rows[k].home);
    if (at < l.first) {
        sHomeFirst = at;
    } else if (at >= l.first + l.shown) {
        sHomeFirst = at - l.shown + 1;
    } else {
        sHomeFirst = l.first;
    }
}

/* of the zone's keys on the line whose middle is nearest y (any line: y far off), the one nearest x; -1 none */
static int homeNearest(const Row* rows, int count, const HomeLayout* l, int zone, f32 x, f32 y, int line) {
    int i, best = -1;
    f32 bestD = 0.0f;
    for (i = 0; i < count && i < HOME_MAX; i++) {
        f32 d;
        if (rows[i].home != zone || !l->r[i].shown || (line && fabsf(l->r[i].y - y) > 1.0f)) {
            continue;
        }
        d = fabsf(l->r[i].x - x);
        /* (a key the place stands under or over: that one, whichever's middle is nearer) */
        if (x >= l->r[i].x - l->r[i].w / 2.0f && x <= l->r[i].x + l->r[i].w / 2.0f) {
            d = 0.0f;
        }
        if (best < 0 || d < bestD) {
            best = i;
            bestD = d;
        }
    }
    return best;
}

/* The home walked by the pad or the keys: dx -1 left, 1 right; dy 1 up, -1 down. Along the quick keys and the
 * foot's left and right; up and down a column, left and right to the row beside it in the other; up from a
 * column's first row to the quick key over it, down from its last to the foot's key under it, and back the same
 * way; round from the foot down to the quick keys and from them up to the foot, as the game's lists go round.
 * 1: the cursor moved. */
static int homeMove(int dx, int dy) {
    HomeLayout l;
    const int zone = sRow < sCount ? sRows[sRow].home : HOME_NONE;
    const f32 quickY1 = HOME_TOP - HOME_KEY_H / 2.0f, quickY2 = quickY1 - HOME_KEY_H - HOME_KEY_GAP;
    int to = -1;
    f32 x, y;
    if (sCount <= 0 || sRow >= sCount) {
        return 0;
    }
    homeLayout(sRows, sCount, &l);
    x = sRow < HOME_MAX ? l.r[sRow].x : 0.0f;
    y = sRow < HOME_MAX ? l.r[sRow].y : 0.0f;
    if (zone == HOME_GAME || zone == HOME_DEVICE) {
        const int at = homeIndex(sRows, sCount, (int)sRow, zone);
        const int other = zone == HOME_GAME ? HOME_DEVICE : HOME_GAME;
        if (dy != 0) {
            to = at - dy >= 0 ? homeNth(sRows, sCount, zone, at - dy) : -1;
            if (to < 0 && dy > 0) { /* (off its top: the quick key over it, its lower line's; none: the foot's) */
                to = homeNearest(sRows, sCount, &l, HOME_QUICK, x, l.lines == 2 ? quickY2 : quickY1, 1);
                to = to < 0 ? homeNearest(sRows, sCount, &l, HOME_FOOT, x, 0.0f, 0) : to;
            } else if (to < 0) { /* (off its end: the foot's key under it; none: the quick keys') */
                to = homeNearest(sRows, sCount, &l, HOME_FOOT, x, 0.0f, 0);
                to = to < 0 ? homeNearest(sRows, sCount, &l, HOME_QUICK, x, quickY1, 1) : to;
            }
        } else if ((dx > 0) == (zone == HOME_GAME)) {
            to = homeNth(sRows, sCount, other, at);
            to = to < 0 ? homeNth(sRows, sCount, other, -1) : to; /* (the shorter column's last) */
        }
    } else if (zone == HOME_QUICK || zone == HOME_FOOT) {
        if (dx != 0) {
            const int at = homeIndex(sRows, sCount, (int)sRow, zone);
            to = at + dx >= 0 ? homeNth(sRows, sCount, zone, at + dx) : -1;
        } else if (zone == HOME_QUICK) {
            const int second = l.lines == 2 && fabsf(y - quickY2) < 1.0f;
            if (dy > 0 && second) {
                to = homeNearest(sRows, sCount, &l, HOME_QUICK, x, quickY1, 1);
            } else if (dy > 0) {
                to = homeNearest(sRows, sCount, &l, HOME_FOOT, x, 0.0f, 0);
            } else if (l.lines == 2 && !second) {
                to = homeNearest(sRows, sCount, &l, HOME_QUICK, x, quickY2, 1);
            } else {
                to = homeNth(sRows, sCount, x < 0.0f ? HOME_GAME : HOME_DEVICE, 0);
                to = to < 0 ? homeNth(sRows, sCount, x < 0.0f ? HOME_DEVICE : HOME_GAME, 0) : to;
                to = to < 0 ? homeNearest(sRows, sCount, &l, HOME_FOOT, x, 0.0f, 0) : to;
            }
        } else if (dy > 0) {
            to = homeNth(sRows, sCount, x < 0.0f ? HOME_GAME : HOME_DEVICE, -1);
            to = to < 0 ? homeNth(sRows, sCount, x < 0.0f ? HOME_DEVICE : HOME_GAME, -1) : to;
            to = to < 0 ? homeNearest(sRows, sCount, &l, HOME_QUICK, x, quickY1, 1) : to;
        } else {
            to = homeNearest(sRows, sCount, &l, HOME_QUICK, x, quickY1, 1);
        }
    } else { /* (a row of no place: the first) */
        to = 0;
    }
    if (to < 0 || to >= sCount || to == sRow) {
        return 0;
    }
    sRow = to;
    homeShow(sRows, sCount, to);
    return 1;
}

/* a category's help: the first few of its settings' names, in the game's encoding */
static void categoryNote(const char* tab, char* out, size_t size) {
    static PortSettingsControl controls[MAX_ROWS];
    const int n = portSettingsControls(controls, MAX_ROWS - 24);
    const int jp = strcmp(PORT_GAME_ID, "G8MJ01") == 0;
    int i, shown = 0, more = 0;
    size_t len = 0;
    out[0] = '\0';
    if (strcmp(tab, "Modes") == 0 || strncmp(tab, "hub:", 4) == 0) { /* the hub's buttons; "hub:<button>": its rows */
        static PortSettingsPageRow page[MAX_ROWS];
        static const char* buttons[MAX_HUB];
        const int m = portSettingsPageRows("Modes", page, MAX_ROWS - 24);
        const int hub = tab[0] == 'M';
        const int count = hub ? hubButtons(page, m, buttons) : m;
        for (i = 0; i < count; i++) {
            const char* name;
            if (hub) {
                name = portModesHubName(buttons[i]);
            } else if (pageRowHidden(&page[i]) || strcmp(hubButton(&page[i]), tab + 4) != 0) {
                continue;
            } else {
                name = page[i].c.label;
            }
            if (shown >= 3) {
                more = 1;
                break;
            }
            if (len < size) {
                len += snprintf(out + len, size - len, "%s%s", shown > 0 ? (jp ? "\x81\x45" : ", ") : "",
                                portTrGame(name));
            }
            shown++;
        }
        if (more && len < size) {
            snprintf(out + len, size - len, "%s", jp ? "\x81\x44\x81\x44\x81\x44" : "...");
        }
        return;
    }
    {
        /* a tab's pages (the layout's groups, as its strip names them): the first few */
        static PortSettingsPageRow page[MAX_ROWS];
        const int m = portSettingsPageRows(tab, page, MAX_ROWS - 24);
        const char* last = NULL;
        for (i = 0; i < m; i++) {
            const char* g = page[i].group;
            if (g == NULL || (last != NULL && strcmp(last, g) == 0) || pageRowHidden(&page[i])) {
                continue;
            }
            last = g;
            if (shown >= 4) {
                more = 1;
                break;
            }
            if (len < size) {
                len += snprintf(out + len, size - len, "%s%s", shown > 0 ? (jp ? "\x81\x45" : ", ") : "",
                                portTrGame(g));
            }
            shown++;
        }
        if (shown > 1 || more) { /* (pages to name: said; one page or none: its first settings instead) */
            if (more && len < size) {
                snprintf(out + len, size - len, "%s", jp ? "\x81\x44\x81\x44\x81\x44" : "...");
            }
            return;
        }
        out[0] = '\0';
        len = 0;
        shown = 0;
    }
    for (i = 0; i < sCatCount; i++) { /* a category with pages: their names */
        if (sCatParent[i] < 0 || strcmp(sCats[sCatParent[i]], tab) != 0) {
            continue;
        }
        if (shown >= 4) {
            more = 1;
            break;
        }
        if (len < size) {
            len += snprintf(out + len, size - len, "%s%s", shown > 0 ? (jp ? "\x81\x45" : ", ") : "",
                            portTrGame(sCats[i]));
        }
        shown++;
    }
    for (i = 0; i < n && !more; i++) {
        if (strcmp(controls[i].tab, tab) != 0) {
            continue;
        }
        if (shown >= 3) {
            more = 1;
            break;
        }
        if (len < size) {
            len += snprintf(out + len, size - len, "%s%s", shown > 0 ? (jp ? "\x81\x45" : ", ") : "",
                            portTrGame(controls[i].label));
        }
        shown++;
    }
    if (more && len < size) {
        snprintf(out + len, size - len, "%s", jp ? "\x81\x44\x81\x44\x81\x44" : "...");
    }
}

/* a button's help: what's in its page (a Modes hub button's, its rows) */
static void buttonNoteMake(const Row* r, char* out, size_t size) {
    char key[96];
    if (r->kind == KIND_GROUP) {
        snprintf(key, sizeof(key), "hub:%s", r->label);
        categoryNote(key, out, size);
    } else if (r->kind == KIND_PAGEKEY) { /* a page's key: the page's first settings' names */
        static PortSettingsPageRow page[MAX_ROWS];
        const int m = portSettingsPageRows(r->tab, page, MAX_ROWS - 24);
        const int jp = strcmp(PORT_GAME_ID, "G8MJ01") == 0;
        int i, shown = 0;
        size_t len = 0;
        out[0] = '\0';
        for (i = 0; i < m && len < size; i++) {
            if (page[i].group == NULL || strcmp(page[i].group, r->label) != 0 || pageRowHidden(&page[i]) ||
                page[i].c.label == NULL || portSettingsInsideOf(page[i].c.tab, page[i].c.label) != NULL) {
                continue;
            }
            if (shown >= 3) {
                snprintf(out + len, size - len, "%s", jp ? "\x81\x44\x81\x44\x81\x44" : "...");
                break;
            }
            len += snprintf(out + len, size - len, "%s%s", shown > 0 ? (jp ? "\x81\x45" : ", ") : "",
                            portTrGame(page[i].c.label));
            shown++;
        }
    } else if (r->kind == KIND_CATEGORY && strcmp(r->label, "Presets") == 0) {
        /* (the setup: what its page does, as the Presets row's note said) */
        snprintf(out, size, "%s",
                 portTrGame("A base, rules and packs: one choice sets every setting that changes play and every "
                            "extra. {A}: change the setup."));
    } else {
        categoryNote(r->label, out, size);
    }
}

/* buttonNoteMake's, kept: it reads the whole settings table, and the help box and speech ask every frame. Made
   again for another button or size, a language, or rows built anew (sRowsGen: a setting changed) */
static void buttonNote(const Row* r, char* out, size_t size) {
    static struct {
        int kind, lang;
        const char *label, *tab;
        size_t size;
        u32 gen;
        char text[600];
    } sKept[4];
    static int sNext;
    const int lang = portTrLanguage();
    int i;
    for (i = 0; i < 4; i++) {
        if (sKept[i].size == size && sKept[i].kind == r->kind && sKept[i].label == r->label &&
            sKept[i].tab == r->tab && sKept[i].gen == sRowsGen && sKept[i].lang == lang) {
            snprintf(out, size, "%s", sKept[i].text);
            return;
        }
    }
    buttonNoteMake(r, out, size);
    i = sNext++ & 3;
    sKept[i].kind = r->kind;
    sKept[i].lang = lang;
    sKept[i].label = r->label;
    sKept[i].tab = r->tab;
    sKept[i].size = size;
    sKept[i].gen = sRowsGen;
    snprintf(sKept[i].text, sizeof(sKept[i].text), "%s", out);
}

/* layout B: a panel's row that is a setting too (buildRows: its control kept on it): its value shown and changed
 * on the row */
static int panelValued(const Row* r) {
    /* (a number's too, Fast-forward speed with Fast-forward stays on in its panel: its row read as a bare arrow,
       no value, and left or right on it did nothing) */
    return r->kind == KIND_PANEL && r->c.value != NULL && (r->c.kind == 0 || r->c.kind == 1 || r->c.kind == 2);
}

/* a panel's row that shows a one-row form's value (Row.vform), changed by left and right as that form's row */
static int panelFormValued(const Row* r) {
    return r->kind == KIND_PANEL && r->vform > 0;
}

/* left (-1) or right (+1) on a panel's row that has a value: its setting's or its form's */
static int panelStep(const Row* r, int dir);

static void valueText(const Row* r, char* out, size_t size) {
    const PortSettingsControl* c = &r->c;
    out[0] = '\0';
    if (sNamesOnly) {
        return; /* (the left page under an open panel: the rows' names alone) */
    }
    if (r->kind == KIND_FORM || panelFormValued(r)) {
        snprintf(out, size, "%s", r->f.valueTr != NULL ? portTrGame(r->f.valueTr) : r->f.value);
    } else if (r->kind == KIND_SECTION) {
        snprintf(out, size, "%s", portTrGame("On the full page"));
    } else if (linkState(r) != NULL) {
        snprintf(out, size, "%s", portTrGame(linkState(r)));
    } else if (r->kind == KIND_RATE) {
        snprintf(out, size, "%s", portTrGame(kRateNames[rateIndex()]));
    } else if (panelValued(r) && c->kind == 2) {
        snprintf(out, size, c->format != NULL ? portTrGame(c->format) : "%d", *c->value);
    } else if (r->kind == 0 || r->kind == 1 || panelValued(r)) {
        const int v = *c->value;
        snprintf(out, size, "%s", v >= 0 && v < c->count && c->choices != NULL && c->choices[v] != NULL ? portTrGame(c->choices[v]) : "?");
    } else if (r->kind == 2) {
        snprintf(out, size, c->format != NULL ? portTrGame(c->format) : "%d", *c->value);
    }
    /* '<' starts a tag in the game's text: shown as a look-alike */
    for (; *out != '\0'; out++) {
        *out = *out == '<' ? '(' : *out == '>' ? ')' : *out;
    }
}

/* a row console-accurate mode locks (its value kept, not changeable): why, in English for portTrGame; NULL when
   it isn't locked. Drawn dimmed and said first in its help (review: the Remake icons and Remake models rows
   read "On" in full ink, as if live, under Console-accurate's GameCube look) */
static const char* caLockedWhy(const Row* r) {
    const char* why;
    if (!(r->kind == 0 || r->kind == 1 || r->kind == 2 || panelValued(r))) {
        return NULL;
    }
    if (!portConsoleAccurateLockedValue(r->c.flags, r->c.value)) {
        /* (the other reasons a row can't change now, gameplus.cpp's: dimmed and said the same way; Vivian's lines
           as in the remake without a linked remake, GitHub #99) */
        return portSettingWhyLocked(r->c.value);
    }
    why = portConsoleAccurateWhy(NULL, r->c.value);
    return why != NULL ? why : "Console-accurate mode is on: rules that change play stay as the original's.";
}

static int change(const Row* r, int dir);

static int panelStep(const Row* r, int dir) {
    if (panelFormValued(r)) {
        sMessage = formAct(r->vform - 1, r->f.id, dir);
        sMessageN++;
        return 1;
    }
    return change(r, dir);
}

static int change(const Row* r, int dir) {
    static Row own; /* (a panel's row that is a setting: changed as that setting's own row) */
    PortSettings* s = portSettings();
    const PortSettingsControl* c;
    int v;
    if (panelValued(r)) {
        own = *r;
        own.kind = r->c.kind;
        r = &own;
    }
    c = &r->c;
    if ((r->kind == 0 || r->kind == 1 || r->kind == 2) && portConsoleAccurateLockedValue(c->flags, c->value)) {
        /* console-accurate mode keeps it at the original's: said, with the buzzer (it was silent) */
        sMessage = portConsoleAccurateWhy(NULL, c->value) != NULL
                       ? portConsoleAccurateWhy(NULL, c->value) /* (the remake look's rows) */
                       : "Console-accurate mode is on: rules that change play stay as the original's.";
        sMessageN++;
        psndSFXOn((const char*)0x20014);
        return 0;
    }
    if ((r->kind == 0 || r->kind == 1 || r->kind == 2) && portSettingWhyLocked(c->value) != NULL) {
        sMessage = portSettingWhyLocked(c->value); /* (Play as with Brothers mode on) */
        sMessageN++;
        psndSFXOn((const char*)0x20014);
        return 0;
    }
    switch (r->kind) {
        case KIND_RATE:
            snprintf(s->framerate, sizeof(s->framerate), "%s", kRates[(rateIndex() + dir + RATE_COUNT) % RATE_COUNT]);
            break;
        case 0:
        case 1: {
            /* (a phone's memory: the choices above what it can hold are passed over, and said why) */
            const char* why = NULL;
            const int maxOk = r->kind == 1 ? portSettingChoiceMax(c->value, &why) : -1;
            const int count = maxOk >= 0 && maxOk < c->count - 1 ? maxOk + 1 : c->count;
            /* (and past a value this build can't use: the menu language's Japanese outside the JP release) */
            {
                int tries = count;
                v = *c->value;
                do {
                    v = (v + dir + count) % count;
                } while (--tries > 0 && v != *c->value && portSettingChoiceOff(c->value, v) != NULL);
            }
            *c->value = v;
            if (count < c->count && why != NULL) {
                sMessage = why;
                sMessageN++;
            }
            break;
        }
        case 2:
            v = *c->value + dir * c->step;
            v = v < c->min ? c->min : v > c->max ? c->max : v;
            if (v == *c->value) {
                return 0;
            }
            *c->value = v;
            break;
        default:
            return 0;
    }
    portSettingsApply();
    portSettingsSave();
    if (getenv("TTYD_INPUT") != NULL) { /* scripted runs (tests): the row changed from the menu, and to what */
        char shown[96];
        valueText(r, shown, sizeof(shown));
        printf("[pause] set %s: %s (%d)\n", r->label != NULL ? r->label : "?", shown,
               r->kind == KIND_RATE ? rateIndex() : *c->value);
        if (r->kind != KIND_RATE && (c->flags & PORT_SETTING_NEXT_START)) {
            /* (its help says so too: the change waits for Restart now) */
            printf("[pause] %s: applies from the next start\n", r->label != NULL ? r->label : "?");
        }
        fflush(stdout);
    }
    return 1;
}

/* A settings row's control (portSettingsControls', kind 0-2) changed as its row here changes it (change: the same
 * locks and their reasons, the choices a device can't use passed over, applied and saved), for a window that shows
 * the row somewhere else (the Options window, port/src/aurora/pou_aurora.c). dir: -1 or 1. 1 changed; 0 not, and
 * *why (when not NULL) the reason in English for portTrGame, or NULL at a number's end. The Start menu's own
 * help message is left as it was. */
int portPauseSettingsRowChange(const struct PortSettingsControl* c, int dir, const char** why) {
    const char* const wasMessage = sMessage;
    const int wasN = sMessageN;
    Row r;
    int changed;
    if (why != NULL) {
        *why = NULL;
    }
    if (c == NULL || c->value == NULL || c->kind < 0 || c->kind > 2) {
        return 0;
    }
    memset(&r, 0, sizeof(r));
    r.form = -1;
    r.kind = c->kind;
    r.label = c->label;
    r.c = *c;
    sMessage = NULL;
    changed = change(&r, dir);
    if (why != NULL) {
        *why = sMessage;
    }
    sMessage = wasMessage;
    sMessageN = wasN;
    return changed;
}

/* a category page's view: VISIBLE rows from sTop (1 on), the cursor in it */
static void follow(void) {
    if (sTop < 1) {
        sTop = 1;
    }
    if (sRow < sTop) {
        sTop = sRow < 1 ? 1 : sRow;
    }
    while (sTop < sRow && !inView(sRows, sTop, sRow)) { /* (a two-line row: a line more) */
        sTop++;
    }
}

static void move(int dir) {
    int tries = 0;
    if (sCount <= 0) {
        return;
    }
    do {
        sRow = (sRow + dir + sCount) % sCount;
    } while (!selectable(sRows[sRow].kind) && ++tries < sCount); /* (a page with nothing to pick: once round) */
    if (!buttonsShown()) {
        follow();
    }
}

/* to page cat (-1: the list), each page's cursor and view kept while the menu is open */
static void showPage(int cat) {
    const int toButtons = cat < 0 || isModes(cat) || hasPages(cat);
    if (toButtons && sCat >= 0 && !hubShown()) { /* (drawn as the book goes) */
        memcpy(sOut, sRows, sCount * sizeof(Row));
        sOutCount = sCount;
        sOutRow = sRow;
        sOutTop = sTop;
    }
    sPageRow[sCat + 1] = sRow;
    sPageTop[sCat + 1] = sTop;
    sCat = cat;
    sStrip = 0;
    sPanel = NULL;
    sGroup = -1; /* (the Modes page opens on its hub) */
    sRow = sPageRow[cat + 1] >= 0 ? sPageRow[cat + 1] : toButtons ? 0 : 1;
    sTop = sPageTop[cat + 1];
    sCount = 0; /* (the cursor from this page's own, not the last one's row) */
    sHomeFresh = cat < 0 && sPageRow[0] < 0; /* (the home never shown yet: on its first tab, buildRows) */
    sConfirm = 0;
    /* the Modes page, or a category with pages: the hub's buttons in from the right, no book (a page of
     * the category's: the book over them); back: the front page's in from the left */
    sSlideTo = toButtons ? 0.0f : 1.0f;
    sSideTo = isModes(cat) || hasPages(cat) || parentCat(cat) >= 0 ? 1.0f : 0.0f;
    build();
    if (!buttonsShown()) {
        follow();
    }
}

/* on the Modes page: to hub button g's page (its book up, the hub's buttons down, as a category's
 * page from the front page), or back to the hub (-1); each page's cursor and view kept */
static void showGroup(int g) {
    if (g < 0 && sGroup >= 0) { /* (drawn as the book goes) */
        memcpy(sOut, sRows, sCount * sizeof(Row));
        sOutCount = sCount;
        sOutRow = sRow;
        sOutTop = sTop;
        sGroupRow[sGroup] = sRow;
        sGroupTop[sGroup] = sTop;
        sRow = sPageRow[sCat + 1] >= 0 ? sPageRow[sCat + 1] : 0;
    } else if (g >= 0) {
        sPageRow[sCat + 1] = sRow; /* (the hub's cursor) */
        sRow = sGroupRow[g] >= 0 ? sGroupRow[g] : 1;
        sTop = sGroupTop[g];
    }
    sGroup = g;
    sCount = 0;
    sConfirm = 0;
    sSlideTo = g < 0 ? 0.0f : 1.0f;
    build();
    if (g >= 0) {
        follow();
    }
}

/* layout B: a form's rows alone on the book (a KIND_PANEL row's A), the page's row and view kept for B */
static void panelOpen(const char* label) {
    if (label == NULL) {
        return;
    }
    psndSFXOn((const char*)0x20012);
    if (sPanel == NULL && sCat >= 0 && sCat != sSearchCat && subTabsOn()) {
        /* (the two-page view: the page it is opened from stays on the left page) */
        sLeftCount = sCount < SIDE_MAX ? sCount : SIDE_MAX;
        memcpy(sLeft, sRows, (size_t)sLeftCount * sizeof(Row));
        sLeftRow = (int)sRow;
        sLeftTop = (int)sTop;
        sLeftSubs = sSubTabs;
        sLeftSubN = sSubTabs != NULL ? sSubShownCount : 0;
        memcpy(sLeftSubShown, sSubShown, sizeof(sLeftSubShown));
    } else if (sPanel == NULL) {
        sLeftCount = 0;
    }
    sPanelRow = sRow;
    sPanelTop = sTop;
    sPanel = label;
    sStrip = 0;
    sMessage = NULL;
    sConfirm = 0;
    sCount = 0;
    sRow = 1;
    sTop = 1;
    build();
    follow();
    printf("[pause] panel %s: %d rows\n", label, sCount - 1);
    if (splitOpen() && sPrevOf != label) { /* (a list's preview said it already) */
        printf("[book] right page: %s (%d rows)\n", label, sCount - 1);
    }
    fflush(stdout);
}

/* layout B: to the strip's tab at place `to` (sSubShown's), each sub-tab's cursor and view kept; how: the device,
 * for the tests' line. 1 the page turned. */
static int subGo(int to, const char* how) {
    const int was = stripCur();
    int slots;
    if (!stripShown() || to < 0 || to >= sSubShownCount || to == was) {
        return 0;
    }
    sSubRow[sCat][sSub[sCat]] = sRow;
    sSubTop[sCat][sSub[sCat]] = sTop;
    sSub[sCat] = sSubShown[to];
    sRow = sSubRow[sCat][sSub[sCat]] >= 1 ? sSubRow[sCat][sSub[sCat]] : 1;
    sTop = sSubTop[sCat][sSub[sCat]] >= 1 ? sSubTop[sCat][sSub[sCat]] : 1;
    sCount = 0; /* (the cursor from the sub-tab's own, not the last one's row) */
    sConfirm = 0;
    sMessage = NULL;
    build();
    follow();
    psndSFXOn((const char*)0x20005);
    slots = slotsBetween(sRows, 1, sCount);
    printf("[pause] sub-tab %s (by %s): %d of %d rows' room%s\n", sSubTabs->subs[sSub[sCat]].name, how, slots,
           VISIBLE, slots > VISIBLE ? " (scrolls)" : "");
    fflush(stdout);
    portSpeechMenu(portTrGame(sSubTabs->subs[sSub[sCat]].name));
    return 1;
}

/* a step along the strip (-1 left, 1 right), round from either end */
/* layout B (on a phone the sub-tab shown first was not the one selected): a page of sub-tabs
 * opens with the cursor on its strip, its sub-tab chosen; left and right pick another, down or A go into its rows.
 * A one-tab page opens on its first row. (A path to a row, tests' and the world's entrances': on that row.) */
static void stripFocusFirst(void) {
    if (stripShown() && sSubShownCount > 1) {
        if (!sStrip) {
            printf("[pause] the strip chosen first (%s)\n", sSubTabs->subs[sSub[sCat]].name);
            fflush(stdout);
        }
        sStrip = 1;
    }
}

static int subStep(int dir, const char* how) {
    if (!stripShown() || sSubShownCount < 2) {
        return 0;
    }
    return subGo((stripCur() + dir + sSubShownCount) % sSubShownCount, how);
}

static int pauseRowFind(const char* want);

/* the strip's tab named page (English: a layout group's name) turned to; 1 when the page shown has it */
static int subGoNamed(const char* page) {
    int i;
    if (page == NULL || !stripShown()) {
        return 0;
    }
    for (i = 0; i < sSubShownCount; i++) {
        if (strcmp(sSubTabs->subs[sSubShown[i]].name, page) == 0) {
            if (i != stripCur()) {
                subGo(i, "row");
            }
            return 1;
        }
    }
    return 0;
}

/* Where a row is now, by its English label: the category (a tab of the layout) and the page (its group; NULL none)
 * that list it and show it now. modesFirst: the Modes tab looked at first (a mode's own row, not its switch of the
 * same name on another tab). 1 found. */
static int rowHome(const char* label, int modesFirst, int* cat, const char** group) {
    static PortSettingsPageRow page[MAX_ROWS];
    const int modes = catNamed("Modes");
    int pass, c, k;
    for (pass = 0; label != NULL && pass < (modesFirst ? 2 : 1); pass++) {
        for (c = 0; c < sCatCount; c++) {
            int m;
            if (c == sSearchCat || hasPages(c) || (modesFirst && (pass == 0) != (c == modes))) {
                continue;
            }
            m = portSettingsPageRows(sCats[c], page, MAX_ROWS - 24);
            for (k = 0; k < m; k++) {
                if (page[k].c.label != NULL && strcmp(page[k].c.label, label) == 0 && !pageRowHidden(&page[k])) {
                    *cat = c;
                    *group = page[k].group;
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* The Modes hub's buttons from before 0.6.0 (the groups a host in the world, a results screen and a test's path
 * still name) and where each one's rows went: the tab and its page. A row named with the group is looked up by
 * its own label first (rowHome): the eight after-the-story switches are on Extras, the modes of that group on
 * Modes > Story. */
static const struct {
    const char* old;
    const char* tab;
    const char* page;
} kOldModes[] = {
    {"Party games", "Modes", "Party"},     {"Battles", "Modes", "Battles"},
    {"After the story", "Modes", "Story"}, {"Every day", "Modes", "Daily"},
    {"Modes shown", "Modes", "Shown"},     {"Story twists", "Adventure", "Twists"},
    {"Just for fun", "Extras", "Just for fun"},
};

static int oldModes(const char* group) {
    size_t i;
    for (i = 0; group != NULL && i < sizeof(kOldModes) / sizeof(kOldModes[0]); i++) {
        if (strcmp(kOldModes[i].old, group) == 0) {
            return (int)i;
        }
    }
    return -1;
}

/* tests ($TTYD_PAUSE_ROW): the row on the page shown by its label or the settings' name for it ("Bindings" finds
 * "Bindings..."), the cursor put on it; its index, or sCount when it isn't there */
static int pauseRowFindHere(const char* want);

/* layout B, tests: the panel a "Modes/<panel>/Row" path names ("Modes/Modes shown/Dungeon master"), searched
 * before anything else; "" none. Set by portPauseSettingsInit2 for its search alone. */
static char sPanelWant[64];

/* the panel labelled sPanelWant, on whichever sub-tab holds it, opened and searched for want; 1 found (the cursor on
 * it), else the page as it was */
static int pauseRowFindInNamedPanel(const char* want) {
    const int was = stripCur();
    const int subs = stripShown() ? sSubShownCount : 1;
    int s, r;
    if (sPanelWant[0] == '\0' || sPanel != NULL || !subTabsOn() || sCat < 0) {
        return 0;
    }
    for (s = 0; s < subs; s++) {
        if (stripShown() && s != stripCur()) {
            subGo(s, "row");
        }
        for (r = 1; r < sCount; r++) {
            if (sRows[r].kind == KIND_PANEL && sRows[r].label != NULL && strcmp(sRows[r].label, sPanelWant) == 0) {
                const int keepRow = r;
                sRow = r;
                panelOpen(sRows[r].label);
                if (pauseRowFindHere(want) < sCount) {
                    return 1;
                }
                sPanel = NULL; /* (the panel named, but not the row in it: closed again) */
                sCount = 0;
                sRow = keepRow;
                sTop = 1;
                build();
                break;
            }
        }
    }
    if (stripShown() && stripCur() != was) {
        subGo(was, "row");
    }
    return 0;
}

static int sFindOpensMode; /* (set by the menu's own path, portPauseSettingsInit2: a mode named opens its page) */
static int pauseRowFind(const char* want) {
    /* layout B: a row on another sub-tab's page turns to it first (the tests' paths name a page and a row); found
       is said by a flag (each page built anew has its own count of rows, the index alone can't say). A path that
       names a panel (Modes shown's checklist: the only place a mode switched off can be turned back on) looks in
       that panel first: the same name as a mode's own row elsewhere must not win, nor a mode off miss */
    int found, i;
    if (pauseRowFindInNamedPanel(want)) {
        return (int)sRow;
    }
    found = pauseRowFindHere(want) < sCount;
    const int was = stripCur();
    for (i = 0; !found && stripShown() && i < sSubShownCount; i++) {
        if (i != was && subGo(i, "row")) {
            found = pauseRowFindHere(want) < sCount;
        }
    }
    if (!found && stripShown() && stripCur() != was) {
        subGo(was, "row"); /* (not there either: back where it was) */
    }
    if (!found && sPanel == NULL && subTabsOn() && sCat >= 0) {
        /* a row inside a form's panel (layout B): that panel opened on it, on whichever sub-tab holds it */
        const int subs = stripShown() ? sSubShownCount : 1;
        int k, s, r;
        for (k = 0; k < subs && !found; k++) {
            /* (the page the path named first: "Modes/Runs/Start a run" is the Roguelike's row on Runs, not the
               row of that name in a panel of an earlier page) */
            s = stripShown() && was >= 0 && was < subs ? (was + k) % subs : k;
            if (stripShown() && s != stripCur()) {
                subGo(s, "row");
            }
            for (r = 1; r < sCount && !found; r++) {
                /* (not Modes shown's: its checklist names every mode, and a mode's own row is wanted) */
                if (sRows[r].kind == KIND_PANEL && strcmp(sRows[r].label, "Modes shown") != 0) {
                    const int keepRow = r;
                    sRow = r;
                    panelOpen(sRows[r].label);
                    found = pauseRowFindHere(want) < sCount;
                    if (!found) {
                        sPanel = NULL;
                        sCount = 0;
                        sRow = keepRow;
                        sTop = 1;
                        build();
                    }
                }
            }
        }
        if (!found && stripShown() && stripCur() != was) {
            subGo(was, "row");
        }
    }
    if (found && sFindOpensMode && sPanel == NULL && sCat >= 0 && sCat < sCatCount &&
        strcmp(sCats[sCat], "Modes") == 0 &&
        sRow < sCount && sRows[sRow].kind == KIND_PANEL && !panelValued(&sRows[sRow]) && sRows[sRow].label != NULL &&
        strcmp(sRows[sRow].label, want) == 0 && portModeIdOfRow(sRows[sRow].label) != NULL) {
        /* a path that names a mode ("Modes/Party/Raid boss": a host in the world, the scenarios from before the
           Modes tab): into the mode's own page, the cursor on its first row, as the mode's rows were reached under
           its name before it had a page. (The path's own log line still names the mode.) */
        panelOpen(sRows[sRow].label);
    }
    return found ? (int)sRow : sCount;
}

static int pauseRowFindHere(const char* want) {
    int i;
    for (i = 0; i < sCount; i++) {
        /* (a form's row with no label of its own shows its text: Chapter select's "Chapter 1" rows, r67_mpfix10's
           "no match for Modes/After the story/Chapter 1") */
        const char* name = sRows[i].kind == KIND_FORM && sRows[i].label != NULL && sRows[i].label[0] == '\0'
                               ? sRows[i].f.text
                               : sRows[i].label;
        if (name != NULL && selectable(sRows[i].kind) &&
            (strcmp(name, want) == 0 ||
             (strncmp(name, want, strlen(want)) == 0 && strcmp(name + strlen(want), "...") == 0))) {
            sRow = i;
            sTop = i - 1 < 1 ? 1 : i - 1;
            if (!buttonsShown()) {
                follow();
            }
            return i;
        }
    }
    /* a form's name heading its rows (a form of more than one row: the shipping raid's "Raid boss" over Quick join
     * ... Play here): its first row. Else the same name elsewhere won (the Box Office's "Raid boss" line, which
     * opens the Playbill: r64_fonts2's mode rows) */
    for (i = 0; i < sCount; i++) {
        if (sRows[i].label != NULL && sRows[i].kind == KIND_SUBHEAD && strcmp(sRows[i].label, want) == 0 &&
            i + 1 < sCount && selectable(sRows[i + 1].kind)) {
            sRow = i + 1;
            sTop = i < 1 ? 1 : i;
            if (!buttonsShown()) {
                follow();
            }
            return i + 1;
        }
    }
    /* a form with no heading of its name, named by its section (the mode's name): its first row ("Quiz party" is
     * "Start a quiz party", "Trophy room" "Visit the trophy room", the Box Office's and This week's first line;
     * before Plan 1 these matched only the mode's switch on Enhancements > Field) */
    for (i = 0; i < sCount; i++) {
        if (sRows[i].form >= 0 && sRows[i].form < sFormCount && selectable(sRows[i].kind) &&
            sForms[sRows[i].form]->section != NULL && strcmp(sForms[sRows[i].form]->section, want) == 0) {
            sRow = i;
            sTop = i - 1 < 1 ? 1 : i - 1;
            if (!buttonsShown()) {
                follow();
            }
            return i;
        }
    }
    return sCount;
}

static void searchTyped(const char* text) {
    snprintf(sQuery, sizeof(sQuery), "%s", text != NULL ? text : "");
    sSearchGo = sQuery[0] != '\0';
    if (sSearchGo) {
        sMoment = 0; /* (the words' results now, not the moment's) */
    }
}

/* the search's keyboard (the game's own keys on screen; a keyboard's keys type straight into it, menu_typing.h) */
static void searchOpen(void) {
    const char* test = getenv("TTYD_SETTINGS_SEARCH"); /* (tests: the words already typed) */
    if (sQuery[0] == '\0' && test != NULL) {
        snprintf(sQuery, sizeof(sQuery), "%s", test);
    }
    portPauseTextOpen("Search settings", sQuery, (int)sizeof(sQuery) - 1, PORT_PAUSE_CHARS_NAME, searchTyped);
}

/* a result's own place: its page (a mode's hub button's page), the cursor on its row */
static void goThereAt(const char* tab, const char* label);
static void goThere(const Row* from) {
    goThereAt(from->form >= 0 ? formTab(from->form) : from->kind == KIND_SECTION ? from->tab : from->c.tab,
              from->form >= 0 ? sForms[from->form]->section : from->label);
}

/* Go there asked by a form (Your games' rows, port/include/port/settings_search.h): done next frame, the form's act
 * over by then */
static const char* sGoTab;
static const char* sGoLabel;
void portPauseSettingsGoTo(const char* tab, const char* label) {
    sGoTab = tab;
    sGoLabel = label;
}

static void goThereAt(const char* tab, const char* label) {
    int cat, i;
    if (tab == NULL || label == NULL) {
        return;
    }
    {
        /* (the tab as named, or an old tab's name's new one; the row's own tab by its label when it is on another
           now: "Remake" / "Remake rules", asked by Your games' rows) */
        const char* group = NULL;
        int rowCat = -1;
        cat = catMeant(tab);
        if (rowHome(label, 0, &rowCat, &group) && rowCat != cat) {
            static PortSettingsPageRow page[MAX_ROWS];
            const int m = cat >= 0 ? portSettingsPageRows(sCats[cat], page, MAX_ROWS - 24) : 0;
            int here = 0;
            for (i = 0; i < m && !here; i++) {
                here = page[i].c.label != NULL && strcmp(page[i].c.label, label) == 0;
            }
            if (!here) {
                cat = rowCat;
            }
        }
    }
    if (cat < 0 || cat >= sCatCount || cat == sSearchCat) {
        return;
    }
    printf("[pause] search: to %s on %s\n", label, tab);
    fflush(stdout);
    showPage(cat);
    if (isModes(cat)) {
        static PortSettingsPageRow page[MAX_ROWS];
        const int m = portSettingsPageRows("Modes", page, MAX_ROWS - 24);
        const char* button = NULL;
        for (i = 0; i < m && button == NULL; i++) {
            button = strcmp(page[i].c.label, label) == 0 ? hubButton(&page[i]) : NULL;
        }
        for (i = 0; button != NULL && i < sCount; i++) {
            if (sRows[i].kind == KIND_GROUP && strcmp(sRows[i].label, button) == 0) {
                sRow = i;
                showGroup(i);
                break;
            }
        }
    }
    for (i = 0; i < sCount; i++) {
        const Row* r = &sRows[i];
        if (selectable(r->kind) && ((r->form >= 0 && sForms[r->form]->section != NULL &&
                                     strcmp(sForms[r->form]->section, label) == 0) ||
                                    (r->form < 0 && r->label != NULL && strcmp(r->label, label) == 0))) {
            sRow = i;
            break;
        }
    }
    if (i >= sCount && strchr(label, '/') != NULL) {
        /* ("Panel/Row": a row of that named panel, Modes shown's Remix or Curtain call switch, Things to try's Show
           me for them) */
        const char* slash = strchr(label, '/');
        snprintf(sPanelWant, sizeof(sPanelWant), "%.*s", (int)(slash - label), label);
        i = pauseRowFindInNamedPanel(slash + 1) ? (int)sRow : sCount;
        sPanelWant[0] = '\0';
    } else if (i >= sCount && !buttonsShown()) {
        /* (layout B: a row on another of the page's sub-tabs, or inside one of its panels, as $TTYD_PAUSE_ROW finds
           one: Things to try's Show me for Brothers mode, Photo mode, a switch under More...) */
        i = pauseRowFind(label);
    }
    /* (tests: whether the row was found on that page, or the page alone shown) */
    printf("[pause] search: %s %s\n", i < sCount ? "landed on" : "no row", label);
    fflush(stdout);
    sSlide = sSlideTo;
    follow();
}

/* The Experimental tag (port/include/port/labs.h) once per heading: a heading whose feature is Experimental, or
 * whose rows all are, wears it; its rows then don't (each row under an Experimental heading repeated it). The
 * heading row i stands under (a form's or a group's), -1 for none. */
static int headOf(const Row* rows, int i) {
    int j;
    for (j = i - 1; j >= 0; j--) {
        if (rows[j].kind == KIND_SUBHEAD || rows[j].kind == KIND_HEADING) {
            return rows[j].kind == KIND_SUBHEAD ? j : -1;
        }
    }
    return -1;
}

static int headTagged(const Row* rows, int count, int h) {
    int j, any = 0;
    if (h < 0 || rows[h].kind != KIND_SUBHEAD) {
        return 0;
    }
    if (rows[h].c.experimental) {
        return 1;
    }
    for (j = h + 1; j < count && rows[j].kind != KIND_SUBHEAD && rows[j].kind != KIND_HEADING; j++) {
        if (!rows[j].c.experimental) {
            return 0;
        }
        any = 1;
    }
    return any;
}

/* row i's own tag: it is Experimental and its heading doesn't say so already */
static int rowTagged(const Row* rows, int count, int i) {
    return rows[i].c.experimental && !headTagged(rows, count, headOf(rows, i));
}
