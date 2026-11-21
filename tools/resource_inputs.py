"""Find the resource compiler's local imports and fixed input files."""
import ast
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def compiler_inputs():
    tools = ROOT / 'tools'
    pending = [Path(__file__), tools / 'resource_build.py']
    dependencies = set()
    while pending:
        path = pending.pop()
        if path in dependencies:
            continue
        dependencies.add(path)
        for node in ast.walk(ast.parse(path.read_text(encoding='utf-8-sig'), filename=str(path))):
            if isinstance(node, ast.Import):
                modules = [item.name for item in node.names]
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                modules = [node.module]
            else:
                continue
            for module in modules:
                candidate = tools / (module.split('.')[0] + '.py')
                if candidate.is_file() and candidate not in dependencies:
                    pending.append(candidate)
    dependencies.update((ROOT / 'schemas').glob('*.json'))
    dependencies.update(path for path in (ROOT / 'third_party/unifont').iterdir() if path.is_file())
    return sorted(dependencies)


if __name__ == '__main__':
    print('\n'.join(path.relative_to(ROOT).as_posix() for path in compiler_inputs()))
