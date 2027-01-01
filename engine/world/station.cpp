#include "world/station.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"
#include "world/effects.h"
#include "world/exterior.h"
#include "world/land.h"
#include "world/projection.h"
#include "world/script.h"
#include "world/station_mesh.h"
#include "world/station_parts.h"
#include "world/station_rooms.h"
#include "world/world.h"

namespace startopia {
// One colour, laid over the picture with so much of it.
const Image& solid(std::map<std::string, Image>& textures, uint32_t colour, int alpha) {
    const auto [it, added] = textures.emplace("solid:" + std::to_string(colour) + " " + std::to_string(alpha), Image());
    if (added) {
        it->second = Image(1, 1);
        uint32_t& p = it->second.px[0] = static_cast<uint32_t>(alpha) << 24;
        for (int shift = 0; shift < 24; shift += 8)
            p |= (colour >> shift & 255) * static_cast<uint32_t>(alpha) / 255 << shift;
        it->second.translucent = true;
    }
    return it->second;
}

namespace {

// The corners around what the pointer is on (the exe, 0x6A6530): the legs of a corner and its height over the floor.
constexpr float kMarkLeg = 100, kMarkHeight = 10;
struct FloorPiece {
    const char* name = nullptr;
    int turn = 0;
};

// The red line the original paints on the floor around a room: straight pieces on the four sides, corners between
// them. dx, dy: the cell, counted from the room's first one.
FloorPiece outline(int dx, int dy, int along, int across) {
    const bool left = dx == -1, right = dx == along, top = dy == -1, bottom = dy == across;
    const bool inside_x = dx >= 0 && dx < along, inside_y = dy >= 0 && dy < across;
    if (top && inside_x) return {"deck13.tga", 0};
    if (bottom && inside_x) return {"deck13.tga", 3};
    if (left && inside_y) return {"deck13.tga", 5};
    if (right && inside_y) return {"deck13.tga", 6};
    if (top && left) return {"deck09.tga", 3};
    if (top && right) return {"deck09.tga", 5};
    if (bottom && left) return {"deck09.tga", 6};
    if (bottom && right) return {"deck09.tga", 0};
    return {};
}

}  // namespace

Vec3 room_position(const RoomPlacement& room) {
    const Footprint f = room_footprint(room);
    return {(room.x + f.along / 2.0f) * kCellSize, (room.y + f.across / 2.0f) * kCellSize, 0};
}

Vec3 portable_position(const PortablePlacement& portable) {
    return {(portable.x + 0.5f) * kCellSize, (portable.y + 0.5f) * kCellSize, 0};
}

// Every crate is the same model in the picture of what it holds (the exe's list, 0x635A70).
std::string crate_skin(const std::string& type) {
    static const std::map<std::string, std::string> names{
        {"hard_plan_crate", "hardplan"},       {"scutter_crate", "scutter"},
        {"technology_crate", "technology"},    {"furniture_crate", "furniture"},
        {"furniture_plan_crate", "furniture"}, {"industrial_crate", "industrial"},
        {"medical_supply_crate", "medical"},   {"food_supply_crate", "food"},
        {"hardware_crate", "hardware"},        {"luxury_item_crate", "luxury"},
        {"damaged_goods_crate", "trashed"},    {"ore_crate", "ore"},
        {"alien_artifact_crate", "alien"},     {"black_market_goods_crate", "black market"}};
    const auto found = names.find(type);
    return "cargo types/" + (found == names.end() ? "dunno" : found->second) + ".tga";
}

// One piece out of the many of a rubbish model, by a number of its own (the exe, 0x402EA0). Junk is what the station
// was left with, litter what its guests drop.
void rubbish(Builder& scene, const std::string& data, bool junk, int number, const Transform& at) {
    static const std::vector<std::string> kJunk{"medi pak",  "plate01", "plate02", "pipe01",   "pipe02",      "knut",
                                                "drink can", "wheel",   "boot",    "glove",    "gloop",       "metal",
                                                "panel",     "packet",  "lid",     "big tank", "beaten panel"},
        kLitter{"carton",  "drinks can", "crisp bag", "cup",     "bag",     "paper08", "paper01",
                "paper02", "paper03",    "paper04",   "paper05", "paper06", "paper07"};
    const std::vector<std::string>& pieces = junk ? kJunk : kLitter;
    scene.model(data + "Garbage/", junk ? "garbage.SSM" : "vending garbage.SSM", at,
                {pieces[static_cast<size_t>(number) % pieces.size()]});
}

// A crate, and over it the mould of what has spoiled more than half (the exe, 0x5E2830 and its picture degen_trashed).
void crate_model(Builder& scene, const std::string& data, const PortablePlacement& crate, const Transform& at,
                 std::vector<WorldTriangle>& out, std::map<std::string, Image>& textures) {
    scene.skin = crate_skin(crate.type);
    scene.model(data + "Cargo/", "crate.SSM", at);
    if (const int mould = std::min(7, rot_look(crate))) {
        const size_t first = out.size();
        scene.skin = "cargo types/degen_trashed.tga";
        scene.model(data + "Cargo/", "crate.SSM", at);
        for (size_t i = first; i < out.size(); ++i)
            out[i].texture = &faded(textures, *out[i].texture, mould), out[i].blend = true;
    }
    scene.skin.clear();
}

StationScene::~StationScene() = default;

StationScene::StationScene(const std::string& game_dir, const MissionStart& start, uint32_t level_seed)
    : parts_(std::make_unique<Parts>()) {
    parts_->data = game_dir + "/data/";
    parts_->floor = lay_floor(level_seed);
    parts_->crate = load_ssm(read_file(parts_->data + "Cargo/crate.SSM"));
    parts_->pod = load_ssm(read_file(parts_->data + "Cargo/pod2 ani.SSM"));
    const auto pictures = [&](const Model& model, const std::string& folder, std::vector<const Image*>& out) {
        for (const Mesh& mesh : model.meshes)
            for (const Submesh& s : mesh.submeshes)
                out.push_back(s.texture.empty() ? nullptr
                                                : &load_texture(parts_->textures, parts_->data, folder, s.texture));
    };
    // By Figure::Model: folder, file, and the one mesh of it, if it is not all of them.
    constexpr const char* kActors[][3] = {{"", "scutter.ssm", ""},
                                          {"", "salt hog.ssm", ""},
                                          {"", "grey.ssm", ""},
                                          {"", "grekkatag.SSM", ""},
                                          {"", "zedem.ssm", ""},
                                          {"", "siren.ssm", ""},
                                          {"", "malesiren.ssm", ""},
                                          {"", "gor.ssm", ""},
                                          {"", "karmarama.ssm", ""},
                                          {"", "turk.ssm", ""},
                                          {"", "gem slug.ssm", ""},
                                          {"vermin/", "wreevilat.SSM", "wreevilat"},
                                          {"", "policescutter.SSM", "scut"},
                                          {"gunner/", "gunner.SSM", "gunner body"},
                                          {"", "penance suit.ssm", "body"},  // the others are boxes of its skeleton
                                          {"memau/", "memau.SSM", ""},
                                          {"droids/", "piano.SSM", "piano"}};  // so are these
    for (int i = 0; i < Figure::kModels; ++i) {
        const auto& [folder, file, only] = kActors[i];
        Model& model = parts_->actors[i] = load_ssm(read_file(parts_->data + folder + file));
        const std::string name = only;
        if (!name.empty())
            model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(),
                                              [&](const Mesh& mesh) { return mesh.name != name; }),
                               model.meshes.end());
        pictures(model, parts_->data + folder, parts_->actor_pictures[i]);
    }
    parts_->recycler = load_ssm(read_file(parts_->data + "Recycler/recycler.SSM"));
    for (const Mesh& mesh : parts_->recycler.meshes) {
        std::vector<const Image*>& own = parts_->recycler_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + "Recycler/", s.texture));
    }
    const auto room_parts = [&](Model& model, const std::string& folder, const std::string& file,
                                std::vector<std::vector<const Image*>>& out) {
        model = load_ssm(read_file(parts_->data + folder + file));
        for (const Mesh& mesh : model.meshes) {
            std::vector<const Image*>& own = out.emplace_back();
            for (const Submesh& s : mesh.submeshes)
                own.push_back(s.texture.empty()
                                  ? nullptr
                                  : &load_texture(parts_->textures, parts_->data, parts_->data + folder, s.texture));
        }
    };
    for (size_t i = 0; i < parts_->hotel.size(); ++i)
        room_parts(parts_->hotel[i], "Hotels/", std::to_string(i + 1) + "star.SSM", parts_->hotel_pictures[i]);
    room_parts(parts_->lavotron, "refresh/", "refresh.SSM", parts_->lavotron_pictures);
    room_parts(parts_->temple, "temple/", "temple.SSM", parts_->temple_pictures);
    room_parts(parts_->gallery, "gallery/", "gallery.SSM", parts_->gallery_pictures);
    room_parts(parts_->holo, "holo/", "holo.SSM", parts_->holo_pictures);
    room_parts(parts_->orophux, "orophux/", "orophux.SSM", parts_->orophux_pictures);
    room_parts(parts_->casino, "casino/", "casino.SSM", parts_->casino_pictures);
    constexpr std::array<const char*, 4> kPockets{nullptr, "casino06.tga", "casino07.tga", "casino08.tga"};
    constexpr std::array<const char*, 3> kStakes{nullptr, "casino06 light.tga", "casino07 light.tga"};
    parts_->watery = &load_glow(parts_->textures, parts_->data, parts_->data + "specialfx/", "watery.tga");
    const std::string casino = parts_->data + "casino/";
    for (size_t i = 1; i < kPockets.size(); ++i)
        parts_->casino_lights.pocket[i] = &load_texture(parts_->textures, parts_->data, casino, kPockets[i]);
    for (size_t i = 1; i < kStakes.size(); ++i)
        parts_->casino_lights.lamp[i] = &load_texture(parts_->textures, parts_->data, casino, kStakes[i]);
    // The model's plane of stars has no picture: here a fixed sprinkle of them. ponytail: the original draws it so
    // that they seem endlessly far.
    Image& stars = parts_->textures["stars"] = Image(256, 256);
    std::fill(stars.px.begin(), stars.px.end(), 0xFF000000);
    for (uint32_t i = 0, seed = 1; i < 400; ++i) {
        seed = seed * 214013 + 2531011;
        const uint32_t light = 80 + (seed >> 3) % 176;
        stars.px[(seed >> 16) % stars.px.size()] = 0xFF000000 | light << 16 | light << 8 | light;
    }
    for (size_t m = 0; m < parts_->gallery.meshes.size(); ++m) {
        Mesh& mesh = parts_->gallery.meshes[m];
        if (mesh.name != "stars") continue;
        for (Submesh& s : mesh.submeshes)
            for (Vertex& v : s.vertices) {
                v.u = mesh.points[v.point].x / 2304;
                v.v = mesh.points[v.point].z / 1792;
            }
        std::fill(parts_->gallery_pictures[m].begin(), parts_->gallery_pictures[m].end(), &stars);
    }
    parts_->window_dark = &load_texture(parts_->textures, parts_->data, parts_->data + "Hotels/", "windowoff.tga");
    parts_->dj = load_ssm(read_file(parts_->data + "dj.SSM"));
    pictures(parts_->dj, parts_->data, parts_->dj_pictures);
    room_parts(parts_->disco, "disco/", "disco double.SSM", parts_->disco_pictures);
    for (size_t m = 0; m < parts_->disco.meshes.size(); ++m)
        if (parts_->disco.meshes[m].name == "droidhed" || parts_->disco.meshes[m].name == "droidlite")
            parts_->light_meshes.push_back(m);
    parts_->cargo = load_ssm(read_file(parts_->data + "Cargo/cargo.SSM"));
    for (const Mesh& mesh : parts_->cargo.meshes) {
        std::vector<const Image*>& own = parts_->cargo_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", s.texture));
    }
    room_parts(parts_->trees, "vegetation/", "trees.SSM", parts_->tree_pictures);
    room_parts(parts_->weeds, "vegetation/", "weeds.SSM", parts_->weed_pictures);
    for (int i = 0; i < 7; ++i)
        parts_->clocks[static_cast<size_t>(i)] = &load_texture(
            parts_->textures, parts_->data, parts_->data + "Interface/clock/", std::to_string(i) + ".tga");
    parts_->sickle = &load_texture(parts_->textures, parts_->data, parts_->data + "Interface/", "32harvest.tga");
    parts_->shadow = load_texture(parts_->textures, parts_->data, parts_->data, "shadowtree.tga");
    make_shadow(parts_->shadow);
    parts_->prison = load_ssm(read_file(parts_->data + kPrisonFolder + kPrisonFile));
    for (const Mesh& mesh : parts_->prison.meshes) {
        std::vector<const Image*>& own = parts_->prison_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + kPrisonFolder, s.texture));
    }
    for (const Mesh& mesh : load_ssm(read_file(parts_->data + "sickbay/sickbay double.SSM")).meshes) {
        if (mesh.name != "medterminal") continue;
        parts_->droid = mesh;
        for (const Submesh& s : mesh.submeshes)
            parts_->droid_pictures.push_back(s.texture.empty() ? nullptr
                                                               : &load_texture(parts_->textures, parts_->data,
                                                                               parts_->data + "sickbay/", s.texture));
    }
    // The original draws it in 0x501E4F32: colour and alpha of the picture times these.
    Image& mark = parts_->mark = load_texture(parts_->textures, parts_->data, parts_->data + "hilite/", "border1.tga");
    const auto tint = [](Image& image) {
        constexpr uint32_t kColour = 0x501E4F32;
        for (uint32_t& p : image.px) {
            uint32_t out = 0;
            for (int shift = 0; shift < 32; shift += 8)
                out |= (p >> shift & 255) * (kColour >> shift & 255) / 255 << shift;
            p = out;
        }
    };
    tint(mark);
    for (Image& level : mark.smaller) tint(level);
    place(start.rooms, start.portables, {});
}

