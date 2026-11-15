"""Reusable current-source resources, without original-font rollback views."""
from functools import lru_cache
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from resource_build import source_data,serialize_resources

@lru_cache(maxsize=1)
def _source_base(root):
    files,documents=source_data(Path(root))
    return serialize_resources(files,documents)

def source_base(root):
    return dict(_source_base(str(Path(root).resolve())))

def font_independent_story(value):
    if isinstance(value,dict):
        return {key:font_independent_story(child) for key,child in value.items()}
    if isinstance(value,list):
        if value and all(isinstance(token,dict) and 'type' in token for token in value):
            return [{'type':'character'} if token['type'] in ('glyph','authored_glyph') else token for token in value if token['type']!='font_page']
        return [font_independent_story(child) for child in value]
    return value


def story_content_contract(program):
    result=font_independent_story(program)
    result.pop('compatibility',None);result.pop('schema',None)
    for hook in result.get('hooks',[]):hook.pop('anchor',None)
    return result
