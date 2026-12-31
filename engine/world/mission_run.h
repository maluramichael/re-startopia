// Plays a mission script against the World: conditions and commands once a round, the messages of VAL and the others,
// traders, and the end of the mission (docs/engine/missions.md, "Mission script"). No window, no sound: the application
// shows the messages and reads their keys from the mission's texts.
#pragma once
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "world/computer.h"
#include "world/script.h"
#include "world/world.h"

namespace startopia {

struct Message {
    int number = 0;                 // stays the same while it is listed
    std::vector<std::string> keys;  // of the mission's texts, one after the other
    bool choice = false;            // a tick and a cross instead of a tick
    bool trade = false;             // the tick opens the trader's window
    bool sticky = false;            // sayx: stays until the script takes it back
    int id = 0;                     // what unsayx names
    bool hidden = false;            // closed by the player, to be opened again with the V button
    int expires = -1;               // the round it goes by itself, -1: never
    std::string answer;             // the variable that gets the answer of a choice
    std::vector<Words> after;       // commands that run when it leaves ("... after say")
};

struct Goods {
    std::string type, content;  // a portable: "hard_plan_crate", "sick_bay"
    int price = 0, stock = 0;   // what the player pays, and how many the trader has
    int offer = 0;              // what the trader pays for one
    int wanted = 0;             // it buys while it has fewer than this
    int bought = 0;             // how many the player took: those go back for the same price
};

// What "show_counter" puts on screen: a value of the script, and its transport where it is an array.
struct Counter {
    std::string name;
    int index = 0;
};

struct Trade {
    std::vector<Goods> goods;
    int cash = 0;           // what the trader can still pay with
    int departs = 0;        // round
    bool open = false;      // the player accepted and the window is up
    bool merchant = false;  // a ship at the star dock, not Arona over the pattern buffer
};

// A step of a tutorial ("tutorial key set variable value [condition]"): the panel at the top of the screen, and what
// the player has to do before the variable gets its value (the exe, 0x4EEFF0). There is at most one; the next command
// takes its place.
struct Tutorial {
    // kClick: the right button on the panel. kValue: a script value is not 0. kCursor: the Hand's cursor is in a state
    // (Hand::cursor). kMessage: the message with that id is gone. kDid: the interface reports `what`.
    enum class Wait { kClick, kValue, kCursor, kMessage, kDid };
    std::string key;  // of the mission's texts
    std::string variable;
    int value = 0;
    Wait wait = Wait::kClick;
    std::string what;  // kValue: the value; kDid: a widget of the original, or "find<kind> <type> [content]"
    int number = 0;    // kCursor: the state; kMessage: the id
};

class MissionRun {
public:
    enum class Result { kRunning, kWon, kLost };
    // The values of an answered choice, "yes", "no" and "timed_out" in the scripts.
    static constexpr int kYes = 2, kNo = 1, kTimedOut = -1;

    // Reads and checks the whole script; throws on a condition or command it does not know. player: whose script, 1
    // the human's. That one also sets up the computer administrators of the mission (AI_PLAYERS), each with its own
    // part of the station and its script "mishNN-<player>.txt".
    MissionRun(const std::string& game_dir, int mission, const ScriptOptions& options = {}, int player = 1);

    void step(World& world);  // after every World::step(); the computer administrators run along

    // The computer administrators, the second player first. Closed bulkheads keep them apart from the human, so each
    // has a World of its own, station(), which its script and its Computer play.
    const std::vector<std::unique_ptr<MissionRun>>& opponents() const { return opponents_; }
    const World& station() const { return *station_; }  // of an opponent
    World& station() { return *station_; }              // for its Computer and the tests
    const std::string& race() const { return race_; }   // of an opponent: AI_PLAYER<n>_RACE

    // War (war.cpp). The human's script keeps it for all players; players count from 0, the human.
    const War& war() const { return lead().war_; }
    // The human's choice in the management window: friend or foe.
    void set_foe(World& world, int other, bool foe);
    void declare_war(int other);                                                       // of this script's player
    World& part(int player) { return *seats_.at(static_cast<size_t>(player)).world; }  // once there are opponents
    int players() const { return static_cast<int>(seats_.size()); }

