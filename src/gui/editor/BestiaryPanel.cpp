#include "gui/editor/BestiaryPanel.hpp"

#include "entities/AbilityScores.hpp"
#include "entities/CharacterClass.hpp"
#include "entities/ItemPresets.hpp"
#include "gui/Widgets.hpp"
#include "gui/editor/EditorOps.hpp"
#include "gui/editor/EditorWidgets.hpp"
#include "scenario/CharacterSerializer.hpp"
#include "utils/ExecutablePath.hpp"
#include "utils/FileDialog.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <vector>
#include "core/Localization.hpp"

using dnd::core::i18n::trId;

using dnd::core::i18n::tr;
using dnd::core::i18n::trAll;

namespace dnd::gui::editor
{
    using namespace dnd::scenario;

    namespace
    {
        const ImVec4 kGood(0.35f, 0.80f, 0.40f, 1.f);
        const ImVec4 kMuted(0.65f, 0.65f, 0.65f, 1.f);
        const char *kItemTypeNames[] = {"Misc", "Weapon", "Armor", "Shield", "Consumable"};
        const char *kArmorCategoryNames[] = {"Light", "Medium", "Heavy"};
    } // namespace

    void BestiaryPanel::drawImportPopup(ScenarioGraph &graph, const entities::Roster *roster)
    {
        if (!ImGui::BeginPopup("import_from_characters"))
            return;

        ImGui::TextDisabled("%s", tr("Current session (Characters screen)"));
        bool anySession = false;
        if (roster)
        {
            for (std::size_t i = 0; i < roster->size(); ++i)
            {
                const entities::Character &ch = roster->at(i).character;
                anySession = true;
                ImGui::PushID(static_cast<int>(i));
                const std::string label = gui::characterLabel(ch);
                if (ImGui::Selectable(label.c_str()))
                {
                    EnemyTemplate enemy;
                    enemy.applyCharacter(ch);
                    enemy.id = makeEnemyId(graph, enemy.name);
                    m_selected = enemy.id;
                    graph.addEnemy(std::move(enemy));
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }
        }
        if (!anySession)
            ImGui::TextColored(kMuted, "%s", tr("No characters in current session."));

        namespace fs = std::filesystem;
        const fs::path charactersDir = utils::userDataDir();
        std::vector<fs::path> files;
        std::error_code ec;
        if (fs::is_directory(charactersDir, ec))
        {
            for (const auto &entry : fs::directory_iterator(charactersDir, ec))
                if (entry.is_regular_file() && entry.path().extension() == ".dndch")
                    files.push_back(entry.path());
            std::sort(files.begin(), files.end());
        }

        if (!files.empty())
        {
            ImGui::Separator();
            ImGui::TextDisabled("%s", tr("Saved files (.dndch)"));
            for (const auto &p : files)
            {
                ImGui::PushID(p.string().c_str());
                if (ImGui::BeginMenu(p.filename().string().c_str()))
                {
                    entities::Roster loaded;
                    if (CharacterSerializer::loadRosterFromFile(p, loaded))
                    {
                        for (std::size_t i = 0; i < loaded.size(); ++i)
                        {
                            const entities::Character &ch = loaded.at(i).character;
                            ImGui::PushID(static_cast<int>(i));
                            if (ImGui::MenuItem(gui::characterLabel(ch).c_str()))
                            {
                                EnemyTemplate enemy;
                                enemy.applyCharacter(ch);
                                enemy.id = makeEnemyId(graph, enemy.name);
                                m_selected = enemy.id;
                                graph.addEnemy(std::move(enemy));
                            }
                            ImGui::PopID();
                        }
                    }
                    else if (auto single = CharacterSerializer::loadFromFile(p))
                    {
                        if (ImGui::MenuItem(gui::characterLabel(*single).c_str()))
                        {
                            EnemyTemplate enemy;
                            enemy.applyCharacter(*single);
                            enemy.id = makeEnemyId(graph, enemy.name);
                            m_selected = enemy.id;
                            graph.addEnemy(std::move(enemy));
                        }
                    }
                    ImGui::EndMenu();
                }
            ImGui::PopID();
        }
        }

        ImGui::Separator();
        if (ImGui::Selectable(tr("Browse .dndch file...")))
        {
            const utils::FileDialogResult picked =
                utils::openFileDialog(utils::kPartyFile, utils::dialogStartDir(fs::u8path(m_importPath)));
            if (picked.path)
            {
                m_importPath = picked.path->u8string();
                entities::Roster loaded;
                if (CharacterSerializer::loadRosterFromFile(*picked.path, loaded) && !loaded.empty())
                {
                    if (loaded.size() == 1)
                    {
                        EnemyTemplate enemy;
                        enemy.applyCharacter(loaded.at(0).character);
                        enemy.id = makeEnemyId(graph, enemy.name);
                        m_selected = enemy.id;
                        graph.addEnemy(std::move(enemy));
                    }
                    else
                    {
                        m_importedRoster = std::move(loaded);
                        m_openFileImportModal = true;
                    }
                }
                else if (auto single = CharacterSerializer::loadFromFile(*picked.path))
                {
                    EnemyTemplate enemy;
                    enemy.applyCharacter(*single);
                    enemy.id = makeEnemyId(graph, enemy.name);
                    m_selected = enemy.id;
                    graph.addEnemy(std::move(enemy));
                }
            }
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    void BestiaryPanel::drawAbilities(EnemyTemplate &enemy)
    {
        if (!ImGui::BeginTable("enemy_abilities", static_cast<int>(entities::kAbilityCount),
                               ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame))
            return;

        for (Ability a : entities::kAllAbilities)
            ImGui::TableSetupColumn(tr(entities::shortName(a)));
        ImGui::TableHeadersRow();

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < entities::kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            ImGui::PushID(static_cast<int>(i));
            const Ability a = entities::kAllAbilities[i];
            int score = enemy.abilities.score(a);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (intField("##score", score, entities::AbilityScores::kMinScore, entities::AbilityScores::kMaxScore, 1))
            {
                enemy.abilities.setScore(a, score);
                enemy.recalculateStats();
            }
            ImGui::PopID();
        }

        const auto &saves = entities::classInfo(enemy.characterClass).savingThrows;
        const int prof = entities::Character::proficiencyBonusForLevel(enemy.level);

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < entities::kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            ImGui::Text(tr("Mod %+d"), enemy.abilities.modifier(entities::kAllAbilities[i]));
        }

        ImGui::TableNextRow();
        for (std::size_t i = 0; i < entities::kAbilityCount; ++i)
        {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            const Ability a = entities::kAllAbilities[i];
            const bool proficient = (saves[0] == a || saves[1] == a);
            const int saveBonus = enemy.abilities.modifier(a) + (proficient ? prof : 0);
            ImGui::TextColored(proficient ? kGood : kMuted, tr("Save %+d%s"), saveBonus, proficient ? " *" : "");
        }
        ImGui::EndTable();
    }

    void BestiaryPanel::drawInventory(EnemyTemplate &enemy)
    {
        entities::Inventory &inv = enemy.inventory;

        int gold = inv.gold();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.f);
        if (intField(tr("Gold (gp)"), gold, 0, 1000000, 1))
            inv.setGold(gold);

        const entities::Item *armor = inv.equippedArmor();
        const entities::Item *shield = inv.equippedShield();
        ImGui::TextColored(kMuted, tr("Armor: %s   Shield: %s"),
                           armor ? tr(armor->name.c_str()) : tr("none"),
                           shield ? tr(shield->name.c_str()) : tr("none"));

        if (!inv.empty())
        {
            enum class Action
            {
                None,
                Equip,
                Unequip,
                DropOne,
                DropAll
            };
            Action action = Action::None;
            std::size_t actionIndex = 0;

            for (std::size_t i = 0; i < inv.size(); ++i)
            {
                const entities::Item &item = inv.items()[i];
                ImGui::PushID(static_cast<int>(i));

                if (item.equipped)
                    ImGui::TextColored(kGood, tr("%s (equipped)"), tr(item.name.c_str()));
                else if (item.quantity > 1)
                    ImGui::Text("%s x%d", tr(item.name.c_str()), item.quantity);
                else
                    ImGui::TextUnformatted(tr(item.name.c_str()));

                const std::string details = entities::describeItem(item);
                if (!details.empty())
                {
                    const std::string det = "(" + details + ")";
                    gui::sameLineIfFits(ImGui::CalcTextSize(det.c_str()).x);
                    ImGui::TextColored(kMuted, "%s", det.c_str());
                }

                if (item.isEquippable())
                {
                    if (gui::sameLineButton(item.equipped ? tr("Unequip") : tr("Equip"), true))
                    {
                        action = item.equipped ? Action::Unequip : Action::Equip;
                        actionIndex = i;
                    }
                }
                if (gui::sameLineButton(tr("Drop 1"), true))
                {
                    action = Action::DropOne;
                    actionIndex = i;
                }
                if (item.quantity > 1)
                {
                    if (gui::sameLineButton(tr("Drop all"), true))
                    {
                        action = Action::DropAll;
                        actionIndex = i;
                    }
                }
                ImGui::PopID();
            }

            switch (action)
            {
            case Action::Equip:
                inv.equip(actionIndex);
                enemy.recalculateStats();
                break;
            case Action::Unequip:
                inv.unequip(actionIndex);
                enemy.recalculateStats();
                break;
            case Action::DropOne:
                inv.remove(actionIndex, 1);
                enemy.recalculateStats();
                break;
            case Action::DropAll:
                inv.remove(actionIndex, inv.items()[actionIndex].quantity);
                enemy.recalculateStats();
                break;
            case Action::None:
                break;
            }
        }
        else
        {
            ImGui::TextColored(kMuted, "%s", tr("Inventory is empty."));
        }

        drawAddItem(enemy);
    }

