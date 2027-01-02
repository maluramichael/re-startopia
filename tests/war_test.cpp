// War between the players: bulkheads broken open and segments taken in both directions, peace, elimination, the
// computer's attacks and saved games. Mission 7 (folder 06) has the player in segment 0 and an opponent in segment 3.
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <re/test.h>

#include "core/archive.h"
#include "platform.h"
#include "shots.h"
#include "station_play.h"
#include "world/mission_run.h"
#include "world/projection.h"
#include "world/world.h"

namespace {

using namespace startopia;
using re::test::check;

constexpr int kMinute = 60 * World::kRoundsPerSecond;

// The player and its first opponent, each grown by a segment towards the other: the player holds the scripts' segments
// 0 and 1, the opponent 2 and 3 with its base in 3.
struct Front {
    // meet false: they stay two empty segments apart, so that neither can do anything to the other.
    explicit Front(const std::string& game_dir, bool meet = true)
        : dir(game_dir + "/app"), world(dir, 6, start()), script(dir, 6) {
        step(1);
        if (!meet) return;
        grow(world, 1);
        grow(foe(), 2);
        step(1);
    }
    MissionStart start() const {
        MissionStart s = load_mission(dir, 6);
        s.portables.clear();
        return s;
    }
    World& foe() { return script.opponents()[0]->station(); }
    void step(int rounds) {
        for (int i = 0; i < rounds; ++i) {
            world.step();
            script.step(world);
        }
    }
    static void grow(World& of, int segment) {
        const int n = of.segment_numbered(segment);
        of.offer_segment(n);
        const int had = of.energy.stored;
        of.energy.stored = had + of.segment_price();
        check(of.open_segment(Deck::kSub, n), "segment " + std::to_string(segment));
    }
    // A security scuzzer for that station, beside its lift.
    static void guard(World& of) {
        of.buffer.push_back({"scutter_crate", kPoliceScutter, 0, 0, Deck::kSub, 0});
        const int police = of.police_count();
        for (int x = of.span(Deck::kSub).first_cell() + 2; x < of.span(Deck::kSub).end_cell(); ++x)
            if (of.unpack(of.buffer.size() - 1, x, 16, Deck::kSub, 0)) break;
        check(of.police_count() == police + 1, "the crate became a scuzzer");
        check(std::any_of(of.scuzzers().begin(), of.scuzzers().end(), [](const Scuzzer& s) { return s.police; }),
              "a security scuzzer");
    }
    // The order at the bulkhead of `of` towards the scripts' segment, worked through.
    bool work(World& of, int segment, Lock what) {
        const int n = of.segment_numbered(segment);
        if (!of.order_lock(n, Deck::kSub, what)) return false;
        for (int i = 0; i < 10 * kMinute && of.lock_order(); ++i) step(1);
        return !of.lock_order();
    }
    std::vector<Lock> locks(World& of, int segment) { return of.locks(Deck::kSub, of.segment_numbered(segment)); }
    Bytes state() {
        Bytes out;
        Archive a(out);
        world.archive(a);
        script.archive(a);
        return out;
    }

    const std::string dir;
    World world;
    MissionRun script;
};

int residents(const World& of) {
    return static_cast<int>(
        std::count_if(of.peeps().begin(), of.peeps().end(), [](const Peep& p) { return p.resident && !p.side; }));
}

int resident(World& of, const char* race, int segment, int y) {
    Guest guest;
    guest.race = race, guest.resident = true;
    guest.talent = {3, 3, 3};
    guest.at = {of.segment_numbered(segment) * kSegmentCellsAlong + 6, y};
    of.add_peep(guest);
    return of.peeps().back().number;
}

// A lavotron somewhere free in that segment, where no computer player has built.
size_t lavotron(World& of, int segment) {
    const int low = of.segment_numbered(segment) * kSegmentCellsAlong;
    for (int y = 4; y < kSegmentCellsAcross - 4; y += 3)
        for (int x = low + 3; x < low + 13; x += 3) {
            const RoomPlacement at{"lavotron", x, y, Deck::kSub, 0};
            try {
                of.add_room(at, room_footprint(at));
                return of.rooms().size() - 1;
            } catch (const std::exception&) {
                continue;  // taken
            }
        }
    check(false, "room for a lavotron");
    return 0;
}

}  // namespace

