#!/usr/bin/env python3
"""Finds what goes wrong when features made apart live in one program and neither the compiler nor the linker says so.

usage: python tools/check_features.py          exit code 1 when something was found

  scripts   the same function, type or value registered twice for the game's scripts: the engine then refuses every script;
            or two script files of one name, of which it only opens the first
  types     the same type or inline function in one C++ namespace, defined in two files: the program mixes them up
  names     one script namespace used by two features
  texts     a label with two meanings, one that doesn't begin with its folder's name, or one that is missing
  options   a key declared twice, or asked for and declared nowhere
  folders   two folders for one feature: the same title, or the same file in both
  files     two features that keep different things in one file of the save folder
  frames    a function for every frame that nobody calls
"""
import collections
import difflib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
FEATURES = ROOT / "features"
found, notes = [], []


def report(kind, text):
    found.append(f"{kind}: {text}")


def read(path):
    return path.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def name(path):
    return path.relative_to(ROOT).as_posix()


def folder_of(path):
    """The feature a file belongs to, or None for the game's and the port's own."""
    parts = path.relative_to(ROOT).parts
    return parts[1] if parts[0] == "features" else None


def files(folder, *endings):
    return sorted(p for p in (ROOT / folder).rglob("*") if p.suffix in endings and p.is_file())


TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|R"(\w*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'', re.S)


def without_comments(text):
    return TOKEN.sub(lambda m: " " if m[0].startswith("/") else m[0], text)


def without_strings(text):
    return TOKEN.sub(lambda m: " " if m[0].startswith("/") else '""', text)


# Scripts ------------------------------------------------------------------------------------------------------------------

def split_arguments(text):
    """The arguments of a call, from behind its bracket to the closing one."""
    parts, depth, start, i = [], 0, 0, 0
    while i < len(text):
        c = text[i]
        if c == '"':
            i = re.compile(r'"(?:\\.|[^"\\])*"').match(text, i).end()
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return parts + [text[start:i].strip()]
            depth -= 1
        elif c == "," and depth == 0:
            parts.append(text[start:i].strip())
            start = i + 1
        i += 1
    return []


def literal(argument):
    pieces = re.findall(r'"((?:\\.|[^"\\])*)"', argument)
    return "".join(pieces) if pieces and re.fullmatch(r'(\s*"(?:\\.|[^"\\])*")+\s*', argument) else None


def signature(declaration):
    """A function's name and the types it takes: two with the same are one to the script engine."""
    match = re.match(r"(.*?)([\w~]+|op\w+)\s*\((.*)\)", declaration.strip(), re.S)
    if not match:
        return re.sub(r"\s+", " ", declaration.strip())
    types = []
    for argument in filter(None, (a.strip() for a in re.split(r",(?![^<]*>)", match[3]))):
        argument = re.sub(r"\s*=.*", "", argument)
        argument = re.sub(r"\s*&\s*(in|out|inout)?\b", "&", argument)
        words = re.sub(r"\bconst\b", " ", argument).replace("&", "& ").replace("@", "@ ").split()
        if len(words) > 1 and re.fullmatch(r"\w+", words[-1]):
            words.pop()
        kind = "".join(words).replace("s32", "int").replace("u32", "uint").replace("f32", "float")
        if kind != "void":
            types.append(kind)
    return f"{match[2]}({', '.join(types)})"


def check_scripts(sources):
    known = collections.defaultdict(list)
    spaces = collections.defaultdict(set)
    for path in sources:
        text = read(path)
        if "Register" not in text:
            continue
        text = without_comments(text)
        for match in re.finditer(r"\b(?:as::)?(Register(?:Global|Enum|Object|Interface|Funcdef|Typedef)\w*)\s+\w+\s*[({]", text):
            arguments = split_arguments(text[match.end():])
            strings = [literal(a) for a in arguments]
            kind = match[1]
            if not strings or strings[0] is None:
                continue
            space = strings[0]
            if kind == "RegisterGlobalFunction":
                declaration = next((s for s in reversed(strings) if s and "(" in s), None)
                if declaration is None:
                    continue
                key = f"{space}::{signature(declaration)}"
                if folder_of(path):
                    spaces[space].add(folder_of(path))
            else:
                key = f"{kind} {' '.join(s for s in strings if s)}"
            known[key].append(path)
    for key, where in sorted(known.items()):
        if len(where) > 1 and any(folder_of(p) for p in where):
            report("scripts", f"{key} is registered {len(where)} times: {', '.join(map(name, where))}")
    same = collections.defaultdict(list)
    for path in files("features", ".as"):
        same[path.stem.lower()].append(path)
    for where in same.values():
        if len(where) > 1:
            report("scripts", f"the engine knows scripts by their file's name, and there are {', '.join(map(name, where))}")
    return spaces


