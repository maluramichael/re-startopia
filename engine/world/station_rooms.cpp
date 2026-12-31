#include "world/station_rooms.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include "world/land.h"

namespace startopia {

std::array<RecyclerPart, 4> recycler_arm(const Transform& room, const std::array<float, 3>& angles) {
    const float turn = -(angles[0] + 512);
    const Transform foot{room.apply({0, kCellSize, 0}), turn};
    const auto on = [&](const Vec3& p) { return foot.apply(p); };
    const Transform lower{on({0, 26, -451}), turn, 1, angles[1]};
    const Transform upper{lower.apply({228, 0, 0}), turn, 1, angles[1] + angles[2]};
    const Transform ray{upper.apply({-1, 1, 0}), turn, 1, angles[1] + angles[2]};
    return {{{"arm base", {on({0, 0, -334}), turn}}, {"arm01", lower}, {"arm02", upper}, {"ray", ray}}};
}
std::vector<RecyclerPart> recycler_parts(const Transform& room, const RecyclerPose& pose) {
    std::vector<RecyclerPart> out;
    Transform pile = room;
    pile.offset.z -= static_cast<float>(std::min(pose.units + 5, 345));
    out.push_back({"junk pile", pile});
    const Vec3 middle = room.apply({0, kCellSize, 0});
    for (int i = 0; i < 4; ++i) {
        const float open = static_cast<float>(pose.doors[static_cast<size_t>(i)]);
        const Transform side{middle, i * 512.0f};
        out.push_back({"door", {side.apply({0, -172 + open / 2, -238 - open / 4}), side.turn, 1, 0, open}});
    }
    for (const RecyclerPart& part : recycler_arm(room, pose.angles)) out.push_back(part);
    return out;
}
std::array<Vec3, 2> muzzle(const Transform& ray) {
    return {ray.apply({1, 50, 0}), ray.rotate({0, 0, -345})};
}

namespace {

// Where each room's model lies. only: the meshes to draw, empty for all.
struct RoomModel {
    const char *type, *folder, *file;
    std::vector<std::string> only;
};
const RoomModel& room_model(const std::string& type) {
    static const RoomModel models[] = {
        {"collector", "Collector/", "collector.SSM", {}},
        {"collector_node", "flag/", "flag.SSM", {}},
        {"port", "Portal/", "portal.SSM", {}},
        // The others move: recycler_parts().
        {"recycler", "Recycler/", "recycler.SSM", {"junk yard", "junk yard inner", "below"}},
        {"satcom", "SatComs/", "satcoms.SSM", {}},
        {"dry_dock", "DryDock/", "drydock.SSM", {}},
        {"workshop", "Workshop/", "workshop.SSM", {}},
        {"cargo_bay", "Cargo/", "cargo.SSM", {}},
        // The column itself; the other meshes are boxes of its skeleton. Built, it is a figure: figures().
        {"gunner", "gunner/", "gunner.SSM", {"gunner body"}},
        {"charger", "Charger/", "charger.ssm", {}},
        {"vendor", "Vending/", "vending.SSM", {}},
        {"securitycontrol", "weaponcontrol/", "weapons room.SSM", {}},
        // Once built its lamp says whether somebody is in: StationScene::view().
        {"lavotron", "refresh/", "refresh.SSM", {"refresh door", "refresh", "refresh fan", "refresh vacant", "below"}},
        // Once built its door and windows move: StationScene::view().
        {"hotel_one", "Hotels/", "1star.SSM", {}},
        {"hotel_two", "Hotels/", "2star.SSM", {"hotel", "below"}},
        {"hotel_three", "Hotels/", "3star.SSM", {"hotel", "below"}},
        // One model holds all six shops, in the order of their numbers.
        {"shop_music", "shops/", "shops.SSM", {"shop01", "shop door01", "curb", "below"}},
        {"shop_general", "shops/", "shops.SSM", {"shop06", "shop door06", "curb", "below"}},
        // Once built its door moves, and the windows go over what is seen through them: StationScene::view().
        {"holosuite", "holo/", "holo.SSM", {}},
        // Once built the creature moves in it: StationScene::view().
        {"orophux", "orophux/", "orphuxenclosure.SSM", {}},
        // Once built its wheel turns: StationScene::view().
        {"casino", "casino/", "casino.SSM", {}},
        // Its water is an effect: StationScene::view().
        {"fountain", "plaza/", "fountain.SSM", {}},
        {"plaza_bench", "plaza/", "bench.ssm", {}},
        {"plaza_lamp", "plaza/", "streetlamp.ssm", {}},
        {"litter_bin", "bin/", "bin.SSM", {}},
        {"temple", "temple/", "temple.SSM", {"alter", "crystal"}},
        {"viewing_gallery",
         "gallery/",
         "gallery.SSM",
         {"gallery", "riser01", "riser02", "riser03", "below", "door left", "door right"}},
        {"father_zeodorus", "plaza/", "statue monk.SSM", {}},
        {"tower", "plaza/", "tower.SSM", {}},
        {"monument", "plaza/", "monument.SSM", {}},
        // One model holds all the art pieces.
        {"gnmerich", "plaza/sculpture/", "sculpture.SSM", {"GNMERICH"}},
        {"kategukhat", "plaza/sculpture/", "sculpture.SSM", {"KATEGUKHAT"}},
        {"legacy", "plaza/sculpture/", "sculpture.SSM", {"laavins legacy"}},
        {"matter", "plaza/sculpture/", "sculpture.SSM", {"matterantimatter"}},
        {"mother", "plaza/sculpture/", "sculpture.SSM", {"mother and child"}},
        {"planetscape", "plaza/sculpture/", "sculpture.SSM", {"planetscape"}},
        {"endeavour", "plaza/sculpture/", "sculpture.SSM", {"spirit of endeavour"}},
        {"furies", "plaza/sculpture/", "sculpture.SSM", {"the furies"}},
        {"uplanter", "plaza/sculpture/", "sculpture.SSM", {"uplanter"}},
    };
    for (const RoomModel& model : models)
        if (type == model.type) return model;
    throw std::runtime_error("no model for the room " + type);
}

// The pieces every room of free size can have; all of them are in one model.
void furnish(Builder& scene, const std::string& data, const std::string& type, const Transform& where) {
    const std::string folder = data + "roomfurnish/", file = "furniturenew.SSM";
    if (type == "lavalamp") scene.model(folder, file, where, {"lavalamp", "lavaglass"});
    if (type == "teevee") scene.model(folder, file, where, {"fst"});
    if (type == "clock") {
        scene.model(folder, file, where, {"face"});
        // Pendulum and hands turn around the middle of the face.
        Transform middle = where;
        middle.offset = where.apply({0, -106, -179});
        scene.model(folder, file, middle, {"pendulum", "hourhand", "minutehand"});
    }
}

Transform cell_middle(int x, int y, int quarter_turns) {
    return {{(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0}, quarter_turns * 512.0f};
}

}  // namespace

Transform cell_place(const Fitting& piece) {
    Transform at = cell_middle(piece.x, piece.y, piece.quarter_turns);
    at.offset = at.apply({kCellSize / 2, kCellSize / 2, 0});
    return at;
}

bool covers(const Area& area, int x, int y) {
    return x >= area.x && x < area.x + area.along && y >= area.y && y < area.y + area.across;
}

void build_brig(Builder& scene, const std::string& data, const RoomPlacement& room, const FreeParts& parts) {
    const std::string folder = data + kPrisonFolder, file = kPrisonFile;
    const Footprint f = room_footprint(room);
    std::vector<bool> taken(static_cast<size_t>(f.along) * static_cast<size_t>(f.across));
    for (const Fitting& piece : room.fittings) {
        if (piece.type == "door") continue;
        if (piece.type != "cell") {
            if (parts.fittings) furnish(scene, data, piece.type, cell_middle(piece.x, piece.y, piece.quarter_turns));
            continue;
        }
        // One at the pointer may reach out of the room.
        for (const auto& cell : fitting_cells(piece))
            if (covers({room.x, room.y, f.along, f.across}, cell[0], cell[1]))
                taken.at(static_cast<size_t>((cell[1] - room.y) * f.along + cell[0] - room.x)) = true;
        if (!parts.fittings) continue;
        scene.model(folder, file, cell_place(piece), {"prison", "prison/floor", "lock"});
        if (room.stage < kStageBuilt) scene.model(folder, file, cell_place(piece), {"cell door"});
    }
    for (int j = 0; j < f.across; ++j)
        for (int i = 0; i < f.along; ++i) {
            const int x = room.x + i, y = room.y + j;
            if (parts.floor && !taken[static_cast<size_t>(j * f.along + i)])
                scene.model(folder, file, cell_middle(x, y, 0), {"Scene Root/floor"});
            const bool edge[4] = {j == 0, i == f.along - 1, j == f.across - 1, i == 0};
            const auto door = [&](int side) {
                return std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    return p.type == "door" && p.x == x && p.y == y && p.quarter_turns % 4 == side;
                });
            };
            // The corner is made for north and west.
            const auto corner = [&](int side) {
                const int before = (side + 3) % 4;
                return edge[side] && edge[before] && !door(side) && !door(before);
            };
            for (int side = 0; side < 4; ++side) {
                if (!edge[side] || !(door(side) ? parts.doors : parts.shell)) continue;
                if (corner(side))
                    scene.model(folder, file, cell_middle(x, y, side), {"corner"});
                else if (!corner((side + 1) % 4))
                    scene.model(folder, file, cell_middle(x, y, side), {door(side) ? "ramp" : "wall"});
            }
        }
}

