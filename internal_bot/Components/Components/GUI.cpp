#include "GUI.hpp"
#include "../Includes.hpp"

#include <d3d11.h>
#include <dxgi.h>
#include <deque>
#include <cmath>
#include <mutex>
#include <shlobj.h>

#include "../ImGui/Kiero/kiero.h"
#include "../ImGui/imgui.h"
#include "../ImGui/imgui_impl_win32.h"
#include "../ImGui/imgui_impl_dx11.h"
#include "../ImGui/imgui_stdlib.h"
#include "Main.hpp"
#include "../../Example.hpp"
#include "../../GoySDK/GoySDKModule.hpp"
#include "../../GoySDK/DiscreteActionMask.hpp"

// ============================================================================
//  Console Buffer
// ============================================================================

struct ConsoleBuffer {
    struct LogEntry {
        std::string text;
        ImVec4 color;
    };
    std::deque<LogEntry> entries;
    std::mutex mtx;
    size_t maxEntries = 1000;
    bool autoScroll = true;

    void Add(const std::string& text, ImVec4 color = ImVec4(1,1,1,1)) {
        std::lock_guard<std::mutex> lock(mtx);
        entries.push_back({text, color});
        if (entries.size() > maxEntries) entries.pop_front();
    }
    void Clear() {
        std::lock_guard<std::mutex> lock(mtx);
        entries.clear();
    }
};
static ConsoleBuffer g_ConsoleBuffer;

static ImVec4 TextColorToImVec4(TextColors c) {
    switch (c) {
        case TextColors::Red:         return ImVec4(1.00f, 0.30f, 0.30f, 1.0f);
        case TextColors::LightRed:    return ImVec4(1.00f, 0.50f, 0.50f, 1.0f);
        case TextColors::Yellow:      return ImVec4(1.00f, 0.85f, 0.30f, 1.0f);
        case TextColors::LightYellow: return ImVec4(1.00f, 0.95f, 0.55f, 1.0f);
        case TextColors::Green:       return ImVec4(0.30f, 0.85f, 0.30f, 1.0f);
        case TextColors::LightGreen:  return ImVec4(0.45f, 1.00f, 0.45f, 1.0f);
        case TextColors::Blue:        return ImVec4(0.30f, 0.50f, 1.00f, 1.0f);
        case TextColors::LightBlue:   return ImVec4(0.45f, 0.70f, 1.00f, 1.0f);
        case TextColors::Aqua:        return ImVec4(0.30f, 0.85f, 0.85f, 1.0f);
        case TextColors::LightAqua:   return ImVec4(0.55f, 1.00f, 1.00f, 1.0f);
        case TextColors::Purple:      return ImVec4(0.70f, 0.40f, 1.00f, 1.0f);
        case TextColors::LightPurple: return ImVec4(0.85f, 0.60f, 1.00f, 1.0f);
        case TextColors::Grey:        return ImVec4(0.55f, 0.55f, 0.60f, 1.0f);
        case TextColors::Black:       return ImVec4(0.20f, 0.20f, 0.20f, 1.0f);
        default:                      return ImVec4(0.85f, 0.87f, 0.92f, 1.0f);
    }
}

// ============================================================================
//  D3D11 Hook
// ============================================================================

typedef HRESULT(__stdcall* Present)(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
typedef LRESULT(CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef uintptr_t PTR;

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
Present oPresent;
HWND window = NULL;
WNDPROC oWndProc;
ID3D11Device* pDevice = NULL;
ID3D11DeviceContext* pContext = NULL;
ID3D11RenderTargetView* mainRenderTargetView;

static int g_SelectedTab = 0;
static ImFont* g_FontMain = nullptr;
static ImFont* g_FontBold = nullptr;
static ImFont* g_FontMono = nullptr;
static bool g_FontsLoaded = false;

GUIComponent::GUIComponent() : Component("UserInterface", "Displays an interface") { OnCreate(); }
GUIComponent::~GUIComponent() { OnDestroy(); }

bool init = false;

HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
    if (!init)
    {
        if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&pDevice)))
        {
            pDevice->GetImmediateContext(&pContext);
            DXGI_SWAP_CHAIN_DESC sd;
            pSwapChain->GetDesc(&sd);
            window = sd.OutputWindow;
            ID3D11Texture2D* pBackBuffer;
            pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer);
            pDevice->CreateRenderTargetView(pBackBuffer, NULL, &mainRenderTargetView);
            pBackBuffer->Release();
            oWndProc = (WNDPROC)SetWindowLongPtr(window, GWLP_WNDPROC, (LONG_PTR)GUIComponent::WndProc);
            GUIComponent::InitImGui();
            init = true;
        }
        else
            return oPresent(pSwapChain, SyncInterval, Flags);
    }
    GUIComponent::Render();
    pContext->OMSetRenderTargets(1, &mainRenderTargetView, NULL);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    return oPresent(pSwapChain, SyncInterval, Flags);
}

