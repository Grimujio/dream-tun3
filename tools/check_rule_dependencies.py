"""Check the headers reachable from the combat and character rule modules."""
import argparse
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
LOCAL_HEADERS = {
    'include/tt/original_combat.hpp',
    'include/tt/audio/music_id.hpp',
    'include/tt/original_character_catalog.hpp',
    'include/tt/characters/combat_data.hpp',
    'include/tt/battle/command.hpp',
}
RULE_SOURCES = ('src/characters/catalog.cpp', 'src/characters/progression.cpp')
STANDARD_C = set(
    'assert.h ctype.h errno.h fenv.h float.h inttypes.h limits.h locale.h math.h '
    'setjmp.h signal.h stdarg.h stddef.h stdint.h stdio.h stdlib.h string.h time.h wchar.h wctype.h'.split()
)
INCLUDE = re.compile(r'^\s*#\s*include\b(.*)$')
LITERAL = re.compile(r'^\s*(?:"([^"]+)"|<([^>]+)>)')


def check_rules(root):
    checked = set()
    errors = []

    def visit(path, chain=()):
        if path in checked:
            return
        checked.add(path)
        source = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
            directive = INCLUDE.match(line)
            if not directive:
                continue
            match = LITERAL.match(directive[1])
            location = f'{source}:{number}'
            if not match:
                errors.append(' -> '.join((*chain, location, 'rule includes must name a header')))
                continue
            quoted, angled = match.groups()
            name = (quoted or angled).replace('\\', '/')
            candidates = (root/'include'/name, path.parent/name, root/name)
            if quoted:
                candidates = (path.parent/name, root/'include'/name, root/name)
            target = next((candidate.resolve() for candidate in candidates if candidate.is_file()), None)
            if target is None and angled and (re.fullmatch(r'[a-z][a-z0-9_]*', name) or name in STANDARD_C):
                continue
            if target is not None and target.is_relative_to(root):
                relative = target.relative_to(root).as_posix()
                if relative in LOCAL_HEADERS or relative.startswith(('include/tt/rules/', 'src/rules/')):
                    visit(target, (*chain, location))
                    continue
            errors.append(' -> '.join((*chain, location, f'forbidden rule dependency {name!r}')))

    roots = [*sorted((root/'src/rules').rglob('*.cpp')), *sorted((root/'include/tt/rules').rglob('*.hpp'))]
    if not roots:
        raise ValueError('No rule sources beneath '+str(root))
    roots += [root/name for name in (*sorted(LOCAL_HEADERS), *RULE_SOURCES)]
    for path in roots:
        visit(path.resolve())
    return checked, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT)
    args = parser.parse_args()
    files, problems = check_rules(args.source.resolve())
    if problems:
        parser.exit(1, '\n'.join(problems)+'\n')
    print(f'Rule dependency check passed ({len(files)} files)')


if __name__ == '__main__':
    main()
