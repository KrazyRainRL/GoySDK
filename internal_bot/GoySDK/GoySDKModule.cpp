#include "GoySDKModule.hpp"
#include "DiscreteActionMask.hpp"
#include "StateSemantics.hpp"
#include <RLInference.hpp>

#include <filesystem>
#include <cmath>
#include <cctype>
#include <sstream>

namespace GoySDK {

// Boost pad positions matching CommonValues::BOOST_LOCATIONS (RLGymCPP).
const FVector BOOST_LOCATIONS[34] = {
    {    0.f, -4240.f,   73.f},  // 0  big mid-back blue
    {-1792.f, -4184.f,   73.f},  // 1  big corner blue-left
    { 1792.f, -4184.f,   73.f},  // 2  big corner blue-right
    {-3072.f, -4096.f,   73.f},  // 3  big far corner blue-left
    { 3072.f, -4096.f,   73.f},  // 4  big far corner blue-right
    { -940.f, -3308.f,   73.f},  // 5  small
    {  940.f, -3308.f,   73.f},  // 6  small
    {    0.f, -2816.f,   73.f},  // 7  small
    {-3584.f, -2484.f,   73.f},  // 8  big side blue-left
    { 3584.f, -2484.f,   73.f},  // 9  big side blue-right
    {-1788.f, -2300.f,   73.f},  // 10 small
    { 1788.f, -2300.f,   73.f},  // 11 small
    {-2048.f, -1036.f,   73.f},  // 12 small
    {    0.f, -1024.f,   73.f},  // 13 small
    { 2048.f, -1036.f,   73.f},  // 14 small
    {-3584.f,     0.f,   73.f},  // 15 big mid-side left
    {-1024.f,     0.f,   73.f},  // 16 small
    { 1024.f,     0.f,   73.f},  // 17 small
    { 3584.f,     0.f,   73.f},  // 18 big mid-side right
    {-2048.f,  1036.f,   73.f},  // 19 small
    {    0.f,  1024.f,   73.f},  // 20 small
    { 2048.f,  1036.f,   73.f},  // 21 small
    {-1788.f,  2300.f,   73.f},  // 22 small
    { 1788.f,  2300.f,   73.f},  // 23 small
    {-3584.f,  2484.f,   73.f},  // 24 big side orange-left
    { 3584.f,  2484.f,   73.f},  // 25 big side orange-right
    {    0.f,  2816.f,   73.f},  // 26 small
    { -940.f,  3308.f,   73.f},  // 27 small
    {  940.f,  3308.f,   73.f},  // 28 small
    {-3072.f,  4096.f,   73.f},  // 29 big far corner orange-left
    { 3072.f,  4096.f,   73.f},  // 30 big far corner orange-right
    {-1792.f,  4184.f,   73.f},  // 31 big corner orange-left
    { 1792.f,  4184.f,   73.f},  // 32 big corner orange-right
    {    0.f,  4240.f,   73.f},  // 33 big mid-back orange
};

// --- Static members ---
std::array<PlayerBotSlot, 4>  GoySDKModule::playerSlots_;
int                           GoySDKModule::localPlayerCount_ = 0;
AGameEvent_Soccar_TA*         GoySDKModule::gameEvent_ = nullptr;
bool                          GoySDKModule::botActive_ = false;
PhysSnapshot                  GoySDKModule::ballSnapshot_{};
std::vector<PlayerSnapshot>   GoySDKModule::allPlayers_;
std::array<BoostPadState, 34> GoySDKModule::padStates_;
std::array<std::chrono::steady_clock::time_point, 34> GoySDKModule::padPickupTimes_;
std::array<bool, 34>          GoySDKModule::padWasAvailable_;
bool                          GoySDKModule::isKickoff_ = false;
float                         GoySDKModule::kickoffTimer_ = 0.0f;
int                           GoySDKModule::lastFrameTickCount_ = -1;
bool                          GoySDKModule::boostDiagDone_ = false;
ViGemController               GoySDKModule::vigemCtrl_;
InputMethod                   GoySDKModule::inputMethod_ = InputMethod::Internal;
std::array<int, 4>            GoySDKModule::joinPressCountdown_ = {};

bool                          GoySDKModule::autoSkipReplay_ = false;
bool                          GoySDKModule::modelLoading_ = false;
bool                          GoySDKModule::autoForfeit_ = false;
int                           GoySDKModule::autoForfeitScoreDiff_ = 5;
int                           GoySDKModule::autoForfeitTimeSec_ = 30;
bool                          GoySDKModule::autoRequeue_ = false;
bool                          GoySDKModule::autoChat_ = false;
int                           GoySDKModule::skipReplayCooldown_ = 0;
bool                          GoySDKModule::forfeitVotedThisMatch_ = false;

// Big pads respawn in 10s, small pads in 4s.
static bool IsBigPad(int idx) {
    static const bool big[34] = {
        1,1,1,1,1, 0,0,0, 1,1, 0,0,0,0,0, 1,0,0,1, 0,0,0,0,0, 1,1, 0,0,0, 1,1,1,1,1
    };
    return big[idx];
}

// Model file base path (same directory as the injected DLL)
static std::filesystem::path GetBasePath() {
    char dllPath[MAX_PATH];
    HMODULE hm = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&GoySDKModule::Initialize), &hm);
    GetModuleFileNameA(hm, dllPath, MAX_PATH);
    return std::filesystem::path(dllPath).parent_path();
}

