#include "scenario/ScenarioSerializer.hpp"

#include "core/Localization.hpp"
#include "entities/ItemPresets.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>

namespace dnd::scenario
{

    namespace
    {

        nlohmann::json serializePosition(const EditorPosition &pos)
        {
            return {
                {"x", pos.x},
                {"y", pos.y}};
        }

        EditorPosition deserializePosition(const nlohmann::json &j)
        {
            EditorPosition pos;
            if (j.is_object())
            {
                if (j.contains("x") && j["x"].is_number())
                    pos.x = j["x"].get<float>();
                if (j.contains("y") && j["y"].is_number())
                    pos.y = j["y"].get<float>();
            }
            return pos;
        }

        nlohmann::json serializeMedia(const NodeMedia &media)
        {
            return {
                {"map", media.mapPath},
                {"art", media.artPath}};
        }

        NodeMedia deserializeMedia(const nlohmann::json &j)
        {
            NodeMedia media;
            if (j.is_object())
            {
                if (j.contains("map") && j["map"].is_string())
                    media.mapPath = j["map"].get<std::string>();
                if (j.contains("art") && j["art"].is_string())
                    media.artPath = j["art"].get<std::string>();
            }
            return media;
        }

        nlohmann::json serializeCheck(const CheckDefinition &check)
        {
            return {
                {"type", toString(check.type)},
                {"ability", toString(check.ability)},
                {"dc", check.dc},
                {"skill", check.skill}};
        }

        CheckDefinition deserializeCheck(const nlohmann::json &j)
        {
            CheckDefinition check;
            if (j.is_object())
            {
                if (j.contains("type") && j["type"].is_string())
                {
                    if (auto t = checkTypeFromString(j["type"].get<std::string>()))
                        check.type = *t;
                }
                if (j.contains("ability") && j["ability"].is_string())
                {
                    if (auto ab = abilityFromString(j["ability"].get<std::string>()))
                        check.ability = *ab;
                }
                if (j.contains("dc") && j["dc"].is_number_integer())
                    check.dc = j["dc"].get<int>();
                if (j.contains("skill") && j["skill"].is_string())
                    check.skill = j["skill"].get<std::string>();
            }
            return check;
        }

        nlohmann::json serializeWeapon(const entities::WeaponStats &w)
        {
            return {
                {"damage", w.damage},
                {"damageType", w.damageType},
                {"finesse", w.finesse},
                {"ranged", w.ranged}};
        }

        entities::WeaponStats deserializeWeapon(const nlohmann::json &j)
        {
            entities::WeaponStats w;
            if (j.is_object())
            {
                w.damage = j.value("damage", "1d6");
                w.damageType = j.value("damageType", "");
                w.finesse = j.value("finesse", false);
                w.ranged = j.value("ranged", false);
            }
            return w;
        }

        nlohmann::json serializeArmor(const entities::ArmorStats &a)
        {
            return {
                {"category", entities::toString(a.category)},
                {"baseAc", a.baseAc},
                {"strengthRequirement", a.strengthRequirement},
                {"stealthDisadvantage", a.stealthDisadvantage}};
        }

        entities::ArmorStats deserializeArmor(const nlohmann::json &j)
        {
            entities::ArmorStats a;
            if (j.is_object())
            {
                if (j.contains("category") && j["category"].is_string())
                {
                    if (auto cat = entities::armorCategoryFromString(j["category"].get<std::string>()))
                        a.category = *cat;
                }
                a.baseAc = j.value("baseAc", 10);
                a.strengthRequirement = j.value("strengthRequirement", 0);
                a.stealthDisadvantage = j.value("stealthDisadvantage", false);
            }
            return a;
        }

        nlohmann::json serializeItem(const entities::Item &item)
        {
            nlohmann::json j;
            j["name"] = item.name;
            j["type"] = entities::toString(item.type);
            j["description"] = item.description;
            j["weight"] = item.weight;
            j["quantity"] = item.quantity;
            j["equipped"] = item.equipped;
            j["shieldBonus"] = item.shieldBonus;

            if (item.weapon)
                j["weapon"] = serializeWeapon(*item.weapon);
            if (item.armor)
                j["armor"] = serializeArmor(*item.armor);

            return j;
        }

