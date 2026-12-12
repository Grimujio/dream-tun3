"""Lower authored sequences, reusable actions and branch bodies into one event program."""
import re

from story_schema import fields, name


# Addresses only exist while linking. In particular, a string typed in a JSON
# file can never resolve to an anonymous action, even if its index is known.
class Address(str):
    pass


END = Address('$end')
_SERIAL = re.compile(r'(?:步骤|对白|场景|事件|区域)[_ -]*[0-9一二三四五六七八九十百千零〇]+[a-zA-Z]*$|.*·其[一二三四五六七八九十百千零〇]+$')
_ARMS = {
    'condition': ('yes', 'no'), 'choice': ('yes', 'no'), 'branch_choice': ('yes', 'no'),
    'grant_item': ('success', 'failure'), 'battle': ('victory', 'defeat'),
}
_TABLES = ('branch_facing', 'branch_flag_count')


def symbol(value):
    name(value)
    if value != value.strip() or value.startswith(('@', '$')) or _SERIAL.fullmatch(value):
        raise ValueError(f'Reserved or placeholder story name: {value}')
    return value


def _substitute(value, arguments, used):
    if isinstance(value, list):
        return [_substitute(item, arguments, used) for item in value]
    if isinstance(value, dict):
        if 'param' in value:
            fields(value, ('param',))
            key = symbol(value['param'])
            used.add(key)
            if key not in arguments:
                raise ValueError(f'Missing action parameter: {key}')
            return arguments[key]
        return {key: _substitute(item, arguments, used) for key, item in value.items()}
    return value


def actions(rows, blocks):
    """Reusable blocks expand only straight-line actions, never names or control flow."""
    if not isinstance(rows, list):
        raise ValueError('Expected an action list')
    for row in rows:
        if not isinstance(row, dict):
            raise ValueError('Expected an action object')
        if 'use' not in row:
            yield row
            continue
        fields(row, ('use',), ('with',))
        block = symbol(row['use'])
        args = row.get('with', {})
        if block not in blocks or not isinstance(args, dict):
            raise ValueError(f'Unknown block or invalid parameters: {block}')
        used = set()
        yield from _substitute(blocks[block], args, used)
        if used != args.keys():
            raise ValueError(f'Unused parameters in {block}: {sorted(args.keys() - used)}')


def validate_blocks(blocks):
    if not isinstance(blocks, dict):
        raise ValueError('Expected named action blocks')
    for key, rows in blocks.items():
        symbol(key)
        if not isinstance(rows, list) or not rows:
            raise ValueError(f'Empty action block: {key}')
        for row in rows:
            if (not isinstance(row, dict) or not isinstance(row.get('op'), str)
                    or {'name', 'next', 'use', 'victory', 'defeat'} & row.keys()
                    or row['op'] in (*_TABLES, 'jump', 'end', 'label', 'choice', 'condition',
                                     'branch_choice', 'grant_item')):
                raise ValueError(f'Expected a straight-line action in block {key}')


def lower_event(definition, blocks):
    """Emit in reading order. An inline arm rejoins after its siblings, not in the next arm."""
    fields(definition, ('steps',), ('title', 'tiles'))
    if 'title' in definition:
        name(definition['title'])
    rows = []
    labels = set()

    def sequence(source, path):
        statements = []
        for index, original in enumerate(actions(source, blocks)):
            location = f'{path}[{index}]'
            row = original.copy()
            op = row.get('op')
            if not isinstance(op, str):
                raise ValueError(f'{location}: expected an operation')
            if 'name' in row:
                label = symbol(row['name'])
                if label in labels:
                    raise ValueError(f'{location}: duplicate label {label}')
                labels.add(label)
            else:
                row['name'] = Address('@' + str(len(rows)))
            rows.append(row)
            if op in _TABLES:
                table = row.get('targets')
                if not isinstance(table, dict):
                    raise ValueError(f'{location}: expected branch targets')
                destinations = row['targets'] = table.copy()
                arms = list(table)
            else:
                destinations = row
                arms = _ARMS.get(op, ())
            branches = {}
            for arm in arms:
                body = destinations.get(arm)
                if isinstance(body, list):
                    if 'next' in row:
                        raise ValueError(f'{location}: cannot combine next and inline arms')
                    branches[arm] = sequence(body, f'{location}.{arm}')
            statements.append((row, destinations, branches))
        return statements

    def link(statements, continuation):
        # Work backwards so nested branches at the very end of an arm inherit
        # their parent's continuation. An empty body falls through immediately.
        for row, destinations, branches in reversed(statements):
            for arm, body in branches.items():
                destinations[arm] = link(body, continuation)
            if row['op'] not in (*_TABLES, 'end', 'jump', 'branch_choice', 'choice',
                                 'condition', 'grant_item') and 'victory' not in row:
                row.setdefault('next', continuation)
            continuation = row['name']
        return continuation

    program = sequence(definition['steps'], 'steps')
    if not rows:
        raise ValueError('Expected at least one story action')
    link(program, END)
    return rows