// ---------------------------------------------------------------------------
//  Unified input delivery
// ---------------------------------------------------------------------------

void GoySDKModule::ApplySlotInput(int slotIdx, APlayerController_TA* pc,
                                   float throttle, float steer, float pitch, float yaw, float roll,
                                   bool jump, bool boost, bool handbrake) {
    if (inputMethod_ == InputMethod::ViGem) {
        // Lazy-connect pad on first use
        if (!vigemCtrl_.IsPadConnected(slotIdx)) {
            if (!vigemCtrl_.IsInitialized()) vigemCtrl_.Initialize();
            if (vigemCtrl_.ConnectPad(slotIdx)) {
                Console.Write("[GoySDK] ViGEm pad " + std::to_string(slotIdx) + " lazy-connected in ApplySlotInput");
            } else {
                Console.Error("[GoySDK] ViGEm pad " + std::to_string(slotIdx) + " failed to connect");
                return;
            }
        }
        vigemCtrl_.SendInput(slotIdx, throttle, steer, pitch, yaw, roll, jump, boost, handbrake);
    } else {
        ACar_TA* car = pc->Car;
        if (car) {
            pc->bOverrideInput = 1;
            pc->OverrideInput.Throttle = throttle;
            pc->OverrideInput.Steer    = steer;
            pc->OverrideInput.Pitch    = pitch;
            pc->OverrideInput.Yaw      = yaw;
            pc->OverrideInput.Roll     = roll;
            pc->OverrideInput.bJump          = jump ? 1 : 0;
            pc->OverrideInput.bActivateBoost = boost ? 1 : 0;
            pc->OverrideInput.bHoldingBoost  = boost ? 1 : 0;
            pc->OverrideInput.bHandbrake     = handbrake ? 1 : 0;
        }
    }
}

void GoySDKModule::SetInputMethod(InputMethod m) {
    if (m == inputMethod_) return;

    InputMethod old = inputMethod_;
    inputMethod_ = m;

    // Switching away from ViGem — send neutral and disconnect all pads
    if (old == InputMethod::ViGem) {
        for (int i = 0; i < kMaxSlots; i++) {
            vigemCtrl_.SendNeutral(i);
            vigemCtrl_.DisconnectPad(i);
        }
    }

    // Switching to ViGem — ensure bus client is initialized and connect pad 0
    if (m == InputMethod::ViGem) {
        if (!vigemCtrl_.IsInitialized()) {
            if (!vigemCtrl_.Initialize()) {
                Console.Error("[GoySDK] Failed to initialize ViGEm bus. Is ViGEmBus driver installed?");
                inputMethod_ = InputMethod::Internal;
                return;
            }
        }
        // Connect pad 0 now so RL recognizes the controller before a game starts
        if (!vigemCtrl_.IsPadConnected(0)) {
            vigemCtrl_.ConnectPad(0);
            Console.Write("[GoySDK] ViGEm pad 0 connected for primary player.");
        }
    }

    // Switching away from Internal — clear SDK overrides
    if (old == InputMethod::Internal) {
        for (auto& slot : playerSlots_) {
            if (slot.assignedPC) {
                slot.assignedPC->bOverrideInput = 0;
                memset(&slot.assignedPC->OverrideInput, 0, sizeof(FVehicleInputs));
            }
        }
    }

    const char* name = (m == InputMethod::ViGem) ? "ViGEm (Virtual Controller)" : "Internal (SDK Override)";
    Console.Notify(std::string("[GoySDK] Input method: ") + name);
}

// ---------------------------------------------------------------------------

GoySDKModule::GoySDKModule()
    : Module("GoySDK", "Neural network Rocket League bot (private matches)", States::STATES_All) {
    OnCreate();
}

GoySDKModule::~GoySDKModule() { OnDestroy(); }