// The player sets the opponent to foe, its security scuzzer breaks the bulkhead open and takes the segment behind it,
// with nothing to fight for in it, then the next one with the base: the opponent has lost its collector and is out.
RE_TEST_DATA(war_the_player_breaches_captures_and_ends_an_administrator) {
    Front f(game_dir);
    World& world = f.world;
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kUnlock}, "a friend's doors are locked");
    check(f.script.read(world, "enemy_count") == 0 && f.script.read(world, "players") == 3, "at peace");
    f.script.set_foe(world, 1, true);
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kBreach}, "a foe's can be broken open");
    check(f.script.read(world, "enemy_count") == 1, "one enemy");
    Front::guard(world);
    const int began = world.round();
    check(f.work(world, 2, Lock::kBreach), "the scuzzer gets through");
    check(world.round() - began >= 60 * World::kRoundsPerSecond, "not before the lock time");
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kCapture, Lock::kRelock} && world.span(Deck::kSub).broken == 2,
          "broken open");
    check(f.work(world, 2, Lock::kCapture), "and takes it");
    check(world.span(Deck::kSub).count == 3 && f.foe().span(Deck::kSub).count == 1, "the deck segment changes hands");
    check(world.span(Deck::kMid).count == 1 && f.foe().span(Deck::kMid).count == 1, "the other decks stay");
    check(world.holder(Deck::kSub, 2) == 1 && world.war().breached == 0, "and its lock is shut");

    check(!f.foe().rooms().empty() && f.foe().count("collector") == 1, "the base");
    const size_t rooms = f.foe().rooms().size();
    f.foe().lock(Deck::kSub, true);  // keep the base its last segment during the siege
    f.script.set_foe(world, 1, true);
    const int before = world.energy.stored, theirs = f.foe().energy.stored;
    check(f.work(world, 3, Lock::kBreach) && f.work(world, 3, Lock::kCapture), "the next one");
    check(world.standing("collector") == 1 && world.rooms().size() >= rooms, "the rooms are the player's");
    check(std::all_of(world.rooms().begin(), world.rooms().end(),
                      [](const Room& r) {
                          return r.switched_on == (r.at.type == "collector" || r.at.type == "collector_node");
                      }),
          "switched off, but the collector runs on");
    check(theirs > 0 && world.energy.stored > before, "and brings its energy: " + std::to_string(before) + " + " +
                                                          std::to_string(theirs) + " -> " +
                                                          std::to_string(world.energy.stored));
    check(f.foe().span(Deck::kSub).count == 0 && world.war().is_out(1), "without a collector it is out");
    check(f.foe().scuzzers().empty() && residents(f.foe()) == 0,
          "its droids have stopped: " + std::to_string(f.foe().scuzzers().size()) + " droids, " +
              std::to_string(residents(f.foe())) + " residents");
    check(f.script.read(world, "players") == 2 && f.script.read(world, "enemy_count") == 0, "and no enemy any more");
    f.step(10 * kMinute);
    check(f.script.result() == MissionRun::Result::kRunning, "the mission goes on");
}

