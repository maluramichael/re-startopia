// What the original plays before its English credits: Arona Daal comes up in the port of an empty deck and says goodbye
// (Credits::Update, 0x49F640, states 0 to 4). No window and no sound output: seconds go in, triangles come out, and
// cues() says which sound starts when.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "formats/ssm.h"
#include "gfx/image.h"
#include "gfx/raster.h"
#include "world/camera.h"

namespace startopia {

class CreditsOpening {
public:
    // Reads the models below game_dir. Throws if a file is missing or broken.
    explicit CreditsOpening(const std::string& game_dir);

    // Only Arona's English speech exists, so the original leaves the scene out in every other language.
    static bool plays_in(const std::string& language) { return language == "English"; }

    // Seconds until the text of the credits begins, and until Arona speaks.
    double length() const;
    double speech() const { return speech_; }
    // The dome has turned away and all the light is there; until then the music from before fades.
    double risen() const;

    // The scene at that moment, projected for a kSceneWidth x kSceneHeight picture. The textures live as long as this
    // object.
    std::vector<Triangle> scene(double seconds) const;
    // How bright it is, 0 to 1: it comes out of the dark and goes back into it.
    float light(double seconds) const;
    // Where it is seen from.
    Camera camera(double seconds) const;

    struct Cue {
        enum Voice { kHum, kPort, kSpeech };  // a new sound of a voice ends the one before
        double at;                            // seconds
        Voice voice;
        std::string file;  // below the game's folder
        bool loop;
    };
    // In the order of their time.
    const std::vector<Cue>& cues() const { return cues_; }

private:
    const Mesh& part(const std::string& name) const;

    Model port_, arona_;
    const Mesh* body_ = nullptr;  // the mesh of arona_ that has joints
    std::map<std::string, Image> textures_;
    double speech_ = 0, talk_ = 0;  // seconds: when the speech starts, how long the take is
    std::vector<Cue> cues_;
};

}  // namespace startopia
