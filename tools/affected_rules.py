"""Table and settings of tools/affected.py for re-startopia. The engine is a copy of re-playbook
templates/tools/affected.py; this file is the project's own. The links of RULES come from searching the tests for the
paths they open (STARTOPIA_SOURCE, the programs they start)."""
from pathlib import Path

EVERYTHING = "*"

SOURCES = r"(engine|app|launcher|setup|tests)/.+\.(cpp|h)$"  # the C++ read for the include graph
INCLUDE_DIRS = ("engine", "app", "launcher", "setup", "")  # after the folder of the including file
TESTS = r"tests/[^/]+\.cpp$"  # the test sources, each with its cases
CASE = r"^(?:RE_TEST|RE_TEST_DATA|RE_TEST_NEEDS)\((\w+)\)"  # a case and its name
# Test sources that start a program (STARTOPIA_APP, _LAUNCHER, _SETUP of tests/CMakeLists.txt) need all its code. The
# launcher and the setup start the game in turn.
STARTS = {
    r"tests/(app|internal_menu|report)_test\.cpp$": ("app/main.cpp",),
    r"tests/launcher_test\.cpp$": ("launcher/main.cpp", "app/main.cpp"),
    r"tests/setup_test\.cpp$": ("setup/setup.cpp", "app/main.cpp"),
}
# Reads every file below engine/, app/, launcher/ and setup/ as text (no machine code of the original), needs no game
# data and costs a second in the process of all cases without game data.
SMOKE = (r"^report_no_original_content$",)

# The normal build of the project, so --run finds what the work before it has built.
PROGRAM = {"win32": ".local/bin/startopia_test.exe", "darwin": ".local/bin-mac/startopia_test",
           "linux": ".local/bin-linux/startopia_test"}
BUILD = {"win32": [["uv", "run", "--no-project", "python", "-I", "tools/build.py", "--no-test"]],
         "darwin": [["sh", "tools/build-mac.sh"]], "linux": [["sh", "tools/build-linux.sh"]]}
# The test frame keeps its temp folder beside the program, and cases use folders and saves of fixed names there and
# beside it (tools/test_select.py does the same): each case at once runs the program in a folder of its own. The other
# programs are started where the build puts them (STARTOPIA_APP), so they need not lie beside it.
SLOT_FILES = ()
# --record, Windows only: a Release build of its own with a linker map, which tells what each case ran.
RECORD_DIR = ".local/build-record"
RECORD_PROGRAM = f"{RECORD_DIR}/bin/Release/startopia_test.exe"
RECORD_BUILD = [["cmake", "-S", ".", "-B", RECORD_DIR, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
                 "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /MAP /OPT:REF /OPT:NOICF",
                 f"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY={Path(__file__).resolve().parent.parent.as_posix()}/{RECORD_DIR}/bin"],
                ["cmake", "--build", RECORD_DIR, "--config", "Release", "--target", "startopia_test", "--", "/nologo",
                 "/v:minimal", "/m:4", "/p:XPDeprecationWarning=false"]]
CACHE = {"win32": ".local/build/CMakeCache.txt", "darwin": ".local/build-mac/CMakeCache.txt",
         "linux": ".local/build-linux/CMakeCache.txt"}
GAME = ".local/game"  # in the main work tree, read only
GAME_FILE = "app/startopia.exe"  # as re_test_main in tests/CMakeLists.txt
ENV = {"STARTOPIA_BACKGROUND": "1"}
CASE_TIMEOUT_S = 1900  # the frame ends a case after 1800 s itself and says so

# (pattern at the start of the path, tests, reason); the first match wins. Tests: EVERYTHING, or a tuple of test
# sources and patterns of case names, or a function (root, match) giving one. A C++ source also selects by the record
# or the include graph. Every file below engine/, app/, launcher/ and setup/ also reaches SMOKE.
RULES = (
    (r"LICENSE$|NOTICE$", ("tests/setup_test.cpp",), "carried by the setup, which the test compares"),
    (r"(docs|progress)/|[^/]+\.md$|\.github/|\.githooks/|\.clang-format$|(.*/)?\.clang-tidy$|\.editorconfig$|"
     r"\.gitignore$|\.recomp\.json$", (), "documentation and settings of the checks"),
    (r"(.*/)?CMakeLists\.txt$|cmake/|\.gitattributes$", EVERYTHING, "build system"),
    (r"tools/(affected|affected_rules|build|machine|check_names)\.py$|tools/build-(mac|linux)\.sh$", EVERYTHING,
     "builds or runs the tests"),
    (r"tools/", (), "tool, its own tests are tools/test_*.py"),
    (r"engine/menu/front_end\.cpp$", (r"^languages_lack_no_text$",), "read as text by the test"),
    (r"app/options\.cpp$", (r"^launcher_has_a_control_for_every_switch_and_setting$",), "read as text by the test"),
    (r"tests/bink_reference\.txt$", ("tests/bink_test.cpp",), "read by the test"),
    (r"launcher/art/", ("tests/launcher_test.cpp",), "picture built into the launcher"),
    (r"setup/setup\.(rc|manifest)$", ("tests/setup_test.cpp",), "resources of the setup, which the test runs"),
    (r"(app|launcher)/[^/]+\.(rc|ico)$", (), "icon of the Windows programs, no test reads it"),
    (r"setup/portable-readme\.txt$", (), "packed into the portable zip by tools/build.py, no test reads it"),
)