// Left to itself the computer goes to war with the neighbour it wants to grow into, breaks the door open and takes the
// player's segment: its rooms are switched off and its people belong to nobody.
RE_TEST_DATA(war_the_computer_attacks_on_its_own_and_takes_a_segment) {
    Front f(game_dir);
    World& world = f.world;
    const int segment = world.segment_numbered(1);
    world.add_room({"lavotron", segment * kSegmentCellsAlong + 4, 4, Deck::kSub, 0},
                   room_footprint({"lavotron", 0, 0, Deck::kSub, 0}));
    Front::guard(f.foe());
    int war = 0, broken = 0;
    bool there = false;
    for (int i = 0; i < 90 * kMinute && world.span(Deck::kSub).count == 2; ++i) {
        f.step(1);
        if (!war && world.war().at(1, 0)) war = i;
        if (!broken && world.war().breached) broken = i;
        // Put the workers there on the last round, before they can stroll out of the segment.
        const std::optional<LockOrder>& order = f.foe().lock_order();
        if (!there && order && order->what == Lock::kCapture && order->deck == Deck::kSub &&
            order->worked + 1 == f.foe().tuned("SCUTTER_FIDDLE_SEG_LOCK_TIME", 120) * World::kRoundsPerSecond) {
            there = true;
            for (int y = 8; y <= 24; y += 4) resident(world, "turakken", 1, y);
        }
    }
    check(war > 0, "it declares war");
    check(broken > war, "and breaks a bulkhead open");
    check(world.span(Deck::kSub).count == 1 && f.foe().span(Deck::kSub).count == 3,
          "and takes the segment: " + std::to_string(world.span(Deck::kSub).count) + " to " +
              std::to_string(f.foe().span(Deck::kSub).count) + ", war " + std::to_string(war) + ", breach " +
              std::to_string(broken));
    const auto lavotron = std::find_if(f.foe().rooms().begin(), f.foe().rooms().end(),
                                       [](const Room& r) { return r.at.type == "lavotron"; });
    // (Its Computer switches it on again.)
    check(lavotron != f.foe().rooms().end(), "the room is its own now");
    const auto people = std::count_if(f.foe().peeps().begin(), f.foe().peeps().end(),
                                      [](const Peep& p) { return p.race == "turakken"; });
    check(people > 0 && std::none_of(f.foe().peeps().begin(), f.foe().peeps().end(),
                                     [](const Peep& p) { return p.race == "turakken" && p.resident; }),
          "who was there works for nobody: " + std::to_string(people));
}

// Mission 7 is lost when the opponent takes the segment with the player's only energy collector.
RE_TEST_DATA(mission_7_is_lost_when_the_opponent_takes_the_base) {
    Front f(game_dir, false);
    World& world = f.world;
    Front::grow(f.foe(), 2);
    Front::grow(f.foe(), 1);
    const RoomPlacement collector{"collector", world.span(Deck::kSub).first_cell() + 4, 4, Deck::kSub, 0};
    world.add_room(collector, room_footprint(collector));
    Front::guard(f.foe());
    for (int i = 0; i < 90 * kMinute && f.script.result() == MissionRun::Result::kRunning; ++i) f.step(1);
    check(f.script.result() == MissionRun::Result::kLost && f.script.result_key() == "general_lose01",
          "lost: " + f.script.result_key() + ", " + std::to_string(world.segments()) + " segments left");
    check(world.war().is_out(0), "the player is out");
}

// Through a broken door the computer's fighters come over as intruders, and go home once it is shut again.
RE_TEST_DATA(war_intruders_come_through_a_broken_door_and_go_home) {
    Front f(game_dir);
    World& world = f.world;
    f.script.set_foe(world, 1, true);
    Front::guard(world);
    check(f.work(world, 2, Lock::kBreach), "broken open");
    const int before = static_cast<int>(f.foe().peeps().size());
    const int gor = resident(f.foe(), "gor", 2, 16), grey = resident(f.foe(), "siren", 2, 20);
    f.step(1);
    check(f.foe().send_over(gor, world, f.foe().segment_numbered(1)), "the gor goes over");
    check(!f.foe().send_over(grey, world, f.foe().segment_numbered(1)), "who does not fight stays");
    const auto intruders = [&] {
        return std::count_if(world.peeps().begin(), world.peeps().end(), [](const Peep& p) { return p.side == 1; });
    };
    check(intruders() == 1 && static_cast<int>(f.foe().peeps().size()) == before + 1, "one over there");
    f.step(World::kRoundsPerSecond);
    check(f.work(world, 2, Lock::kRelock), "shut again");
    f.step(1);
    check(intruders() == 0 && std::any_of(f.foe().peeps().begin(), f.foe().peeps().end(),
                                          [](const Peep& p) { return p.resident && !p.side && p.race == "gor"; }),
          "and it is home: " + std::to_string(intruders()) + " over there, foes " +
              std::to_string(f.foe().peeps().size()) + " of " + std::to_string(before));
}

