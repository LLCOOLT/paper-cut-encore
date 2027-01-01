"""Makes the package for players from a finished build. It publishes nothing: docs/RELEASING.md has the steps around it.

usage: release.py VERSION [--build build-win] [--shader-tool local/shaders/aot/ShaderTool.exe] [--game FOLDER] [--out dist] [--trial] [--delta-from OLD.zip]...
       release.py --check          only recomplauncher.json, against the program's own options and exit codes

VERSION has to be the one in game/include/encore/version.h. Output: OUT/paper-cut-encore-VERSION-windows-x64.zip and
OUT/SHA256SUMS.txt. With a build and a shader tool for ARM64 it is ...-windows-arm64.zip, whose line is added to that file. The script stops when something would go into the package that must not: anything of the game's, keys,
translated shaders, or the name of this computer's user. With --game, the folder of your own copy, the programs are also
searched for pieces of the game's files."""
import argparse, struct, hashlib, importlib, json, os, re, subprocess, sys, tempfile, zipfile

import update_delta

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
PROGRAM, SHADER_TOOL = 'Paper Cut Encore.exe', 'shader-tool.exe'
PROGRAMS = [PROGRAM, 'Paper Cut Encore.app', 'paper-cut-encore']  # Windows, Mac, Linux: as the packages have them (release_others.py)
# Of features/, only what the program reads: descriptions, scripts and texts. The C++ in it is in the program.
FEATURE_FILES = ('.txt', '.as')
ALLOWED = {'.exe', '.txt', '.md', '.json', '.as'}
# How files begin that come from the game, from its translation, or from a console's tools.
MAGIC = {b'BNSH': 'a shader container', b'FSHA': 'a shader archive', b'FRES': 'a model archive', b'BNTX': 'a texture', b'VFXB': 'an effect',
         b'SARC': 'an archive', b'FSAR': 'a sound archive', b'FWAV': 'a sound', b'FSTM': 'a sound', b'MsgStdBn': 'a text file', b'FFNT': 'a font',
         b'NSO0': 'a console program', b'NRO0': 'a console program', b'PFS0': 'a console package', b'\x7fELF': 'an ELF file',
         b'\x28\xb5\x2f\xfd': 'a compressed file', b'\x03\x02\x23\x07': 'a translated shader', b'MDMP': 'a crash dump'}
KEYS = re.compile(rb'(?im)^\s*\w*(?:_key|_kek|_keys|key_area|keyblob|titlekek|master_kek)\w*\s*=\s*[0-9a-f]{32,}')


def stop(text): sys.exit('release: ' + text)


def read(path, mode='r'):
    with open(path if os.path.isabs(path) else ROOT + '/' + path, mode, **({} if 'b' in mode else {'encoding': 'utf8'})) as f: return f.read()


def tracked(folder):
    """What git knows in a folder, so that nothing lying about gets in."""
    out = subprocess.run(['git', '-C', ROOT, 'ls-files', '-z', '--', folder], capture_output=True, check=True).stdout.decode('utf8')
    return sorted(f for f in out.split('\0') if f)


def licences():
    """What tools/licences.py made, if it is up to date and has a text for every part of the build."""
    text = importlib.import_module('licences')
    bad = text.check(text.make())
    if bad: stop('licences: ' + '; '.join(bad))
    return read(text.OUT)


def options():
    """Every option there is, "FOLDER.NAME": the values it can have (None: a number) and its default."""
    found = {}
    for path in tracked('features'):
        if not path.endswith('/options.txt') or not os.path.exists(ROOT + '/' + path): continue  # (deleted, not committed yet)
        for line in read(path).split('\n'):
            m = re.match(r'(\w+)\s*=\s*([^,]+),\s*([^,]+),\s*\w+\s*$', line)
            if m:
                words = m[2].split()
                values = {'switch': ['off', 'on'], 'choice': words[1:], 'number': None}[words[0]]
                found['%s.%s' % (path.split('/')[1], m[1])] = (values, m[3].strip())
    return found


def shared_keys():
    """The settings that Paper Cut's code or a feature declares by a name without a dot."""
    text = ''.join(read(path) for folder in ('extern/paper_cut/settings', 'extern/paper_cut/src', 'features') for path in tracked(folder)
                   if path.endswith(('.cpp', '.c', '.h')) and os.path.exists(ROOT + '/' + path))
    return set(re.findall(r'"([a-z][a-z0-9_]*)"', text))