void GoySDKModule::OnCreate() {
    padWasAvailable_.fill(true);
    auto now = std::chrono::steady_clock::now();
    padPickupTimes_.fill(now);
    boostDiagDone_ = false;
    lastFrameTickCount_ = -1;
}

void GoySDKModule::OnDestroy() {
    vigemCtrl_.Shutdown();
    for (auto& slot : playerSlots_) {
        slot.bot.reset();
        slot.obsBuilder.reset();
    }
}

void GoySDKModule::Hook() {
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.PostBeginPlay", OnGameEventStart);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Active.BeginState", OnGameEventStart);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Countdown.BeginState", OnGameEventStart);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Destroyed", OnGameEventDestroyed);
    Events.HookEventPost("Function TAGame.PlayerController_TA.PlayerTick", PlayerTickCalled);
}

// ---------------------------------------------------------------------------
//  Bot Loading
// ---------------------------------------------------------------------------
EXTERN_C IMAGE_DOS_HEADER __ImageBase;

bool GoySDKModule::LoadBotForSlot(int slotIdx, int modelIdx) {
    if (slotIdx < 0 || slotIdx >= kMaxSlots) return false;
    if (modelIdx < 0 || modelIdx >= (int)kModelProfiles.size()) return false;

    modelLoading_ = true;
    auto& slot = playerSlots_[slotIdx];
    slot.bot.reset();
    slot.obsBuilder.reset();

    slot.config.LoadProfile(modelIdx);
    slot.modelIdx = modelIdx;

    // Get DLL Module Handle
    HINSTANCE hInst = (HINSTANCE)&__ImageBase;

    // Load from Windows resources
    auto load_res = [&](int id, const void*& data, size_t& size) {
        HRSRC hRes = FindResourceA(hInst, MAKEINTRESOURCEA(id), (LPCSTR)10); // RT_RCDATA is 10
        if (!hRes) return false;
        HGLOBAL hMem = LoadResource(hInst, hRes);
        if (!hMem) return false;
        size = SizeofResource(hInst, hRes);
        data = LockResource(hMem);
        return data != nullptr;
    };

    const void* sharedData = nullptr; size_t sharedSize = 0;
    const void* policyData = nullptr; size_t policySize = 0;

    if (!load_res(slot.config.sharedHeadResId, sharedData, sharedSize) ||
        !load_res(slot.config.policyResId, policyData, policySize)) {
        Console.Error("[GoySDK] Slot " + std::to_string(slotIdx) +
                      ": Embedded model files not found for " + std::string(slot.config.GetProfileName()));
        slot.modelIdx = -1;
        return false;
    }

    try {
        RLInference::BotConfig botCfg(
            RLInference::BotType::GigaLearn,
            "", // no file path
            "", // no secondary file path
            slot.config.sharedHeadSizes,
            slot.config.tickSkip,
            false,  // auto_tick_skip OFF
            slot.config.GetExpectedObsCount(),
            slot.config.policySizes,
            slot.config.useLeakyRelu
        );
        botCfg.primary_model_data = sharedData;
        botCfg.primary_model_size = sharedSize;
        botCfg.secondary_model_data = policyData;
        botCfg.secondary_model_size = policySize;

        slot.bot = std::make_unique<RLInference::Bot>(botCfg, nullptr);
        slot.obsBuilder = std::make_unique<LiveObsBuilder>(slot.config);
        slot.humanizer = Humanizer(slot.config.smoothFactor, slot.config.deadzone, slot.config.jitterAmount);
        slot.lastAction.fill(0.f);
        slot.tickCounter = 0;

        Console.Notify("[GoySDK] Slot " + std::to_string(slotIdx) +
                       ": Loaded " + std::string(slot.config.GetProfileName()) +
                       " (" + std::string(kModelProfiles[modelIdx].supportedModes) +
                       ", obs=" + std::to_string(slot.config.GetExpectedObsCount()) + ")");
        modelLoading_ = false;
        return true;
    } catch (const std::exception& e) {
        Console.Error("[GoySDK] Slot " + std::to_string(slotIdx) +
                      ": Failed to load model: " + std::string(e.what()));
        slot.modelIdx = -1;
        modelLoading_ = false;
        return false;
    }
}

// ---------------------------------------------------------------------------
//  Initialize / Toggle / Model Management / Splitscreen
// ---------------------------------------------------------------------------

