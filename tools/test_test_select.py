"""uv run --no-project python -I tools/test_test_select.py"""

import contextlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_select

TESTS = test_select.REPO / "tests"


class Changes(unittest.TestCase):
    def test_every_mapped_test_file_exists(self):
        for _, files in test_select.RULES:
            for name in files:
                self.assertTrue((TESTS / name).is_file(), name)

    def test_bio_brush_and_station_play_select_their_suites(self):
        self.assertEqual(test_select.map_changes({"engine/world/bio_brush.h"}, TESTS),
                         ({"land_test.cpp", "plants_test.cpp"}, False, False))
        self.assertEqual(test_select.map_changes({"app/station_play.cpp"}, TESTS),
                         ({"land_test.cpp", "combat_test.cpp", "tutorial_test.cpp", "roster_test.cpp"}, False, False))

    def test_new_source_and_changed_test_file_both_contribute(self):
        changed = {"engine/world/bar_counter.cpp", "tests/plants_test.cpp"}
        self.assertEqual(test_select.map_changes(changed, TESTS),
                         ({"bar_test.cpp", "plants_test.cpp"}, False, False))

    def test_unknown_file_adds_fast_even_with_a_mapping(self):
        changed = {"engine/world/war.cpp", "app/unknown.cpp"}
        self.assertEqual(test_select.map_changes(changed, TESTS), ({"war_test.cpp"}, True, False))

    def test_clean_worktree_selects_nothing(self):
        self.assertEqual(test_select.map_changes(set(), TESTS), (set(), False, False))

    def test_tool_change_only_prints_tool_tests(self):
        with mock.patch.dict(test_select.os.environ, GITHUB_ACTIONS="false"), \
                mock.patch.object(test_select, "changed_files", return_value={"tools/progress.py"}), \
                mock.patch.object(test_select, "print_command") as output, \
                mock.patch.object(subprocess, "check_output") as run:
            self.assertEqual(test_select.main([]), 0)
        run.assert_not_called()
        output.assert_any_call(["uv", "run", "--no-project", "python", "-I", "tools/test_progress.py"])
        self.assertNotIn(mock.call(["uv", "run", "--no-project", "python", "-I", "tools/test_select.py"]),
                         output.call_args_list)

    def test_ci_tool_discovery_needs_no_game_build(self):
        executable = mock.Mock(spec=Path)
        executable.is_file.return_value = False
        with mock.patch.dict(test_select.os.environ, GITHUB_ACTIONS="true"), \
                mock.patch.object(test_select, "executable_path", return_value=executable), \
                mock.patch.object(test_select, "changed_files") as changes:
            self.assertEqual(test_select.main([]), 0)
        changes.assert_not_called()

    def test_changed_files_include_branch_index_worktree_and_untracked(self):
        outputs = [b"a.cpp\0", b"b.cpp\0a.cpp\0", b"c.cpp\0", b"tools/with spaces.py\0"]
        with mock.patch.object(subprocess, "check_output", side_effect=outputs) as git:
            self.assertEqual(test_select.changed_files(), {"a.cpp", "b.cpp", "c.cpp", "tools/with spaces.py"})
        commands = [call.args[0] for call in git.call_args_list]
        self.assertIn("origin/master...HEAD", commands[0])
        self.assertIn("--cached", commands[1])
        self.assertEqual(commands[2][1], "diff")
        self.assertIn("--exclude-standard", commands[3])


