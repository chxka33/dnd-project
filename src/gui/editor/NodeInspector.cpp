#include "gui/editor/NodeInspector.hpp"

#include "entities/AbilityScores.hpp"
#include "entities/CharacterClass.hpp"
#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"
#include "gui/editor/EditorOps.hpp"
#include "gui/editor/EditorWidgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <string>
#include "core/Localization.hpp"

using dnd::core::i18n::trId;

using dnd::core::i18n::tr;
using dnd::core::i18n::trAll;

namespace dnd::gui::editor
{
    using namespace dnd::scenario;

    namespace
    {
        constexpr std::array<int, 7> kDice = {4, 6, 8, 10, 12, 20, 100};
        const char *kItemTypeNames[] = {"Misc", "Weapon", "Armor", "Shield", "Consumable"};
        const char *kArmorCategoryNames[] = {"Light", "Medium", "Heavy"};

        void label(const char *text)
        {
            ImGui::TextUnformatted(text);
        }

        void addOrStackLootItem(Loot &loot, const std::string &name, int quantity)
        {
            if (name.empty() || quantity <= 0)
                return;
            for (LootItem &existing : loot.items)
            {
                if (existing.name == name)
                {
                    existing.quantity += quantity;
                    return;
                }
            }
            loot.items.push_back({name, quantity});
        }
    } // namespace

