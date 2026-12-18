// The game's text files: 8 bit (Windows-1252) with CRLF. String tables ("[section]", "key: value"), data tables
// ("[KIND name]", "key = value"), mission scripts and plain lists all share this line form.
#pragma once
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

}  // namespace startopia
