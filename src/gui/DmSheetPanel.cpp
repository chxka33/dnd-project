#include "gui/DmSheetPanel.hpp"

#include "core/Icons.hpp"
#include "core/Localization.hpp"
#include "gui/Widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace dnd::gui
{

    using namespace entities;
    using core::i18n::tr;

    namespace
    {
        const ImVec4 kBad(0.90f, 0.30f, 0.30f, 1.f);
        const ImVec4 kMuted(0.65f, 0.65f, 0.65f, 1.f);
        const ImVec4 kLoot(0.95f, 0.80f, 0.35f, 1.f);

        // "DC 13  L1 2/4  L2 3/3" — компактная сводка заклинаний: СЛ и ячейки.
        std::string slotsSummary(const Character &c)
        {
            const SpellSlots &slots = c.spellSlots();
            if (!slots.hasAny())
                return "-";

            std::string text;
            if (const auto dc = c.spellSaveDc())
                text = std::string(tr("DC ")) + std::to_string(*dc);
            for (int level = 1; level <= SpellSlots::kMaxSpellLevel; ++level)
            {
                if (slots.max(level) == 0)
                    continue;
                char part[32];
                std::snprintf(part, sizeof(part), tr("%sL%d %d/%d"), text.empty() ? "" : "  ", level,
                              slots.current(level), slots.max(level));
                text += part;
            }
            return text;
        }

        // "50 gp, Potion of Healing x2, Longsword"
        std::string lootSummary(const scenario::Loot &loot)
        {
            std::string text;
            if (loot.gold > 0)
                text = std::to_string(loot.gold) + tr(" gp");
            for (const scenario::LootItem &item : loot.items)
            {
                if (item.quantity <= 0 || item.name.empty())
                    continue;
                if (!text.empty())
                    text += ", ";
                text += tr(item.name.c_str());
                if (item.quantity > 1)
                    text += " x" + std::to_string(item.quantity);
            }
            return text;
        }

        bool lootIsEmpty(const scenario::Loot &loot)
        {
            return lootSummary(loot).empty();
        }
    } // namespace

    int DmSheetPanel::draw(Roster &roster, core::ResourceManager &resources)
    {
        int openSheet = -1;

        if (roster.empty())
        {
            ImGui::TextWrapped("%s", tr("The roster is empty. Use \"Add character\" on the Characters screen."));
            return openSheet;
        }

        ImGui::Text(tr("Players: %zu/%zu up    Enemies: %zu/%zu up"), roster.countAlive(Side::Player),
                    roster.count(Side::Player), roster.countAlive(Side::Enemy), roster.count(Side::Enemy));

        ImGui::SetNextItemWidth(std::min(ImGui::GetFontSize() * 9.f, ImGui::GetContentRegionAvail().x));
        ImGui::InputInt(tr("Amount"), &m_amount);
        m_amount = std::max(0, m_amount);
        const char *longRestLabel = tr("Long rest (all players)");
        gui::sameLineIfFits(gui::texturedButtonWidth(longRestLabel, ImVec2(0.f, 0.f), true));
        if (gui::texturedButton(resources, "dm_long_rest", longRestLabel, ImVec2(0.f, 0.f), core::icons::kHeart))
            roster.longRestPlayers();
        ImGui::TextColored(kMuted, "%s", tr("-HP / +HP apply \"Amount\" to that character."));
        drawLootBanner();

        ImGui::SeparatorText(tr("Players"));
        drawSide(roster, Side::Player, openSheet, resources);
        ImGui::SeparatorText(tr("Enemies"));
        drawSide(roster, Side::Enemy, openSheet, resources);

        // Подтверждение удаления — вне таблиц, в ID-контексте панели.
        if (m_openRemovePopup)
        {
            ImGui::OpenPopup(tr("Remove from roster?"));
            m_openRemovePopup = false;
        }
        if (confirmRemovePopup(tr("Remove from roster?"), m_removeName))
        {
            if (m_removeIndex >= 0)
                roster.remove(static_cast<std::size_t>(m_removeIndex));
            m_removeIndex = -1;
        }
        return openSheet;
    }

    int DmSheetPanel::takeLootRecipient()
    {
        const int recipient = m_lootRecipient;
        m_lootRecipient = -1;
        return recipient;
    }

    void DmSheetPanel::drawLootBanner()
    {
        if (m_loot && !lootIsEmpty(*m_loot))
            ImGui::TextColored(kLoot, tr("Scene loot: %s  -  press \"Loot\" on a hero to give it."),
                               lootSummary(*m_loot).c_str());
        if (!m_status.empty())
            ImGui::TextColored(kMuted, "%s", m_status.c_str());
    }

    void DmSheetPanel::drawSide(Roster &roster, Side side, int &openSheet, core::ResourceManager &resources)
    {
        if (roster.count(side) == 0)
        {
            ImGui::TextColored(kMuted, "%s", tr("None."));
            return;
        }

        // Лут получают только герои; у противников кнопки нет.
        const bool canLoot = side == Side::Player && m_loot && !lootIsEmpty(*m_loot);

        ImGui::PushID(static_cast<int>(side));
        if (ImGui::BeginTable("table", 10,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn(tr("Name"), ImGuiTableColumnFlags_WidthStretch, 1.8f);
            ImGui::TableSetupColumn(tr("Class"), ImGuiTableColumnFlags_WidthStretch, 1.5f);
            ImGui::TableSetupColumn(tr("HP"), ImGuiTableColumnFlags_WidthStretch, 2.6f);
            ImGui::TableSetupColumn(tr("AC"), ImGuiTableColumnFlags_WidthStretch, 0.55f);
            ImGui::TableSetupColumn(tr("PP"), ImGuiTableColumnFlags_WidthStretch, 0.55f);
            ImGui::TableSetupColumn(tr("Init"), ImGuiTableColumnFlags_WidthStretch, 0.65f);
            ImGui::TableSetupColumn(tr("Spells"), ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn(tr("Conditions"), ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn(tr("Equipment"), ImGuiTableColumnFlags_WidthStretch, 2.6f);
            ImGui::TableSetupColumn(tr("Actions"), ImGuiTableColumnFlags_WidthStretch, 4.2f);
            ImGui::TableHeadersRow();

            for (std::size_t i = 0; i < roster.size(); ++i)
            {
                RosterEntry &entry = roster.at(i);
                if (entry.side != side)
                    continue;
                Character &c = entry.character;

                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                if (c.isDown())
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(120, 30, 30, 110));

                ImGui::TableSetColumnIndex(0);
                if (c.isDown())
                    ImGui::TextColored(kBad, tr("%s (down)"), c.name.c_str());
                else
                    ImGui::TextUnformatted(c.name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s %d", tr(c.classData().displayName), c.level());
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(tr("Proficiency bonus %+d"), c.proficiencyBonus());

                ImGui::TableSetColumnIndex(2);
                hpBar(c);

                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%d", c.armorClass());

                // Пассивная внимательность — для скрытых проверок за ширмой.
                ImGui::TableSetColumnIndex(4);
                ImGui::Text("%d", c.passivePerception());
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(tr("Passive Perception: 10 + WIS %+d%s"),
                                      c.modifier(Ability::Wisdom),
                                      c.isProficientInPerception() ? tr(" + proficiency") : "");

                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%+d", c.initiativeModifier());

                ImGui::TableSetColumnIndex(6);
                ImGui::TextUnformatted(slotsSummary(c).c_str());

                ImGui::TableSetColumnIndex(7);
                if (c.conditions().empty())
                    ImGui::TextColored(kMuted, "-");
                else
                    conditionBadges(c);

                ImGui::TableSetColumnIndex(8);
                ImGui::TextWrapped("%s", equipmentSummary(c).c_str());
                if (ImGui::IsItemHovered())
                    inventoryTooltip(c);

                ImGui::TableSetColumnIndex(9);
                if (iconButton(resources, "dmg", core::icons::kMinus, tr("-HP"), 26.f))
                    c.applyDamage(m_amount);
                sameLineIfFits(26.f);
                if (iconButton(resources, "heal", core::icons::kPlus, tr("+HP"), 26.f))
                    c.heal(m_amount);
                sameLineIfFits(26.f);
                if (iconButton(resources, "cond", core::icons::kWarning, tr("Conditions"), 26.f))
                    ImGui::OpenPopup("conditions");
                if (canLoot)
                {
                    sameLineIfFits(26.f);
                    if (iconButton(resources, "loot", core::icons::kCoin, tr("Loot"), 26.f))
                    {
                        const LootResult got = c.receiveLoot(*m_loot);
                        m_lootRecipient = static_cast<int>(i);
                        char msg[160];
                        std::snprintf(msg, sizeof(msg), tr("%s received %d gp and %d item(s)."),
                                      c.name.c_str(), got.gold, got.itemUnits);
                        m_status = msg;
                    }
                }
                sameLineIfFits(26.f);
                if (iconButton(resources, "sheet", core::icons::kBag, tr("Sheet"), 26.f))
                    openSheet = static_cast<int>(i);
                sameLineIfFits(26.f);
                if (iconButton(resources, "remove", core::icons::kTrash, tr("Remove"), 26.f))
                {
                    m_removeIndex = static_cast<int>(i);
                    m_removeName = c.name;
                    m_openRemovePopup = true;
                }
                if (ImGui::BeginPopup("conditions"))
                {
                    conditionMenu(c);
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
    }

} // namespace dnd::gui
