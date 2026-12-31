"""The licences of all that is not ours: makes features/paper_cut/licences.txt, which About shows on every system and which is
THIRD_PARTY.txt beside the program.

usage: licences.py            writes the file
       licences.py --check    says what is wrong instead: the file is not up to date, docs/THIRD_PARTY.md lacks a part, or a
                              build (build-win/compile_commands.json or build.ninja) compiles a folder that no part here covers

.NET's texts come with the shader tool's packages (tools/shaders/package.sh), those of the C++ libraries with the compiler."""
import glob, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
OUT = 'features/paper_cut/licences.txt'
MINGW = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw')
NET = 'local/shaders/nuget/microsoft.netcore.app.runtime.nativeaot.win-x64/*/'
COPYING = MINGW + '/x86_64-w64-mingw32/share/mingw32/COPYING.'
FONTS = 'extern/paper_cut/assets/fonts/'
# Name, licence in a few words, where its text is (file, or file and the marks before and after it), and the folders of it that are compiled.
PARTS = [
    ('SDL', 'zlib', 'extern/SDL/LICENSE.txt', ['extern/SDL']),
    ('Dear ImGui', 'MIT', 'extern/core/third_party/imgui/LICENSE.txt', ['extern/core/third_party/imgui']),
    ('AngelScript', 'zlib', ('game/lib/angelscript/include/angelscript.h', '/*', '*/'), ['game/lib/angelscript']),
    ('Lua', 'MIT', 'libs/lua/LICENSE', ['libs/lua']),
    ('Mbed TLS', 'Apache License 2.0', 'extern/mbedtls/LICENSE', ['extern/mbedtls']),
    ('libjuice', 'Mozilla Public License 2.0', 'extern/libjuice/LICENSE', ['extern/libjuice']),
    ('Opus', 'BSD, 3 clauses', 'extern/opus/COPYING', ['extern/opus']),
    ('libvpx', 'BSD, 3 clauses', 'extern/libvpx/LICENSE', ['extern/libvpx']),
    ('libvpx, the grant for its patents', 'a grant, not a licence of its own', 'extern/libvpx/PATENTS', []),
    ('dr_flac', 'public domain or MIT No Attribution', ('extern/libs/audio_decoders/dr_flac.h', 'ALTERNATIVE 1 - ', '*/'), ['extern/libs/audio_decoders']),
    ('dr_mp3', 'public domain or MIT No Attribution', ('extern/libs/audio_decoders/dr_mp3.h', 'ALTERNATIVE 1 - ', '*/'), ['extern/libs/audio_decoders']),
    ('stb_vorbis', 'MIT or public domain', ('extern/libs/audio_decoders/stb_vorbis.c', 'ALTERNATIVE A - ', '*/'), ['extern/libs/audio_decoders']),
    ('stb_truetype', 'MIT or public domain', 'extern/stb/LICENSE', ['extern/stb']),
    ('QR Code generator', 'MIT', 'extern/libs/qrcodegen/LICENSE', ['extern/libs/qrcodegen']),
    ('Zstandard', 'BSD, 3 clauses', 'extern/zstd/LICENSE', ['extern/zstd']),
    ('zlib-ng', 'zlib', 'extern/zlib-ng/LICENSE.md', ['extern/zlib-ng']),
    ('SIMDe', 'MIT', 'extern/simde/COPYING', ['extern/simde']),
    ('Real-ESRGAN, the network realesr-animevideov3', 'BSD, 3 clauses', 'extern/paper_cut/assets/hd/LICENSE-Real-ESRGAN.txt', []),
    ('SDL_GameControllerDB', 'zlib', 'extern/paper_cut/assets/controllers/LICENSE', []),
    ('ArchipelagoTTYD', 'MIT', 'docs/licences/ArchipelagoTTYD.txt', []),
    ('Recomp Achievements', 'Recomp Achievements License 1.0', 'libs/rl_achievements/LICENSE', ['libs/rl_achievements']),
    ('cJSON', 'MIT', 'libs/rl_achievements/third_party/cjson/LICENSE', []),
    ('rcheevos', 'MIT', 'libs/rl_achievements/third_party/rcheevos/LICENSE', []),
    ('Ryujinx, the shader translator', 'MIT', 'tools/shaders/translator/LICENSE.txt', []),
    ('Spv.Generator', 'MIT', 'tools/shaders/translator/Spv.Generator/LICENSE', []),
    ('Font Fredoka', 'SIL Open Font License 1.1', FONTS + 'OFL.txt', []),
    ('Font Atkinson Hyperlegible', 'SIL Open Font License 1.1', FONTS + 'OFL-AtkinsonHyperlegible.txt', []),
    ('Fonts Noto Sans', 'SIL Open Font License 1.1', FONTS + 'OFL-NotoSans.txt', []),
    ('Fonts Noto Sans SC, TC and KR', 'SIL Open Font License 1.1', FONTS + 'OFL-NotoSansCJK.txt', []),
    ('MoltenVK (Mac, iPhone and iPad)', 'Apache License 2.0', 'docs/licences/MoltenVK.txt', []),
    ('libadrenotools (Android)', 'BSD, 2 clauses', 'docs/licences/libadrenotools.txt', ['_deps/adrenotools-src']),
    ('The GameCube decompilation of the game', 'MIT', 'docs/licences/ttyd.txt', []),
    ('Aurora, headers', 'MIT', 'docs/licences/Aurora.txt', []),
    ('MMPX, the scaler for pixel art', 'MIT', 'docs/licences/MMPX.txt', []),
    ('CityHash', 'MIT', 'docs/licences/CityHash.txt', []),
    ('BfshaLibrary, names of fields', 'MIT', 'docs/licences/BfshaLibrary.txt', []),
    ("Mozilla's root certificates", 'Mozilla Public License 2.0', 'extern/libjuice/LICENSE', []),
    ('linkernsbypass (Android)', 'BSD, 2 clauses', 'docs/licences/linkernsbypass.txt', ['_deps/adrenotools-src']),
    ('LLVM: libc++, libunwind, compiler-rt', 'Apache License 2.0 with LLVM exceptions', MINGW + '/LICENSE.TXT', []),
    ('mingw-w64 (Windows)', 'permissive, several', COPYING + 'MinGW-w64-runtime.txt', []),
    ('winpthreads (Windows)', 'MIT and BSD', COPYING + 'winpthreads.txt', []),
    ('.NET, in the shader tool', 'MIT', NET + 'LICENSE.TXT', []),
    ('.NET, its own parts', 'several, listed in it', NET + 'THIRD-PARTY-NOTICES.TXT', []),
]
# What a licence wants said of a part, before its text: where its source is, and what is changed.
NOTES = {
    'libjuice': 'The source of libjuice 1.7.4 is at https://github.com/paullouisageneau/libjuice. One of its files is changed: src/agent.c is '
                'replaced by extern/libjuice/paper_cut/agent.c, whose source is at https://github.com/LLCOOLT/paper-cut-encore under the same licence.',
    "Mozilla's root certificates": "The certificates that online play checks its relay with are from curl's copy of Mozilla's list, https://curl.se/docs/caextract.html. "
                                   'They are in extern/paper_cut/src/common/online_roots.inc at https://github.com/LLCOOLT/paper-cut-encore.',
}
OURS = ('game/', 'sdk/', 'host/', 'features/', 'extern/core/', 'extern/paper_cut/', 'port/', 'libs/pcc', 'build', 'local/', 'tests/', 'tools/')


