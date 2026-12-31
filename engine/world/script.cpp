#include "world/script.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <stdexcept>

#include "core/bytes.h"

namespace startopia {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool number_word(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

namespace {

struct Line {
    std::string file, text;
};

// The lines of a file without its comments, each include replaced by what it names: one inside a block adds commands
// to it, one between blocks adds blocks.
void read_lines(const std::string& game_dir, const std::string& file, const ScriptOptions& options,
                std::vector<Line>& out, int depth) {
    if (depth > 4) throw std::runtime_error("mission scripts include each other: " + file);
    const Bytes bytes = read_file(game_dir + "/" + file);
    const std::string text(bytes.begin(), bytes.end());
    bool commented = false;  // inside "/* ... */", which spans whole blocks (mission 3)
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t first_char = line.find_first_not_of(" \t\r");
        if (first_char == std::string::npos || line[first_char] == ';') continue;
        line.erase(0, first_char);
        if (commented || line.rfind("/*", 0) == 0) {
            commented = line.find("*/") == std::string::npos;
            continue;
        }
        const size_t close = line.find('}');
        if (line[0] != '{' || close == std::string::npos) {
            out.push_back({file, line});
            continue;
        }
        std::string included = line.substr(1, close - 1);
        const size_t bar = included.find('|');
        if (bar != std::string::npos) {
            const size_t is = included.find('=', bar);
            if (is == std::string::npos) throw std::runtime_error("unreadable include in " + file + ": " + line);
            const auto found = options.find(lower(included.substr(bar + 1, is - bar - 1)));
            if ((found == options.end() ? 0 : found->second) != std::stoi(included.substr(is + 1))) continue;
            included.resize(bar);
        }
        std::replace(included.begin(), included.end(), '\\', '/');
        read_lines(game_dir, included, options, out, depth + 1);
    }
}

void read_blocks(const std::string& game_dir, const std::string& file, const ScriptOptions& options,
                 std::vector<ScriptBlock>& out) {
    std::vector<Line> lines;
    read_lines(game_dir, file, options, lines, 0);
    enum class In { kNothing, kConditions, kCommands } in = In::kNothing;
    std::string label;
    for (const Line& line : lines) {
        Words w = script_words(line.text);
        if (w.empty()) continue;
        for (std::string& word : w) word = engine_name(word);
        if (w[0][0] == ':') {
            label = lower(w[0]);
            // ":loop 370" is written with a blank.
            if (w.size() > 1) label += w[1];
            continue;
        }
        const std::string first = lower(w[0]);
        if (first == "if" && in == In::kNothing) {
            out.push_back({label, {}, {}});
            label.clear();
            in = In::kConditions;
        } else if (first == "then" && in == In::kConditions) {
            in = In::kCommands;
        } else if (first == "end" && in == In::kCommands) {
            in = In::kNothing;
        } else if (in == In::kConditions) {
            out.back().conditions.push_back(w);
        } else if (in == In::kCommands) {
            out.back().commands.push_back(w);
        } else {
            throw std::runtime_error("outside of a block in " + line.file + ": " + line.text);
        }
    }
    if (in != In::kNothing) throw std::runtime_error("a block is not closed in " + file);
}

class Parser {
public:
    Parser(const Words& words, size_t from) : w_(words), at_(from) {}

    std::unique_ptr<Term> parse() {
        std::unique_ptr<Term> term = unary();
        // Folder 06 has "array ownbiodeck 15 0". Assumption: the exe stops where no operator follows.
        const bool stray = term->kind == Term::Kind::kValue && term->value[0] == "array" && at_ + 1 == w_.size() &&
                           number_word(w_[at_]);
        if (at_ != w_.size() && !stray) fail();
        return term;
    }

private:
    [[noreturn]] void fail() const {
        std::string line;
        for (const std::string& word : w_) line += word + " ";
        throw std::runtime_error("unreadable script expression: " + line);
    }
    bool take(const char* word) {
        if (at_ >= w_.size() || w_[at_] != word) return false;
        ++at_;
        return true;
    }
    const std::string& next() {
        if (at_ >= w_.size()) fail();
        return w_[at_++];
    }
    static std::unique_ptr<Term> join(Term::Kind kind, std::unique_ptr<Term> left, std::unique_ptr<Term> right) {
        auto out = std::make_unique<Term>();
        out->kind = kind, out->left = std::move(left), out->right = std::move(right);
        return out;
    }

    static std::unique_ptr<Term> turn() {
        auto out = std::make_unique<Term>();
        out->kind = Term::Kind::kValue, out->value = {"turn"};
        return out;
    }

    std::unique_ptr<Term> unary() {
        if (take("=")) return join(Term::Kind::kNotEqual, sum(), std::make_unique<Term>());
        if (take("!")) {
            take("=");
            return join(Term::Kind::kEqual, sum(), std::make_unique<Term>());
        }
        if (take(">")) return join(Term::Kind::kGreater, turn(), sum());
        if (take("<")) return join(Term::Kind::kLess, turn(), sum());
        return comparison();
    }
    std::unique_ptr<Term> comparison() {
        std::unique_ptr<Term> left = sum();
        if (take("=")) {
            take("=");
            return join(Term::Kind::kEqual, std::move(left), sum());
        }
        if (take("!")) {
            take("=");
            return join(Term::Kind::kNotEqual, std::move(left), sum());
        }
        if (take("<")) return join(Term::Kind::kLess, std::move(left), sum());
        if (take(">")) return join(Term::Kind::kGreater, std::move(left), sum());
        return left;
    }
    std::unique_ptr<Term> sum() {
        std::unique_ptr<Term> out = product();
        while (true) {
            if (take("+"))
                out = join(Term::Kind::kAdd, std::move(out), product());
            else if (take("-") || take("minus"))
                out = join(Term::Kind::kSub, std::move(out), product());
            else
                return out;
        }
    }
    std::unique_ptr<Term> product() {
        std::unique_ptr<Term> out = factor();
        while (true) {
            // "cell_count * 1.5" is the only place for a decimal: times 15, by 10.
            if (take("*")) {
                const std::string word = at_ < w_.size() ? w_[at_] : "";
                const size_t point = word.find('.');
                if (point != std::string::npos && number_word(word.substr(0, point)) &&
                    number_word(word.substr(point + 1)) && word.size() < 8) {
                    auto top = std::make_unique<Term>(), bottom = std::make_unique<Term>();
                    top->number = std::stoi(word.substr(0, point) + word.substr(point + 1));
                    for (size_t i = bottom->number = 1; i < word.size() - point; ++i) bottom->number *= 10;
                    ++at_;
                    out = join(Term::Kind::kDiv, join(Term::Kind::kMul, std::move(out), std::move(top)),
                               std::move(bottom));
                    continue;
                }
                out = join(Term::Kind::kMul, std::move(out), factor());
            } else if (take("/"))
                out = join(Term::Kind::kDiv, std::move(out), factor());
            else if (take("%"))
                out = join(Term::Kind::kMod, std::move(out), factor());
            else
                return out;
        }
    }
    std::unique_ptr<Term> factor() {
        if (take("(")) {
            std::unique_ptr<Term> inner = comparison();
            if (!take(")")) fail();
            return inner;
        }
        auto out = std::make_unique<Term>();
        const std::string word = lower(next());
        if (number_word(word)) {
            out->number = std::stoi(word);
            return out;
        }
        // The script's words for the answer of a choice: "reply01 = no".
        if (word == "no" || word == "yes" || word == "timed_out") {
            out->number = word == "yes" ? 2 : word == "no" ? 1 : -1;
            return out;
        }
        if (word.empty() || !(std::isalpha(static_cast<unsigned char>(word[0])) || word[0] == '@' || word[0] == '_'))
            fail();
        out->kind = Term::Kind::kValue;
        out->value = {word};
        if (word == "array") {
            out->value.push_back(lower(next()));
            out->value.push_back(lower(next()));
        } else if (word == "cargoexists") {
            out->value.push_back(lower(next()));
            // Without a content it asks for crates of the type, whatever is in them (mission 5).
            const bool bare = at_ >= w_.size() || std::string("<>=!+-*/)").find(w_[at_][0]) != std::string::npos;
            out->value.push_back(bare ? "" : lower(next()));
        } else if (word == "peepstat") {
            while (out->value.back() != "roger") out->value.push_back(lower(next()));
        }
        return out;
    }

    const Words& w_;
    size_t at_;
};

}  // namespace

Words script_words(const std::string& line) {
    Words out;
    std::string word;
    bool quoted = false;
    const auto end_word = [&] {
        if (!word.empty()) out.push_back(word);
        word.clear();
    };
    for (const char c : line) {
        if (quoted) {
            if (c == '"')
                quoted = false, end_word();
            else
                word += c;
        } else if (c == '"') {
            end_word();
            quoted = true;
        } else if (c == ';') {
            break;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            end_word();
        } else if (std::string("()=<>+*/%").find(c) != std::string::npos ||
                   (c == '-' && (word.empty() || number_word(word)))) {  // "addenergy (0-500)"
            end_word();
            out.emplace_back(1, c);
        } else {
            word += c;
        }
    }
    end_word();
    return out;
}

namespace {

// Rooms and pieces the scripts and trader lists call otherwise than the engine does: {script, engine}.
constexpr const char* kNames[][2] = {{"one_star_hotel", "hotel_one"},
                                     {"two_star_hotel", "hotel_two"},
                                     {"three_star_hotel", "hotel_three"},
                                     {"general_store", "shop_general"},
                                     {"music_shop", "shop_music"},
                                     {"bench", "lab_bench"},  // the other bench is "plaza_bench"
                                     {"lamp", "plaza_lamp"},
                                     // The bars' furniture goes by the races.
                                     {"spoodian_bar", "rough_bar_bar"},
                                     {"spoodian_bar_table", "rough_bar_table"},
                                     {"hurbish_bar", "beer_bar_bar"},
                                     {"hurbish_bar_table", "beer_bar_table"},
                                     {"flegicali_bar", "cocktail_bar_bar"},
                                     {"flegicali_bar_table", "cocktail_bar_table"},
                                     {"slug_bar", "slug_bar_bar"}};

}  // namespace

std::string text_key(std::string type) {
    for (const auto& [script, engine] : kNames)
        if (type == engine) type = script;
    type.erase(std::remove(type.begin(), type.end(), '_'), type.end());
    return type;
}

std::string engine_name(const std::string& word) {
    const std::string low = lower(word);
    for (const auto& [script, engine] : kNames) {
        if (low == script) return engine;
        if (low == std::string(script) + "_count") return std::string(engine) + "_count";
    }
    return word;
}

// The lists write some names with blanks: the exe reads '_' as a blank and ignores case (0x57C3B0, 0x57B390).
std::string listed_name(std::string ware) {
    std::replace(ware.begin(), ware.end(), ' ', '_');
    return engine_name(lower(ware));
}

std::vector<ScriptBlock> load_script(const std::string& game_dir, const std::string& file,
                                     const ScriptOptions& options) {
    std::vector<ScriptBlock> out;
    read_blocks(game_dir, file, options, out);
    return out;
}

std::vector<ScriptBlock> load_mission_script(const std::string& game_dir, int mission, const ScriptOptions& options,
                                             int player) {
    char file[64];
    const int used = std::snprintf(file, sizeof(file), "missions/%02d/mish%02d", mission, mission);
    if (player > 1)
        std::snprintf(file + used, sizeof(file) - used, "-%d.txt", player);
    else
        std::snprintf(file + used, sizeof(file) - used, ".txt");
    return load_script(game_dir, file, options);
}

std::unique_ptr<Term> parse_term(const Words& words, size_t from) {
    return Parser(words, from).parse();
}

}  // namespace startopia