DWORD WINAPI MainThread()
{
    bool init_hook = false;
    do
    {
        if (kiero::init(kiero::RenderType::D3D11) == kiero::Status::Success)
        {
            kiero::bind(8, (void**)&oPresent, hkPresent);
            init_hook = true;
        }
    } while (!init_hook);
    return TRUE;
}

void GUIComponent::OnCreate() {}
void GUIComponent::OnDestroy() {}

void GUIComponent::Unload()
{
    if (init)
    {
        kiero::shutdown();
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)oWndProc);
    }
    CloseHandle(InterfaceThread);
}

HANDLE GUIComponent::InterfaceThread = NULL;
bool GUIComponent::IsOpen = true;

void GUIComponent::Initialize() {
    Console.SetGuiCallback([](const std::string& text, TextColors color) {
        g_ConsoleBuffer.Add(text, TextColorToImVec4(color));
    });
    InterfaceThread = CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(MainThread), nullptr, 0, nullptr);
}

void GUIComponent::InitImGui()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(pDevice, pContext);

    if (!g_FontsLoaded) {
        char fontsDir[MAX_PATH] = "C:\\Windows\\Fonts";
        SHGetFolderPathA(NULL, CSIDL_FONTS, NULL, 0, fontsDir);
        std::string fontsDirStr(fontsDir);

        g_FontMain = io.Fonts->AddFontFromFileTTF((fontsDirStr + "\\segoeui.ttf").c_str(), 15.0f);
        if (!g_FontMain) g_FontMain = io.Fonts->AddFontDefault();

        g_FontBold = io.Fonts->AddFontFromFileTTF((fontsDirStr + "\\segoeuib.ttf").c_str(), 15.0f);
        if (!g_FontBold) g_FontBold = g_FontMain;

        g_FontMono = io.Fonts->AddFontFromFileTTF((fontsDirStr + "\\consola.ttf").c_str(), 13.0f);
        if (!g_FontMono) g_FontMono = io.Fonts->AddFontDefault();

        g_FontsLoaded = true;
    }
}

LRESULT __stdcall GUIComponent::WndProc(const HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);
    if (io.WantCaptureMouse && (uMsg == WM_LBUTTONDOWN || uMsg == WM_LBUTTONUP || uMsg == WM_RBUTTONDOWN || uMsg == WM_RBUTTONUP || uMsg == WM_MBUTTONDOWN || uMsg == WM_MBUTTONUP || uMsg == WM_MOUSEWHEEL || uMsg == WM_MOUSEMOVE))
        return TRUE;
    return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
}

// ============================================================================
//  Theme — Even SDK-inspired clean dark
// ============================================================================

namespace Theme {
    static const ImVec4 Bg         = ImVec4(0.06f, 0.06f, 0.08f, 0.97f);
    static const ImVec4 BgChild    = ImVec4(0.08f, 0.08f, 0.10f, 1.00f);
    static const ImVec4 BgFrame    = ImVec4(0.11f, 0.11f, 0.14f, 1.00f);
    static const ImVec4 BgHover    = ImVec4(0.15f, 0.15f, 0.19f, 1.00f);
    static const ImVec4 Border     = ImVec4(0.18f, 0.18f, 0.22f, 0.50f);