def read(path):
    found = sorted(glob.glob(path if os.path.isabs(path) else ROOT + '/' + path))
    if not found: sys.exit('licences: there is no ' + path)
    with open(found[-1], encoding='utf8', errors='strict') as f: return f.read().replace('\r\n', '\n').lstrip('\ufeff')


def text_of(where):
    if isinstance(where, str): return read(where)
    text = read(where[0])
    start = text.rindex(where[1]) if where[1].startswith('ALT') else text.index(where[1]) + len(where[1])
    return text[start:text.index(where[2], start)]


def make():
    """A line "NAME: LICENCE" for each, an empty line, then each text below "=== NAME"."""
    for name, _, where, _ in PARTS:
        if len(text_of(where)) < 200: sys.exit('licences: the text of %s is too short' % name)
    return ('Paper Cut Encore contains the work of others:\n' + ''.join('- %s: %s\n' % (n, l) for n, l, _, _ in PARTS)
            + '\nTheir licences follow.\n' + ''.join('\n\n=== %s\n\n%s%s\n' % (n, NOTES[n] + '\n\n' if n in NOTES else '', text_of(w).strip('\n')) for n, _, w, _ in PARTS))


def check(text):
    bad = []
    if not os.path.exists(ROOT + '/' + OUT) or read(OUT) != text: bad.append(OUT + ' is not up to date: run tools/licences.py')
    document = read('docs/THIRD_PARTY.md').lower()
    for name, _, _, _ in PARTS:
        word = re.sub(r' \(.*|, .*|:.*|^fonts? ', '', name.lower())
        if word not in document: bad.append('docs/THIRD_PARTY.md says nothing of ' + name)
    covered = [f for _, _, _, folders in PARTS for f in folders]
    for ninja in glob.glob(ROOT + '/build*/build.ninja'):
        with open(ninja, encoding='utf8', errors='replace') as f: lines = f.read()
        for source in set(re.findall(r'^build [^:]+: C(?:XX)?_COMPILER__\S+ (\S+)', lines, re.M)):
            source = source.replace('$:', ':').replace('\\', '/')
            short = source[len(ROOT) + 1:] if source.lower().startswith(ROOT.lower()) else source
            if not any(c in short for c in covered) and not short.startswith(OURS): bad.append('%s compiles %s, which no part covers' % (os.path.basename(os.path.dirname(ninja)), short))
    return sorted(set(bad))


if __name__ == '__main__':
    text = make()
    if '--check' in sys.argv:
        bad = check(text)
        sys.exit('licences: ' + '\n          '.join(bad) if bad else print('licences: %d parts, all with their texts' % len(PARTS)))
    with open(ROOT + '/' + OUT, 'w', encoding='utf8', newline='\n') as f: f.write(text)
    print('%s: %d parts, %d KB' % (OUT, len(PARTS), len(text) // 1024))
