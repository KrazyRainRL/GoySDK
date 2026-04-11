#include "GUI.hpp"
#include "../Includes.hpp"

#include <d3d11.h>
#include <dxgi.h>
#include <deque>
#include <cmath>
#include <mutex>
#include <shlobj.h>
#include <thread>

#include "../ImGui/Kiero/kiero.h"
#include "../ImGui/imgui.h"
#include "../ImGui/imgui_impl_win32.h"
#include "../ImGui/imgui_impl_dx11.h"
#include "../ImGui/imgui_stdlib.h"
#include "Main.hpp"
#include "../../OverlayRenderer.hpp"
#include "../../GoySDK/BotModule.hpp"
#include "../../GoySDK/ActionMask.hpp"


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
    int attempts = 0;
    do
    {
        attempts++;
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


// ─── ABUSE palette ── matches GoyLoader PremiumPalette.xaml ──
namespace Theme {
    static const ImVec4 Bg         = ImVec4(0.040f, 0.040f, 0.059f, 0.97f); // #0A0A0F
    static const ImVec4 BgChild    = ImVec4(0.067f, 0.067f, 0.094f, 1.00f); // #111118
    static const ImVec4 BgFrame    = ImVec4(0.086f, 0.086f, 0.122f, 1.00f); // #16161F
    static const ImVec4 BgHover    = ImVec4(0.110f, 0.110f, 0.157f, 1.00f); // #1C1C28
    static const ImVec4 Border     = ImVec4(0.118f, 0.118f, 0.165f, 0.50f); // #1E1E2A

    static const ImVec4 Accent     = ImVec4(0.831f, 0.169f, 0.220f, 1.00f); // #D42B38
    static const ImVec4 AccentDim  = ImVec4(0.549f, 0.110f, 0.141f, 1.00f); // #8C1C24
    static const ImVec4 AccentBg   = ImVec4(0.831f, 0.169f, 0.220f, 0.20f);

    static const ImVec4 Text       = ImVec4(0.910f, 0.910f, 0.941f, 1.00f); // #E8E8F0
    static const ImVec4 TextDim    = ImVec4(0.502f, 0.502f, 0.596f, 1.00f); // #808098
    static const ImVec4 TextMuted  = ImVec4(0.314f, 0.314f, 0.416f, 1.00f); // #50506A

    static const ImVec4 Green      = ImVec4(0.220f, 0.851f, 0.459f, 1.00f); // #38D975
    static const ImVec4 Warn       = ImVec4(0.910f, 0.659f, 0.188f, 1.00f); // #E8A830
}

static void ApplyTheme()
{
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding     = ImVec2(14, 10);
    s.WindowRounding    = 6.0f;
    s.WindowBorderSize  = 1.0f;
    s.ChildRounding     = 4.0f;
    s.ChildBorderSize   = 0.0f;
    s.FramePadding      = ImVec2(8, 5);
    s.FrameRounding     = 3.0f;
    s.FrameBorderSize   = 0.0f;
    s.ItemSpacing       = ImVec2(8, 5);
    s.ItemInnerSpacing  = ImVec2(6, 4);
    s.GrabMinSize       = 10.0f;
    s.GrabRounding      = 2.0f;
    s.ScrollbarRounding = 3.0f;
    s.ScrollbarSize     = 6.0f;
    s.PopupRounding     = 4.0f;
    s.PopupBorderSize   = 1.0f;
    s.TabRounding       = 3.0f;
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
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.067f, 0.067f, 0.094f, 1.0f);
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
    c[ImGuiCol_SeparatorHovered]     = Theme::AccentDim;
    c[ImGuiCol_SeparatorActive]      = Theme::Accent;
    c[ImGuiCol_ResizeGrip]           = ImVec4(0,0,0,0);
    c[ImGuiCol_Tab]                  = Theme::BgChild;
    c[ImGuiCol_TabHovered]           = Theme::BgHover;
    c[ImGuiCol_TabActive]            = Theme::AccentDim;
}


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

   
    ImU32 trackCol;
    if (*v) {
        trackCol = ImGui::ColorConvertFloat4ToU32(Theme::Accent);
    } else {
        trackCol = ImGui::ColorConvertFloat4ToU32(Theme::BgHover);
    }
    draw->AddRectFilled(p, ImVec2(p.x + width, p.y + height), trackCol, radius);

   
    float knobX = *v ? (p.x + width - radius) : (p.x + radius);
    draw->AddCircleFilled(ImVec2(knobX, p.y + radius), radius - 2.0f,
                          ImGui::ColorConvertFloat4ToU32(ImVec4(1,1,1,1)));

    return changed;
}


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


