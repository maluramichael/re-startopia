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

void StationScene::place(const std::vector<RoomPlacement>& rooms, const std::vector<PortablePlacement>& portables,
                         const std::vector<Litter>& litter, const Span& whole_span, bool ship, Deck deck,
                         const Span& own) {
    // On the bio deck the hull and the land are the exterior's; only what stands on it is drawn here.
    const Span segments = deck == Deck::kBio ? Span{whole_span.first, 0} : whole_span;
    Parts* const parts = parts_.get();
    parts->deck = deck;
    const std::string& data = parts->data;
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
    // What has been built since these sizes belongs to the thing.
    const auto tag = [parts](Thing thing, std::vector<WorldTriangle>& list, size_t first, size_t moving) {
        const int number = static_cast<int>(parts->things.size());
        parts->things.push_back(std::move(thing));
        for (size_t i = first; i < list.size(); ++i) list[i].thing = number;
        for (size_t i = moving; i < parts->moving.size(); ++i) parts->moving[i].thing = number;
    };
    Builder scene(data, parts->textures, parts->models, parts->lamps, parts->triangles, parts->moving, parts->blinking);
    std::vector<Vec3> collectors, nodes;
    if (deck == Deck::kBio) parts->lamps.push_back({{-0.35f, 0.25f, -0.9f}, {0.85f, 0.85f, 0.8f}, 0});

    // The inside of a segment is one model, centred on the middle of the floor, with the long wall on the -y side and
    // the end wall with its two doors on the +x side. The other two walls are the same ones turned around.
    constexpr float kSegmentLength = kSegmentCellsAlong * kCellSize, kAcross = kSegmentCellsAcross * kCellSize;
    const std::string hull = data + (deck == Deck::kMid ? "hull2/" : "hull double height/"),
                      hull_file = "hull with lock.SSM";
    const auto halves = [&](int segment) {
        const Vec3 middle{(segment + 0.5f) * kSegmentLength, kAcross / 2, 0};
        return std::array<Transform, 2>{{{middle, 0}, {middle, 1024}}};
    };
    // The platforms of the two lifts, one against each long wall.
    const auto lifts = [&](int segment) {
        const float x = segment * kSegmentLength;
        return std::array<Transform, 2>{{{{x + 512, 256, 0}, 0}, {{x + 3584, 7936, 0}, 1024}}};
    };

    for (int segment = segments.first; segment < segments.end(); ++segment) {
        for (const Transform& at : halves(segment)) scene.lamps(hull, hull_file, at, at.turn == 0);
        for (const Transform& at : lifts(segment)) scene.lamps(data + "Lift/", "lift.ssm", at);
    }
    // ponytail: the lamps of the other rooms are not known; they are lit by the station's.
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck) continue;
        if (room.type == "collector" || room.type == "collector_node") parts->lamps.push_back(room_lamp(room));
        if (room.type == "plaza_lamp")
            scene.lamps(data + "plaza/", "streetlamp.ssm",
                        {room_position(room), static_cast<float>(room.quarter_turns * 512)});
    }

    for (int segment = segments.first; segment < segments.end(); ++segment) {
        for (const Transform& at : halves(segment)) {
            // Towards a neighbour of the player's the bulkhead stands open, else the doors are shut and locked. The
            // blinking windows are one model half each, so they come once.
            const bool open = segments.has(at.turn == 0 ? segment + 1 : segment - 1);
            // The bulkhead at an end of the player's part that was broken open slides like a new one, onto what is
            // drawn of the neighbour's (the exe: door state 9, 0x4F9110).
            const int forced = at.turn == 0 ? (own.broken & 2 && segment == own.end() - 1 ? 1 : -1)
                                            : (own.broken & 1 && segment == own.first ? 0 : -1);
            scene.model(hull, hull_file, at, {"hull", "ceiling", "segment"}, {}, 0, at.turn == 0);
            if (!open) {
                const size_t first = parts->triangles.size(), moving = parts->moving.size();
                scene.model(hull, hull_file, at, {"door left", "door right", "lock", "red"}, {}, 0, at.turn == 0);
                tag({{"HullWall"}}, parts->triangles, first, moving);
                continue;
            }
            // The leaves slide apart along the wall (the exe, 0x5E7FE0). The short ones of the model are for the end of
            // the way, where the long ones would stick out of the hull (assumed).
            const bool opening = forced >= 0
                                     ? own.forced[static_cast<size_t>(forced)] < kBulkheadOpen
                                     : segments.opened < kBulkheadOpen && segment + (at.turn == 0) == segments.moving;
            // The other side of a forced bulkhead is the same pair of leaves seen from behind.
            const int back = at.turn == 0 ? (own.broken & 1 && segment == own.first - 1 ? 0 : -1)
                                          : (own.broken & 2 && segment == own.end() ? 1 : -1);
            const bool forcing = back >= 0 && own.forced[static_cast<size_t>(back)] < kBulkheadOpen;
            const int pair = forced >= 0 ? 1 + forced : forcing ? 1 + back : 0;
            for (const bool left : {true, false}) {
                const std::string part = left ? "door left" : "door right";
                if (opening || forcing) {
                    Builder leaf(data, parts->textures, parts->models, parts->lamps,
                                 parts->leaves[static_cast<size_t>(2 * pair + (left == (at.turn == 0) ? 0 : 1))],
                                 parts->moving, parts->blinking);
                    leaf.model(hull, hull_file, at, {part});
                    continue;
                }
                Transform leaf = at;
                leaf.offset.y += static_cast<float>(left == (at.turn == 0) ? -kBulkheadOpen : kBulkheadOpen);
                scene.model(hull, hull_file, leaf, {part + " open"});
            }
        }
        for (const Transform& at : lifts(segment)) {
            // Without "lifthood", which the original draws only while the lift runs (assumed).
            scene.model(data + "Lift/", "lift.ssm", at, {"lift"});
        }
        // The wall flag hangs in the engineering deck.
        if (deck != Deck::kSub) continue;
        // Where a cargo hold stands before it, the original hangs no flag (seen in play, not read in the exe).
        const int middle = segment * kSegmentCellsAlong + kSegmentCellsAlong / 2;
        if (std::any_of(rooms.begin(), rooms.end(), [&](const RoomPlacement& room) {
                return room.deck == deck && room_at_wall(room.type) && room.y == 0 && room.x <= middle &&
                       room.x + room_footprint(room).along >= middle;
            }))
            continue;
        Transform flag;
        flag.offset = {(segment + 0.5f) * kSegmentLength, kFlagFromWall, 0};
        scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"}, "flagflap", kFlagFrameRate);
    }

    parts->span = segments;
    const int low = segments.first_cell(), high = segments.end_cell(), wide = high - low;
    std::vector<bool> covered(static_cast<size_t>(wide) * kSegmentCellsAcross);
    // The hull opens behind a Viewing Gallery, for its shutters and the stars.
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck || room.type != "viewing_gallery" || room.stage < kStageBuilt) continue;
        const Footprint f = room_footprint(room);
        const float middle = (room.x + f.along / 2.0f) * kCellSize;
        cut_window(parts->triangles, room.y ? kSegmentCellsAcross * kCellSize : 0.0f, middle - 984, middle + 984, -1988,
                   -479);
    }
    // The building site whose work takes away the floor of a cell, -1: none.
    std::vector<int> under(covered.size(), -1);
    // What gets a red line around it: every room and the lifts.
    std::vector<Area> outlined;
    for (int base = low; base < high; base += kSegmentCellsAlong)
        for (const Area& lift : kLifts) outlined.push_back({base + lift.x, lift.y, lift.along, lift.across});
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck) continue;
        const Footprint f = room_footprint(room);
        if (!room_is_furniture(room.type)) outlined.push_back({room.x, room.y, f.along, f.across});
        const size_t first = parts->triangles.size(), moving = parts->moving.size();
        const bool built = room.stage >= kStageBuilt;
        if (!built && room.stage != kStagePlan) {
            Parts::Site site;
            site.room = room;
            RoomPlacement whole = room;
            whole.stage = 0;  // with the parts that move once it stands
            std::vector<Moving> still;
            std::vector<BlinkingLight> dark;
            std::vector<Fitting> droids;
            std::vector<size_t> ends;
            const auto builder = [&](std::vector<WorldTriangle>& out, std::vector<Vec3>& origins) {
                Builder b(data, parts->textures, parts->models, parts->lamps, out, still, dark);
                b.still = true, b.origins = &origins;
                return b;
            };
            const auto free_room = [&](Builder& b, const FreeParts& shown) {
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
                    free_room(b, {true, true, false, true});
                    whole.fittings = all;
                } else
                    floorless = build_rigid(b, data, whole).pit;
            }
            if (room_scalable(room.type)) {
                Builder b = builder(site.pieces, site.piece_origins);
                free_room(b, {false, false, true, false});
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
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, site.grows, 0, parts->moving.size());
            for (WorldTriangle& t : site.pieces) t.thing = static_cast<int>(parts->things.size()) - 1;
            for (int cy = room.y; floorless && cy < room.y + f.across && cy < kSegmentCellsAcross; ++cy)
                for (int cx = room.x; cx < room.x + f.along && cx < high; ++cx)
                    under.at(cy * wide + cx - low) = static_cast<int>(parts->sites.size());
            parts->sites.push_back(std::move(site));
            continue;
        }
        if (room_scalable(room.type)) {
            for (int cy = room.y; built && cy < room.y + f.across; ++cy)
                for (int cx = room.x; cx < room.x + f.along; ++cx) covered.at(cy * wide + cx - low) = true;
            const bool plan = room.stage == kStagePlan;
            const FreeParts shown{!plan, !plan, true, true, !built};
            if (room.type == "brig") {
                build_brig(scene, data, room, shown);
                for (const Fitting& piece : room.fittings)
                    if (built && piece.type == "cell") parts->doors.push_back(piece);
            } else {
                build_free(scene, data, room, parts->charts, shown);
                for (const Fitting& piece : room.fittings)
                    if (built && piece.type == "door")
                        parts->room_doors.push_back({room.type, piece, static_cast<int>(parts->things.size())});
            }
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
            continue;
        }
        // A plan of fixed size is only its blueprint.
        if (room.stage == kStagePlan) {
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
            continue;
        }
        const auto [at, pit] = build_rigid(scene, data, room);
        for (int cy = room.y; built && pit && cy < room.y + f.across && cy < kSegmentCellsAcross; ++cy)
            for (int cx = room.x; cx < room.x + f.along && cx < high; ++cx) covered.at(cy * wide + cx - low) = true;
        if (built && room.type == "recycler")
            parts->recyclers.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "cargo_bay")
            parts->holds.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "temple")
            parts->temples.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "viewing_gallery")
            parts->galleries.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "holosuite")
            parts->holosuites.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "orophux")
            parts->orophuxes.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "casino")
            parts->casinos.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && (hotel_stars(room.type) || room.type == "lavotron"))
            (room.type == "lavotron" ? parts->lavotrons
                                     : parts->hotels[static_cast<size_t>(hotel_stars(room.type) - 1)])
                .push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        for (const StoredCrate& stored : room.cargo) {
            if (stored.waiting) continue;  // the droid has it, or has yet to fetch it
            Transform shelf = at;
            shelf.offset = at.apply(cargo_place(stored.slot));
            crate_model(scene, data, stored.crate, shelf, parts->triangles, parts->textures);
        }
        tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
        // The merchant's ship lies in the dock while its captain trades.
        if (ship && built && room.type == "dry_dock")
            scene.model(data + "DryDock/", "ships.SSM", at, {"carrier", "cargopod"});
        if (built && room.type == "collector") collectors.push_back(at.offset);
        if (built && room.type == "collector_node") nodes.push_back(at.offset);
    }
    for (const Litter& l : litter) {
        if (l.deck != deck) continue;
        const size_t first = parts->triangles.size(), moving = parts->moving.size();
        rubbish(scene, data, false, l.number,
                {{(l.x + 0.5f) * kCellSize, (l.y + 0.5f) * kCellSize, 0}, static_cast<float>(l.number * 700 % 2048)});
        tag({{"Litter"}, l.x, l.y, 1, 1}, parts->triangles, first, moving);
    }
    parts->effects = std::make_unique<Effects>(data, parts->textures, std::move(collectors), std::move(nodes));
    const std::vector<FloorCell>& floor = parts->floor;
    const bool fun = deck == Deck::kMid;
    const std::string flooring = data + "flooring/",
                      red = flooring + "multiplayer/player1/" + (fun ? "pleasure deck/" : "lower deck/");
    for (int y = 0; y < kSegmentCellsAcross; ++y)
        for (int x = low; x < high; ++x) {
            if (covered[y * wide + x - low]) continue;
            const size_t laid = parts->triangles.size();
            FloorPiece piece;
            for (const Area& a : outlined)
                if (!piece.name) piece = outline(x - a.x, y - a.y, a.along, a.across);
            const FloorCell& cell = floor[y * kDeckCellsAlong + (x + kDeckCellsAlong) % kDeckCellsAlong];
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
                std::vector<WorldTriangle>& floor_of = parts->sites[static_cast<size_t>(site)].floor;
                floor_of.insert(floor_of.end(), parts->triangles.begin() + static_cast<std::ptrdiff_t>(laid),
                                parts->triangles.end());
                parts->triangles.resize(laid);
            }
        }

    Builder crates(data, parts->textures, parts->models, parts->lamps, parts->opening, parts->moving, parts->blinking);
    parts->landings.clear();
    for (const PortablePlacement& portable : portables) {
        if (portable.deck != deck) continue;
        Transform at;
        at.turn = static_cast<float>(portable.angle);
        at.offset = portable_position(portable);
        if (deck == Deck::kBio && parts->land) at.offset.z = -ground_height(*parts->land, at.offset.x, at.offset.y);
        const size_t first = parts->opening.size(), moving = parts->moving.size();
        if (portable.type != "bomb") parts->landings.push_back({at.offset, portable.landed});
        if (portable.type == kDeadBody) continue;  // one of the figures
        if (portable.type == "junk") {
            crates.skin.clear();
            rubbish(crates, data, true, portable.x + portable.y * 7, at);
            tag({{"Junk"}, portable.x, portable.y, 1, 1}, parts->opening, first, moving);
            continue;
        }
        if (portable.type == "bomb") {
            // Its light blinks as long as it ticks.
            crates.skin.clear();
            crates.model(data + "Bomb/", "bomb.SSM", at, {"bomb", "bomb off"});
            if (portable.fuse) {
                BlinkingLight light{{2, 5, 0}, {}};
                Builder(data, parts->textures, parts->models, parts->lamps, light.triangles, parts->moving,
                        parts->blinking)
                    .model(data + "Bomb/", "bomb.SSM", at, {"bomb on"});
                parts->blinking.push_back(std::move(light));
            }
            tag({{"BombCrate"}, portable.x, portable.y, 1, 1}, parts->opening, first, moving);
            continue;
        }
        crate_model(crates, data, portable, at, parts->opening, parts->textures);
        // assumption: a crate with something in it reads "crate: content" (CCargoHardPlan::GetName, 0x407BB0)
        Thing crate{{text_key(portable.type)}, portable.x, portable.y, 1, 1};
        if (!portable.content.empty()) crate.keys.push_back(text_key(portable.content));
        tag(std::move(crate), parts->opening, first, moving);
        parts->landings.back().first = first, parts->landings.back().count = parts->opening.size() - first;
    }
}

