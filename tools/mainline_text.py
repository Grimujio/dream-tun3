"""Compile named plain text while preserving dialogue callbacks."""
import copy
from story_schema import fields
from dialogue_tokens import compile_tokens


def compile_segment(row,original,bank):
    fields(row,('text',))
    result=copy.deepcopy(original);result['tokens']=compile_tokens(row['text'],bank,'mainline dialogue')
    return result
