// The mission script: missions/NN/mishNN.txt with its includes, as blocks "if conditions then commands end"
// (docs/engine/missions.md, "Mission script"). This is the text only, read and checked; world/mission_run plays it.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "world/sandbox.h"

namespace startopia {

using Words = std::vector<std::string>;

// Blank separated, quotes removed, ";" starts a comment. ( ) = < > + - * / stand for themselves.
Words script_words(const std::string& line);

// Scripts and trader lists call five rooms by their names in the exe's room table (0x785F89): one_star_hotel,
// general_store and music_shop. The engine's name for them, also in front of "_count"; any other word as it is.
std::string engine_name(const std::string& word);
// The engine's name of a ware in a trader's list.
std::string listed_name(std::string ware);
// The word in ASCII lower case: scripts are read and matched in it.
std::string lower(std::string s);
// Only digits: a count or a number word of a script.
bool number_word(const std::string& s);
// The key of a room or piece in interface.txt: its script name without the underscores.
std::string text_key(std::string type);

struct ScriptBlock {
    std::string label;              // lower case with the colon, empty if it has none
    std::vector<Words> conditions;  // all of them have to hold; none: it runs at once
    std::vector<Words> commands;
};

// Blocks of a file below the game folder, includes in their place; "{file|OPT_X=n}" only if the option is n (one that
// is not named is 0). Throws if a file is missing or a block is unclosed.
std::vector<ScriptBlock> load_script(const std::string& game_dir, const std::string& file,
                                     const ScriptOptions& options = {});
// player: 1 the human's "mishNN.txt", 2 and up a computer administrator's "mishNN-<player>.txt".
std::vector<ScriptBlock> load_mission_script(const std::string& game_dir, int mission,
                                             const ScriptOptions& options = {}, int player = 1);

// An expression of a condition or of "set x (...)", parsed once.
struct Term {
    enum class Kind { kNumber, kValue, kAdd, kSub, kMul, kDiv, kMod, kEqual, kNotEqual, kLess, kGreater };
    Kind kind = Kind::kNumber;
    int number = 0;
    // kValue: the name and its arguments in lower case: {"port_count"}, {"array", "ownsubdeck", "1"},
    // {"cargoexists", "hard_plan_crate", "port"}, {"peepstat", "race", "grey", ..., "roger"}.
    Words value;
    std::unique_ptr<Term> left, right;
};

// The whole of words from `from` on. A line that begins with a comparison is unary as in the original: "= x" and
// "!= x" compare x with 0, "> n" and "< n" the turn with n. Throws on anything it does not know.
std::unique_ptr<Term> parse_term(const Words& words, size_t from = 0);

}  // namespace startopia
