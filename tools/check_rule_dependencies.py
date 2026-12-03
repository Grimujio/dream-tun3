"""Check the headers reachable from the rule modules and the layer boundaries."""
import argparse
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
LOCAL_HEADERS = {
    'include/tt/audio/music_id.hpp',
    'include/tt/characters/catalog.hpp',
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

# Layer red lines. Every entry names the guarded sources and the modules they
# may not reach, directly or through their own headers.
LAYER_BOUNDARIES = (
    (
        'audio',
        ('src/audio/', 'include/tt/audio/'),
        ('render', 'ui', 'world', 'rules', 'battle', 'story', 'platform'),
    ),
    (
        'render',
        ('src/render/', 'include/tt/render/'),
        ('platform', 'story', 'world/session.hpp'),
    ),
    (
        'ui_model',
        ('include/tt/ui/*_model.hpp',),
        ('render', 'platform'),
    ),
)
MODULE_DIRECTORIES = {
    'render': ('include/tt/render/', 'src/render/'),
    'ui': ('include/tt/ui/', 'src/ui/'),
    'world': ('include/tt/world/', 'src/world/'),
    'rules': ('include/tt/rules/', 'src/rules/'),
    'battle': ('include/tt/battle/', 'src/battle/'),
    'story': ('include/tt/story/', 'src/story/'),
    'platform': ('include/tt/platform/', 'src/platform/'),
}
MODULE_HEADERS = {
    'world/session.hpp': ('include/tt/world/session.hpp',),
}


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
            target = resolve_include(root, path, name, bool(quoted))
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


def resolve_include(root, path, name, quoted):
    """Resolve one include directive to a project file, or None."""
    name = name.replace('\\', '/')
    candidates = (root/'include'/name, path.parent/name, root/name)
    if quoted:
        candidates = (path.parent/name, root/'include'/name, root/name)
    return next((candidate.resolve() for candidate in candidates if candidate.is_file()), None)


def guarded_files(root, patterns):
    for pattern in patterns:
        if '*' in pattern:
            for path in sorted(root.glob(pattern)):
                if path.is_file():
                    yield path
            continue
        directory = root/pattern
        if directory.is_dir():
            for path in sorted(directory.rglob('*')):
                if path.is_file() and path.suffix in ('.cpp', '.hpp'):
                    yield path


def forbidden_category(target, forbidden):
    """Return the red line a resolved include crosses, or None."""
    for category in forbidden:
        if category in MODULE_HEADERS:
            if target in MODULE_HEADERS[category]:
                return category
            continue
        for prefix in MODULE_DIRECTORIES[category]:
            if target.startswith(prefix):
                return category
    return None


def check_layers(root):
    """Check the layer red lines of the guarded sources."""
    checked = set()
    errors = []
    for layer, patterns, forbidden in LAYER_BOUNDARIES:
        for path in guarded_files(root, patterns):
            source = path.relative_to(root).as_posix()
            checked.add(source)
            for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
                directive = INCLUDE.match(line)
                if not directive:
                    continue
                match = LITERAL.match(directive[1])
                if not match:
                    continue
                quoted, angled = match.groups()
                name = (quoted or angled).replace('\\', '/')
                target = resolve_include(root, path, name, bool(quoted))
                if target is None or not target.is_relative_to(root):
                    continue
                category = forbidden_category(target.relative_to(root).as_posix(), forbidden)
                if category:
                    errors.append(f'{source}:{number}: {layer} layer may not depend on {name!r} ({category})')
    return checked, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT)
    args = parser.parse_args()
    root = args.source.resolve()
    files, problems = check_rules(root)
    layers, layer_problems = check_layers(root)
    problems = problems + layer_problems
    if problems:
        parser.exit(1, '\n'.join(problems)+'\n')
    print(f'Rule dependency check passed ({len(files)} files)')
    print(f'Layer dependency check passed ({len(layers)} files)')


if __name__ == '__main__':
    main()