    bool NodeInspector::draw(ScenarioGraph &graph, Node &node)
    {
        bool deleteRequested = false;
        ImGui::PushID(node.id().c_str());

        // --- шапка ---
        ImGui::TextColored(nodeTypeColorVec(node.type()), "%s", nodeTypeLabel(node.type()));
        const std::string idLabel = std::string(tr("id: ")) + node.id();
        gui::sameLineIfFits(ImGui::CalcTextSize(idLabel.c_str()).x);
        ImGui::TextDisabled("%s", idLabel.c_str());
        if (graph.startId() == node.id())
        {
            const char *startTag = tr("[START]");
            gui::sameLineIfFits(ImGui::CalcTextSize(startTag).x);
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.f), "%s", startTag);
        }
        else
        {
            if (gui::sameLineButton(tr("Set as start"), true))
                graph.setStart(node.id());
        }
        ImGui::Spacing();

        // --- основные тексты ---
        label(tr("Title"));
        inputWrappedTextStd("##title", node.title, 1, 3);

        label(tr("Summary (shown on the map)"));
        inputMultilineStd("##summary", node.summary, 3);

        label(tr("Situation (what is happening in this scene)"));
        inputMultilineStd("##situation", node.situation, 8);

        // --- переходы (зависят от типа узла) ---
        if (ImGui::CollapsingHeader(tr("Transitions"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            switch (node.type())
            {
            case NodeType::Story:
                drawStoryTransitions(graph, static_cast<StoryNode &>(node));
                break;
            case NodeType::Choice:
                drawChoiceTransitions(graph, static_cast<ChoiceNode &>(node));
                break;
            case NodeType::Random:
                drawRandomTable(graph, static_cast<RandomNode &>(node));
                break;
            }
        }

        if (ImGui::CollapsingHeader(tr("Challenge"), ImGuiTreeNodeFlags_DefaultOpen))
            drawChallenge(node);
        if (ImGui::CollapsingHeader(tr("Loot"), ImGuiTreeNodeFlags_DefaultOpen))
            drawLoot(node);
        if (ImGui::CollapsingHeader(tr("Monsters in this scene"), ImGuiTreeNodeFlags_DefaultOpen))
            drawEnemies(graph, node);

        // --- удаление ---
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.2f, 0.2f, 1.f));
        if (gui::wrappedButton(tr("Delete scene...")))
            deleteRequested = true;
        ImGui::PopStyleColor(2);

        ImGui::PopID();
        return deleteRequested;
    }

    // ------------------------------------------------------------------ испытание

    void NodeInspector::drawChallenge(Node &node)
    {
        bool has = node.check.has_value();
        if (ImGui::Checkbox(tr("This scene has a skill check / saving throw"), &has))
        {
            if (has)
                node.check = CheckDefinition{};
            else
                node.check.reset();
        }
        if (!node.check)
            return;

        CheckDefinition &check = *node.check;

        int type = check.type == CheckType::SavingThrow ? 1 : 0;
        if (ImGui::RadioButton(tr("Skill check"), &type, 0))
            check.type = CheckType::SkillCheck;
        gui::sameLineIfFits(gui::radioButtonWidth(tr("Saving throw")));
        if (ImGui::RadioButton(tr("Saving throw"), &type, 1))
            check.type = CheckType::SavingThrow;

        label(tr("Ability"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##ability", tr(entities::fullName(check.ability))))
        {
            for (Ability ab : entities::kAllAbilities)
            {
                const bool selected = ab == check.ability;
                if (ImGui::Selectable(tr(entities::fullName(ab)), selected))
                    check.ability = ab;
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        if (check.type == CheckType::SkillCheck)
        {
            label(tr("Skill (optional, e.g. Stealth)"));
            inputWrappedTextStd("##skill", check.skill, 1, 2);
        }

        label(tr("Difficulty Class (DC)"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::SliderInt("##dc", &check.dc, 1, 30);
    }

    // ------------------------------------------------------------------ награды

    void NodeInspector::drawLoot(Node &node)
    {
        bool has = node.loot.has_value();
        if (ImGui::Checkbox(tr("This scene gives a reward"), &has))
        {
            if (has)
                node.loot = Loot{};
            else
                node.loot.reset();
        }
        if (!node.loot)
            return;

        Loot &loot = *node.loot;

        label(tr("Gold"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.f);
        intField("##gold", loot.gold, 0, 1000000, 1);

        label(tr("Items"));
        int removeIndex = -1;
        for (std::size_t i = 0; i < loot.items.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            LootItem &item = loot.items[i];
            const float avail = ImGui::GetContentRegionAvail().x;
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float xWidth = gui::buttonWidth("x");
            const float qtyWidth = std::min(ImGui::GetFontSize() * 7.5f, std::max(ImGui::GetFontSize() * 4.5f, avail * 0.34f));
            const float nameWidth = avail - qtyWidth - xWidth - spacing * 2.f;
            if (nameWidth >= ImGui::GetFontSize() * 6.f)
            {
                ImGui::SetNextItemWidth(nameWidth);
                inputTextStd("##name", item.name);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(qtyWidth);
                intField("##qty", item.quantity, 1, 9999, 1);
                ImGui::SameLine();
                if (ImGui::SmallButton("x"))
                    removeIndex = static_cast<int>(i);
            }
            else
            {
                inputWrappedTextStd("##name", item.name, 1, 2);
                ImGui::SetNextItemWidth(std::max(40.f, avail - xWidth - spacing));
                intField("##qty", item.quantity, 1, 9999, 1);
                if (gui::sameLineButton("x", true))
                    removeIndex = static_cast<int>(i);
            }

            const entities::Item resolved = entities::itemFromName(item.name, item.quantity);
            const std::string details = entities::describeItem(resolved);
            ImGui::TextDisabled("  [%s]%s%s", tr(kItemTypeNames[static_cast<int>(resolved.type)]),
                                details.empty() ? "" : " ", details.c_str());
            ImGui::PopID();
        }
        if (removeIndex >= 0)
            loot.items.erase(loot.items.begin() + removeIndex);

        // --- Добавление из общего каталога (SRD + предметы из Characters) ---
        ImGui::SeparatorText(tr("Add from catalog"));
        const std::vector<entities::Item> &presets = entities::itemPresets();
        if (!presets.empty())
        {
            m_presetIndex = std::clamp(m_presetIndex, 0, static_cast<int>(presets.size()) - 1);
            const entities::Item &selectedPreset = presets[static_cast<std::size_t>(m_presetIndex)];
            if (ImGui::BeginCombo(tr("Catalog"), tr(selectedPreset.name.c_str())))
            {
                for (int i = 0; i < static_cast<int>(presets.size()); ++i)
                {
                    const entities::Item &p = presets[static_cast<std::size_t>(i)];
                    const std::string desc = entities::describeItem(p);
                    const std::string entryLabel = desc.empty() ? std::string(tr(p.name.c_str())) : std::string(tr(p.name.c_str())) + "  (" + desc + ")";
                    ImGui::PushID(i);
                    if (ImGui::Selectable(entryLabel.c_str(), i == m_presetIndex))
                        m_presetIndex = i;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            intField(trId("Quantity##preset").c_str(), m_presetQuantity, 1, 999, 1);
            if (gui::wrappedButton(tr("Add from catalog")))
            {
                addOrStackLootItem(loot, presets[static_cast<std::size_t>(m_presetIndex)].name, m_presetQuantity);
            }
        }

        // --- Свой предмет (синхронизируется с каталогом Characters) ---
        if (ImGui::TreeNode(tr("Custom item")))
        {
            inputTextStd(trId("Name##custom").c_str(), m_customName);
            ImGui::Combo(trId("Type##custom").c_str(), &m_customType, trAll(kItemTypeNames).data(), 5);
            intField(trId("Quantity##custom").c_str(), m_customQuantity, 1, 999, 1);
            ImGui::InputFloat(tr("Weight (lb, each)"), &m_customWeight, 0.f, 0.f, "%.1f");
            m_customWeight = std::max(0.f, m_customWeight);

            const entities::ItemType type = static_cast<entities::ItemType>(m_customType);
            switch (type)
            {
            case entities::ItemType::Weapon:
                inputTextStd(tr("Damage"), m_customDamage);
                inputTextStd(tr("Damage type"), m_customDamageType);
                ImGui::Checkbox(tr("Finesse"), &m_customFinesse);
                gui::sameLineIfFits(gui::checkboxWidth(tr("Ranged")));
                ImGui::Checkbox(tr("Ranged"), &m_customRanged);
                break;
            case entities::ItemType::Armor:
                ImGui::Combo(tr("Armor category"), &m_customArmorCategory, trAll(kArmorCategoryNames).data(), 3);
                intField(tr("Base AC"), m_customBaseAc, 0, 30, 1);
                intField(tr("Strength requirement"), m_customStrReq, 0, 30, 1);
                ImGui::Checkbox(tr("Stealth disadvantage"), &m_customStealth);
                break;
            case entities::ItemType::Shield:
                intField(tr("AC bonus"), m_customShieldBonus, 0, 10, 1);
                break;
            case entities::ItemType::Consumable:
            case entities::ItemType::Misc:
                inputWrappedTextStd(tr("Description"), m_customDescription, 1, 3);
                break;
            }

            ImGui::BeginDisabled(m_customName.empty());
            if (gui::wrappedButton(tr("Add custom item")))
            {
                entities::Item item;
                item.name = m_customName;
                item.type = type;
                item.weight = m_customWeight;
                item.quantity = m_customQuantity;
                switch (type)
                {
                case entities::ItemType::Weapon:
                    item.weapon = entities::WeaponStats{m_customDamage, m_customDamageType,
                                                        m_customFinesse, m_customRanged};
                    break;
                case entities::ItemType::Armor:
                    item.armor = entities::ArmorStats{static_cast<entities::ArmorCategory>(m_customArmorCategory),
                                                      m_customBaseAc, m_customStrReq, m_customStealth};
                    break;
                case entities::ItemType::Shield:
                    item.shieldBonus = m_customShieldBonus;
                    break;
                case entities::ItemType::Consumable:
                case entities::ItemType::Misc:
                    item.description = m_customDescription;
                    break;
                }
                entities::registerItemPreset(item);
                addOrStackLootItem(loot, item.name, m_customQuantity);
                m_customName.clear();
            }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
    }

    // ------------------------------------------------------------------ переходы

    void NodeInspector::drawStoryTransitions(ScenarioGraph &graph, StoryNode &node)
    {
        label(tr("Next scene"));
        NodeId next = node.next();
        if (nodeCombo("##next", graph, next, node.id()))
            node.setNext(next);
        if (node.isEnding())
            ImGui::TextDisabled("%s", tr("No next scene: the story ends here."));
    }

    void NodeInspector::drawChoiceTransitions(ScenarioGraph &graph, ChoiceNode &node)
    {
        auto &choices = node.choices();
        int removeIndex = -1;
        for (std::size_t i = 0; i < choices.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();
            ImGui::Text(tr("Option %d"), static_cast<int>(i) + 1);
            if (gui::sameLineButton(tr("Remove"), true))
                removeIndex = static_cast<int>(i);

            label(tr("Text"));
            inputWrappedTextStd("##label", choices[i].label, 1, 4);
            label(tr("Leads to"));
            nodeCombo("##target", graph, choices[i].target, node.id());
            ImGui::PopID();
        }
        if (removeIndex >= 0)
            node.removeChoice(static_cast<std::size_t>(removeIndex));

        if (choices.empty())
            ImGui::TextDisabled("%s", tr("A fork needs at least one option."));
        if (gui::wrappedButton(tr("Add option")))
            node.addChoice(tr("New choice"));
    }

    void NodeInspector::drawRandomTable(ScenarioGraph &graph, RandomNode &node)
    {
        // --- кость ---
        label(tr("Die"));
        const std::string preview = "d" + std::to_string(node.diceSides());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.f);
        if (ImGui::BeginCombo("##die", preview.c_str()))
        {
            for (int sides : kDice)
            {
                const std::string name = "d" + std::to_string(sides);
                if (ImGui::Selectable(name.c_str(), sides == node.diceSides()))
                    node.setDiceSides(sides);
            }
            ImGui::EndCombo();
        }

        // --- строки таблицы ---
        const int sides = node.diceSides();
        auto &entries = node.entries();
        int removeIndex = -1;
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            RollTableEntry &entry = entries[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();

            const float numWidth = std::min(ImGui::GetFontSize() * 6.5f,
                                            std::max(ImGui::GetFontSize() * 4.5f, ImGui::GetContentRegionAvail().x * 0.28f));
            ImGui::TextUnformatted(tr("Roll"));
            gui::sameLineIfFits(numWidth);
            ImGui::SetNextItemWidth(numWidth);
            intField("##min", entry.minRoll, 1, sides, 1);
            gui::sameLineIfFits(ImGui::CalcTextSize(tr("to")).x);
            ImGui::TextUnformatted(tr("to"));
            gui::sameLineIfFits(numWidth);
            ImGui::SetNextItemWidth(numWidth);
            intField("##max", entry.maxRoll, 1, sides, 1);
            if (entry.maxRoll < entry.minRoll && !ImGui::IsItemActive())
                entry.maxRoll = entry.minRoll;
            if (gui::sameLineButton(tr("Remove"), true))
                removeIndex = static_cast<int>(i);

            label(tr("Outcome"));
            inputWrappedTextStd("##label", entry.label, 1, 4);
            label(tr("Leads to"));
            nodeCombo("##target", graph, entry.target, node.id());
            ImGui::PopID();
        }
        if (removeIndex >= 0)
            node.removeEntry(static_cast<std::size_t>(removeIndex));

        if (gui::wrappedButton(tr("Add row")))
        {
            const int roll = nextFreeRoll(node);
            node.addEntry(roll, roll, tr("New outcome"), {});
        }

        // --- покрытие кубика ---
        const RollCoverage coverage = rollCoverage(node);
        ImGui::Text(tr("Table covers %d of %d values"), coverage.covered, sides);
        if (coverage.overlapping > 0)
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.3f, 1.f),
                               tr("%d values are in several rows (the first row wins)."), coverage.overlapping);

        // --- запасной переход ---
        ImGui::Separator();
        label(tr("If no row matches, go to"));
        NodeId fallback = node.fallbackTarget();
        if (nodeCombo("##fallback", graph, fallback, node.id()))
            node.setFallbackTarget(fallback);
    }

    // ------------------------------------------------------------------ монстры

    void NodeInspector::drawEnemies(ScenarioGraph &graph, Node &node)
    {
        if (graph.enemies.empty())
        {
            ImGui::TextWrapped("%s", tr("The bestiary is empty. Add monsters on the Bestiary tab first."));
            return;
        }

        std::string detach;
        for (const std::string &enemyId : node.enemyIds)
        {
            ImGui::PushID(enemyId.c_str());
            if (const EnemyTemplate *enemy = graph.findEnemy(enemyId))
                ImGui::TextWrapped(tr("%s - %s %d  (AC %d, HP %d, init %+d)"), enemy->name.c_str(),
                                   tr(entities::classInfo(enemy->characterClass).displayName), enemy->level,
                                   enemy->armorClass, enemy->maxHp, enemy->initiativeBonus);
            else
                ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), tr("Unknown monster: %s"), enemyId.c_str());
            if (gui::sameLineButton(tr("Detach"), true))
                detach = enemyId;
            ImGui::PopID();
        }
        if (!detach.empty())
            detachEnemy(graph, node.id(), detach);

        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##attach", tr("Attach a monster...")))
        {
            for (const EnemyTemplate &enemy : graph.enemies)
            {
                const bool already = std::find(node.enemyIds.begin(), node.enemyIds.end(), enemy.id) !=
                                     node.enemyIds.end();
                if (already)
                    continue;
                ImGui::PushID(enemy.id.c_str());
                const std::string entryLabel = enemy.name + " - " +
                                               tr(entities::classInfo(enemy.characterClass).displayName) + " " +
                                               std::to_string(enemy.level);
                if (ImGui::Selectable(entryLabel.c_str()))
                    attachEnemy(graph, node.id(), enemy.id);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
    }

} // namespace dnd::gui::editor