// The diseases with a picture in data/disease: alien spawn, cold and radiation sickness do not show.
const char* const kSkins[kDiseases] = {"ExplodyHead", "BlotchyGreen", "SpacePlague", nullptr,
                                       nullptr,       nullptr,        "SolarFever",  "LunaPsychosis",
                                       "Nymphitus",   "GutWorms",     "DroopEye",    "Hyperactivitus"};
bool shows(int disease) {
    return disease > 0 && kSkins[disease - 1];
}

namespace {
// How often each picture repeats over the skin (the exe, 0x7493A8).
constexpr float kSkinScale[kDiseases] = {2, 10, 2, 0, 0, 0, 3, 2, 6, 4.5f, 4.5f, 3};
// The models of the races name some takes of a bar otherwise, and not every race has them all: {take, others}.
constexpr const char* kOtherTakes[][3] = {{"breathatbar", "breathingatbar", "barbreathing"},
                                          {"drinkatbar", "drink", "drinkingatbar"},
                                          {"orderdrink", "breathatbar", "Stand"},
                                          {"chairbreathing", "sitting", "Stand"},
                                          {"drinkbeer", "sitting", "Stand"},
                                          {"talkleft", "chairbreathing", "sitting"},
                                          {"drunksleep", "drunk", "sitting"},
                                          {"dance", "dancexx", "Stand"}};
}  // namespace

void StationScene::sky(SkyPose sky) {
    parts_->sky = std::move(sky);
}

void StationScene::guard(SecurityPose security) {
    parts_->security = std::move(security);
}

void StationScene::analyse(std::vector<AnalyserPose> analysers) {
    parts_->analysers = std::move(analysers);
}

void StationScene::range(std::vector<RangeRing> rings) {
    parts_->rings = std::move(rings);
}

void StationScene::unpack(std::vector<CratePose> crates) {
    parts_->open = std::move(crates);
}

void StationScene::sort(std::vector<HoldPose> holds) {
    parts_->sorting = std::move(holds);
}

void StationScene::steam(std::vector<CounterSteam> counters, float round) {
    parts_->steam = std::move(counters), parts_->steam_round = round;
}

void StationScene::pour(std::vector<FountainPose> fountains) {
    parts_->water = std::move(fountains);
}

void StationScene::treat(std::vector<MedidroidPose> medidroids) {
    parts_->droids = std::move(medidroids);
}

void StationScene::shrine(const Temple& temple) {
    parts_->shrine = temple;
}

void StationScene::work(std::vector<RecyclerPose> recyclers) {
    parts_->poses = std::move(recyclers);
}

void StationScene::dance(std::vector<DiscoPose> discos) {
    parts_->discos = std::move(discos);
}

void StationScene::project(std::vector<HoloPose> holosuites) {
    parts_->shows = std::move(holosuites);
}

void StationScene::rouse(std::vector<OrophuxPose> orophuxes) {
    parts_->creatures = std::move(orophuxes);
}

void StationScene::swing(std::vector<DoorPose> doors) {
    parts_->swinging = std::move(doors);
}

void StationScene::spin(std::vector<CasinoPose> casinos) {
    parts_->wheels = std::move(casinos);
}

void StationScene::occupy(std::vector<Occupancy> rooms) {
    parts_->occupied = std::move(rooms);
}

void StationScene::plant(std::vector<PlantPose> plants) {
    parts_->plants = std::move(plants);
}

void StationScene::ground(const Land* land) {
    parts_->land = land;
}

void StationScene::raise(std::vector<Rise> rises) {
    parts_->rises = std::move(rises);
}

void StationScene::slide(int bulkhead, const std::array<int, 2>& forced) {
    parts_->slid = {static_cast<float>(bulkhead), static_cast<float>(forced[0]), static_cast<float>(forced[1])};
}

namespace {

// The inside of a segment is one model, centred on the middle of the floor, with the long wall on the -y side and the
// end wall with its two doors on the +x side. The other two walls are the same ones turned around.
constexpr float kSegmentLength = kSegmentCellsAlong * kCellSize, kAcross = kSegmentCellsAcross * kCellSize;
const char* const kHullFile = "hull with lock.SSM";

std::array<Transform, 2> hull_halves(int segment) {
    const Vec3 middle{(segment + 0.5f) * kSegmentLength, kAcross / 2, 0};
    return {{{middle, 0}, {middle, 1024}}};
}

// The platforms of the two lifts, one against each long wall.
std::array<Transform, 2> lift_platforms(int segment) {
    const float x = segment * kSegmentLength;
    return {{{{x + 512, 256, 0}, 0}, {{x + 3584, 7936, 0}, 1024}}};
}

}  // namespace

// What place() builds the standing picture with, and what it learns about the floor from the rooms on the way.
struct StationScene::Placing {
    Placing(Parts& all, Deck shown, const Span& segments)
        : parts(all),
          deck(shown),
          data(all.data),
          hull(data + (shown == Deck::kMid ? "hull2/" : "hull double height/")),
          scene(data, all.textures, all.models, all.lamps, all.triangles, all.moving, all.blinking),
          low(segments.first_cell()),
          high(segments.end_cell()),
          wide(high - low),
          covered(static_cast<size_t>(wide) * kSegmentCellsAcross),
          under(covered.size(), -1) {}

    Parts& parts;
    const Deck deck;
    const std::string& data;
    const std::string hull;
    Builder scene;
    std::vector<Vec3> collectors, nodes;
    const int low, high, wide;  // the cells of the floor along the ring, as Span counts them
    std::vector<bool> covered;  // a cell of the floor under a room that has its own
    // The building site whose work takes away the floor of a cell, -1: none.
    std::vector<int> under;
    // What gets a red line around it: every room and the lifts.
    std::vector<Area> outlined;

    // Where a cell of the floor is in those two lists, nothing beside the floor.
    std::optional<size_t> floor_index(int x, int y) const {
        const int along = (x - low) & (kRingCells - 1);
        if (along >= wide || y < 0 || y >= kSegmentCellsAcross) return std::nullopt;
        return static_cast<size_t>(y * wide + along);
    }

    void cover(const RoomPlacement& room, const Footprint& f) {
        for (int y = room.y; y < room.y + f.across; ++y)
            for (int x = room.x; x < room.x + f.along; ++x)
                if (const std::optional<size_t> cell = floor_index(x, y)) covered[*cell] = true;
    }

