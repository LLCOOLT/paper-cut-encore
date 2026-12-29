#!/usr/bin/env python3
"""Brings extern/paper_cut to the core folder of Paper Cut at one commit: the code both games share, which is only
changed there, and the pictures, letters and languages it needs.

    python tools/update_paper_cut.py <Paper Cut's repository> [commit]     the newest commit when none is given
    python tools/update_paper_cut.py <Paper Cut's repository> --check      whether it is still what COMMIT names
"""
import io
import os
import subprocess
import sys
import tarfile

TARGET = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "extern", "paper_cut")

# Folders of Paper Cut and where they go here
FOLDERS = {"core": "", "port/assets/controllers": "assets/controllers/", "port/assets/fonts": "assets/fonts/", "port/assets/lang": "assets/lang/"}
FILES = ("icon/papercut-512.png", "icon/papercut-64.rgba", *("luigi/pm64_%s_poses.json" % name for name in (
    "bombette", "bow", "goombario", "kooper", "lakilester", "parakarry", "sushie", "watt")),
    *("luigi/%s_anims.bin" % name for name in ("luigi", "peach", "peach_r", "bowser", "bowser_r", "friend")))  # of port/assets
OWN = ("android/", "cmake/", "tools/", "leave_out.txt")  # Encore's own files beside them, which stay


def plain(name, content):
    """Texts with plain line ends, everything else as it is."""
    return content if name.endswith((".png", ".rgba", ".ttf", ".otf", ".bin")) else content.replace(b"\r\n", b"\n")


def git(repository, *arguments):
    return subprocess.run(["git", "-C", repository, *arguments], check=True, capture_output=True).stdout


def main():
    arguments = [a for a in sys.argv[1:] if a != "--check"]
    checks = "--check" in sys.argv
    mark = os.path.join(TARGET, "COMMIT")
    if checks:
        with open(mark, encoding="utf-8") as file:
            wanted = file.read().strip()
    else:
        wanted = arguments[1] if len(arguments) > 1 else "HEAD"
    commit = git(arguments[0], "rev-parse", wanted + "^{commit}").decode().strip()
    files = {}
    for folder, place in FOLDERS.items():
        archive = tarfile.open(fileobj=io.BytesIO(git(arguments[0], "archive", "--format=tar", commit + ":" + folder)))
        files.update({place + m.name: plain(m.name, archive.extractfile(m).read()) for m in archive if m.isfile()})
    for name in FILES:
        files["assets/" + name] = plain(name, git(arguments[0], "show", commit + ":port/assets/" + name))
    files["COMMIT"] = (commit + "\n").encode()

    here = {}
    for folder, _, names in os.walk(TARGET):
        for name in names:
            path = os.path.join(folder, name)
            place = os.path.relpath(path, TARGET).replace(os.sep, "/")
            if not place.startswith(OWN):
                with open(path, "rb") as file:
                    here[place] = plain(name, file.read())
    changed = sorted(name for name in files.keys() | here.keys() if files.get(name) != here.get(name))
    for name in changed:
        print("changed:" if name in files and name in here else "new:" if name in files else "gone:", name)
        if checks:
            continue
        path = os.path.join(TARGET, name)
        if name in files:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as file:
                file.write(files[name])
        else:
            os.remove(path)
    print(f"{commit[:9]}: {len(files) - 1} files, {len(changed)} changed")
    return 1 if checks and changed else 0


if __name__ == "__main__":
    sys.exit(main())
