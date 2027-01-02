// The sub deck's light effects that have no model: the energy collector's plasma ball with its lightning, and the ring
// over the collector node. Shapes, numbers and blending are read from the running original (docs/engine/station.md);
// what the original leaves to chance is here the same for the same moment.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/random.h"
#include "formats/ssm.h"
#include "gfx/canvas.h"
#include "gfx/image.h"
#include "gfx/raster.h"
#include "world/camera.h"

namespace startopia {

// The exe, 0x648EA0: the side of a cone from `from` along `axis`, seen from inside and outside. The picture has its
// middle at the start and a circle of radius `part` around it at the end, turned by `turned`.
struct Cone {
    Vec3 from, axis;
    float narrow, wide;  // its radius at the start and at the end
    int sides;
    float part, turned;
};
// wide_colour: at the end, if it is another one.
void draw_cone(const Camera& camera, const Cone& cone, const std::array<float, 3>& colour, const Image* picture,
               std::vector<Triangle>& out, const std::array<float, 3>* wide_colour = nullptr);

// The ring on the floor that shows how far a Security Column looks.
struct RangeRing {
    Vec3 middle;
    float radius = 0;
    std::array<float, 3> colour{};
};

// What shines over the analyser of a laboratory while a scientist works on what lies there.
struct AnalyserPose {
    int x = 0, y = 0;          // the projector's cell
    float bright = 0;          // 0 to 1
    float round = 0;           // of the game
    int since = 0, until = 0;  // the rounds in which it has thrown off letters
    std::string name;          // of what is looked at, "": nothing any more
    float found = 0;           // 0 to 1: how much of it has been found out
};

struct HoloPose;  // world/station.h

class Effects {
public:
    // The light in a HoloSuite; foot: the middle of its dome on the floor (station_holo.cpp).
    void holosuite(const Camera& camera, const HoloPose& pose, const Vec3& foot, std::vector<Triangle>& out) const;
    // The short beam of a lamp and the halo around it. towards: of length 1; round: of the game.
    void lamp(const Camera& camera, const Vec3& at, const Vec3& towards, const std::array<float, 3>& colour, int round,
              std::vector<Triangle>& out) const;

    // Letters live this long, in rounds.
    static constexpr int kLetterRounds = 50;
    void analyser(const Camera& camera, const AnalyserPose& pose, std::vector<Triangle>& out) const;
    void ring(const Camera& camera, const RangeRing& ring, std::vector<Triangle>& out) const;

    // collectors and nodes: where the rooms' models stand. textures: keeps the pictures, and must outlive this.
    Effects(const std::string& data, std::map<std::string, Image>& textures, std::vector<Vec3> collectors,
            std::vector<Vec3> nodes);

    // Appends what the camera sees of them so many seconds into the mission; goes after the solid triangles.
    void add(const Camera& camera, double seconds, std::vector<Triangle>& out) const;
    // The light around a crate that was beamed down so many seconds ago, for kLandingSeconds: 40 rounds.
    static constexpr float kLandingSeconds = 40 / 6.0f;
    void landing(const Camera& camera, const Vec3& place, float age, std::vector<Triangle>& out) const;
    // The sheet that tumbles over an open crate with a room's plans: rounds: since it opened; open: 0 to 1, at first a
    // grid of dots; fade: 0 to 1, gone.
    void sheet(const Camera& camera, const Vec3& place, float rounds, float open, float fade,
               std::vector<Triangle>& out) const;
    // An amount of energy that rises over a place and fades: what was paid in red, what came in yellow.
    void number(const Camera& camera, const Vec3& place, int amount, float age, std::vector<Triangle>& out) const;
    // The green flame at the muzzle of the recycler's arm: a cone from `from` along `axis`. glow: 0 to 1; round: counts
    // on with time, for its flicker.
    void flame(const Camera& camera, const Vec3& from, const Vec3& axis, float glow, double round,
               std::vector<Triangle>& out) const;
    // What the droid of the health charts throws on its patient: at first two blue cones, then a red one that goes over
    // it from head to foot. droid: the droid's place, foot: the patient's on the floor; left: of the treatment, 200 to
    // 0.
    void treatment(const Camera& camera, const Vec3& droid, const Vec3& foot, float height, float radius, float left,
                   std::vector<Triangle>& out) const;
    // The puffs that rise from a bar's counter; round: counts on between two.
    void steam(const Camera& camera, const Vec3& mouth, float round, std::vector<Triangle>& out) const;
    // What flies from it in their place while the bar is faulty.
    void sparks(const Camera& camera, const Vec3& mouth, float round, std::vector<Triangle>& out) const;
    // The energy on its way from the arm to the collector's ball, so many rounds after the shot.
    static constexpr float kShotRounds = 10, kShotTrail = 11;
    void shot(const Camera& camera, const Vec3& from, const Vec3& collector, float age,
              std::vector<Triangle>& out) const;