const std::vector<Lamp>& StationScene::lamps() const {
    return parts_->lamps;
}

std::vector<Triangle> StationScene::view(const Camera& camera, double seconds, bool opening,
                                         const std::vector<Ghost>& ghosts, const std::vector<Figure>& figures,
                                         const std::vector<PriceTag>& prices, Aim* aim) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    std::vector<Triangle> out;
    out.reserve(parts_->triangles.size());
    // What is drawn nearest under the pointer, as an index of things; the figures of this picture come after those of
    // the standing one.
    float nearest = -1e30f;
    int found = -1;
    std::vector<Thing> walking;
    // The point light of a beaming swells and fades: cyan. assumption: its reach, 384 units; the exe only says which
    // colour and how it goes over time (0x5CF5C0).
    std::vector<std::pair<Vec3, float>> flashes;
    if (opening)
        for (const Parts::Landing& l : parts_->landings) {
            const float alpha =
                static_cast<float>(seconds - l.round / double{World::kRoundsPerSecond}) / kBeamGhostSeconds;
            if (l.count && alpha > 0 && alpha < 1)
                flashes.push_back({{l.place.x, l.place.y, l.place.z - 50}, std::sin(kPi * alpha)});
        }
    const auto add = [&](const WorldTriangle& t) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const WorldCorner& in = t.c[i];
            // Bent around the ring, seen from the camera's place on it.
            const Vec3 b = bend(in.p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            std::array<float, 3> light = in.light;
            for (const auto& [at, strength] : flashes) {
                const Vec3 gap{at.x - in.p.x, at.y - in.p.y, at.z - in.p.z};
                const float fade = strength * (1 - std::sqrt(dot(gap, gap)) / 384);
                if (fade <= 0 || t.blend) continue;
                constexpr std::array<float, 3> kColour{0.5f, 0.9f, 1.0f};
                for (size_t k = 0; k < 3; ++k) light[k] = std::min(1.0f, light[k] + fade * kColour[k]);
            }
            c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, in.u, in.v, light};
        }
        const size_t first = out.size();
        clip_and_project(c, t.texture, out, t.blend);
        for (size_t i = first; aim && !t.blend && i < out.size(); ++i) {
            const std::optional<float> depth = depth_at(out[i], aim->x, aim->y);
            if (!depth || *depth <= nearest) continue;
            nearest = *depth;
            found = t.thing;
        }
    };
    for (const WorldTriangle& t : parts_->triangles) add(t);
    for (size_t i = 0; i < parts_->leaves.size(); ++i)
        for (WorldTriangle t : parts_->leaves[i]) {
            for (WorldCorner& c : t.c) c.p.y += i % 2 ? parts_->slid[i / 2] : -parts_->slid[i / 2];
            add(t);
        }
    const auto age = [&](int round) { return static_cast<float>(seconds - round / double{World::kRoundsPerSecond}); };
    std::vector<WorldTriangle> posed;  // what is put together anew for this picture
    if (opening) {
        size_t next = 0;
        const Image& spark = load_glow(parts_->textures, parts_->data, parts_->data, "spark01.tga");
        for (const Parts::Landing& l : parts_->landings) {
            const float alpha = age(l.round) / kBeamGhostSeconds;
            // An open one is drawn from the model that opens, below.
            const bool shut = std::none_of(parts_->open.begin(), parts_->open.end(), [&](const CratePose& c) {
                const Vec3 at = portable_position(c.crate);
                return !c.analysed && std::string(c.take) != "folddown" && at.x == l.place.x && at.y == l.place.y;
            });
            if (!l.count || (shut && (alpha >= 1 || alpha < 0))) continue;
            for (; next < l.first; ++next) add(parts_->opening[next]);
            next += l.count;
            if (shut)
                beam_ghost({parts_->opening.begin() + static_cast<std::ptrdiff_t>(l.first),
                            parts_->opening.begin() + static_cast<std::ptrdiff_t>(next)},
                           l.place, alpha, spark, parts_->textures, posed);
        }
        for (; next < parts_->opening.size(); ++next) add(parts_->opening[next]);
    }
    for (const CratePose& pose_of_crate : parts_->open) {
        Transform at;
        at.turn = static_cast<float>(pose_of_crate.crate.angle);
        at.offset = portable_position(pose_of_crate.crate);
        const Image& skin =
            load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(pose_of_crate.crate.type));
        if (pose_of_crate.analysed) {
            at.turn = pose_of_crate.turn;
            at.offset.z = -kAnalyserHeight;
            for (const Mesh& mesh : parts_->crate.meshes)
                emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, nullptr, parts_->lamps, posed);
            continue;
        }
        for (const Mesh& mesh : parts_->pod.meshes) {
            // The other mesh of the file is a crate that does not move.
            if (mesh.animation.joints.empty() || mesh.name != "pod1") continue;
            const uint32_t last = take_length(mesh.animation, pose_of_crate.take) - 1;
            const std::vector<Affine> joints =
                pose(mesh.animation, take_moment(mesh.animation, pose_of_crate.take, pose_of_crate.progress * last));
            emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, &joints, parts_->lamps, posed);
        }
    }
    std::vector<std::pair<Vec3, float>> rings;  // over the plants marked for harvest: where, and how far they are
    // The shadows first, so that no leaf of another plant is darkened by them. Below SHADOW_TREE_TOO_SMALL_LIMIT none.
    for (const PlantPose& p : parts_->plants)
        if (parts_->land && p.size >= 0.01f)
            shadow(*parts_->land, p.at, 384 * p.size / kShadow[p.type], parts_->shadow, posed);
    // A plant is the meshes of the file that carry its name: "bush_hthm" is "hthm_b", "tree_hthm" the trunk and leaves.
    for (const PlantPose& p : parts_->plants) {
        const std::string name = plant_name(p.type);
        const bool water = p.type >= 18;
        // The file calls the mesh of water_rushes "rush".
        const std::string mesh_name = p.type == 18 ? "rush"
                                      : water      ? name.substr(6)
                                                   : name.substr(5) + (name[0] == 'b' ? "_b" : "_");
        const Model& model = water ? parts_->weeds : parts_->trees;
        Transform at;
        at.turn = static_cast<float>(p.heading);
        at.offset = p.at;
        at.scale = p.size;
        const size_t first = posed.size();
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            const std::string& own = model.meshes[m].name;
            // "weeds" is one of two words for water_weeds; the lily has stalks under it.
            const bool fits = water ? (own == mesh_name || (own == "stalks" && mesh_name == "lily"))
                              : name[0] == 'b'
                                  ? own == mesh_name
                                  : own.compare(0, mesh_name.size(), mesh_name) == 0 && own != name.substr(5) + "_b";
            if (fits)
                emit(model.meshes[m], water ? parts_->weed_pictures[m] : parts_->tree_pictures[m], at, nullptr,
                     parts_->lamps, posed);
        }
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
    for (const Moving& m : parts_->moving) {
        const std::vector<Affine> joints =
            pose(m.mesh.animation, take_moment(m.mesh.animation, m.take, seconds * m.rate));
        const size_t first = posed.size();
        emit(m.mesh, m.pictures, m.at, &joints, parts_->lamps, posed);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = m.thing;
    }
    for (const Parts::Recycler& r : parts_->recyclers)
        for (const RecyclerPart& part : recycler_parts(r.at, parts_->pose_of(r)))
            for (size_t m = 0; m < parts_->recycler.meshes.size(); ++m) {
                const Mesh& mesh = parts_->recycler.meshes[m];
                if (mesh.name != part.mesh) continue;
                const size_t first = posed.size();
                emit(mesh, parts_->recycler_pictures[m], part.at, nullptr, parts_->lamps, posed);
                for (size_t i = first; i < posed.size(); ++i) posed[i].thing = r.thing;
            }
    const auto room_part = [&](const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
                               int thing) {
        const size_t first = posed.size();
        emit(mesh, pictures, at, nullptr, parts_->lamps, posed);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = thing;
    };
    // A stone hangs that high over its place while it comes down or goes again, and a new temple's altar and crystal
    // come down from the sky (the exe, 0x610F00).
    for (const Parts::Recycler& r : parts_->temples)
        for (size_t m = 0; m < parts_->temple.meshes.size(); ++m) {
            const std::string& name = parts_->temple.meshes[m].name;
            if (name == "alter" || name == "crystal") {
                Transform at = r.at;
                at.offset.z -= static_cast<float>(parts_->shrine.descent);
                room_part(parts_->temple.meshes[m], parts_->temple_pictures[m], at, r.thing);
            }
            if (name.compare(0, 6, "temple") != 0) continue;
            const int stone = std::stoi(name.substr(6)) - 1;
            if (!(parts_->shrine.stones >> stone & 1)) continue;
            Transform at = r.at;
            at.offset.z -= static_cast<float>(parts_->shrine.height.at(static_cast<size_t>(stone)));
            room_part(parts_->temple.meshes[m], parts_->temple_pictures[m], at, r.thing);
        }
    // The exe, 0x625670, 0x625D10 and 0x626230: a window "roomNN" is lit while somebody is in compartment NN. The
    // motel's door turns half around while its upper half rises and its lower half sinks, each by its own height. The
    // two star hotel's door is a round shell that turns half around its axis, the three star's two leaves slide apart.
    for (size_t stars = 0; stars < parts_->hotels.size(); ++stars) {
        const Model& hotel = parts_->hotel[stars];
        Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};  // of door1
        for (const Mesh& mesh : hotel.meshes) {
            if (mesh.name != "door1") continue;
            for (const Vec3& p : mesh.points) {
                low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            }
        }
        // The axis of the shell lies 125.5 behind its front (0x625C9B).
        const Vec3 pivot{(low.x + high.x) / 2, stars == 0 ? (low.y + high.y) / 2 : high.y - 125.5f, 0};
        for (const Parts::Recycler& r : parts_->hotels[stars]) {
            const Occupancy now = parts_->occupancy_of(r);
            for (size_t m = 0; m < hotel.meshes.size(); ++m) {
                const Mesh& mesh = hotel.meshes[m];
                const std::vector<const Image*>& own = parts_->hotel_pictures[stars][m];
                // The two star hotel's "door2" is a flat plate that the original does not draw.
                if (mesh.name == "door1" || (mesh.name == "door2" && stars != 1)) {
                    const int side = mesh.name == "door1" ? 1 : -1;
                    Transform moved = r.at;
                    if (stars == 2) {
                        const Vec3 slid = r.at.rotate({side * now.door * (high.x - low.x), 0, 0});
                        moved.offset = {r.at.offset.x + slid.x, r.at.offset.y + slid.y, r.at.offset.z};
                    } else {
                        moved.turn += now.door * 1024;
                        const Vec3 held = r.at.apply(pivot), turned = moved.rotate(pivot);
                        const float rise = stars == 0 ? -side * now.door * (high.z - low.z) : 0;
                        moved.offset = {held.x - turned.x, held.y - turned.y, r.at.offset.z + rise};
                    }
                    const size_t first = posed.size();
                    room_part(mesh, own, moved, r.thing);
                    // Its picture counts as see-through like the hull's (DXT3), but the door is solid: drawn as such
                    // it writes its depth, and the platform hides what has sunk into it.
                    for (size_t i = first; i < posed.size(); ++i) posed[i].blend = false;
                } else if (mesh.name.compare(0, 4, "room") == 0) {
                    const int number = std::atoi(mesh.name.c_str() + 4) - 1;
                    std::vector<const Image*> pictures = own;
                    if (number < 0 || !(now.lit >> number & 1))
                        for (const Image*& picture : pictures) picture = parts_->window_dark;
                    room_part(mesh, pictures, r.at, r.thing);
                }
            }
        }
    }
    // The two shutters slide apart along the window, the stars stand behind them (the exe, 0x612450).
    for (const Parts::Recycler& r : parts_->galleries) {
        const float slid = parts_->occupancy_of(r).door;
        for (size_t m = 0; m < parts_->gallery.meshes.size(); ++m) {
            const std::string& name = parts_->gallery.meshes[m].name;
            const int side = name == "door left" ? 1 : name == "door right" ? -1 : 0;
            if (!side && name != "stars") continue;
            Transform at = r.at;
            const Vec3 aside = r.at.rotate({side * slid, 0, 0});
            at.offset = {at.offset.x + aside.x, at.offset.y + aside.y, at.offset.z};
            const size_t first = posed.size();
            room_part(parts_->gallery.meshes[m], parts_->gallery_pictures[m], at, r.thing);
            for (size_t i = first; !side && i < posed.size(); ++i)
                for (WorldCorner& c : posed[i].c) c.light = {1, 1, 1};  // no lamp dims a star
        }
    }
    // The exe, 0x6196D0: the inner side of the windows goes before what is seen through them, the outer one after it.
    const auto holo_part = [&](const Parts::Recycler& r, const char* name, float sunk) {
        Transform at = r.at;
        at.offset.z += sunk;
        for (size_t m = 0; m < parts_->holo.meshes.size(); ++m)
            if (parts_->holo.meshes[m].name == name)
                room_part(parts_->holo.meshes[m], parts_->holo_pictures[m], at, r.thing);
    };
    for (const Parts::Recycler& r : parts_->holosuites) {
        // assumption: the door sinks into the floor, by its height; the exe only says how far it goes.
        constexpr float kDoorHeight = 286;
        holo_part(r, "door", parts_->show_of(r).door * kDoorHeight);
        holo_part(r, "windowinner", 0);
    }
    for (const Parts::Recycler& r : parts_->orophuxes)
        for (const OrophuxPose& creature : parts_->creatures) {
            if (creature.x != r.x || creature.y != r.y) continue;
            const size_t first = posed.size();
            draw_orophux(parts_->orophux, parts_->orophux_pictures, r.at, creature, parts_->lamps, posed);
            for (size_t i = first; i < posed.size(); ++i) posed[i].thing = r.thing;
        }
    for (const Parts::Recycler& r : parts_->casinos) {
        CasinoPose wheel;  // without news it stands still and dark
        for (const CasinoPose& pose : parts_->wheels)
            if (pose.x == r.x && pose.y == r.y) wheel = pose;
        const size_t first = posed.size();
        for (size_t m = 0; m < parts_->casino.meshes.size(); ++m)
            if (parts_->casino.meshes[m].name == "ball")
                draw_casino(wheel, parts_->casino.meshes[m], parts_->casino_pictures[m], parts_->casino_lights, r.at,
                            parts_->lamps, posed);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = r.thing;
    }
    // The exe, 0x627073.
    for (const Parts::Recycler& r : parts_->lavotrons) {
        const char* const lamp = parts_->occupancy_of(r).lit ? "refresh engaged" : "refresh vacant";
        for (size_t m = 0; m < parts_->lavotron.meshes.size(); ++m)
            if (parts_->lavotron.meshes[m].name == lamp)
                room_part(parts_->lavotron.meshes[m], parts_->lavotron_pictures[m], r.at, r.thing);
    }
    for (const Parts::Recycler& hold : parts_->holds) {
        const auto news = std::find_if(parts_->sorting.begin(), parts_->sorting.end(),
                                       [&](const HoldPose& p) { return p.x == hold.x && p.y == hold.y; });
        // Without news the droid sits where it was built, behind its shut barrier.
        HoldPose pose;
        pose.droid = {46, -300, -10};
        if (news != parts_->sorting.end()) pose = *news;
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
        for (size_t m = 0; m < parts_->cargo.meshes.size(); ++m) {
            const Mesh& mesh = parts_->cargo.meshes[m];
            if (mesh.name == "cargo droid")
                emit(mesh, parts_->cargo_pictures[m], droid, nullptr, parts_->lamps, posed);
            else if (mesh.name == "barrier")
                emit(mesh, parts_->cargo_pictures[m], barrier, nullptr, parts_->lamps, posed);
        }
        const auto crate = [&](const std::string& type, const Vec3& at, float turn) {
            const Image& skin = load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(type));
            for (const Mesh& mesh : parts_->crate.meshes)
                emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), {at, turn}, nullptr, parts_->lamps,
                     posed);
        };
        // CARGO_POD_OFFSET_X/Y/Z = 0, 84, -182, and as far out as it has it.
        if (!pose.carried.empty()) crate(pose.carried, droid.apply({0, 182 + pose.reach, 84}), droid.turn);
        // Where the droid takes it, on the floor.
        if (!pose.handed.empty()) crate(pose.handed, hold.at.apply({-271, 132, 0}), hold.at.turn);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = hold.thing;
    }
    for (const Fitting& piece : parts_->charts) {
        // The exe, 0x5E3530: it hovers, one swing up and down and two slight ones around.
        // assumption: at the 30 pictures a second the original's effects are meant for; it counts pictures there.
        const double pictures = seconds * 30;
        const auto swing = [&](int period) {
            return static_cast<float>(std::sin(std::fmod(pictures, period) * 2 * kPi / period));
        };
        const MedidroidPose* const pose = parts_->droid_of(piece);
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
        emit(parts_->droid, parts_->droid_pictures, at, nullptr, parts_->lamps, posed);
        for (size_t i = 0; i < parts_->things.size(); ++i) {
            const Thing& room = parts_->things[i];
            if (piece.x >= room.x && piece.x < room.x + room.along && piece.y >= room.y &&
                piece.y < room.y + room.across)
                for (size_t t = first; t < posed.size(); ++t) posed[t].thing = static_cast<int>(i);
        }
    }
    draw_room_doors(*parts_, posed);
    for (const Fitting& piece : parts_->doors) {
        const std::vector<SecurityPose::Cell>& cells = parts_->security.cells;
        const auto cell = std::find_if(cells.begin(), cells.end(), [&](const SecurityPose::Cell& c) {
            return c.piece.x == piece.x && c.piece.y == piece.y;
        });
        const Transform at = cell_place(piece);
        // The model has the door open; it shuts to the left, seen from before the cell.
        Transform door = at;
        const std::string shown = cell == cells.end() ? "" : cell->race;
        door.offset = at.apply({cell == cells.end() ? 0 : -kCellDoorWay * (1 - cell->open), 0, 0});
        for (size_t m = 0; m < parts_->prison.meshes.size(); ++m) {
            const Mesh& mesh = parts_->prison.meshes[m];
            if (mesh.name == "cell door")
                emit(mesh, parts_->prison_pictures[m], door, nullptr, parts_->lamps, posed);
            else if (!shown.empty() && mesh.name == shown)
                emit(mesh, parts_->prison_pictures[m], at, nullptr, parts_->lamps, posed);
        }
    }
    // beat: 0 to 1 through a take that is played once a beat, below zero: none.
    const auto put = [&](const Model& model, const std::vector<const Image*>& all, const Transform& at,
                         const char* take, float since, float beat = -1) {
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
                emit(mesh, pictures, at, nullptr, parts_->lamps, posed);
            } else {
                // A take played once rests on its last frame.
                const double frame = beat >= 0   ? beat * take_length(mesh.animation, take)
                                     : since < 0 ? seconds * mesh.animation.frame_rate
                                                 : std::min<double>(since * mesh.animation.frame_rate,
                                                                    take_length(mesh.animation, take) - 1.0);
                const std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, take, frame));
                emit(mesh, pictures, at, &joints, parts_->lamps, posed);
            }
        }
    };
    for (const DiscoPose& disco : parts_->discos) {
        // The glitter on the floor, turned another way every few rounds (the floor of a free room lies at 64).
        const Image& sparkles = load_glow(parts_->textures, parts_->data, parts_->data + "disco/", "discosparkles.tga");
        for (int y = disco.floor.y; disco.playing && y < disco.floor.y + disco.floor.across; ++y)
            for (int x = disco.floor.x; x < disco.floor.x + disco.floor.along; ++x)
                for (WorldTriangle t : tile(x, y, 62, (x * 3 + y * 5 + disco.twinkle) & 7, sparkles)) {
                    t.blend = true;  // added to the floor
                    posed.push_back(t);
                }
        put(parts_->dj, parts_->dj_pictures, {disco.at[0], disco.heading[0]}, disco.take, -1);
        for (size_t i = 1; i < disco.at.size(); ++i)
            for (const size_t m : parts_->light_meshes)
                emit(parts_->disco.meshes[m], parts_->disco_pictures[m], {disco.at[i], disco.heading[i]}, nullptr,
                     parts_->lamps, posed);
    }
    for (const Figure& figure : figures) {
        const Transform at{figure.position, static_cast<float>(figure.heading), figure.scale};
        const size_t first = posed.size();
        const int number = static_cast<int>(parts_->things.size() + walking.size());
        walking.push_back({{figure.key},
                           static_cast<int>(figure.position.x / kCellSize),
                           static_cast<int>(figure.position.y / kCellSize),
                           1,
                           1});
        put(parts_->actors[figure.model], parts_->actor_pictures[figure.model], at, figure.take, figure.since,
            figure.beat);
        if (!figure.crate.empty()) {
            const Image& skin =
                load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(figure.crate));
            put(parts_->crate, {&skin}, {at.apply(kCarryAt), at.turn, kCarryScale}, "Stand", -1);
        }
        if (figure.hologram >= 0)
            hologram(posed, first, figure.hologram,
                     load_glow(parts_->textures, parts_->data, parts_->data + "specialfx/", "hologrid.tga"));
        if (figure.disease && figure.strength > 0) {
            // Added to the skin and then lit, black in the picture is healthy (the exe, 0x64D430).
            const Image& rash = load_glow(parts_->textures, parts_->data, parts_->data + "disease/",
                                          std::string(kSkins[figure.disease - 1]) + ".tga");
            for (size_t i = first, end = posed.size(); i < end; ++i) {
                WorldTriangle t = posed[i];
                t.texture = &rash, t.blend = true;
                for (WorldCorner& c : t.c) {
                    for (float& light : c.light) light *= figure.strength;
                    c.u *= kSkinScale[figure.disease - 1], c.v *= kSkinScale[figure.disease - 1];
                }
                posed.push_back(t);
            }
        }
        if (figure.burst >= 0) scatter(posed, first, figure, parts_->textures);
        if (figure.suck >= 0) suck(posed, first, figure);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = number;
    }
    for (const WorldTriangle& t : posed) add(t);
    // Flat against the screen: a ring of how far the plant is, green, and what is missing, red, round a sickle.
    for (const auto& [place, grown] : rings) {
        const Vec3 b = bend(place, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
        const Vec3 at{dot(d, right), dot(d, down), dot(d, forward)};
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
        board(34, parts_->sickle);
        board(60, parts_->clocks[static_cast<size_t>(std::lround((1 - grown) * 6))]);
    }
    // The rims and models of the blueprints go over everything else that is see-through.
    std::vector<Triangle> plans;
    // What is being built (the exe, 0x5BCA40): in the first third of the work a scaffold grows out of the blueprint, in
    // the second the machinery grows inside it, in the last the finished model grows over both, each model from its
    // bottom to its top. Furniture of a room of free size stays a blueprint until the room stands (seen in a video of
    // the original).
    if (!parts_->sites.empty()) {
        const std::string building = parts_->data + "building/";
        const Image& scaffold = load_texture(parts_->textures, parts_->data, building, "3and1.tga");
        const Image& machinery = load_texture(parts_->textures, parts_->data, building, "internals.tga");
        const auto with = [&](WorldTriangle t, const Image& picture) {
            t.texture = &picture, t.blend = false;
            add(t);
        };
        for (const Parts::Site& site : parts_->sites) {
            const RoomPlacement& room = site.room;
            const auto raised = std::find_if(parts_->rises.begin(), parts_->rises.end(),
                                             [&](const Rise& r) { return r.x == room.x && r.y == room.y; });
            const float progress =
                raised != parts_->rises.end() ? raised->progress : static_cast<float>(room.stage) / kStageBuilt;
            const int phase = std::min(static_cast<int>(progress * 3), 2);
            const float risen = progress * 3 - static_cast<float>(phase);
            std::vector<WorldTriangle> unbuilt;
            std::vector<Vec3> origins;
            if (progress <= 0) {
                // Nothing built yet: the sheet of the plan stays.
                for (const WorldTriangle& t : site.floor) add(t);
                const Footprint f = room_footprint(room);
                draw_ghost(*parts_, camera, seconds, {room.x, room.y, f.along, f.across, true, Ghost::kSheet, room},
                           out, plans);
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
            const Image& blue = solid(parts_->textures, 0x000080, 128);
            const auto seen = view_of(camera);
            draw_model(
                site.pieces, site.piece_origins,
                [&](const WorldTriangle&, const WorldCorner& c, const Vec3&) {
                    return ViewCorner{seen(c.p), 0, 0, {1, 1, 1}};
                },
                [&](const WorldTriangle&) { return &blue; }, true, plans);
            blueprint_model(std::move(unbuilt), origins, true, parts_->textures, camera, plans);
        }
    }
    for (const Ghost& ghost : ghosts) draw_ghost(*parts_, camera, seconds, ghost, out, plans);
    if (aim) {
        // The crates are tagged whether drawn or not: without the opening they are not there.
        const auto at = [&](int i) -> const Thing& {
            const size_t n = static_cast<size_t>(i), fixed = parts_->things.size();
            return n < fixed ? parts_->things[n] : walking[n - fixed];
        };
        aim->thing.reset();
        std::optional<std::array<int, 2>> cell;
        if (const std::optional<Vec3> floor = pick(camera, static_cast<int>(aim->x), static_cast<int>(aim->y)))
            cell = {static_cast<int>(std::floor(floor->x / kCellSize)),
                    static_cast<int>(std::floor(floor->y / kCellSize))};
        if (found >= 0) aim->thing = at(found);
        for (size_t i = 0; cell && !aim->thing && i < parts_->things.size() + walking.size(); ++i) {
            const Thing& thing = at(static_cast<int>(i));
            const bool crate = thing.keys.front().find("crate") != std::string::npos;
            if ((*cell)[0] >= thing.x && (*cell)[0] < thing.x + thing.along && (*cell)[1] >= thing.y &&
                (*cell)[1] < thing.y + thing.across && (opening || !crate))
                aim->thing = thing;
        }
        // Free floor: one cell of the segments the player has.
        const bool free =
            cell && parts_->span.has(segment_of((*cell)[0])) && (*cell)[1] >= 0 && (*cell)[1] < kSegmentCellsAcross;
        const Thing marked = aim->thing ? *aim->thing : free ? Thing{{}, (*cell)[0], (*cell)[1], 1, 1} : Thing{};
        const float shift = 0.05f * std::cos(2 * kPi * static_cast<float>(seconds - std::floor(seconds)));
        for (int corner = 0; aim->marks && marked.along > 0 && corner < 4; ++corner) {
            const bool east = corner & 1, south = corner & 2;
            const Vec3 p{static_cast<float>(marked.x + (east ? marked.along : 0)) * kCellSize,
                         static_cast<float>(marked.y + (south ? marked.across : 0)) * kCellSize, -kMarkHeight};
            const WorldCorner point{p, shift, shift, {1, 1, 1}};
            const WorldCorner along{{p.x + (east ? -kMarkLeg : kMarkLeg), p.y, p.z}, shift + 1, shift, {1, 1, 1}};
            const WorldCorner across{{p.x, p.y + (south ? -kMarkLeg : kMarkLeg), p.z}, shift, shift + 1, {1, 1, 1}};
            // Clockwise seen from above, the front side.
            const bool turned = east == south;
            add({{point, turned ? across : along, turned ? along : across}, &parts_->mark, true});
        }
    }
    // See-through surfaces write no depth: they go over everything solid.
    std::stable_partition(out.begin(), out.end(), [](const Triangle& t) { return !t.blend; });
    out.insert(out.end(), plans.begin(), plans.end());
    // Lights last: added colour goes over what is already there.
    for (const BlinkingLight& light : parts_->blinking)
        if (light.rule.lit(seconds))
            for (const WorldTriangle& t : light.triangles) add(t);
    parts_->effects->add(camera, seconds, out);
    for (const Parts::Recycler& r : parts_->recyclers) {
        const RecyclerPose pose = parts_->pose_of(r);
        const std::array<Vec3, 2> now = muzzle(recycler_arm(r.at, pose.angles)[3].at);
        parts_->effects->flame(camera, now[0], now[1], pose.glow, seconds * World::kRoundsPerSecond, out);
        if (!pose.collector) continue;
        const std::array<Vec3, 2> then = muzzle(recycler_arm(r.at, pose.aimed)[3].at);
        parts_->effects->shot(camera, {then[0].x + then[1].x, then[0].y + then[1].y, then[0].z + then[1].z},
                              *pose.collector, pose.since, out);
    }
    for (const CounterSteam& counter : parts_->steam) {
        if (counter.faulty)
            parts_->effects->sparks(camera, counter.at, parts_->steam_round, out);
        else
            parts_->effects->steam(camera, counter.at, parts_->steam_round, out);
    }
    for (const FountainPose& pose : parts_->water) draw_fountain(camera, pose, *parts_->watery, out);
    for (const Fitting& piece : parts_->charts)
        if (const MedidroidPose* const pose = parts_->droid_of(piece))
            parts_->effects->treatment(camera, pose->at, pose->patient, static_cast<float>(pose->height),
                                       static_cast<float>(pose->radius), pose->left, out);
    for (const SecurityPose::Field& f : parts_->security.fields) {
        // assumption: the bars run along the middle of the posts, over the doors as well while nobody goes through.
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
                parts_->effects->fence(camera, from, to, seconds, out);
            }
        }
    }
    for (const Figure& figure : figures) {
        if (figure.marked > 0)
            parts_->effects->ball(camera, {figure.position.x, figure.position.y, -figure.marked}, figure.restless, out);
        if (figure.badge > 0)
            parts_->effects->badge(camera, {figure.position.x, figure.position.y, -figure.badge}, figure.side, out);
    }
    for (const AnalyserPose& a : parts_->analysers) parts_->effects->analyser(camera, a, out);
    // assumption: the colours of the three lights, as recordings of the original show their spots on the floor.
    constexpr std::array<float, 3> kSpots[] = {{0.55f, 0.05f, 0.05f}, {0.05f, 0.45f, 0.05f}, {0.1f, 0.08f, 0.6f}};
    for (const DiscoPose& disco : parts_->discos)
        for (size_t i = 1; disco.playing && i < disco.at.size(); ++i)
            parts_->effects->spotlight(camera, disco.at[i], disco.spot[i], kSpots[i - 1], out);
    // The dome's middle lies half a cell behind that of the room.
    for (const Parts::Recycler& r : parts_->holosuites)
        parts_->effects->holosuite(camera, parts_->show_of(r), r.at.apply({0, -128, 0}), out);
    const size_t outside = posed.size();
    for (const Parts::Recycler& r : parts_->holosuites) holo_part(r, "windowouter", 0);
    for (size_t i = outside; i < posed.size(); ++i) add(posed[i]);
    for (const RangeRing& r : parts_->rings) parts_->effects->ring(camera, r, out);
    for (const SecurityPose::Shot& s : parts_->security.shots)
        parts_->effects->laser(camera, s.from, s.to, s.age, s.length, s.side, out);
    for (const SecurityPose::Blast& b : parts_->security.blasts) parts_->effects->blast(camera, b.at, b.age, out);
    for (const SecurityPose::Forced& f : parts_->security.forced)
        parts_->effects->forced(camera, f.x, f.opened, f.round, out);
    if (const Temple& t = parts_->shrine; t.wrath > 0 && parts_->deck == Deck::kBio && parts_->land) {
        const float x = t.wrath_at[0] * kCellSize, y = t.wrath_at[1] * kCellSize;
        const float part = static_cast<float>(std::fmod(seconds * World::kRoundsPerSecond, 1.0));
        parts_->effects->wrath(camera, {x, y, -ground_height(*parts_->land, x, y)}, static_cast<float>(t.wrath_height),
                               static_cast<float>(t.wrath - 1) + part, t.descent > 0, out);
    }
    for (const SecurityPose::Razed& r : parts_->security.razed)
        parts_->effects->razing(camera, r.at, r.size, r.age, out);
    for (const SkyPose::Thing& b : parts_->sky.burnt)
        parts_->effects->landing(camera, b.at, b.age / World::kRoundsPerSecond, out);
    for (const SkyPose::Thing& r : parts_->sky.rocks) parts_->effects->meteor(camera, r.at, r.age, r.seed, out);
    for (const SkyPose::Thing& i : parts_->sky.impacts) parts_->effects->impact(camera, i.at, i.age, i.seed, out);
    if (opening)
        for (const Parts::Landing& l : parts_->landings) parts_->effects->landing(camera, l.place, age(l.round), out);
    for (const CratePose& c : parts_->open)
        if (c.crate.type == "hard_plan_crate")
            parts_->effects->sheet(camera, portable_position(c.crate), c.rounds, c.sheet, c.fade, out);
    for (const PriceTag& p : prices)
        if (p.deck == parts_->deck)
            parts_->effects->number(camera, {p.x * kCellSize, p.y * kCellSize, -static_cast<float>(p.lift)}, p.amount,
                                    age(p.round), out);
    return out;
}

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(kSceneWidth, kSceneHeight);
    const StationScene scene(game_dir, start);
    draw_scene(scene.view(Camera()), out);
    return out;
}

}  // namespace startopia
