#include "station_play.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "world/projection.h"

namespace startopia {
namespace {

// The original's TOOLTIP_DELAY.
constexpr double kTooltipSeconds = 0.5;

}  // namespace

bool StationPlay::over_interface(const std::vector<Layer>& layers) const {
    return std::any_of(layers.begin(), layers.end(), [&](const Layer& layer) {
        const re::ViewRect& r = layer.dst;
        const int x = mouse_x_ - r.x, y = mouse_y_ - r.y;
        return x >= 0 && y >= 0 && x < r.w && y < r.h &&
               layer.image->at(x * layer.image->w / r.w, y * layer.image->h / r.h) >> 24 > 1;
    });
}

void StationPlay::draw_hover(const std::vector<std::string>& name, double seconds, std::vector<Layer>& out) {
    if (name != hovered_) hovered_ = name, hovered_since_ = seconds;
    if (!name.empty() && seconds - hovered_since_ >= kTooltipSeconds)
        panel.draw_label(name, layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_), out);
}

// The original's white line from the tutorial panel to what it speaks of: down, across, down.
void StationPlay::draw_pointer(std::vector<Layer>& out) {
    const std::optional<Tutorial>& tutorial = script.tutorial();
    if (!tutorial) return;
    const Tutorial& t = *tutorial;
    std::optional<std::array<int, 2>> to;  // window pixels
    const auto at_rect = [&](const Rect& r) {
        const re::ViewRect v = layout_.place(r);
        to = std::array<int, 2>{v.x + v.w / 2, v.y + v.h / 2};
    };
    std::optional<Rect> button;
    if (t.what == "opencratebutton") button = hand.crate_icon(world);
    if (t.what == "roompanelokbutton") button = hand.accept_button(world);
    if (t.what == "addfurniturebutton") button = hand.edit_button(world);
    if (t.what == "segmentdoor") button = hand.door_button();
    if (t.what == "managementoverview" && roster.is_open()) button = roster.tab(Roster::Tab::kOverview);
    if (!button) button = panel.widget(t.what);
    // A point on the deck in view.
    const auto at_grid = [&](float x, float y, float height) {
        if (const auto seen = screen_of(shown_, {x * kCellSize, y * kCellSize, -height}))
            to = std::array<int, 2>{static_cast<int>(layout_.x + (*seen)[0] * layout_.scale),
                                    static_cast<int>(layout_.y + (*seen)[1] * layout_.scale)};
    };
    if (button) {
        at_rect(*button);
    } else if (t.what == "segmentdoor") {
        // The bulkhead that has a button: to be bought, or at war broken open.
        const Span& own = world.span(deck);
        if (!world.locks(deck, own.end()).empty())
            at_grid(static_cast<float>(own.end_cell()), kSegmentCellsAcross / 2.0f, 100);
        else if (!world.locks(deck, own.first - 1).empty())
            at_grid(static_cast<float>(own.first_cell()), kSegmentCellsAcross / 2.0f, 100);
    } else if (t.what.compare(0, 9, "findroom ") == 0) {
        for (const Room& room : world.rooms()) {
            if (room.at.deck != deck || room.at.type != t.what.substr(9)) continue;
            at_grid(room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f, 0);
            break;
        }
    } else if (t.what.compare(0, 9, "findpeep ") == 0) {
        for (const Peep& p : world.peeps()) {
            if (p.deck != deck || p.race != t.what.substr(9)) continue;
            at_grid(p.x + 0.5f, p.y + 0.5f, 100);
            break;
        }
    } else if (t.what.compare(0, 13, "findportable ") == 0) {
        for (const PortablePlacement& p : world.portables) {
            const std::string name = p.type + " " + (p.content.empty() ? "" : p.content + " ");
            if (p.deck != deck || name.compare(0, t.what.size() - 12, t.what.substr(13) + " ") != 0) continue;
            at_grid(p.x + 0.5f, p.y + 0.5f, 100);
            break;
        }
    }
    if (!to) return;
    const re::ViewRect from = layout_.place(panel.tutorial_window());
    const int x0 = from.x + from.w / 2, y0 = from.y + from.h, x1 = (*to)[0], y1 = (*to)[1];
    const int w = std::max(2, static_cast<int>(layout_.ui * 3));
    if (y1 > y0) {
        const int y = (y0 + y1) / 2;
        out.push_back({&white_, {x0, y0, w, y - y0}});
        out.push_back({&white_, {std::min(x0, x1), y, std::abs(x1 - x0) + w, w}});
        out.push_back({&white_, {x1, y, w, y1 - y}});
    } else if (x1 < from.x) {
        // Beside the panel, as to the drawer: across, up, across.
        const int side = from.y + from.h / 2, x = (from.x + x1) / 2;
        out.push_back({&white_, {x, side, from.x - x, w}});
        out.push_back({&white_, {x, std::min(side, y1), w, std::abs(side - y1) + w}});
        out.push_back({&white_, {x1, y1, x - x1, w}});
    } else {
        return;  // behind the panel
    }
    if (!button) return;
    // A green frame around the button, thick and thin again every two seconds.
    const re::ViewRect on = layout_.place({button->x - 4, button->y - 4, button->w + 8, button->h + 8});
    const double swing = std::abs(std::fmod(this->seconds(), 2.0) - 1);
    const int thick = w + static_cast<int>(swing * std::max(0, std::min(on.w, on.h) / 2 - w));
    out.push_back({&green_, {on.x, on.y, on.w, thick}});
    out.push_back({&green_, {on.x, on.y + on.h - thick, on.w, thick}});
    out.push_back({&green_, {on.x, on.y + thick, thick, on.h - 2 * thick}});
    out.push_back({&green_, {on.x + on.w - thick, on.y + thick, thick, on.h - 2 * thick}});
}

