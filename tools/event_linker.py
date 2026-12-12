"""Resolve event references using their declared package, event and step names."""
from event_symbols import EventSymbols
from story_schema import fields


class EventLinker:
    def __init__(self, documents, project=None):
        self.packages={};self.identities={}
        for source in documents:
            try:
                symbols = EventSymbols(source['package'], source['events'], source.get('blocks'))
            except ValueError as error:
                if project is None:
                    raise
                event = str(error).partition('/')[2].partition(':')[0]
                path = project.location(source['package'], 'events', event)
                raise ValueError(f'{path}: {error}') from error
            if symbols.package in self.packages:raise ValueError('Duplicate event package: '+symbols.package)
            self.packages[symbols.package]=symbols
            for event,steps in symbols.steps.items():
                for step in steps|{'$end'}:
                    canonical=symbols.key(event,step);self.identities[canonical]=canonical

    def reference(self, reference):
        """Map and progress references name an entry or a public continuation."""
        parts = reference.split('/') if isinstance(reference, str) else []
        if len(parts) not in (2, 3) or (len(parts) == 3 and parts[2].startswith(('$', '@'))):
            raise ValueError(f'Invalid public event reference: {reference}')
        target = {'event': parts[1]}
        if len(parts) == 3:
            target['step'] = parts[2]
        return self.target(parts[0], '', target)

    def target(self, package, event, value):
        if isinstance(value, dict):
            fields(value, ('event',), ('step', 'package'))
            package = value.get('package', package)
            value = {key: item for key, item in value.items() if key != 'package'}
        if not isinstance(package, str) or package not in self.packages:
            raise ValueError('Unknown event package: ' + str(package))
        return self.packages[package].target(event, value)