void GoySDKModule::AddSplitscreen() {
    if (gameEvent_) {
        Console.Error("[GoySDK] Cannot add splitscreen during an active game");
        return;
    }

    // Get the real viewport client instance
    auto* gvc = Instances.GetInstanceOf<UGameViewportClient_TA>();
    if (!gvc) {
        Console.Error("[GoySDK] Cannot find GameViewportClient_TA");
        return;
    }

    // Make sure splitscreen isn't disabled
    gvc->bSplitScreenDisabled = 0;

    // Find the next available controller ID (0 = primary player)
    int nextId = -1;
    for (int id = 1; id < kMaxSlots; id++) {
        ULocalPlayer* existing = gvc->eventFindPlayerByControllerId(id);
        if (!existing) {
            nextId = id;
            break;
        }
    }
    if (nextId < 0) {
        Console.Error("[GoySDK] Max splitscreen slots reached");
        return;
    }

    FString outError;
    ULocalPlayer* newPlayer = gvc->eventCreatePlayer(nextId, true, outError);
    if (newPlayer) {
        Console.Notify("[GoySDK] Splitscreen player added (controller " + std::to_string(nextId) + ")");
    } else {
        std::string errMsg = outError.ToString();
        Console.Error("[GoySDK] Failed to create splitscreen player: " + (errMsg.empty() ? "unknown error" : errMsg));
        return;
    }

    // If ViGEm mode, connect a pad for this slot so input routing works in-game
    if (inputMethod_ == InputMethod::ViGem) {
        if (!vigemCtrl_.IsInitialized()) {
            if (!vigemCtrl_.Initialize()) {
                Console.Error("[GoySDK] Failed to initialize ViGEm bus");
                return;
            }
        }
        if (!vigemCtrl_.IsPadConnected(nextId)) {
            if (vigemCtrl_.ConnectPad(nextId)) {
                Console.Write("[GoySDK] ViGEm pad " + std::to_string(nextId) + " connected for splitscreen input.");
            }
        }
    }
}

void GoySDKModule::RemoveSplitscreen() {
    if (gameEvent_) {
        Console.Error("[GoySDK] Cannot remove splitscreen during an active game");
        return;
    }

    auto* gvc = Instances.GetInstanceOf<UGameViewportClient_TA>();
    if (!gvc) {
        Console.Error("[GoySDK] Cannot find GameViewportClient_TA");
        return;
    }

    // Find the last splitscreen player (highest controller ID > 0)
    int lastId = -1;
    ULocalPlayer* lastPlayer = nullptr;
    for (int id = kMaxSlots - 1; id >= 1; id--) {
        ULocalPlayer* lp = gvc->eventFindPlayerByControllerId(id);
        if (lp) {
            lastId = id;
            lastPlayer = lp;
            break;
        }
    }

    if (!lastPlayer) {
        Console.Write("[GoySDK] No splitscreen players to remove");
        return;
    }

    bool removed = gvc->eventRemovePlayer(lastPlayer);
    if (removed) {
        Console.Notify("[GoySDK] Splitscreen player removed (controller " + std::to_string(lastId) + ")");
    } else {
        Console.Error("[GoySDK] Failed to remove splitscreen player");
    }

    // If ViGEm mode, disconnect the corresponding pad
    if (inputMethod_ == InputMethod::ViGem && vigemCtrl_.IsPadConnected(lastId)) {
        vigemCtrl_.SendNeutral(lastId);
        vigemCtrl_.DisconnectPad(lastId);
        Console.Write("[GoySDK] Disconnected ViGEm pad " + std::to_string(lastId));
    }
}

void GoySDKModule::TickJoinCountdowns() {
    for (int i = 0; i < kMaxSlots; i++) {
        if (joinPressCountdown_[i] < 0) {
            // Delay phase — waiting for RL to recognize the new pad
            joinPressCountdown_[i]++;
            if (joinPressCountdown_[i] == 0) {
                // Delay done → switch to Start-press phase (~60 frames)
                joinPressCountdown_[i] = 60;
            }
        } else if (joinPressCountdown_[i] > 0) {
            // Start-press phase — sustain the Start button
            vigemCtrl_.PressJoin(i);
            joinPressCountdown_[i]--;
            if (joinPressCountdown_[i] == 0) {
                vigemCtrl_.SendNeutral(i);
            }
        }
    }
}


void GoySDKModule::Initialize() {
    Console.Write("[GoySDK] Initializing...");


    // Pre-initialize ViGEm bus client (no pads connected until needed)
    if (vigemCtrl_.Initialize()) {
        Console.Write("[GoySDK] ViGEm bus client ready.");
    } else {
        Console.Write("[GoySDK] ViGEm bus not available (ViGEmBus driver not installed?). Internal input only.");
    }

    // Load default model into slot 0
    if (!LoadBotForSlot(0, 0)) {
        Console.Error("[GoySDK] Failed to load default model.");
        return;
    }

    Hook();
    Console.Notify("[GoySDK] Initialized. Press HOME to toggle bot on/off.");
}

