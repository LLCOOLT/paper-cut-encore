"""Recomp Achievements' list for RecompLauncher, made from the game's own table.

usage: python tools/recomp_achievements.py [--check]

Every row of kList in extern/paper_cut/src/common/achievements_pc.c becomes an entry: its number, title, description,
points and type, and as its event the name that the game sends when it is earned. The rows of kBoards become the
leaderboards. The words are those that this game shows (features/paper_cut/words.inc). The icons are built-in ones of the
launcher, picked by the item that the game shows beside the achievement.

The list is not part of a release: it is uploaded in the launcher's developer hub. --check changes nothing and fails when
docs/recomp_achievements.json is no longer what the table says."""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLE = os.path.join(ROOT, "extern", "paper_cut", "src", "common", "achievements_pc.c")
WORDS = os.path.join(ROOT, "features", "paper_cut", "words.inc")
LIST = os.path.join(ROOT, "docs", "recomp_achievements.json")

TEXT = r'"((?:[^"\\]|\\.)*)"'
ROW = re.compile(r"\{(\d+),\s*(\d+),\s*(T_\w+),\s*\"(\w+)\",\s*" + TEXT + r",\s*" + TEXT + r",\s*K_\w+,\s*[^,]+,\s*(?:NULL|\"\w+\"),"
                 r"\s*[^,]+,\s*(C_\w+),\s*[^,]+,\s*(\w+)\s*(?:,\s*\"\w+\")?\s*\}")
BOARD = re.compile(r"\{(\d+),\s*" + TEXT + r",\s*" + TEXT + r",\s*\"(\w+)\",\s*([01]),\s*(?:NULL|\"\w+\")\}")

TYPES = {"T_NONE": None, "T_BONUS": None, "T_PROG": "progression", "T_WIN": "win", "T_MISS": "missable"}
GROUPS = {
    "C_STORY": ("flag", "gold"), "C_EXPLORE": ("map", "green"), "C_COLLECT": ("gem", "cyan"), "C_BATTLE": ("swords", "red"),
    "C_PLAYAS": ("controller", "purple"), "C_MODES": ("puzzle", "orange"), "C_MULTI": ("together", "pink"),
    "C_PM64": ("star", "blue"), "C_SECRET": ("secret", "gray"),
}
# part of an item's name -> icon; the first that fits
ITEMS = [
    ("SKULL", "skull"), ("CHAMPS_BELT", "crown"), ("STOPWATCH", "timer"), ("TIMING", "timer"), ("SLOW", "slow"),
    ("CRYSTAL_STAR", "gem"), ("DIAMOND_STAR", "gem"), ("EMERALD_STAR", "gem"), ("RUBY_STAR", "gem"),
    ("SAPPHIRE_STAR", "gem"), ("GARNET_STAR", "gem"), ("GOLD_STAR", "star"), ("SHOOTING_STAR", "star"),
    ("STAR_PIECE", "star"), ("SHINE_SPRITE", "sparkles"), ("STAR_KEY", "key"), ("GROTTO_KEY", "key"),
    ("MAP", "map"), ("COIN", "coins"), ("GOLD_BAR", "coins"), ("LOTTERY", "dice"), ("CARD", "dice"),
    ("HEART", "heart"), ("UP_ARROW", "mountain"), ("PEEKABOO", "target"), ("BOOS_SHEET", "ghost"),
    ("EMBLEM", "together"), ("SUPER_LUIGI", "book"), ("DIARY", "book"), ("COOKBOOK", "book"), ("MAIL", "book"),
    ("POSTAGE", "book"), ("ROUTING", "book"), ("POSTER", "book"), ("DUBIOUS_PAPER", "book"), ("TICKET", "flag"),
    ("FIRE", "flame"), ("THUNDER", "bolt"), ("POWER", "bolt"), ("ICE_STORM", "moon"), ("SNOW", "moon"),
    ("SHIELD", "shield"), ("SHELL", "shield"), ("DEFEND", "shield"), ("DODGE", "shield"), ("LAST_STAND", "shield"),
    ("BOMB", "bomb"), ("HAMMER", "build"), ("WHACKA", "build"), ("BOOTS", "steps"), ("JUMP", "steps"),
    ("MYSTERY", "secret"), ("PAPER_CURSE", "magic"), ("RUIN_POWDER", "magic"), ("ULTRA_STONE", "magic"),
    ("DIZZY", "sparkles"), ("APPEAL", "music"), ("AUDIENCE", "music"), ("PRESENT", "gift"), ("PACKAGE", "gift"),
    ("BOX", "gift"), ("SACK", "gift"), ("CAKE", "gift"), ("TART", "gift"), ("MEAT", "gift"), ("ZESS", "gift"),
    ("PEACH", "gift"), ("POP", "gift"), ("COCONUT", "leaf"), ("FLOWER", "leaf"), ("HORSETAIL", "leaf"),
    ("SHROOM", "leaf"), ("PUNI", "bug"), ("DATA_DISK", "controller"), ("REPEL", "fast"), ("DRAIN", "heart"),
    ("FIRST_ATTACK", "fast"), ("FP_PLUS", "magic"), ("POINT_SWAP", "dice"), ("DOUBLE_DIP", "gift"),
]