    static const ImVec4 Accent     = ImVec4(0.85f, 0.22f, 0.25f, 1.00f);
    static const ImVec4 AccentDim  = ImVec4(0.60f, 0.15f, 0.18f, 1.00f);
    static const ImVec4 AccentBg   = ImVec4(0.50f, 0.12f, 0.15f, 0.30f);

    static const ImVec4 Text       = ImVec4(0.88f, 0.88f, 0.92f, 1.00f);
    static const ImVec4 TextDim    = ImVec4(0.45f, 0.45f, 0.52f, 1.00f);
    static const ImVec4 TextMuted  = ImVec4(0.28f, 0.28f, 0.34f, 1.00f);

    static const ImVec4 Green      = ImVec4(0.30f, 0.85f, 0.50f, 1.00f);
}

static void ApplyTheme()
{
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding     = ImVec2(16, 12);
    s.WindowRounding    = 8.0f;
    s.WindowBorderSize  = 1.0f;
    s.ChildRounding     = 6.0f;
    s.ChildBorderSize   = 0.0f;
    s.FramePadding      = ImVec2(8, 5);
    s.FrameRounding     = 4.0f;
    s.FrameBorderSize   = 0.0f;
    s.ItemSpacing       = ImVec2(10, 8);
    s.ItemInnerSpacing  = ImVec2(6, 4);
    s.GrabMinSize       = 12.0f;
    s.GrabRounding      = 3.0f;
    s.ScrollbarRounding = 4.0f;
    s.ScrollbarSize     = 8.0f;
    s.PopupRounding     = 6.0f;
    s.PopupBorderSize   = 1.0f;
    s.Alpha             = 1.0f;

    auto& c = s.Colors;
    c[ImGuiCol_Text]                 = Theme::Text;
    c[ImGuiCol_TextDisabled]         = Theme::TextDim;
    c[ImGuiCol_WindowBg]             = Theme::Bg;
    c[ImGuiCol_ChildBg]              = ImVec4(0,0,0,0);
    c[ImGuiCol_PopupBg]              = Theme::BgChild;
    c[ImGuiCol_Border]               = Theme::Border;
    c[ImGuiCol_BorderShadow]         = ImVec4(0,0,0,0);
    c[ImGuiCol_FrameBg]              = Theme::BgFrame;
    c[ImGuiCol_FrameBgHovered]       = Theme::BgHover;
    c[ImGuiCol_FrameBgActive]        = Theme::AccentDim;
    c[ImGuiCol_TitleBg]              = Theme::Bg;
    c[ImGuiCol_TitleBgActive]        = Theme::Bg;
    c[ImGuiCol_TitleBgCollapsed]     = Theme::Bg;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0,0,0,0);
    c[ImGuiCol_ScrollbarGrab]        = Theme::BgHover;
    c[ImGuiCol_ScrollbarGrabHovered] = Theme::TextMuted;
    c[ImGuiCol_ScrollbarGrabActive]  = Theme::TextDim;
    c[ImGuiCol_CheckMark]            = Theme::Accent;
    c[ImGuiCol_SliderGrab]           = Theme::AccentDim;
    c[ImGuiCol_SliderGrabActive]     = Theme::Accent;
    c[ImGuiCol_Button]               = Theme::BgFrame;
    c[ImGuiCol_ButtonHovered]        = Theme::BgHover;
    c[ImGuiCol_ButtonActive]         = Theme::AccentDim;
    c[ImGuiCol_Header]               = Theme::BgFrame;
    c[ImGuiCol_HeaderHovered]        = Theme::BgHover;
    c[ImGuiCol_HeaderActive]         = Theme::AccentDim;
    c[ImGuiCol_Separator]            = Theme::Border;
    c[ImGuiCol_ResizeGrip]           = ImVec4(0,0,0,0);
    c[ImGuiCol_Tab]                  = Theme::BgChild;
    c[ImGuiCol_TabHovered]           = Theme::BgHover;
    c[ImGuiCol_TabActive]            = Theme::AccentDim;
}

// ============================================================================
//  Custom Widgets
// ============================================================================

