#!/usr/bin/env python3
import pathlib, re, subprocess, sys

SKIPPED = 77
try:
    from pygments import lexers
    from pygments.token import Comment, String
except ModuleNotFoundError:
    print("skipped: the Python package pygments is missing")
    sys.exit(SKIPPED)

STRING = r'"(?:\\.|[^"\\])*"'
CHARACTER = r"'(?:\\[^\n']+|[^\\'\n])'"
COMMENT = r"(?P<comment>//[^\n]*|/\*.*?\*/)"
SLASHED = re.compile(f"{STRING}|{CHARACTER}|{COMMENT}", re.S)
RUST = re.compile(f'r(?P<hashes>#*)".*?"(?P=hashes)|{STRING}|{CHARACTER}|{COMMENT}', re.S)
DESKTOP_ENTRY = re.compile(r"^(?P<comment>#[^\n]*)", re.M)
PATTERNS = {".c": SLASHED, ".h": SLASHED, ".vert": SLASHED, ".frag": SLASHED, ".glsl": SLASHED, ".rs": RUST,
            ".desktop": DESKTOP_ENTRY}
LEXERS = {".py": "python", ".sh": "bash", ".js": "javascript", ".lua": "lua", ".toml": "toml", ".yml": "yaml", ".yaml": "yaml",
          ".service": "ini", ".xml": "xml", ".svg": "xml"}
NAMES = {"meson.build": "meson", "meson.options": "meson", "PKGBUILD": "bash", ".gitignore": "bash"}
FOREIGN = ("third_party/", "protocol/")
REQUIRED = re.compile(r"#!|# Maintainer:|# v[\d.]+$")
NOT_A_COMMENT = (Comment.Preproc, Comment.PreprocFile, Comment.Hashbang)


def slashed_comments(source, pattern):
    for match in pattern.finditer(source):
        if match["comment"]:
            yield source.count("\n", 0, match.start()) + 1, match["comment"]


def lexed_comments(source, language):
    line = 1
    for token, text in lexers.get_lexer_by_name(language, stripnl=False, ensurenl=False).get_tokens(source):
        spoken = token in Comment and token not in NOT_A_COMMENT or token in String.Doc
        if spoken and text.strip() and not REQUIRED.match(text.strip()):
            yield line, text
        line += text.count("\n")


root = pathlib.Path(__file__).resolve().parent.parent
files = sys.argv[1:] or subprocess.check_output(["git", "ls-files"], cwd=root, text=True).splitlines()
found = 0
for name in files:
    path = root / name
    pattern, language = PATTERNS.get(path.suffix), NAMES.get(path.name) or LEXERS.get(path.suffix)
    if name.startswith(FOREIGN) or not (pattern or language) or not path.is_file():
        continue
    source = path.read_text()
    for line, text in slashed_comments(source, pattern) if pattern else lexed_comments(source, language):
        print(f"{name}:{line}: comment: {' '.join(text.split())[:100]}")
        found += 1
if found:
    sys.exit(f"{found} comments. Say it with a name or a test; what only a person needs goes to docs/internals.md.")