// The player calls its fighters onto somebody behind the broken bulkhead: they walk up to it, go through, shoot and,
// with nobody left to shoot at, walk back.
RE_TEST_DATA(war_the_players_fighters_cross_fight_and_come_back) {
    Front f(game_dir);
    World& world = f.world;
    f.script.set_foe(world, 1, true);
    Front::guard(world);
    check(f.work(world, 2, Lock::kBreach), "broken open");
    World& foe = f.foe();
    check(world.side_for(1) == 1 && foe.side_for(0) == 1 && foe.side_for(1) == 0, "who is who");
    // Its fighters come over as well once the door is open: the player has some to spare.
    for (int y = 6; y <= 26; y += 2) resident(world, "gor", 1, y);
    const int ours = residents(world), side = foe.side_for(0);
    const size_t room = lavotron(foe, 2);
    f.step(1);
    check(world.war().at(0, 1) > 0, "at war");
    for (int i = 0; i < 3; ++i) foe.mark_room(room, side, 1);
    check(foe.called(side) == 3, "three are called: " + std::to_string(foe.called(side)));
    const auto over = [&] {
        return std::count_if(foe.peeps().begin(), foe.peeps().end(), [&](const Peep& p) { return p.side == side; });
    };
    const auto walking = [&] {
        return std::count_if(world.peeps().begin(), world.peeps().end(),
                             [](const Peep& p) { return p.job == Peep::Job::kThrough; });
    };
    f.step(1);
    check(walking() > 0 && over() == 0, "they set off on foot: " + std::to_string(walking()));
    for (int i = 0; i < 5 * kMinute && over() < 3; ++i) f.step(1);
    check(over() == 3, "three over there: " + std::to_string(over()));
    bool shot = false;
    for (int i = 0; i < 5 * kMinute && foe.called(side); ++i) {
        f.step(1);
        shot = shot || std::any_of(foe.peeps().begin(), foe.peeps().end(), [&](const Peep& p) {
                   return p.side == side && p.job == Peep::Job::kSmash && p.busy > 0;
               });
    }
    check(shot && !foe.called(side), "they shoot until the target is gone");
    const Bytes saved = f.state();
    World loaded(f.dir, 6, f.start());
    MissionRun again(f.dir, 6);
    Reader in(saved);
    Archive a(in);
    loaded.archive(a);
    again.archive(a);
    check(in.done() && loaded.span(Deck::kSub).forced == world.span(Deck::kSub).forced &&
              again.opponents()[0]->station().peeps().size() == foe.peeps().size(),
          "a saved game keeps it");
    // Each leaves by the door towards the player, not at the far end of that station. All are kept on their feet:
    // who is left over there may still shoot. Once it is shut again the rest is home at once.
    const int door = foe.span(Deck::kSub).first_cell();
    std::vector<int> left_at;
    for (int i = 0; i < 10 * kMinute && over(); ++i) {
        // Its Computer may want to shut the door while they still shoot back.
        if (foe.lock_order()) foe.order_lock(foe.lock_order()->segment, foe.lock_order()->deck, Lock::kCancel);
        std::vector<std::pair<int, int>> there;
        for (const Peep& p : foe.peeps())
            if (p.side == side) there.emplace_back(p.number, p.x);
        for (const auto& [number, x] : there) foe.peep(number)->needs[kBody] = kNeedMost;
        for (const Peep& p : world.peeps())
            if (p.resident && !p.side) world.peep(p.number)->needs[kBody] = kNeedMost;
        f.step(1);
        for (const auto& [number, x] : there)
            if (!foe.peep(number) && world.open_to(Deck::kSub, world.span(Deck::kSub).end())) left_at.push_back(x);
    }
    check(over() == 0 && residents(world) == ours, "and are home again: " + std::to_string(over()) + " over there, " +
                                                       std::to_string(residents(world)) + " of " +
                                                       std::to_string(ours));
    std::string columns;
    for (const int x : left_at) columns += " " + std::to_string(x);
    check(left_at.size() > 1 &&
              std::all_of(left_at.begin(), left_at.end(), [&](int x) { return std::abs(x - door) <= 1; }),
          "through the door they came by, at column " + std::to_string(door) + ":" + columns);
}

