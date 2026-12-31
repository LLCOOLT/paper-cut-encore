"""Makes features/menu_language/languages/CODE.txt: the texts of the options menu in other languages, taken from the translations
that Paper Cut for the GameCube version has for the same English words.

usage: menu_languages.py FOLDER          FOLDER: port/assets/lang of Paper Cut's repository
       menu_languages.py --missing [CODE] what has no translation yet: how much for each language, or each text of one language

A text is taken only when its English is exactly the same. Lines above "# Taken over" in a language's file are written by hand:
they stay, and count before what is taken over. Run it again when features have new texts."""
import glob, io, os, sys, textwrap

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
OUT = ROOT + '/features/menu_language/languages/'
# Paper Cut's name of each language, and the console's (nn::settings::LanguageCode) or, where it has none, the usual one.
LANGUAGES = {'de': 'de', 'es': 'es', 'fr': 'fr', 'it': 'it', 'nl': 'nl', 'pl': 'pl', 'pt-br': 'pt', 'ru': 'ru', 'ja': 'ja', 'ko': 'ko', 'zh-hans': 'zh-Hans', 'zh-hant': 'zh-Hant'}
MARK = '# Taken over from Paper Cut by tools/menu_languages.py; written by hand is what stands above.'
LINE, LINES = 48, 4  # what the game's window has room for


def read(path):
    with io.open(path, encoding='utf8') as f: return f.read()


def translations(folder, code):
    """English to the other language: a line, its translation, an empty line."""
    found = {}
    for path in [folder + '/' + code + '.txt'] + sorted(glob.glob(folder + '/' + code + '/*.txt')):
        for block in read(path).split('\n\n'):
            lines = [l for l in block.strip('\n').split('\n') if not l.startswith('#')]
            if len(lines) == 2: found.setdefault(lines[0].strip(), lines[1].strip())
    return found


def texts():
    for path in sorted(glob.glob(ROOT + '/features/*/texts/en.txt')):
        for line in read(path).split('\n'):
            if ' = ' in line and line[0] != '#': yield line.split(' = ', 1)


def fit(text):
    """The text in lines of the window's width, or None. Letters of Asia are twice as wide and need no spaces."""
    if any(ord(c) >= 0x3000 for c in text): lines = [text[i:i + LINE // 2] for i in range(0, len(text), LINE // 2)]
    else: lines = textwrap.wrap(text, LINE)
    return '\\n'.join(lines) if len(lines) <= LINES else None


def missing(only):
    """What the program finds for each text (menu_language.cpp): Paper Cut's tables as they lie in extern, this folder's files, the features' own."""
    english = [t for t in texts() if any(c.isalpha() for c in t[1])]
    for code, name in LANGUAGES.items():
        if only and only not in (code, name): continue
        known, have = translations(ROOT + '/extern/paper_cut/assets/lang', code), set()
        for path in [OUT + name + '.txt'] + glob.glob(ROOT + '/features/*/texts/' + name + '.txt'):
            if os.path.exists(path): have |= {l.split(' = ', 1)[0] for l in read(path).split('\n') if ' = ' in l}
        left = [t for t in english if t[0] not in have and t[1].replace('\\n', ' ') not in known]
        print('%s: %d of %d texts are English' % (name, len(left), len(english)))
        if only: print('\n'.join(' = '.join(t) for t in left))


def main():
    if len(sys.argv) in (2, 3) and sys.argv[1] == '--missing': return missing(sys.argv[2] if len(sys.argv) == 3 else None)
    if len(sys.argv) != 2: sys.exit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    for code, name in LANGUAGES.items():
        known, path = translations(sys.argv[1], code), OUT + name + '.txt'
        own = read(path).split(MARK)[0].rstrip('\n') if os.path.exists(path) else ''
        have = {l.split(' = ', 1)[0] for l in own.split('\n') if ' = ' in l}
        lines = []
        for label, english in texts():
            other = known.get(english.replace('\\n', ' '))
            # Marks such as {A} are pictures there, and mean nothing here.
            if label in have or not other or '{' in other or '%' in other and '%s' not in english: continue
            other = fit(other)
            if other: lines.append(label + ' = ' + other)
        with io.open(path, 'w', encoding='utf8', newline='\n') as f: f.write((own + '\n\n' if own else '') + MARK + '\n' + '\n'.join(lines) + '\n')
        print('%s: %d by hand, %d taken over' % (name, len(have), len(lines)))


if __name__ == '__main__': main()
