"""Reject malformed conditional placement predicates before producing resources."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from event_operations import compile_condition


class ConditionalNpcSourceTests(unittest.TestCase):
    def test_invalid_reference_type_bounds_and_recursion(self):
        source={'characters':{'hero':8},'items':{'medicine':45},'state':{'gate':0},
                'conditions':{'cycle':'cycle'}}
        deep=True
        for _ in range(10):deep={'not':deep}
        invalid=[0,[],{},'missing','cycle',{'owned':'missing'},{'active':8},
                 {'in_party':None},{'state':{'name':'missing','equals':0}},
                 {'state':{'name':'gate','equals':65536}},
                 {'state':{'name':'gate','equals':True}},
                 {'item':{'name':'missing','at_least':1}},
                 {'item':{'name':'medicine','at_least':0}},
                 {'item':{'name':'medicine','at_least':True}},
                 {'all':[]},{'any':[]},{'all':[True]*17},
                 {'in_party':'hero','active':'hero'},deep]
        for query in invalid:
            with self.subTest(query=query),self.assertRaises(ValueError):
                compile_condition(source,'fixture',query)

    def test_legal_depth_and_compound_predicate(self):
        source={'characters':{'hero':8},'items':{'medicine':45},'state':{'gate':0}}
        query=True
        for _ in range(8):query={'not':query}
        self.assertEqual(compile_condition(source,'fixture',query),query)
        self.assertEqual(compile_condition(source,'fixture',{'all':[
            {'in_party':'hero'},{'item':{'name':'medicine','at_least':1}},
            {'state':{'name':'gate','equals':1}}]}),{'all':[
                {'in_party':8},{'item':{'id':45,'at_least':1}},
                {'state':{'name':'fixture/gate','equals':1}}]})
