"""Starts the program as RecompLauncher does, up to where the game would begin.
usage: run.py [--rom FOLDER] [--exe EXE] [--shader-tool EXE]     Without --rom only the refusals are tested, in seconds. With it the
shaders are translated too: some minutes, 1 GB of disk and up to 1 GB of memory. Output: build-win/launcher/"""
import argparse, os, re, shutil, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
ap = argparse.ArgumentParser(); ap.add_argument('--rom'); ap.add_argument('--exe', default=R + '/build-win/paper-cut-encore.exe')
ap.add_argument('--shader-tool', default=R + '/local/shaders/aot/ShaderTool.exe'); o = ap.parse_args()
OUT = R + '/build-win/launcher'; shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)

def start(*arguments, data='data', **more):
    """The exit code and what the launcher reads."""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PCE_', 'RECOMPLAUNCHER', 'RL_'))}
    env.update(RECOMPLAUNCHER='1', RECOMPLAUNCHER_DATA=OUT + '/' + data, PCE_SHADER_TOOL=o.shader_tool, **more)
    p = subprocess.run([o.exe, *arguments], env=env, cwd=OUT, capture_output=True, timeout=1800)
    return p.returncode, p.stdout.decode('utf8').replace('\r', '')

def fake(name, size, folders=('sound', 'ui', 'character', 'map', 'shaders', 'effect')):
    """A folder that looks like the game's from outside: names and one file size, no content."""
    for f in folders: os.makedirs(OUT + '/' + name + '/' + f)
    os.makedirs(OUT + '/' + name + '/msg/US_English_Final')
    with open(OUT + '/' + name + '/msg/US_English_Final/muj.msbt', 'wb') as f: f.truncate(size)
    return OUT + '/' + name

bad = 0
def need(holds, what):
    global bad
    bad += not holds; print('PASS' if holds else 'FAIL', what, flush=True)

def refused(what, folder, reason):
    code, text = start('--prepare', *([] if folder is None else ['--game=' + folder]))
    need(code == 1 and re.search(r'^wrong-input game .*' + reason, text, re.M) is not None, '%s: %s %r' % (what, code, text[-200:]))

os.makedirs(OUT + '/empty')
refused('no folder', None, 'No folder')
refused('an empty folder', OUT + '/empty', "isn't in that folder")
refused('a folder that has gone', OUT + '/gone', "isn't there any more")
fake('old/romfs', 128480)
code, text = start('--prepare', '--game=' + OUT + '/old')
need(code == 4 and 'wrong-input' not in text, 'version 1.0.0 accepted: %s %r' % (code, text))
refused('another version', fake('other', 128000), "isn't supported")
refused('the update alone', fake('update', 128496, ()), 'only the update')
refused('half a copy', fake('half', 128496, ('sound', 'ui', 'character', 'map')), 'missing')
# The game and its update in two folders, and a RomFS image: found, then the same failure, as they have no shaders.
sys.path.insert(0, R + '/tests/sdk_files')
import make_romfs
code, text = start('--prepare', '--game=' + OUT + '/old', '--update=' + OUT + '/update')
need(code == 4 and 'wrong-input' not in text, 'the update in a folder of its own: %s %r' % (code, text))
code, text = start('--prepare', '--game=' + OUT + '/old', '--update=' + OUT + '/empty')
need(code == 1 and 'wrong-input game The update' in text, 'no update in its folder: %s %r' % (code, text))
code, text = start('--prepare', '--game=' + OUT + '/old', '--update=')
need(code == 4 and 'wrong-input' not in text, 'no folder for the update: %s %r' % (code, text))
os.makedirs(OUT + '/image'); make_romfs.make(OUT + '/old/romfs', OUT + '/image/romfs.bin')
code, text = start('--prepare', '--game=' + OUT + '/image/romfs.bin')
need(code == 4 and 'wrong-input' not in text, 'a RomFS image: %s %r' % (code, text))
with open(OUT + '/image/romfs.bin', 'r+b') as f: f.truncate(os.path.getsize(OUT + '/image/romfs.bin') - 1)
refused('an image that is cut off', OUT + '/image/romfs.bin', 'damaged')
import make_nup
make_nup.make(OUT + '/both.nup', [('base', 0, OUT + '/old/romfs'), ('update', 65536, OUT + '/update')])
make_nup.make(OUT + '/update.nup', [('update', 65536, OUT + '/update')])
for what, arguments in (('a .nup file with its update', ['--game=' + OUT + '/both.nup']), ('an update in a .nup file', ['--game=' + OUT + '/old', '--update=' + OUT + '/update.nup'])):
    code, text = start('--prepare', *arguments)
    need(code == 4 and 'wrong-input' not in text, '%s: %s %r' % (what, code, text))
refused('a .nup file with the update alone', OUT + '/update.nup', 'only the update')
with open(OUT + '/both.nup', 'r+b') as f: f.truncate(os.path.getsize(OUT + '/both.nup') - 1)
refused('a .nup file that is cut off', OUT + '/both.nup', 'damaged')
# Letters that no old code page has together, a folder above the right one, and no shaders in it: found, then a failure of its own.
fake('Spiel é 紙/romfs', 128496)
code, text = start('--prepare', '--game=' + OUT + '/Spiel é 紙', data='Daten é 紙')
need(code == 4 and 'wrong-input' not in text and os.path.isdir(OUT + '/Daten é 紙/logs'), 'a found folder without shaders: %s %r' % (code, text))
code, text = start('--version')
need(code == 0 and re.fullmatch(r'\d+\.\d+\.\d+\n', text) is not None, 'the version: %r' % text)
if o.rom:
    code, text = start('--prepare', '--game=' + o.rom)
    steps = [float(x) for x in re.findall(r'^progress ([\d.]+) \S', text, re.M)]
    need(code == 0 and steps == sorted(steps) and steps[0] == 0 and steps[-1] == 1 and len(steps) > 20, 'preparing: %s, %d steps' % (code, len(steps)))
    need(sorted(os.listdir(OUT + '/data/shaders')) == ['index.tsv', 'modules.bin', 'prepared.txt', 'units.tsv'], 'the shader folder')
    code, text = start('--prepare', '--game=' + o.rom)
    need(code == 0 and text.endswith('Already built\n'), 'preparing again: %s %r' % (code, text))
sys.exit(bad > 0)
