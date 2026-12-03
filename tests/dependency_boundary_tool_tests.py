"""The layer boundary guard must reject fixtures that cross a red line."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'tools'/'check_rule_dependencies.py'
sys.path.insert(0, str(ROOT/'tools'))
import check_rule_dependencies as guard  # noqa: E402


def write(root: Path, name: str, text: str = '') -> Path:
    path = root/name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding='utf-8')
    return path


def fixture(root: Path) -> Path:
    """A minimal tree the rule guard can walk without complaint."""
    for name in ('include/tt/audio/music_id.hpp', 'include/tt/characters/catalog.hpp',
                 'include/tt/characters/combat_data.hpp', 'include/tt/battle/command.hpp',
                 'src/characters/catalog.cpp', 'src/characters/progression.cpp',
                 'src/rules/stub.cpp'):
        write(root, name)
    return root


def run_tool(root: Path) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(TOOL), '--source', str(root)],
                          capture_output=True, text=True)


class LayerBoundaryGuardTests(unittest.TestCase):
    def test_repository_passes_every_red_line(self):
        checked, problems = guard.check_layers(ROOT)
        self.assertEqual([], problems)
        self.assertGreater(len(checked), 20)

    def test_render_may_not_reach_the_world_session(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/world/session.hpp')
            write(root, 'src/render/world_view.cpp', '#include "tt/world/session.hpp"\n')
            _, problems = guard.check_layers(root)
            self.assertTrue(any('render' in problem and 'world/session.hpp' in problem
                                for problem in problems), problems)

    def test_render_may_not_reach_platform_or_story(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/platform/keyboard.hpp')
            write(root, 'include/tt/story/dialogue.hpp')
            write(root, 'src/render/scene.cpp', '#include "tt/platform/keyboard.hpp"\n')
            write(root, 'include/tt/render/interface_view.hpp', '#include "tt/story/dialogue.hpp"\n')
            _, problems = guard.check_layers(root)
            self.assertEqual(2, len(problems), problems)
            self.assertTrue(any('platform' in problem for problem in problems), problems)
            self.assertTrue(any('story' in problem for problem in problems), problems)

    def test_audio_may_not_reach_the_upper_layers(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/render/scene.hpp')
            write(root, 'include/tt/ui/menu_model.hpp')
            write(root, 'include/tt/world/session.hpp')
            write(root, 'include/tt/rules/combat.hpp')
            write(root, 'include/tt/battle/session.hpp')
            write(root, 'include/tt/story/dialogue.hpp')
            write(root, 'include/tt/platform/keyboard.hpp')
            write(root, 'src/audio/psg.cpp',
                  '#include "tt/render/scene.hpp"\n#include "tt/ui/menu_model.hpp"\n'
                  '#include "tt/world/session.hpp"\n#include "tt/rules/combat.hpp"\n'
                  '#include "tt/battle/session.hpp"\n#include "tt/story/dialogue.hpp"\n'
                  '#include "tt/platform/keyboard.hpp"\n')
            _, problems = guard.check_layers(root)
            self.assertEqual(7, len(problems), problems)
            for category in ('render', 'ui', 'world', 'rules', 'battle', 'story', 'platform'):
                self.assertTrue(any(category in problem for problem in problems), (category, problems))

    def test_read_only_presentation_models_stay_free_of_render_and_platform(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/render/interface_view.hpp')
            write(root, 'include/tt/platform/keyboard.hpp')
            write(root, 'include/tt/ui/menu_model.hpp', '#include "tt/render/interface_view.hpp"\n')
            write(root, 'include/tt/ui/battle_hud_model.hpp', '#include "tt/platform/keyboard.hpp"\n')
            _, problems = guard.check_layers(root)
            self.assertEqual(2, len(problems), problems)
            self.assertTrue(any('render' in problem for problem in problems), problems)
            self.assertTrue(any('platform' in problem for problem in problems), problems)

    def test_clean_fixture_is_accepted_by_the_command_line(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/render/scene.hpp')
            write(root, 'src/render/scene.cpp', '#include "tt/render/scene.hpp"\n')
            result = run_tool(root)
            self.assertEqual(0, result.returncode, result.stdout+result.stderr)
            self.assertIn('Layer dependency check passed', result.stdout)

    def test_command_line_rejects_a_violating_fixture(self):
        with tempfile.TemporaryDirectory() as name:
            root = fixture(Path(name))
            write(root, 'include/tt/world/session.hpp')
            write(root, 'src/render/world_view.cpp', '#include "tt/world/session.hpp"\n')
            result = run_tool(root)
            self.assertEqual(1, result.returncode, result.stdout+result.stderr)
            self.assertIn('render layer may not depend', result.stderr)


if __name__ == '__main__':
    unittest.main()