// iOS-style toggle switch
static bool ToggleSwitch(const char* str_id, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    float height = 18.0f;
    float width = 34.0f;
    float radius = height * 0.5f;

    ImGui::InvisibleButton(str_id, ImVec2(width, height));
    bool changed = false;
    if (ImGui::IsItemClicked()) {
        *v = !*v;
        changed = true;
    }

    // Track
    ImU32 trackCol;
    if (*v) {
        trackCol = ImGui::ColorConvertFloat4ToU32(Theme::Accent);
    } else {
        trackCol = ImGui::ColorConvertFloat4ToU32(Theme::BgHover);
    }
    draw->AddRectFilled(p, ImVec2(p.x + width, p.y + height), trackCol, radius);

    // Knob
    float knobX = *v ? (p.x + width - radius) : (p.x + radius);
    draw->AddCircleFilled(ImVec2(knobX, p.y + radius), radius - 2.0f,
                          ImGui::ColorConvertFloat4ToU32(ImVec4(1,1,1,1)));

    return changed;
}

// Section header with dot indicator (● Section Name)
static void SectionHeader(const char* label) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float dotR = 3.5f;
    draw->AddCircleFilled(ImVec2(pos.x + dotR, pos.y + ImGui::GetTextLineHeight() * 0.5f),
                          dotR, ImGui::ColorConvertFloat4ToU32(Theme::Accent));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + dotR * 2 + 8);
    if (g_FontBold) ImGui::PushFont(g_FontBold);
    ImGui::TextColored(Theme::Text, "%s", label);
    if (g_FontBold) ImGui::PopFont();
}

// Label + value on opposite sides
static void LabelValue(const char* label, const char* value) {
    ImGui::TextColored(Theme::TextDim, "%s", label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(value).x);
    ImGui::TextColored(Theme::Text, "%s", value);
}

// Slider with label and value preview
static bool LabelSliderFloat(const char* label, const char* id, float* v, float mn, float mx, const char* fmt) {
    char valBuf[32];
    snprintf(valBuf, sizeof(valBuf), fmt, *v);
    ImGui::TextColored(Theme::TextDim, "%s", label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(valBuf).x + ImGui::GetCursorPosX());
    ImGui::TextColored(Theme::Text, "%s", valBuf);
    return ImGui::SliderFloat(id, v, mn, mx, "");
}

static bool LabelSliderInt(const char* label, const char* id, int* v, int mn, int mx) {
    char valBuf[16];
    snprintf(valBuf, sizeof(valBuf), "%d", *v);
    ImGui::TextColored(Theme::TextDim, "%s", label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(valBuf).x + ImGui::GetCursorPosX());
    ImGui::TextColored(Theme::Text, "%s", valBuf);
    return ImGui::SliderInt(id, v, mn, mx, "");
}

static const char* GetModelNameForIndex(int modelIdx) {
    if (modelIdx < 0 || modelIdx >= static_cast<int>(GoySDK::kModelProfiles.size())) {
        return "Unknown";
    }
    return GoySDK::kModelProfiles[modelIdx].name;
}

// ============================================================================
//  Tab Content
// ============================================================================

