# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generic import cannot inherit SynthyBoy parameter or layout assumptions."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'util/skine_editor'))
import skin_bridge as bridge
import skin_document as document
import skin_layout as layout


class GenericTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def fixture(self, version=1, description='CompleteDescription'):
        tab = {'version':version,'tabName':'Foreign control','fnKeyIndex':0,'fnKeySubIndex':0,
               'qlinkBoundsData':[]}
        definition = {'version':2,'actions':[],'backgroundData':{'version':1,
            'focussed':{'version':1,'colour':'ff000000','image':''},
            'unfocussed':{'version':1,'colour':'ff000000','image':''}},
            'ignoreMousePresses':False,'disableCoarseDataWheel':False,'componentsData':[]}
        if version == 1:
            tab['componentDefinition'] = definition
        else:
            tab.update(componentName='foreignRoot', initialSize='0 0 1280 628', scale=1)
        data = {'pageData':{'version':1,'componentDefinitions':{'version':2,'importFiles':['other.json'],
            'localComponentDefinitions':[]},'replacementStrings':[],
            'info':{'version':1,'type':description},'tabs':[tab]}}
        if description == 'PartialDescription':
            data['pageData']['info']['offset'] = 16
        (self.root/'TUI.json').write_text(json.dumps(data))
        (self.root/'other.json').write_text(json.dumps({'componentDefinitions':{'version':2,'importFiles':[],
            'localComponentDefinitions':[{'key':'foreignRoot','value':definition}]}}))
        return data

    def test_generic_missing_q_and_imports(self):
        self.fixture()
        (self.root/'defs_unused.json').write_text('{}')
        rev = document.revision(self.root)
        with patch.object(document, 'parameters', side_effect=AssertionError('Product parameter map used')), \
             patch.object(document, 'owner_rules', side_effect=AssertionError('Product ownership used')):
            result = bridge.dispatch('inspectGeneric', {'source':str(self.root/'TUI.json')})
        self.assertEqual(result['adapter'], 'generic')
        self.assertFalse(result['installable'])
        self.assertEqual(result['availability'], 'readOnly')
        self.assertFalse(result['qlinksPresent'])
        self.assertEqual(result['definitions'], [{'id':'foreignRoot','source':'other.json'}])
        self.assertEqual({d['code'] for d in result['diagnostics']}, {'qlink.missing'})
        self.assertEqual(document.revision(self.root), rev)

    def test_named_partial_and_missing_dependency(self):
        self.fixture(3, 'PartialDescription')
        result = bridge.dispatch('inspectGeneric', {'source':str(self.root)})
        self.assertEqual(result['screens'][0]['rootType'], 'named')
        self.assertEqual(result['availability'], 'readOnly')
        self.assertIn('source.partial', {d['code'] for d in result['diagnostics']})
        (self.root/'other.json').unlink()
        result = bridge.dispatch('inspectGeneric', {'source':str(self.root)})
        self.assertEqual(result['structure'], 'invalid')
        self.assertIn('definition.missing', {d['code'] for d in result['diagnostics']})

    def test_missing_asset_and_symlink(self):
        data = self.fixture()
        data['pageData']['tabs'][0]['componentDefinition']['backgroundData']['focussed']['image'] = 'missing.png'
        (self.root/'TUI.json').write_text(json.dumps(data))
        result = bridge.dispatch('inspectGeneric', {'source':str(self.root)})
        self.assertIn('asset.missing', {d['code'] for d in result['diagnostics']})
        (self.root/'link.json').symlink_to(self.root/'TUI.json')
        with self.assertRaisesRegex(ValueError, 'Symlink'):
            bridge.dispatch('inspectGeneric', {'source':str(self.root)})

    def test_factory_modular_inspection(self):
        modular = self.root/'modular'
        layout.split(ROOT/'skin', modular)
        native = bridge.dispatch('inspectGeneric', {'source':str(ROOT/'skin')})
        result = bridge.dispatch('inspectGeneric', {'source':str(modular)})
        self.assertEqual(result['screens'], native['screens'])
        self.assertEqual(result['assets'], native['assets'])
        self.assertEqual(result['referenceSchema']['status'], 'valid')
        self.assertFalse(result['installable'])
        with patch.object(document, 'parameters', side_effect=AssertionError('Product map used')), \
             patch.object(document, 'owner_rules', side_effect=AssertionError('Product ownership used')):
            projection = document.project(modular,0,0,generic=True)
            node = next(n for n in projection['nodes'] if n['editable'])
            rect = [int(v) for v in node['localRect']]
            rect[0] += 1
            edited = self.root/'edited-modular'
            document.apply_edits(modular,edited,projection['revision'],0,0,
                [{'op':'setBounds','index':node['topIndex'],'rect':rect}],generic=True)
            compiled = self.root/'compiled'
            document.export_document(edited,compiled,document.revision(edited),'native',generic=True)
            self.assertEqual((compiled/'Q-Links.json').read_bytes(),(ROOT/'skin'/'Q-Links.json').read_bytes())
            restored = document.project(compiled,0,0,generic=True)
            self.assertEqual(next(n['localRect'] for n in restored['nodes'] if n['id'] == node['id']),rect)

    def test_generic_edit_without_q_or_product_metadata(self):
        source = self.root/'foreign'
        source.mkdir()
        original = self.root
        self.root = source
        data = self.fixture()
        self.root = original
        entry = {'version':2,'componentData':{'version':1,'name':'Foreign label','type':'Label',
                 'data':{'version':1,'textStyle':{'version':1,'font':{'version':1,'name':'Roboto','style':'Regular','height':24},
                 'colour':'ffffffff','justification':'horizontallyCentred verticallyCentred','case':'Original'},
                 'type':'Text','handleName':'Data','text':'Original'}},
                 'handle remapping':{'version':1,'map':[{'key':'Data','value':'Parameter 1003'}]},
                 'bounds':{'version':1,'acceptsHWFocus':'No','showWhenDataModelInvalid':'Show','whenVisible':'Always',
                 'boundsType':'Absolute','bounds':'20 30 150 50'}}
        data['pageData']['tabs'][0]['componentDefinition']['componentsData'].append(entry)
        (source/'TUI.json').write_text(json.dumps(data))
        rev = document.revision(source)
        with patch.object(document, 'parameters', side_effect=AssertionError('Product map used')), \
             patch.object(document, 'owner_rules', side_effect=AssertionError('Product ownership used')):
            report = bridge.dispatch('inspectGeneric', {'source':str(source)})
            self.assertEqual(report['referenceSchema']['status'], 'valid', report['referenceSchema'])
            opened = bridge.dispatch('openGeneric', {'source':str(source)})
            self.assertEqual(opened['availability'], 'draftOnly')
            projection = document.project(source,0,0,generic=True)
            self.assertEqual(projection['palette'], {})
            self.assertIsNone(projection['qlinks'])
            self.assertFalse(projection['nodes'][0]['bindings'][0]['editable'])
            out = self.root/'edited'
            document.apply_edits(source,out,rev,0,0,[{'op':'setBounds','index':0,'rect':[25,35,150,50]},
                {'op':'setLabelText','index':0,'text':'New text'},
                {'op':'setLabelColourValue','index':0,'colour':'ffaabbcc'},
                {'op':'setBackgroundColour','colour':'ff123456'}],generic=True)
            self.assertEqual(document.revision(source), rev)
            updated = document.project(out,0,0,generic=True)
            self.assertEqual(updated['nodes'][0]['rect'], [25,35,150,50])
            self.assertEqual(updated['nodes'][0]['data']['text'], 'New text')
            self.assertEqual(updated['nodes'][0]['data']['textStyle']['colour'], 'ffaabbcc')
            self.assertEqual(updated['background']['focussed']['colour'], 'ff123456')
            self.assertEqual(updated['nodes'][0]['bindings'][0]['value'], 'Parameter 1003')
            with self.assertRaisesRegex(ValueError,'metadata'):
                document.apply_edits(source,self.root/'rejected',rev,0,0,[{'op':'setBinding','index':0,'alias':'Data','parameter':0}],generic=True)
            copy = self.root/'copy'
            document.export_document(out,copy,document.revision(out),'native',generic=True)
            self.assertEqual((copy/'TUI.json').read_bytes(),(out/'TUI.json').read_bytes())
            self.assertFalse((copy/'Q-Links.json').exists())
            created = self.root/'new-screen'
            result = bridge.dispatch('createScreens', {'source':str(out),'output':str(created),
                'revision':document.revision(out),'adapter':'generic','screens':[{'name':'Dashboard draft','tab':1,
                    'placements':[{'template':{'tab':0,'screen':0,'index':0},'rect':[10,10,150,50]}],'qlinks':[]}]})
            self.assertFalse(result['installable'])
            self.assertEqual(document.project(created,1,0,generic=True)['nodes'][0]['bindings'][0]['value'], 'Parameter 1003')
            self.assertFalse((created/'Q-Links.json').exists())


if __name__ == '__main__':
    unittest.main()