void GoySDKModule::ToggleBot() {
    botActive_ = !botActive_;
    if (botActive_) {
        for (auto& slot : playerSlots_) {
            slot.lastAction.fill(0.f);
            slot.tickCounter = 0;
            slot.humanizer.Reset();
        }
        Console.Notify("[GoySDK] BOT ACTIVE");
    } else {
        // Clear all overrides so players regain control
        for (int i = 0; i < kMaxSlots; i++) {
            auto& slot = playerSlots_[i];
            if (inputMethod_ == InputMethod::ViGem) {
                vigemCtrl_.SendNeutral(i);
            }
            if (slot.assignedPC) {
                slot.assignedPC->bOverrideInput = 0;
                memset(&slot.assignedPC->OverrideInput, 0, sizeof(FVehicleInputs));
            }
        }
        Console.Notify("[GoySDK] BOT DISABLED");
    }
}

bool GoySDKModule::SwitchModel(int profileIdx) {
    // Backward compat: switch slot 0
    return AssignModel(0, profileIdx);
}

bool GoySDKModule::AssignModel(int slotIdx, int modelIdx) {
    if (slotIdx < 0 || slotIdx >= kMaxSlots) return false;

    auto& slot = playerSlots_[slotIdx];

    if (modelIdx == -1) {
        // Set to human control
        slot.bot.reset();
        slot.obsBuilder.reset();
        slot.modelIdx = -1;
        if (inputMethod_ == InputMethod::ViGem) {
            vigemCtrl_.SendNeutral(slotIdx);
        }
        if (slot.assignedPC) {
            slot.assignedPC->bOverrideInput = 0;
            memset(&slot.assignedPC->OverrideInput, 0, sizeof(FVehicleInputs));
        }
        Console.Notify("[GoySDK] Slot " + std::to_string(slotIdx) + ": Set to HUMAN control");
        return true;
    }

    if (modelIdx == slot.modelIdx && slot.bot) return true;  // Already loaded

    bool wasActive = botActive_;
    return LoadBotForSlot(slotIdx, modelIdx);
}

// --- Event Callbacks ---

bool GoySDKModule::IsGameEventValid() {
    if (!gameEvent_) return false;
    __try {
        return gameEvent_->IsA(AGameEvent_Soccar_TA::StaticClass());
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        gameEvent_ = nullptr;
        return false;
    }
}

void GoySDKModule::OnGameEventStart(PreEvent& event) {
    try {
        if (event.Caller() && event.Caller()->IsA(AGameEvent_Soccar_TA::StaticClass())) {
            gameEvent_ = static_cast<AGameEvent_Soccar_TA*>(event.Caller());
            Console.Write("[GoySDK] Game event captured.");
        }
    } catch (const std::exception& e) {
        Console.Error(std::string("[GoySDK] Exception in OnGameEventStart: ") + e.what());
    } catch (...) {
        Console.Error("[GoySDK] Unknown exception in OnGameEventStart");
    }
}

void GoySDKModule::OnGameEventDestroyed(PreEvent& event) {
    (void)event;
    gameEvent_ = nullptr;
    botActive_ = false;
    localPlayerCount_ = 0;

    // Neutralize ViGEm pads (keep connected for next game)
    if (inputMethod_ == InputMethod::ViGem) {
        for (int i = 0; i < kMaxSlots; i++) {
            vigemCtrl_.SendNeutral(i);
        }
    }
    joinPressCountdown_.fill(0);
    forfeitVotedThisMatch_ = false;
    skipReplayCooldown_ = 0;

    for (auto& slot : playerSlots_) {
        slot.assignedPC = nullptr;
        slot.localSnapshot = {};
        slot.lastAction.fill(0.f);
        slot.tickCounter = 0;
    }
}

// ---------------------------------------------------------------------------
//  Player Tick — Routing to per-slot inference
// ---------------------------------------------------------------------------

void GoySDKModule::SyncLocalPlayers() {
    localPlayerCount_ = 0;

    if (!gameEvent_) {
        for (auto& slot : playerSlots_) {
            slot.assignedPC = nullptr;
        }
        return;
    }

    TArray<APlayerController_TA*> localPlayers = gameEvent_->LocalPlayers;
    localPlayerCount_ = std::min(static_cast<int>(localPlayers.size()), kMaxSlots);

    for (int i = 0; i < kMaxSlots; ++i) {
        APlayerController_TA* nextPC = (i < localPlayerCount_) ? localPlayers[i] : nullptr;
        if (playerSlots_[i].assignedPC != nextPC && nextPC == nullptr) {
            playerSlots_[i].localSnapshot = {};
            playerSlots_[i].lastAction.fill(0.f);
            playerSlots_[i].tickCounter = 0;
        }
        playerSlots_[i].assignedPC = nextPC;
    }
}

