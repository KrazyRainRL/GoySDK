#include "OverlayRenderer.hpp"
#include "Offsets.hpp"
#include "Modules/Mods/Drawing.hpp"
#include "ImGui/imgui.h"
#include <algorithm>
#include <cmath>
#ifndef IM_PI
#define IM_PI 3.14159265358979323846f
#endif

bool OverlayRenderer::IsInGame = false;
AGameEvent_Soccar_TA* OverlayRenderer::CurrentGameEvent = nullptr;
std::vector<CarBoostData> OverlayRenderer::carBoostData;
std::vector<FVector> OverlayRenderer::ballScreenPositions;
APRI_TA* OverlayRenderer::localPlayerPRI = nullptr;

bool OverlayRenderer::showMyBoost = true;
bool OverlayRenderer::showEnemyBoost = true;
bool OverlayRenderer::drawBallCenter = true;
bool OverlayRenderer::drawHitbox = false;
bool OverlayRenderer::drawBallPrediction = false;
bool OverlayRenderer::drawBoostTimers = false;
std::mutex OverlayRenderer::dataMutex;

void OverlayRenderer::Hook() {
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.PostBeginPlay", OnGameEventStart);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Destroyed", OnGameEventDestroyed);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Active.BeginState", OnGameEventStart);
    Events.HookEventPre("Function TAGame.GameEvent_Soccar_TA.Countdown.BeginState", OnGameEventStart);
    Events.HookEventPost("Function TAGame.PlayerController_TA.PlayerTick", PlayerTickCalled);
}

void OverlayRenderer::OnGameEventDestroyed(PreEvent& event)
{
    try
    {
        std::lock_guard<std::mutex> lock(dataMutex);
        CurrentGameEvent = nullptr;
        IsInGame = false;
        carBoostData.clear();
        ballScreenPositions.clear();
    }
    catch (...) { Console.Error("GameEventHook: Exception in OnGameEventDestroyed"); }
}

void OverlayRenderer::OnGameEventStart(PreEvent& event)
{
    try
    {
        Console.Write("GameEventHook: Game event started: " + std::string(event.Function()->GetName()));
        if (event.Caller() && event.Caller()->IsA(AGameEvent_Soccar_TA::StaticClass()))
        {
            CurrentGameEvent = static_cast<AGameEvent_Soccar_TA*>(event.Caller());
            Console.Write("GameEventHook: Stored GameEvent instance");
        }
        IsInGame = true;
    }
    catch (...) { Console.Error("GameEventHook: Exception in OnGameEventStart"); }
}

void OverlayRenderer::PlayerTickCalled(const PostEvent& event) {
    if (!IsInGame || !CurrentGameEvent || !event.Caller() || !event.Caller()->IsA(APlayerController_TA::StaticClass())) {
        return;
    }

    std::lock_guard<std::mutex> lock(dataMutex);
    carBoostData.clear();
    ballScreenPositions.clear();

    TArray<APlayerController_TA*> localPlayers = CurrentGameEvent->LocalPlayers;
    if (localPlayers.size() == 0 || !localPlayers[0]) {
        return;
    }
    APlayerController_TA* localPlayerController = localPlayers[0];
    localPlayerPRI = localPlayerController->PRI;

    TArray<ACar_TA*> cars = CurrentGameEvent->Cars;
    TArray<ABall_TA*> balls = CurrentGameEvent->GameBalls;

    for (APlayerController_TA* localPlayer : localPlayers) {
       
        ACar_TA* car = localPlayer->Car;
        APRI_TA* PRI = localPlayer->PRI;

       
    }

   
    int localTeamIdx = -1;
    if (localPlayerPRI && localPlayerPRI->Team) {
        localTeamIdx = localPlayerPRI->Team->TeamIndex;
    }

   
    for (ACar_TA* car : cars) {
        if (!car) continue;

        FVector carLocation = car->Location;

        FVector boostCircleLocation = carLocation;
        boostCircleLocation.Z += 100.0f; 

        FVector screenPos = Drawing::CalculateScreenCoordinate(boostCircleLocation, localPlayerController);


        ACarComponent_Boost_TA* boostComponent = car->BoostComponent;
        float boostAmount = 0.0f;
        try {
            if (boostComponent) {
                boostAmount = boostComponent->CurrentBoostAmount * 100;
            }
            else {
                boostAmount = 0.0f;
            }
        }
        catch (...) {
            boostAmount = 0.0f;
        }

       
        bool isLocal = false;
        bool isEnemy = false;
        for (APlayerController_TA* lp : localPlayers) {
            if (lp && lp->Car == car) { isLocal = true; break; }
        }
        if (!isLocal && localTeamIdx >= 0) {
            APRI_TA* carPRI = car->PRI;
            if (carPRI && carPRI->Team) {
                isEnemy = (carPRI->Team->TeamIndex != localTeamIdx);
            }
        }

        CarBoostData data;
        data.screenPosition = screenPos;
        data.boostAmount = boostAmount;
        data.isLocalCar = isLocal;
        data.isEnemy = isEnemy;
        carBoostData.push_back(data);
    }

   
    for (ABall_TA* ball : balls) {
        if (!ball) continue;
        FVector ballLocation = ball->Location;
        FVector screenPos = Drawing::CalculateScreenCoordinate(ballLocation, localPlayerController);
        ballScreenPositions.push_back(screenPos);
    }

}

