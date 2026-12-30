"""Runs every check that needs no player, one after the other, and says at the end which ones failed.

usage: check_all.py            the quick ones: options and texts, licences, RecompLauncher's settings, nothing of the game in the source
       check_all.py --tests    also builds and runs the tests of the parts in tests/ (some minutes; Windows)
"""
import os, re, subprocess, sys
import release

ROOT = release.ROOT
TESTS = ('sdk_system', 'sdk_audio', 'sdk_files', 'font', 'g3d', 'linked_cartridge')
# These are not the game's, although they begin like something of a console's.
OWN = ('extern/', 'docs/images/', 'port/')


def source():
    """Nothing of the game, no console's keys and no folder of one person's computer in what git knows."""
    bad = []
    home = re.compile(rb'(?i)[a-z]:[\\/]users[\\/](?!name\b|you\b|public\b)\w+|/(?:home|users)/(?!name\b|you\b|me\b|shared\b|runner\b)\w+/')
    for path in release.tracked('.'):
        full = ROOT + '/' + path
        if not os.path.isfile(full) or path.startswith('extern/') and os.path.getsize(full) > 5e6: continue
        with open(full, 'rb') as f: data = f.read()
        if not path.startswith(OWN):
            bad += ['%s is %s' % (path, what) for magic, what in release.MAGIC.items() if data.startswith(magic)]
        if release.KEYS.search(data): bad.append(path + ' has a line that looks like a console key')
        found = home.search(data) if not path.endswith('.pdf') else None
        if found: bad.append('%s:%d names a folder of one computer: %s' % (path, data[:found.start()].count(b'\n') + 1, found.group(0).decode('latin1')))
    print('\n'.join(bad) or 'the source holds nothing of the game, no keys and no folder of one computer')
    return not bad


def run(*command):
    return subprocess.run(command, cwd=ROOT).returncode == 0


def main():
    checks = [('options, texts and scripts', lambda: run(sys.executable, 'tools/check_features.py')),
              ('licences', lambda: run(sys.executable, 'tools/licences.py', '--check')),
              ('RecompLauncher', lambda: run(sys.executable, 'tools/release.py', '--check')),
              ('achievements', lambda: run(sys.executable, 'tools/recomp_achievements.py', '--check')),
              ('the source', source)]
    if '--tests' in sys.argv:
        for name in TESTS:
            script = next(s for s in ('build.sh', 'run.sh') if os.path.exists('%s/tests/%s/%s' % (ROOT, name, s)))
            checks.append(('tests/' + name, lambda path='tests/%s/%s' % (name, script): run('sh', path)))
    failed = []
    for name, check in checks:
        print('== ' + name, flush=True)
        if not check(): failed.append(name)
    print('failed: ' + ', '.join(failed) if failed else 'all good (%d checks)' % len(checks))
    sys.exit(len(failed) != 0)


if __name__ == '__main__': main()
