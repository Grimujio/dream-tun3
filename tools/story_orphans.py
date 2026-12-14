"""Reject orphaned story events that no entry and no reference can reach.

A story event is reachable when it owns a map entry (`tiles`) or when another
declaration points at it. An event that only ends the program and is reachable
from nowhere is dead weight in the compiled graph; the mainline compiler
refuses to build such an event.
"""
from event_symbols import EventSymbols


def _strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for item in value.values():
            yield from _strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from _strings(item)


def referenced_events(events, sources):
    """Collect the event names that the given declarations point at.

    A declaration references an event either by its bare name (dialogue groups
    and inline jumps) or by a package qualified path such as `主线/事件名`.
    """
    referenced = set()
    for source in sources:
        for text in _strings(source):
            if text in events:
                referenced.add(text)
            parts = text.split('/')
            if len(parts) >= 2 and parts[1] in events:
                referenced.add(parts[1])
    return referenced


def orphan_events(project, sources):
    """Return the `(package, event)` pairs that are pure end events without a way in."""
    orphans = []
    for package, namespace in project.namespaces.items():
        events = namespace['events']
        if not events:
            continue
        symbols = EventSymbols(package, events, namespace.get('blocks'))
        referenced = referenced_events(set(events), sources)
        for event, definition in events.items():
            if 'tiles' in definition or event in referenced:
                continue
            rows = symbols.programs[event]
            if len(rows) == 1 and rows[0].get('op') == 'end':
                orphans.append((package, event))
    return orphans


def reject_orphan_events(project, sources):
    """Raise when a pure end event can be reached from nowhere."""
    for package, event in orphan_events(project, sources):
        path = project.location(package, 'events', event)
        raise ValueError(f'{path}: orphaned end event has no map entry and no reference')