static void DrawMainTab() {
    auto& cfg = GoySDKMod.GetConfig();
    int currentModel = GoySDKMod.GetCurrentModelIdx();
    bool active = GoySDKMod.IsActive();
    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW - 20) * 0.5f;

    // ---- Left Column: Bot Controls ----
    ImGui::BeginChild("LeftCol", ImVec2(colW, -1), false);
    {
        SectionHeader("Bot Controls");
        ImGui::Spacing();

        int numSlots = GoySDKMod.GetLocalPlayerCount();
        if (numSlots < 1) numSlots = 1;
        const int profileCount = static_cast<int>(GoySDK::kModelProfiles.size());

        // Model dropdown — only shown when 1 player (no splitscreen)
        if (numSlots <= 1) {
            ImGui::TextColored(Theme::TextDim, "Model (Slot 0)");
            if (currentModel < 0 || currentModel >= profileCount) currentModel = 0;

            bool loading = GoySDKMod.IsModelLoading();
            if (loading) ImGui::BeginDisabled();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##Model", loading ? "Loading..." : GetModelNameForIndex(currentModel))) {
                for (int i = 0; i < profileCount; ++i) {
                    const bool selected = (currentModel == i);
                    if (ImGui::Selectable(GoySDK::kModelProfiles[i].name, selected)) {
                        currentModel = i;
                        if (currentModel != GoySDKMod.GetCurrentModelIdx()) {
                            Main.Execute([currentModel]() {
                                GoySDKMod.SwitchModel(currentModel);
                            });
                        }
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (loading) {
                ImGui::EndDisabled();
                ImGui::TextColored(Theme::Accent, "Loading model...");
            }
            ImGui::Spacing();
        }

        // Enable bot toggle
        ImGui::TextColored(Theme::TextDim, "Enable Bot");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        bool botState = active;
        if (ToggleSwitch("##BotToggle", &botState)) {
            Main.Execute([]() {
                GoySDKMod.ToggleBot();
            });
        }

        ImGui::Spacing();

        // Status
        ImGui::TextColored(Theme::TextDim, "Status");
        ImGui::SameLine();
        if (active) {
            ImGui::TextColored(Theme::Green, "ACTIVE");
        } else {
            ImGui::TextColored(Theme::TextMuted, "INACTIVE");
        }

        ImGui::Spacing();

        // Model info — pulled from profiles
        if (currentModel >= 0 && currentModel < (int)GoySDK::kModelProfiles.size()) {
            const auto& prof = GoySDK::kModelProfiles[currentModel];
            ImGui::TextColored(Theme::TextDim, "%s", prof.description);

            // Mode tag
            ImGui::SameLine();
            ImGui::TextColored(Theme::Accent, "[%s]", prof.supportedModes);

            // Obs count
            char obsBuf[32];
            snprintf(obsBuf, sizeof(obsBuf), "%d obs", cfg.GetExpectedObsCount());
            ImGui::TextColored(Theme::TextMuted, "%s", obsBuf);
        }

        ImGui::Spacing();
        ImGui::Spacing();

        // ---- Splitscreen Section ----
        SectionHeader("Splitscreen");
        ImGui::Spacing();

        // Per-player model dropdowns — only shown when 2+ players
        if (numSlots >= 2) {
            for (int s = 0; s < numSlots; s++) {
                ImGui::PushID(s);
                auto& slot = GoySDKMod.GetSlot(s);
                int comboIdx = slot.modelIdx + 1;

                char slotLabel[32];
                snprintf(slotLabel, sizeof(slotLabel), "Player %d", s + 1);
                ImGui::TextColored(Theme::TextDim, "%s", slotLabel);
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 110 + ImGui::GetCursorPosX());
                ImGui::SetNextItemWidth(110);

                const char* preview = "Human";
                if (slot.modelIdx >= 0) {
                    preview = GetModelNameForIndex(slot.modelIdx);
                }

                if (ImGui::BeginCombo("##SlotModel", preview)) {
                    const bool humanSelected = (comboIdx == 0);
                    if (ImGui::Selectable("Human", humanSelected)) {
                        const int slotIndex = s;
                        Main.Execute([slotIndex]() {
                            GoySDKMod.AssignModel(slotIndex, -1);
                        });
                        comboIdx = 0;
                    }
                    if (humanSelected) ImGui::SetItemDefaultFocus();

                    for (int modelIdx = 0; modelIdx < profileCount; ++modelIdx) {
                        const auto& profile = GoySDK::kModelProfiles[modelIdx];
                        const bool selected = (slot.modelIdx == modelIdx);
                        std::string label = std::string(profile.name) + " [" + profile.supportedModes + "]";
                        if (ImGui::Selectable(label.c_str(), selected)) {
                            const int slotIndex = s;
                            const int selectedModel = modelIdx;
                            Main.Execute([slotIndex, selectedModel]() {
                                GoySDKMod.AssignModel(slotIndex, selectedModel);
                            });
                            comboIdx = modelIdx + 1;
                        }
                        if (selected) ImGui::SetItemDefaultFocus();
                    }

                    ImGui::EndCombo();
                }
                ImGui::PopID();
            }
            ImGui::Spacing();
        }

        // Add/Remove Splitscreen buttons
        bool inGame = GoySDKMod.IsInGame();
        bool canAdd = (numSlots < GoySDKMod.kMaxSlots) && !inGame;
        if (!canAdd) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentDim);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 0.30f, 0.33f, 1.0f));
        if (ImGui::Button("Add Splitscreen", ImVec2(-1, 0))) {
            Main.Execute([]() {
                GoySDKMod.AddSplitscreen();
            });
        }
        ImGui::PopStyleColor(3);
        if (!canAdd) ImGui::EndDisabled();

        bool canRemove = (numSlots > 1) && !inGame;
        if (canRemove) {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::BgFrame);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::BgHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentDim);
            if (ImGui::Button("Remove Splitscreen", ImVec2(-1, 0))) {
                Main.Execute([]() {
                    GoySDKMod.RemoveSplitscreen();
                });
            }
            ImGui::PopStyleColor(3);
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 20);

    // ---- Right Column: Humanizer ----
    ImGui::BeginChild("RightCol", ImVec2(0, -1), false);
    {
        SectionHeader("Humanizer");
        ImGui::Spacing();

        // Enable toggle
        ImGui::TextColored(Theme::TextDim, "Enable Humanizer");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ToggleSwitch("##HumToggle", &cfg.humanize);

        if (cfg.humanize) {
            ImGui::Spacing();
            LabelSliderFloat("Noise Amount", "##Noise", &cfg.jitterAmount, 0.0f, 0.02f, "%.3f");

            ImGui::Spacing();
            LabelSliderFloat("Smoothing Factor", "##Smooth", &cfg.smoothFactor, 0.0f, 0.95f, "%.2f");

            ImGui::Spacing();
            LabelSliderFloat("Deadzone", "##Dead", &cfg.deadzone, 0.0f, 0.1f, "%.3f");
        }

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Input Method");
        ImGui::Spacing();

        bool useViGem = (GoySDKMod.GetInputMethod() == GoySDK::InputMethod::ViGem);
        ImGui::TextColored(Theme::TextDim, "ViGEm Controller");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        if (ToggleSwitch("##InputToggle", &useViGem)) {
            const auto method = useViGem ? GoySDK::InputMethod::ViGem : GoySDK::InputMethod::Internal;
            Main.Execute([method]() {
                GoySDKMod.SetInputMethod(method);
            });
        }
        ImGui::TextColored(Theme::TextMuted, useViGem
            ? "Virtual Xbox 360 controller (ViGEmBus)"
            : "SDK bOverrideInput (direct)");

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Performance");
        ImGui::Spacing();

        int ts = cfg.tickSkip;
        LabelSliderInt("Tick Rate", "##TickSkip", &ts, 1, 16);
        cfg.tickSkip = ts;

        ImGui::Spacing();

        int kts = cfg.kickoffTickSkip;
        LabelSliderInt("Kickoff Tick Rate", "##KickTS", &kts, 1, 16);
        cfg.kickoffTickSkip = kts;
    }
    ImGui::EndChild();
}