    // What has been built since these sizes belongs to the thing.
    void tag(Thing thing, std::vector<WorldTriangle>& list, size_t first, size_t moving) {
        const int number = static_cast<int>(parts.things.size());
        parts.things.push_back(std::move(thing));
        for (size_t i = first; i < list.size(); ++i) list[i].thing = number;
        for (size_t i = moving; i < parts.moving.size(); ++i) parts.moving[i].thing = number;
    }

    void lamps(const std::vector<RoomPlacement>& rooms, const Span& segments) {
        for (int segment = segments.first; segment < segments.end(); ++segment) {
            for (const Transform& at : hull_halves(segment)) scene.lamps(hull, kHullFile, at, at.turn == 0);
            for (const Transform& at : lift_platforms(segment)) scene.lamps(data + "Lift/", "lift.ssm", at);
        }
        // ponytail: the lamps of the other rooms are not known; they are lit by the station's.
        for (const RoomPlacement& room : rooms) {
            if (room.deck != deck) continue;
            if (room.type == "collector" || room.type == "collector_node") parts.lamps.push_back(room_lamp(room));
            if (room.type == "plaza_lamp")
                scene.lamps(data + "plaza/", "streetlamp.ssm",
                            {room_position(room), static_cast<float>(room.quarter_turns * 512)});
        }
    }

    void build_segment(int segment, const Span& segments, const Span& own, const std::vector<RoomPlacement>& rooms) {
        for (const Transform& at : hull_halves(segment)) bulkhead(segment, at, segments, own);
        for (const Transform& at : lift_platforms(segment)) {
            // Without "lifthood", which the original draws only while the lift runs (assumed).
            scene.model(data + "Lift/", "lift.ssm", at, {"lift"});
        }
        // The wall flag hangs in the engineering deck.
        if (deck != Deck::kSub) return;
        // Where a cargo hold stands before it, the original hangs no flag (seen in play, not read in the exe).
        const int middle = segment * kSegmentCellsAlong + kSegmentCellsAlong / 2;
        if (std::any_of(rooms.begin(), rooms.end(), [&](const RoomPlacement& room) {
                const int in = way_along(room.x, middle);
                return room.deck == deck && room_at_wall(room.type) && room.y == 0 && in >= 0 &&
                       in <= room_footprint(room).along;
            }))
            return;
        Transform flag;
        flag.offset = {(segment + 0.5f) * kSegmentLength, kFlagFromWall, 0};
        scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"}, "flagflap", kFlagFrameRate);
    }

    // Whether the two ends of what is drawn meet and are open to each other: the player's own ring is closed, or the
    // bulkhead there is one of theirs that was broken open.
    static bool ring_open(const Span& segments, const Span& own) {
        return segments.closed() && (own.closed() || (own.first == segments.first && own.broken & 1) ||
                                     (own.end() == segments.end() && own.broken & 2));
    }

    void bulkhead(int segment, const Transform& at, const Span& segments, const Span& own) {
        // Towards a neighbour of the player's the bulkhead stands open, else the doors are shut and locked. The
        // blinking windows are one model half each, so they come once.
        const bool open = at.turn == 0 ? segment + 1 < segments.end() || ring_open(segments, own)
                                       : segment > segments.first || ring_open(segments, own);
        // The bulkhead at an end of the player's part that was broken open slides like a new one, onto what is drawn
        // of the neighbour's (the exe: door state 9, 0x4F9110).
        const int forced = at.turn == 0 ? (own.broken & 2 && segment == own.end() - 1 ? 1 : -1)
                                        : (own.broken & 1 && segment == own.first ? 0 : -1);
        scene.model(hull, kHullFile, at, {"hull", "ceiling", "segment"}, {}, 0, at.turn == 0);
        if (!open) {
            const size_t first = parts.triangles.size(), moving = parts.moving.size();
            scene.model(hull, kHullFile, at, {"door left", "door right", "lock", "red"}, {}, 0, at.turn == 0);
            tag({{"HullWall"}}, parts.triangles, first, moving);
            return;
        }
        // The leaves slide apart along the wall (the exe, 0x5E7FE0). The short ones of the model are for the end of the
        // way, where the long ones would stick out of the hull (assumed).
        const bool opening = forced >= 0 ? own.forced[static_cast<size_t>(forced)] < kBulkheadOpen
                                         : segments.opening(segment + (at.turn == 0));
        // The other side of a forced bulkhead is the same pair of leaves seen from behind.
        const int back = at.turn == 0 ? (own.broken & 1 && !segment_on_ring(segment + 1 - own.first) ? 0 : -1)
                                      : (own.broken & 2 && !segment_on_ring(segment - own.end()) ? 1 : -1);
        const bool forcing = back >= 0 && own.forced[static_cast<size_t>(back)] < kBulkheadOpen;
        const int pair = forced >= 0 ? 1 + forced : forcing ? 1 + back : 0;
        for (const bool left : {true, false}) {
            const std::string part = left ? "door left" : "door right";
            if (opening || forcing) {
                Builder leaf(data, parts.textures, parts.models, parts.lamps,
                             parts.leaves[static_cast<size_t>(2 * pair + (left == (at.turn == 0) ? 0 : 1))],
                             parts.moving, parts.blinking);
                leaf.model(hull, kHullFile, at, {part});
                continue;
            }
            Transform leaf = at;
            leaf.offset.y += static_cast<float>(left == (at.turn == 0) ? -kBulkheadOpen : kBulkheadOpen);
            scene.model(hull, kHullFile, leaf, {part + " open"});
        }
    }

    // The hull opens behind a Viewing Gallery, for its shutters and the stars.
    void gallery_windows(const std::vector<RoomPlacement>& rooms) {
        for (const RoomPlacement& room : rooms) {
            if (room.deck != deck || room.type != "viewing_gallery" || room.stage < kStageBuilt) continue;
            const Footprint f = room_footprint(room);
            const float middle = (room.x + f.along / 2.0f) * kCellSize;
            cut_window(parts.triangles, room.y ? kSegmentCellsAcross * kCellSize : 0.0f, middle - 984, middle + 984,
                       -1988, -479);
        }
    }

