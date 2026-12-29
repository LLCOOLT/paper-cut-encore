"""save_kills.py PROGRAM FOLDER [TIMES]: ends the program at any moment while it saves; the last save it told of, or the next one, must be there whole."""
import os, random, shutil, subprocess, sys, time

program, folder, times = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 200
shutil.rmtree(folder, ignore_errors=True); os.makedirs(folder)
seen, bad = {}, 0
subprocess.run([program, 'read', folder], capture_output=True)
last = 0
for i in range(times):
    p = subprocess.Popen([program, 'write', folder], stdout=subprocess.PIPE, text=True)
    first = p.stdout.readline()  # it has saved once
    time.sleep(random.uniform(0, 0.12)); p.kill()
    told = [int(n) for n in (first + p.stdout.read()).split() if n.isdigit()]; p.wait()
    last = told[-1] if told else last
    there = tuple(n for n in ('data', 'staging', 'commit', 'commit.tmp') if os.path.isdir(folder + '/' + n)); seen[there] = seen.get(there, 0) + 1
    now = int(subprocess.run([program, 'read', folder], capture_output=True, text=True).stdout or -2)
    if now not in (last, last + 1):
        bad += 1; print('round %d: told of save %d, there is %d, folders %s' % (i, last, now, there))
    last = now if now > 0 else last
print('%d times ended, %d saves lost; what was there at the end: %s' % (times, bad, seen))
sys.exit(bad > 0)
