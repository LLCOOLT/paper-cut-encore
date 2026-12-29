// Leaderboards: shows what the runs have kept with runs::AddResult. It changes nothing.
namespace leaderboards {

// The boards by the names that the runs give them, and the texts of their titles.
array<string> g_Boards;
array<string> g_Titles;

void Add(const string& board, const string& title) {
    if (runs::GetResultCount(board) > 0 || leaderboards::GetOnlineCount(board) > 0) {
        g_Boards.insertLast(board);
        g_Titles.insertLast(title);
    }
}

void FindBoards() {
    const array<string> COURSES = {"petal_dash", "shhwonk_road", "rogueport_rush", "sewer_sprint", "boggly_run", "twilight_trail", "keelhaul_jungle", "fahr_loop"};
    const array<string> COURSE_TITLES = {"PETAL_DASH", "SHHWONK_ROAD", "ROGUEPORT_RUSH", "SEWER_SPRINT", "BOGGLY_RUN", "TWILIGHT_TRAIL", "KEELHAUL_JUNGLE", "FAHR_LOOP"};
    const array<string> TRIALS = {"koops_grotto", "bobbery_sewers", "vivian_palace", "goombella_meadows", "goombella_sewers", "yoshi_meadows", "yoshi_moon", "bobbery_moon", "flurrie_sewers", "mowz_keelhaul"};
    const array<string> TRIAL_TITLES = {"KOOPS_GROTTO", "BOBBERY_SEWERS", "VIVIAN_PALACE", "GOOMBELLA_MEADOWS", "GOOMBELLA_SEWERS", "YOSHI_MEADOWS", "YOSHI_MOON", "BOBBERY_MOON", "FLURRIE_SEWERS", "MOWZ_KEELHAUL"};
    g_Boards.resize(0);
    g_Titles.resize(0);
    string dailyBoard = leaderboards::GetDailyBoardKey();
    if (leaderboards::IsOnlineEnabled()) {
        leaderboards::RefreshBoard(dailyBoard);
    }
    Add(dailyBoard, "LEADERBOARDS_DAILY_BOARD");
    Add("pit_1000", "PIT_1000_TITLE");
    Add("paper_tower", "PAPER_TOWER_TITLE");
    Add("paper_tower_time", "LEADERBOARDS_TOWER_TIME");
    for (uint i = 0; i < COURSES.length(); i++) {
        Add("time_" + COURSES[i], "TIME_TRIALS_" + COURSE_TITLES[i]);
    }
    for (uint i = 0; i < TRIALS.length(); i++) {
        Add("field_" + TRIALS[i], "FIELD_TRIALS_" + TRIAL_TITLES[i]);
    }
}

string GetLine(const string& board, int place) {
    int value = runs::GetResult(board, place);
    // These two count floors, all others time.
    bool isFloor = board == "pit_1000" || board == "paper_tower";
    string text;
    ::sprint(text, msg::GetText(isFloor ? "LEADERBOARDS_FLOOR" : "LEADERBOARDS_TIME"), "" + (place + 1), isFloor ? "" + value : runs::GetTimeText(value),
             runs::GetResultDay(board, place));
    return text;
}

/** One board, three lines to a message. */
void Show(uint index) {
    int onlineCount = leaderboards::GetOnlineCount(g_Boards[index]);
    if (onlineCount > 0) {
        for (int first = 0; first < onlineCount; first += 3) {
            string text = msg::GetText(g_Titles[index]);
            for (int place = first; place < onlineCount && place < first + 3; place++) {
                text += "\n" + leaderboards::GetOnlineLine(g_Boards[index], place);
            }
            mode::SetText("LEADERBOARDS_MESSAGE", text);
            msg::Print("LEADERBOARDS_MESSAGE");
        }
    }
    int count = runs::GetResultCount(g_Boards[index]);
    for (int first = 0; first < count; first += 3) {
        string text = msg::GetText(g_Titles[index]);
        for (int place = first; place < count && place < first + 3; place++) {
            text += "\n" + GetLine(g_Boards[index], place);
        }
        mode::SetText("LEADERBOARDS_MESSAGE", text);
        msg::Print("LEADERBOARDS_MESSAGE");
    }
}

void start() {
    FindBoards();
    mode::Log("result: " + g_Boards.length() + " boards");
    if (g_Boards.length() == 0) {
        msg::Print("LEADERBOARDS_EMPTY");
        return;
    }
    for (;;) {
        runs::SetQuestion(msg::GetText("LEADERBOARDS_WHICH"), msg::GetText("LEADERBOARDS_DONE"));
        for (uint i = 0; i < g_Titles.length(); i++) {
            runs::AddRow(msg::GetText(g_Titles[i]));
        }
        wait(run("runs::Ask"));
        int answer = runs::GetAnswer();
        if (answer < 0) {
            return;
        }
        Show(uint(answer));
    }
}

}