# C++ ----------------------------------------------------------------------------------------------------------------------

def definitions(text):
    """(kind, full name) of the types and inline functions outside of functions, types and nameless namespaces."""
    text = re.sub(r"^[ \t]*#(?:[^\n\\]|\\.|\\\n)*", "", without_strings(text), flags=re.M | re.S)
    scopes, start = [], 0  # a scope is the name of a namespace, "" for a nameless one, None for anything else
    for match in re.finditer(r"[{};]", text):
        head = " ".join(text[start:match.start()].split())
        start = match.end()
        if match[0] == "}":
            if scopes:
                scopes.pop()
            continue
        if match[0] == ";":
            continue
        space = re.search(r"(?:^|\s)namespace\b\s*([\w:]*)\s*$", head)
        if space:
            scopes.append(space[1])
            continue
        if None not in scopes and "" not in scopes:
            where = "::".join(scopes)
            kind = re.match(r"(?:template\s*<.*>\s*)?(?:typedef\s+)?(?:struct|class|union|enum(?:\s+class|\s+struct)?)\s+"
                            r"(?:__\w+\(\(.*?\)\)\s*|alignas\(.*?\)\s*)?([\w:]+(?:<.*?>)?)\s*(?:final\s*)?(?::(?!:).*)?$", head)
            if kind:
                yield "type", f"{where}::{kind[1]}"
            elif re.match(r"(?:template\s*<.*>\s*)?inline\b", head) and "static" not in head.split("(")[0].split():
                function = re.search(r"([\w:~]+|operator\S+)\s*\((.*)\)\s*(?:const\s*)?(?:noexcept\s*)?(?::.*)?$", head)
                if function:
                    yield "inline function", f"{where}::{function[1]}({function[2]})"
        scopes.append(None)


def check_types(sources):
    known = collections.defaultdict(set)
    for path in sources:
        text = read(path)
        for definition in definitions(text):
            known[definition].add(path)
    for (kind, full), where in sorted(known.items()):
        if len(where) > 1 and any(folder_of(p) for p in where):
            report("types", f"the {kind} {full} is defined in {', '.join(sorted(map(name, where)))}")


# Texts and options --------------------------------------------------------------------------------------------------------

def values(path):
    for line in read(path).split("\n") if path.exists() else []:
        if "=" in line and not line.lstrip().startswith("#"):
            key, value = line.split("=", 1)
            yield key.strip(), value.strip()


def check_texts_and_options(sources):
    texts = collections.defaultdict(lambda: collections.defaultdict(set))
    english, options, titles = {}, {}, collections.defaultdict(set)
    folders = sorted(p for p in FEATURES.iterdir() if p.is_dir())
    for folder in folders:
        for path in sorted((folder / "texts").glob("*.txt")):
            own = {}
            for label, text in values(path):
                if not label.startswith(folder.name.upper() + "_"):
                    report("texts", f"{name(path)}: {label} has to begin with {folder.name.upper()}_")
                if own.setdefault(label, text) != text:
                    report("texts", f"{name(path)}: {label} has two texts")
                texts[path.stem, label][text].add(folder.name)
            if path.stem == "en":
                english.update(own)
    for (language, label), meanings in sorted(texts.items()):
        if len({f for users in meanings.values() for f in users}) > 1:
            report("texts", f"{label} ({language}) is in more than one feature: "
                            f"{', '.join(sorted({f for users in meanings.values() for f in users}))}")
    makers = "".join(t for t in (read(p) for p in sources if folder_of(p) not in (None, "framework")) if "SetText(" in t)
    for folder in folders:
        wanted = [v for k, v in values(folder / "mode.txt") if k in ("title", "about")]
        for key, value in values(folder / "options.txt"):
            if key == "title":
                wanted.append(value)
                titles[english.get(value, value).lower()].add(folder.name)
            elif key not in ("group", "script"):
                full = f"{folder.name}.{key}"
                if full in options:
                    report("options", f"{full} is declared twice")
                options[full] = value
                parts = [p.strip() for p in value.split(",")]
                wanted += [parts[-1], parts[-1] + "_ABOUT"]
                if parts[0].startswith("choice "):
                    wanted += [f"{parts[-1]}_{c.upper()}" for c in parts[0].split()[1:]]
        if re.search(rf"\b{folder.name}\b", makers, re.I):
            continue  # its texts are made in the program, such as a list of keys
        for label in wanted:
            if label not in english:
                report("texts", f"{folder.name} has no English text {label}")
    known = set(english) | {label for _, label in texts}
    everywhere = set()  # the labels that get their text in the program; the C++ files come before the scripts
    for path in sources + files("features", ".as"):
        folder = folder_of(path)
        if folder is None or f"{folder.upper()}_" not in "".join(known) or re.search(rf"\b{folder}\b", makers, re.I):
            continue
        text = without_comments(read(path))
        made = set(re.findall(r'\bSet\w*Text\(\s*"(\w+)"', text))
        made |= set(re.findall(r'\bchar\s+\w+\[\]\s*=\s*"(\w+)"', text))  # names of other things
        everywhere |= made
        for label in sorted(set(re.findall(rf'"({folder.upper()}_[A-Z0-9_]*)"', text)) - everywhere):
            # The beginning of labels is right as well: the rest is put to it in the program.
            if not any(l.startswith(label) for l in known):
                report("texts", f"{name(path)} uses {label}, which has no text")
    labels = collections.defaultdict(set)
    for full, value in options.items():
        labels[value.split(",")[-1].strip()].add(full)
    for label, users in sorted(labels.items()):
        if len(users) > 1:
            report("options", f"the label {label} belongs to {', '.join(sorted(users))}")
    asked = re.compile(r'(?:pce_GetOption|GetSetting|SetSetting|OnButton\s+\w+|option::\w+)\s*\(\s*"(\w+\.\w+)"')
    for path in sources + files("features", ".as"):
        text = without_comments(read(path))
        for key in sorted(set(asked.findall(text))):
            if f'FindOption("{key}")' in text:
                continue  # it looks whether there is such an option
            if key.split(".")[0] not in {f.name for f in folders}:
                notes.append(f"{name(path)} asks for {key}; there is no such feature here (yet)")
            elif key not in options:
                report("options", f"{name(path)} asks for {key}, which no options.txt declares")
    return titles