    // The bars of a brig's fence between two points of the floor, humming.
    void fence(const Camera& camera, const Vec3& from, const Vec3& to, double seconds,
               std::vector<Triangle>& out) const;
    // The ball over a convict, green at 0 and red at 1.
    void ball(const Camera& camera, const Vec3& middle, float restless, std::vector<Triangle>& out) const;
    // The logo of a side's corporation, over whoever it employs.
    void badge(const Camera& camera, const Vec3& middle, int side, std::vector<Triangle>& out) const;
    // A laser shot so many rounds ago, and an explosion on the floor.
    static constexpr float kLaserRounds = 3, kBlastRounds = 12, kImpactRounds = 6, kRazingRounds = 12;
    void laser(const Camera& camera, const Vec3& from, const Vec3& to, float age, float length, int side,
               std::vector<Triangle>& out) const;
    void blast(const Camera& camera, const Vec3& place, float age, std::vector<Triangle>& out) const;
    // The sparks off the leaves of a forced bulkhead at x. opened: how far they have slid, round: of the game.
    void forced(const Camera& camera, float x, int opened, float round, std::vector<Triangle>& out) const;
    // The wrath of Zedem: a cloud of fire spreading so high over the place of the new temple, and its light on the
    // land, once the temple comes down (lit). since: rounds.
    void wrath(const Camera& camera, const Vec3& ground, float height, float since, bool lit,
               std::vector<Triangle>& out) const;
    // What goes off over a worn out room that is torn down, so many rounds ago (kRazingRounds).
    void razing(const Camera& camera, const Vec3& at, float size, float age, std::vector<Triangle>& out) const;
    // A meteor in flight, and what it throws up where it comes down, so many rounds ago (kImpactRounds).
    void meteor(const Camera& camera, const Vec3& at, float round, uint32_t seed, std::vector<Triangle>& out) const;
    void impact(const Camera& camera, const Vec3& at, float age, uint32_t seed, std::vector<Triangle>& out) const;

private:
    // Swings between 0 and 1: two of them draw the ring.
    struct Swing {
        float value = 0.5f, speed = 0.003f, pull = 0.003f;
        void step(Random& random);
    };
    struct Ring {
        Swing along, up;
        Random random;
        int64_t frames = 0;
    };

    std::vector<Vec3> collectors_, nodes_;
    const Image *plasma_, *shine_, *bolt_, *beams_, *spark_, *dot_, *digits_, *flame_, *scan_, *glow_, *field_, *haze_,
        *hum_, *blast_, *white_, *letters_, *words_, *smoke_, *fire_, *glare_, *halo_, *solid_, *clouds_, *screen_;
    // The colours of a spark, 0 to 1, by the rounds it has lived.
    static constexpr int kSparkLife = 28;
    std::array<std::array<float, 3>, kSparkLife> spark_colours_{};
    Font font_;                          // of words_
    std::array<const Image*, 4> logos_;  // by side
    // The base shape of the ball, on the unit sphere and in the original's axes (y down, z across).
    std::vector<Vec3> sphere_;
    std::vector<std::array<int, 3>> faces_;
    // ponytail: where the swings stood at the last picture; a jump back in time starts over from the beginning.
    mutable Ring ring_;
};

}  // namespace startopia