class Cases(unittest.TestCase):
    def test_sources_select_both_macros_and_only_registered_cases(self):
        cases = ["plants_in_the_picture", "land_like_the_original", "unrelated"]
        self.assertEqual(test_select.select_cases(cases, {"land_test.cpp", "plants_test.cpp"}, False, None),
                         cases[:2])
        self.assertEqual(test_select.select_cases(cases, {"setup_test.cpp"}, False, None), [])

    def test_fast_excludes_slow_unless_selected_by_file(self):
        cases = ["unrelated", "slow_case", "land_like_the_original"]
        with mock.patch.object(test_select, "SLOW", {"slow_case", "land_like_the_original"}):
            self.assertEqual(test_select.select_cases(cases, set(), True, None), ["unrelated"])
            self.assertEqual(test_select.select_cases(cases, {"land_test.cpp"}, True, None), [cases[0], cases[2]])

    def test_mission_print_selects_only_exact_mission(self):
        cases = "mission_6_is_won\nautopilot_wins_mission_6\nautopilot_wins_mission_10\nmission_60_is_won\n"
        with mock.patch.object(subprocess, "check_output", return_value=cases), \
                mock.patch.object(test_select, "game_folder", return_value=Path("game")), \
                mock.patch.object(test_select, "print_command") as output, \
                mock.patch.object(subprocess, "run") as run:
            self.assertEqual(test_select.main(["--mission", "6", "--print"]), 0)
        run.assert_not_called()
        self.assertEqual([call.args[0][2] for call in output.call_args_list],
                         ["=mission_6_is_won", "=autopilot_wins_mission_6"])

    def test_full_runs_once_without_a_filter_or_listing(self):
        with mock.patch.object(test_select, "game_folder", return_value=Path("game")), \
                mock.patch.object(subprocess, "check_output") as listing, \
                mock.patch.object(test_select, "run_commands", return_value=0) as run:
            self.assertEqual(test_select.main(["--tier", "full"]), 0)
        listing.assert_not_called()
        run.assert_called_once_with([[str(test_select.executable_path()), "game"]], False)

    def test_commands_run_in_order_and_return_the_worst_exit_code(self):
        commands = [["startopia_test", "game", f"={name}"] for name in ("first", "second", "third")]
        results = [subprocess.CompletedProcess(command, code) for command, code in zip(commands, [2, 0, 1])]
        with mock.patch.object(test_select, "print_command"), \
                mock.patch.object(subprocess, "run", side_effect=results) as run:
            self.assertEqual(test_select.run_commands(commands, False), 2)
        self.assertEqual([call.args[0] for call in run.call_args_list], commands)