        entities::Item deserializeItem(const nlohmann::json &j)
        {
            entities::Item item;
            if (j.is_object())
            {
                item.name = j.value("name", "");
                if (j.contains("type") && j["type"].is_string())
                {
                    if (auto t = entities::itemTypeFromString(j["type"].get<std::string>()))
                        item.type = *t;
                }
                item.description = j.value("description", "");
                item.weight = j.value("weight", 0.0);
                item.quantity = j.value("quantity", 1);
                item.equipped = j.value("equipped", false);
                item.shieldBonus = j.value("shieldBonus", 0);

                if (j.contains("weapon") && j["weapon"].is_object())
                    item.weapon = deserializeWeapon(j["weapon"]);
                if (j.contains("armor") && j["armor"].is_object())
                    item.armor = deserializeArmor(j["armor"]);
            }
            return item;
        }

        nlohmann::json serializeAbilities(const entities::AbilityScores &a)
        {
            return {
                {"strength", a.score(Ability::Strength)},
                {"dexterity", a.score(Ability::Dexterity)},
                {"constitution", a.score(Ability::Constitution)},
                {"intelligence", a.score(Ability::Intelligence)},
                {"wisdom", a.score(Ability::Wisdom)},
                {"charisma", a.score(Ability::Charisma)}};
        }

        entities::AbilityScores deserializeAbilities(const nlohmann::json &j)
        {
            entities::AbilityScores a;
            if (j.is_object())
            {
                a.setScore(Ability::Strength, j.value("strength", 10));
                a.setScore(Ability::Dexterity, j.value("dexterity", 10));
                a.setScore(Ability::Constitution, j.value("constitution", 10));
                a.setScore(Ability::Intelligence, j.value("intelligence", 10));
                a.setScore(Ability::Wisdom, j.value("wisdom", 10));
                a.setScore(Ability::Charisma, j.value("charisma", 10));
            }
            return a;
        }

        nlohmann::json serializeLoot(const Loot &loot)
        {
            nlohmann::json j;
            j["gold"] = loot.gold;
            nlohmann::json itemsArr = nlohmann::json::array();
            for (const auto &item : loot.items)
            {
                nlohmann::json entry = {
                    {"name", item.name},
                    {"quantity", item.quantity}};
                const entities::Item full = entities::itemFromName(item.name, item.quantity);
                if (full.type != entities::ItemType::Misc || full.weight > 0.0 || !full.description.empty())
                    entry["item"] = serializeItem(full);
                itemsArr.push_back(std::move(entry));
            }
            j["items"] = itemsArr;
            return j;
        }

        Loot deserializeLoot(const nlohmann::json &j)
        {
            Loot loot;
            if (j.is_object())
            {
                if (j.contains("gold") && j["gold"].is_number_integer())
                    loot.gold = j["gold"].get<int>();
                if (j.contains("items") && j["items"].is_array())
                {
                    for (const auto &itemJ : j["items"])
                    {
                        if (itemJ.is_object())
                        {
                            LootItem item;
                            item.name = itemJ.value("name", "");
                            item.quantity = itemJ.value("quantity", 1);
                            if (itemJ.contains("item") && itemJ["item"].is_object())
                            {
                                entities::Item preset = deserializeItem(itemJ["item"]);
                                if (preset.name.empty())
                                    preset.name = item.name;
                                if (!preset.name.empty())
                                    entities::registerItemPreset(std::move(preset));
                            }
                            loot.items.push_back(std::move(item));
                        }
                    }
                }
            }
            return loot;
        }

        nlohmann::json serializeEnemyTemplate(const EnemyTemplate &e)
        {
            nlohmann::json invArr = nlohmann::json::array();
            for (const auto &item : e.inventory.items())
                invArr.push_back(serializeItem(item));

            return {
                {"id", e.id},
                {"name", e.name},
                {"ac", e.armorClass},
                {"maxHp", e.maxHp},
                {"currentHp", e.currentHp},
                {"initiativeBonus", e.initiativeBonus},
                {"class", entities::toString(e.characterClass)},
                {"level", e.level},
                {"abilities", serializeAbilities(e.abilities)},
                {"gold", e.inventory.gold()},
                {"inventory", std::move(invArr)}};
        }