    void place_room(const RoomPlacement& room, bool ship) {
        const Footprint f = room_footprint(room);
        if (!room_is_furniture(room.type)) outlined.push_back({room.x, room.y, f.along, f.across});
        const size_t first = parts.triangles.size(), moving = parts.moving.size();
        const bool built = room.stage >= kStageBuilt;
        if (!built && room.stage != kStagePlan) return building_site(room, f);
        if (room_scalable(room.type)) {
            free_room(room, f, built);
            return tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts.triangles, first, moving);
        }
        // A plan of fixed size is only its blueprint.
        if (room.stage == kStagePlan)
            return tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts.triangles, first, moving);
        const Transform at = rigid_room(room, f, built);
        tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts.triangles, first, moving);
        // The merchant's ship lies in the dock while its captain trades.
        if (ship && built && room.type == "dry_dock")
            scene.model(data + "DryDock/", "ships.SSM", at, {"carrier", "cargopod"});
        if (built && room.type == "collector") collectors.push_back(at.offset);
        if (built && room.type == "collector_node") nodes.push_back(at.offset);
    }

    void building_site(const RoomPlacement& room, const Footprint& f) {
        Parts::Site site;
        site.room = room;
        RoomPlacement whole = room;
        whole.stage = 0;  // with the parts that move once it stands
        std::vector<Moving> still;
        std::vector<BlinkingLight> dark;
        std::vector<Fitting> droids;
        std::vector<size_t> ends;
        const auto builder = [&](std::vector<WorldTriangle>& out, std::vector<Vec3>& origins) {
            Builder b(data, parts.textures, parts.models, parts.lamps, out, still, dark);
            b.still = true, b.origins = &origins;
            return b;
        };
        const auto free_parts = [&](Builder& b, const FreeParts& shown) {
            if (room.type == "brig")
                build_brig(b, data, whole, shown);
            else
                build_free(b, data, whole, droids, shown);
        };
        bool floorless = room_scalable(room.type);
        {
            Builder b = builder(site.grows, site.grown_origins);
            b.ends = &ends;
            if (floorless) {
                // Without its furniture, so the floor grows under the pieces too.
                const std::vector<Fitting> all = whole.fittings;
                whole.fittings.erase(std::remove_if(whole.fittings.begin(), whole.fittings.end(),
                                                    [](const Fitting& p) { return p.type != "door"; }),
                                     whole.fittings.end());
                free_parts(b, {true, true, false, true});
                whole.fittings = all;
            } else
                floorless = build_rigid(b, data, whole).pit;
        }
        if (room_scalable(room.type)) {
            Builder b = builder(site.pieces, site.piece_origins);
            free_parts(b, {false, false, true, false});
        }
        size_t from = 0;
        for (const size_t end : ends) {
            float bottom = -1e30f, top = 1e30f;
            for (size_t i = from; i < end; ++i)
                for (const WorldCorner& c : site.grows[i].c)
                    bottom = std::max(bottom, c.p.z), top = std::min(top, c.p.z);
            // From the floor up, what lies in a pit comes with the start of each third (seen in a video: the
            // recycler's floor is scaffold within seconds).
            bottom = std::max(std::min(bottom, 0.0f), top);
            site.heights.resize(end, {bottom, top});
            from = end;
        }
        tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, site.grows, 0, parts.moving.size());
        for (WorldTriangle& t : site.pieces) t.thing = static_cast<int>(parts.things.size()) - 1;
        for (int cy = room.y; floorless && cy < room.y + f.across; ++cy)
            for (int cx = room.x; cx < room.x + f.along; ++cx)
                if (const std::optional<size_t> cell = floor_index(cx, cy))
                    under[*cell] = static_cast<int>(parts.sites.size());
        parts.sites.push_back(std::move(site));
    }

    void free_room(const RoomPlacement& room, const Footprint& f, bool built) {
        if (built) cover(room, f);
        const bool plan = room.stage == kStagePlan;
        const FreeParts shown{!plan, !plan, true, true, !built};
        if (room.type == "brig") {
            build_brig(scene, data, room, shown);
            for (const Fitting& piece : room.fittings)
                if (built && piece.type == "cell") parts.doors.push_back(piece);
            return;
        }
        build_free(scene, data, room, parts.charts, shown);
        for (const Fitting& piece : room.fittings)
            if (built && piece.type == "door")
                parts.room_doors.push_back({room.type, piece, static_cast<int>(parts.things.size())});
    }

    // The finished rooms of that type with parts that move in the picture, nullptr: it has none.
    std::vector<Parts::Recycler>* animated(const std::string& type) {
        if (type == "recycler") return &parts.recyclers;
        if (type == "cargo_bay") return &parts.holds;
        if (type == "temple") return &parts.temples;
        if (type == "viewing_gallery") return &parts.galleries;
        if (type == "holosuite") return &parts.holosuites;
        if (type == "orophux") return &parts.orophuxes;
        if (type == "casino") return &parts.casinos;
        if (type == "lavotron") return &parts.lavotrons;
        if (const int stars = hotel_stars(type)) return &parts.hotels[static_cast<size_t>(stars - 1)];
        return nullptr;
    }

    Transform rigid_room(const RoomPlacement& room, const Footprint& f, bool built) {
        const auto [at, pit] = build_rigid(scene, data, room);
        if (built && pit) cover(room, f);
        if (std::vector<Parts::Recycler>* const list = built ? animated(room.type) : nullptr)
            list->push_back({room.x, room.y, static_cast<int>(parts.things.size()), at});
        for (const StoredCrate& stored : room.cargo) {
            if (stored.waiting) continue;  // the droid has it, or has yet to fetch it
            Transform shelf = at;
            shelf.offset = at.apply(cargo_place(stored.slot));
            crate_model(scene, data, stored.crate, shelf, parts.triangles, parts.textures);
        }
        return at;
    }

    void litter(const std::vector<Litter>& all) {
        for (const Litter& l : all) {
            if (l.deck != deck) continue;
            const size_t first = parts.triangles.size(), moving = parts.moving.size();
            rubbish(
                scene, data, false, l.number,
                {{(l.x + 0.5f) * kCellSize, (l.y + 0.5f) * kCellSize, 0}, static_cast<float>(l.number * 700 % 2048)});
            tag({{"Litter"}, l.x, l.y, 1, 1}, parts.triangles, first, moving);
        }
    }

    void floor() {
        const bool fun = deck == Deck::kMid;
        const std::string flooring = data + "flooring/",
                          red = flooring + "multiplayer/player1/" + (fun ? "pleasure deck/" : "lower deck/");
        for (int y = 0; y < kSegmentCellsAcross; ++y)
            for (int x = low; x < high; ++x) {
                if (covered[y * wide + x - low]) continue;
                const size_t laid = parts.triangles.size();
                FloorPiece piece;
                for (const Area& a : outlined)
                    if (!piece.name) piece = outline(way_along(a.x, x), y - a.y, a.along, a.across);
                const FloorCell& cell = parts.floor[y * kDeckCellsAlong + (x & (kDeckCellsAlong - 1))];
                // The entertainment deck has its own pictures, the plain one among them is the 13th.
                const std::string number = std::to_string(fun && !cell.tile ? 13 : cell.tile);
                const std::string tile = "deck" + std::string(2 - number.size(), '0') + number + ".tga";
                if (piece.name)
                    scene.floor_cell(x, y, red, piece.name, piece.turn);
                else
                    scene.floor_cell(x, y, fun ? flooring + "pleasure deck/" : flooring, tile, cell.turn);
                // The rail along the two long walls lies on top; where the picture is see-through the tile shows.
                if (within_segment(x) == 0) scene.floor_cell(x, y, flooring, "door track alpha.tga", 5);
                if (within_segment(x) == kSegmentCellsAlong - 1)
                    scene.floor_cell(x, y, flooring, "door track alpha.tga", 6);
                if (const int site = under[y * wide + x - low]; site >= 0) {
                    std::vector<WorldTriangle>& floor_of = parts.sites[static_cast<size_t>(site)].floor;
                    floor_of.insert(floor_of.end(), parts.triangles.begin() + static_cast<std::ptrdiff_t>(laid),
                                    parts.triangles.end());
                    parts.triangles.resize(laid);
                }
            }
    }

    void portables(const std::vector<PortablePlacement>& all) {
        Builder crates(data, parts.textures, parts.models, parts.lamps, parts.opening, parts.moving, parts.blinking);
        parts.landings.clear();
        for (const PortablePlacement& portable : all)
            if (portable.deck == deck) place_portable(crates, portable);
    }

    void place_portable(Builder& crates, const PortablePlacement& portable) {
        Transform at;
        at.turn = static_cast<float>(portable.angle);
        at.offset = portable_position(portable);
        if (deck == Deck::kBio && parts.land) at.offset.z = -ground_height(*parts.land, at.offset.x, at.offset.y);
        const size_t first = parts.opening.size(), moving = parts.moving.size();
        if (portable.type != "bomb") parts.landings.push_back({at.offset, portable.landed});
        if (portable.type == kDeadBody) return;  // one of the figures
        if (portable.type == "junk") {
            crates.skin.clear();
            rubbish(crates, data, true, portable.x + portable.y * 7, at);
            return tag({{"Junk"}, portable.x, portable.y, 1, 1}, parts.opening, first, moving);
        }
        if (portable.type == "bomb") {
            // Its light blinks as long as it ticks.
            crates.skin.clear();
            crates.model(data + "Bomb/", "bomb.SSM", at, {"bomb", "bomb off"});
            if (portable.fuse) {
                BlinkingLight light{{2, 5, 0}, {}};
                Builder(data, parts.textures, parts.models, parts.lamps, light.triangles, parts.moving, parts.blinking)
                    .model(data + "Bomb/", "bomb.SSM", at, {"bomb on"});
                parts.blinking.push_back(std::move(light));
            }
            return tag({{"BombCrate"}, portable.x, portable.y, 1, 1}, parts.opening, first, moving);
        }
        crate_model(crates, data, portable, at, parts.opening, parts.textures);
        // assumption: a crate with something in it reads "crate: content" (CCargoHardPlan::GetName, 0x407BB0)
        Thing crate{{text_key(portable.type)}, portable.x, portable.y, 1, 1};
        if (!portable.content.empty()) crate.keys.push_back(text_key(portable.content));
        tag(std::move(crate), parts.opening, first, moving);
        parts.landings.back().first = first, parts.landings.back().count = parts.opening.size() - first;
    }
};

void StationScene::place(const std::vector<RoomPlacement>& rooms, const std::vector<PortablePlacement>& portables,
                         const std::vector<Litter>& litter, const Span& whole_span, bool ship, Deck deck,
                         const Span& own) {
    // On the bio deck the hull and the land are the exterior's; only what stands on it is drawn here.
    const Span segments = deck == Deck::kBio ? Span{whole_span.first, 0} : whole_span;
    Parts* const parts = parts_.get();
    parts->deck = deck;
    parts->lamps.clear();
    parts->triangles.clear();
    parts->opening.clear();
    for (auto& leaf : parts->leaves) leaf.clear();
    slide(segments.opened, own.forced);
    parts->moving.clear();
    parts->blinking.clear();
    parts->things.clear();
    parts->recyclers.clear();
    parts->temples.clear();
    parts->holds.clear();
    for (auto& list : parts->hotels) list.clear();
    parts->lavotrons.clear();
    parts->galleries.clear();
    parts->holosuites.clear();
    parts->orophuxes.clear();
    parts->casinos.clear();
    parts->charts.clear();
    parts->doors.clear();
    parts->room_doors.clear();
    parts->sites.clear();
    Placing placing(*parts, deck, segments);
    if (deck == Deck::kBio) parts->lamps.push_back({{-0.35f, 0.25f, -0.9f}, {0.85f, 0.85f, 0.8f}, 0});
    placing.lamps(rooms, segments);
    for (int segment = segments.first; segment < segments.end(); ++segment)
        placing.build_segment(segment, segments, own, rooms);
    parts->span = segments;
    placing.gallery_windows(rooms);
    for (int base = placing.low; base < placing.high; base += kSegmentCellsAlong)
        for (const Area& lift : kLifts) placing.outlined.push_back({base + lift.x, lift.y, lift.along, lift.across});
    for (const RoomPlacement& room : rooms)
        if (room.deck == deck) placing.place_room(room, ship);
    placing.litter(litter);
    parts->effects = std::make_unique<Effects>(parts->data, parts->textures, std::move(placing.collectors),
                                               std::move(placing.nodes));
    placing.floor();
    placing.portables(portables);
}

const std::vector<Lamp>& StationScene::lamps() const {
    return parts_->lamps;
}

namespace {

// Puts triangles of the world into the camera's view and keeps what is drawn nearest under the pointer, as an index of
// things.
class Projector {
public:
    Projector(const Camera& camera, std::vector<std::pair<Vec3, float>> flashes, const Aim* aim,
              std::vector<Triangle>& out)
        : right_(camera.right()),
          down_(camera.down()),
          forward_(camera.forward()),
          eye_(camera.position),
          flashes_(std::move(flashes)),
          aim_(aim),
          out_(out) {}

    void operator()(const WorldTriangle& t) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const WorldCorner& in = t.c[i];
            // Bent around the ring, seen from the camera's place on it.
            const Vec3 b = bend(in.p, eye_.x), d{b.x, b.y - eye_.y, b.z - eye_.z};
            std::array<float, 3> light = in.light;
            for (const auto& [at, strength] : flashes_) {
                const Vec3 gap{beside(at.x, in.p.x) - in.p.x, at.y - in.p.y, at.z - in.p.z};
                const float fade = strength * (1 - std::sqrt(dot(gap, gap)) / 384);
                if (fade <= 0 || t.blend) continue;
                constexpr std::array<float, 3> kColour{0.5f, 0.9f, 1.0f};
                for (size_t k = 0; k < 3; ++k) light[k] = std::min(1.0f, light[k] + fade * kColour[k]);
            }
            c[i] = {{dot(d, right_), dot(d, down_), dot(d, forward_)}, in.u, in.v, light};
        }
        const size_t first = out_.size();
        clip_and_project(c, t.texture, out_, t.blend);
        for (size_t i = first; aim_ && !t.blend && i < out_.size(); ++i) {
            const std::optional<float> depth = depth_at(out_[i], aim_->x, aim_->y);
            if (!depth || *depth <= nearest_) continue;
            nearest_ = *depth;
            found_ = t.thing;
        }
    }

    int found() const { return found_; }

