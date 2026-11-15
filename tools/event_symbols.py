"""Named event/step identity and cross-event references shared by source codecs."""
from story_schema import fields,name


class EventSymbols:
    def __init__(self,package,events):
        name(package)
        if not isinstance(events,dict) or not events:raise ValueError('Source has no named events')
        self.package=package;self.events=events;self.steps={};self.entries={}
        for event,definition in events.items():
            name(event);fields(definition,('steps',))
            rows=definition['steps']
            if not isinstance(rows,list) or not rows or len(rows)>4096:raise ValueError('Invalid event step count: '+event)
            labels=[name(row['name']) for row in rows]
            if '$end' in labels or len(set(labels))!=len(labels):raise ValueError('Duplicate/reserved event step: '+event)
            self.steps[event]=set(labels);self.entries[event]=self.key(event,labels[0])

    def key(self,event,step):return self.package+'/'+event+'/'+step

    def target(self,event,value):
        if isinstance(value,dict):
            fields(value,('event',),('step',))
            if value['event'] not in self.entries:raise ValueError('Unknown event: '+str(value['event']))
            return self.target(value['event'],value['step']) if 'step' in value else self.entries[value['event']]
        if value!='$end' and value not in self.steps[event]:raise ValueError('Unknown event step: '+event+'/'+str(value))
        return self.key(event,value)