        EnemyTemplate deserializeEnemyTemplate(const nlohmann::json &j)
        {
            EnemyTemplate e;
            if (j.is_object())
            {
                e.id = j.value("id", "");
                e.name = j.value("name", "");
                e.armorClass = j.value("ac", 10);
                e.maxHp = j.value("maxHp", 10);
                e.currentHp = j.value("currentHp", e.maxHp);
                e.initiativeBonus = j.value("initiativeBonus", 0);

                if (j.contains("class") && j["class"].is_string())
                {
                    if (auto cls = entities::characterClassFromString(j["class"].get<std::string>()))
                        e.characterClass = *cls;
                }
                if (j.contains("level") && j["level"].is_number_integer())
                {
                    e.level = std::clamp(j["level"].get<int>(),
                                         entities::Character::kMinLevel,
                                         entities::Character::kMaxLevel);
                }
                if (j.contains("abilities") && j["abilities"].is_object())
                    e.abilities = deserializeAbilities(j["abilities"]);
                if (j.contains("gold") && j["gold"].is_number_integer())
                    e.inventory.setGold(j["gold"].get<int>());
                if (j.contains("inventory") && j["inventory"].is_array())
                {
                    for (const auto &itemJ : j["inventory"])
                    {
                        entities::Item item = deserializeItem(itemJ);
                        if (!item.name.empty())
                        {
                            entities::registerItemPreset(item);
                            const bool wasEquipped = item.equipped;
                            item.equipped = false;
                            const auto idx = e.inventory.add(item);
                            if (wasEquipped && idx < e.inventory.size())
                                e.inventory.equip(idx);
                        }
                    }
                }
            }
            return e;
        }

        nlohmann::json serializeNode(const Node &node)
        {
            nlohmann::json j;
            j["id"] = node.id();
            j["type"] = toString(node.type());
            j["title"] = node.title;
            j["summary"] = node.summary;
            j["situation"] = node.situation;
            j["position"] = serializePosition(node.position);
            j["media"] = serializeMedia(node.media);

            if (node.check)
            {
                j["check"] = serializeCheck(*node.check);
                j["skillCheck"] = serializeCheck(*node.check); // обратная совместимость
            }
            else
            {
                j["check"] = nullptr;
                j["skillCheck"] = nullptr;
            }

            if (node.loot)
                j["loot"] = serializeLoot(*node.loot);

            if (!node.enemyIds.empty())
                j["enemyIds"] = node.enemyIds;

            if (const auto *story = dynamic_cast<const StoryNode *>(&node))
            {
                j["next"] = story->next();
            }
            else if (const auto *choice = dynamic_cast<const ChoiceNode *>(&node))
            {
                nlohmann::json choicesArr = nlohmann::json::array();
                for (const auto &c : choice->choices())
                {
                    choicesArr.push_back({{"label", c.label},
                                          {"target", c.target}});
                }
                j["choices"] = choicesArr;
            }
            else if (const auto *random = dynamic_cast<const RandomNode *>(&node))
            {
                j["diceSides"] = random->diceSides();
                nlohmann::json entriesArr = nlohmann::json::array();
                for (const auto &entry : random->entries())
                {
                    entriesArr.push_back({
                        {"minRoll", entry.minRoll},
                        {"maxRoll", entry.maxRoll},
                        {"label", entry.label},
                        {"target", entry.target}});
                }
                j["entries"] = entriesArr;

                // Для обратной совместимости с версией 1
                j["chance"] = random->chancePercent();
                j["encounter"] = random->encounterTarget();
                j["fallback"] = random->fallbackTarget();
            }

            return j;
        }

    } // namespace

    nlohmann::json ScenarioSerializer::toJson(const ScenarioGraph &graph)
    {
        nlohmann::json root;
        root["formatVersion"] = kCurrentFormatVersion;
        root["title"] = graph.title;
        root["description"] = graph.description;
        root["startNode"] = graph.startId();

        // Бестиарий кампании
        nlohmann::json enemiesArr = nlohmann::json::array();
        for (const auto &enemy : graph.enemies)
        {
            enemiesArr.push_back(serializeEnemyTemplate(enemy));
        }
        root["enemies"] = enemiesArr;

        // Узлы сюжета
        nlohmann::json nodesArr = nlohmann::json::array();
        for (const NodeId &id : graph.order())
        {
            if (const Node *node = graph.find(id))
                nodesArr.push_back(serializeNode(*node));
        }
        root["nodes"] = nodesArr;

        return root;
    }