private:
    const Vec3 right_, down_, forward_, eye_;
    // Point lights: where, and how strong.
    const std::vector<std::pair<Vec3, float>> flashes_;
    const Aim* const aim_;
    std::vector<Triangle>& out_;
    float nearest_ = -1e30f;
    int found_ = -1;
};

// The corners of the box around a model's mesh of that name.
std::array<Vec3, 2> mesh_box(const Model& model, const std::string& name) {
    Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    for (const Mesh& mesh : model.meshes) {
        if (mesh.name != name) continue;
        for (const Vec3& p : mesh.points) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
    }
    return {low, high};
}

// The rings over the plants were always placed through a call to dot(), which 32-bit MSVC sums on the x87 unit at the
// precision the FPU is set to. Inlined, it sums in single precision and moves a ring by a rounding step.
#ifdef _MSC_VER
__declspec(noinline)
#endif
float called_dot(const Vec3& a, const Vec3& b) {
    return dot(a, b);
}

// The meshes of the plant file that make up a plant: "bush_hthm" is "hthm_b", "tree_hthm" the trunk and leaves.
bool plant_mesh(int type, const std::string& own) {
    const std::string name = plant_name(type);
    const bool water = type >= 18;
    // The file calls the mesh of water_rushes "rush".
    const std::string mesh_name = type == 18 ? "rush"
                                  : water    ? name.substr(6)
                                             : name.substr(5) + (name[0] == 'b' ? "_b" : "_");
    // "weeds" is one of two words for water_weeds; the lily has stalks under it.
    return water            ? (own == mesh_name || (own == "stalks" && mesh_name == "lily"))
           : name[0] == 'b' ? own == mesh_name
                            : own.compare(0, mesh_name.size(), mesh_name) == 0 && own != name.substr(5) + "_b";
}

}  // namespace

// What view() puts together anew for one picture, in world coordinates, and what it adds to it.
struct StationScene::Posing {
    Parts& parts;
    const Camera& camera;
    double seconds;
    std::vector<WorldTriangle> posed;
    std::vector<Thing> walking;  // the figures of this picture, as things after those of the standing one

    float age(int round) const { return static_cast<float>(seconds - round / double{World::kRoundsPerSecond}); }

    // What has been posed since first belongs to the thing.
    void own(size_t first, int thing) {
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = thing;
    }

    void part(const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at, int thing) {
        const size_t first = posed.size();
        emit(mesh, pictures, at, nullptr, parts.lamps, posed);
        own(first, thing);
    }

    // The point light of a beaming swells and fades: cyan. assumption: its reach, 384 units; the exe only says which
    // colour and how it goes over time (0x5CF5C0).
    std::vector<std::pair<Vec3, float>> flashes() const {
        std::vector<std::pair<Vec3, float>> out;
        for (const Parts::Landing& l : parts.landings) {
            const float alpha = age(l.round) / kBeamGhostSeconds;
            if (l.count && alpha > 0 && alpha < 1)
                out.push_back({{l.place.x, l.place.y, l.place.z - 50}, std::sin(kPi * alpha)});
        }
        return out;
    }

    // The crates on the floor, those that are still beamed in as ghosts.
    void land_crates(Projector& add) {
        size_t next = 0;
        const Image& spark = load_glow(parts.textures, parts.data, parts.data, "spark01.tga");
        for (const Parts::Landing& l : parts.landings) {
            const float alpha = age(l.round) / kBeamGhostSeconds;
            // An open one is drawn from the model that opens, below.
            const bool shut = std::none_of(parts.open.begin(), parts.open.end(), [&](const CratePose& c) {
                const Vec3 at = portable_position(c.crate);
                return !c.analysed && std::string(c.take) != "folddown" && at.x == l.place.x && at.y == l.place.y;
            });
            if (!l.count || (shut && (alpha >= 1 || alpha < 0))) continue;
            for (; next < l.first; ++next) add(parts.opening[next]);
            next += l.count;
            if (shut)
                beam_ghost({parts.opening.begin() + static_cast<std::ptrdiff_t>(l.first),
                            parts.opening.begin() + static_cast<std::ptrdiff_t>(next)},
                           l.place, alpha, spark, parts.textures, posed);
        }
        for (; next < parts.opening.size(); ++next) add(parts.opening[next]);
    }

