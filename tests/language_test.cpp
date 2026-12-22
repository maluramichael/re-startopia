// The languages of the installation: every one plays, whatever text files it lacks.
#include <cstdio>
#include <cstdlib>
#include <regex>
#include <set>
#include <string>

#include <re/test.h>

#include "core/bytes.h"
#include "formats/text.h"
#include "gfx/bmp.h"
#include "menu/front_end.h"
#include "menu/own_text.h"
#include "platform/files.h"
#include "station_play.h"
#include "world/cv.h"
#include "world/panel.h"

using namespace startopia;
using re::test::check;

RE_TEST(own_texts_in_every_language) {
    for (const char* language : {"English", "German", "French", "Italian", "Spanish"}) {
        check(!language_name(language).empty(), std::string("name of ") + language);
        for (int i = 0; i < static_cast<int>(OwnText::kCount); ++i)
            check(!own_text(static_cast<OwnText>(i), language).empty(),
                  std::string(language) + " text " + std::to_string(i));
    }
    check(own_text(OwnText::kLanguage, "German") == "Sprache", "the column of the language");
    check(own_text(OwnText::kLanguage, "Klingon") == "Language" && language_name("Klingon") == "Klingon",
          "one that is not known is in English under its own name");
}

RE_TEST_DATA(languages_lack_no_text) {
    const std::string app = game_dir + "/app";
    const std::vector<std::string> languages = installed_languages(app);
    check(!languages.empty(), "languages found");
    // Every text the menus name in their source.
    const Bytes code = read_file(std::string(STARTOPIA_SOURCE) + "/engine/menu/front_end.cpp");
    const std::string source(code.begin(), code.end());
    std::set<std::string> names;
    const std::regex call("text\\(\"([A-Za-z]+\\.[A-Za-z]+)\"\\)");
    for (std::sregex_iterator it(source.begin(), source.end(), call), end; it != end; ++it) names.insert((*it)[1]);
    for (int i = 1; i <= 9; ++i) names.insert("Missions.Mish" + std::to_string(i));
    check(names.size() > 15, "names found");

    for (const std::string& language : languages) {
        const FrontEnd front(app, language, "");
        for (const std::string& name : names) {
            const std::string text = front.text(name);
            check(!text.empty() && text != name, language + ": " + name);
        }
        // Every text of the missions and of VAL that English has.
        Texts texts(app, language), english(app, "English");
        size_t many = 0;
        const auto compare = [&](const std::string& file, const std::string& prefix) {
            for (const TextLine& line : parse_text(read_file(app + "/text/English/" + file))) {
                if (line.key.empty()) continue;
                const std::string key = prefix + line.key;
                const auto get = [&](Texts& from) { return prefix.empty() ? from.interface_text(key) : from.get(key); };
                if (get(english).empty()) continue;
                ++many;
                if (get(texts).empty()) check(false, language + ": " + key);
            }
        };
        compare("interface.txt", "");
        compare("GeneralMessages.txt", "general_");
        for (const char* level : {"lev01", "lev02", "lev03"})
            compare(std::string(level) + ".txt", level + std::string("_"));
        check(many > 200, language + ": " + std::to_string(many) + " texts compared");
        const Applications applications(app, language);
        for (const char* race : {"grey", "salt_hog", "targ", "karmarama", "siren"})
            check(!applications.of(race, 7).name.empty() && !applications.of(race, 7).likes.empty(),
                  language + ": an alien's application");
    }
}

RE_TEST_DATA(languages_start_the_missions) {
    const std::string app = game_dir + "/app";
    for (const std::string& language : installed_languages(app))
        for (int mission = 1; mission <= 3; ++mission) {
            StationPlay play(app, mission, false, language);
            check(play.mission == mission, language + ": mission " + std::to_string(mission));
        }
}

// Options: the language goes round, the menu shows it at once; manual and credits are asked for once.
RE_TEST_DATA(options_language_manual_credits) {
    const std::string app = game_dir + "/app";
    FrontEnd front(app, "English", "");
    front.click(262, 144);
    front.type('a');
    front.type('\r');
    front.click(368, 382);
    const std::string quit = front.text("General.Yes");
    const auto language = [&] { front.click(320, 249); };
    const auto manual = [&] { front.click(320, 284); };
    const auto credits = [&] { front.click(320, 319); };

    front.set_display({0, 0, 0, 0, {}, {"English"}, false});
    front.click(320, 284);
    check(front.screen() == Screen::kDisplay, "options");
    language();
    manual();
    check(!front.take_language_change() && !front.take_manual(), "nothing to choose, no manual");

    front.set_display({0, 0, 0, 0, {}, installed_languages(app), true});
    for (size_t i = 0; i < installed_languages(app).size(); ++i) {
        language();
        check(front.take_language_change() && !front.take_language_change(), "changed once to " + front.language());
        if (front.language() == "German") check(front.text("General.Yes") != quit, "the menu is in German");
        Image picture;
        front.draw(picture);
        if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
            check(write_bmp(std::string(folder) + "/options_" + front.language() + ".bmp", picture), "write");
    }
    check(front.language() == "English" && front.text("General.Yes") == quit, "once round");
    manual();
    check(front.take_manual() && !front.take_manual(), "the manual");
    credits();
    check(front.take_credits() && !front.take_credits(), "the credits");

    front.pause(false, false);
    front.click(326, 214);
    language();
    credits();
    check(front.screen() == Screen::kDisplay && !front.take_language_change() && !front.take_credits(),
          "a running mission keeps its language and its place");
}
