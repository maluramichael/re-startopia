"""uv run --no-project python -I tools/test_shots.py"""
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("shots", Path(__file__).with_name("shots.py"))
shots = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shots)


class ReadList(unittest.TestCase):
    LIST = ('# name | caption | test case and picture\n'
            '\n'
            'menu | Main "menu" & more |\n'
            'station | A running station | mission_1_is_won gallery_station\n'
            'hire | Hire "the" aliens | -level "a b" -at 4\n')

    def test_comment_and_empty_lines_are_skipped(self):
        got = shots.read_list(self.LIST)
        self.assertEqual([s[0] for s in got], ["menu", "station", "hire"])

    def test_line_without_arguments_gives_empty_list(self):
        self.assertEqual(shots.read_list(self.LIST)[0][2], [])

    def test_caption_and_arguments(self):
        menu, station, hire = shots.read_list(self.LIST)
        self.assertEqual(menu[1], 'Main "menu" & more')
        self.assertEqual(station[2], ["mission_1_is_won", "gallery_station"])
        self.assertEqual(hire[2], ["-level", "a b", "-at", "4"])

    def test_name_with_path_is_refused(self):
        self.assertRaises(SystemExit, shots.read_list, "../x | bad | case picture\n")


if __name__ == "__main__":
    unittest.main()