    void open_crates() {
        for (const CratePose& pose_of_crate : parts.open) {
            Transform at;
            at.turn = static_cast<float>(pose_of_crate.crate.angle);
            at.offset = portable_position(pose_of_crate.crate);
            const Image& skin =
                load_texture(parts.textures, parts.data, parts.data + "Cargo/", crate_skin(pose_of_crate.crate.type));
            if (pose_of_crate.analysed) {
                at.turn = pose_of_crate.turn;
                at.offset.z = -kAnalyserHeight;
                for (const Mesh& mesh : parts.crate.meshes)
                    emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, nullptr, parts.lamps,
                         posed);
                continue;
            }
            for (const Mesh& mesh : parts.pod.meshes) {
                // The other mesh of the file is a crate that does not move.
                if (mesh.animation.joints.empty() || mesh.name != "pod1") continue;
                const uint32_t last = take_length(mesh.animation, pose_of_crate.take) - 1;
                const std::vector<Affine> joints = pose(
                    mesh.animation, take_moment(mesh.animation, pose_of_crate.take, pose_of_crate.progress * last));
                emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, &joints, parts.lamps, posed);
            }
        }
    }

    // Returns the rings over the plants marked for harvest: where, and how far they are.
    std::vector<std::pair<Vec3, float>> plants() {
        std::vector<std::pair<Vec3, float>> rings;
        // The shadows first, so that no leaf of another plant is darkened by them. Below SHADOW_TREE_TOO_SMALL_LIMIT
        // none.
        for (const PlantPose& p : parts.plants)
            if (parts.land && p.size >= 0.01f)
                shadow(*parts.land, p.at, 384 * p.size / kShadow[p.type], parts.shadow, posed);
        for (const PlantPose& p : parts.plants) {
            const bool water = p.type >= 18;
            const Model& model = water ? parts.weeds : parts.trees;
            Transform at;
            at.turn = static_cast<float>(p.heading);
            at.offset = p.at;
            at.scale = p.size;
            const size_t first = posed.size();
            for (size_t m = 0; m < model.meshes.size(); ++m)
                if (plant_mesh(p.type, model.meshes[m].name))
                    emit(model.meshes[m], water ? parts.weed_pictures[m] : parts.tree_pictures[m], at, nullptr,
                         parts.lamps, posed);
            if (p.harvest) {
                float top = p.at.z;
                for (size_t i = first; i < posed.size(); ++i)
                    for (const WorldCorner& corner : posed[i].c) top = std::min(top, corner.p.z);
                rings.push_back({{p.at.x, p.at.y, top - 70}, p.grown});
            }
            // A withering one turns brown.
            const float dead = std::max(0.0f, std::min(1.0f, p.state - 1));
            for (size_t i = first; dead > 0 && i < posed.size(); ++i)
                for (WorldCorner& corner : posed[i].c)
                    corner.light = {corner.light[0], corner.light[1] * (1 - 0.35f * dead),
                                    corner.light[2] * (1 - 0.7f * dead)};
        }
        return rings;
    }

    void machines() {
        for (const Moving& m : parts.moving) {
            const std::vector<Affine> joints =
                pose(m.mesh.animation, take_moment(m.mesh.animation, m.take, seconds * m.rate));
            const size_t first = posed.size();
            emit(m.mesh, m.pictures, m.at, &joints, parts.lamps, posed);
            own(first, m.thing);
        }
        for (const Parts::Recycler& r : parts.recyclers)
            for (const RecyclerPart& piece : recycler_parts(r.at, parts.pose_of(r)))
                for (size_t m = 0; m < parts.recycler.meshes.size(); ++m) {
                    const Mesh& mesh = parts.recycler.meshes[m];
                    if (mesh.name == piece.mesh) part(mesh, parts.recycler_pictures[m], piece.at, r.thing);
                }
    }

    // A stone hangs that high over its place while it comes down or goes again, and a new temple's altar and crystal
    // come down from the sky (the exe, 0x610F00).
    void temples() {
        for (const Parts::Recycler& r : parts.temples)
            for (size_t m = 0; m < parts.temple.meshes.size(); ++m) {
                const std::string& name = parts.temple.meshes[m].name;
                if (name == "alter" || name == "crystal") {
                    Transform at = r.at;
                    at.offset.z -= static_cast<float>(parts.shrine.descent);
                    part(parts.temple.meshes[m], parts.temple_pictures[m], at, r.thing);
                }
                if (name.compare(0, 6, "temple") != 0) continue;
                const int stone = std::stoi(name.substr(6)) - 1;
                if (!(parts.shrine.stones >> stone & 1)) continue;
                Transform at = r.at;
                at.offset.z -= static_cast<float>(parts.shrine.height.at(static_cast<size_t>(stone)));
                part(parts.temple.meshes[m], parts.temple_pictures[m], at, r.thing);
            }
    }

    // The exe, 0x625670, 0x625D10 and 0x626230: a window "roomNN" is lit while somebody is in compartment NN. The
    // motel's door turns half around while its upper half rises and its lower half sinks, each by its own height. The
    // two star hotel's door is a round shell that turns half around its axis, the three star's two leaves slide apart.
    void hotels() {
        for (size_t stars = 0; stars < parts.hotels.size(); ++stars) {
            const auto [low, high] = mesh_box(parts.hotel[stars], "door1");
            // The axis of the shell lies 125.5 behind its front (0x625C9B).
            const Vec3 pivot{(low.x + high.x) / 2, stars == 0 ? (low.y + high.y) / 2 : high.y - 125.5f, 0};
            for (const Parts::Recycler& r : parts.hotels[stars]) hotel(stars, r, high - low, pivot);
        }
    }

    // size: of the door.
    void hotel(size_t stars, const Parts::Recycler& r, const Vec3& size, const Vec3& pivot) {
        const Model& model = parts.hotel[stars];
        const Occupancy now = parts.occupancy_of(r);
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            const Mesh& mesh = model.meshes[m];
            const std::vector<const Image*>& own_pictures = parts.hotel_pictures[stars][m];
            // The two star hotel's "door2" is a flat plate that the original does not draw.
            if (mesh.name == "door1" || (mesh.name == "door2" && stars != 1)) {
                const int side = mesh.name == "door1" ? 1 : -1;
                Transform moved = r.at;
                if (stars == 2) {
                    const Vec3 slid = r.at.rotate({side * now.door * size.x, 0, 0});
                    moved.offset = {r.at.offset.x + slid.x, r.at.offset.y + slid.y, r.at.offset.z};
                } else {
                    moved.turn += now.door * 1024;
                    const Vec3 held = r.at.apply(pivot), turned = moved.rotate(pivot);
                    const float rise = stars == 0 ? -side * now.door * size.z : 0;
                    moved.offset = {held.x - turned.x, held.y - turned.y, r.at.offset.z + rise};
                }
                const size_t first = posed.size();
                part(mesh, own_pictures, moved, r.thing);
                // Its picture counts as see-through like the hull's (DXT3), but the door is solid: drawn as such it
                // writes its depth, and the platform hides what has sunk into it.
                for (size_t i = first; i < posed.size(); ++i) posed[i].blend = false;
            } else if (mesh.name.compare(0, 4, "room") == 0) {
                const int number = std::atoi(mesh.name.c_str() + 4) - 1;
                std::vector<const Image*> pictures = own_pictures;
                if (number < 0 || !(now.lit >> number & 1))
                    for (const Image*& picture : pictures) picture = parts.window_dark;
                part(mesh, pictures, r.at, r.thing);
            }
        }
    }

    // The two shutters slide apart along the window, the stars stand behind them (the exe, 0x612450).
    void galleries() {
        for (const Parts::Recycler& r : parts.galleries) {
            const float slid = parts.occupancy_of(r).door;
            for (size_t m = 0; m < parts.gallery.meshes.size(); ++m) {
                const std::string& name = parts.gallery.meshes[m].name;
                const int side = name == "door left" ? 1 : name == "door right" ? -1 : 0;
                if (!side && name != "stars") continue;
                Transform at = r.at;
                const Vec3 aside = r.at.rotate({side * slid, 0, 0});
                at.offset = {at.offset.x + aside.x, at.offset.y + aside.y, at.offset.z};
                const size_t first = posed.size();
                part(parts.gallery.meshes[m], parts.gallery_pictures[m], at, r.thing);
                for (size_t i = first; !side && i < posed.size(); ++i)
                    for (WorldCorner& c : posed[i].c) c.light = {1, 1, 1};  // no lamp dims a star
            }
        }
    }

    // The exe, 0x6196D0: the inner side of the windows goes before what is seen through them, the outer one after it.
    void holo_part(const Parts::Recycler& r, const char* name, float sunk) {
        Transform at = r.at;
        at.offset.z += sunk;
        for (size_t m = 0; m < parts.holo.meshes.size(); ++m)
            if (parts.holo.meshes[m].name == name) part(parts.holo.meshes[m], parts.holo_pictures[m], at, r.thing);
    }

    void holosuites() {
        for (const Parts::Recycler& r : parts.holosuites) {
            // assumption: the door sinks into the floor, by its height; the exe only says how far it goes.
            constexpr float kDoorHeight = 286;
            holo_part(r, "door", parts.show_of(r).door * kDoorHeight);
            holo_part(r, "windowinner", 0);
        }
    }

    void orophuxes() {
        for (const Parts::Recycler& r : parts.orophuxes)
            for (const OrophuxPose& creature : parts.creatures) {
                if (creature.x != r.x || creature.y != r.y) continue;
                const size_t first = posed.size();
                draw_orophux(parts.orophux, parts.orophux_pictures, r.at, creature, parts.lamps, posed);
                own(first, r.thing);
            }
    }

    void casinos() {
        for (const Parts::Recycler& r : parts.casinos) {
            CasinoPose wheel;  // without news it stands still and dark
            for (const CasinoPose& pose : parts.wheels)
                if (pose.x == r.x && pose.y == r.y) wheel = pose;
            const size_t first = posed.size();
            for (size_t m = 0; m < parts.casino.meshes.size(); ++m)
                if (parts.casino.meshes[m].name == "ball")
                    draw_casino(wheel, parts.casino.meshes[m], parts.casino_pictures[m], parts.casino_lights, r.at,
                                parts.lamps, posed);
            own(first, r.thing);
        }
    }

    // The exe, 0x627073.
    void lavotrons() {
        for (const Parts::Recycler& r : parts.lavotrons) {
            const char* const lamp = parts.occupancy_of(r).lit ? "refresh engaged" : "refresh vacant";
            for (size_t m = 0; m < parts.lavotron.meshes.size(); ++m)
                if (parts.lavotron.meshes[m].name == lamp)
                    part(parts.lavotron.meshes[m], parts.lavotron_pictures[m], r.at, r.thing);
        }
    }

    void carried_crate(const std::string& type, const Vec3& at, float turn) {
        const Image& skin = load_texture(parts.textures, parts.data, parts.data + "Cargo/", crate_skin(type));
        for (const Mesh& mesh : parts.crate.meshes)
            emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), {at, turn}, nullptr, parts.lamps,
                 posed);
    }

    void holds() {
        for (const Parts::Recycler& hold : parts.holds) {
            const auto news = std::find_if(parts.sorting.begin(), parts.sorting.end(),
                                           [&](const HoldPose& p) { return p.x == hold.x && p.y == hold.y; });
            // Without news the droid sits where it was built, behind its shut barrier.
            HoldPose pose;
            pose.droid = {46, -300, -10};
            if (news != parts.sorting.end()) pose = *news;
            const size_t first = posed.size();
            Transform droid = hold.at;
            droid.offset = hold.at.apply(pose.droid);
            droid.turn += pose.turn;
            // The barrier swings up about the beam of its post (BARRIER_PIVOT_Y/Z; the exe, 0x61C730).
            Transform barrier = hold.at;
            barrier.tilt = -pose.barrier;
            const Vec3 pivot{0, 447, -196};
            Transform swung;
            swung.tilt = barrier.tilt;
            const Vec3 moved = swung.rotate(pivot);
            barrier.offset = hold.at.apply({pivot.x - moved.x, pivot.y - moved.y, pivot.z - moved.z});
            for (size_t m = 0; m < parts.cargo.meshes.size(); ++m) {
                const Mesh& mesh = parts.cargo.meshes[m];
                if (mesh.name == "cargo droid")
                    emit(mesh, parts.cargo_pictures[m], droid, nullptr, parts.lamps, posed);
                else if (mesh.name == "barrier")
                    emit(mesh, parts.cargo_pictures[m], barrier, nullptr, parts.lamps, posed);
            }
            // CARGO_POD_OFFSET_X/Y/Z = 0, 84, -182, and as far out as it has it.
            if (!pose.carried.empty()) carried_crate(pose.carried, droid.apply({0, 182 + pose.reach, 84}), droid.turn);
            // Where the droid takes it, on the floor.
            if (!pose.handed.empty()) carried_crate(pose.handed, hold.at.apply({-271, 132, 0}), hold.at.turn);
            own(first, hold.thing);
        }
    }

    void medidroids() {
        for (const Fitting& piece : parts.charts) {
            // The exe, 0x5E3530: it hovers, one swing up and down and two slight ones around.
            // assumption: at the 30 pictures a second the original's effects are meant for; it counts pictures there.
            const double pictures = seconds * 30;
            const auto swing = [&](int period) {
                return static_cast<float>(std::sin(std::fmod(pictures, period) * 2 * kPi / period));
            };
            const MedidroidPose* const pose = parts.droid_of(piece);
            Transform at;
            if (pose) {
                at.offset = pose->at;
            } else {
                const std::array<int, 3> home = medidroid_home(piece);
                at.offset = {static_cast<float>(home[0]) / 256, static_cast<float>(home[1]) / 256,
                             -static_cast<float>(home[2]) / 256};
            }
            at.offset.z += 17 * swing(1024);
            at.turn = static_cast<float>(piece.quarter_turns * 512) + 51 * swing(512);
            at.tilt = 17 * swing(256);
            const size_t first = posed.size();
            emit(parts.droid, parts.droid_pictures, at, nullptr, parts.lamps, posed);
            for (size_t i = 0; i < parts.things.size(); ++i) {
                const Thing& room = parts.things[i];
                if (piece.x >= room.x && piece.x < room.x + room.along && piece.y >= room.y &&
                    piece.y < room.y + room.across)
                    own(first, static_cast<int>(i));
            }
        }
    }

    void cells() {
        for (const Fitting& piece : parts.doors) {
            const std::vector<SecurityPose::Cell>& all = parts.security.cells;
            const auto cell = std::find_if(all.begin(), all.end(), [&](const SecurityPose::Cell& c) {
                return c.piece.x == piece.x && c.piece.y == piece.y;
            });
            const Transform at = cell_place(piece);
            // The model has the door open; it shuts to the left, seen from before the cell.
            Transform door = at;
            const std::string shown = cell == all.end() ? "" : cell->race;
            door.offset = at.apply({cell == all.end() ? 0 : -kCellDoorWay * (1 - cell->open), 0, 0});
            for (size_t m = 0; m < parts.prison.meshes.size(); ++m) {
                const Mesh& mesh = parts.prison.meshes[m];
                if (mesh.name == "cell door")
                    emit(mesh, parts.prison_pictures[m], door, nullptr, parts.lamps, posed);
                else if (!shown.empty() && mesh.name == shown)
                    emit(mesh, parts.prison_pictures[m], at, nullptr, parts.lamps, posed);
            }
        }
    }

    // beat: 0 to 1 through a take that is played once a beat, below zero: none.
    void put(const Model& model, const std::vector<const Image*>& all, const Transform& at, const char* take,
             float since, float beat = -1) {
        // The names of the bar takes differ from race to race.
        for (const auto& others : kOtherTakes)
            if (std::strcmp(take, others[0]) == 0) {
                const auto* const found = std::find_if(std::begin(others), std::end(others), [&](const char* name) {
                    return playable_take(model, name) == name;
                });
                take = found == std::end(others) ? "Stand" : *found;
                break;
            }
        take = playable_take(model, take);
        size_t first = 0;
        for (const Mesh& mesh : model.meshes) {
            const std::vector<const Image*> pictures(
                all.begin() + static_cast<std::ptrdiff_t>(first),
                all.begin() + static_cast<std::ptrdiff_t>(first + mesh.submeshes.size()));
            first += mesh.submeshes.size();
            if (mesh.animation.joints.empty()) {
                emit(mesh, pictures, at, nullptr, parts.lamps, posed);
                continue;
            }
            // A take played once rests on its last frame.
            const double frame = beat >= 0   ? beat * take_length(mesh.animation, take)
                                 : since < 0 ? seconds * mesh.animation.frame_rate
                                             : std::min<double>(since * mesh.animation.frame_rate,
                                                                take_length(mesh.animation, take) - 1.0);
            const std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, take, frame));
            emit(mesh, pictures, at, &joints, parts.lamps, posed);
        }
    }

    void discos() {
        for (const DiscoPose& disco : parts.discos) {
            // The glitter on the floor, turned another way every few rounds (the floor of a free room lies at 64).
            const Image& sparkles = load_glow(parts.textures, parts.data, parts.data + "disco/", "discosparkles.tga");
            for (int y = disco.floor.y; disco.playing && y < disco.floor.y + disco.floor.across; ++y)
                for (int x = disco.floor.x; x < disco.floor.x + disco.floor.along; ++x)
                    for (WorldTriangle t : tile(x, y, 62, (x * 3 + y * 5 + disco.twinkle) & 7, sparkles)) {
                        t.blend = true;  // added to the floor
                        posed.push_back(t);
                    }
            put(parts.dj, parts.dj_pictures, {disco.at[0], disco.heading[0]}, disco.take, -1);
            for (size_t i = 1; i < disco.at.size(); ++i)
                for (const size_t m : parts.light_meshes)
                    emit(parts.disco.meshes[m], parts.disco_pictures[m], {disco.at[i], disco.heading[i]}, nullptr,
                         parts.lamps, posed);
        }
    }

    // Added to the skin and then lit, black in the picture is healthy (the exe, 0x64D430).
    void rash(size_t first, const Figure& figure) {
        const Image& picture = load_glow(parts.textures, parts.data, parts.data + "disease/",
                                         std::string(kSkins[figure.disease - 1]) + ".tga");
        for (size_t i = first, end = posed.size(); i < end; ++i) {
            WorldTriangle t = posed[i];
            t.texture = &picture, t.blend = true;
            for (WorldCorner& c : t.c) {
                for (float& light : c.light) light *= figure.strength;
                c.u *= kSkinScale[figure.disease - 1], c.v *= kSkinScale[figure.disease - 1];
            }
            posed.push_back(t);
        }
    }

    void figures(const std::vector<Figure>& all) {
        for (const Figure& figure : all) {
            const Transform at{figure.position, static_cast<float>(figure.heading), figure.scale};
            const size_t first = posed.size();
            const int number = static_cast<int>(parts.things.size() + walking.size());
            walking.push_back({{figure.key},
                               static_cast<int>(figure.position.x / kCellSize),
                               static_cast<int>(figure.position.y / kCellSize),
                               1,
                               1});
            put(parts.actors[figure.model], parts.actor_pictures[figure.model], at, figure.take, figure.since,
                figure.beat);
            if (!figure.crate.empty()) {
                const Image& skin =
                    load_texture(parts.textures, parts.data, parts.data + "Cargo/", crate_skin(figure.crate));
                put(parts.crate, {&skin}, {at.apply(kCarryAt), at.turn, kCarryScale}, "Stand", -1);
            }
            if (figure.hologram >= 0)
                hologram(posed, first, figure.hologram,
                         load_glow(parts.textures, parts.data, parts.data + "specialfx/", "hologrid.tga"));
            if (figure.disease && figure.strength > 0) rash(first, figure);
            if (figure.burst >= 0) scatter(posed, first, figure, parts.textures);
            if (figure.suck >= 0) suck(posed, first, figure);
            own(first, number);
        }
    }

    // Flat against the screen: a ring of how far the plant is, green, and what is missing, red, round a sickle.
    void harvest_rings(const std::vector<std::pair<Vec3, float>>& rings, std::vector<Triangle>& out) const {
        const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
        for (const auto& [place, grown] : rings) {
            const Vec3 b = bend(place, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            const Vec3 at{called_dot(d, right), called_dot(d, down), called_dot(d, forward)};
            const auto board = [&](float half, const Image* picture) {
                static constexpr float kU[4] = {0, 1, 1, 0}, kV[4] = {0, 0, 1, 1};
                static constexpr int kOrder[2][3] = {{0, 2, 1}, {0, 3, 2}};
                for (const auto& tri : kOrder) {
                    ViewCorner corner[3];
                    for (int i = 0; i < 3; ++i) {
                        const float u = kU[tri[i]], v = kV[tri[i]];
                        corner[i] = {{at.x + (2 * u - 1) * half, at.y + (2 * v - 1) * half, at.z}, u, v, {1, 1, 1}};
                    }
                    clip_and_project(corner, picture, out, true);
                }
            };
            board(34, parts.sickle);
            board(60, parts.clocks[static_cast<size_t>(std::lround((1 - grown) * 6))]);
        }
    }

    // What is being built (the exe, 0x5BCA40): in the first third of the work a scaffold grows out of the blueprint,
    // in the second the machinery grows inside it, in the last the finished model grows over both, each model from
    // its bottom to its top. Furniture of a room of free size stays a blueprint until the room stands (seen in a video
    // of the original).
    void sites(Projector& add, std::vector<Triangle>& out, std::vector<Triangle>& plans) {
        if (parts.sites.empty()) return;
        const std::string building = parts.data + "building/";
        const Image& scaffold = load_texture(parts.textures, parts.data, building, "3and1.tga");
        const Image& machinery = load_texture(parts.textures, parts.data, building, "internals.tga");
        for (const Parts::Site& site : parts.sites) site_of(site, scaffold, machinery, add, out, plans);
    }

    void site_of(const Parts::Site& site, const Image& scaffold, const Image& machinery, Projector& add,
                 std::vector<Triangle>& out, std::vector<Triangle>& plans) {
        const auto with = [&](WorldTriangle t, const Image& picture) {
            t.texture = &picture, t.blend = false;
            add(t);
        };
        const RoomPlacement& room = site.room;
        const auto raised = std::find_if(parts.rises.begin(), parts.rises.end(),
                                         [&](const Rise& r) { return r.x == room.x && r.y == room.y; });
        const float progress =
            raised != parts.rises.end() ? raised->progress : static_cast<float>(room.stage) / kStageBuilt;
        const int phase = std::min(static_cast<int>(progress * 3), 2);
        const float risen = progress * 3 - static_cast<float>(phase);
        std::vector<WorldTriangle> unbuilt;
        std::vector<Vec3> origins;
        if (progress <= 0) {
            // Nothing built yet: the sheet of the plan stays.
            for (const WorldTriangle& t : site.floor) add(t);
            const Footprint f = room_footprint(room);
            draw_ghost(parts, camera, seconds, {room.x, room.y, f.along, f.across, true, Ghost::kSheet, room}, out,
                       plans);
            unbuilt = site.grows, origins = site.grown_origins;
        }
        for (size_t i = 0; progress > 0 && i < site.grows.size(); ++i) {
            const auto [bottom, top] = site.heights[i];
            const float level = bottom + (top - bottom) * risen;
            cut(site.grows[i], level, true, [&](const WorldTriangle& t) {
                if (phase == 2) return add(t);
                if (phase == 1) with(t, machinery);
                with(t, scaffold);
            });
            cut(site.grows[i], level, false, [&](const WorldTriangle& t) {
                if (phase == 0) {
                    unbuilt.push_back(t), origins.push_back(site.grown_origins[i]);
                    return;
                }
                if (phase == 2) with(t, machinery);
                with(t, scaffold);
            });
        }
        // The furniture in the blueprint's blue (0x80000080).
        const Image& blue = solid(parts.textures, 0x000080, 128);
        const auto seen = view_of(camera);
        draw_model(
            site.pieces, site.piece_origins,
            [&](const WorldTriangle&, const WorldCorner& c, const Vec3&) {
                return ViewCorner{seen(c.p), 0, 0, {1, 1, 1}};
            },
            [&](const WorldTriangle&) { return &blue; }, true, plans);
        blueprint_model(std::move(unbuilt), origins, true, parts.textures, camera, plans);
    }

    // found: the thing drawn nearest under the pointer, -1: none.
    void mark(Aim& aim, int found, bool opening, Projector& add) const {
        // The crates are tagged whether drawn or not: without the opening they are not there.
        const auto at = [&](int i) -> const Thing& {
            const size_t n = static_cast<size_t>(i), fixed = parts.things.size();
            return n < fixed ? parts.things[n] : walking[n - fixed];
        };
        aim.thing.reset();
        std::optional<std::array<int, 2>> cell;
        if (const std::optional<Vec3> floor = pick(camera, static_cast<int>(aim.x), static_cast<int>(aim.y)))
            cell = {cell_on_ring(static_cast<int>(std::floor(floor->x / kCellSize))),
                    static_cast<int>(std::floor(floor->y / kCellSize))};
        if (found >= 0) aim.thing = at(found);
        for (size_t i = 0; cell && !aim.thing && i < parts.things.size() + walking.size(); ++i) {
            const Thing& thing = at(static_cast<int>(i));
            const bool crate = thing.keys.front().find("crate") != std::string::npos;
            const int in = way_along(thing.x, (*cell)[0]);
            if (in >= 0 && in < thing.along && (*cell)[1] >= thing.y && (*cell)[1] < thing.y + thing.across &&
                (opening || !crate))
                aim.thing = thing;
        }
        // Free floor: one cell of the segments the player has.
        const bool free =
            cell && parts.span.has(segment_of((*cell)[0])) && (*cell)[1] >= 0 && (*cell)[1] < kSegmentCellsAcross;
        const Thing marked = aim.thing ? *aim.thing : free ? Thing{{}, (*cell)[0], (*cell)[1], 1, 1} : Thing{};
        const float shift = 0.05f * std::cos(2 * kPi * static_cast<float>(seconds - std::floor(seconds)));
        for (int corner = 0; aim.marks && marked.along > 0 && corner < 4; ++corner) {
            const bool east = corner & 1, south = corner & 2;
            const Vec3 p{static_cast<float>(marked.x + (east ? marked.along : 0)) * kCellSize,
                         static_cast<float>(marked.y + (south ? marked.across : 0)) * kCellSize, -kMarkHeight};
            const WorldCorner point{p, shift, shift, {1, 1, 1}};
            const WorldCorner along{{p.x + (east ? -kMarkLeg : kMarkLeg), p.y, p.z}, shift + 1, shift, {1, 1, 1}};
            const WorldCorner across{{p.x, p.y + (south ? -kMarkLeg : kMarkLeg), p.z}, shift, shift + 1, {1, 1, 1}};
            // Clockwise seen from above, the front side.
            const bool turned = east == south;
            add({{point, turned ? across : along, turned ? along : across}, &parts.mark, true});
        }
    }

    // The effects of the rooms and of the figures in them.
    void room_effects(const std::vector<Figure>& all, std::vector<Triangle>& out) const {
        Effects& effects = *parts.effects;
        effects.add(camera, seconds, out);
        for (const Parts::Recycler& r : parts.recyclers) {
            const RecyclerPose pose = parts.pose_of(r);
            const std::array<Vec3, 2> now = muzzle(recycler_arm(r.at, pose.angles)[3].at);
            effects.flame(camera, now[0], now[1], pose.glow, seconds * World::kRoundsPerSecond, out);
            if (!pose.collector) continue;
            const std::array<Vec3, 2> then = muzzle(recycler_arm(r.at, pose.aimed)[3].at);
            effects.shot(camera, {then[0].x + then[1].x, then[0].y + then[1].y, then[0].z + then[1].z}, *pose.collector,
                         pose.since, out);
        }
        for (const CounterSteam& counter : parts.steam) {
            if (counter.faulty)
                effects.sparks(camera, counter.at, parts.steam_round, out);
            else
                effects.steam(camera, counter.at, parts.steam_round, out);
        }
        for (const FountainPose& pose : parts.water) draw_fountain(camera, pose, *parts.watery, out);
        for (const Fitting& piece : parts.charts)
            if (const MedidroidPose* const pose = parts.droid_of(piece))
                effects.treatment(camera, pose->at, pose->patient, static_cast<float>(pose->height),
                                  static_cast<float>(pose->radius), pose->left, out);
        for (const SecurityPose::Field& f : parts.security.fields) fence(f, out);
        for (const Figure& figure : all) {
            if (figure.marked > 0)
                effects.ball(camera, {figure.position.x, figure.position.y, -figure.marked}, figure.restless, out);
            if (figure.badge > 0)
                effects.badge(camera, {figure.position.x, figure.position.y, -figure.badge}, figure.side, out);
        }
        for (const AnalyserPose& a : parts.analysers) effects.analyser(camera, a, out);
        // assumption: the colours of the three lights, as recordings of the original show their spots on the floor.
        constexpr std::array<float, 3> kSpots[] = {{0.55f, 0.05f, 0.05f}, {0.05f, 0.45f, 0.05f}, {0.1f, 0.08f, 0.6f}};
        for (const DiscoPose& disco : parts.discos)
            for (size_t i = 1; disco.playing && i < disco.at.size(); ++i)
                effects.spotlight(camera, disco.at[i], disco.spot[i], kSpots[i - 1], out);
        // The dome's middle lies half a cell behind that of the room.
        for (const Parts::Recycler& r : parts.holosuites)
            effects.holosuite(camera, parts.show_of(r), r.at.apply({0, -128, 0}), out);
    }

    // assumption: the bars run along the middle of the posts, over the doors as well while nobody goes through.
    void fence(const SecurityPose::Field& f, std::vector<Triangle>& out) const {
        const float x = f.x * kCellSize - kFenceOut, y = f.y * kCellSize - kFenceOut;
        for (int side = 0; side < 4; ++side) {
            const int cells = side % 2 ? f.across : f.along;
            for (int i = 0; i < cells; ++i) {
                const float a = i ? i * kCellSize + kFenceOut : 0,
                            b = (i + 1) * kCellSize + (i + 1 < cells ? kFenceOut : 2 * kFenceOut);
                const float far_x = x + f.along * kCellSize + 2 * kFenceOut,
                            far_y = y + f.across * kCellSize + 2 * kFenceOut;
                const Vec3 from = side % 2 ? Vec3{side == 1 ? far_x : x, y + a, 0} : Vec3{x + a, side ? far_y : y, 0};
                const Vec3 to = side % 2 ? Vec3{from.x, y + b, 0} : Vec3{x + b, from.y, 0};
                parts.effects->fence(camera, from, to, seconds, out);
            }
        }
    }

    // The effects of fights, disasters, landings and trade.
    void event_effects(bool opening, const std::vector<PriceTag>& prices, std::vector<Triangle>& out) const {
        Effects& effects = *parts.effects;
        for (const RangeRing& r : parts.rings) effects.ring(camera, r, out);
        for (const SecurityPose::Shot& s : parts.security.shots)
            effects.laser(camera, s.from, s.to, s.age, s.length, s.side, out);
        for (const SecurityPose::Blast& b : parts.security.blasts) effects.blast(camera, b.at, b.age, out);
        for (const SecurityPose::Forced& f : parts.security.forced) effects.forced(camera, f.x, f.opened, f.round, out);
        if (const Temple& t = parts.shrine; t.wrath > 0 && parts.deck == Deck::kBio && parts.land) {
            const float x = t.wrath_at[0] * kCellSize, y = t.wrath_at[1] * kCellSize;
            const float into = static_cast<float>(std::fmod(seconds * World::kRoundsPerSecond, 1.0));
            effects.wrath(camera, {x, y, -ground_height(*parts.land, x, y)}, static_cast<float>(t.wrath_height),
                          static_cast<float>(t.wrath - 1) + into, t.descent > 0, out);
        }
        for (const SecurityPose::Razed& r : parts.security.razed) effects.razing(camera, r.at, r.size, r.age, out);
        for (const SkyPose::Thing& b : parts.sky.burnt)
            effects.landing(camera, b.at, b.age / World::kRoundsPerSecond, out);
        for (const SkyPose::Thing& r : parts.sky.rocks) effects.meteor(camera, r.at, r.age, r.seed, out);
        for (const SkyPose::Thing& i : parts.sky.impacts) effects.impact(camera, i.at, i.age, i.seed, out);
        if (opening)
            for (const Parts::Landing& l : parts.landings) effects.landing(camera, l.place, age(l.round), out);
        for (const CratePose& c : parts.open)
            if (c.crate.type == "hard_plan_crate")
                effects.sheet(camera, portable_position(c.crate), c.rounds, c.sheet, c.fade, out);
        for (const PriceTag& p : prices)
            if (p.deck == parts.deck)
                effects.number(camera, {p.x * kCellSize, p.y * kCellSize, -static_cast<float>(p.lift)}, p.amount,
                               age(p.round), out);
    }
};

