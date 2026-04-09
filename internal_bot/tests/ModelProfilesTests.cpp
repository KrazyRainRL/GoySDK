#include "../GoySDK/Config.hpp"
#include "../GoySDK/LiveObsBuilder.hpp"

#include <array>
#include <iostream>
#include <vector>

namespace GoySDK {

const FVector BOOST_LOCATIONS[34] = {};

}  // namespace GoySDK

namespace {

bool Expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << "\n";
        return false;
    }
    return true;
}

GoySDK::PhysSnapshot MakeBall() {
    GoySDK::PhysSnapshot ball{};
    ball.pos = {0.0f, 0.0f, 92.75f};
    ball.vel = {0.0f, 0.0f, 0.0f};
    ball.angVel = {0.0f, 0.0f, 0.0f};
    ball.rotMat.forward = {1.0f, 0.0f, 0.0f};
    ball.rotMat.right = {0.0f, 1.0f, 0.0f};
    ball.rotMat.up = {0.0f, 0.0f, 1.0f};
    return ball;
}

GoySDK::PlayerSnapshot MakeLocalPlayer() {
    GoySDK::PlayerSnapshot player{};
    player.teamIndex = 0;
    player.carId = 7;
    player.boost = 57.0f;
    player.isOnGround = true;
    player.hasFlipOrJump = true;
    player.hasJumped = false;
    player.isDemoed = false;
    player.prevAction = {1.0f, -0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
    player.phys.pos = {120.0f, -340.0f, 17.0f};
    player.phys.vel = {500.0f, 0.0f, 0.0f};
    player.phys.angVel = {0.0f, 0.0f, 0.5f};
    player.phys.rotMat.forward = {1.0f, 0.0f, 0.0f};
    player.phys.rotMat.right = {0.0f, 1.0f, 0.0f};
    player.phys.rotMat.up = {0.0f, 0.0f, 1.0f};
    return player;
}

}  // namespace

int main() {
    bool ok = true;

    ok &= Expect(GoySDK::kModelProfiles.size() == 2,
                 "expected exactly two shipped playable model profiles");
    ok &= Expect(std::string(GoySDK::kModelProfiles[0].name) == "MechModel",
                 "expected MechModel to be the default shipped profile");
    ok &= Expect(std::string(GoySDK::kModelProfiles[1].name) == "DefensiveModel",
                 "expected DefensiveModel to remain as the second shipped profile");

    GoySDK::Config abuseCfg;
    abuseCfg.LoadProfile(0);

    ok &= Expect(std::string(abuseCfg.GetProfileName()) == "MechModel",
                 "expected profile 0 to load MechModel");
    ok &= Expect(abuseCfg.teamSize == 3,
                 "expected MechModel to use 3v3-compatible team sizing");
    ok &= Expect(abuseCfg.tickSkip == 8,
                 "expected MechModel tick skip to remain 8");
    ok &= Expect(abuseCfg.GetExpectedObsCount() == 225,
                 "expected MechModel obs size to be 225");
    ok &= Expect(abuseCfg.sharedHeadSizes == std::vector<int>({1024, 1024, 1024, 1024, 512}),
                 "expected MechModel shared head sizes to match mech bundle");
    ok &= Expect(abuseCfg.policySizes == std::vector<int>({1024, 1024, 1024, 1024, 512}),
                 "expected MechModel policy sizes to match mech bundle");

    GoySDK::LiveObsBuilder builder(abuseCfg);
    std::array<GoySDK::BoostPadState, 34> pads{};
    for (auto& pad : pads) {
        pad.available = true;
        pad.timer = 0.0f;
    }

    std::vector<GoySDK::PlayerSnapshot> livePlayers;
    livePlayers.push_back(MakeLocalPlayer());

    const std::vector<float> obs = builder.BuildObs(livePlayers.front(), MakeBall(), livePlayers, pads);
    ok &= Expect(static_cast<int>(obs.size()) == 225,
                 "expected MechModel live obs builder to pad sparse matches to 225 features");

    return ok ? 0 : 1;
}
