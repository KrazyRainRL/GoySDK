#pragma once
#include "../Modules/Module.hpp"
#include "../Components/Includes.hpp"
#include "Config.hpp"
#include "LiveObsBuilder.hpp"
#include "Humanizer.hpp"
#include "ViGemController.hpp"
#include <memory>
#include <array>
#include <chrono>
#include <atomic>

namespace RLInference { class Bot; struct ActionOutput; }

namespace GoySDK {

// Per-player bot slot (splitscreen)
struct PlayerBotSlot {
    int modelIdx = -1;  // -1 = human control, 0+ = model index
    std::unique_ptr<RLInference::Bot> bot;
    std::unique_ptr<LiveObsBuilder> obsBuilder;
    Config config;
    Humanizer humanizer;
    std::array<float, 8> lastAction{};
    int tickCounter = 0;

    PlayerSnapshot localSnapshot{};
    APlayerController_TA* assignedPC = nullptr;  // Tracked PC for this slot

    bool IsBot() const { return modelIdx >= 0 && bot != nullptr; }
};

class GoySDKModule : public Module {
public:
    GoySDKModule();
    ~GoySDKModule() override;

    void OnCreate();
    void OnDestroy();

    static void Initialize();
    static void Hook();

    // Event callbacks
    static void OnGameEventStart(PreEvent& event);
    static void OnGameEventDestroyed(PreEvent& event);
    static void PlayerTickCalled(const PostEvent& event);

    // Toggle bot system on/off
    static void ToggleBot();

    // Switch model for a slot (-1 = human)
    static bool SwitchModel(int profileIdx);
    static bool AssignModel(int slotIdx, int modelIdx);  // -1 = human
    static int GetCurrentModelIdx() { return playerSlots_[0].modelIdx; }

    static bool IsActive() { return botActive_; }
    static Config& GetConfig() { return playerSlots_[0].config; }
    static PlayerBotSlot& GetSlot(int idx) { return playerSlots_[idx]; }
    static int GetLocalPlayerCount() { return localPlayerCount_; }
    static bool IsInGame() { return gameEvent_ != nullptr; }
    static bool IsModelLoading() { return modelLoading_; }

    static InputMethod GetInputMethod() { return inputMethod_; }
    static void SetInputMethod(InputMethod m);

    static void AddSplitscreen();
    static void RemoveSplitscreen();
    static void TickJoinCountdowns();

    // Max supported local players
    static constexpr int kMaxSlots = 4;

private:
    // Core inference tick — called per-slot
    static void RunSlotInferenceTick(int slotIdx, APlayerController_TA* pc);

    static bool IsGameEventValid();

    // Read full game state from RLSDK
    static void ReadGameState(APlayerController_TA* anyPC);

    static void SyncLocalPlayers();

    static void ReadBoostPads();

    // Load a bot into a specific slot
    static bool LoadBotForSlot(int slotIdx, int modelIdx);

    // --- Per-slot state ---
    static std::array<PlayerBotSlot, 4> playerSlots_;
    static int localPlayerCount_;

    // --- Shared state (read once per frame) ---
    static AGameEvent_Soccar_TA*         gameEvent_;
    static bool                          botActive_;

    static PhysSnapshot                  ballSnapshot_;
    static std::vector<PlayerSnapshot>   allPlayers_;
    static std::array<BoostPadState, 34> padStates_;

    // Timing for boost pad timer estimation
    static std::array<std::chrono::steady_clock::time_point, 34> padPickupTimes_;
    static std::array<bool, 34> padWasAvailable_;

    // Kickoff detection (shared)
    static bool isKickoff_;
    static float kickoffTimer_;

    // Frame dedup — only read game state once per tick
    static int lastFrameTickCount_;

    // One-shot diagnostics
    static bool boostDiagDone_;

    // --- Input method ---
    static ViGemController vigemCtrl_;
    static InputMethod     inputMethod_;
    static std::array<int, 4> joinPressCountdown_;

    // Input delivery — routes to Internal or ViGEm
    static void ApplySlotInput(int slotIdx, APlayerController_TA* pc,
                               float throttle, float steer, float pitch, float yaw, float roll,
                               bool jump, bool boost, bool handbrake);

    // --- Automation ---
    static bool autoSkipReplay_;
    static bool autoForfeit_;
    static int  autoForfeitScoreDiff_;
    static int  autoForfeitTimeSec_;
    static bool autoRequeue_;       // placeholder
    static bool autoChat_;          // placeholder
    static int  skipReplayCooldown_;
    static bool forfeitVotedThisMatch_;
    static bool modelLoading_;

public:
    static bool& AutoSkipReplay()       { return autoSkipReplay_; }
    static bool& AutoForfeit()          { return autoForfeit_; }
    static int&  AutoForfeitScoreDiff() { return autoForfeitScoreDiff_; }
    static int&  AutoForfeitTimeSec()   { return autoForfeitTimeSec_; }
    static bool& AutoRequeue()          { return autoRequeue_; }
    static bool& AutoChat()             { return autoChat_; }
};

}  // namespace GoySDK

extern GoySDK::GoySDKModule GoySDKMod;