bool brings_floor(const std::string& piece) {
    for (const char* type : {"door", "clock", "teevee", "lavalamp", "analysis_bin", "projector"})
        if (piece == type) return false;
    return true;
}

namespace {

// The laboratory's pieces each have a model of their own.
const char* lab_model(const std::string& piece) {
    constexpr std::pair<const char*, const char*> kModels[] = {{"analysis_bin", "bin.SSM"},
                                                               {"lab_bench", "bench.SSM"},
                                                               {"workstation", "workstation.SSM"},
                                                               {"microscope", "microscope.SSM"},
                                                               {"matter_replicator", "replicator.SSM"},
                                                               {"projector", "projector.SSM"}};
    for (const auto& [type, file] : kModels)
        if (piece == type) return file;
    return nullptr;
}

// The bars' models.
struct BarModel {
    const char *room, *folder, *file;
};
const BarModel& bar_model(const std::string& room) {
    static constexpr BarModel kModels[] = {{"rough_bar", "rough bar/", "divebar new.SSM"},
                                           {"cocktail_bar", "plazabar/", "plazabar new.SSM"},
                                           {"beer_bar", "bbar/", "bbar new.SSM"},
                                           {"slugpartment", "slugpartments/", "slugbardouble.SSM"}};
    for (const BarModel& model : kModels)
        if (room == model.room) return model;
    throw std::runtime_error("no model for the bar " + room);
}

// The model of a room of free size, below the data folder.
struct FreeModel {
    std::string folder, file;
};
FreeModel free_model(const std::string& room) {
    if (bar_room(room)) return {bar_model(room).folder, bar_model(room).file};
    if (room == "disco") return {"disco/", "disco double.SSM"};
    if (room == "sick_bay") return {"sickbay/", "sickbay double.SSM"};
    if (room == "love_nest") return {"Love/", "love.SSM"};
    if (room == "laboratory") return {"lab/", "lab new.SSM"};
    return {"bunk/", "bunk double.SSM"};
}

// The leaves of a door that hang on hinges of their own, in the line of the wall: so far left and right of the middle
// and so high (the exe, 0x627A90). The other rooms' leaves lie in the model where they belong.
struct Hinges {
    float aside = 0, height = 0;
};
std::optional<Hinges> door_hinges(const std::string& room) {
    if (room == "beer_bar") return Hinges{140, 160};
    if (room == "slugpartment") return Hinges{112, 0};
    return std::nullopt;
}

bool has_leaves(const std::string& room) {
    return room != "brig" && room != "rough_bar" && room != "cocktail_bar" && room != "love_nest";
}

}  // namespace