def check_profile():
    """recomplauncher.json shows only options that the program has, with their real values, and explains every exit code."""
    profile, have, bad, shared = json.loads(read('recomplauncher.json')), options(), [], shared_keys()
    for setting in profile['settings']:
        for values in [c['set'] for c in setting.get('choices', [])] + [setting['defaults']]:
            for key, value in values.items():
                if '.' not in key and key in shared: continue
                if key not in have: bad.append('there is no option ' + key)
                elif have[key][0] is not None and value not in have[key][0]: bad.append('%s can\'t be %s' % (key, value))
        for key, value in setting['defaults'].items():
            if key in have and have[key][1] != value: bad.append('the default of %s is %s' % (key, have[key][1]))
        if setting['group'] not in [g['id'] for g in profile['groups']]: bad.append('there is no group ' + setting['group'])
    codes = set(re.findall(r'EXIT_CODE_\w+ = (\d+)', read('host/src/launch.h')))
    if codes != set(profile['exit_codes']): bad.append('exit codes: the program has %s, the file %s' % (sorted(codes), sorted(profile['exit_codes'])))
    if profile['start']['program'] != PROGRAMS or profile['prepare']['program'] != PROGRAMS: bad.append('the programs are called ' + ', '.join(PROGRAMS))
    if bad: stop('recomplauncher.json: ' + '; '.join(bad))
    print('recomplauncher.json: %d settings and %d exit codes, as in the program' % (len(profile['settings']), len(codes)))


def processor(name, data):
    kind = struct.unpack_from('<H', data, struct.unpack_from('<I', data, 0x3c)[0] + 4)[0]
    return {0x8664: 'x64', 0xaa64: 'arm64'}.get(kind) or stop('%s is for a processor that no package is for' % name)


def windowed(data):
    """The program as one with windows only: as a console program it would open an empty black window beside the game."""
    head = struct.unpack_from('<I', data, 0x3c)[0]
    if data[head:head + 4] != b'PE\0\0' or struct.unpack_from('<H', data, head + 24)[0] != 0x20b: stop('the program is not one for 64-bit Windows')
    place = head + 24 + 68  # (IMAGE_OPTIONAL_HEADER64.Subsystem: 2 windows, 3 console)
    return data[:place] + struct.pack('<H', 2) + data[place + 2:]


def check_file(name, data):
    ending = os.path.splitext(name)[1].lower()
    if ending not in ALLOWED: stop('%s: files ending in "%s" do not belong into a package' % (name, ending))
    for magic, what in MAGIC.items():
        if data.startswith(magic): stop('%s is %s' % (name, what))
    if ending == '.exe':
        if not data.startswith(b'MZ'): stop(name + ' is not a Windows program')
    else:
        try: data.decode('utf8')
        except UnicodeDecodeError: stop(name + ' is not a text')
    if KEYS.search(data): stop(name + ' has a line that looks like a console key')
    home = os.path.expanduser('~').replace('\\', '/')
    low = data.lower()
    for form in (home.lower(), home.lower().replace('/', '\\')):
        if form.encode('utf8') in low or form.encode('utf-16-le') in low: stop('%s names this computer\'s user folder' % name)


