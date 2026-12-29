#include "ui.h"

#include "birth.h"
#include "character.h"
#include "display.h"
#include "engine.h"
#include "features.h"
#include "game.h"
#include "gear.h"
#include "input.h"
#include "intro.h"
#include "loading.h"
#include "overlay.h"
#include "rings.h"
#include "settings.h"
#include "third_person.h"
#include "ui_tooltip.h"
#include "version.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// The menu as ROTTRFramework and LC2Hook draw theirs, 1:1: the main menu bar with the menus this hook has, in their order,
// the "Menu" window (18, 48; 610 x 610 at the UI scale) with tabs, sections as a line of text over a separator, About and
// Diagnostics windows, hover help after 1 s (UiSetTooltip), ImGui's own font and themes at the UI scale.
namespace UI {
namespace {
float g_uiScale = 1.0f;
bool g_uiScaleSaved = false;
int g_uiTheme = 0;
bool g_showDiagnostics = false;
bool g_showAbout = false;
char g_outfitSearch[64]{};
char g_birthName[96]{}, g_birthSearched[96]{};
std::vector<const Birth::Choice*> g_birthSuggestions;
bool g_showBirthSuggestions = false;

float UiPx(float value) { return value > 0.0f ? value * Scale() : value; }
ImVec2 UiSize(float x, float y) { return ImVec2(UiPx(x), UiPx(y)); }

bool ContainsNoCase(const char* text, const char* needle) {
    if (!needle || !needle[0]) return true;
    if (!text) return false;
    for (const char* start = text; *start; ++start) {
        const char* a = start;
        const char* b = needle;
        while (*a && *b && std::tolower(static_cast<unsigned char>(*a)) == std::tolower(static_cast<unsigned char>(*b))) {
            ++a;
            ++b;
        }
        if (!*b) return true;
    }
    return false;
}

std::string Unavailable(bool available, const std::string& why) { return available ? "" : "\nUnavailable: " + why; }

void DrawPlayerTab() {
    ImGui::TextUnformatted("Misc");
    ImGui::Separator();
    bool infiniteHealth = Features::InfiniteHealth();
    if (!Features::InfiniteHealthAvailable()) ImGui::BeginDisabled();
    if (ImGui::Checkbox("Infinite Health", &infiniteHealth)) Features::SetInfiniteHealth(infiniteHealth);
    if (!Features::InfiniteHealthAvailable()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Hits take nothing off the health of the players on this machine, and it is kept full. Falling out of\n"
                     "the level, traps that kill at once and F11 still kill.%s",
                     Unavailable(Features::InfiniteHealthAvailable(), Features::InfiniteHealthStatus()).c_str());

    ImGui::Spacing();
    ImGui::TextUnformatted("Character");
    ImGui::Separator();
    {
        const bool available = Character::Available();
        const std::vector<Character::Figure> figures = Character::Figures();
        const char* current = "-";
        for (const auto& f : figures)
            if (f.current) current = f.name.c_str();
        if (!available) ImGui::BeginDisabled();
        ImGui::SetNextItemWidth(UiPx(200.0f));
        if (ImGui::BeginCombo("Character (F1)", current)) {
            for (int i = 0; i < static_cast<int>(figures.size()); ++i) {
                const auto& f = figures[i];
                if (!f.allowed || f.taken) ImGui::BeginDisabled();
                char label[96];
                std::snprintf(label, sizeof(label), "%s%s##figure_%d", f.name.c_str(), !f.allowed ? "  (not available)" : f.taken ? "  (another player)" : "", i);
                if (ImGui::Selectable(label, f.current) && !f.current) Character::RequestFigure(i);
                if (!f.allowed || f.taken) ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if (!available) ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            UiSetTooltip("Play as another character: it takes this one's place where it stands, with the same weapons, ammunition,\n"
                         "score and health. F1 goes from Lara's part to Totec's and back, F9 through everybody who can play this one.\n"
                         "Raziel, Kain, Kane and Lynch need their packs. Not online, in a cutscene or while the game is paused.%s",
                         Unavailable(available, Character::Status()).c_str());
        const std::string status = Character::Status();
        if (!status.empty()) ImGui::TextDisabled("%s", status.c_str());
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Lara's gear");
    ImGui::Separator();
    {
        const bool available = Gear::Available();
        const std::string unavailable = Unavailable(available, Gear::Status());
        if (!available) ImGui::BeginDisabled();
        bool lower = Gear::LowerHidden();
        if (ImGui::Checkbox("Hide Lower Gear", &lower)) Gear::SetLowerHidden(lower);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            UiSetTooltip("The pistols at the thighs and what hangs at the hip are not drawn while they are put away. In the hands\n"
                         "they are. The holsters are part of the clothes and stay. For every player's character. Kept between runs.%s",
                         unavailable.c_str());
        bool upper = Gear::UpperHidden();
        if (ImGui::Checkbox("Hide Upper Gear", &upper)) Gear::SetUpperHidden(upper);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            UiSetTooltip("The weapon on the back (rifles, shotguns, launchers, spears, Totec's shield) is not drawn while it is put\n"
                         "away. In the hands it is. For every player's character. Kept between runs.%s", unavailable.c_str());
        if (!available) ImGui::EndDisabled();
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Death");
    ImGui::Separator();
    const bool killOff = !Features::PlayerKillAvailable();
    if (killOff) ImGui::BeginDisabled();
    if (ImGui::Button("Kill Lara")) Features::RequestKillPlayer();
    if (killOff) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The character of this machine's first player dies at once, by the game's own death (F11 too). Not while\n"
                     "the game is paused.%s", Unavailable(!killOff, Features::PlayerKillStatus()).c_str());
}

void DrawThirdPersonSection() {
    ImGui::TextUnformatted("3rd Person Camera");
    ImGui::Separator();
    const bool available = ThirdPerson::Available();
    if (!available) ImGui::BeginDisabled();
    bool cameraOn = ThirdPerson::Enabled();
    if (ImGui::Checkbox("3rd Person Camera (F5)", &cameraOn)) ThirdPerson::SetEnabled(cameraOn);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The camera behind Lara, as in Tomb Raider Underworld. The mouse or the right stick turns it, walking\n"
                     "follows it, and she aims where it looks. F5 too. Kept between runs.%s",
                     Unavailable(available, ThirdPerson::Status()).c_str());
    ThirdPerson::Placement p = ThirdPerson::GetPlacement();
    const ThirdPerson::Placement defaults = ThirdPerson::DefaultPlacement();
    bool changed = false, release = false;
    auto slider = [&](const char* label, float* value, float lo, float hi, const char* format, const char* help, float defaultValue) {
        ImGui::SetNextItemWidth(UiPx(260.0f));
        changed |= ImGui::SliderFloat(label, value, lo, hi, format);
        release |= ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) UiSetTooltip("%s Default: %.0f.", help, defaultValue);
    };
    slider("Camera distance", &p.distance, 100.0f, 1200.0f, "%.0f cm", "How far the camera is from the point it turns round.", defaults.distance);
    slider("Camera height", &p.height, -100.0f, 200.0f, "%.0f cm", "Raises (more than 0) or lowers (less than 0) the point it turns round.",
           defaults.height);
    slider("Camera side", &p.side, -150.0f, 150.0f, "%.0f cm",
           "Moves the point it turns round to Lara's right (more than 0) or left (less than 0): she sits on the other side of the screen.",
           defaults.side);
    slider("Camera field of view", &p.fov, 20.0f, 100.0f, "%.0f deg", "The camera's field of view.", defaults.fov);
    if (changed || release) ThirdPerson::SetPlacement(p, release);
    float sensitivity = ThirdPerson::MouseSensitivity() * 1000.0f;
    ImGui::SetNextItemWidth(UiPx(260.0f));
    const bool turned = ImGui::SliderFloat("Mouse sensitivity", &sensitivity, 0.2f, 8.0f, "%.2f"), let = ImGui::IsItemDeactivatedAfterEdit();
    if (turned || let) ThirdPerson::SetMouseSensitivity(sensitivity / 1000.0f, let);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("How far the mouse turns the 3rd person camera. The same number turns the free camera as fast (Camera menu).\n"
                     "The game's own mouse option does not count here. Default: %.1f.", ThirdPerson::DefaultMouseSensitivity() * 1000.0f);
    bool collide = ThirdPerson::Collides();
    if (ImGui::Checkbox("Camera collides with walls", &collide)) ThirdPerson::SetCollides(collide);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The camera comes in front of walls between it and Lara (the engine's own camera collision).");
    ThirdPerson::Aiming aiming = ThirdPerson::GetAiming();
    const ThirdPerson::Aiming aimingDefaults = ThirdPerson::DefaultAiming();
    if (ImGui::Checkbox("Raise the camera while aiming", &aiming.on)) ThirdPerson::SetAiming(aiming, true);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("While Lara aims or shoots the camera comes nearer and higher, as in Tomb Raider Underworld, and goes back a\n"
                     "second after the last shot. The middle of the picture, where she aims, is then right above her head.");
    if (!aiming.on) ImGui::BeginDisabled();
    changed = release = false;
    slider("Aiming distance", &aiming.distance, 100.0f, 800.0f, "%.0f cm",
           "How far the camera is while she aims. Never farther than Camera distance.", aimingDefaults.distance);
    slider("Aiming height", &aiming.height, 0.0f, 150.0f, "%.0f cm", "How much higher the camera is while she aims.", aimingDefaults.height);
    if (changed || release) ThirdPerson::SetAiming(aiming, release);
    if (!aiming.on) ImGui::EndDisabled();
    if (ImGui::Button("Reset camera place")) {
        ThirdPerson::SetPlacement(defaults, true);
        ThirdPerson::SetAiming({aiming.on, aimingDefaults.distance, aimingDefaults.height}, true);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The 3rd person camera's distance, height, side and field of view, and the distance and height while aiming,\n"
                     "back to the defaults.");
    if (!available) ImGui::EndDisabled();
}

void RebuildBirthSuggestions() {
    std::snprintf(g_birthSearched, sizeof(g_birthSearched), "%s", g_birthName);
    g_birthSuggestions.clear();
    if (g_birthName[0])
        for (const Birth::Choice& choice : Birth::Choices())
            if (ContainsNoCase(choice.name.c_str(), g_birthName) || std::to_string(choice.number) == g_birthName) g_birthSuggestions.push_back(&choice);
    g_showBirthSuggestions = !g_birthSuggestions.empty();
}

void DrawBirthSection() {
    const float fieldWidth = UiPx(345.0f);
    ImGui::TextUnformatted("Birth Instance");
    ImGui::Separator();
    ImGui::SetNextItemWidth(fieldWidth);
    const bool typed = ImGui::InputTextWithHint("##birth_instance_name", "Object name or number...", g_birthName, sizeof(g_birthName));
    if (typed || std::strcmp(g_birthName, g_birthSearched) != 0) RebuildBirthSuggestions();
    if (g_showBirthSuggestions) {
        ImGui::TextDisabled("%d matching object%s", static_cast<int>(g_birthSuggestions.size()), g_birthSuggestions.size() == 1 ? "" : "s");
        const float rows = std::min(8.0f, static_cast<float>(g_birthSuggestions.size()));
        ImGui::BeginChild("birth_autocomplete", ImVec2(fieldWidth, rows * ImGui::GetTextLineHeightWithSpacing() + 2.0f * ImGui::GetStyle().WindowPadding.y), true);
        const Birth::Choice* chosen = nullptr;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(g_birthSuggestions.size()));
        while (clipper.Step())
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const Birth::Choice& choice = *g_birthSuggestions[row];
                char label[180]{};
                std::snprintf(label, sizeof(label), "%5u  %s##birth_object_%u", choice.number, choice.name.c_str(), choice.number);
                if (ImGui::Selectable(label, false)) chosen = &choice;
            }
        ImGui::EndChild();
        if (chosen) {
            std::snprintf(g_birthName, sizeof(g_birthName), "%s", chosen->name.c_str());
            std::snprintf(g_birthSearched, sizeof(g_birthSearched), "%s", g_birthName);
            g_showBirthSuggestions = false;
        }
    }
    const bool can = Birth::Available() && !Birth::Busy() && g_birthName[0];
    if (!can) ImGui::BeginDisabled();
    if (ImGui::Button("Birth", ImVec2(UiPx(94.0f), 0.0f))) Birth::Request(g_birthName);
    if (!can) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Births the object where this machine's player stands, facing the same way (its file loaded first if the level\n"
                     "has not got it). It is gone with the level, or when you start again at a checkpoint.");
    const std::string status = Birth::Status();   // (empty while ready, and from 3 s after a birth)
    if (status.starts_with("Birth cancelled") || status.starts_with("Unavailable"))
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.25f, 1.0f), "%s", status.c_str());
    else if (!status.empty())
        ImGui::TextDisabled("%s", status.c_str());
}

