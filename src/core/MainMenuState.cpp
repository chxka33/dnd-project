#include "core/MainMenuState.hpp"
#include "core/Application.hpp"
#include "core/Icons.hpp"
#include "core/Localization.hpp"
#include "core/UiScale.hpp"
#include "gui/Widgets.hpp"

#include <SFML/Graphics/RenderWindow.hpp>

#include <imgui.h>

#include <algorithm>

namespace dnd::core
{

    namespace
    {
        constexpr const char *kAppVersion = "beta 1.1";
        constexpr float kTitleScale = 2.2f; // во сколько раз название крупнее обычного текста
    } // namespace

    void MainMenuState::drawUi()
    {
        using i18n::tr;
        auto &window = context().window;
        // Текст меню следует настройке UI scale (авто по размеру окна или ручной масштаб).
        applyUiScale(window.getSize(), context().config.uiScale);
        const ImVec2 size(window.getSize().x / 1.5, window.getSize().y / 1.5);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        ImGui::SetNextWindowPos(
            ImVec2(window.getSize().x * 0.5f, window.getSize().y * 0.5f),
            ImGuiCond_Always, ImVec2(0.5f, 0.5f));

        ImGui::Begin("D&D Project##main_menu", nullptr,
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar);

        // Шапка: крупное название проекта слева, версия справа.
        {
            const char *title = tr("D&D Project");
            const char *version = kAppVersion;
            ImFont *font = ImGui::GetFont();
            const float baseSize = ImGui::GetFontSize();
            const float availWidth = ImGui::GetContentRegionAvail().x;

            const float versionWidth = font->CalcTextSizeA(baseSize, FLT_MAX, 0.f, version).x;
            const float titleWidth1 = font->CalcTextSizeA(baseSize, FLT_MAX, 0.f, title).x;
            // Название занимает всё место, не занятое версией, но не крупнее kTitleScale.
            const float titleScale = std::clamp((availWidth - versionWidth - baseSize) / titleWidth1, 0.8f, kTitleScale);

            ImGui::SetWindowFontScale(titleScale);
            ImGui::TextUnformatted(title);
            const float titleHeight = ImGui::GetTextLineHeight();
            ImGui::SetWindowFontScale(1.f);

            // Версия прижата к правому краю, по нижней линии строки названия.
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - versionWidth);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + titleHeight - ImGui::GetTextLineHeight());
            ImGui::TextDisabled("%s", version);
            ImGui::Separator();
        }
        // 5 кнопок делят всю высоту окна поровну (без полосы прокрутки).
        const float buttonCount = 5.f;
        constexpr float kMenuFontScale = 1.6f; // при UI scale 1.5 даёт прежний крупный текст меню
        const ImVec2 button(-1.f, (ImGui::GetContentRegionAvail().y -
                                   ImGui::GetStyle().ItemSpacing.y * (buttonCount - 1.f)) / buttonCount);
        auto &res = context().resources;

        struct Entry
        {
            const char *id;
            const char *label;
            const char *icon;
        };
        const Entry entries[] = {
            {"menu_editor", tr("Scenario Editor"), icons::kScroll},
            {"menu_simulator", tr("Game Simulator"), icons::kPlay},
            {"menu_characters", tr("Characters"), icons::kShield},
            {"menu_options", tr("Options"), icons::kSettings},
            {"menu_quit", tr("Quit"), icons::kClose},
        };

        // Одинаковые кнопки и один общий размер текста: берём наименьший масштаб,
        // при котором самая длинная подпись помещается в кнопку.
        const float availW = ImGui::GetContentRegionAvail().x;
        float menuFontScale = kMenuFontScale;
        for (const Entry &entry : entries)
            menuFontScale = std::min(menuFontScale,
                                     gui::buttonFitScale(entry.label, true, ImVec2(availW, button.y), kMenuFontScale));

        const StateId targets[] = {StateId::Editor, StateId::Simulator, StateId::Characters, StateId::Options};
        for (int i = 0; i < 5; ++i)
        {
            const Entry &entry = entries[i];
            if (gui::texturedButton(res, entry.id, entry.label, ImVec2(availW, button.y), entry.icon, menuFontScale))
            {
                if (i < 4)
                    context().states.requestPush(targets[i]);
                else
                    context().window.close();
            }
        }
        ImGui::End();
    }

    void PlaceholderState::drawUi()
    {
        auto &window = context().window;
        ImGui::SetNextWindowSize(ImVec2(window.getSize().x / 1.5, window.getSize().y / 1.5), ImGuiCond_FirstUseEver);
        ImGui::Begin(m_title);
        ImGui::TextUnformatted(i18n::tr("Not implemented yet."));
        if (gui::texturedButton(context().resources, "placeholder_back", i18n::tr("Back"), ImVec2(0.f, 0.f), icons::kArrowLeft))
            context().states.requestPop();
        ImGui::End();
    }

} // namespace dnd::core