// The exe, 0x6A4520: a reticle over every target, the larger and brighter the more fighters are called to it, with the
// number of those that have gone for it. It hangs 2 x ATTACKSPRITE_SIZE (100) over the higher of the target and
// ATTACKSPRITE_HEIGHT (256).
void StationPlay::draw_targets(std::vector<Layer>& out) {
    const auto reticle = [&](const World& of, int ours, float x, float y, float height, int calls, Peep::Job job,
                             int target) {
        const Vec3 middle{x * kCellSize, y * kCellSize, -(std::max(height, 256.0f) + 200)};
        const int at_most = std::min(calls, 9);
        const float half = 70 + 100.0f / 30 * static_cast<float>(at_most);
        const auto seen = screen_of(shown_, middle), edge = screen_of(shown_, middle + shown_.right() * half);
        if (!seen || !edge) return;
        const float px = layout_.x + (*seen)[0] * layout_.scale, py = layout_.y + (*seen)[1] * layout_.scale;
        const float r =
            std::hypot(static_cast<float>((*edge)[0] - (*seen)[0]), static_cast<float>((*edge)[1] - (*seen)[1])) *
            layout_.scale;
        const float unit = r / 32;  // of the picture's 64
        const auto put = [&](const Image& image, float left, float top, float w, float h) {
            out.push_back({&image,
                           {static_cast<int>(px + left * unit), static_cast<int>(py + top * unit),
                            static_cast<int>(w * unit), static_cast<int>(h * unit)}});
        };
        put(reticles_[static_cast<size_t>(std::clamp(at_most, 1, 3) - 1)], -32, -32, 64, 64);
        const int there = static_cast<int>(std::count_if(of.peeps().begin(), of.peeps().end(), [&](const Peep& p) {
            return p.side == ours && p.job == job && p.target == target;
        }));
        // The digits are drawn three quarters of their size.
        const auto digit = [&](int n, float middle_x) {
            const Image& image = digits_[static_cast<size_t>(n)];
            const float w = static_cast<float>(image.w) * 0.75f;
            put(image, middle_x - w / 2, -12, w, 24);
        };
        if (there > 9) digit(there / 10 % 10, -6), digit(there % 10, 6);
        if (there > 0 && there < 10) digit(there, 0);
    };
    // What the player's fighters are set on in a station: side is what they are there.
    const auto targets = [&](const World& of, int side, int shift, const std::function<bool(int)>& shows) {
        const size_t s = static_cast<size_t>(side);
        const float along = static_cast<float>(shift);
        for (const Peep& p : of.peeps())
            if (p.deck == deck && p.marked[s] && (p.side != side || p.spy) && shows(p.x) && !hidden(of, p))
                reticle(of, side, along + p.x + 0.5f, p.y + 0.5f, static_cast<float>(peep_size(p.race).height),
                        p.marked[s], Peep::Job::kAttack, p.number);
        for (const Muster& m : of.musters())
            if (m.deck == deck && m.side == side)  // one nobody is called to shows the smallest and faintest
                reticle(of, side, along + m.x + 0.5f, m.y + 0.5f, 0, m.marks, Peep::Job::kMuster, m.number);
        for (size_t i = 0; i < of.rooms().size(); ++i) {
            const Room& r = of.rooms()[i];
            if (r.at.deck == deck && r.marked[s] && r.built() && r.wear < kWearMost && shows(r.at.x))
                reticle(of, side, along + r.at.x + r.size.along / 2.0f, r.at.y + r.size.across / 2.0f, 0, r.marked[s],
                        Peep::Job::kSmash, static_cast<int>(i));
        }
    };
    targets(world, 0, 0, [](int) { return true; });
    for (const Beyond& b : beyond())
        targets(*b.world, b.world->side_for(0), b.shift, [&](int x) { return b.shows(x); });
}

}  // namespace startopia
