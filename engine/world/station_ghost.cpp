// What the player holds before it is built: the blueprint and the ghost.

#include <algorithm>
#include <array>
#include <cmath>

#include "formats/dds.h"
#include "world/station_parts.h"
#include "world/station_rooms.h"

namespace startopia {
namespace {

// Brighter where it stands upright, as the original's lamps make it. assumption: by eye.
float shade(const WorldTriangle& t) {
    const Vec3 a = t.c[1].p - t.c[0].p, b = t.c[2].p - t.c[0].p;
    const Vec3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const float length = std::sqrt(dot(n, n));
    return length > 0 ? 1 - 0.45f * std::abs(n.z) / length : 1;
}

// What reaches below the floor would stick out in front of the sheet once it is drawn nearer to the eye.
void stay_above_floor(std::vector<WorldTriangle>& model) {
    for (WorldTriangle& t : model)
        for (WorldCorner& c : t.c) c.p.z = std::min(c.p.z, 0.0f);
}

}  // namespace

// The two passes of the exe's 0x5BD0B0: the model in a see-through grey, a little smaller and nearer to the eye, then
// the same in blue or red where the first one does not hide it: that leaves its outline.
void blueprint_model(std::vector<WorldTriangle> model, const std::vector<Vec3>& origins, bool fits,
                     std::map<std::string, Image>& textures, const Camera& camera, std::vector<Triangle>& over) {
    constexpr float kNearer = 0.1f, kSmaller = 0.88f;  // EBE_OUTLINE_OFFSET, EBE_OUTLINE_SCALE
    constexpr int kModelAlpha = 0x37;
    constexpr uint32_t kOutline[] = {0x800000, 0x000080};
    const auto seen = view_of(camera);
    const std::array<float, 3> white{1, 1, 1};
    stay_above_floor(model);
    const Image& grey = solid(textures, 0xFFFFFF, kModelAlpha);
    const Image& line = solid(textures, kOutline[fits], 255);
    draw_model(
        model, origins,
        [&](const WorldTriangle& t, const WorldCorner& c, const Vec3& origin) {
            const Vec3 o = seen(origin);
            const float s = shade(t);
            return ViewCorner{o * (1 - kNearer) + (seen(c.p) - o) * kSmaller, 0, 0, {s, s, s}};
        },
        [&](const WorldTriangle&) { return &grey; }, true, over);
    draw_model(
        model, origins,
        [&](const WorldTriangle&, const WorldCorner& c, const Vec3&) { return ViewCorner{seen(c.p), 0, 0, white}; },
        [&](const WorldTriangle&) { return &line; }, false, over);
}

// The exe: the sheet 0x5BD470, the models 0x5BD0B0.
void StationScene::draw_ghost(Parts& parts, const Camera& camera, double seconds, const Ghost& ghost,
                              std::vector<Triangle>& sheet, std::vector<Triangle>& over) {
    constexpr int kRimAlpha = 128;
    // Measured in a video of the original: the code that draws the rim is not found.
    constexpr uint32_t kRim[] = {0x8C1400, 0x1E1E91};
    constexpr std::array<float, 3> kPieceLight[] = {{1, 0.2f, 0.15f}, {0.25f, 0.25f, 1}};
    constexpr float kPictureCells = 6;  // ROOM_DRAGABLE_REPEAT
    // The arrows (the exe, 0x6141A0 and 0x5D8640): this far out of a side and above the floor, and above the floor over
    // a glowing cone where a piece is used from.
    constexpr float kArrowOut = kCellSize / 2, kArrowHeight = 128, kUseHeight = 32;

    const auto seen = view_of(camera);
    const auto flat = [&](int x, int y, float z, const Image& picture, std::vector<Triangle>& out, const auto& light,
                          const auto& uv) {
        for (const WorldTriangle& t : tile(x, y, z, 0, picture)) {
            ViewCorner c[3];
            for (int i = 0; i < 3; ++i) {
                const std::array<float, 2> at = uv(t.c[i].p.x / kCellSize, t.c[i].p.y / kCellSize);
                c[i] = {seen(t.c[i].p), at[0], at[1], light};
            }
            clip_and_project(c, &picture, out, picture.translucent);
        }
    };
    const std::array<float, 3> white{1, 1, 1};
    const auto still = [](float, float) { return std::array<float, 2>{}; };
    const auto on_deck = [&](int x, int y) {
        return parts.span.has(segment_of(x)) && y >= 0 && y < kSegmentCellsAcross;
    };
    const Area area{ghost.x, ghost.y, ghost.along, ghost.across};
    const bool plan = ghost.look != Ghost::kCells && ghost.look != Ghost::kPiece;

    // The arrows come last, over what they belong to: first the glow and the arrow where a piece is used from, else
    // those at the sides of a plan.
    const auto arrows = [&] {
        std::vector<Transform> at;
        const float middle_x = (area.x + area.along / 2.0f) * kCellSize,
                    middle_y = (area.y + area.across / 2.0f) * kCellSize;
        const Vec3 sides[] = {{middle_x, area.y * kCellSize - kArrowOut, -kArrowHeight},
                              {(area.x + area.along) * kCellSize + kArrowOut, middle_y, -kArrowHeight},
                              {middle_x, (area.y + area.across) * kCellSize + kArrowOut, -kArrowHeight},
                              {area.x * kCellSize - kArrowOut, middle_y, -kArrowHeight}};
        for (int side = 0; side < 4; ++side)
            if (ghost.arrows & 1 << side) at.push_back({sides[side], side * 512.0f});
        if (ghost.look == Ghost::kPiece && ghost.room && !ghost.room->fittings.empty()) {
            const Fitting& piece = ghost.room->fittings.front();
            const Image& glow = load_glow(parts.textures, parts.data, parts.data, "glow.tga");
            const std::array<float, 3> tint =
                ghost.fits ? std::array<float, 3>{0, 0, 0.5f} : std::array<float, 3>{0.5f, 0, 0};
            for (const UseSpot& use : fitting_uses(piece)) {
                const Vec3 spot{(piece.x + 0.5f + use.x) * kCellSize, (piece.y + 0.5f + use.y) * kCellSize, 0};
                draw_cone(camera, {spot, {0, 0, -64}, 128, 64, 16, 0.49f, 0}, tint, &glow, over);
                at.push_back({{spot.x, spot.y, -kUseHeight}, use.quarter_turns * 512.0f});
            }
        }
        if (at.empty()) return;
        std::vector<WorldTriangle> solid_arrows;
        std::vector<Moving> none_moving;
        std::vector<BlinkingLight> none_blinking;
        Builder arrow(parts.data, parts.textures, parts.models, parts.lamps, solid_arrows, none_moving, none_blinking);
        arrow.plain = &solid(parts.textures, 0xFFFFFF, 255);  // the model has no pictures: its light is its colour
        // The other mesh of the file is a helper box.
        for (const Transform& where : at) arrow.model(parts.data + "arrows/", "arrows.SSM", where, {"Box01"});
        for (const WorldTriangle& t : solid_arrows) {
            // ponytail: how the exe lights them is not looked up; the tan of its pictures, the sides darker.
            const bool top = std::abs(t.c[0].p.z - t.c[1].p.z) < 1 && std::abs(t.c[0].p.z - t.c[2].p.z) < 1;
            const float shade = top ? 1.0f : 0.4f;
            ViewCorner c[3];
            for (int i = 0; i < 3; ++i) c[i] = {seen(t.c[i].p), 0, 0, {0.54f * shade, 0.48f * shade, 0.38f * shade}};
            clip_and_project(c, t.texture, over, false);
        }
    };

    // The rim, or the cells of what has no sheet.
    const int margin = ghost.look == Ghost::kPlan ? 1 : 0;
    const Image& colour = solid(parts.textures, kRim[ghost.fits], kRimAlpha);
    const bool rim = ghost.look != Ghost::kConfirmed && ghost.look != Ghost::kSheet;
    for (int y = area.y - margin; rim && y < area.y + area.across + margin; ++y)
        for (int x = area.x - margin; x < area.x + area.along + margin; ++x)
            if (on_deck(x, y) && !(plan && covers(area, x, y)))
                flat(x, y, plan ? -kBlueprintHeight / 2 : -kBlueprintHeight - 2, colour, over, white, still);
    if (!ghost.room) return arrows();
    const RoomPlacement& room = *ghost.room;
    const bool free = room_scalable(room.type);

    if (plan) {
        const Image& picture = load_texture(parts.textures, parts.data, parts.data + "blueprint/",
                                            "blueprint0" + std::to_string(room_number(room.type) % 4 + 1) + ".tga");
        // Once over a room of fixed size, turned with it; every six cells of the deck under one of free size.
        const auto uv = [&](float x, float y) -> std::array<float, 2> {
            if (free) return {x / kPictureCells, y / kPictureCells};
            const float u = (x - area.x) / area.along, v = (y - area.y) / area.across;
            switch (room.quarter_turns & 3) {
                case 1:
                    return {v, u};
                case 2:
                    return {-u, -v};
                case 3:
                    return {-v, -u};
                default:
                    return {u, v};
            }
        };
        // Red is what is left of the picture; the cells in the way swell up and down, once in 32 rounds.
        const double round = std::fmod(seconds * World::kRoundsPerSecond, 32.0);
        const int swell = static_cast<int>((std::sin(round * 2 * kPi / 32) + 1) * 0x7F / 2);
        for (int y = area.y; y < area.y + area.across; ++y)
            for (int x = area.x; x < area.x + area.along; ++x) {
                // A piece of furniture brings its own floor.
                const bool taken = std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    const auto cells = fitting_cells(p, true);
                    return brings_floor(p.type) &&
                           std::find(cells.begin(), cells.end(), std::array<int, 2>{x, y}) != cells.end();
                });
                if (taken || !on_deck(x, y)) continue;
                const bool blocked = std::find(ghost.blocked.begin(), ghost.blocked.end(), std::array<int, 2>{x, y}) !=
                                     ghost.blocked.end();
                const float red = static_cast<float>(0x40 | (blocked ? swell : 0)) / 0x80;
                flat(x, y, -kBlueprintHeight, picture, sheet, ghost.fits ? white : std::array<float, 3>{red, 0, 0}, uv);
            }
    }

    if (ghost.look == Ghost::kSheet) return;

    std::vector<WorldTriangle> model;
    std::vector<Vec3> origins;
    std::vector<Lamp> lamps;
    std::vector<Moving> moving;
    std::vector<BlinkingLight> blinking;
    std::vector<Fitting> droids;
    Builder builder(parts.data, parts.textures, parts.models, lamps, model, moving, blinking);
    builder.origins = &origins;
    const auto free_room = [&](const FreeParts& shown) {
        if (room.type == "brig")
            build_brig(builder, parts.data, room, shown);
        else
            build_free(builder, parts.data, room, droids, shown);
    };
    if (ghost.look == Ghost::kPiece) {
        free_room({false, false, true, true});
    } else if (free) {
        free_room({true, ghost.look == Ghost::kConfirmed, false, false});
    } else {
        RoomPlacement whole = room;
        whole.stage = 0;  // with the parts that move once it stands
        build_rigid(builder, parts.data, whole);
    }
    if (ghost.look != Ghost::kPiece) {
        blueprint_model(std::move(model), origins, ghost.fits, parts.textures, camera, over);
        return arrows();
    }
    stay_above_floor(model);
    const std::array<float, 3> tint = kPieceLight[ghost.fits];
    draw_model(
        model, origins,
        [&](const WorldTriangle& t, const WorldCorner& c, const Vec3&) {
            const float s = shade(t);
            return ViewCorner{seen(c.p), c.u, c.v, {tint[0] * s, tint[1] * s, tint[2] * s}};
        },
        [&](const WorldTriangle& t) { return &faded(parts.textures, *t.texture, 6); }, true, over);
    arrows();
}

}  // namespace startopia
