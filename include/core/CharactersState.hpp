#pragma once

#include "core/AutosaveTimer.hpp"
#include "core/State.hpp"
#include "entities/Roster.hpp"
#include "gui/AddCharacterDialog.hpp"
#include "gui/CharacterSheetPanel.hpp"

#include <string>

namespace dnd::core
{

    /// Экран «Characters» — подготовка к игре: слева список игроков и противников,
    /// справа настройка выбранного персонажа (имя, уровень, характеристики, снаряжение).
    /// Здесь нет урона, лечения и отдыха — они относятся к самой игре (симулятор).
    /// Данные берутся из AppContext::roster.
    class CharactersState final : public State
    {
    public:
        void onEnter() override;
        void onExit() override;

        void handleEvent(const sf::Event &event) override;
        void update(sf::Time dt) override;
        void drawUi() override;
        void render(sf::RenderWindow &) override {}

    private:
        void applyAdaptiveScale();
        void drawRosterList(entities::Roster &roster);
        void saveParty(const entities::Roster &roster);
        void loadParty(entities::Roster &roster);

        std::string m_partyPath; ///< последний сохранённый / загруженный файл партии
        std::string m_status;
        AutosaveTimer m_autosave;

        gui::CharacterSheetPanel m_sheet{gui::CharacterSheetPanel::Mode::Setup};
        gui::AddCharacterDialog m_addDialog;

        float m_previousScale = 1.0f; ///< глобальный масштаб до входа на экран
    };

} // namespace dnd::core
