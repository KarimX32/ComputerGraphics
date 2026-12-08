#pragma once
#include <string>
#include <vector>

// Every item in the game. Order matters only for save files (ids are written as numbers).
enum ItemId : int {
    IT_NONE = 0,
    // ---- tools / gear ----
    IT_DETECTOR, IT_SCOOP, IT_TRASHBAG, IT_ROD, IT_SPEARGUN, IT_KNIFE, IT_RIFLE, IT_FLASHLIGHT, IT_FIRESTARTER,
    IT_SCUBA, IT_MASKFINS, IT_WETSUIT, IT_HATCHET, IT_SPEAR, IT_BOW, IT_TORCH, IT_FIRSTAID, IT_BANDAGE, IT_SPLINT,
    IT_TOOLKIT, IT_FLAREGUN, IT_JERRYCAN, IT_PHONE, IT_NOTEBOOK, IT_CANTEEN,
    // ---- ammo / bait ----
    IT_AMMO, IT_BOLT, IT_ARROW, IT_FLARE, IT_WORMS, IT_SHRIMP, IT_SQUID, IT_LURE_SPOON, IT_LURE_JIG,
    // ---- food / drink ----
    IT_BREAKFAST, IT_SANDWICH, IT_BEANS, IT_ENERGYBAR, IT_APPLE, IT_BANANA, IT_BERRIES, IT_COCONUT, IT_COCONUT_OPEN,
    IT_CRAB, IT_CRAB_COOKED, IT_FILLET, IT_FILLET_COOKED, IT_MEAT, IT_MEAT_COOKED, IT_MEAT_SMOKED, IT_BURNT,
    IT_WATER, IT_SODA, IT_COFFEE, IT_RAINWATER, IT_DIRTYWATER, IT_BOILEDWATER,
    // ---- fish ----
    IT_SNAPPER, IT_GROUPER, IT_MACKEREL, IT_BARRACUDA, IT_PARROTFISH, IT_TUNA, IT_MAHI, IT_LIONFISH, IT_LOBSTER,
    // ---- treasure ----
    IT_COIN, IT_RING, IT_NECKLACE, IT_WATCH, IT_DOUBLOON, IT_BROOCH, IT_COMPASS, IT_PISTOL_RELIC, IT_GOLDBAR,
    // ---- trash ----
    IT_CAN, IT_BOTTLE, IT_CAP, IT_NAIL, IT_HOOK_RUSTY, IT_FOIL, IT_GLASS,
    // ---- materials (island) ----
    IT_STICK, IT_LOG, IT_FROND, IT_FIBER, IT_ROPE, IT_STONE, IT_FLINT, IT_BAMBOO, IT_SCRAP, IT_HIDE, IT_BONE,
    IT_CLOTH, IT_METALPLATE, IT_TUBING, IT_BATTERY, IT_PROPELLER, IT_FUEL, IT_TAPE, IT_RESIN,
    // ---- quest ----
    IT_JACKET_SCRAP, IT_FLARE_CASING, IT_WALLET,
    // ---- island survival (survival agent) ----
    IT_STONE_KNIFE, IT_MACHETE, IT_COCONUT_SHELL, IT_MEDLEAF, IT_POULTICE, IT_TUSK,
    IT_COUNT
};

enum class ItemCat { Tool, Ammo, Bait, Food, Drink, Fish, Treasure, Trash, Material, Quest };

struct ItemDef {
    const char* name;
    ItemCat cat;
    float weight;     // kg per unit
    int value;        // base sell price $
    int stack;        // max per slot
    float hunger;     // + restores (food)
    float thirst;
    float energy;
    float sickness;   // chance-ish of getting sick (raw meat, dirty water)
    const char* desc;
};

const ItemDef& item(int id);
const char* catName(ItemCat c);
bool isFish(int id);
bool isTreasure(int id);
bool isTrash(int id);
bool isEdible(int id);

struct Stack {
    int id = IT_NONE;
    int count = 0;
    float q = 1.f;  // quality: fish weight multiplier, freshness, durability
};

// Slot + weight limited container (pouch, backpack, truck bed, lockers, stash).
struct Inventory {
    std::string name;
    int slots = 12;
    float maxWeight = 30.f;
    std::vector<Stack> s;

    float weight() const;
    int count(int id) const;
    bool has(int id, int n = 1) const { return count(id) >= n; }
    int freeSlots() const;
    // Adds up to n; returns how many fit.
    int add(int id, int n = 1, float q = 1.f);
    bool canAdd(int id, int n = 1) const;
    int remove(int id, int n = 1);
    void removeAt(int slot, int n);
    // Moves everything matching `pred` into another inventory; returns units moved.
    template <class Pred>
    int moveTo(Inventory& dst, Pred pred) {
        int moved = 0;
        for (size_t k = 0; k < s.size();) {
            if (pred(s[k].id)) {
                int n = dst.add(s[k].id, s[k].count, s[k].q);
                moved += n;
                s[k].count -= n;
                if (s[k].count <= 0) {
                    s.erase(s.begin() + k);
                    continue;
                }
            }
            ++k;
        }
        return moved;
    }
    int value() const;
};
