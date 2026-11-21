"""Find/show named mainline events using readable dialogue; no source writes."""
import argparse,json
from pathlib import Path
from character_packages import read_source
from story_chapters import load_chapters
ROOT=Path(__file__).resolve().parents[1]


def preview(source,definition):
    if isinstance(definition,list):return ''.join(row['text'] for row in definition)
    return ''.join(row['text'] if 'text' in row else ''.join(atom.get('text','') for atom in read_source(source,'text_sources/'+row['stream'])['parts']) for row in definition['segments'])


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('command',choices=['search','show'])
    parser.add_argument('--source',type=Path,default=ROOT/'editable_assets');parser.add_argument('--contains',default='');parser.add_argument('--event')
    args=parser.parse_args();project=load_chapters(args.source);document=project.entry
    if hasattr(__import__('sys').stdout,'reconfigure'):__import__('sys').stdout.reconfigure(encoding='utf-8')
    if args.command=='show':
        if args.event not in document['events']:parser.error('Unknown named event')
        print(json.dumps(document['events'][args.event],ensure_ascii=False,indent=2));return
    query=args.contains.casefold()
    for name,event in document['events'].items():
        lines=[]
        for step in event['steps']:
            if step.get('dialogue') in document['dialogues']:
                lines.append((step['name'],step['dialogue'],preview(args.source,document['dialogues'][step['dialogue']])))
        matching=[line for line in lines if query in (name+' '+line[1]+' '+line[2]).casefold()]
        if query in name.casefold() or matching:
            print(name+' ('+str(len(event['steps']))+' steps)')
            for step,dialogue,text in matching[:3]:print('  '+step+' / '+dialogue+': '+text[:100])
    for name,definition in document.get('conversations',{}).items():
        text=preview(args.source,definition)
        if query in (name+' '+text).casefold():print(name+': '+text[:150])
    for alias, profile in document['dialogues'].items():
        if not isinstance(profile, dict):
            continue
        for variant in profile.get('variants', []):
            text=''.join(turn['text'] for turn in variant['turns'])
            if query in (alias+' '+text).casefold():
                print(alias+' / '+variant['mode'])
                print('  '+text[:100])


if __name__=='__main__':main()
