"""Smaller downloads for an update: only the files that another release doesn't have. Of a package paper-cut-encore-VERSION-SYSTEM.zip:

- the manifest, ...-SYSTEM.manifest.json: every file with its SHA-256, size and rights, or where a link leads, and the deltas there are;
- a delta from an older package, ...-SYSTEM-from-OLD.zip: the files that are new or not the same, laid out as in the whole package.

A program of the version OLD fetches these two, puts the new version together beside itself from its own files and the delta's, and
compares each with the manifest (extern/paper_cut/settings/features/update_install.cpp). Where that fails, or there is no delta from
its version, it takes the whole package. release.py and release_others.py call this with --delta-from.

usage: update_delta.py NEW_ZIP [OLD_ZIP...]     writes them beside NEW_ZIP"""
import hashlib, json, os, re, stat, sys, zipfile

PACKAGE = re.compile(r'(paper-cut-encore)-(\d+\.\d+\.\d+)-((?:windows|linux|macos)-(?:x64|arm64|universal))\.zip$')


def parts(path):
    found = PACKAGE.search(os.path.basename(path))
    if not found: sys.exit('release: %s has no name of a computer\'s package' % path)
    return found.groups()


def entries(package):
    """Each file by its path without the one folder that all may lie in: the zip's entry, and its line for the manifest."""
    found = {}
    with zipfile.ZipFile(package) as z:
        names = [info.filename for info in z.infolist()]
        tops = {name.split('/', 1)[0] if '/' in name else '' for name in names}
        cut = len(tops.pop()) + 1 if len(tops) == 1 and '' not in tops else 0
        for info in z.infolist():
            path, data = info.filename[cut:], z.read(info)
            if not path or path.endswith('/'): continue
            mode = info.external_attr >> 16 if info.create_system == 3 else 0
            if stat.S_ISLNK(mode): line = {'path': path, 'link': data.decode('utf8')}
            else:
                line = {'path': path, 'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data)}
                if mode & 0o777: line['mode'] = mode & 0o777
            found[path] = info, line
    return found


def make(package, olds=()):
    """Writes the manifest and the deltas; gives their names."""
    (name, version, system), new, deltas, folder = parts(package), entries(package), {}, os.path.dirname(os.path.abspath(package))
    for old in olds:
        old_version, old_system = parts(old)[1:]
        if old_system != system or old_version == version: sys.exit('release: %s is no older package for %s' % (old, system))
        before = entries(old)
        changed = [path for path in sorted(new) if path not in before or before[path][1] != new[path][1]]
        deltas[old_version] = '%s-%s-%s-from-%s.zip' % (name, version, system, old_version)
        with zipfile.ZipFile(package) as whole, zipfile.ZipFile(os.path.join(folder, deltas[old_version]), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for path in changed: z.writestr(new[path][0], whole.read(new[path][0]), compress_type=new[path][0].compress_type)
        print('%s: %d of %d files' % (deltas[old_version], len(changed), len(new)))
    manifest = '%s-%s-%s.manifest.json' % (name, version, system)
    with open(os.path.join(folder, manifest), 'w', encoding='utf8', newline='\n') as f:
        json.dump({'format': 1, 'version': version, 'platform': system, 'package': os.path.basename(package), 'deltas': deltas,
                   'files': [new[path][1] for path in sorted(new)]}, f, indent=1, sort_keys=True)
        f.write('\n')
    return [manifest] + list(deltas.values())


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1].startswith('-'): sys.exit(__doc__)
    print('\n'.join(make(sys.argv[1], sys.argv[2:])))