    std::unique_ptr<ScenarioGraph> ScenarioSerializer::fromJson(const nlohmann::json &j, std::string *outError)
    {
        try
        {
            if (!j.is_object())
            {
                if (outError)
                    *outError = core::i18n::tr("Root JSON element must be an object.");
                return nullptr;
            }

            if (!j.contains("formatVersion") || !j["formatVersion"].is_number_integer())
            {
                if (outError)
                    *outError = core::i18n::tr("Missing or invalid 'formatVersion' field.");
                return nullptr;
            }

            const int version = j["formatVersion"].get<int>();
            if (version > kCurrentFormatVersion || version < 1)
            {
                if (outError)
                    *outError = std::string(core::i18n::tr("Unsupported formatVersion: ")) + std::to_string(version) +
                                core::i18n::tr(" (highest supported is ") + std::to_string(kCurrentFormatVersion) + ").";
                return nullptr;
            }

            auto graph = std::make_unique<ScenarioGraph>();

            if (j.contains("title") && j["title"].is_string())
                graph->title = j["title"].get<std::string>();
            if (j.contains("description") && j["description"].is_string())
                graph->description = j["description"].get<std::string>();

            // Загрузка бестиария сценария
            if (j.contains("enemies") && j["enemies"].is_array())
            {
                for (const auto &enemyJ : j["enemies"])
                {
                    if (enemyJ.is_object())
                    {
                        auto enemy = deserializeEnemyTemplate(enemyJ);
                        if (!enemy.id.empty())
                            graph->addEnemy(std::move(enemy));
                    }
                }
            }

            if (!j.contains("nodes") || !j["nodes"].is_array())
            {
                if (outError)
                    *outError = core::i18n::tr("Missing or invalid 'nodes' array.");
                return nullptr;
            }

            for (const auto &nodeJ : j["nodes"])
            {
                if (!nodeJ.is_object())
                {
                    if (outError)
                        *outError = core::i18n::tr("Each item in 'nodes' must be a JSON object.");
                    return nullptr;
                }

                if (!nodeJ.contains("id") || !nodeJ["id"].is_string() || nodeJ["id"].get<std::string>().empty())
                {
                    if (outError)
                        *outError = core::i18n::tr("Node must have a non-empty string 'id'.");
                    return nullptr;
                }

                const NodeId id = nodeJ["id"].get<std::string>();
                const std::string title = nodeJ.value("title", "");

                if (!nodeJ.contains("type") || !nodeJ["type"].is_string())
                {
                    if (outError)
                        *outError = std::string(core::i18n::tr("Node '")) + id + core::i18n::tr("' is missing string 'type'.");
                    return nullptr;
                }

                auto optType = nodeTypeFromString(nodeJ["type"].get<std::string>());
                if (!optType)
                {
                    if (outError)
                        *outError = std::string(core::i18n::tr("Node '")) + id + core::i18n::tr("' has unknown type: ") + nodeJ["type"].get<std::string>();
                    return nullptr;
                }

                std::unique_ptr<Node> node;
                switch (*optType)
                {
                case NodeType::Story:
                {
                    auto story = std::make_unique<StoryNode>(id, title);
                    if (nodeJ.contains("next") && nodeJ["next"].is_string())
                        story->setNext(nodeJ["next"].get<std::string>());
                    node = std::move(story);
                    break;
                }
                case NodeType::Choice:
                {
                    auto choice = std::make_unique<ChoiceNode>(id, title);
                    if (nodeJ.contains("choices") && nodeJ["choices"].is_array())
                    {
                        for (const auto &cJ : nodeJ["choices"])
                        {
                            if (cJ.is_object())
                            {
                                std::string label = cJ.value("label", "");
                                std::string target = cJ.value("target", "");
                                choice->addChoice(std::move(label), std::move(target));
                            }
                        }
                    }
                    node = std::move(choice);
                    break;
                }
                case NodeType::Random:
                {
                    auto random = std::make_unique<RandomNode>(id, title);
                    if (nodeJ.contains("diceSides") && nodeJ["diceSides"].is_number_integer())
                        random->setDiceSides(nodeJ["diceSides"].get<int>());

                    if (nodeJ.contains("entries") && nodeJ["entries"].is_array())
                    {
                        for (const auto &ej : nodeJ["entries"])
                        {
                            if (ej.is_object())
                            {
                                int minR = ej.value("minRoll", 1);
                                int maxR = ej.value("maxRoll", 1);
                                std::string lbl = ej.value("label", "");
                                std::string tgt = ej.value("target", "");
                                random->addEntry(minR, maxR, std::move(lbl), std::move(tgt));
                            }
                        }
                    }

                    // Обратная совместимость с форматом версий 1
                    if (nodeJ.contains("chance") && nodeJ["chance"].is_number_integer())
                        random->setChancePercent(nodeJ["chance"].get<int>());
                    if (nodeJ.contains("encounter") && nodeJ["encounter"].is_string())
                        random->setEncounterTarget(nodeJ["encounter"].get<std::string>());
                    if (nodeJ.contains("fallback") && nodeJ["fallback"].is_string())
                        random->setFallbackTarget(nodeJ["fallback"].get<std::string>());

                    node = std::move(random);
                    break;
                }
                }

                // Общие поля узла
                node->summary = nodeJ.value("summary", "");
                if (nodeJ.contains("situation") && nodeJ["situation"].is_string())
                {
                    node->situation = nodeJ["situation"].get<std::string>();
                }
                else
                {
                    // Старые файлы: текст для игроков и заметки Мастера объединяются в описание ситуации.
                    auto legacy = [&](const char *key)
                    {
                        return nodeJ.contains(key) && nodeJ[key].is_string() ? nodeJ[key].get<std::string>()
                                                                             : std::string{};
                    };
                    const std::string text = legacy("text");
                    const std::string notes = legacy("dmNotes");
                    node->situation = text.empty() || notes.empty() ? text + notes : text + "\n\n" + notes;
                }
                if (nodeJ.contains("position"))
                    node->position = deserializePosition(nodeJ["position"]);
                if (nodeJ.contains("media"))
                    node->media = deserializeMedia(nodeJ["media"]);

                if (nodeJ.contains("check") && !nodeJ["check"].is_null())
                    node->check = deserializeCheck(nodeJ["check"]);
                else if (nodeJ.contains("skillCheck") && !nodeJ["skillCheck"].is_null())
                    node->check = deserializeCheck(nodeJ["skillCheck"]);

                if (nodeJ.contains("loot") && nodeJ["loot"].is_object())
                    node->loot = deserializeLoot(nodeJ["loot"]);

                if (nodeJ.contains("enemyIds") && nodeJ["enemyIds"].is_array())
                {
                    for (const auto &eid : nodeJ["enemyIds"])
                    {
                        if (eid.is_string())
                            node->enemyIds.push_back(eid.get<std::string>());
                    }
                }

                graph->add(std::move(node));
            }

            if (j.contains("startNode") && j["startNode"].is_string())
            {
                const std::string startId = j["startNode"].get<std::string>();
                if (!startId.empty())
                {
                    if (graph->contains(startId))
                    {
                        graph->setStart(startId);
                    }
                    else
                    {
                        if (outError)
                            *outError = std::string(core::i18n::tr("Specified startNode '")) + startId + core::i18n::tr("' not found in scenario.");
                        return nullptr;
                    }
                }
            }

            return graph;
        }
        catch (const std::exception &ex)
        {
            if (outError)
                *outError = std::string(core::i18n::tr("Deserialization exception: ")) + ex.what();
            return nullptr;
        }
    }