void GoySDKModule::PlayerTickCalled(const PostEvent& event) {
    if (!IsGameEventValid()) return;
    if (!event.Caller() || !event.Caller()->IsA(APlayerController_TA::StaticClass())) return;

    auto* pc = static_cast<APlayerController_TA*>(event.Caller());
    if (!pc) return;

    try {
        // Read shared state once per frame (first PC to tick triggers)
        static int frameCounter = 0;
        bool isFirstSlotThisFrame = false;
        if (playerSlots_[0].assignedPC == pc || lastFrameTickCount_ == -1) {
            frameCounter++;
            if (lastFrameTickCount_ != frameCounter) {
                lastFrameTickCount_ = frameCounter;
                isFirstSlotThisFrame = true;
                SyncLocalPlayers();
                ReadGameState(pc);
                ReadBoostPads();
            }
        }

        // Auto skip replay (only from slot 0)
        if (playerSlots_[0].assignedPC == pc) {
            if (skipReplayCooldown_ > 0) skipReplayCooldown_--;

            if (autoSkipReplay_ && skipReplayCooldown_ <= 0) {
                try {
                    if (gameEvent_->IsInReplayPlayback()) {
                        pc->bOverrideInput = 1;
                        pc->OverrideInput.bJump = 1;
                        skipReplayCooldown_ = 30; // ~0.5s cooldown
                    }
                } catch (const std::exception& e) {
                    Console.Error(std::string("[GoySDK] Exception in auto-skip replay: ") + e.what());
                } catch (...) {
                    Console.Error("[GoySDK] Unknown exception in auto-skip replay");
                }
            }

            // Auto forfeit
            if (autoForfeit_ && !forfeitVotedThisMatch_ && gameEvent_->bCanVoteToForfeit) {
                try {
                    APRI_TA* localPRI = pc->PRI;
                    int timeRemaining = gameEvent_->GameStateTimeRemaining;
                    auto teams = gameEvent_->Teams;
                    if (teams.size() >= 2 && localPRI && localPRI->Team) {
                        int myTeamIdx = localPRI->Team->TeamIndex;
                        int myScore = teams[myTeamIdx]->Score;
                        int oppScore = teams[1 - myTeamIdx]->Score;
                        int diff = oppScore - myScore;
                        if (diff >= autoForfeitScoreDiff_ && timeRemaining <= autoForfeitTimeSec_) {
                            auto* myTeam = static_cast<ATeam_TA*>(localPRI->Team);
                            if (myTeam) {
                                myTeam->VoteToForfeit(localPRI);
                                forfeitVotedThisMatch_ = true;
                                Console.Notify("[GoySDK] Auto-forfeit vote cast (down " + std::to_string(diff) + ", " + std::to_string(timeRemaining) + "s left)");
                            }
                        }
                    }
                } catch (const std::exception& e) {
                    Console.Error(std::string("[GoySDK] Exception in auto-forfeit: ") + e.what());
                } catch (...) {
                    Console.Error("[GoySDK] Unknown exception in auto-forfeit");
                }
            }
        }

        int slotIdx = -1;
        for (int i = 0; i < kMaxSlots; i++) {
            if (playerSlots_[i].assignedPC == pc) {
                slotIdx = i;
                break;
            }
        }

        if (slotIdx < 0) return;
        if (!botActive_) return;
        if (!pc->Car) return;

        auto& slot = playerSlots_[slotIdx];
        if (!slot.IsBot()) return;

        RunSlotInferenceTick(slotIdx, pc);

    } catch (const std::exception& e) {
        Console.Error(std::string("[GoySDK] Exception in tick: ") + e.what());
    } catch (...) {
        Console.Error("[GoySDK] Unknown exception in tick");
    }
}

// ---------------------------------------------------------------------------
//  Game State Reading (shared, once per frame)
// ---------------------------------------------------------------------------

