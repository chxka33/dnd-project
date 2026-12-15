#include "gui/AddCharacterDialog.hpp"

#include "core/Localization.hpp"
#include "gui/Widgets.hpp"

#include <imgui.h>

#include <algorithm>

namespace dnd::gui
{

    using namespace entities;
    using core::i18n::tr;

    void AddCharacterDialog::reset()
    {
        m_name = tr("New Hero");
        m_classIndex = 4;
        m_level = 1;
        m_scores.fill(AbilityScores::kDefaultScore);
    }

    int AddCharacterDialog::draw(Roster &roster)
    {
        const std::string popupTitle = core::i18n::trId("Add character##add_character_popup");
        if (m_openRequested)
        {
            reset();
            ImGui::OpenPopup(popupTitle.c_str());
            m_openRequested = false;
        }

        int addedIndex = -1;
        const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(popupTitle.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            inputText(tr("Name"), m_name);

            const CharacterClass current = kAllClasses[static_cast<std::size_t>(m_classIndex)];
            if (ImGui::BeginCombo(tr("Class"), tr(classInfo(current).displayName)))
            {
                for (std::size_t i = 0; i < kAllClasses.size(); ++i)
                {
                    const bool selected = static_cast<int>(i) == m_classIndex;
                    if (ImGui::Selectable(tr(classInfo(kAllClasses[i]).displayName), selected))
                        m_classIndex = static_cast<int>(i);
                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            ImGui::InputInt(tr("Level"), &m_level);
            m_level = std::clamp(m_level, Character::kMinLevel, Character::kMaxLevel);

            ImGui::SeparatorText(tr("Ability scores"));
            for (std::size_t i = 0; i < kAbilityCount; ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                ImGui::InputInt(tr(fullName(kAllAbilities[i])), &m_scores[i]);
                m_scores[i] = std::clamp(m_scores[i], AbilityScores::kMinScore, AbilityScores::kMaxScore);
                ImGui::PopID();
            }

            ImGui::Separator();
            if (ImGui::Button(tr("Add")))
            {
                const std::string name = m_name.empty() ? std::string(tr("Unnamed")) : m_name;
                const AbilityScores scores(m_scores[0], m_scores[1], m_scores[2],
                                           m_scores[3], m_scores[4], m_scores[5]);
                // Здесь создаются только герои; сторона противников определяется сценарием/боем.
                addedIndex = static_cast<int>(roster.add(
                    Character(name, current, m_level, scores), Side::Player));
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("Cancel")))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return addedIndex;
    }

} // namespace dnd::gui