def game_pieces(game):
    """A few pieces of 32 varied bytes out of every file of the game."""
    pieces, count = {}, 0
    for folder, _, files in os.walk(game):
        for file in files:
            path = os.path.join(folder, file); size = os.path.getsize(path); count += 1
            with open(path, 'rb') as f:
                for part in (8, 2):
                    f.seek(size // part)
                    piece = f.read(32)
                    counts = len({(y - x) % 256 for x, y in zip(piece, piece[1:])}) == 1  # (0, 1, 2 ..: many programs have such a table)
                    if len(set(piece)) > 20 and not counts: pieces[piece] = os.path.relpath(path, game)
    if count < 100: stop('%s does not look like the game\'s folder' % game)
    return pieces


def check_pieces(name, data, pieces):
    starts = {}
    for piece in pieces: starts.setdefault(piece[:8], []).append(piece)
    for at in range(len(data) - 32):
        for piece in starts.get(data[at:at + 8], ()):
            if data.startswith(piece, at): stop('%s holds a piece of the game\'s file %s' % (name, pieces[piece]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('version', nargs='?'); parser.add_argument('--check', action='store_true')
    parser.add_argument('--build', default='build-win'); parser.add_argument('--shader-tool', default='local/shaders/aot/ShaderTool.exe')
    parser.add_argument('--trial', action='store_true', help='also with changes that are not committed, to try the package')
    parser.add_argument('--delta-from', action='append', default=[], help='the package of an earlier release: players of it download only what changed')
    parser.add_argument('--game'); parser.add_argument('--out', default='dist')
    parser.add_argument('--mingw', default=os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw'))
    o = parser.parse_args()
    check_profile()
    if o.check: return
    version = re.search(r'PCE_VERSION "(.*)"', read('game/include/encore/version.h'))[1]
    if o.version != version: stop('the version in game/include/encore/version.h is %s' % version)
    if not re.fullmatch(r'\d+\.\d+\.\d+', version): stop('a version has the form 1.2.3')
    state = subprocess.run(['git', '-C', ROOT, 'status', '--porcelain', '-uno', '--ignore-submodules=all'], capture_output=True, text=True)
    if state.returncode: stop('git can\'t tell whether there are changes: ' + state.stderr.strip())
    if state.stdout.strip():
        if not o.trial: stop('there are changes that are not committed')
        print('a trial: there are changes that are not committed, so nobody else may get this package')

    build = os.path.join(ROOT, o.build)
    missing = build + '/missing.txt'
    if os.path.exists(missing) and read(missing).split(): stop('the build has functions that nobody has written yet: ' + ', '.join(read(missing).split()[:5]))
    files = {}
    with tempfile.TemporaryDirectory() as folder:
        # Without the names and line numbers for the debugger. Keep the build: a crash dump of a player's needs it.
        stripped = folder + '/program.exe'
        subprocess.run([o.mingw + '/bin/llvm-strip.exe', '-o', stripped, build + '/paper-cut-encore.exe'], check=True)
        files[PROGRAM] = windowed(read(stripped, 'rb'))
    if version.encode() not in files[PROGRAM]: stop('the program was built before the version was changed')
    files[SHADER_TOOL] = read(o.shader_tool, 'rb')
    kind = processor(PROGRAM, files[PROGRAM])
    if processor(SHADER_TOOL, files[SHADER_TOOL]) != kind: stop('the program and the shader tool are for two kinds of processor')
    for path in tracked('features'):
        if path.endswith(FEATURE_FILES) and os.path.exists(ROOT + '/' + path): files[path] = read(path, 'rb')
    for name, path in (('README.md', 'README.md'), ('LICENSE.txt', 'LICENSE'), ('HOW TO PLAY.txt', 'docs/HOW_TO_PLAY.txt'), ('recomplauncher.json', 'recomplauncher.json')):
        files[name] = read(path, 'rb')
    files['THIRD_PARTY.txt'] = licences().encode('utf8')
    for name, data in files.items(): check_file(name, data)
    if o.game:
        pieces = game_pieces(o.game)
        for name, data in files.items(): check_pieces(name, data, pieces)
        print('no piece of the game: %d files compared with %d pieces' % (len(files), len(pieces)))
    else: print('not compared with the game\'s files; do that before publishing: --game FOLDER')

    out = os.path.join(ROOT, o.out); os.makedirs(out, exist_ok=True)
    package = 'paper-cut-encore-%s-windows-%s.zip' % (version, kind)
    with zipfile.ZipFile(out + '/' + package, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in sorted(files):  # the same date in every file: the same input makes the same package
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)); info.compress_type = zipfile.ZIP_DEFLATED; info.external_attr = 0o644 << 16
            z.writestr(info, files[name])
    digest = hashlib.sha256(read(out + '/' + package, 'rb')).hexdigest()
    with open(out + '/SHA256SUMS.txt', 'w' if kind == 'x64' else 'a', newline='\n') as f:
        for name in [package] + update_delta.make(out + '/' + package, o.delta_from):
            f.write('%s  %s\n' % (hashlib.sha256(read(out + '/' + name, 'rb')).hexdigest(), name))
    print('%s: %d files, %.1f MB\nSHA-256 %s' % (out + '/' + package, len(files), os.path.getsize(out + '/' + package) / 1e6, digest))


if __name__ == '__main__': main()