# Folders, files, frames ---------------------------------------------------------------------------------------------------

def check_folders(titles, spaces):
    for space, users in sorted(spaces.items()):
        if len(users) > 1:
            report("names", f"the script namespace {space} is used by {', '.join(sorted(users))}")
    for title, users in sorted(titles.items()):
        if len(users) > 1:
            report("folders", f"\"{title}\" is the title of {', '.join(sorted(users))}")


def check_copies(sources):
    """A file that is mostly the same in two features."""
    known = []
    for path in sources + files("features", ".as"):
        if folder_of(path):
            lines = [l.strip() for l in read(path).split("\n")]
            lines = [l for l in lines if len(l) > 12 and not l.startswith(("#include", "//", "*", "namespace", "using"))]
            if len(lines) >= 15:
                known.append((path, lines, set(lines)))
    for i, (path, lines, words) in enumerate(known):
        for other, more, others in known[i + 1:]:
            if folder_of(path) == folder_of(other) or 2 * len(words & others) <= len(words | others):
                continue
            # One that names the other's feature is alike on purpose.
            if folder_of(other) in read(path) or folder_of(path) in read(other):
                continue
            part = difflib.SequenceMatcher(None, lines, more, False).ratio()
            if part > 0.6:
                report("folders", f"{name(path)} and {name(other)} are the same to {part:.0%}")


# One feature writes them, the other only reads: the list of the mods (features/mods), their options (features/code_mods), the settings
# (features/framework).
SHARED_FILES = {"mods.txt", "mod_options.txt", "settings.txt"}


def check_saved_files(sources):
    known = collections.defaultdict(set)
    for path in sources:
        if folder_of(path):
            text = without_comments(read(path))
            names = re.findall(r'\b(?:Read|Write)Lines\(\s*"([^"]+)"', text)
            names += re.findall(r'\bchar\s+\w*FILE\w*\[\]\s*=\s*"([^"]+\.\w+)"', text)
            for file in names:
                known[file.lower()].add(folder_of(path))
    for file, users in sorted(known.items()):
        if len(users) > 1 and file not in SHARED_FILES:
            report("files", f"{file} is used by {', '.join(sorted(users))}")


def check_frames(sources):
    texts = {path: without_comments(read(path)) for path in sources}
    for path, text in texts.items():
        for function in re.findall(r"^void\s+(pce_\w*Frame)\s*\([^)]*\)\s*\{", text, re.M):
            call = re.compile(r"^(?!void\b)[^\n]*\b" + function + r"\s*[()]", re.M)  # (called, or handed to another function)
            if not any(call.search(t) for t in texts.values()):
                report("frames", f"nobody calls {function} of {name(path)}")


def main():
    sources = [p for folder in ("features", "game", "sdk", "host") for p in files(folder, ".cpp", ".h", ".inc")]
    script_spaces = check_scripts(sources)
    check_types(sources)
    titles = check_texts_and_options(sources)
    check_folders(titles, script_spaces)
    check_copies(sources)
    check_saved_files(sources)
    check_frames(sources)
    print("\n".join([f"note: {n}" for n in notes] + found or ["nothing found"]))
    print(f"{sum(1 for p in FEATURES.iterdir() if p.is_dir())} features, {len(found)} findings")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
