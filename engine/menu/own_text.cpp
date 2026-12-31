#include "menu/own_text.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include <re/log.h>

#include "platform/files.h"

namespace startopia {
namespace {

struct Language {
    const char *folder, *name;
};
constexpr Language kLanguages[] = {{"English", "English"},
                                   {"German", "Deutsch"},
                                   {"French", "Fran\347ais"},
                                   {"Italian", "Italiano"},
                                   {"Spanish", "Espa\361ol"}};

// Octal: a hexadecimal code would swallow a letter behind it. By OwnText, then in the order of kLanguages.
constexpr const char* kTexts[][std::size(kLanguages)] = {
    {"Window", "Anzeige", "Affichage", "Schermo", "Pantalla"},
    {"Windowed", "Fenster", "Fen\352tre", "Finestra", "Ventana"},
    {"Borderless", "Randlos", "Sans bordure", "Senza bordi", "Sin bordes"},
    {"Full screen", "Vollbild", "Plein \351cran", "Schermo intero", "Completa"},
    {"Size", "Gr\366\337e", "Taille", "Dimensioni", "Tama\361o"},
    {"Auto", "Auto", "Auto", "Auto", "Auto"},
    {"Interface", "Oberfl\344che", "Interface", "Interfaccia", "Interfaz"},
    {"Language", "Sprache", "Langue", "Lingua", "Idioma"},
    {"Manual", "Handbuch", "Manuel", "Manuale", "Manual"},
    {"Credits", "Mitwirkende", "G\351n\351rique", "Riconoscimenti", "Cr\351ditos"},
};
static_assert(std::size(kTexts) == static_cast<size_t>(OwnText::kCount), "a row for every text");

size_t column(const std::string& language) {
    for (size_t i = 0; i < std::size(kLanguages); ++i)
        if (language == kLanguages[i].folder) return i;
    return 0;
}

}  // namespace

std::string own_text(OwnText id, const std::string& language) {
    return kTexts[static_cast<size_t>(id)][column(language)];
}

std::string language_name(const std::string& language) {
    const Language& known = kLanguages[column(language)];
    return language == known.folder ? known.name : language;
}

std::vector<std::string> installed_languages(const std::string& game_dir) {
    std::vector<std::string> out;
    for (const std::string& name : folders_in(game_dir + "/text"))
        if (path_exists(game_dir + "/text/" + name + "/FrontEnd.txt")) out.push_back(name);
    std::sort(out.begin(), out.end());
    return out;
}

std::string pick_language(const std::string& game_dir, const std::string& asked, const std::string& stored) {
    const auto has = [&](const std::string& language) {
        return path_exists(game_dir + "/text/" + language + "/FrontEnd.txt");
    };
    std::string missing;
    for (const std::string& language : {asked, stored}) {
        if (language.empty()) continue;
        if (has(language)) return language;
        missing = language;
    }
    const std::vector<std::string> installed = installed_languages(game_dir);
    const std::string used = has("English") || installed.empty() ? "English" : installed.front();
    if (!missing.empty()) re::log_line("language %s is not installed, using %s", missing.c_str(), used.c_str());
    return used;
}

std::string manual_file(const std::string& game_dir) {
    for (const char* name : {"/Manual.pdf", "/manual.pdf", "/Manual/Manual.pdf"})
        if (path_exists(game_dir + name)) return game_dir + name;
    return "";
}

}  // namespace startopia
