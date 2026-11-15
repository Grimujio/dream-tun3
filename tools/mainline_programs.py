"""Compile conditional scene decoration against named mainline steps, not addresses."""
import copy,hashlib,json
from character_packages import read_source,encode,output_name,source_file
from story_schema import fields,name,number
from story_compiler import compile_program,validate_composition,runtime_story_document


def compile_programs(authored,graph):
    declarations=authored.get('programs',[])
    if not isinstance(declarations,list):raise ValueError('Mainline programs must be a list')
    outputs={};programs=[];rows=[];seen={'story_programs.json'}
    def put(path,value):
        path=output_name(path)
        if path.casefold() in seen:raise ValueError('Duplicate mainline program output: '+path)
        seen.add(path.casefold());outputs[path]=encode(value)
        return path
    for declaration in declarations:
        fields(declaration,('source','story_output','font_output'),('identity',))
        source=declaration['source'];key=name(source['program']);owner=declaration.get('identity',key)
        program,glyphs_added=compile_program(source,authored,graph,owner)
        pack={'schema':1,'glyphs':glyphs_added}
        programs.append(program)
        rows.append({'program':key,'story_file':put(declaration['story_output'],runtime_story_document(program)),'font_file':put(declaration['font_output'],pack)})
    validate_composition(programs,character_ids=set(authored['characters'].values()))
    return outputs,rows,programs


def assemble_story_graph(graph,programs):
    result=copy.deepcopy(graph)
    if any('scene_actions' in node for node in result['nodes'].values()):raise ValueError('Story actions already assembled')
    for program in validate_composition(programs):
        for action in program['scene_actions']:
            target=action['target']
            if target not in result['nodes']:raise ValueError('Unknown story event target: '+target)
            result['nodes'][target].setdefault('scene_actions',[]).append({
                'program':program['program'],**{key:copy.deepcopy(value) for key,value in action.items() if key!='target'}})
    return result


def compile_mainline_programs(source,files):
    manifest_path=source/'story/campaign.json'
    if not manifest_path.exists():return {},{}
    manifest=read_source(source,'story/campaign.json')
    if 'mainline' not in manifest:return {},{}
    authored=read_source(source,manifest['mainline'])
    if not authored.get('programs'):return {},{}
    inputs={}
    def read(path):
        inputs[path]=hashlib.sha256(source_file(source,path).read_bytes()).hexdigest()
        return read_source(source,path)
    read('story/campaign.json');read(manifest['mainline'])
    graph=json.loads(files['original_events.json'])
    outputs,rows,programs=compile_programs(authored,graph)
    registry=json.loads(files['character_packages.json'])
    validate_composition(programs,character_ids={row['id'] for row in registry['characters']})
    outputs['story_programs.json']=encode({'schema':1,'programs':rows,'source_dependencies':inputs})
    occupied={path.casefold() for path in files}
    for path in outputs:
        if path.casefold() in occupied:raise ValueError('Duplicate compiled story output: '+path)
    return outputs,{'original_events.json':encode(assemble_story_graph(graph,programs))}