static void DrawSettingsTab() {
    SectionHeader("Hotkeys");
    ImGui::Spacing();

    LabelValue("Toggle Menu", "INSERT");
    LabelValue("Toggle Bot", "HOME");

    ImGui::Spacing();
    ImGui::Spacing();

    SectionHeader("Info");
    ImGui::Spacing();

    auto& cfg = GoySDKMod.GetConfig();
    const char* modelName = cfg.GetProfileName();
    LabelValue("Active Model", modelName);

    char obsBuf[16];
    snprintf(obsBuf, sizeof(obsBuf), "%d", cfg.GetExpectedObsCount());
    LabelValue("Obs Size", obsBuf);

    char actionBuf[16];
    snprintf(actionBuf, sizeof(actionBuf), "%d",
        static_cast<int>(GoySDK::GetDefaultDiscreteActions().size()));
    LabelValue("Action Space", actionBuf);
    LabelValue("Engine", "GigaLearn");

    const char* inputMethodName = (GoySDKMod.GetInputMethod() == GoySDK::InputMethod::ViGem)
        ? "ViGEm" : "Internal";
    LabelValue("Input Method", inputMethodName);
}

static void DrawConsoleTab() {
    // Toolbar
    if (ImGui::Button("Clear", ImVec2(50, 0))) g_ConsoleBuffer.Clear();
    ImGui::SameLine();
    ToggleSwitch("##AutoScroll", &g_ConsoleBuffer.autoScroll);
    ImGui::SameLine();
    ImGui::TextColored(Theme::TextDim, "Auto-scroll");
    ImGui::SameLine();
    {
        std::lock_guard<std::mutex> lock(g_ConsoleBuffer.mtx);
        ImGui::TextColored(Theme::TextMuted, "(%zu)", g_ConsoleBuffer.entries.size());
    }

    ImGui::Spacing();


    // Console output
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.06f, 0.08f, 1.0f));
    ImGui::BeginChild("ConsoleOut", ImVec2(-1, -1), true, ImGuiWindowFlags_HorizontalScrollbar);
    {
        if (g_FontMono) ImGui::PushFont(g_FontMono);

        std::lock_guard<std::mutex> lock(g_ConsoleBuffer.mtx);
        ImGuiListClipper clipper;
        clipper.Begin((int)g_ConsoleBuffer.entries.size());
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
                const auto& entry = g_ConsoleBuffer.entries[i];
                ImGui::PushStyleColor(ImGuiCol_Text, entry.color);
                ImGui::TextUnformatted(entry.text.c_str());
                ImGui::PopStyleColor();
            }
        }

        if (g_ConsoleBuffer.autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
            ImGui::SetScrollHereY(1.0f);

        if (g_FontMono) ImGui::PopFont();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// ============================================================================
//  Visuals Tab
// ============================================================================

static void DrawVisualsTab() {
    float contentW = ImGui::GetContentRegionAvail().x;

    SectionHeader("ESP Overlays");
    ImGui::Spacing();

    ImGui::TextColored(Theme::TextDim, "Show My Boost");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##ShowMyBoost", &Example.showMyBoost);

    ImGui::TextColored(Theme::TextDim, "Show Enemy Boost");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##ShowEnemyBoost", &Example.showEnemyBoost);

    ImGui::TextColored(Theme::TextDim, "Draw Ball Center");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBallCenter", &Example.drawBallCenter);

    ImGui::Spacing();
    ImGui::Spacing();

    SectionHeader("Placeholders");
    ImGui::Spacing();

    ImGui::BeginDisabled();
    ImGui::TextColored(Theme::TextDim, "Draw Hitbox");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawHitbox", &Example.drawHitbox);

    ImGui::TextColored(Theme::TextDim, "Draw Ball Prediction");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBallPred", &Example.drawBallPrediction);

    ImGui::TextColored(Theme::TextDim, "Draw Boost Timers");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBoostTimers", &Example.drawBoostTimers);
    ImGui::EndDisabled();

    ImGui::TextColored(Theme::TextMuted, "(coming soon)");
}

// ============================================================================
//  Automation Tab
// ============================================================================

static void DrawAutomationTab() {
    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW - 20) * 0.5f;

    ImGui::BeginChild("AutoLeftCol", ImVec2(colW, -1), false);
    {
        SectionHeader("Replay");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Skip Replay");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ToggleSwitch("##AutoSkipReplay", &GoySDKMod.AutoSkipReplay());
        ImGui::TextColored(Theme::TextMuted, "Presses jump to skip goal replays");

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Forfeit");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Forfeit");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ToggleSwitch("##AutoForfeit", &GoySDKMod.AutoForfeit());

        if (GoySDKMod.AutoForfeit()) {
            ImGui::Spacing();
            LabelSliderInt("Score Diff Threshold", "##ForfeitDiff", &GoySDKMod.AutoForfeitScoreDiff(), 1, 10);
            ImGui::Spacing();
            LabelSliderInt("Time Remaining (sec)", "##ForfeitTime", &GoySDKMod.AutoForfeitTimeSec(), 0, 300);
            ImGui::TextColored(Theme::TextMuted, "Votes to forfeit when losing by >= diff with <= time left");
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 20);

    ImGui::BeginChild("AutoRightCol", ImVec2(0, -1), false);
    {
        SectionHeader("Matchmaking");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Requeue");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        if (ToggleSwitch("##AutoRequeue", &GoySDKMod.AutoRequeue())) {
            if (GoySDKMod.AutoRequeue()) {
                Console.Write("[GoySDK] Auto Requeue: not yet implemented");
                GoySDKMod.AutoRequeue() = false;
            }
        }
        ImGui::TextColored(Theme::TextMuted, "(coming soon)");

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Chat");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Chat");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        if (ToggleSwitch("##AutoChat", &GoySDKMod.AutoChat())) {
            if (GoySDKMod.AutoChat()) {
                Console.Write("[GoySDK] Auto Chat: not yet implemented");
                GoySDKMod.AutoChat() = false;
            }
        }
        ImGui::TextColored(Theme::TextMuted, "(placeholder \xe2\x80\x94 not implemented)");
    }
    ImGui::EndChild();
}

