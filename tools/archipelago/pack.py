"""pack.py FILE.apworld: packs Paper Cut's Archipelago world (the folder papercut) for the folder custom_worlds of Archipelago.

The world is Paper Cut's own: data.json is written there from its code, and extern/paper_cut/archipelago/papercut_ap_data.h has the
same numbers for the game. --check says whether the two still belong together."""
import json
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
WORLD = os.path.join(HERE, "papercut")
NUMBERS = os.path.join(HERE, "..", "..", "extern", "paper_cut", "archipelago", "papercut_ap_data.h")
CONTAINER_VERSION = 7  # of Archipelago's own files of this kind (0.6.4 to 0.7)


def check():
    with open(os.path.join(WORLD, "data.json"), encoding="utf-8") as file:
        data = json.load(file)
    with open(NUMBERS, encoding="utf-8") as file:
        known = {int(number, 0) for number in re.findall(r"\{(0x[0-9A-Fa-f]+|\d{9,})", file.read())}
    missing = [row["name"] for row in data["items"] + data["locations"] if row["id"] not in known]
    print("%d items, %d locations, %d of them unknown to the game" % (len(data["items"]), len(data["locations"]), len(missing)))
    return 1 if missing else 0


def pack(path):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as world:
        for base, folders, files in os.walk(WORLD):
            folders[:] = sorted(folder for folder in folders if folder != "__pycache__")
            for name in sorted(files):
                full = os.path.join(base, name)
                inside = "papercut/" + os.path.relpath(full, WORLD).replace(os.sep, "/")
                if inside == "papercut/archipelago.json":
                    with open(full, encoding="utf-8") as file:
                        about = json.load(file)
                    about["version"] = about["compatible_version"] = CONTAINER_VERSION
                    world.writestr(inside, json.dumps(about, indent=4) + "\n")
                else:
                    world.write(full, inside)
    print("packed " + path)
    return check()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(check() if sys.argv[1] == "--check" else pack(sys.argv[1]))
