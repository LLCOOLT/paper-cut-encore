"""Packages for the other systems, each from a finished build. It publishes nothing and signs with no key of its own.

usage: release_others.py linux PROGRAM SHADER_TOOL [--strip TOOL]     the .tar.gz and the .zip that updates take; both files are of one processor
       release_others.py macos APP [APP]                              the .zip; signs for itself ("ad hoc") when nobody has signed it.
                                                                      With the apps for both kinds of Mac: one for all (not in use: 0.1.0 is for Apple silicon only)
       release_others.py ios APP                                      the unsigned .ipa, and the source for AltStore and SideStore
       release_others.py android APK                                  takes the signed .apk over under its name
       release_others.py source                                       only that source, again, from the .ipa in OUT
       more: [--out dist] [--notes FILE]; linux and macos also [--delta-from OLD.zip]... for smaller updates (update_delta.py)

Every package is looked through as tools/release.py looks through the one for Windows: nothing of the game, no keys, no name of this
computer's user. OUT/SHA256SUMS.txt gets a line for each, which the program's own updates check."""
import argparse, datetime, hashlib, io, json, os, plistlib, re, shutil, struct, subprocess, sys, tarfile, zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release, update_delta
from release import read, stop

NAME, ID, REPOSITORY = 'paper-cut-encore', 'io.github.llcoolt.PaperCutEncore', 'LLCOOLT/paper-cut-encore'
SOURCE = 'altstore-source.json'
DATE = (2026, 1, 1, 0, 0, 0)  # the same input makes the same package
PROCESSORS = {62: 'x64', 183: 'arm64'}
# What the bundles hold besides the texts, by its ending.
PICTURES_AND_FONTS = {'.png', '.ttf', '.otf', '.icns', '.svg', '.rgba', '.ttc', '.inc', '.h', '.bin', '.woff2', '.pcsr'}


def version():
    found = re.search(r'PCE_VERSION "(\d+\.\d+\.\d+)"', read('game/include/encore/version.h'))
    return found[1] if found else stop('a version has the form 1.2.3')


def look_through(name, data):
    """The rules of release.py for a file of any kind; programs of these systems are allowed under the names given here."""
    for magic, what in release.MAGIC.items():
        if data.startswith(magic) and what != 'an ELF file': stop('%s is %s' % (name, what))
    if release.KEYS.search(data): stop(name + ' has a line that looks like a console key')
    home = os.path.expanduser('~').replace('\\', '/').lower()
    if len(home) > 6 and home != '/root' and home.encode('utf8') in data.lower(): stop("%s names this computer's user folder" % name)


def texts():
    """What lies beside the program on every computer."""
    files = {path: read(path, 'rb') for path in release.tracked('features') if path.endswith(release.FEATURE_FILES) and os.path.exists(release.ROOT + '/' + path)}
    for name, path in (('README.md', 'README.md'), ('LICENSE.txt', 'LICENSE'), ('HOW TO PLAY.txt', 'docs/HOW_TO_PLAY.txt')): files[name] = read(path, 'rb')
    files['THIRD_PARTY.txt'] = release.licences().encode('utf8')
    return files


def add_sum(out, name):
    """One line for each package; the ones made before stay."""
    path, lines = os.path.join(out, 'SHA256SUMS.txt'), {}
    if os.path.exists(path): lines = {line.split('  ', 1)[1]: line for line in read(path).split('\n') if '  ' in line}
    data = read(os.path.join(out, name), 'rb')
    lines[name] = hashlib.sha256(data).hexdigest() + '  ' + name
    with open(path, 'w', newline='\n') as f: f.write('\n'.join(lines[key] for key in sorted(lines)) + '\n')
    print('%s: %.1f MB\n%s' % (os.path.join(out, name), len(data) / 1e6, lines[name]))