// ============================================================================
//  Tab Bar
// ============================================================================

static void DrawTabBar() {
    const char* tabs[] = {"Main", "Visuals", "Automation", "Settings", "Console"};
    int tabCount = 5;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 startPos = ImGui::GetCursorScreenPos();

    for (int i = 0; i < tabCount; i++) {
        bool selected = (g_SelectedTab == i);

        // Transparent button
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0,0,0,0));

        if (selected && g_FontBold) ImGui::PushFont(g_FontBold);
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? Theme::Text : Theme::TextDim);

        if (ImGui::Button(tabs[i])) g_SelectedTab = i;

        ImGui::PopStyleColor(); // Text
        if (selected && g_FontBold) ImGui::PopFont();
        ImGui::PopStyleColor(3); // Button colors

        // Underline indicator
        if (selected) {
            ImVec2 btnMin = ImGui::GetItemRectMin();
            ImVec2 btnMax = ImGui::GetItemRectMax();
            draw->AddRectFilled(
                ImVec2(btnMin.x, btnMax.y + 2),
                ImVec2(btnMax.x, btnMax.y + 4),
                ImGui::ColorConvertFloat4ToU32(Theme::Accent),
                2.0f
            );
        }

        if (i < tabCount - 1) ImGui::SameLine(0, 6);
    }

    // Full-width separator line below tabs
    ImVec2 sepY = ImVec2(startPos.x - 16, ImGui::GetCursorScreenPos().y + 6);
    float windowW = ImGui::GetWindowWidth();
    draw->AddLine(sepY, ImVec2(sepY.x + windowW, sepY.y),
                  ImGui::ColorConvertFloat4ToU32(Theme::Border), 1.0f);

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 14);
}