// Two friends who each unlock their door share the way, the visitors and the plans; war locks both doors again.
RE_TEST_DATA(war_friends_open_their_doors_and_share_visitors) {
    Front f(game_dir);
    World& world = f.world;
    World& foe = f.foe();
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kUnlock}, "a friend's door can be unlocked");
    check(world.span(Deck::kSub).broken == 0, "shut");
    check(world.order_lock(world.segment_numbered(2), Deck::kSub, Lock::kUnlock), "unlocked");
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kLock}, "and locked again");
    // The computer may have opened its own door already: it does when it would grow.
    const auto open_theirs = [&] {
        if (f.locks(foe, 1) == std::vector<Lock>{Lock::kUnlock})
            foe.order_lock(foe.segment_numbered(1), Deck::kSub, Lock::kUnlock);
    };
    open_theirs();
    f.step(1);
    check(world.span(Deck::kSub).broken == 2 && foe.span(Deck::kSub).broken == 1, "open both ways");

    lavotron(foe, 2);
    Guest guest;
    guest.race = "grey";
    guest.at = {world.segment_numbered(1) * kSegmentCellsAlong + 6, 17};
    for (int i = 0; i < 8; ++i) world.add_peep(guest);
    bool crossed = false;
    for (int i = 0; i < 10 * kMinute && !crossed; ++i) {
        // Kept at peace: left alone the computer goes to war sooner or later.
        if (world.war().at(0, 1)) {
            f.script.set_foe(world, 1, false);
            world.order_lock(world.segment_numbered(2), Deck::kSub, Lock::kUnlock);
            open_theirs();
        }
        const size_t before = foe.peeps().size();
        std::vector<int> walking;
        for (const Peep& p : world.peeps())
            if (p.job == Peep::Job::kThrough && !p.resident) walking.push_back(p.number);
        f.step(1);
        for (const int number : walking) crossed |= !world.peep(number) && foe.peeps().size() > before;
    }
    check(crossed, "a visitor walks into the friend's segment");

    // A plan only the friend has.
    std::string theirs;
    for (const char* type : {"gunner", "securitycontrol", "brig", "love_nest", "laboratory", "satcom", "workshop",
                             "hotel_one", "shop_music", "shop_general", "sick_bay", "berth", "vendor"})
        if (foe.knows("@" + tech_name(type)) && !world.knows("@" + tech_name(type))) theirs = type;
    check(!theirs.empty(), "the friend knows something the player does not");
    check(world.can_order(theirs), "and lends it: " + theirs);

    const auto walking = [&] {
        return std::count_if(world.peeps().begin(), world.peeps().end(),
                             [](const Peep& p) { return p.job == Peep::Job::kThrough; });
    };
    check(world.send_visitor(Deck::kSub, world.segment_numbered(2)) && walking(), "another sets off");
    world.order_lock(world.segment_numbered(2), Deck::kSub, Lock::kLock);
    f.step(1);
    check(!walking(), "and turns back once the door is locked");

    f.script.set_foe(world, 1, true);
    check(world.span(Deck::kSub).broken == 0 && !world.can_order(theirs), "war locks the doors");
    f.script.set_foe(world, 1, false);
    check(f.locks(world, 2) == std::vector<Lock>{Lock::kUnlock}, "and they stay locked in the peace after it");
}

// A computer at war that has somebody hurt puts a Security Column up near them.
RE_TEST_DATA(war_the_computer_builds_a_security_column) {
    Front f(game_dir);
    World& world = f.world;
    World& foe = f.foe();
    const int hurt = resident(foe, "gor", 3, 16);
    const auto columns = [&] {
        return std::count_if(foe.rooms().begin(), foe.rooms().end(),
                             [](const Room& r) { return r.at.type == "gunner"; });
    };
    const auto before = columns();
    f.script.set_foe(world, 1, true);
    for (int i = 0; i < 30 * kMinute && columns() == before; ++i) {
        if (Peep* const p = foe.peep(hurt)) p->needs[kBody] = 100;
        if (i % kMinute == 0) f.script.set_foe(world, 1, true);
        foe.energy.stored = std::max(foe.energy.stored, 100000);
        f.step(1);
    }
    check(columns() > before, "a column is being built: " + std::to_string(before) + " before");
}

// Peace comes back by itself after ten minutes without a fight, and the player can give it at once.
RE_TEST_DATA(war_falls_back_to_peace) {
    Front f(game_dir, false);
    World& world = f.world;
    // Keep the gap open. A new breach would restart the countdown.
    for (Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio}) f.foe().lock(deck, true);
    f.script.set_foe(world, 1, true);
    f.step(5 * kMinute);
    check(world.war().at(0, 1) > 0 && world.war().at(1, 0) == world.war().at(0, 1), "both ways");
    f.step(6 * kMinute);
    check(world.war().at(0, 1) == 0, "peace again");
    f.script.set_foe(world, 1, true);
    check(world.war().at(0, 1) == War::kFeud, "foe again");
    f.script.set_foe(world, 1, false);
    check(world.war().at(0, 1) == 0, "the player's own word");
}