def linux(o):
    program, tool = read(os.path.abspath(o.files[0]), 'rb'), read(os.path.abspath(o.files[1]), 'rb')
    kinds = {data[:4] == b'\x7fELF' and struct.unpack_from('<H', data, 18)[0] for data in (program, tool)}
    if len(kinds) != 1 or list(kinds)[0] not in PROCESSORS: stop('the program and the shader tool are not two Linux programs of one processor')
    if o.strip:
        stripped = os.path.join(o.out, 'stripped.tmp')
        subprocess.run([o.strip, '-o', stripped, o.files[0]], check=True)
        program = read(os.path.abspath(stripped), 'rb'); os.remove(stripped)
    files = texts()
    files.update({NAME: program, 'shader-tool': tool, ID + '.png': read('features/paper_cut/icon/encore-512.png', 'rb')})
    files['recomplauncher.json'] = read('recomplauncher.json', 'rb')
    for ending in ('.desktop', '.metainfo.xml'): files[ID + ending] = read('port/linux/' + ID + ending, 'rb')
    top, name = '%s-%s' % (NAME, version()), '%s-%s-linux-%s.tar.gz' % (NAME, version(), PROCESSORS[list(kinds)[0]])
    with tarfile.open(os.path.join(o.out, name), 'w:gz', compresslevel=9) as tar:
        for path in sorted(files):
            look_through(path, files[path])
            info = tarfile.TarInfo(top + '/' + path); info.size = len(files[path]); info.mode = 0o755 if path in (NAME, 'shader-tool') else 0o644
            info.mtime = datetime.datetime(*DATE, tzinfo=datetime.timezone.utc).timestamp()
            tar.addfile(info, io.BytesIO(files[path]))
    add_sum(o.out, name)
    # The program's own updates know zips only (extern/paper_cut/settings/features/update_install.cpp).
    name = name.replace('.tar.gz', '.zip')
    with zipfile.ZipFile(os.path.join(o.out, name), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path in sorted(files):
            info = zipfile.ZipInfo(top + '/' + path, DATE)
            info.compress_type, info.create_system = zipfile.ZIP_DEFLATED, 3
            info.external_attr = (0o100755 if path in (NAME, 'shader-tool') else 0o100644) << 16
            z.writestr(info, files[path])
    add_sum(o.out, name)
    for made in update_delta.make(os.path.join(o.out, name), o.delta_from): add_sum(o.out, made)


def zip_bundle(app, inside, path, beside=()):
    """A Mac's or phone's app with the rights of its programs, which a plain zip would lose."""
    part = path + '.part'  # (when a rule stops it halfway, there is nothing that looks like a package)
    with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for folder, folders, files in os.walk(app):
            folders.sort()
            for file in sorted(files):
                if file.startswith('._') or file == '.DS_Store': continue  # (the Finder's own notes)
                full = os.path.join(folder, file); name = inside + os.path.relpath(full, app).replace('\\', '/')
                if os.path.islink(full): info, data, mode = zipfile.ZipInfo(name, DATE), os.readlink(full).encode(), 0o120777
                else:
                    data = read(os.path.abspath(full), 'rb'); look_through(name, data)
                    is_program = data[:4] in (b'\xcf\xfa\xed\xfe', b'\xca\xfe\xba\xbe')
                    if not is_program and os.path.splitext(file)[1].lower() not in PICTURES_AND_FONTS | release.ALLOWED | {'.plist', '', '.pak', '.mobileprovision', '.xcprivacy'}: stop(name + ' has no place in a package')
                    info, mode = zipfile.ZipInfo(name, DATE), 0o100755 if is_program else 0o100644
                info.compress_type, info.external_attr, info.create_system = zipfile.ZIP_DEFLATED, mode << 16, 3
                z.writestr(info, data)
        for name in beside: z.writestr(zipfile.ZipInfo(name, DATE), read(name, 'rb'))
    os.replace(part, path)


def bundle(app, plist):
    info = plistlib.loads(read(os.path.join(os.path.abspath(app), plist), 'rb'))
    if info['CFBundleShortVersionString'] != version(): stop('the app was built as version ' + info['CFBundleShortVersionString'])
    return info


def join(app, other):
    """Puts the other kind of Mac's half into each program and library of `app`. Only on a Mac, which has the tool for it."""
    for folder in ('MacOS', 'Frameworks'):
        for name in sorted(os.listdir(app + '/Contents/' + folder)) if os.path.isdir(app + '/Contents/' + folder) else []:
            one, two = ('%s/Contents/%s/%s' % (a, folder, name) for a in (app, other))
            kinds = [subprocess.run(['lipo', '-archs', path], capture_output=True, text=True).stdout.split() for path in (one, two)]
            if set(kinds[0]) == {'arm64', 'x86_64'}: continue  # (MoltenVK comes with both)
            if sorted(kinds[0] + kinds[1]) != ['arm64', 'x86_64']: stop('%s is for %s and %s' % (name, *kinds))
            subprocess.run(['lipo', '-create', one, two, '-output', one + '.both'], check=True)
            os.chmod(one + '.both', 0o755); os.replace(one + '.both', one)


def macos(o):
    app = os.path.abspath(o.files[0]); bundle(app, 'Contents/Info.plist')
    if len(o.files) > 1: join(app, os.path.abspath(o.files[1]))
    programs = os.listdir(app + '/Contents/MacOS')
    if 'shader-tool' not in programs: stop('the app has no shader-tool, so it could not make the shaders at its first start')
    licence = release.licences()
    with open(app + '/Contents/Resources/THIRD_PARTY.txt', 'w', encoding='utf8') as f: f.write(licence)
    if sys.platform == 'darwin':
        # The linker leaves the names of all object files in it, with this computer's folders. The functions' names stay.
        for program in programs:
            if subprocess.run(['codesign', '-dvv', app], capture_output=True, text=True).stderr.find('Developer ID') < 0: subprocess.run(['strip', '-S', app + '/Contents/MacOS/' + program], check=True)
    if sys.platform == 'darwin' and subprocess.run(['codesign', '-dvv', app], capture_output=True, text=True).stderr.find('Developer ID') < 0:
        # A Mac with Apple silicon starts no program without a signature; this one names nobody.
        subprocess.run(['codesign', '--force', '--deep', '--sign', '-', app], check=True)
    head = read(app + '/Contents/MacOS/' + sorted(set(programs) - {'shader-tool'})[0], 'rb')[:8]
    kind = 'universal' if head[:4] == b'\xca\xfe\xba\xbe' else 'arm64' if head[4:8] == b'\x0c\x00\x00\x01' else 'x64'
    name = '%s-%s-macos-%s.zip' % (NAME, version(), kind)
    zip_bundle(app, 'Paper Cut Encore.app/', os.path.join(o.out, name), ['recomplauncher.json'])
    add_sum(o.out, name)
    if kind == 'universal': print('the programs look for ...-macos-arm64.zip and ...-macos-x64.zip (cmake/paper_cut.cmake): with this package alone nobody on a Mac is offered the update')
    for made in update_delta.make(os.path.join(o.out, name), o.delta_from): add_sum(o.out, made)


def ios(o):
    app = os.path.abspath(o.files[0]); info = bundle(app, 'Info.plist')
    if os.path.exists(app + '/embedded.mobileprovision'): stop('this app is signed for certain phones and names its owner: build it without a signature')
    if info['CFBundleSupportedPlatforms'] != ['iPhoneOS']: stop('this app is for the simulator')
    if not os.path.exists(app + '/Frameworks/ShaderTool.framework/ShaderTool'): stop('the app has no ShaderTool.framework, so it could not make the shaders')
    if not os.path.exists(app + '/Settings.bundle/Root.plist'): stop('the app has no Settings.bundle/Root.plist, so it would have no page in the Settings app')
    if sys.platform == 'darwin':
        # As for the Mac: the names of all object files go, with this computer's folders. The functions' names stay.
        for program in (info['CFBundleExecutable'], 'Frameworks/ShaderTool.framework/ShaderTool'): subprocess.run(['strip', '-S', app + '/' + program], check=True)
    name = '%s-%s-ios-unsigned.ipa' % (NAME, version())
    zip_bundle(app, 'Payload/%s.app/' % NAME, os.path.join(o.out, name))
    add_sum(o.out, name)
    source(o)


def android(o):
    apk = os.path.abspath(o.files[0])
    with zipfile.ZipFile(apk) as z:
        for name in z.namelist(): look_through(name, z.read(name))
        tools = [n.split('/')[1] for n in z.namelist() if n.endswith('/libshader-tool.so')]
        if len(tools) != 1: stop('the app has no shader tool, so it could not make the shaders, or it is for more than one processor')
        kind = {'arm64-v8a': 'arm64', 'x86_64': 'x86_64'}[tools[0]]
    # The newer kinds of signature lie before the zip's list of files, under this name.
    if b'APK Sig Block 42' not in read(apk, 'rb'): stop('the app is not signed: no phone would install it (docs/RELEASING.md)')
    name = '%s-%s-android-%s.apk' % (NAME, version(), kind)
    shutil.copyfile(apk, os.path.join(o.out, name))
    add_sum(o.out, name)


def source(o):
    """altstore-source.json: AltStore and SideStore read it to install the app and to hear of new versions."""
    name = '%s-%s-ios-unsigned.ipa' % (NAME, version()); path = os.path.join(o.out, name)
    if not os.path.exists(path): stop('there is no ' + path)
    with zipfile.ZipFile(path) as z: info = plistlib.loads(z.read('Payload/%s.app/Info.plist' % NAME))
    notes = o.notes or 'docs/release_notes/%s.md' % version()
    notes = read(notes) if os.path.exists(os.path.join(release.ROOT, notes)) else 'Paper Cut Encore %s.' % version()
    notes = '\n'.join(line for line in notes.split('\n') if line.startswith('- ')) or notes
    page, icon = 'https://github.com/' + REPOSITORY, 'https://raw.githubusercontent.com/%s/main/features/paper_cut/icon/encore-512.png' % REPOSITORY
    app = {'name': 'Paper Cut Encore', 'bundleIdentifier': info['CFBundleIdentifier'], 'developerName': 'Paper Cut',
           'subtitle': 'The Thousand-Year Door for the Switch, native',
           'localizedDescription': 'Paper Cut Encore plays the Nintendo Switch version of Paper Mario: The Thousand-Year Door from its decompilation, with no '
                                   'emulator. It includes no game data: add the files of your own copy in the Files app. A fan project, not affiliated with or '
                                   'endorsed by Nintendo.',
           'iconURL': icon, 'tintColor': '#CF7017', 'category': 'games', 'screenshots': [],
           'versions': [{'version': info['CFBundleShortVersionString'], 'buildVersion': info['CFBundleVersion'],
                         'date': datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'), 'localizedDescription': notes,
                         'downloadURL': '%s/releases/download/v%s/%s' % (page, version(), name), 'size': os.path.getsize(path),
                         'minOSVersion': info.get('MinimumOSVersion', '15.0')}],
           'appPermissions': {'entitlements': [], 'privacy': {k: v for k, v in info.items() if k.startswith('NS') and k.endswith('UsageDescription')}}}
    whole = {'name': 'Paper Cut Encore', 'identifier': 'io.github.paper-cut-encore.source', 'sourceURL': '%s/releases/latest/download/%s' % (page, SOURCE),
             'iconURL': icon, 'website': page, 'tintColor': '#CF7017', 'apps': [app], 'news': []}
    with open(os.path.join(o.out, SOURCE), 'w', encoding='utf8', newline='\n') as f: json.dump(whole, f, indent=2, ensure_ascii=False)
    print(os.path.join(o.out, SOURCE))


def main():
    kinds = {'linux': (linux, 2), 'macos': (macos, 1), 'ios': (ios, 1), 'android': (android, 1), 'source': (source, 0)}
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('kind', choices=kinds); parser.add_argument('files', nargs='*')
    parser.add_argument('--strip'); parser.add_argument('--delta-from', action='append', default=[]); parser.add_argument('--notes'); parser.add_argument('--out', default=release.ROOT + '/dist')
    o = parser.parse_args(); work, count = kinds[o.kind]
    if len(o.files) != count and (o.kind, len(o.files)) != ('macos', 2): parser.error('%s takes %d files' % (o.kind, count))
    o.out = os.path.abspath(o.out); os.makedirs(o.out, exist_ok=True)
    work(o)


if __name__ == '__main__': main()