std::vector<Triangle> StationScene::view(const Camera& camera, double seconds, bool opening,
                                         const std::vector<Ghost>& ghosts, const std::vector<Figure>& figures,
                                         const std::vector<PriceTag>& prices, Aim* aim) const {
    Posing posing{*parts_, camera, seconds, {}, {}};
    std::vector<Triangle> out;
    out.reserve(parts_->triangles.size());
    Projector add(camera, opening ? posing.flashes() : std::vector<std::pair<Vec3, float>>(), aim, out);
    for (const WorldTriangle& t : parts_->triangles) add(t);
    for (size_t i = 0; i < parts_->leaves.size(); ++i)
        for (WorldTriangle t : parts_->leaves[i]) {
            for (WorldCorner& c : t.c) c.p.y += i % 2 ? parts_->slid[i / 2] : -parts_->slid[i / 2];
            add(t);
        }
    if (opening) posing.land_crates(add);
    posing.open_crates();
    const std::vector<std::pair<Vec3, float>> rings = posing.plants();
    posing.machines();
    posing.temples();
    posing.hotels();
    posing.galleries();
    posing.holosuites();
    posing.orophuxes();
    posing.casinos();
    posing.lavotrons();
    posing.holds();
    posing.medidroids();
    draw_room_doors(*parts_, posing.posed);
    posing.cells();
    posing.discos();
    posing.figures(figures);
    for (const WorldTriangle& t : posing.posed) add(t);
    posing.harvest_rings(rings, out);
    // The rims and models of the blueprints go over everything else that is see-through.
    std::vector<Triangle> plans;
    posing.sites(add, out, plans);
    for (const Ghost& ghost : ghosts) draw_ghost(*parts_, camera, seconds, ghost, out, plans);
    if (aim) posing.mark(*aim, add.found(), opening, add);
    // See-through surfaces write no depth: they go over everything solid.
    std::stable_partition(out.begin(), out.end(), [](const Triangle& t) { return !t.blend; });
    out.insert(out.end(), plans.begin(), plans.end());
    // Lights last: added colour goes over what is already there.
    for (const BlinkingLight& light : parts_->blinking)
        if (light.rule.lit(seconds))
            for (const WorldTriangle& t : light.triangles) add(t);
    posing.room_effects(figures, out);
    const size_t outside = posing.posed.size();
    for (const Parts::Recycler& r : parts_->holosuites) posing.holo_part(r, "windowouter", 0);
    for (size_t i = outside; i < posing.posed.size(); ++i) add(posing.posed[i]);
    posing.event_effects(opening, prices, out);
    return out;
}

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(kSceneWidth, kSceneHeight);
    const StationScene scene(game_dir, start);
    draw_scene(scene.view(Camera()), out);
    return out;
}

}  // namespace startopia
