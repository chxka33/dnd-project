#include "gui/CharacterSheetPanel.hpp"

#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include "core/Localization.hpp"

using dnd::core::i18n::trId;

using dnd::core::i18n::tr;
using dnd::core::i18n::trAll;

namespace dnd::gui
{

    using namespace entities;

    namespace
    {
        const ImVec4 kGood(0.35f, 0.80f, 0.40f, 1.f);
        const ImVec4 kBad(0.90f, 0.30f, 0.30f, 1.f);
        const ImVec4 kMuted(0.65f, 0.65f, 0.65f, 1.f);

        const char *kItemTypeNames[] = {"Misc", "Weapon", "Armor", "Shield", "Consumable"};
        const char *kArmorCategoryNames[] = {"Light", "Medium", "Heavy"};
    } // namespace

    void CharacterSheetPanel::draw(Roster &roster)
    {
        if (roster.empty())
        {
            ImGui::TextWrapped("%s", tr("The roster is empty. Use \"Add character\" above."));
            return;
        }

        m_selected = std::clamp(m_selected, 0, static_cast<int>(roster.size()) - 1);
        if (m_selected != m_lastSelected)
        {
            m_status.clear();
            m_lastSelected = m_selected;
        }

        // Выбор персонажа (в режиме Setup выбор делается списком на экране Characters)
        if (m_mode == Mode::Play)
        {
            const RosterEntry &current = roster.at(static_cast<std::size_t>(m_selected));
            const std::string preview = std::string("[") + tr(toString(current.side)) + "] " +
                                        characterLabel(current.character);
            if (ImGui::BeginCombo(tr("Character"), preview.c_str()))
            {
                for (int i = 0; i < static_cast<int>(roster.size()); ++i)
                {
                    const RosterEntry &e = roster.at(static_cast<std::size_t>(i));
                    const std::string label = std::string("[") + tr(toString(e.side)) + "] " +
                                              characterLabel(e.character);
                    ImGui::PushID(i);
                    if (ImGui::Selectable(label.c_str(), i == m_selected))
                        m_selected = i;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }

        Character &c = roster.at(static_cast<std::size_t>(m_selected)).character;
        ImGui::PushID(m_selected);
        const int maxHpBefore = c.maxHp();

        drawHeader(roster, c);
        ImGui::SeparatorText(tr("Abilities"));
        drawAbilities(c);
        ImGui::SeparatorText(tr("Combat"));
        drawCombatStats(c);
        ImGui::SeparatorText(tr("Health"));
        if (m_mode == Mode::Play)
            drawHealth(c);
        else
            ImGui::Text(tr("Max HP: %d  (d%d per level, CON %+d)"), c.maxHp(), c.hitDieSize(),
                        c.modifier(Ability::Constitution));
        if (m_mode == Mode::Play)
        {
            ImGui::SeparatorText(tr("Conditions"));
            drawConditions(c);
        }
        if (c.isSpellcaster())
        {
            ImGui::SeparatorText(tr("Spellcasting"));
            drawSpells(c);
        }
        ImGui::SeparatorText(tr("Inventory"));
        drawInventory(c);
        drawAddItem(c);

        ImGui::PopID();

        // Подготовка к игре: персонаж остаётся полностью здоровым, если максимум HP вырос.
        if (m_mode == Mode::Setup && c.maxHp() > maxHpBefore)
            c.heal(c.maxHp() - maxHpBefore);

        // Удаление — в самом конце: после него ссылка c недействительна.
        if (m_removeRequested)
        {
            m_removeRequested = false;
            roster.remove(static_cast<std::size_t>(m_selected));
            m_lastSelected = -1;
        }
    }

    void CharacterSheetPanel::drawHeader(Roster &roster, Character &c)
    {
        (void)roster;

        inputText(tr("Name"), c.name);

        int level = c.level();
        if (ImGui::InputInt(tr("Level"), &level))
            c.setLevel(level);

        ImGui::Text(tr("Class: %s   Hit die: d%d"), tr(c.classData().displayName), c.hitDieSize());

        if (wrappedButton(tr("Level up")))
            c.levelUp();
        if (sameLineButton(tr("Remove character")))
            ImGui::OpenPopup(tr("Remove character?"));
        if (confirmRemovePopup(tr("Remove character?"), c.name))
            m_removeRequested = true;
    }

    void CharacterSheetPanel::drawAbilities(Character &c)
    {
        if (!ImGui::BeginTable("abilities", static_cast<int>(kAbilityCount),
                               ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame))
            return;

        for (Ability a : kAllAbilities)
            ImGui::TableSetupColumn(tr(shortName(a)));
        ImGui::TableHeadersRow();

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            ImGui::PushID(static_cast<int>(i));
            int score = c.abilities().score(kAllAbilities[i]);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputInt("##score", &score))
                c.abilities().setScore(kAllAbilities[i], score);
            ImGui::PopID();
        }

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            ImGui::Text(tr("Mod %+d"), c.modifier(kAllAbilities[i]));
        }

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            const Ability a = kAllAbilities[i];
            const bool proficient = c.isProficientInSave(a);
            ImGui::TextColored(proficient ? kGood : kMuted, tr("Save %+d%s"), c.savingThrowBonus(a),
                               proficient ? " *" : "");
        }
        ImGui::EndTable();
        ImGui::TextColored(kMuted, "%s", tr("* proficient saving throw (from class)"));
    }

    void CharacterSheetPanel::drawCombatStats(Character &c)
    {
        if (ImGui::BeginTable("combat", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableSetupColumn(tr("Armor Class"));
            ImGui::TableSetupColumn(tr("Initiative"));
            ImGui::TableSetupColumn(tr("Proficiency"));
            ImGui::TableSetupColumn(tr("Passive Perception"));
            ImGui::TableSetupColumn(tr("Hit die"));
            ImGui::TableSetupColumn(tr("Carrying (lb)"));
            ImGui::TableHeadersRow();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%d", c.armorClass());
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%+d", c.initiativeModifier());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%+d", c.proficiencyBonus());
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%d", c.passivePerception());
            ImGui::TableSetColumnIndex(4);
            ImGui::Text(tr("%dd%d"), c.level(), c.hitDieSize());
            ImGui::TableSetColumnIndex(5);
            ImGui::TextColored(c.isEncumbered() ? kBad : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                               "%.1f / %.0f", c.inventory().totalWeight(), c.carryCapacity());
            ImGui::EndTable();
        }

        const Item *armor = c.inventory().equippedArmor();
        const Item *shield = c.inventory().equippedShield();
        ImGui::TextColored(kMuted, tr("Armor: %s   Shield: %s"),
                           armor ? tr(armor->name.c_str()) : tr("none"),
                           shield ? tr(shield->name.c_str()) : tr("none"));

        int bonus = c.miscArmorClassBonus();
        if (ImGui::InputInt(tr("Misc AC bonus"), &bonus))
            c.setMiscArmorClassBonus(std::clamp(bonus, -10, 10));

        // Пассивная внимательность = 10 + МДР, плюс бонус владения, если владеет Восприятием.
        bool perceptionProficient = c.isProficientInPerception();
        if (ImGui::Checkbox(tr("Proficient in Perception (adds proficiency bonus to Passive Perception)"),
                            &perceptionProficient))
            c.setPerceptionProficient(perceptionProficient);
    }

    void CharacterSheetPanel::drawHealth(Character &c)
    {
        hpBar(c, ImVec2(-FLT_MIN, ImGui::GetFrameHeight() * 1.4f));
        if (c.isDown())
            ImGui::TextColored(kBad, "%s", tr("DOWN - 0 HP"));
        else
            ImGui::Text(tr("HP %d / %d   Temp HP %d"), c.currentHp(), c.maxHp(), c.temporaryHp());

        int hp = c.currentHp();
        if (ImGui::InputInt(tr("Set current HP"), &hp))
            c.setCurrentHp(hp);

        ImGui::InputInt(tr("Amount"), &m_amount);
        m_amount = std::max(0, m_amount);

        char msg[96];
        if (wrappedButton(tr("Damage")))
        {
            const int tempBefore = c.temporaryHp();
            const int lost = c.applyDamage(m_amount);
            const int absorbed = tempBefore - c.temporaryHp();
            if (absorbed > 0)
                std::snprintf(msg, sizeof(msg), tr("Took %d damage (%d absorbed by temp HP)."), lost + absorbed, absorbed);
            else
                std::snprintf(msg, sizeof(msg), tr("Took %d damage."), lost);
            m_status = msg;
        }
        if (sameLineButton(tr("Heal")))
        {
            std::snprintf(msg, sizeof(msg), tr("Healed %d HP."), c.heal(m_amount));
            m_status = msg;
        }
        if (sameLineButton(tr("Grant temp HP")))
        {
            c.grantTemporaryHp(m_amount);
            std::snprintf(msg, sizeof(msg), tr("Temp HP is now %d."), c.temporaryHp());
            m_status = msg;
        }

        if (wrappedButton(tr("Long rest")))
        {
            c.longRest();
            m_status = tr("Long rest: HP and spell slots restored.");
        }
        if (sameLineButton(tr("Short rest")))
        {
            c.shortRest();
            m_status = c.classData().caster == CasterType::Pact ? tr("Short rest: pact slots restored.")
                                                                : tr("Short rest.");
        }
        if (!m_status.empty())
            ImGui::TextColored(kMuted, "%s", m_status.c_str());
    }

    void CharacterSheetPanel::drawConditions(Character &c)
    {
        if (c.conditions().empty())
            ImGui::TextColored(kMuted, "%s", tr("No active conditions."));
        else
            conditionBadges(c);

        if (wrappedButton(tr("Edit conditions")))
            ImGui::OpenPopup("conditions");
        if (ImGui::BeginPopup("conditions"))
        {
            conditionMenu(c);
            ImGui::EndPopup();
        }

        // Собственное состояние (например, "Blessed"), которого нет в каталоге.
        inputText(trId("Custom##condition").c_str(), m_customCondition);
        if (sameLineButton(trId("Add##condition").c_str()))
        {
            const std::size_t first = m_customCondition.find_first_not_of(" \t");
            if (first != std::string::npos)
            {
                const std::size_t last = m_customCondition.find_last_not_of(" \t");
                c.addCondition(m_customCondition.substr(first, last - first + 1));
            }
            m_customCondition.clear();
        }
    }

    void CharacterSheetPanel::drawSpells(Character &c)
    {
        const ClassInfo &info = c.classData();
        const Ability key = info.spellcastingAbility.value_or(Ability::Intelligence);
        ImGui::Text(tr("Spellcasting ability: %s   Save DC: %d   Attack bonus: %+d"), tr(shortName(key)),
                    c.spellSaveDc().value_or(0), c.spellAttackBonus().value_or(0));

        SpellSlots &slots = c.spellSlots();
        if (!slots.hasAny())
        {
            ImGui::TextColored(kMuted, "%s", tr("No spell slots at this level."));
            return;
        }
        if (info.caster == CasterType::Pact)
            ImGui::TextColored(kMuted, "%s", tr("Pact magic: slots return on a short rest."));

        const bool play = m_mode == Mode::Play;
        if (!ImGui::BeginTable("slots", play ? 3 : 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp))
            return;
        ImGui::TableSetupColumn(tr("Spell level"));
        ImGui::TableSetupColumn(play ? tr("Slots") : tr("Slots (max)"));
        if (play)
            ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (int level = 1; level <= SpellSlots::kMaxSpellLevel; ++level)
        {
            if (slots.max(level) == 0)
                continue;
            ImGui::PushID(level);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text(tr("Level %d"), level);
            ImGui::TableSetColumnIndex(1);
            if (!play)
            {
                ImGui::Text("%d", slots.max(level));
                ImGui::PopID();
                continue;
            }
            ImGui::Text("%d / %d", slots.current(level), slots.max(level));
            ImGui::TableSetColumnIndex(2);
            ImGui::BeginDisabled(!slots.hasSlot(level));
            if (wrappedButton(tr("Use"), true))
                slots.use(level);
            ImGui::EndDisabled();
            ImGui::BeginDisabled(slots.current(level) >= slots.max(level));
            if (sameLineButton(tr("Restore"), true))
                slots.restore(level);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    void CharacterSheetPanel::drawInventory(Character &c)
    {
        Inventory &inv = c.inventory();

        int gold = inv.gold();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
        if (ImGui::InputInt(tr("Gold (gp)"), &gold, 1, 10))
            inv.setGold(gold);

        if (inv.empty())
        {
            ImGui::TextColored(kMuted, "%s", tr("Inventory is empty."));
            return;
        }

        enum class Action
        {
            None,
            Equip,
            Unequip,
            Use,
            DropOne,
            DropAll
        };
        Action action = Action::None;
        std::size_t actionIndex = 0;

        if (ImGui::BeginTable("inventory", 6,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn(tr("Item"), ImGuiTableColumnFlags_WidthStretch, 2.f);
            ImGui::TableSetupColumn(tr("Type"));
            ImGui::TableSetupColumn(tr("Qty"));
            ImGui::TableSetupColumn(tr("Weight"));
            ImGui::TableSetupColumn(tr("Details"), ImGuiTableColumnFlags_WidthStretch, 3.f);
            ImGui::TableSetupColumn(tr("Actions"), ImGuiTableColumnFlags_WidthStretch, 3.f);
            ImGui::TableHeadersRow();

            for (std::size_t i = 0; i < inv.size(); ++i)
            {
                const Item &item = inv.items()[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                if (item.equipped)
                    ImGui::TextColored(kGood, tr("%s (equipped)"), tr(item.name.c_str()));
                else
                    ImGui::TextUnformatted(tr(item.name.c_str()));
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(tr(kItemTypeNames[static_cast<int>(item.type)]));
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%d", item.quantity);
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%.1f", item.totalWeight());
                ImGui::TableSetColumnIndex(4);
                ImGui::TextWrapped("%s", describeItem(item).c_str());

                ImGui::TableSetColumnIndex(5);
                bool firstAction = true;
                auto actionButton = [&](const char *lbl) -> bool
                {
                    const bool clicked = firstAction ? wrappedButton(lbl, true) : sameLineButton(lbl, true);
                    firstAction = false;
                    return clicked;
                };
                if (item.isEquippable())
                {
                    if (actionButton(item.equipped ? tr("Unequip") : tr("Equip")))
                    {
                        action = item.equipped ? Action::Unequip : Action::Equip;
                        actionIndex = i;
                    }
                }
                if (m_mode == Mode::Play && item.type == ItemType::Consumable)
                {
                    if (actionButton(tr("Use")))
                    {
                        action = Action::Use;
                        actionIndex = i;
                    }
                }
                if (actionButton(tr("Drop 1")))
                {
                    action = Action::DropOne;
                    actionIndex = i;
                }
                if (item.quantity > 1)
                {
                    if (actionButton(tr("Drop all")))
                    {
                        action = Action::DropAll;
                        actionIndex = i;
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        // Изменения применяются после таблицы, чтобы не менять вектор во время обхода.
        switch (action)
        {
        case Action::Equip:   inv.equip(actionIndex); break;
        case Action::Unequip: inv.unequip(actionIndex); break;
        case Action::Use:     inv.consume(actionIndex); break;
        case Action::DropOne: inv.remove(actionIndex, 1); break;
        case Action::DropAll: inv.remove(actionIndex, inv.items()[actionIndex].quantity); break;
        case Action::None:    break;
        }
    }

    void CharacterSheetPanel::drawAddItem(Character &c)
    {
        if (!ImGui::CollapsingHeader(tr("Add item")))
            return;

        // --- Из каталога ---
        const std::vector<Item> &presets = itemPresets();
        m_presetIndex = std::clamp(m_presetIndex, 0, static_cast<int>(presets.size()) - 1);
        if (ImGui::BeginCombo(tr("Catalog"), tr(presets[static_cast<std::size_t>(m_presetIndex)].name.c_str())))
        {
            for (int i = 0; i < static_cast<int>(presets.size()); ++i)
            {
                ImGui::PushID(i);
                if (ImGui::Selectable(tr(presets[static_cast<std::size_t>(i)].name.c_str()), i == m_presetIndex))
                    m_presetIndex = i;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::InputInt(trId("Quantity##preset").c_str(), &m_presetQuantity);
        m_presetQuantity = std::clamp(m_presetQuantity, 1, 999);
        if (wrappedButton(tr("Add from catalog")))
        {
            Item item = presets[static_cast<std::size_t>(m_presetIndex)];
            item.quantity = m_presetQuantity;
            c.inventory().add(std::move(item));
        }

        // --- Свой предмет ---
        ImGui::SeparatorText(tr("Custom item"));
        inputText(trId("Name##custom").c_str(), m_customName);
        ImGui::Combo(trId("Type##custom").c_str(), &m_customType, trAll(kItemTypeNames).data(), 5);
        ImGui::InputInt(trId("Quantity##custom").c_str(), &m_customQuantity);
        m_customQuantity = std::clamp(m_customQuantity, 1, 999);
        ImGui::InputFloat(tr("Weight (lb, each)"), &m_customWeight, 0.f, 0.f, "%.1f");
        m_customWeight = std::max(0.f, m_customWeight);

        const ItemType type = static_cast<ItemType>(m_customType);
        switch (type)
        {
        case ItemType::Weapon:
            inputText(tr("Damage"), m_customDamage);
            inputText(tr("Damage type"), m_customDamageType);
            ImGui::Checkbox(tr("Finesse"), &m_customFinesse);
            sameLineIfFits(checkboxWidth(tr("Ranged")));
            ImGui::Checkbox(tr("Ranged"), &m_customRanged);
            break;
        case ItemType::Armor:
            ImGui::Combo(tr("Armor category"), &m_customArmorCategory, trAll(kArmorCategoryNames).data(), 3);
            ImGui::InputInt(tr("Base AC"), &m_customBaseAc);
            m_customBaseAc = std::clamp(m_customBaseAc, 0, 30);
            ImGui::InputInt(tr("Strength requirement"), &m_customStrReq);
            m_customStrReq = std::clamp(m_customStrReq, 0, 30);
            ImGui::Checkbox(tr("Stealth disadvantage"), &m_customStealth);
            break;
        case ItemType::Shield:
            ImGui::InputInt(tr("AC bonus"), &m_customShieldBonus);
            m_customShieldBonus = std::clamp(m_customShieldBonus, 0, 10);
            break;
        case ItemType::Consumable:
        case ItemType::Misc:
            inputText(tr("Description"), m_customDescription);
            break;
        }

        ImGui::BeginDisabled(m_customName.empty());
        if (wrappedButton(tr("Add custom item")))
        {
            Item item;
            item.name = m_customName;
            item.type = type;
            item.weight = m_customWeight;
            item.quantity = m_customQuantity;
            switch (type)
            {
            case ItemType::Weapon:
                item.weapon = WeaponStats{m_customDamage, m_customDamageType, m_customFinesse, m_customRanged};
                break;
            case ItemType::Armor:
                item.armor = ArmorStats{static_cast<ArmorCategory>(m_customArmorCategory), m_customBaseAc,
                                        m_customStrReq, m_customStealth};
                break;
            case ItemType::Shield:
                item.shieldBonus = m_customShieldBonus;
                break;
            case ItemType::Consumable:
            case ItemType::Misc:
                item.description = m_customDescription;
                break;
            }
            registerItemPreset(item);
            c.inventory().add(std::move(item));
            m_customName.clear();
        }
        ImGui::EndDisabled();
    }

} // namespace dnd::gui