class Parallel(unittest.TestCase):
    def test_a_case_reads_its_failures_skip_and_progress(self):
        output = "== a\nok   one\nFAIL two\nFAIL three\n     Fortschritt doors: 3 von 7\n     1.0 s\n"
        outcome = test_select.read_outcome("a", 1.0, 1, output)
        self.assertEqual((outcome.failures, outcome.skipped, outcome.progress), (2, False, {"doors": [3, 7]}))
        skipped = test_select.read_outcome("b", 0.1, 0, "== b (übersprungen, braucht Spieldaten)\n")
        self.assertEqual((skipped.failures, skipped.skipped), (0, True))

    def test_a_crash_without_fail_line_is_a_failure(self):
        self.assertEqual(test_select.read_outcome("a", 1.0, 0xC0000005, "== a\n").failures, 1)
        self.assertEqual(test_select.read_outcome("a", 1.0, 124, "== a\nFAIL Zeitgrenze\n").failures, 1)

    def test_results_keep_the_order_of_the_program_and_the_later_progress(self):
        outcomes = [test_select.read_outcome("first", 1, 0, "     Fortschritt k: 1 von 9\n"),
                    test_select.read_outcome("skipped", 0, 0, "== skipped (übersprungen, braucht Spieldaten)\n"),
                    test_select.read_outcome("second", 1, 1, "FAIL x\n     Fortschritt k: 2 von 9\n")]
        self.assertEqual(test_select.results_json(outcomes),
                         {"failures": 1, "cases": {"first": True, "second": False}, "skipped": ["skipped"],
                          "progress": {"k": [2, 9]}})
        self.assertEqual(list(test_select.results_json(outcomes)["cases"]), ["first", "second"])

    def test_the_longest_and_the_unknown_cases_start_first(self):
        self.assertEqual(test_select.longest_first(["short", "new", "long"], {"short": 1.0, "long": 90.0}),
                         ["new", "long", "short"])

    def run_parallel(self, codes: dict[str, int], record: bool) -> tuple[int, Path, list[list[str]]]:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)  # not enterContext: that needs Python 3.11, and CI takes the runner's python
        folder = Path(temp.name)
        program = folder / "startopia_test.exe"
        program.write_bytes(b"")
        lines = {"passes": "== passes\nok   x\n", "fails": "== fails\nFAIL x\n",
                 "skipped": "== skipped (übersprungen, braucht Spieldaten)\n"}
        with mock.patch.object(test_select, "limit_this_process"), \
                mock.patch.object(test_select, "run_case",
                                  side_effect=lambda command: (codes[command[2][1:]], lines[command[2][1:]])) as run, \
                contextlib.redirect_stdout(io.StringIO()):
            code = test_select.run_parallel(program, Path("game"), list(codes), 2, record)
        return code, folder, [call.args[0] for call in run.call_args_list]

    def test_a_failed_case_fails_the_run_and_the_results(self):
        code, folder, commands = self.run_parallel({"passes": 0, "fails": 1, "skipped": 0}, record=True)
        self.assertEqual(code, 1)
        self.assertEqual(sorted(command[2] for command in commands), ["=fails", "=passes", "=skipped"])
        workers = {Path(command[0]).parent for command in commands}
        self.assertTrue(workers <= {folder / "test-workers" / "0", folder / "test-workers" / "1"}, workers)
        self.assertTrue(all(command[1] == "game" for command in commands))
        results = json.loads((folder / "test-results.json").read_text(encoding="utf-8"))
        self.assertEqual(results, {"failures": 1, "cases": {"passes": True, "fails": False}, "skipped": ["skipped"],
                                   "progress": {}})
        self.assertEqual(set(json.loads((folder / "test-times.json").read_text(encoding="utf-8"))),
                         {"passes", "fails"})

    def test_a_green_run_passes_and_a_selection_writes_no_results(self):
        code, folder, _ = self.run_parallel({"passes": 0, "skipped": 0}, record=False)
        self.assertEqual(code, 0)
        self.assertFalse((folder / "test-results.json").exists())

    def test_jobs_hand_the_cases_and_the_exit_code_of_the_parallel_run(self):
        listing = "slow\nfast\n"
        with mock.patch.object(test_select, "game_folder", return_value=Path("game")), \
                mock.patch.object(test_select, "SLOW", {"slow"}), \
                mock.patch.object(subprocess, "check_output", return_value=listing), \
                mock.patch.object(test_select, "run_parallel", return_value=1) as run:
            self.assertEqual(test_select.main(["--tier", "full", "--jobs", "4"]), 1)
            self.assertEqual(test_select.main(["--tier", "fast", "--jobs", "2"]), 1)
        program = test_select.executable_path()
        self.assertEqual(run.call_args_list, [mock.call(program, Path("game"), ["slow", "fast"], 4, record=True),
                                              mock.call(program, Path("game"), ["fast"], 2, record=False)])


class RealCase(unittest.TestCase):
    """run_case with a real child process: its exit code and its output must reach read_outcome."""

    def run_child(self, code: str) -> test_select.Outcome:
        exit_code, output = test_select.run_case([sys.executable, "-c", code])
        return test_select.read_outcome("child", 0.1, exit_code, output)

    def test_the_exit_code_of_the_child_gets_through(self):
        outcome = self.run_child("import sys; print('== child'); sys.exit(3)")
        self.assertEqual((outcome.code, outcome.failures, outcome.output), (3, 1, "== child\n"))

    def test_the_fail_lines_of_the_child_get_through(self):
        outcome = self.run_child("import sys; print('FAIL one'); print('FAIL two'); sys.exit(1)")
        self.assertEqual((outcome.code, outcome.failures), (1, 2))

    def test_a_child_that_dies_without_output_is_a_failure(self):
        # 0xC0000005 is the exit code of a crash on Windows; elsewhere only its lowest byte arrives.
        outcome = self.run_child("import os; os._exit(-1073741819)")
        self.assertEqual((outcome.code, outcome.failures, outcome.output),
                         (0xC0000005 if sys.platform == "win32" else 5, 1, ""))


if __name__ == "__main__":
    unittest.main()