def plain(text):
    return text.replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")


def read_table(source, name, end, pattern):
    """the rows of a table, and how many it has"""
    body = source[source.index(name):]
    body = re.sub(r"/\*.*?\*/", "", body[:body.index(end)], flags=re.S)
    body = re.sub(r'"\s*\n\s*"', "", body)
    return pattern.findall(body), len(re.findall(r"^\s*\{\d+,", body, re.M))


def read_words():
    """what Paper Cut says -> what this game says"""
    body = re.sub(r'"\s*\n\s*"', "", open(WORDS, encoding="utf-8").read())
    return {plain(a): plain(b) for a, b in re.findall(r"\{" + TEXT + r",\s*" + TEXT + r"\}", body)}


def pick_icon(kind, group, item):
    if TYPES[kind] == "win":
        return "trophy:gold"
    icon, colour = GROUPS[group]
    return next((name for part, name in ITEMS if part in item), icon) + ":" + colour


def make():
    """the list, and what is wrong with it"""
    source, words, wrong = open(TABLE, encoding="utf-8").read(), read_words(), []

    def say(text):
        text = plain(text)
        return words.get(text, text)

    rows, count = read_table(source, "static const Achievement kList[]", "#define COUNT", ROW)
    boards, board_count = read_table(source, "static const Board kBoards[]", "#define BOARDS", BOARD)
    if (len(rows), len(boards)) != (count, board_count):
        wrong.append(f"read {len(rows)} of {count} achievements and {len(boards)} of {board_count} leaderboards")
    achievements, leaderboards = [], []
    for number, points, kind, event, title, note, group, item in rows:
        entry = {"id": int(number), "title": say(title), "description": say(note), "points": int(points)}
        if TYPES[kind]:
            entry["type"] = TYPES[kind]
        if kind == "T_BONUS":
            entry["bonus"] = True
        entry["event"], entry["icon"] = event, pick_icon(kind, group, item)
        achievements.append(entry)
    for number, title, note, form, is_lower_better in boards:
        entry = {"id": int(number), "title": say(title), "description": say(note), "format": form}
        if is_lower_better == "1":
            entry["lower_is_better"] = True
        leaderboards.append(entry)
    for what in ("id", "event", "title"):
        values = [a[what] for a in achievements]
        wrong += [f"{what} {v!r} is there twice" for v in sorted({v for v in values if values.count(v) > 1})]
    wrong += [f"{a['event']}: {a['points']} points; the launcher takes 5, 10, 25 and 50" for a in achievements if a["points"] not in (5, 10, 25, 50)]
    if not any(a.get("type") == "win" for a in achievements):
        wrong.append("nothing wins the game")
    return {"format": 1, "game": "paper-cut-encore", "source": "events", "console": "switch", "versions": ">=0.1.0",
            "achievements": achievements, "leaderboards": leaderboards}, wrong


def write(the_list):
    """as text, an entry in each line"""
    parts = []
    for key, value in the_list.items():
        if isinstance(value, list):
            value = "[\n" + ",\n".join("    " + json.dumps(entry, ensure_ascii=False) for entry in value) + "\n  ]"
        else:
            value = json.dumps(value)
        parts.append(f"  {json.dumps(key)}: {value}")
    return "{\n" + ",\n".join(parts) + "\n}\n"


def main():
    the_list, wrong = make()
    text = write(the_list)
    if "--check" in sys.argv[1:]:
        if not os.path.isfile(LIST) or open(LIST, encoding="utf-8").read() != text:
            wrong.append("docs/recomp_achievements.json is not up to date: run tools/recomp_achievements.py and upload the list again")
    elif not wrong:
        with open(LIST, "w", encoding="utf-8", newline="\n") as file:
            file.write(text)
    print(f"{len(the_list['achievements'])} achievements, {sum(a['points'] for a in the_list['achievements'])} points, "
          f"{len(the_list['leaderboards'])} leaderboards")
    for one in wrong:
        print("WRONG:", one)
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
