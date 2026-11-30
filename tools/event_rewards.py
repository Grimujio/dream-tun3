"""Readable reward declarations shared by mainline and independent tasks."""
from story_schema import fields,name,number


def encode_reward(row):
    if not isinstance(row,dict) or 'kind' not in row:raise ValueError('Reward declaration needs a kind and identity')
    kind=row['kind']
    fields(row,('kind','id','amount') if kind=='cash' else ('kind','id'))
    if kind not in ('item','tactic','cash','key'):raise ValueError('Unknown reward kind: '+str(kind))
    maximum={'item':65535,'tactic':255,'cash':4095,'key':9}[kind]
    identity=number(row['id'],maximum,0 if kind=='cash' else 1)
    result={'kind':kind,'id':identity}
    if kind=='cash':
        if 'amount' not in row:raise ValueError('Cash reward amount was not resolved')
        result['amount']=number(row['amount'],9999999)
    return result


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
        fields(row, ('kind', 'id'), ('amount',))
        if row['kind'] == 'item':
            validate_item(row['id'], items_doc)
        elif row['kind'] == 'cash':
            if 'cash_rewards' in inventory:
                identity = number(row['id'], len(inventory['cash_rewards']) - 1)
                row['amount'] = inventory['cash_rewards'][identity]
            else:
                number(row['amount'], 9999999)
        elif row['kind'] == 'tactic':
            tid = number(row['id'], 255, 1)
            if tid not in learnable_tactics:
                raise ValueError('Unregistered or non-learnable reward tactic')
        encode_reward(row)


def reward_argument(source,alias,backup=False):
    if alias not in source.get('rewards',{}):raise ValueError('Unknown reward: '+str(alias))
    row=source['rewards'][alias]
    if backup and row['kind']!='tactic':raise ValueError('Remembered formation rewards must be tactics')
    return encode_reward(row)