void OverlayRenderer::OnRender() {
    if (!IsInGame) {
        return;
    }

    std::lock_guard<std::mutex> lock(dataMutex);

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();

   
    for (const CarBoostData& data : carBoostData) {
       
        if (data.isLocalCar && !showMyBoost) continue;
        if (data.isEnemy && !showEnemyBoost) continue;
       
        if (!data.isLocalCar && !data.isEnemy) continue;

        if (data.screenPosition.Z == 0) {
            float boostPercentage = data.boostAmount / 100.0f;
            if (boostPercentage < 0.0f) boostPercentage = 0.0f;
            if (boostPercentage > 1.0f) boostPercentage = 1.0f;

            ImVec2 center(data.screenPosition.X, data.screenPosition.Y);
            float radius = 25.0f; 

            drawList->AddCircleFilled(center, radius, IM_COL32(50, 50, 50, 180));

            if (boostPercentage > 0.0f) {
                float startAngle = -IM_PI * 0.5f;
                float endAngle = startAngle + (2.0f * IM_PI * boostPercentage);

                ImU32 boostColor;
                if (boostPercentage < 0.33f) {
                    boostColor = IM_COL32(255, 80, 80, 220);
                }
                else if (boostPercentage < 0.66f) {
                    boostColor = IM_COL32(255, 200, 0, 220);
                }
                else {
                    boostColor = IM_COL32(80, 255, 80, 220);
                }

                drawList->PathClear();
                drawList->PathLineTo(center);

                const int numSegments = 32;
                for (int i = 0; i <= numSegments; i++) {
                    float angle = startAngle + (endAngle - startAngle) * ((float)i / numSegments);
                    float x = center.x + cosf(angle) * radius;
                    float y = center.y + sinf(angle) * radius;
                    drawList->PathLineTo(ImVec2(x, y));
                }

                drawList->PathLineTo(center);
                drawList->PathFillConvex(boostColor);
            }

            drawList->AddCircle(center, radius, IM_COL32(255, 255, 255, 150), 32, 2.0f);

            std::string boostText = std::to_string((int)data.boostAmount);
            ImVec2 textSize = ImGui::CalcTextSize(boostText.c_str());
            ImVec2 textPos(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f);
            drawList->AddText(textPos, IM_COL32(255, 255, 255, 255), boostText.c_str());
        }
    }

   
    if (drawBallCenter) {
        for (const FVector& screenPos : ballScreenPositions) {
            if (screenPos.Z == 0) {
                drawList->AddCircleFilled(ImVec2(screenPos.X, screenPos.Y), 8.f, IM_COL32(0, 255, 0, 255));
            }
        }
    }

}

OverlayRenderer::OverlayRenderer() : Module("GameEventHook", "Hooks into game events", States::STATES_All) {
    OnCreate();
}
OverlayRenderer::~OverlayRenderer() { OnDestroy(); }

void OverlayRenderer::OnCreate() {
   
}

void OverlayRenderer::OnDestroy() {
   
}

void OverlayRenderer::Initialize() {
    Hook();
    Console.Write("OverlayRenderer Initalized.");
}


OverlayRenderer OverlayMod;