void build_leaves(Builder& scene, const std::string& data, const std::string& room, const Fitting& door,
                  const DoorPose& pose) {
    if (!has_leaves(room)) return;
    const FreeModel model = free_model(room);
    const Transform cell = cell_middle(door.x, door.y, door.quarter_turns & 3);
    const std::optional<Hinges> hinges = door_hinges(room);
    for (const bool left : {true, false}) {
        const float side = left ? 1.0f : -1.0f;
        const size_t first = scene.built().size();
        Transform leaf = cell;
        if (hinges) {
            leaf.offset = cell.apply({-side * hinges->aside, -kCellSize / 2, -hinges->height});
            leaf.turn += side * pose.turn;
        } else {
            leaf.offset = cell.apply({side * pose.slid, 0, 0});
        }
        scene.model(data + model.folder, model.file, leaf, {left ? "door left" : "door right"});
        // assumption: neither leaf shows beyond its cell. The original cuts only the left one there, 0x615BC0.
        if (!hinges && pose.slid > 0)
            cut_off(scene.built(), first, cell.rotate({-side, 0, 0}), cell.apply({side * kCellSize / 2, 0, 0}));
    }
}

void build_free(Builder& scene, const std::string& data, const RoomPlacement& room, std::vector<Fitting>& medidroids,
                const FreeParts& parts) {
    const bool sick = room.type == "sick_bay", love = room.type == "love_nest", lab = room.type == "laboratory";
    const bool bar = bar_room(room.type);
    const FreeModel model = free_model(room.type);
    const std::string folder = data + model.folder, &file = model.file;
    using Meshes = std::vector<std::string>;
    const Meshes frame = bar           ? Meshes{"door"}
                         : sick || lab ? Meshes{"frame left", "frame right"}
                         : love        ? Meshes{"frame"}
                                       : Meshes{"doorframe"};
    const Meshes corner = love || lab ? Meshes{"corner in", "corner out"} : Meshes{"corner"};
    // The walls of the three bars have one side only.
    const Meshes wall = room.type == "slugpartment" ? Meshes{"edge", "edge in"}
                        : bar                       ? Meshes{"edge"}
                                                    : Meshes{"wall in", "wall out"};
    const Footprint f = room_footprint(room);
    const auto at = [](int x, int y, int quarter_turns) {
        return Transform{{(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0}, quarter_turns * 512.0f};
    };

    // Cells whose floor a piece of furniture brings itself.
    std::vector<bool> taken(static_cast<size_t>(f.along) * static_cast<size_t>(f.across));
    const Area area{room.x, room.y, f.along, f.across};
    for (const Fitting& piece : room.fittings) {
        if (piece.type == "door") continue;
        const bool extra = piece.type == "clock" || piece.type == "teevee" || piece.type == "lavalamp";
        for (const auto& cell : fitting_cells(piece, true))
            if (brings_floor(piece.type) && covers(area, cell[0], cell[1]))
                taken[static_cast<size_t>((cell[1] - room.y) * f.along + cell[0] - room.x)] = true;
        if (!parts.fittings) continue;
        const Transform where = at(piece.x, piece.y, piece.quarter_turns);
        if (piece.type == "bunk")
            scene.model(folder, file, where, {"bunk base", "bunk base/floor", "bunk pod", "bunk door", "bunk inner"});
        else if (piece.type == "health_charts")  // its droid flies: view()
            scene.model(folder, file, where, {"monitor", "monitor/floor"}), medidroids.push_back(piece);
        else if (piece.type == "dispenser")
            scene.model(folder, file, where, {"dispenser", "dispenser/floor"});
        else if (piece.type == "medi_bed")
            scene.model(folder, "medidroid.SSM", where);
        else if (piece.type == "x_ray_machine")
            scene.model(folder, file, where, {"XRAYMACHINE", "XRAYMACHINE/floor"});
        else if (piece.type == "waiting_couch")
            scene.model(folder, file, where, {"waitingroomchair", "waitingroomchair/floor"});
        else if (piece.type == "love_chair")
            scene.model(folder, file, where, {"chair", "chair/floor"});
        else if (piece.type == "love_bench")
            scene.model(folder, file, where, {"bench", "bench/floor"});
        else if (bar && !extra) {
            // Counter and table; the rough bar's counter turns about a corner of its cells.
            Transform turning = where;
            const std::array<float, 2> centre = bar_point(piece);
            turning.offset = {centre[0] * kCellSize, centre[1] * kCellSize, 0};
            if (bar_table(piece.type))
                scene.model(folder, file, turning, {"table", "table/floor"});
            else  // the beer and cocktail bar's counters carry signs and lights
                scene.model(folder, file, turning, {"bar", "signs", "signs/signs01", "pillers"});
        } else if (const char* own = lab_model(piece.type))
            scene.model(data + "lab/", own, where);
        else if (extra)
            furnish(scene, data, piece.type, where);
    }
    for (int j = 0; j < f.across; ++j)
        for (int i = 0; i < f.along; ++i) {
            const int x = room.x + i, y = room.y + j;
            if (parts.floor && !taken[static_cast<size_t>(j * f.along + i)])
                scene.model(folder, file, at(x, y, 0), {"Scene Root/floor"});
            // The sides of the cell that are sides of the room: north, east, south, west.
            const bool edge[4] = {j == 0, i == f.along - 1, j == f.across - 1, i == 0};
            for (int side = 0; side < 4; ++side) {
                if (!edge[side]) continue;
                const bool door = std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    return p.type == "door" && p.x == x && p.y == y && p.quarter_turns % 4 == side;
                });
                if (door ? parts.doors : parts.shell) scene.model(folder, file, at(x, y, side), door ? frame : wall);
                if (door && parts.doors && parts.leaves) build_leaves(scene, data, room.type, {"door", x, y, side});
                // The corner piece is made for north west; it closes the gap where this side meets the one before it.
                if (parts.shell && edge[(side + 3) % 4]) scene.model(folder, file, at(x, y, side), corner);
            }
        }
}