// The player's means: the switch in the management window's overview, then the buttons at the bulkhead.
RE_TEST_DATA(war_the_switch_and_the_bulkhead_buttons) {
    StationPlay play(game_dir + "/app", 6, false, "English", 7);
    World& world = play.world;
    MissionRun& script = play.script;
    const auto step = [&](int rounds) {
        for (int i = 0; i < rounds; ++i) world.step(), script.step(world);
    };
    step(1);
    Front::grow(world, 1);
    Front::grow(script.opponents()[0]->station(), 2);
    Front::guard(world);
    step(1);
    const Layout layout = make_layout(1280, 960, 0, true, false);
    play.set_layout(layout);
    const auto click = [&](const Rect& r, bool right) {
        const re::ViewRect at = layout.place(r);
        play.point(at.x + at.w / 2, at.y + at.h / 2);
        right ? play.cancel() : play.press();
    };
    // Where the pointer finds that hint over the management window.
    const auto find = [&](const std::string& hint) {
        for (int y = 0; y < layout.ui_height; y += 4)
            for (int x = 0; x < layout.ui_width; x += 4) {
                const re::ViewRect at = layout.place({x, y, 1, 1});
                play.point(at.x, at.y);
                if (play.roster.hint(world) == hint) return true;
            }
        return false;
    };
    const auto shot = [&](const char* name) {
        if (!shots_folder()) return;
        for (int i = 0; i < 20 && script.shown(); ++i) script.tick(world);
        // Without its clock running the scene is only built anew for another deck.
        play.deck = Deck::kMid, play.view(0, false), play.deck = Deck::kSub;
        Image out(1280, 960);
        compose(play.view(world.round() / 6.0, false), out);
        keep_shot(name, out, name);
    };
    // Along the segment at the bulkhead into the opponent's part.
    const auto door = [&](const char* name) {
        if (!shots_folder()) return;
        const Camera before = play.camera;
        play.camera.position = {world.span(Deck::kSub).end_cell() * kCellSize - 1700.0f, 16.0f * kCellSize, -650};
        play.camera.yaw = 1536, play.camera.pitch = 120;
        play.settle(0);
        shot(name);
        play.camera = before;
        play.settle(0);
    };

    for (int i = 0; i < 20 && script.shown(); ++i) script.tick(world);  // the briefing lies over the window
    // Still friends: the button at the bulkhead unlocks the own door, and with the other's the way is open.
    {
        const Camera before = play.camera;
        const float x = (world.span(Deck::kSub).end_cell() - 0.5f) * kCellSize, y = 16 * kCellSize;
        play.camera.position = {x, y, -1800};
        play.camera.pitch = 400;
        play.settle(0);
        const auto at = screen_of(play.seen(), {x, y, 0});
        check(at.has_value(), "the bulkhead in view");
        if (at)
            play.point(static_cast<int>(layout.x + (*at)[0] * layout.scale),
                       static_cast<int>(layout.y + (*at)[1] * layout.scale));
        play.cancel();
        const auto buttons = play.hand.door_buttons(world);
        check(buttons.size() == 1 && buttons[0].second == Lock::kUnlock, "one button, to unlock");
        shot("war-unlock-button");
        if (!buttons.empty()) click(buttons[0].first, false);
        World& theirs = script.opponents()[0]->station();
        theirs.order_lock(theirs.segment_numbered(1), Deck::kSub, Lock::kUnlock);  // false if it already has
        step(kBulkheadOpen / 16 + 2);
        check(world.span(Deck::kSub).broken == 2 && world.span(Deck::kSub).forced[1] == kBulkheadOpen, "open");
        door("war-door-friends");
        check(world.order_lock(world.segment_numbered(2), Deck::kSub, Lock::kLock), "locked again");
        step(1);
        check(world.span(Deck::kSub).broken == 0, "shut");
        play.camera = before;
        play.settle(0);
    }
    for (int i = 0; i < 20 && script.shown(); ++i) script.tick(world);  // and what has come meanwhile
    play.roster.toggle();
    play.settle(0);
    check(find("ManagementOverview"), "the overview tab");
    play.press();
    check(find("ManagementDiplomacy"), "the switch of the opponent");
    play.press();
    check(world.war().at(0, 1) == War::kFeud, "foe");
    shot("war-overview");
    play.roster.close();
    door("war-door-shut");

    // Looking at the bulkhead into the opponent's part.
    const float x = (world.span(Deck::kSub).end_cell() - 0.5f) * kCellSize, y = 16 * kCellSize;
    play.camera.position = {x, y, -1800};
    play.camera.pitch = 400;
    play.settle(0);
    const auto seen = screen_of(play.seen(), {x, y, 0});
    check(seen.has_value(), "in view");
    const auto at_bulkhead = [&] {
        play.point(static_cast<int>(layout.x + (*seen)[0] * layout.scale),
                   static_cast<int>(layout.y + (*seen)[1] * layout.scale));
        play.cancel();
    };
    // Wherever the bulkhead stands in the picture, its buttons come up in the middle and can be pressed: the original
    // centres them (0x569E10), so no panel at an edge hides them (STP-6287).
    const auto at_edges = [&] {
        const Camera before = play.camera;
        const int seg = world.span(Deck::kSub).end();
        for (int edge = 0; edge < 4; ++edge) {
            const auto near_edge = [&](const std::array<int, 2>& p) {
                const int ux = layout.ui_x(static_cast<int>(layout.x + p[0] * layout.scale)),
                          uy = layout.ui_y(static_cast<int>(layout.y + p[1] * layout.scale));
                if (ux < 0 || uy < 0 || ux >= layout.ui_width || uy >= layout.ui_height) return false;
                return (edge == 0   ? ux
                        : edge == 1 ? layout.ui_width - ux
                        : edge == 2 ? uy
                                    : layout.ui_height - uy) < 90;
            };
            // Moves the camera about until the right button on the bulkhead there brings them up.
            const auto open = [&] {
                for (int dx = -2400; dx <= 1600; dx += 100)
                    for (int dy = -1600; dy <= 1600; dy += 100) {
                        play.camera.position = {x + dx, y + dy, -1800};
                        play.settle(100);
                        for (int along = -5; along <= 5; ++along) {
                            const auto p = screen_of(play.seen(), {x, y + along * kCellSize, 0});
                            if (!p || !near_edge(*p)) continue;
                            play.point(static_cast<int>(layout.x + (*p)[0] * layout.scale),
                                       static_cast<int>(layout.y + (*p)[1] * layout.scale));
                            play.cancel();
                            if (!play.hand.door_buttons(world).empty()) return true;
                            if (!play.hand.idle()) play.hand.cancel(world);
                        }
                    }
                return false;
            };
            const std::string where = "edge " + std::to_string(edge);
            check(open(), (where + ": buttons up").c_str());
            const size_t offered = play.hand.door_buttons(world).size();
            for (size_t i = 0; i < offered; ++i) {
                if (i > 0) check(open(), (where + ": buttons up again").c_str());
                const auto now = play.hand.door_buttons(world);
                if (i >= now.size()) break;
                const auto [rect, lock] = now[i];
                check(std::abs(rect.y + rect.h / 2 - layout.ui_height / 2) <= 1, (where + ": in the middle").c_str());
                // The management window lies over the middle: the button still gets the click.
                if (edge == 0) play.roster.toggle(), play.settle(100);
                click(rect, false);
                if (edge == 0) check(play.roster.over(), "under the management window"), play.roster.toggle();
                check(world.lock_order() && world.lock_order()->what == lock, (where + ": pressed").c_str());
                world.order_lock(seg, Deck::kSub, Lock::kCancel);
            }
            if (!play.hand.idle()) play.hand.cancel(world);
        }
        play.camera = before;
        play.settle(0);
    };
    at_edges();  // the button that breaks it open
    at_bulkhead();
    auto buttons = play.hand.door_buttons(world);
    check(buttons.size() == 1 && buttons[0].second == Lock::kBreach, "one button, to breach");
    if (buttons.empty()) return;
    shot("war-breach-button");
    click(buttons[0].first, false);
    check(world.lock_order() && world.lock_order()->what == Lock::kBreach, "ordered");
    for (int i = 0; i < 10 * kMinute && world.lock_order(); ++i) step(1);
    check(world.war().breached, "broken open");
    at_bulkhead();
    buttons = play.hand.door_buttons(world);
    check(buttons.size() == 2 && buttons[0].second == Lock::kCapture && buttons[1].second == Lock::kRelock,
          "take it or shut it");
    shot("war-capture-buttons");
    if (!play.hand.idle()) play.hand.cancel(world);
    at_edges();  // take it, shut it

    // Behind it the neighbour's segment, with what stands and walks there.
    World& foe = script.opponents()[0]->station();
    const int theirs = foe.segment_numbered(2) * kSegmentCellsAlong;
    lavotron(foe, 2);
    const int gor = resident(foe, "gor", 2, 17);
    step(16);
    check(world.span(Deck::kSub).forced[1] > 0 && world.span(Deck::kSub).forced[1] < kBulkheadOpen, "sliding");
    door("war-door-opening");
    step(kBulkheadOpen / 16);
    check(world.span(Deck::kSub).forced[1] == kBulkheadOpen, "open");
    door("war-door-broken");
    // The floor behind the bulkhead is drawn: the picture is not black there.
    {
        play.camera.position = {world.span(Deck::kSub).end_cell() * kCellSize - 1700.0f, 16.0f * kCellSize, -650};
        play.camera.yaw = 1536, play.camera.pitch = 120;
        play.settle(0);
        play.deck = Deck::kMid, play.view(0, false), play.deck = Deck::kSub;
        Image out(1280, 960);
        compose(play.view(world.round() / 6.0, false), out);
        const Vec3 behind{(world.span(Deck::kSub).end_cell() + 1.5f) * kCellSize, 16.5f * kCellSize, 0};
        const auto at = screen_of(play.seen(), behind);
        check(at.has_value(), "the spot is in view");
        if (at) {
            const uint32_t pixel = out.at(static_cast<int>(layout.x + (*at)[0] * layout.scale),
                                          static_cast<int>(layout.y + (*at)[1] * layout.scale));
            check((pixel & 0xFFFFFF) != 0, "floor behind the forced door");
        }
    }
    play.hand.cancel(world);  // the buttons of the bulkhead are still up
    // A click on somebody over there calls a fighter.
    const Peep* const other = foe.peep(gor);
    check(other, "the gor is there");
    if (other) {
        const float ox = (world.span(Deck::kSub).end_cell() - theirs + other->x + 0.5f) * kCellSize,
                    oy = (other->y + 0.5f) * kCellSize;
        play.camera.position = {ox, oy, -1800};
        play.camera.yaw = 0, play.camera.pitch = 400;
        play.settle(100);  // past the blend from the camera before
        const auto at = screen_of(play.seen(), {ox, oy, -100});
        check(at.has_value(), "the gor in view");
        if (at) {
            play.point(static_cast<int>(layout.x + (*at)[0] * layout.scale),
                       static_cast<int>(layout.y + (*at)[1] * layout.scale));
            play.press();
            check(foe.called(foe.side_for(0)) == 1, "one fighter called over there");
            shot("war-target-over-there");
            play.cancel();
            check(foe.called(foe.side_for(0)) == 0, "and off again");
        }
    }
}

// A saved game keeps who is at war and a lock that is being worked, and goes on alike.
RE_TEST_DATA(war_saved_game_keeps_a_running_breach) {
    Front f(game_dir);
    World& world = f.world;
    f.script.set_foe(world, 1, true);
    Front::guard(world);
    check(world.order_lock(world.segment_numbered(2), Deck::kSub, Lock::kBreach), "ordered");
    f.step(30 * World::kRoundsPerSecond);
    check(world.lock_order() && world.lock_order()->worked > 0, "under way");
    const Bytes saved = f.state();

    World loaded(f.dir, 6, f.start());
    MissionRun again(f.dir, 6);
    Reader in(saved);
    Archive a(in);
    loaded.archive(a);
    again.archive(a);
    check(in.done(), "read to the end");
    Bytes state;
    Archive out(state);
    loaded.archive(out);
    again.archive(out);
    check(state == saved, "loaded it is the same");
    // Only until then: the opponent takes the segment or shuts the door again soon after.
    for (int i = 0; i < 2 * kMinute && !world.war().breached; ++i) {
        f.step(1);
        loaded.step();
        again.step(loaded);
    }
    check(world.war().breached && loaded.war().breached == world.war().breached, "both get through");
}