static void LabelValue(const char* label, const char* value) {
    ImGui::TextColored(Theme::TextDim, "%s", label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(value).x);
    ImGui::TextColored(Theme::Text, "%s", value);
}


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


static void DrawMainTab() {
    auto& cfg = BotMod.GetConfig();
    int currentModel = BotMod.GetCurrentModelIdx();
    bool active = BotMod.IsActive();
    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW - 20) * 0.5f;

   
    ImGui::BeginChild("LeftCol", ImVec2(colW, -1), false, ImGuiWindowFlags_NoScrollbar);
    {
        SectionHeader("Bot Controls");
        ImGui::Spacing();

        int numSlots = BotMod.GetLocalPlayerCount();
        if (numSlots < 1) numSlots = 1;
        const int profileCount = static_cast<int>(GoySDK::kModelProfiles.size());

       
        if (numSlots <= 1) {
            ImGui::TextColored(Theme::TextDim, "Model (Slot 0)");
            if (currentModel < 0 || currentModel >= profileCount) currentModel = 0;

            bool loading = BotMod.IsModelLoading();
            if (loading) ImGui::BeginDisabled();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##Model", loading ? "Loading..." : GetModelNameForIndex(currentModel))) {
                for (int i = 0; i < profileCount; ++i) {
                    const bool selected = (currentModel == i);
                    if (ImGui::Selectable(GoySDK::kModelProfiles[i].name, selected)) {
                        currentModel = i;
                        if (currentModel != BotMod.GetCurrentModelIdx()) {
                            Main.Execute([currentModel]() {
                                BotMod.SwitchModel(currentModel);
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

       
        ImGui::TextColored(Theme::TextDim, "Enable Bot");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        bool botState = active;
        if (ToggleSwitch("##BotToggle", &botState)) {
            Main.Execute([]() {
                BotMod.ToggleBot();
            });
        }

        ImGui::Spacing();

       
        ImGui::TextColored(Theme::TextDim, "Status");
        ImGui::SameLine();
        if (active) {
            ImGui::TextColored(Theme::Green, "ACTIVE");
        } else {
            ImGui::TextColored(Theme::TextMuted, "INACTIVE");
        }

        ImGui::Spacing();

       
        if (currentModel >= 0 && currentModel < (int)GoySDK::kModelProfiles.size()) {
            const auto& prof = GoySDK::kModelProfiles[currentModel];
            ImGui::TextColored(Theme::TextDim, "%s", prof.description);

           
            ImGui::SameLine();
            ImGui::TextColored(Theme::Accent, "[%s]", prof.supportedModes);

           
            char obsBuf[32];
            snprintf(obsBuf, sizeof(obsBuf), "%d obs", cfg.GetExpectedObsCount());
            ImGui::TextColored(Theme::TextMuted, "%s", obsBuf);
        }

        ImGui::Spacing();
        ImGui::Spacing();

       
        SectionHeader("Splitscreen");
        ImGui::Spacing();

       
        if (numSlots >= 2) {
            for (int s = 0; s < numSlots; s++) {
                ImGui::PushID(s);
                auto& slot = BotMod.GetSlot(s);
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
                            BotMod.AssignModel(slotIndex, -1);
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
                                BotMod.AssignModel(slotIndex, selectedModel);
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

       
        bool inGame = BotMod.IsInGame();
        bool canAdd = (numSlots < BotMod.kMaxSlots) && !inGame;
        if (!canAdd) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentDim);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 0.30f, 0.33f, 1.0f));
        if (ImGui::Button("Add Splitscreen", ImVec2(-1, 0))) {
            Main.Execute([]() {
                BotMod.AddSplitscreen();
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
                    BotMod.RemoveSplitscreen();
                });
            }
            ImGui::PopStyleColor(3);
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 20);

   
    ImGui::BeginChild("RightCol", ImVec2(0, -1), false, ImGuiWindowFlags_NoScrollbar);
    {
        SectionHeader("Humanizer");
        ImGui::Spacing();

       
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

        SectionHeader("Inference");
        ImGui::Spacing();

        const bool cudaAvail = BotMod.IsCudaInferenceAvailable();
        bool useCuda = cfg.inferenceBackend == GoySDK::InferenceBackend::Cuda0;
        ImGui::TextColored(Theme::TextDim, "Policy device");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ImGui::BeginDisabled(!cudaAvail);
        if (ToggleSwitch("##InferToggle", &useCuda)) {
            const auto backend = useCuda ? GoySDK::InferenceBackend::Cuda0 : GoySDK::InferenceBackend::CPU;
            Main.Execute([backend]() { GoySDK::BotModule::SetInferenceBackend(backend); });
        }
        ImGui::EndDisabled();
        ImGui::TextColored(Theme::TextMuted, useCuda ? "GPU (CUDA:0)" : "CPU");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(!cudaAvail
            ? "CUDA unavailable - update GPU driver and use CUDA LibTorch build"
            : (useCuda ? "NVIDIA GPU (CUDA device 0)" : "CPU inference"));

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Input Method");
        ImGui::Spacing();

        const bool vigemAvail = BotMod.IsViGEmInputAvailable();
        bool useViGem = vigemAvail && (BotMod.GetInputMethod() == GoySDK::InputMethod::ViGem);
        ImGui::TextColored(Theme::TextDim, "ViGEm Controller");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ImGui::BeginDisabled(!vigemAvail);
        if (ToggleSwitch("##InputToggle", &useViGem)) {
            const auto method = useViGem ? GoySDK::InputMethod::ViGem : GoySDK::InputMethod::Internal;
            Main.Execute([method]() {
                BotMod.SetInputMethod(method);
            });
        }
        ImGui::EndDisabled();
        ImGui::TextColored(Theme::TextMuted, useViGem ? "Virtual Xbox 360" : "SDK direct");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(!vigemAvail
            ? "ViGEmBus not installed - using SDK bOverrideInput"
            : (useViGem ? "Virtual Xbox 360 controller via ViGEmBus" : "SDK bOverrideInput (direct)"));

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

    auto& cfg = BotMod.GetConfig();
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

    const char* inferName = BotMod.IsCudaInferenceAvailable() && cfg.inferenceBackend == GoySDK::InferenceBackend::Cuda0
        ? "NVIDIA CUDA (0)"
        : "CPU";
    LabelValue("Inference", inferName);

    const char* inputMethodName = (BotMod.GetInputMethod() == GoySDK::InputMethod::ViGem)
        ? "ViGEm" : "Internal";
    LabelValue("Input Method", inputMethodName);
}

static void DrawConsoleTab() {
   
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


    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.06f, 0.08f, 1.0f));
    ImGui::BeginChild("ConsoleOut", ImVec2(-1, -1), false, ImGuiWindowFlags_NoScrollbar);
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


static void DrawVisualsTab() {
    float contentW = ImGui::GetContentRegionAvail().x;

    SectionHeader("ESP Overlays");
    ImGui::Spacing();

    ImGui::TextColored(Theme::TextDim, "Show My Boost");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##ShowMyBoost", &OverlayMod.showMyBoost);

    ImGui::TextColored(Theme::TextDim, "Show Enemy Boost");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##ShowEnemyBoost", &OverlayMod.showEnemyBoost);

    ImGui::TextColored(Theme::TextDim, "Draw Ball Center");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBallCenter", &OverlayMod.drawBallCenter);

    ImGui::Spacing();
    ImGui::Spacing();

    SectionHeader("Placeholders");
    ImGui::Spacing();

    ImGui::BeginDisabled();
    ImGui::TextColored(Theme::TextDim, "Draw Hitbox");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawHitbox", &OverlayMod.drawHitbox);

    ImGui::TextColored(Theme::TextDim, "Draw Ball Prediction");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBallPred", &OverlayMod.drawBallPrediction);

    ImGui::TextColored(Theme::TextDim, "Draw Boost Timers");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
    ToggleSwitch("##DrawBoostTimers", &OverlayMod.drawBoostTimers);
    ImGui::EndDisabled();

    ImGui::TextColored(Theme::TextMuted, "(coming soon)");
}


static void DrawAutomationTab() {
    float contentW = ImGui::GetContentRegionAvail().x;
    float colW = (contentW - 20) * 0.5f;

    ImGui::BeginChild("AutoLeftCol", ImVec2(colW, -1), false, ImGuiWindowFlags_NoScrollbar);
    {
        SectionHeader("Replay");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Skip Replay");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ToggleSwitch("##AutoSkipReplay", &BotMod.AutoSkipReplay());
        ImGui::TextColored(Theme::TextMuted, "Presses jump to skip goal replays");

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Forfeit");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Forfeit");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        ToggleSwitch("##AutoForfeit", &BotMod.AutoForfeit());

        if (BotMod.AutoForfeit()) {
            ImGui::Spacing();
            LabelSliderInt("Score Diff Threshold", "##ForfeitDiff", &BotMod.AutoForfeitScoreDiff(), 1, 10);
            ImGui::Spacing();
            LabelSliderInt("Time Remaining (sec)", "##ForfeitTime", &BotMod.AutoForfeitTimeSec(), 0, 300);
            ImGui::TextColored(Theme::TextMuted, "Votes to forfeit when losing by >= diff with <= time left");
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 20);

    ImGui::BeginChild("AutoRightCol", ImVec2(0, -1), false, ImGuiWindowFlags_NoScrollbar);
    {
        SectionHeader("Matchmaking");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Requeue");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        if (ToggleSwitch("##AutoRequeue", &BotMod.AutoRequeue())) {
            if (BotMod.AutoRequeue()) {
                Console.Write("[GoySDK] Auto Requeue: not yet implemented");
                BotMod.AutoRequeue() = false;
            }
        }
        ImGui::TextColored(Theme::TextMuted, "(coming soon)");

        ImGui::Spacing();
        ImGui::Spacing();

        SectionHeader("Chat");
        ImGui::Spacing();

        ImGui::TextColored(Theme::TextDim, "Auto Chat");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 34 + ImGui::GetCursorPosX());
        if (ToggleSwitch("##AutoChat", &BotMod.AutoChat())) {
            if (BotMod.AutoChat()) {
                Console.Write("[GoySDK] Auto Chat: not yet implemented");
                BotMod.AutoChat() = false;
            }
        }
        ImGui::TextColored(Theme::TextMuted, "(placeholder \xe2\x80\x94 not implemented)");
    }
    ImGui::EndChild();
}


static bool NavItem(const char* label, bool selected) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = 28.0f;

    ImGui::PushID(label);
    bool clicked = ImGui::InvisibleButton(label, ImVec2(w, h));
    bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    ImU32 bgCol;
    if (selected)
        bgCol = ImGui::ColorConvertFloat4ToU32(Theme::AccentDim);
    else if (hovered)
        bgCol = ImGui::ColorConvertFloat4ToU32(Theme::BgHover);
    else
        bgCol = 0;

    if (bgCol) draw->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), bgCol, 4.0f);

    if (selected) {
        draw->AddRectFilled(pos, ImVec2(pos.x + 3, pos.y + h),
                            ImGui::ColorConvertFloat4ToU32(Theme::Accent), 2.0f);
    }

    ImVec4 textCol = selected ? Theme::Text : (hovered ? Theme::Text : Theme::TextDim);
    draw->AddText(ImVec2(pos.x + 14, pos.y + (h - ImGui::GetTextLineHeight()) * 0.5f),
                  ImGui::ColorConvertFloat4ToU32(textCol), label);

    return clicked;
}

