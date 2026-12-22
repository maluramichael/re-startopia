// The game's text files: 8 bit (Windows-1252) with CRLF. String tables ("[section]", "key: value"), data tables
// ("[KIND name]", "key = value"), mission scripts and plain lists all share this line form.
#pragma once
#include <string>
#include <vector>

#include "core/bytes.h"

namespace startopia {

struct TextLine {
    std::string section;  // last "[...]" line above, without brackets
    std::string key;      // empty: the line has no "key: value" or "key = value" form
    std::string value;    // bytes as in the file, without surrounding blanks
};

// Every line except blank ones, comments (";" or "//" first) and section headers. Throws on binary content.
// ponytail: no script grammar (if/then, quoted arguments, {includes}); that comes with the script VM.
std::vector<TextLine> parse_text(const Bytes& data);

// The path of text/<language>/<name>, of the English file if the language has none: only English brings them all.
std::string text_file(const std::string& game_dir, const std::string& language, const std::string& name);

}  // namespace startopia
