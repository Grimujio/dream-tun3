"""Resolve event references using their declared package, event and step names."""
from event_symbols import EventSymbols
from story_schema import fields


class EventLinker:
    def __init__(self,documents):
        self.packages={};self.identities={}
        for source in documents:
            symbols=EventSymbols(source['package'],source['events'])
            if symbols.package in self.packages:raise ValueError('Duplicate event package: '+symbols.package)
            self.packages[symbols.package]=symbols
            for event,steps in symbols.steps.items():
                for step in steps|{'$end'}:
                    canonical=symbols.key(event,step);self.identities[canonical]=canonical
    def target(self,package,event,value):
        if isinstance(value,dict):
            fields(value,('event',),('step','package'))
            package=value.get('package',package)
            if package not in self.packages:raise ValueError('Unknown event package: '+str(package))
            value={key:item for key,item in value.items() if key!='package'}
        canonical=self.packages[package].target(event,value)
        return self.identities[canonical]


def project_linker(manifest,authored,read):
    return EventLinker([authored]+[read(path) for path in manifest.get('packages',[])])
