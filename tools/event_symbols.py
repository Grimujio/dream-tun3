"""Resolve public event entries and explicit labels, hiding generated addresses."""
from story_schema import fields
from story_script import Address, END, lower_event, symbol, validate_blocks


class EventSymbols:
    def __init__(self, package, events, blocks=None):
        self.package = symbol(package)
        if not isinstance(events, dict) or not events:
            raise ValueError('Source has no named events')
        self.programs = {}
        self.steps = {}
        self.entries = {}
        self.inline = {}
        blocks = {} if blocks is None else blocks
        validate_blocks(blocks)
        for event, definition in events.items():
            try:
                symbol(event)
                rows = lower_event(definition, blocks)
                self.programs[event] = rows
                self.steps[event] = {row['name'] for row in rows}
                self.entries[event] = self.key(event, rows[0]['name'])
                for row in rows:
                    if row['op'] in ('dialogue', 'choice') and 'dialogue' in row:
                        dialogue = row['dialogue']
                        if isinstance(dialogue, str):
                            symbol(dialogue)
                        else:
                            alias = f"@{event}/{row['name']}"
                            self.inline[alias] = dialogue
                            row['dialogue'] = alias
            except (KeyError, TypeError, ValueError) as error:
                raise ValueError(f'{package}/{event}: {error}') from error

    def key(self, event, step):
        base = f'{self.package}/{event}'
        return base if step == '@0' else f'{base}/{step}'

    @staticmethod
    def successor(rows, index):
        return rows[index].get('next', rows[index+1]['name'] if index + 1 < len(rows) else END)

    def target(self, event, value):
        if isinstance(value, dict):
            fields(value, ('event',), ('step',))
            event = value['event']
            if not isinstance(event, str) or event not in self.entries:
                raise ValueError('Unknown event: ' + str(event))
            if 'step' not in value:
                return self.entries[event]
            value = value['step']
        if (not isinstance(value, str) or event not in self.steps
                or (value.startswith(('@', '$')) and not isinstance(value, Address))
                or (value != '$end' and value not in self.steps[event])):
            raise ValueError(f'Unknown event step: {event}/{value}')
        return self.key(event, value)