static void DrawSidebar() {
    if (g_FontBold) ImGui::PushFont(g_FontBold);
    ImGui::TextColored(Theme::Accent, ">");
    ImGui::SameLine(0, 4);
    ImGui::TextColored(Theme::Text, "ABUSE");
    if (g_FontBold) ImGui::PopFont();

    ImGui::Spacing();
    ImGui::Spacing();

    const char* tabs[] = {"Main", "Visuals", "Automation", "Settings", "Console"};
    for (int i = 0; i < 5; i++) {
        if (NavItem(tabs[i], g_SelectedTab == i))
            g_SelectedTab = i;
    }
}


void GUIComponent::Render()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ApplyTheme();

    ImGuiIO& IO = ImGui::GetIO();
    GUI.DisplayX = IO.DisplaySize.x;
    GUI.DisplayY = IO.DisplaySize.y;

    if (OverlayMod.IsInGame) OverlayMod.OnRender();

    BotMod.TickJoinCountdowns();

    IO.MouseDrawCursor = IsOpen;

    if (IsOpen) {
        ImGui::SetNextWindowSize(ImVec2(820, 500), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowTitleAlign, ImVec2(0.0f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_TitleBg, Theme::Bg);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, Theme::Bg);

        ImGui::Begin("> ABUSE", &IsOpen,
                     ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse |
                     ImGuiWindowFlags_NoCollapse);

        ImGui::BeginChild("Sidebar", ImVec2(130, -1), false, ImGuiWindowFlags_NoScrollbar);
        DrawSidebar();
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("Content", ImVec2(0, -1), false, ImGuiWindowFlags_NoScrollbar);
        switch (g_SelectedTab) {
            case 0: DrawMainTab(); break;
            case 1: DrawVisualsTab(); break;
            case 2: DrawAutomationTab(); break;
            case 3: DrawSettingsTab(); break;
            case 4: DrawConsoleTab(); break;
        }
        ImGui::EndChild();

        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    }
    ImGui::Render();
}

void Initialize() {}
class GUIComponent GUI;