// ============================================================================
//  Main Layout
// ============================================================================

void GUIComponent::InitMainTab() {
    DrawTabBar();

    switch (g_SelectedTab) {
        case 0: DrawMainTab(); break;
        case 1: DrawVisualsTab(); break;
        case 2: DrawAutomationTab(); break;
        case 3: DrawSettingsTab(); break;
        case 4: DrawConsoleTab(); break;
    }
}

// ============================================================================
//  Render
// ============================================================================

void GUIComponent::Render()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ApplyTheme();

    ImGuiIO& IO = ImGui::GetIO();
    GUI.DisplayX = IO.DisplaySize.x;
    GUI.DisplayY = IO.DisplaySize.y;

    if (Example.IsInGame) Example.OnRender();

    // Tick ViGEm join countdowns every frame (works at menu, not just in-game)
    GoySDKMod.TickJoinCountdowns();

    IO.MouseDrawCursor = IsOpen;

    if (IsOpen) {
        ImGui::SetNextWindowSize(ImVec2(760, 460), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowTitleAlign, ImVec2(0.0f, 0.5f));

        // Title bar styling
        ImGui::PushStyleColor(ImGuiCol_TitleBg, Theme::Bg);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, Theme::Bg);

        ImGui::Begin("GoySDK", &IsOpen,
                     ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoCollapse);

        InitMainTab();

        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    }
    ImGui::Render();
}

void Initialize() {}
class GUIComponent GUI;
