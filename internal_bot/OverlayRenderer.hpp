#pragma once
#include "Modules/Module.hpp"
#include "Components/Includes.hpp"
#include <vector>
#include <mutex>

struct CarBoostData {
    FVector screenPosition;
    float boostAmount;
    bool isLocalCar;
    bool isEnemy;
};

class OverlayRenderer : public Module
{
public:
    OverlayRenderer();
    ~OverlayRenderer() override;

    void OnCreate();
    void OnDestroy();
    void OnRender();

    static void Hook();

    static void OnGameEventStart(PreEvent& event);
    static void OnGameEventDestroyed(PreEvent& event);
    static void PlayerTickCalled(const PostEvent& event);

    static void Initialize();

    static bool IsInGame;
    static AGameEvent_Soccar_TA* CurrentGameEvent;


    static bool showMyBoost;
    static bool showEnemyBoost;
    static bool drawBallCenter;
    static bool drawHitbox;
    static bool drawBallPrediction;
    static bool drawBoostTimers;

    static std::mutex dataMutex;

    static std::vector<CarBoostData> carBoostData;
    static std::vector<FVector> ballScreenPositions;
    static APRI_TA* localPlayerPRI;
};

extern class OverlayRenderer OverlayMod;
