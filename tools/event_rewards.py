"""Readable reward declarations shared by mainline and independent tasks."""
from story_schema import fields,name,number


def encode_reward(row):
    fields(row,('kind','id'))
    kind=row['kind']
    if kind not in ('item','tactic','cash','key'):raise ValueError('Unknown reward kind: '+str(kind))
    maximum={'item':4095,'tactic':255,'cash':4095,'key':9}[kind]
    identity=number(row['id'],maximum,0 if kind=='cash' else 1)
    return {'item':0x1000,'tactic':0x2000,'cash':0x4000,'key':0x8000}[kind]|identity


def validate_item(identity,inventory):
    definitions=inventory.get('item_definitions')
    if not isinstance(definitions,dict):raise ValueError('Missing item definition directory')
    number(identity,65535,1)
    if str(identity) not in definitions:raise ValueError('Unregistered reward item')


def validate_rewards(source,inventory):
    for identity in source.get('items',{}).values():validate_item(identity,inventory)
    rewards=source.get('rewards',{})
    if not isinstance(rewards,dict):raise ValueError('Expected reward declarations')
    for alias,row in rewards.items():
        name(alias);encode_reward(row)
        if row['kind']=='item':
            validate_item(row['id'],inventory)
        elif row['kind']=='cash':number(row['id'],len(inventory['cash_rewards'])-1)
        elif row['kind']=='tactic':number(row['id'],len(inventory['tactic_names'])-1,1)


def reward_argument(source,alias,backup=False):
    if alias not in source.get('rewards',{}):raise ValueError('Unknown reward: '+str(alias))
    row=source['rewards'][alias]
    if backup and row['kind']!='tactic':raise ValueError('Remembered formation rewards must be tactics')
    return encode_reward(row)