    void BestiaryPanel::drawAddItem(EnemyTemplate &enemy)
    {
        if (!ImGui::TreeNode(tr("Add item to monster")))
            return;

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
                entities::Item item = selectedPreset;
                item.quantity = m_presetQuantity;
                const std::size_t idx = enemy.inventory.add(std::move(item));
                if (selectedPreset.isEquippable() && idx < enemy.inventory.size())
                {
                    enemy.inventory.equip(idx);
                    enemy.recalculateStats();
                }
            }
        }

        ImGui::SeparatorText(tr("Custom item"));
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
            const bool equippable = item.isEquippable();
            const std::size_t idx = enemy.inventory.add(std::move(item));
            if (equippable && idx < enemy.inventory.size())
            {
                enemy.inventory.equip(idx);
                enemy.recalculateStats();
            }
            m_customName.clear();
        }
        ImGui::EndDisabled();

        ImGui::TreePop();
    }

    std::optional<NodeId> BestiaryPanel::draw(ScenarioGraph &graph,
                                              const NodeId &currentScene,
                                              const entities::Roster *roster)
    {
        std::optional<NodeId> focusRequest;
        ImGui::PushID("bestiary");

        if (gui::wrappedButton(tr("Add monster")))
        {
            EnemyTemplate enemy;
            enemy.name = tr("New monster");
            enemy.id = makeEnemyId(graph, "monster");
            m_selected = enemy.id;
            graph.addEnemy(std::move(enemy));
        }
        if (gui::sameLineButton(tr("From Characters...")))
            ImGui::OpenPopup("import_from_characters");
        char countBuf[64];
        std::snprintf(countBuf, sizeof(countBuf), tr("%d in bestiary"), static_cast<int>(graph.enemies.size()));
        gui::sameLineIfFits(ImGui::CalcTextSize(countBuf).x);
        ImGui::TextDisabled("%s", countBuf);

        drawImportPopup(graph, roster);
        if (m_openFileImportModal)
        {
            ImGui::OpenPopup(tr("Import character"));
            m_openFileImportModal = false;
        }
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(tr("Import character"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(tr("Select a character to add to the bestiary:"));
            ImGui::Separator();
            for (std::size_t i = 0; i < m_importedRoster.size(); ++i)
            {
                const entities::Character &ch = m_importedRoster.at(i).character;
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(gui::characterLabel(ch).c_str()))
                {
                    EnemyTemplate enemy;
                    enemy.applyCharacter(ch);
                    enemy.id = makeEnemyId(graph, enemy.name);
                    m_selected = enemy.id;
                    graph.addEnemy(std::move(enemy));
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }
            if (ImGui::Button(tr("Cancel")))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        // --- список ---
        const float listHeight = ImGui::GetTextLineHeightWithSpacing() * 8.f;
        ImGui::BeginChild("list", ImVec2(0.f, listHeight), true);
        if (graph.enemies.empty())
            ImGui::TextDisabled("%s", tr("No monsters yet."));
        for (const EnemyTemplate &enemy : graph.enemies)
        {
            ImGui::PushID(enemy.id.c_str());
            const std::string text = enemy.name + " - " +
                                     tr(entities::classInfo(enemy.characterClass).displayName) + " " +
                                     std::to_string(enemy.level) + "   " + tr("AC") + " " +
                                     std::to_string(enemy.armorClass) + "  " + tr("HP") + " " +
                                     std::to_string(enemy.maxHp);
            if (ImGui::Selectable(text.c_str(), enemy.id == m_selected))
                m_selected = enemy.id;
            ImGui::PopID();
        }
        ImGui::EndChild();

        // --- редактор выбранного монстра ---
        EnemyTemplate *enemy = graph.findEnemy(m_selected);
        if (!enemy)
        {
            ImGui::TextWrapped("%s", tr("Select a monster to edit it."));
            ImGui::PopID();
            return focusRequest;
        }

        ImGui::SeparatorText(tr("Edit monster"));
        ImGui::TextDisabled(tr("id: %s"), enemy->id.c_str());

        ImGui::TextUnformatted(tr("Name"));
        inputWrappedTextStd("##name", enemy->name, 1, 2);

        // --- класс и уровень (синхронизировано с Characters) ---
        const entities::ClassInfo &clsInfo = entities::classInfo(enemy->characterClass);
        ImGui::TextUnformatted(tr("Class"));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##class", tr(clsInfo.displayName)))
        {
            for (entities::CharacterClass cls : entities::kAllClasses)
            {
                const bool selected = (cls == enemy->characterClass);
                if (ImGui::Selectable(tr(entities::classInfo(cls).displayName), selected))
                {
                    enemy->characterClass = cls;
                    enemy->recalculateStats();
                }
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        ImGui::TextUnformatted(tr("Level"));
        ImGui::SetNextItemWidth(std::min(ImGui::GetFontSize() * 10.f, ImGui::GetContentRegionAvail().x));
        if (intField("##level", enemy->level, entities::Character::kMinLevel, entities::Character::kMaxLevel))
            enemy->recalculateStats();
        if (gui::sameLineButton(tr("Level up")) && enemy->level < entities::Character::kMaxLevel)
        {
            ++enemy->level;
            enemy->recalculateStats();
        }
        ImGui::TextColored(kMuted, tr("Hit die: d%d   Proficiency: %+d"),
                           entities::classInfo(enemy->characterClass).hitDie,
                           entities::Character::proficiencyBonusForLevel(enemy->level));

        // --- боевые показатели ---
        ImGui::TextUnformatted(tr("Armor Class (AC)"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
        intField("##ac", enemy->armorClass, 1, 40);

        ImGui::TextUnformatted(tr("Max HP"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
        if (intField("##maxhp", enemy->maxHp, 1, 9999))
            enemy->currentHp = std::min(enemy->currentHp, enemy->maxHp);

        ImGui::TextUnformatted(tr("Current HP"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
        intField("##hp", enemy->currentHp, 0, enemy->maxHp);

        ImGui::TextUnformatted(tr("Initiative bonus"));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
        intField("##init", enemy->initiativeBonus, -10, 20);

        if (gui::wrappedButton(tr("Recalculate AC / HP / Init from class & gear"), true))
            enemy->recalculateStats();

        if (ImGui::CollapsingHeader(tr("Abilities")))
            drawAbilities(*enemy);

        if (ImGui::CollapsingHeader(tr("Inventory & Equipment")))
            drawInventory(*enemy);

        // --- привязка к сценам ---
        ImGui::SeparatorText(tr("Used in scenes"));
        const std::string enemyId = enemy->id;
        bool any = false;
        for (const NodeId &id : graph.order())
        {
            const Node &node = graph.at(id);
            if (std::find(node.enemyIds.begin(), node.enemyIds.end(), enemyId) == node.enemyIds.end())
                continue;
            any = true;
            ImGui::PushID(id.c_str());
            if (ImGui::SmallButton(tr("Show")))
                focusRequest = id;
            ImGui::SameLine();
            ImGui::TextUnformatted(node.title.empty() ? id.c_str() : node.title.c_str());
            ImGui::PopID();
        }
        if (!any)
            ImGui::TextDisabled("%s", tr("Not attached to any scene."));

        if (!currentScene.empty() && graph.contains(currentScene))
        {
            const Node &scene = graph.at(currentScene);
            const bool attached = std::find(scene.enemyIds.begin(), scene.enemyIds.end(), enemyId) !=
                                  scene.enemyIds.end();
            const std::string sceneName = scene.title.empty() ? currentScene : scene.title;
            if (attached)
            {
                if (gui::wrappedButton((std::string(tr("Detach from \"")) + sceneName + "\"").c_str()))
                    detachEnemy(graph, currentScene, enemyId);
            }
            else if (gui::wrappedButton((std::string(tr("Attach to \"")) + sceneName + "\"").c_str()))
            {
                attachEnemy(graph, currentScene, enemyId);
            }
        }
        else
        {
            ImGui::TextDisabled("%s", tr("Select a scene on the map to attach this monster to it."));
        }

        // --- удаление ---
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.2f, 0.2f, 1.f));
        const std::string removePopup = dnd::core::i18n::trId("Remove monster##confirm_remove");
        if (gui::wrappedButton(tr("Remove monster...")))
            ImGui::OpenPopup(removePopup.c_str());
        ImGui::PopStyleColor(2);

        const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(removePopup.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const std::size_t uses = enemyUsageCount(graph, enemyId);
            ImGui::Text(tr("Remove \"%s\" from the bestiary?"), enemy->name.c_str());
            if (uses > 0)
                ImGui::Text(tr("It will also be detached from %d scene(s)."), static_cast<int>(uses));
            ImGui::Separator();
            if (ImGui::Button(tr("Remove")))
            {
                removeEnemyEverywhere(graph, enemyId);
                m_selected.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("Cancel")))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        ImGui::PopID();
        return focusRequest;
    }

} // namespace dnd::gui::editor
