// For the test: says what a script reads, changes a setting, and wins one battle for its coins.
namespace kinds {

bool g_IsOver = false;

void start() {
    g_IsOver = false;
    read();
    mode::Log("set " + option::Set("kinds.number", 150) + option::Set("kinds.number", 900) + option::Set("kinds.nothing", 1));
    read();
}

void battle() {
    if (!g_IsOver) {
        mode::Fight("tik_gesso");
    }
}

void win() {
    g_IsOver = true;
    mode::Log("coins " + pouch::GetCoin());
}

void read() {
    mode::Log("kinds " + option::Get("kinds.switch") + " " + option::Get("kinds.choice") + (option::Is("kinds.choice", "hard") ? " hard " : " ") +
              option::Get("kinds.number") + " " + option::Get("kinds.wrong") + " " + option::Get("kinds.missing"));
}

}
