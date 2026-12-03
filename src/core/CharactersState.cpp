#include "core/CharactersState.hpp"

#include "core/Application.hpp"
#include "core/UiScale.hpp"
#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"
#include "scenario/CharacterSerializer.hpp"
#include "utils/FileDialog.hpp"

#include <filesystem>
#include <utility>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <imgui.h>

#include <algorithm>
#include <string>

namespace dnd::core
{
    namespace fs = std::filesystem;

    void CharactersState::applyAdaptiveScale()
    {
        // FontGlobalScale действует и на всплывающие окна (выпадающие списки, диалоги).
        applyUiScale(context().window.getSize(), context().config.uiScale);
    }

    void CharactersState::onEnter()
    {
        m_previousScale = ImGui::GetIO().FontGlobalScale;
        applyAdaptiveScale();
        entities::registerRosterItems(context().roster);
        m_autosave.reset(scenario::CharacterSerializer::rosterToJson(context().roster).dump());
    }

    void CharactersState::onExit()
    {
        ImGui::GetIO().FontGlobalScale = m_previousScale;
    }

    void CharactersState::update(sf::Time dt)
    {
        const AppConfig &cfg = context().config;
        if (!m_autosave.step(dt, cfg.autosaveEnabled, cfg.autosaveIntervalMinutes))
            return;

        const entities::Roster &roster = context().roster;
        const std::string current = scenario::CharacterSerializer::rosterToJson(roster).dump();
        if (!m_autosave.needsSave(current))
            return;

        const fs::path target = !m_partyPath.empty()
                                    ? fs::u8path(m_partyPath)
                                    : autosaveFilePath(cfg, "autosave_party.dndch");
        std::string err;
        if (scenario::CharacterSerializer::saveRosterToFile(roster, target, &err))
        {
            m_autosave.markAutosaved(current, "Auto-saved: " + target.filename().u8string());
            m_status = "Auto-saved: " + target.u8string();
        }
        else
        {
            m_status = "Auto-save failed: " + err;
        }
    }

    void CharactersState::handleEvent(const sf::Event &event)
    {
        if (event.type != sf::Event::KeyPressed || event.key.code != sf::Keyboard::Escape)
            return;
        // Если открыт список или диалог — Esc закрывает его, а не весь экран.
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
            return;
        context().states.requestPop();
    }

    void CharactersState::drawRosterList(entities::Roster &roster)
    {
        // Экран создаёт и настраивает только героев. Противники приходят из сценария
        // (редактор) или добавляются в бою, поэтому здесь они не показываются.
        if (roster.count(entities::Side::Player) == 0)
        {
            ImGui::TextWrapped("No characters yet. Use \"Add character\" above.");
            return;
        }

        ImGui::SeparatorText("Party");
        for (std::size_t i = 0; i < roster.size(); ++i)
        {
            const entities::RosterEntry &e = roster.at(i);
            if (e.side != entities::Side::Player)
                continue;
            ImGui::PushID(static_cast<int>(i));
            const std::string label = gui::characterLabel(e.character);
            if (ImGui::Selectable(label.c_str(), static_cast<int>(i) == m_sheet.selected()))
                m_sheet.select(static_cast<int>(i));
            ImGui::PopID();
        }
    }

    void CharactersState::drawUi()
    {
        applyAdaptiveScale();
        entities::Roster &roster = context().roster;
        const sf::Vector2u size = context().window.getSize();

        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(size.x), static_cast<float>(size.y)), ImGuiCond_Always);
        ImGui::Begin("Characters", nullptr,
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar);

        // --- Панель инструментов ---
        if (ImGui::Button("< Back"))
            context().states.requestPop();
        ImGui::SameLine();
        if (ImGui::Button("Add character"))
            m_addDialog.open();
        ImGui::SameLine();
        if (ImGui::Button("Save"))
            saveParty(roster);
        ImGui::SameLine();
        if (ImGui::Button("Load"))
            loadParty(roster);
        if (!m_status.empty())
        {
            ImGui::SameLine();
            ImGui::TextUnformatted(m_status.c_str());
        }
        ImGui::Separator();

        // --- Слева: список, справа: настройка выбранного ---
        const float listWidth = ImGui::GetFontSize() * 16.f;
        ImGui::BeginChild("roster_list", ImVec2(listWidth, 0.f), true);
        drawRosterList(roster);
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::BeginChild("character_setup");
        if (roster.count(entities::Side::Player) > 0)
        {
            // Выбранным всегда должен быть герой (противник мог оказаться выбранным после удаления).
            const int selected = m_sheet.selected();
            const bool valid = selected >= 0 && selected < static_cast<int>(roster.size()) &&
                               roster.at(static_cast<std::size_t>(selected)).side == entities::Side::Player;
            if (!valid)
            {
                for (std::size_t i = 0; i < roster.size(); ++i)
                {
                    if (roster.at(i).side == entities::Side::Player)
                    {
                        m_sheet.select(static_cast<int>(i));
                        break;
                    }
                }
            }
            m_sheet.draw(roster);
        }
        ImGui::EndChild();

        const int added = m_addDialog.draw(roster);
        if (added >= 0)
            m_sheet.select(added);

        if (m_autosave.hasNotice())
            gui::drawAutosaveToast(m_autosave.noticeText(), m_autosave.noticeRemainingSeconds());

        ImGui::End();
    }

    void CharactersState::saveParty(const entities::Roster &roster)
    {
        const fs::path last = fs::u8path(m_partyPath);
        const std::string name = m_partyPath.empty() ? std::string("party") : last.stem().u8string();
        const utils::FileDialogResult picked =
            utils::saveFileDialog(utils::kPartyFile, utils::dialogStartDir(last), name);
        if (!picked.error.empty())
            m_status = "File dialog failed: " + picked.error;
        if (!picked.path)
            return;

        std::string err;
        if (scenario::CharacterSerializer::saveRosterToFile(roster, *picked.path, &err))
        {
            m_partyPath = picked.path->u8string();
            m_autosave.markSaved(scenario::CharacterSerializer::rosterToJson(roster).dump());
            m_status = "Saved: " + m_partyPath;
        }
        else
            m_status = "Save failed: " + err;
    }

    void CharactersState::loadParty(entities::Roster &roster)
    {
        const utils::FileDialogResult picked =
            utils::openFileDialog(utils::kPartyFile, utils::dialogStartDir(fs::u8path(m_partyPath)));
        if (!picked.error.empty())
            m_status = "File dialog failed: " + picked.error;
        if (!picked.path)
            return;

        entities::Roster loaded;
        std::string err;
        if (scenario::CharacterSerializer::loadRosterFromFile(*picked.path, loaded, &err))
        {
            roster = std::move(loaded);
            m_sheet.select(0);
            m_partyPath = picked.path->u8string();
            m_autosave.reset(scenario::CharacterSerializer::rosterToJson(roster).dump());
            m_status = "Loaded: " + m_partyPath;
        }
        else
            m_status = "Load failed: " + err;
    }

} // namespace dnd::core