    const std::vector<Counter>& counters() const { return counters_; }
    const std::vector<Message>& messages() const { return messages_; }
    // The one the message window shows: the oldest the player has not closed. nullptr: none.
    const Message* shown() const;
    void tick(World& world);   // on the shown message
    void cross(World& world);  // on a shown choice
    void reopen();             // the V button: the closed sticky messages come back
    const std::optional<Trade>& trade() const { return trade_; }
    // One of the goods into the pattern buffer's place on the floor. false if sold out or too dear.
    bool buy(World& world, size_t item);
    // A crate of that kind, from the pattern buffer or the floor, to the trader. false if the player has none, the
    // trader wants none or cannot pay.
    bool sell(World& world, size_t item);
    // Whether the station has any use for a line of a trader's list: everything with a price but the plans of rooms
    // that cannot be built yet.
    static bool of_use(const World& world, const std::string& type, const std::string& content);
    // What the trader would pay for the next one, 0: it wants none.
    int offer(size_t item) const;
    void close_trade();
    void open_trade() {
        if (trade_) trade_->open = true;
    }
    const std::optional<Tutorial>& tutorial() const { return tutorial_; }
    // The right button on the tutorial panel: done if it waits for nothing else.
    void dismiss_tutorial();
    // What the player just did, with the original's name for the widget ("opencratebutton", "roompanelokbutton") or
    // "find<kind> <type> [content]" for a window that was opened.
    void did(const std::string& what);
    // The Hand's cursor, after every input and before every round.
    void cursor(int state);
    // Where the script wants the camera, once: the five numbers of cam_pos.
    std::optional<std::array<int, 5>> take_camera();
    Result result() const { return result_; }
    const std::string& result_key() const { return result_key_; }  // the text of the win or lose screen, may be empty
    bool sandbox() const { return !options_.empty(); }
    int option(const std::string& name) const;  // "opt_winenergy"; 0 if the mission has none
    // What a sandbox game counts (the exe, 0x4F4260): energy, people and what was discovered and bought.
    int score(const World& world) const;
    int final_score() const { return final_score_; }  // when the time ran out
    int variable(const std::string& name) const;
    // A value by its name, as a condition of the script reads it: "tree_mtlm_count".
    int read(const World& world, const std::string& name) const { return value(world, {name}); }
    void archive(Archive& a);  // as World::archive
    // Runs a block by its label, in lower case, whatever its condition says: tests move a mission on with it.
    void trigger(World& world, const std::string& label);

private:
    struct Block {
        std::string label;
        std::vector<std::unique_ptr<Term>> conditions;
        std::vector<Words> commands;
        bool disabled = false;
    };

    // A player of the mission: its part of the station and the script that runs for it.
    struct Seat {
        World* world;
        MissionRun* script;
    };
    void add_opponents(const std::string& game_dir, int mission);
    void seat(World& world);  // tells every script and every world who holds what
    MissionRun& lead() { return seats_.empty() ? *this : *seats_[0].script; }
    const MissionRun& lead() const { return seats_.empty() ? *this : *seats_[0].script; }
    void wage(World& world);  // a round of the war, of the human's script
    // The player's fighters go through a broken bulkhead and back. arrived: those that have walked up to one.
    void campaign(World& world, int other, const std::vector<int>& arrived);
    void share(World& world);                        // a round of the visitors between friends
    void resolve(int player);                        // a lock order that is worked through
    void warn(const World& world, const char* key);  // one of VAL's short messages
    War war_;                                        // only the human's script has it
    void run(World& world, size_t block);
    bool command(World& world, size_t block, const Words& w);
    void set(World& world, const std::string& name, const Words& value);
    void disaster(World& world, const std::string& name, const Words& w);  // meteor_shower, quake, evacuate
    // Commands of their own.
    void unsay(World& world, int id);
    void incoming(const World& world, const Words& w);
    void place_portable(World& world, const Words& w);
    void evaporate(World& world, const Words& w);
    int value(const World& world, const Words& name) const;
    int array_value(const World& world, const Words& w) const;
    int eval(const World& world, const Term& term) const;
    void post(Message message);
    void remove(World& world, size_t index);  // and runs what was waiting for it
    void say(const World& world, const Words& w, size_t from, std::vector<Words> after);
    void trader(World& world, const Words& w);
    void passed_by(const World& world);  // a merchant found nowhere to land
    void place_peep(World& world, const Words& w);
    void tutorial(const World& world, const Words& w);
    void finish_tutorial();

    std::string folder_;  // of the mission, for the trader's lists
    std::string shared_;  // missions/00, where a sandbox's lists are
    ScriptOptions options_;
    int final_score_ = 0;
    std::vector<Block> blocks_;
    std::map<std::string, int> variables_;
    std::map<std::string, std::array<int, 2>> arrivals_;  // race: every, most
    std::vector<Message> messages_;
    std::optional<Trade> trade_;
    std::optional<std::array<int, 5>> camera_;
    std::optional<Tutorial> tutorial_;
    int cursor_ = 0;
    Result result_ = Result::kRunning;
    std::string result_key_;
    int numbers_ = 0;
    std::vector<Counter> counters_;
    mutable LevelRandom dice_{kOracleLevelSeed};  // for "rnd", which reads like a value
    LevelRandom market_{kOracleLevelSeed + 2};    // for the traders: a longer list leaves the draws of "rnd" alone
    int depth_ = 0;                               // of triggers
    int player_ = 1;
    std::string race_;
    std::unique_ptr<World> station_;
    std::unique_ptr<Computer> computer_;  // of an opponent
    std::vector<std::unique_ptr<MissionRun>> opponents_;
    std::vector<Seat> seats_;  // all players, the human first; empty while there is only the one
};

}  // namespace startopia