void DrawGeneralTab() {
    DrawBirthSection();
    ImGui::Spacing();
    ImGui::TextUnformatted("General");
    ImGui::Separator();
    bool noFocusPause = Features::DoNotPauseOnFocusLoss();
    if (ImGui::Checkbox("Do not pause on focus loss", &noFocusPause)) Features::SetDoNotPauseOnFocusLoss(noFocusPause);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The game goes on while another window is in front (Alt + Tab). Off, it waits, as it does by itself: its sound\n"
                     "stops, and its pause menu is open when you come back. The mouse is let go in either case.");
    bool skipIntro = Intro::Skipped();
    if (!Intro::Available()) ImGui::BeginDisabled();
    if (ImGui::Checkbox("Skip the intro", &skipIntro)) Intro::SetSkipped(skipIntro);
    if (!Intro::Available()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The game starts right into its main menu: no legal page, no logos, no intro film. From its next start on.\n"
                     "The films of the story still play. Kept between runs.%s",
                     Unavailable(Intro::Available(), Intro::Status()).c_str());
    bool faster = Loading::Faster();
    if (!Loading::Available()) ImGui::BeginDisabled();
    if (ImGui::Checkbox("Faster loading", &faster)) Loading::SetFaster(faster);
    if (!Loading::Available()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Levels and checkpoints load without the pauses the game makes between two files, and its loading picture goes as\n"
                     "soon as everything is there: by itself it stays for 15 seconds the first time, and for 3 at a checkpoint.\n"
                     "Online games load as ever. Kept between runs.%s",
                     Unavailable(Loading::Available(), Loading::Status()).c_str());
    ImGui::Spacing();
    DrawThirdPersonSection();
}