void GoySDKModule::ReadGameState(APlayerController_TA* anyPC) {
    (void)anyPC;
    if (!IsGameEventValid()) return;
    allPlayers_.clear();

    // Ball
    TArray<ABall_TA*> balls = gameEvent_->GameBalls;
    if (balls.size() > 0 && balls[0]) {
        ABall_TA* ball = balls[0];
        ballSnapshot_.pos    = ball->Location;
        ballSnapshot_.vel    = ball->Velocity;
        ballSnapshot_.angVel = ball->AngularVelocity;
        ballSnapshot_.rotator = ball->Rotation;
        ballSnapshot_.rotMat = LiveObsBuilder::RotatorToMatrix(ball->Rotation);
    }

    // All cars
    TArray<ACar_TA*> cars = gameEvent_->Cars;
    for (int i = 0; i < static_cast<int>(cars.size()); i++) {
        ACar_TA* car = cars[i];
        if (!car) continue;

        PlayerSnapshot snap;
        snap.phys.pos    = car->Location;
        snap.phys.vel    = car->Velocity;
        snap.phys.angVel = car->AngularVelocity;
        snap.phys.rotator = car->Rotation;
        snap.phys.rotMat = LiveObsBuilder::RotatorToMatrix(car->Rotation);
        snap.traceCarKey = reinterpret_cast<uint64_t>(car);

        // Boost
        auto* boostComp = car->BoostComponent;
        snap.boost = boostComp ? (boostComp->CurrentBoostAmount * 100.f) : 0.f;

        // Diagnostic: log raw boost value once
        if (!boostDiagDone_ && boostComp) {
            Console.Write("[GoySDK] BOOST DIAG: raw=" +
                std::to_string(boostComp->CurrentBoostAmount) +
                " stored=" + std::to_string(snap.boost));
            boostDiagDone_ = true;
        }

        // State flags
        bool rawOnGround   = car->bOnGround != 0;
        snap.hasJumped     = car->bJumped != 0;
        bool doubleJumped  = car->bDoubleJumped != 0;
        snap.isDemoed      = car->IsDemolished();
        snap.rawOnGround = rawOnGround;
        snap.rawJumped = snap.hasJumped;
        snap.rawDoubleJumped = doubleJumped;
        snap.rawIsDemoed = snap.isDemoed;
        snap.rawHasWorldContact = car->WorldContact.bHasContact != 0;
        snap.rawWorldContactNormal = car->WorldContact.Normal;

        snap.isOnGround = ComputeObservedOnGround(rawOnGround);

        snap.hasFlipOrJump = !doubleJumped;

        // Team
        snap.teamIndex = 0;
        if (car->PRI && car->PRI->Team) {
            snap.teamIndex = car->PRI->Team->TeamIndex;
        }

        snap.carId = static_cast<uint32_t>(i);

        // Match car to slot for prevAction
        for (int s = 0; s < kMaxSlots; s++) {
            if (playerSlots_[s].assignedPC && playerSlots_[s].assignedPC->Car == car) {
                snap.prevAction = playerSlots_[s].lastAction;
                playerSlots_[s].localSnapshot = snap;
                break;
            }
        }

        allPlayers_.push_back(snap);
    }
}

void GoySDKModule::ReadBoostPads() {
    auto boostPickups = Instances.GetAllInstancesOf<AVehiclePickup_Boost_TA>();
    auto now = std::chrono::steady_clock::now();

    for (int i = 0; i < 34; i++) padStates_[i].available = true;

    for (auto* pickup : boostPickups) {
        if (!pickup) continue;

        FVector loc = pickup->Location;

        int bestIdx = -1;
        float bestDist = 500.f;
        for (int i = 0; i < 34; i++) {
            float dx = loc.X - BOOST_LOCATIONS[i].X;
            float dy = loc.Y - BOOST_LOCATIONS[i].Y;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
            }
        }

        if (bestIdx < 0) continue;

        bool available = true;
        uintptr_t pickupAddr = reinterpret_cast<uintptr_t>(pickup);
        uint32_t pickupFlags = SafeRead<uint32_t>(pickupAddr + 0x02B8);
        available = !(pickupFlags & 0x00000002);

        padStates_[bestIdx].available = available;

        if (!available && padWasAvailable_[bestIdx]) {
            padPickupTimes_[bestIdx] = now;
        }

        if (!available) {
            float respawnTime = IsBigPad(bestIdx) ? 10.f : 4.f;
            float elapsed = std::chrono::duration<float>(now - padPickupTimes_[bestIdx]).count();
            padStates_[bestIdx].timer = std::max(0.f, respawnTime - elapsed);
        }

        padWasAvailable_[bestIdx] = available;
    }
}

// ---------------------------------------------------------------------------
//  Per-Slot Inference Tick
// ---------------------------------------------------------------------------