    bool ScenarioSerializer::saveToFile(const ScenarioGraph &graph,
                                        const std::filesystem::path &filePath,
                                        std::string *outError,
                                        int indent)
    {
        try
        {
            if (filePath.has_parent_path())
            {
                std::error_code ec;
                std::filesystem::create_directories(filePath.parent_path(), ec);
                if (ec)
                {
                    if (outError)
                        *outError = std::string(core::i18n::tr("Failed to create directories for '")) + filePath.string() + "': " + ec.message();
                    return false;
                }
            }

            std::ofstream out(filePath, std::ios::out | std::ios::trunc);
            if (!out.is_open())
            {
                if (outError)
                    *outError = std::string(core::i18n::tr("Failed to open file for writing: ")) + filePath.string();
                return false;
            }

            const nlohmann::json j = toJson(graph);
            out << j.dump(indent) << '\n';
            if (!out)
            {
                if (outError)
                    *outError = std::string(core::i18n::tr("Stream write error while writing to ")) + filePath.string();
                return false;
            }
            return true;
        }
        catch (const std::exception &ex)
        {
            if (outError)
                *outError = std::string(core::i18n::tr("File save exception: ")) + ex.what();
            return false;
        }
    }

    std::unique_ptr<ScenarioGraph> ScenarioSerializer::loadFromFile(const std::filesystem::path &filePath,
                                                                   std::string *outError)
    {
        try
        {
            std::ifstream in(filePath, std::ios::in);
            if (!in.is_open())
            {
                if (outError)
                    *outError = std::string(core::i18n::tr("File not found or cannot be opened: ")) + filePath.string();
                return nullptr;
            }

            nlohmann::json j;
            in >> j;
            if (!in && !in.eof())
            {
                if (outError)
                    *outError = std::string(core::i18n::tr("Stream error while reading ")) + filePath.string();
                return nullptr;
            }

            return fromJson(j, outError);
        }
        catch (const nlohmann::json::parse_error &pe)
        {
            if (outError)
                *outError = std::string(core::i18n::tr("JSON parse error in '")) + filePath.string() + "': " + pe.what();
            return nullptr;
        }
        catch (const std::exception &ex)
        {
            if (outError)
                *outError = std::string(core::i18n::tr("File load exception: ")) + ex.what();
            return nullptr;
        }
    }

} // namespace dnd::scenario
