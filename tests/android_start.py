#!/usr/bin/env python3
"""Starts the Android app on a phone or in an emulator and says whether the game comes up.

  android_start.py APK GAME_FOLDER [--serial emulator-5584] [--adb PATH] [--out FOLDER] [--minutes 15]

APK          a debug build (its files can be read with run-as)
GAME_FOLDER  the folder of the game on the device, with romfs in it, for example /sdcard/Game

It installs the app over the one that is there (its saves stay), lets it read the folder, and starts the game without the
launcher. It ends with 0 when the first picture was drawn, the app still runs a minute later, and it opens again after the
home button. Pictures of each step and the app's log go to the folder of --out. Nothing on the device is deleted.
"""
import argparse
import os
import subprocess
import sys
import time

APP = "io.github.papercutencore"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("apk")
    parser.add_argument("game")
    parser.add_argument("--serial", default="")
    parser.add_argument("--adb", default="adb")
    parser.add_argument("--out", default="android_start")
    parser.add_argument("--minutes", type=float, default=15)
    args = parser.parse_args()
    adb = [args.adb] + (["-s", args.serial] if args.serial else [])
    os.makedirs(args.out, exist_ok=True)

    def run(*command, **more):
        return subprocess.run(adb + list(command), capture_output=True, timeout=600, **more)

    def shell(command, **more):
        return run("shell", command, **more).stdout.decode("utf-8", "replace")

    def picture(name):
        with open(os.path.join(args.out, name + ".png"), "wb") as file:
            file.write(run("exec-out", "screencap", "-p").stdout)

    def log():
        return shell(f"run-as {APP} cat files/logs/log.txt")

    def fail(why):
        picture("failed")
        with open(os.path.join(args.out, "log.txt"), "w", encoding="utf-8") as file:
            file.write(log() + "\n--- system ---\n" + shell("logcat -d -t 400"))
        print("FAILED: " + why)
        sys.exit(1)

    installed = run("install", "-r", args.apk)
    if b"Success" not in installed.stdout:
        print(installed.stdout.decode() + installed.stderr.decode())
        sys.exit("FAILED: not installed")
    shell(f"appops set {APP} MANAGE_EXTERNAL_STORAGE allow")
    shell(f"am force-stop {APP}")
    # What main() is told, as after a restart from the settings (SystemBridge.getArguments).
    run("shell", f"run-as {APP} sh -c 'mkdir -p files; cat > files/next_start.txt'", input=f"--game\n{args.game}".encode())
    shell("logcat -c")
    shell(f"monkey -p {APP} -c android.intent.category.LAUNCHER 1")

    began = time.time()
    seen = 0
    while "first frame" not in log():
        if time.time() - began > args.minutes * 60:
            fail(f"no picture of the game after {args.minutes:g} minutes")
        if time.time() - began > 30 and not shell(f"pidof {APP}").strip():
            fail("the app has ended before its first picture")
        if time.time() - began > 60 * (seen + 1):
            seen += 1
            picture(f"start_{seen}")
        time.sleep(3)
    print(f"first picture after {time.time() - began:.0f} s")
    time.sleep(60)
    before = shell(f"pidof {APP}").strip()
    if not before:
        fail("the app has ended within a minute")
    picture("game")
    shell("input keyevent KEYCODE_HOME")
    time.sleep(10)
    shell(f"monkey -p {APP} -c android.intent.category.LAUNCHER 1")
    time.sleep(15)
    picture("back")
    if shell(f"pidof {APP}").strip() != before:
        fail("the app has not come back after the home button")
    text = log()
    with open(os.path.join(args.out, "log.txt"), "w", encoding="utf-8") as file:
        file.write(text)
    if "Crash:" in text:
        fail("the log has a crash")
    print("passed; look at the pictures in " + args.out)


if __name__ == "__main__":
    main()
