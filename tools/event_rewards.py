"""Readable reward declarations shared by mainline and independent tasks."""
from story_schema import fields,name,number

REWARD_FIELDS={'item':('kind','id'),'tactic':('kind','id'),'key':('kind','id'),'cash':('kind','amount')}


def encode_reward(row):
    if not isinstance(row,dict) or row.get('kind') not in REWARD_FIELDS:raise ValueError('Reward declaration needs a known kind')
    kind=row['kind']
    fields(row,REWARD_FIELDS[kind])
    if kind=='cash':return {'kind':'cash','amount':number(row['amount'],0xFFFF_FFFF_FFFF_FFFF,1)}
    return {'kind':kind,'id':number(row['id'],{'item':65535,'tactic':0xFFFF_FFFF,'key':9}[kind],1)}


def item_ids(items_doc):
    rows = items_doc.get('items') if isinstance(items_doc, dict) else None
    if not isinstance(rows, list):
        raise ValueError('Missing item definition directory')
    return {row['id'] for row in rows}


def validate_item(identity, items_doc):
    known = item_ids(items_doc)
    number(identity, 65535, 1)
    if identity not in known:
        raise ValueError('Unregistered reward item')


def validate_rewards(source, inventory, items_doc, skills_doc):
    for identity in source.get('items', {}).values():
        validate_item(identity, items_doc)
    learnable_tactics = {row['id'] for row in skills_doc['skills'] if row.get('learnable')}
    rewards = source.get('rewards', {})
    if not isinstance(rewards, dict):
        raise ValueError('Expected reward declarations')
    for alias, row in rewards.items():
        name(alias)
        if not isinstance(row, dict):
            raise ValueError('Reward declaration must be an object')
        if row.get('kind') == 'item':
            validate_item(row.get('id'), items_doc)
        elif row.get('kind') == 'tactic':
            tid = number(row.get('id'), 0xFFFF_FFFF, 1)
            if tid not in learnable_tactics:
                raise ValueError('Unregistered or non-learnable reward tactic')
        encode_reward(row)


def reward_argument(source,alias,backup=False):
    if alias not in source.get('rewards',{}):raise ValueError('Unknown reward: '+str(alias))
    row=source['rewards'][alias]
    if backup and row['kind']!='tactic':raise ValueError('Remembered formation rewards must be tactics')
    return encode_reward(row)
