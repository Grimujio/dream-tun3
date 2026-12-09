"""Source inputs used by chapter and scene integration fixtures."""
import copy
from story_chapters import load_chapters


def authored_story(source):
    return load_chapters(source).entry


def append_guest(source):
    chapter = copy.deepcopy(source)
    chapter['characters']['guest'] = 42
    chapter['conditions']['guest present'] = {'all': [{'in_party': 'guest'}, {'in_party': '姜维'}]}
    chapter['scene_actors']['guest'] = {'character': 'guest', 'instance': 'fixture.conditional_guest'}
    event = chapter['events']['天水城会见']
    for role, step in (('cast','步骤004'), ('move','步骤007')):
        row = next(row for row in event['steps'] if row['name'] == step and row['op'] == role)
        row['participants'].append({**row['participants'][0], 'actor':'guest', 'when':'guest present'})
    profile = next(profile for profile in chapter['dialogues'].values()
                   if isinstance(profile, dict) and any(row['mode'] == 'insert' for row in profile.get('variants', [])))
    profile['variants'].append({**profile['variants'][0], 'when':'guest present',
                                'turns':[{'speaker':'客将','text':'客将：维领命。'}]})
    return chapter