void DrawPersistentMenuWindow() {
    ImGui::SetNextWindowPos(UiSize(18.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(UiSize(610.0f, 610.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Menu", nullptr)) {
        if (ImGui::BeginTabBar("menu_tabs")) {
            if (ImGui::BeginTabItem("General")) {
                DrawGeneralTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Player")) {
                DrawPlayerTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

// the hotkeys, one a line (About and the Help menu)
void DrawHotkeyLines(bool faint) {
    static const char* const kKeys[] = {"F1: Lara's part / Totec's", "F2: fly", "F3: pause", "F4: freecam", "F5: 3rd person camera", "F6: UI",
                                        "F7: borderless full screen / window", "F8: menu", "Shift+F8: visible pass-through", "F9: next outfit or character",
                                        "F11: kill Lara"};
    for (const char* key : kKeys) {
        if (faint) ImGui::TextDisabled("%s", key);
        else ImGui::TextUnformatted(key);
    }
}

void DrawAboutWindow() {
    if (!g_showAbout) return;
    ImGui::SetNextWindowSize(UiSize(360.0f, 360.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("About LCGoLHook", &g_showAbout)) {
        ImGui::Text("LCGoLHook v" LCGOLHOOK_VERSION);
        ImGui::TextDisabled("Lara Croft and the Guardian of Light");
        ImGui::Separator();
        DrawHotkeyLines(false);
        ImGui::Spacing();
        ImGui::Text("Renderer: %s", Overlay::RendererName());
    }
    ImGui::End();
}

void DrawDiagnosticsWindow() {
    if (!g_showDiagnostics) return;
    ImGui::SetNextWindowSize(UiSize(620.0f, 620.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Diagnostics", &g_showDiagnostics)) {
        const float fps = ImGui::GetIO().Framerate;
        ImGui::Text("FPS: %.1f", fps);
        ImGui::Text("Frame time: %.3f ms", fps > 0.0f ? 1000.0f / fps : 0.0f);
        ImGui::Separator();
        ImGui::Text("Game build: %s", Game::SteamBuild() ? "Steam build 11395 (Supported)" : "unknown (Unsupported)");
        ImGui::Text("Renderer: %s", Overlay::RendererName());
        ImGui::Text("Game thread: %lu", Engine::FrameThread());
        ImGui::Text("Input lock: %s", Input::Available() ? "Available" : "Unavailable");
        auto line = [](const char* what, bool available, const std::string& status) {
            ImGui::Text("%s: %s", what, available ? "Available" : "Unavailable");
            if (!status.empty()) ImGui::TextDisabled("%s", status.c_str());
        };
        line("Skip the intro", Intro::Available(), Intro::Status());
        line("Faster loading", Loading::Available(), Loading::Status());
        line("Infinite Health access", Features::InfiniteHealthAvailable(), Features::InfiniteHealthStatus());
        for (const auto& player : Features::Players())
            ImGui::Text("Player %d: %s, %d / %d health (%s)", player.slot + 1, player.character.c_str(), player.health, player.maxHealth,
                        player.local ? "local" : "online");
        line("F1 characters and F9 outfits", Character::Available(), Character::Status());
        line("F2 fly mode", Features::FlyModeAvailable(), Features::FlyModeStatus());
        line("F3 pause access", Features::PauseAvailable(), Features::PauseStatus());
        line("F4 free camera", Features::FreeCameraAvailable(), Features::FreeCameraStatus());
        line("F5 3rd person camera", ThirdPerson::Available(), ThirdPerson::Status());
        line("F6 UI access", Features::HudAvailable(), "");
        line("F7 window", Display::Available(), std::string("Now: ") + Display::Name(Display::Current()));
        line("Character rings", Rings::Available(), Rings::Status());
        line("Lara's gear", Gear::Available(), Gear::Status());
        line("Birth Instance", Birth::Available(), Birth::Status());
        line("F11 kill path", Features::PlayerKillAvailable(), Features::PlayerKillStatus());
        Features::ViewCamera camera;
        if (Features::GetViewCamera(camera))
            ImGui::Text("Camera: (%.0f, %.0f, %.0f), field of view %.1f deg", camera.position[0], camera.position[1], camera.position[2],
                        camera.fov * 57.29578f);
    }
    ImGui::End();
}

void DrawOutfitsMenu() {
    const bool available = Character::Available();
    const std::vector<Character::Outfit> outfits = Character::Outfits();
    const char* current = nullptr;
    for (const auto& o : outfits)
        if (o.current) current = o.name.c_str();
    if (current) ImGui::TextDisabled("Current: %s", current);
    else ImGui::TextDisabled("Nobody is being played");
    if (Character::Busy()) ImGui::TextDisabled("Changing...");
    const std::string status = Character::Status();
    if (!status.empty()) ImGui::TextDisabled("%s", status.c_str());
    ImGui::SetNextItemWidth(UiPx(260.0f));
    ImGui::InputTextWithHint("##outfit_search", "Search outfits...", g_outfitSearch, sizeof(g_outfitSearch));
    ImGui::Separator();
    bool shown = false, hers = false;
    for (int i = 0; i < static_cast<int>(outfits.size()); ++i) {
        const auto& o = outfits[i];
        if (!ContainsNoCase(o.name.c_str(), g_outfitSearch) && !ContainsNoCase(o.objectName.c_str(), g_outfitSearch)) continue;
        if (hers && !o.hers) ImGui::Separator();   // (Lara's outfits, then the others who can play her part)
        hers = o.hers;
        shown = true;
        char label[160];
        std::snprintf(label, sizeof(label), "%s%s##outfit_%d", o.name.c_str(), o.allowed ? "" : "  (not available)", i);
        const bool enabled = available && !Character::Busy() && current && o.allowed && !o.current;
        if (ImGui::MenuItem(label, o.current ? "F9: next" : nullptr, o.current, enabled)) Character::RequestOutfit(i);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            UiSetTooltip("Object: %s\nObject ID: %u\n%s%s", o.objectName.c_str(), unsigned(o.object), o.current ? "Being played. " : "", o.note.c_str());
    }
    if (!shown) ImGui::TextDisabled("No name here has \"%s\".", g_outfitSearch);
}

void DrawCameraMenu() {
    bool freeCam = Features::FreeCamera();
    const bool freeAvailable = Features::FreeCameraAvailable();
    if (!freeAvailable) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Free camera", "F4", freeCam)) Overlay::SetFreeCameraEnabled(!freeCam);
    if (!freeAvailable) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("W A S D moves it, E and Q lift and lower it, the mouse turns it, Z and X roll it, Shift is faster and\n"
                     "Ctrl slower, numpad + and - change its field of view. The game goes on (F3 stops it) and gets no keys.%s",
                     Unavailable(freeAvailable, Features::FreeCameraStatus()).c_str());
    bool behind = ThirdPerson::Enabled();
    const bool thirdAvailable = ThirdPerson::Available();
    if (!thirdAvailable) ImGui::BeginDisabled();
    if (ImGui::MenuItem("3rd Person Camera", "F5", behind)) ThirdPerson::SetEnabled(!behind);
    if (!thirdAvailable) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Tomb Raider Underworld's camera behind Lara. The mouse or the right stick turns it, walking follows it,\n"
                     "and she aims where it looks. Cutscenes and the level's own special cameras stay as they are.\n"
                     "Kept between runs.%s", Unavailable(thirdAvailable, ThirdPerson::Status()).c_str());
    ImGui::Separator();
    float speed = Features::FreeCameraMoveSpeed();
    if (!freeAvailable) ImGui::BeginDisabled();
    ImGui::SetNextItemWidth(UiPx(190.0f));
    if (ImGui::SliderFloat("Freecam speed", &speed, 0.5f, 4096.0f, "%.0f cm/s", ImGuiSliderFlags_Logarithmic)) Features::SetFreeCameraMoveSpeed(speed);
    float sensitivity = Features::FreeCameraMouseSensitivity() * 1000.0f;
    ImGui::SetNextItemWidth(UiPx(190.0f));
    if (ImGui::SliderFloat("Freecam mouse sensitivity", &sensitivity, 0.2f, 8.0f, "%.2f"))
        Features::SetFreeCameraMouseSensitivity(sensitivity / 1000.0f);
    if (!freeAvailable) ImGui::EndDisabled();
    ImGui::TextDisabled("Freecam FOV: %.2fx", Features::FreeCameraFovMultiplier());
    ImGui::TextDisabled("Player input: %s", Overlay::PlayerInputLocked() ? "LOCKED" : "UNLOCKED");
}

void DrawWorldMenu() {
    const bool paused = Features::GamePaused();
    if (!Features::PauseAvailable()) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Pause game", "F3", paused)) Features::SetGamePaused(!paused);
    if (!Features::PauseAvailable()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The world stands still (Lara, enemies, traps, effects) without the game's pause menu; the cameras still\n"
                     "move, so the free camera can look round.%s", Unavailable(Features::PauseAvailable(), Features::PauseStatus()).c_str());
    const bool fly = Features::FlyModeEnabled();
    if (!Features::FlyModeAvailable()) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Fly mode", "F2", fly)) Overlay::SetFlyModeEnabled(!fly);
    if (!Features::FlyModeAvailable()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Lara flies through everything, unhurt: W A S D along the camera, Q up, Z down, Shift three times as fast.\n"
                     "Off again, she drops from where she is.%s", Unavailable(Features::FlyModeAvailable(), Features::FlyModeStatus()).c_str());
    ImGui::Separator();
    const bool hidden = Features::HudHidden();
    if (!Features::HudAvailable()) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Hide UI", "F6", hidden)) Features::SetHudHidden(!hidden);
    if (!Features::HudAvailable()) ImGui::EndDisabled();
    const bool rings = Rings::Hidden();
    if (!Rings::Available()) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Hide character rings", nullptr, rings)) Rings::SetHidden(!rings);
    if (!Rings::Available()) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The coloured ring on the ground around each player's character is not drawn. Kept between runs.%s",
                     Unavailable(Rings::Available(), Rings::Status()).c_str());
}

void DrawDisplayMenu() {
    const bool available = Display::Available();
    const Display::Mode now = Display::Current();
    const std::string unavailable = Unavailable(available, "The game's functions for it are not as expected");
    if (!available) ImGui::BeginDisabled();
    if (ImGui::MenuItem("Borderless full screen", now == Display::kBorderless ? nullptr : "F7", now == Display::kBorderless)) Display::Request(Display::kBorderless);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("The whole screen, without taking it over: Alt + Tab is at once, and nothing has to be loaded again.\n"
                     "The resolution is the one chosen in the game's options, stretched over the screen.%s", unavailable.c_str());
    if (ImGui::MenuItem("Window", now == Display::kBorderless ? "F7" : nullptr, now == Display::kWindow)) Display::Request(Display::kWindow);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("A window with a frame: drag it to any size, the picture is made anew in that size. Its size and place are\n"
                     "kept between runs, and so is the choice between the two.%s", unavailable.c_str());
    ImGui::Separator();
    const bool games = Display::GamesNextTime();
    if (ImGui::MenuItem("The game's own full screen (next start)", nullptr, games)) Display::SetGamesNextTime(!games);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        UiSetTooltip("Exclusive full screen as without LCGoLHook, from the game's next start on. With it every Alt + Tab changes the\n"
                     "screen's mode and has the picture made anew. F7 leaves it.%s", unavailable.c_str());
    if (!available) ImGui::EndDisabled();
}

void DrawSettingsMenu() {
    if (ImGui::BeginMenu("Display")) {
        DrawDisplayMenu();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("UI scale")) {
        struct UiScaleOption {
            const char* label;
            float value;
        };
        static constexpr UiScaleOption kUiScaleOptions[] = {
            {"100%", 1.00f}, {"125%", 1.25f}, {"150%", 1.50f}, {"175%", 1.75f}, {"200%", 2.00f}, {"250%", 2.50f},
        };
        for (const auto& option : kUiScaleOptions) {
            const bool selected = std::fabs(g_uiScale - option.value) < 0.001f;
            if (ImGui::MenuItem(option.label, nullptr, selected)) SetScale(option.value, true);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Theme")) {
        static constexpr const char* kThemeNames[] = {"Dark", "Light", "Classic"};
        for (int theme = 0; theme < 3; ++theme) {
            if (ImGui::MenuItem(kThemeNames[theme], nullptr, g_uiTheme == theme)) {
                g_uiTheme = theme;
                Settings::SetInt(L"UI", L"Theme", theme);
            }
        }
        ImGui::EndMenu();
    }
}
}  // namespace

void LoadSettings() {
    g_uiScaleSaved = Settings::Has(L"UI", L"Scale");
    g_uiScale = std::clamp(Settings::GetFloat(L"UI", L"Scale", 1.0f), 1.0f, 2.5f);
    g_uiTheme = std::clamp(Settings::GetInt(L"UI", L"Theme", 0), 0, 2);
}
float Scale() { return std::clamp(g_uiScale, 1.0f, 2.5f); }
bool ScaleSaved() { return g_uiScaleSaved; }
void SetScale(float scale, bool usersChoice) {
    g_uiScale = std::clamp(scale, 1.0f, 2.5f);
    if (usersChoice) g_uiScaleSaved = true;
    Settings::SetFloat(L"UI", L"Scale", g_uiScale);
}
int Theme() { return g_uiTheme; }

void Draw() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Outfits")) {
            DrawOutfitsMenu();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Camera")) {
            DrawCameraMenu();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("World")) {
            DrawWorldMenu();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Settings")) {
            DrawSettingsMenu();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Debug")) {
            ImGui::MenuItem("Diagnostics", nullptr, &g_showDiagnostics);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            ImGui::MenuItem("About", nullptr, &g_showAbout);
            ImGui::Separator();
            DrawHotkeyLines(true);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
    DrawPersistentMenuWindow();
    DrawDiagnosticsWindow();
    DrawAboutWindow();
}
}  // namespace UI
