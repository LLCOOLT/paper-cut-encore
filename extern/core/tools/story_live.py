"""Sends steps to a game that waits for them (story.py --live) and prints what came of them.
usage: story_live.py FOLDER [STEP ...]     FOLDER: the run's (build-win/story/NAME); each STEP one quoted line
Without a step it waits until the game is ready and prints the end of its log. A step that fails drops the ones after it
and the game waits again, where it stands. Steps that passed are added to FOLDER/recorded.txt, the script so far;
those that only look (where) are not. The game ends with the step 'end', or after 15 minutes without a step."""
import os, re, sys, time
folder, steps = sys.argv[1].rstrip('/'), sys.argv[2:]
LOG, LIVE = folder + '/log.txt', folder + '/live.txt'
NOISE = re.compile(r'\[(watch|gfx|wait|snd)\]|^\[pilot\] LIVE \d')


def read(path):
    try: return open(path, 'rb').read().decode('utf8', 'replace')
    except OSError: return ''


sent = read(LIVE).count('\n')
while f'[pilot] LIVE {sent} lines done' not in read(LOG):
    if os.path.exists(folder + '/live.ended'): sys.exit('the game has ended:\n' + read(LOG)[-1500:])
    time.sleep(0.2)
began = len(read(LOG))
if not steps:
    print(read(LOG)[-1200:]); sys.exit()
steps = [line for step in steps for line in step.replace('\r', '').split('\n')]
with open(LIVE, 'a', encoding='utf8', newline='\n') as f: f.write('\n'.join(steps) + '\n')
sent += len(steps)
while f'[pilot] LIVE {sent} lines done' not in read(LOG)[began:] and not os.path.exists(folder + '/live.ended'): time.sleep(0.1)
log = read(LOG)[began:]
passed = [p for p in re.findall(r'^\[pilot\] passed: (.*)$', log, re.M) if not p.startswith('where')]
with open(folder + '/recorded.txt', 'a', encoding='utf8', newline='\n') as f: f.write(''.join(p.rstrip() + '\n' for p in passed))
print('\n'.join(l for l in log.split('\n') if l.strip() and not NOISE.search(l))[-6000:])
failed = '[pilot] FAIL' in log
print('%d of %d passed%s' % (len(re.findall(r'^\[pilot\] passed: ', log, re.M)), len([x for x in steps if x.split('#')[0].strip()]), '; the game has ended' if os.path.exists(folder + '/live.ended') else ''))
sys.exit(failed)
