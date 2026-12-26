// What re-startopia-launcher adds to the launcher of anvil (re::launcher): the controls of this game, startopia.ini,
// its game folder and its box. One control per setting of startopia.ini and per switch of startopia.exe
// (tests/launcher_test.cpp holds this).
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "re/launcher/box_view.h"

namespace startopia::launcher {

re::launcher::Info info();
// Colours, icon and the pictures of launcher/art: title picture, lettering and DVD spine.
re::launcher::ui::Theme theme();

class Launcher : public re::launcher::Launcher {
public:
    using re::launcher::Launcher::Launcher;

protected:
    void declare() override;
    void loaded() override;
    bool launcher_switch(const std::string& name, const std::function<std::string()>& next) override;
    std::vector<std::string> folder_candidates() override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    re::launcher::RunResult run_engine(const re::launcher::Run& run) override;

private:
    std::string shops_;  // -shops (tests): look for GOG and Steam below this key of the user
};

}  // namespace startopia::launcher