void GoySDKModule::RunSlotInferenceTick(int slotIdx, APlayerController_TA* pc) {
    auto& slot = playerSlots_[slotIdx];
    if (!slot.bot || !slot.bot->is_initialized()) return;

    slot.tickCounter++;

    // --- Kickoff detection (using cached ball) ---
    const float ballXY = sqrtf(ballSnapshot_.pos.X * ballSnapshot_.pos.X +
                                ballSnapshot_.pos.Y * ballSnapshot_.pos.Y);
    const float ballSpeed = sqrtf(ballSnapshot_.vel.X * ballSnapshot_.vel.X +
                                   ballSnapshot_.vel.Y * ballSnapshot_.vel.Y +
                                   ballSnapshot_.vel.Z * ballSnapshot_.vel.Z);

    bool wasKickoff = isKickoff_;
    isKickoff_ = (ballXY < 100.0f) && (ballSpeed < 50.0f);

    if (isKickoff_ && !wasKickoff) {
        kickoffTimer_ = 0.0f;
    }
    if (isKickoff_) {
        kickoffTimer_ += 1.0f / 120.0f;
    }

    int effectiveTickSkip = (isKickoff_ && kickoffTimer_ < 2.5f)
                            ? slot.config.kickoffTickSkip
                            : slot.config.tickSkip;

    bool shouldInfer = (slot.tickCounter % effectiveTickSkip == 0);

    if (!shouldInfer) {
        // Re-apply last action on skipped ticks
        ApplySlotInput(slotIdx, pc,
            slot.lastAction[0], slot.lastAction[1], slot.lastAction[2],
            slot.lastAction[3], slot.lastAction[4],
            slot.lastAction[5] > 0.5f, slot.lastAction[6] > 0.5f, slot.lastAction[7] > 0.5f);
        return;
    }

    // --- Inference tick ---
    bool diag = (slot.tickCounter <= 24);

    if (diag) {
        Console.Write("[GoySDK] S" + std::to_string(slotIdx) +
            " tick=" + std::to_string(slot.tickCounter) +
            " players=" + std::to_string(allPlayers_.size()) +
            " pos=(" + std::to_string((int)slot.localSnapshot.phys.pos.X) + "," +
            std::to_string((int)slot.localSnapshot.phys.pos.Y) + ")");
    }

    // Build observation vector for this slot's perspective
    std::vector<float> obs = slot.obsBuilder->BuildObs(
        slot.localSnapshot, ballSnapshot_, allPlayers_, padStates_);

    if (diag) Console.Write("[GoySDK] S" + std::to_string(slotIdx) +
                            " obs=" + std::to_string(obs.size()) +
                            " expected=" + std::to_string(slot.config.GetExpectedObsCount()));

    // Validate obs size
    if ((int)obs.size() != slot.config.GetExpectedObsCount()) {
        if (diag) Console.Error("[GoySDK] S" + std::to_string(slotIdx) +
                                " OBS MISMATCH: " + std::to_string(obs.size()) +
                                " vs " + std::to_string(slot.config.GetExpectedObsCount()));
        return;
    }

    // Clear obs buffer and push
    slot.bot->obs().clear();
    for (float val : obs) {
        slot.bot->push_obs(val);
    }

    // Forward pass
    if (!slot.bot->forward()) {
        if (diag) Console.Write("[GoySDK] S" + std::to_string(slotIdx) + " forward() false");
        return;
    }

    RLInference::ActionOutput action = slot.bot->get_last_output();
    const RLInference::ActionOutput policyAction = action;
    const RLInference::InferenceDebugInfo policyDebug = slot.bot->get_last_debug();
    if (policyDebug.available) {
        const int maskedActionIndex = SelectMaskedDiscreteActionIndex(policyDebug.logits, slot.localSnapshot);
        if (maskedActionIndex >= 0 && maskedActionIndex != policyDebug.action_index) {
            action = ToActionOutput(maskedActionIndex);
        }
    }

    // Safety filters — prevent impossible actions

    // Don't boost with 0 boost
    if (slot.localSnapshot.boost <= 0.01f) {
        action.boost = false;
    }

    // Don't jump/flip when no flip available and already in air
    if (!slot.localSnapshot.hasFlipOrJump && !slot.localSnapshot.isOnGround) {
        action.jump = false;
    }

    // Store for prevAction (after filters so prevAction reflects actual output)
    slot.lastAction = {
        action.throttle, action.steer, action.pitch, action.yaw, action.roll,
        action.jump ? 1.f : 0.f, action.boost ? 1.f : 0.f, action.handbrake ? 1.f : 0.f
    };

    // Apply inputs (Internal SDK override or ViGEm virtual controller)
    float throttle = action.throttle;
    float steer    = action.steer;
    float pitch    = action.pitch;
    float yaw      = action.yaw;
    float roll     = action.roll;

    if (slot.config.humanize) {
        slot.humanizer.ProcessAnalog(throttle, steer, pitch, yaw, roll);
    }

    ApplySlotInput(slotIdx, pc, throttle, steer, pitch, yaw, roll,
                   action.jump, action.boost, action.handbrake);
}

}  // namespace GoySDK

GoySDK::GoySDKModule GoySDKMod;
