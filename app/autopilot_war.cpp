// The autopilot at the bulkheads: buying, breaking and taking segments, and the war around it.
#include <algorithm>

#include "autopilot.h"
#include "autopilot_parts.h"
#include "world/computer.h"

namespace startopia {

bool Autopilot::arm(const StationPlay& play, const Trade& trade) {
    // The reserve pays for two segments on each side. A crate that went into a hold stays there, the autopilot takes
    // nothing out of it: one more police crate than the two police droids it wants.
    constexpr int kPolice = 3, kDroids = 4;
    const World& world = play.world;
    const int reserve = play.mission == kSiren ? 20000 : 62000;
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        if (g.type != "scutter_crate") continue;
        const bool guard = g.content == kPoliceScutter;
        const bool wants = guard ? world.police_count() + world.cargo(g.type, g.content) < kPolice
                                 : world.scutter_count() + world.cargo(g.type, g.content) < kDroids;
        if (!g.stock || !wants || world.energy.stored - g.price < (guard ? 0 : reserve)) continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

std::optional<Autopilot::Point> Autopilot::find_bio_door(const StationPlay& play, int behind) {
    // The door is large and each look at it costs, so only some points are tried, clear of the panels.
    constexpr int kStep = 24;
    const Layout& l = play.layout();
    for (int y = 40; y < l.ui_height - 130; y += kStep)
        for (int x = 140; x < l.ui_width - 50; x += kStep) {
            const re::ViewRect at = l.place({x, y, 1, 1});
            if (!play.panel.over_hud(x, y) && play.bio_door_at(at.x, at.y) == behind) return Point{at.x, at.y};
        }
    return std::nullopt;
}

bool Autopilot::at_bulkhead(const StationPlay& play, int side, Lock what) {
    const World& world = play.world;
    for (const auto& [rect, lock] : play.hand.door_buttons(world))
        if (lock == what) {
            click(play, rect);
            last_click_round_ = world.round();
            say("round " + std::to_string(world.round()) +
                (what == Lock::kBreach    ? ": breaks a bulkhead open"
                 : what == Lock::kCapture ? ": takes a segment"
                                          : ": opens a segment"));
            return true;
        }
    if (const std::optional<Rect> button = play.hand.door_button(); button && what == Lock::kBuy) {
        click(play, *button);
        say("round " + std::to_string(world.round()) + ": opens a segment");
        return true;
    }
    const Span& own = world.span(play.deck);
    const int end = side < 0 ? own.first_cell() : own.end_cell() - 1;
    const std::optional<Point> door = play.deck == Deck::kBio
                                          ? find_bio_door(play, side < 0 ? own.first - 1 : own.end())
                                          : find(play, 0, [=](const Vec3& at) {
                                                return cell_of(at.x) == end && cell_of(at.y) >= 2 && cell_of(at.y) < 14;
                                            });
    if (door) {
        send_({Input::Kind::kMove, (*door)[0], (*door)[1]});
        right_click();
    } else {
        click_floor(play, 0, end + 0.5f, 8.5f, [](const Vec3&) { return false; });  // only the camera moves
    }
    return true;
}

bool Autopilot::conquer(const StationPlay& play) {
    const World& world = play.world;
    // In mission 10 one thing at a time, so that the view stays on the deck of the lock.
    if (play.mission == kSiren && world.lock_order()) return false;
    // The war is fought on the sub deck. Mission 10 ends with all 48 decks in its hands: once the last opponent is out
    // it goes on to the other two.
    Deck deck = Deck::kSub;
    if (play.mission == kSiren && opponents_left(world) == 0) {
        for (const Deck other : {Deck::kBio, Deck::kMid, Deck::kSub})
            if (world.span(other).count < 16) deck = other;
        // What the beaten still hold is had for the lock alone: that comes before anything that is bought.
        for (const Deck other : {Deck::kBio, Deck::kMid, Deck::kSub})
            for (int n = -kGridSegmentsBefore; n < kGridSegments - kGridSegmentsBefore; ++n) {
                const int holder = world.neighbour(other, n);
                if (holder >= 0 && holder != world.player()) deck = other;
            }
    }
    if (play.deck != deck) {
        if (deck == Deck::kBio)
            click(play, play.panel.deck_button(3));
        else
            send_({Input::Kind::kChar, 0, 0, deck == Deck::kSub ? '1' : '2'});
        wait_ = kAfterClick;
        return true;
    }
    const Span& own = world.span(deck);
    // The nearer of the two opponents, over the segments that nobody holds.
    int side = 0, gap = 16;
    for (const int way : {1, -1}) {
        const int next = way > 0 ? own.end() : own.first - 1;
        for (int k = 0; k < gap && World::on_grid(next + way * k); ++k) {
            const int other = world.neighbour(deck, next + way * k);
            if (other < 0) continue;
            if (other != world.player()) side = way, gap = k;
            break;
        }
    }
    // Nobody behind either end: the rest is empty land to buy.
    if (!side) side = world.can_open(deck, own.end()) ? 1 : world.can_open(deck, own.first - 1) ? -1 : 0;
    if (!side) return false;
    const int next = side > 0 ? own.end() : own.first - 1;
    const int other = world.neighbour(deck, next);
    if (play.roster.is_open() && (other < 0 || world.war().at(world.player(), other))) {
        click(play, play.panel.alien_button());  // shut the window again
        return true;
    }
    if (other < 0) {
        if (!world.can_open(deck, next) || world.energy.stored < world.segment_price()) return false;
        step_ = "Opening a new segment";
        return at_bulkhead(play, side, Lock::kBuy);
    }
    if (world.lock_order() || !world.police_count()) return false;
    const std::vector<Lock> locks = world.locks(deck, next);
    const auto offers = [&](Lock what) { return std::find(locks.begin(), locks.end(), what) != locks.end(); };
    if (offers(Lock::kCapture)) {
        step_ = "Taking the segment";
        return at_bulkhead(play, side, Lock::kCapture);
    }
    if (offers(Lock::kBreach)) {
        step_ = "Breaking the bulkhead open";
        return at_bulkhead(play, side, Lock::kBreach);
    }
    // Still friends: the switch in the overview of the management window.
    step_ = "Declaring war";
    if (!play.roster.is_open())
        click(play, play.panel.alien_button());
    else if (play.roster.open_tab() != Roster::Tab::kOverview)
        click(play, play.roster.tab(Roster::Tab::kOverview));
    else {
        int row = 0;
        for (int k = 1; k < other; ++k) row += !world.war().is_out(k);
        click(play, play.roster.foe(row));
        say("round " + std::to_string(world.round()) + ": declares war");
    }
    return true;
}

bool Autopilot::switch_on(const StationPlay& play) {
    const World& world = play.world;
    const auto off = [](const Room& r) {
        return r.built() && !r.switched_on && r.at.deck == Deck::kSub &&
               (r.at.type == "berth" || r.at.type == "vendor" || r.at.type == "lavotron" || r.at.type == "sick_bay");
    };
    const auto room = std::find_if(world.rooms().begin(), world.rooms().end(), off);
    if (room == world.rooms().end()) return false;
    step_ = "Switching a room on";
    const int open = play.hand.panel_room();
    if (play.deck != Deck::kSub) {
        send_({Input::Kind::kChar, 0, 0, '1'});
    } else if (open >= 0 && off(world.rooms()[static_cast<size_t>(open)])) {
        click(play, Hand::button(Hand::kPower, play.layout().ui_width, play.layout().ui_height));
        return true;
    } else {
        // A right click opens the window of the room, if nobody stands where it goes.
        const Footprint f = room_footprint(room->at);
        const std::optional<Point> at = find(play, 0, [&](const Vec3& spot) {
            const int x = cell_of(spot.x), y = cell_of(spot.y);
            return world.room_at(Deck::kSub, x, y) == &*room &&
                   std::none_of(world.peeps().begin(), world.peeps().end(),
                                [&](const Peep& p) { return std::abs(p.x - x) < 3 && std::abs(p.y - y) < 3; });
        });
        if (at) {
            send_({Input::Kind::kMove, (*at)[0], (*at)[1]});
            right_click();
        } else {  // the camera goes there
            click_floor(play, 0, room->at.x + f.along / 2.0f, room->at.y + f.across / 2.0f,
                        [](const Vec3&) { return false; });
        }
    }
    wait_ = kAfterClick;
    return true;
}

}  // namespace startopia
