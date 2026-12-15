#include "entities/ItemPresets.hpp"

#include "core/Localization.hpp"
#include "entities/Inventory.hpp"
#include "entities/Roster.hpp"

#include <cstdio>
#include <utility>

namespace dnd::entities
{

    namespace
    {
        Item armor(const char *name, ArmorCategory cat, int baseAc, double weight,
                   int strReq = 0, bool stealthDis = false)
        {
            return Item::makeArmor(name, {cat, baseAc, strReq, stealthDis}, weight);
        }

        Item weapon(const char *name, const char *damage, const char *type, double weight,
                    bool finesse = false, bool ranged = false)
        {
            return Item::makeWeapon(name, {damage, type, finesse, ranged}, weight);
        }

        std::vector<Item> buildPresets()
        {
            using C = ArmorCategory;
            std::vector<Item> v;

            // Доспехи
            v.push_back(armor("Leather Armor", C::Light, 11, 10));
            v.push_back(armor("Studded Leather", C::Light, 12, 13));
            v.push_back(armor("Chain Shirt", C::Medium, 13, 20));
            v.push_back(armor("Scale Mail", C::Medium, 14, 45, 0, true));
            v.push_back(armor("Breastplate", C::Medium, 14, 20));
            v.push_back(armor("Half Plate", C::Medium, 15, 40, 0, true));
            v.push_back(armor("Chain Mail", C::Heavy, 16, 55, 13, true));
            v.push_back(armor("Splint", C::Heavy, 17, 60, 15, true));
            v.push_back(armor("Plate", C::Heavy, 18, 65, 15, true));
            v.push_back(Item::makeShield("Shield", 2, 6.0));

            // Оружие
            v.push_back(weapon("Dagger", "1d4", "piercing", 1, true));
            v.push_back(weapon("Shortsword", "1d6", "piercing", 2, true));
            v.push_back(weapon("Rapier", "1d8", "piercing", 2, true));
            v.push_back(weapon("Longsword", "1d8", "slashing", 3));
            v.push_back(weapon("Greataxe", "1d12", "slashing", 7));
            v.push_back(weapon("Warhammer", "1d8", "bludgeoning", 2));
            v.push_back(weapon("Quarterstaff", "1d6", "bludgeoning", 4));
            v.push_back(weapon("Shortbow", "1d6", "piercing", 2, false, true));
            v.push_back(weapon("Longbow", "1d8", "piercing", 2, false, true));

            // Расходники и снаряжение
            v.push_back(Item::consumable("Potion of Healing", "Restores 2d4+2 HP", 0.5));
            v.push_back(Item::consumable("Rations (1 day)", "Food for one day", 2.0));
            v.push_back(Item::consumable("Torch", "Burns for 1 hour", 1.0));
            v.push_back(Item::misc("Backpack", 5.0));
            v.push_back(Item::misc("Rope, hempen (50 ft)", 10.0));
            v.push_back(Item::misc("Arrows (20)", 1.0));
            v.push_back(Item::misc("Thieves' Tools", 1.0));
            return v;
        }

        std::vector<Item> &mutablePresets()
        {
            static std::vector<Item> presets = buildPresets();
            return presets;
        }

        bool isBareMisc(const Item &item)
        {
            return item.type == ItemType::Misc && item.weight <= 0.0 && item.description.empty();
        }
    } // namespace

    const std::vector<Item> &itemPresets()
    {
        return mutablePresets();
    }

    void registerItemPreset(Item item)
    {
        if (item.name.empty())
            return;
        item.quantity = 1;
        item.equipped = false;

        std::vector<Item> &presets = mutablePresets();
        for (Item &existing : presets)
        {
            if (existing.name == item.name)
            {
                // Не затираем полноценный предмет пустой заглушкой Misc без веса и описания.
                if (!isBareMisc(existing) && isBareMisc(item))
                    return;
                existing = std::move(item);
                return;
            }
        }
        presets.push_back(std::move(item));
    }

    void registerInventoryItems(const Inventory &inventory)
    {
        for (const Item &item : inventory.items())
            registerItemPreset(item);
    }

    void registerRosterItems(const Roster &roster)
    {
        for (const RosterEntry &entry : roster.entries())
            registerInventoryItems(entry.character.inventory());
    }

    std::string describeItem(const Item &item)
    {
        char buf[160];
        switch (item.type)
        {
        case ItemType::Weapon:
            if (!item.weapon)
                return "";
            std::snprintf(buf, sizeof(buf), "%s %s%s%s", item.weapon->damage.c_str(),
                          core::i18n::tr(item.weapon->damageType.c_str()),
                          item.weapon->finesse ? core::i18n::tr(", finesse") : "",
                          item.weapon->ranged ? core::i18n::tr(", ranged") : "");
            return buf;
        case ItemType::Armor:
            if (!item.armor)
                return core::i18n::tr("(no armor stats)");
            {
                std::string text = std::string(core::i18n::tr("AC ")) + std::to_string(item.armor->baseAc) + " (" +
                                   core::i18n::tr(toString(item.armor->category)) + ")";
                if (item.armor->strengthRequirement > 0)
                    text += std::string(core::i18n::tr(", needs STR ")) + std::to_string(item.armor->strengthRequirement);
                if (item.armor->stealthDisadvantage)
                    text += core::i18n::tr(", stealth disadv.");
                return text;
            }
        case ItemType::Shield:
            std::snprintf(buf, sizeof(buf), core::i18n::tr("+%d AC"), item.shieldBonus);
            return buf;
        case ItemType::Consumable:
        case ItemType::Misc:
            return core::i18n::tr(item.description.c_str());
        }
        return "";
    }

    Item itemFromName(const std::string &name, int quantity)
    {
        for (const Item &preset : itemPresets())
        {
            if (preset.name == name)
            {
                Item item = preset;
                item.quantity = quantity;
                return item;
            }
        }
        return Item::misc(name, 0.0, quantity);
    }

} // namespace dnd::entities