RigidRoom build_rigid(Builder& scene, const std::string& data, const RoomPlacement& room) {
    const RoomModel& model = room_model(room.type);
    const std::string folder = data + model.folder;
    Transform at;
    at.turn = static_cast<float>(room.quarter_turns * 512);
    at.offset = room_position(room);
    // The gallery's window is the model's +y, where every other room has its front.
    if (room.type == "viewing_gallery") at.turn += 1024;
    // The floor is left out under a room that has a pit, and the pit says where the model's origin belongs.
    Vec3 pit_centre{};
    const bool pit = scene.pit(folder, model.file, pit_centre);
    const Vec3 shift = at.rotate(pit_centre);
    at.offset = {at.offset.x - shift.x, at.offset.y - shift.y, 0};
    // The monks level the land under their temple to the sea's height.
    if (room.type == "temple") at.offset.z = -kLandWaterLevel;
    std::vector<std::string> only = model.only;
    // Once it is built its droid and barrier move: StationScene::view().
    if (room.type == "cargo_bay" && room.stage >= kStageBuilt) {
        only = {"cargo base1", "below"};
        for (int slot = 0; slot < kCargoSlots; ++slot)
            only.push_back(std::to_string(slot / 10) + std::to_string(slot % 10));
    }
    // Once built the hotels' doors and windows and the lavotron's lamp move: StationScene::view().
    if (hotel_stars(room.type) && room.stage >= kStageBuilt) only = {"hotel", "below"};
    if (room.type == "lavotron" && room.stage >= kStageBuilt)
        only = {"refresh door", "refresh", "refresh fan", "below"};
    if (room.type == "holosuite" && room.stage >= kStageBuilt) only = {"holo", "below"};
    if (room.type == "casino" && room.stage >= kStageBuilt) only = {"casino", "below"};
    // Once built the gallery's shutters slide: view().
    if (room.type == "viewing_gallery" && room.stage >= kStageBuilt)
        only = {"gallery", "riser01", "riser02", "riser03", "below"};
    // A built column or temple is put together anew for every picture: view().
    if ((room.type != "gunner" && room.type != "temple") || room.stage < kStageBuilt)
        scene.model(folder, model.file, at, only);
    if (room.type == "recycler") {
        Transform machine = at;
        machine.offset = at.apply({0, kCellSize, 0});
        scene.model(folder, model.file, machine, {"recycler"});
        // Once it is built its parts move: StationScene::view().
        if (room.stage < kStageBuilt)
            for (const RecyclerPart& part : recycler_parts(at, {}))
                scene.model(folder, model.file, part.at, {part.mesh});
    }
    return {at, pit};
}

}  // namespace startopia
