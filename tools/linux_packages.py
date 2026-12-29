"""The AppImage and the Flatpak, on Linux, from the zip that release_others.py made.

usage: linux_packages.py paper-cut-encore-VERSION-linux-x64.zip     writes both beside the zip, with their lines in SHA256SUMS.txt

- Paper_Cut_Encore-VERSION-x86_64.AppImage: one file to start, with a .zsync that AppImageUpdate finds the next release by. It needs
  appimagetool (APPIMAGETOOL names it): https://github.com/AppImage/appimagetool
- paper-cut-encore-VERSION-linux-x64.flatpak: needs flatpak, and no runtime of it: who installs the bundle gets that from Flathub.
A tool that isn't there leaves out its package and says so.

A program only starts where the C library is as new as the one it was built with. Build releases on the oldest system that they are
for; this stops when the program asks for more than MAX_GLIBC (PCE_ANY_GLIBC=1: only to try)."""
import os, re, shutil, struct, subprocess, sys, tempfile, zipfile

import release
from release import stop
from release_others import ID, NAME, REPOSITORY, add_sum

APPIMAGE = 'Paper_Cut_Encore'
PROCESSORS = {'x64': 'x86_64', 'arm64': 'aarch64'}
MAX_GLIBC = (2, 35)  # Ubuntu 22.04's
RUNTIME = '25.08'
# Everything of the player's: the game's folder can lie anywhere, on a memory card too; controllers and the graphics card; the network
# for updates, mods and rooms.
FLATPAK = '''[Application]
name={id}
runtime=org.freedesktop.Platform/{arch}/{runtime}
sdk=org.freedesktop.Sdk/{arch}/{runtime}
command={name}

[Context]
shared=network;ipc;
sockets=x11;wayland;pulseaudio;
devices=all;
filesystems=host;
'''


def unpack(package, to):
    with zipfile.ZipFile(package) as z:
        for info in z.infolist():
            path = os.path.join(to, info.filename.split('/', 1)[1]); os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f: f.write(z.read(info))
            os.chmod(path, info.external_attr >> 16 & 0o777)


def glibc(path):
    """The newest version of the C library that a program asks for (.gnu.version_r)."""
    with open(path, 'rb') as f: elf = f.read()
    at, (size, count), newest = struct.unpack_from('<Q', elf, 0x28)[0], struct.unpack_from('<HH', elf, 0x3a), (0,)
    sections = [struct.unpack_from('<IIQQQQIIQQ', elf, at + i * size) for i in range(count)]
    for section in sections:
        if section[1] != 0x6ffffffe: continue
        names, need = sections[section[6]][4], section[4]
        for _ in range(section[7]):
            _, entries, _, first, following = struct.unpack_from('<HHIII', elf, need)
            entry = need + first
            for _ in range(entries):
                name, step = struct.unpack_from('<II', elf, entry + 8)
                text = elf[names + name:elf.index(b'\0', names + name)].decode()
                if re.fullmatch(r'GLIBC_[0-9.]+', text): newest = max(newest, tuple(map(int, text[6:].split('.'))))
                entry += step
            need += following
    return newest


def share(prefix):
    """The menu's entry, the picture and the description, where a system looks for them."""
    for folder, source, name in (('applications', 'port/linux/%s.desktop' % ID, ID + '.desktop'), ('metainfo', 'port/linux/%s.metainfo.xml' % ID, ID + '.metainfo.xml'),
                                 ('icons/hicolor/256x256/apps', 'features/paper_cut/icon/encore-256.png', ID + '.png')):
        os.makedirs('%s/share/%s' % (prefix, folder), exist_ok=True)
        data = release.read(source, 'rb')
        with open('%s/share/%s/%s' % (prefix, folder, name), 'wb') as f: f.write(data if name.endswith('.png') else data.replace(b'\r\n', b'\n'))


def appimage(package, out, version, arch, work):
    tool = os.environ.get('APPIMAGETOOL') or shutil.which('appimagetool')
    if not tool: return print('no appimagetool: no AppImage')
    app = work + '/AppDir'; unpack(package, app + '/usr/bin'); share(app + '/usr')
    shutil.copy('%s/usr/share/applications/%s.desktop' % (app, ID), app)
    shutil.copy('%s/usr/share/icons/hicolor/256x256/apps/%s.png' % (app, ID), app)
    shutil.copy(app + '/usr/bin/recomplauncher.json', app)  # (RecompLauncher looks for it there)
    with open(app + '/AppRun', 'w', newline='\n') as f: f.write('#!/bin/sh\nexec "$(dirname "$(readlink -f "$0")")/usr/bin/%s" "$@"\n' % NAME)
    os.chmod(app + '/AppRun', 0o755)
    name = '%s-%s-%s.AppImage' % (APPIMAGE, version, arch)
    update = 'gh-releases-zsync|%s|latest|%s-*-%s.AppImage.zsync' % (REPOSITORY.replace('/', '|'), APPIMAGE, arch)
    if subprocess.run([tool, '--no-appstream', '-u', update, app, out + '/' + name], cwd=out, env=dict(os.environ, ARCH=arch, APPIMAGE_EXTRACT_AND_RUN='1')).returncode: stop('appimagetool failed')
    add_sum(out, name)
    if os.path.exists('%s/%s.zsync' % (out, name)): add_sum(out, name + '.zsync')
    else: print('there is no .zsync (appimagetool needs zsyncmake for it): AppImageUpdate won\'t find this release')


def flatpak(package, out, arch, work):
    tool = shutil.which('flatpak')
    if not tool: return print('no flatpak: no Flatpak')
    build, repository = work + '/flatpak', work + '/repository'
    unpack(package, build + '/files/bin'); share(build + '/files'); share(build + '/export')
    with open(build + '/metadata', 'w', newline='\n') as f: f.write(FLATPAK.format(id=ID, name=NAME, arch=arch, runtime=RUNTIME))
    name = os.path.basename(package).replace('.zip', '.flatpak')
    for command in (['build-export', '--disable-sandbox', '--arch=' + arch, repository, build, 'stable'],
                    ['build-bundle', '--arch=' + arch, '--runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo', repository, out + '/' + name, ID, 'stable']):
        if subprocess.run([tool] + command).returncode: stop('flatpak %s failed' % command[0])
    add_sum(out, name)


def main():
    found = re.search(NAME + r'-(\d+\.\d+\.\d+)-linux-(x64|arm64)\.zip$', sys.argv[1]) if len(sys.argv) == 2 else None
    if not found: sys.exit(__doc__)
    package = os.path.abspath(sys.argv[1]); out, arch = os.path.dirname(package), PROCESSORS[found[2]]
    with tempfile.TemporaryDirectory() as work:
        unpack(package, work + '/check')
        for program in (NAME, 'shader-tool'):
            needed = glibc(work + '/check/' + program)
            text = '%s needs glibc %s' % (program, '.'.join(map(str, needed)))
            if needed > MAX_GLIBC and not os.environ.get('PCE_ANY_GLIBC'): stop(text + ', newer than Ubuntu 22.04\'s: build on that one')
            print(text)
        if arch == os.uname().machine: print(subprocess.run([work + '/check/' + NAME, '--version'], capture_output=True, text=True, check=True).stdout.strip())
        appimage(package, out, found[1], arch, work); flatpak(package, out, arch, work)


if __name__ == '__main__': main()
