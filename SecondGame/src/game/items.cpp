#include "game/items.h"

#include <algorithm>

namespace {
using C = ItemCat;
// name, cat, kg, $, stack, hunger, thirst, energy, sickness, description
const ItemDef kItems[IT_COUNT] = {
    {"Nothing", C::Quest, 0, 0, 1, 0, 0, 0, 0, ""},
    // tools
    {"Metal Detector", C::Tool, 1.6f, 180, 1, 0, 0, 0, 0, "Beeps faster as you get closer to metal. Hold RMB to sweep, E to dig."},
    {"Sand Scoop", C::Tool, 0.9f, 35, 1, 0, 0, 0, 0, "Long-handled stainless scoop for digging targets out of sand."},
    {"Trash Bag", C::Tool, 0.1f, 2, 5, 0, 0, 0, 0, "Holds trash you dig up so it doesn't fill your pouch. Empty it in a bin."},
    {"Fishing Rod", C::Tool, 1.2f, 90, 1, 0, 0, 0, 0, "Cast with LMB, reel with LMB when the float dips. Needs bait or a lure."},
    {"Speargun", C::Tool, 2.4f, 240, 1, 0, 0, 0, 0, "Underwater only. RMB aim, LMB shoot. Aiming at a charging shark scares it off."},
    {"Dive Knife", C::Tool, 0.3f, 40, 1, 0, 0, 0, 0, "Cuts rope, fiber and meat. Skins animals."},
    {"Hunting Rifle", C::Tool, 3.6f, 650, 1, 0, 0, 0, 0, "Bolt-action .308. RMB aim, LMB fire. Bullets drop over distance."},
    {"Flashlight", C::Tool, 0.3f, 25, 1, 0, 0, 0, 0, "F to toggle."},
    {"Fire Starter", C::Tool, 0.1f, 15, 1, 0, 0, 0, 0, "Ferro rod. Lights campfires and torches."},
    {"Scuba Tank", C::Tool, 12.f, 320, 1, 0, 0, 0, 0, "About 5 minutes of air at depth. Refill at the dive shop."},
    {"Mask & Fins", C::Tool, 1.4f, 70, 1, 0, 0, 0, 0, "Clear vision and faster swimming."},
    {"Wetsuit", C::Tool, 2.f, 150, 1, 0, 0, 0, 0, "Keeps you warm in water."},
    {"Stone Hatchet", C::Tool, 1.5f, 10, 1, 0, 0, 0, 0, "Chops trees and opens coconuts."},
    {"Wooden Spear", C::Tool, 1.f, 5, 1, 0, 0, 0, 0, "Throw with LMB. Works in shallow water."},
    {"Bow", C::Tool, 1.f, 30, 1, 0, 0, 0, 0, "Quiet hunting. Needs arrows."},
    {"Torch", C::Tool, 0.6f, 2, 3, 0, 0, 0, 0, "Burns for a few hours. Scares animals away at night."},
    {"First Aid Kit", C::Tool, 0.6f, 45, 3, 0, 0, 0, 0, "Restores health and stops bleeding."},
    {"Bandage", C::Tool, 0.05f, 5, 10, 0, 0, 0, 0, "Stops bleeding."},
    {"Splint", C::Tool, 0.4f, 5, 2, 0, 0, 0, 0, "Fixes a broken leg."},
    {"Toolkit", C::Tool, 3.f, 120, 1, 0, 0, 0, 0, "Wrenches and pliers. Needed for repairs."},
    {"Flare Gun", C::Tool, 0.8f, 80, 1, 0, 0, 0, 0, "Fires a bright flare into the sky."},
    {"Jerry Can", C::Tool, 2.f, 30, 1, 0, 0, 0, 0, "20 litres of fuel."},
    {"Phone", C::Tool, 0.2f, 0, 1, 0, 0, 0, 0, "Tab to open."},
    {"Uncle's Notebook", C::Quest, 0.3f, 0, 1, 0, 0, 0, 0, "Uncle Ray's survival notes. All the crafting recipes. (N)"},
    {"Canteen", C::Tool, 0.4f, 20, 1, 0, 0, 0, 0, "Holds boiled water."},
    // ammo / bait
    {".308 Rounds", C::Ammo, 0.025f, 3, 40, 0, 0, 0, 0, "Rifle ammunition."},
    {"Spear Shaft", C::Ammo, 0.3f, 15, 6, 0, 0, 0, 0, "Speargun shafts. Recover them after a shot."},
    {"Arrow", C::Ammo, 0.05f, 2, 20, 0, 0, 0, 0, "Flint-tipped arrow."},
    {"Flare", C::Ammo, 0.2f, 12, 6, 0, 0, 0, 0, "For the flare gun."},
    {"Worms", C::Bait, 0.05f, 1, 20, 0, 0, 0, 0, "Bait. Snapper, grouper love it."},
    {"Shrimp", C::Bait, 0.05f, 2, 20, 0, 0, 0, 0, "Bait. Parrotfish, snapper."},
    {"Squid", C::Bait, 0.1f, 3, 20, 0, 0, 0, 0, "Bait. Tuna, mahi, barracuda."},
    {"Spoon Lure", C::Bait, 0.03f, 8, 5, 0, 0, 0, 0, "Reusable. Mackerel, barracuda."},
    {"Jig Lure", C::Bait, 0.04f, 10, 5, 0, 0, 0, 0, "Reusable. Grouper, tuna."},
    // food / drink
    {"Eggs & Toast", C::Food, 0.4f, 6, 2, 45, 5, 8, 0, "Breakfast."},
    {"Sandwich", C::Food, 0.3f, 7, 5, 35, 0, 4, 0, "Turkey club."},
    {"Canned Beans", C::Food, 0.45f, 3, 6, 30, 5, 0, 0, "Never expires."},
    {"Energy Bar", C::Food, 0.08f, 3, 10, 15, 0, 15, 0, "Quick boost."},
    {"Apple", C::Food, 0.2f, 1, 10, 12, 6, 2, 0, ""},
    {"Banana", C::Food, 0.2f, 1, 10, 14, 2, 4, 0, ""},
    {"Wild Berries", C::Food, 0.1f, 1, 20, 6, 3, 0, 0.05f, "Probably safe."},
    {"Coconut", C::Food, 1.2f, 2, 5, 0, 0, 0, 0, "Open it with a knife or hatchet."},
    {"Opened Coconut", C::Food, 0.8f, 2, 5, 12, 30, 2, 0, "Coconut water and flesh."},
    {"Crab", C::Food, 0.4f, 6, 8, 5, 0, 0, 0.6f, "Raw. Cook it first."},
    {"Cooked Crab", C::Food, 0.3f, 10, 8, 25, 0, 2, 0, ""},
    {"Raw Fish Fillet", C::Food, 0.3f, 4, 10, 6, 0, 0, 0.4f, "Cook it first."},
    {"Grilled Fish", C::Food, 0.25f, 8, 10, 30, 0, 3, 0, ""},
    {"Raw Meat", C::Food, 0.5f, 5, 10, 6, 0, 0, 0.7f, "Cook it first."},
    {"Cooked Meat", C::Food, 0.4f, 10, 10, 40, 0, 5, 0, ""},
    {"Smoked Meat", C::Food, 0.3f, 14, 10, 35, -5, 4, 0, "Doesn't spoil."},
    {"Burnt Food", C::Food, 0.2f, 0, 10, 5, -5, 0, 0.1f, "You left it on the fire too long."},
    {"Water Bottle", C::Drink, 0.5f, 2, 8, 0, 40, 0, 0, ""},
    {"Soda", C::Drink, 0.35f, 2, 8, 2, 25, 6, 0, ""},
    {"Coffee", C::Drink, 0.3f, 3, 4, 0, 15, 30, 0, ""},
    {"Rain Water", C::Drink, 0.5f, 0, 8, 0, 35, 0, 0.05f, "Collected from the rain catcher."},
    {"Dirty Water", C::Drink, 0.5f, 0, 8, 0, 30, 0, 0.5f, "Boil it first."},
    {"Boiled Water", C::Drink, 0.5f, 0, 8, 0, 40, 0, 0, "Safe to drink."},
    // fish (value is per ~1x weight)
    {"Red Snapper", C::Fish, 2.5f, 45, 1, 0, 0, 0, 0, "Reef fish. Worms or shrimp."},
    {"Grouper", C::Fish, 6.f, 90, 1, 0, 0, 0, 0, "Big, lives near rocks and wrecks."},
    {"Mackerel", C::Fish, 1.2f, 22, 1, 0, 0, 0, 0, "Schools near the surface."},
    {"Barracuda", C::Fish, 5.f, 70, 1, 0, 0, 0, 0, "Fast predator. Spoon lures."},
    {"Parrotfish", C::Fish, 2.f, 120, 1, 0, 0, 0, 0, "PROTECTED: rod and line only, never spear."},
    {"Yellowfin Tuna", C::Fish, 14.f, 260, 1, 0, 0, 0, 0, "Deep water. Squid or jig."},
    {"Mahi-mahi", C::Fish, 8.f, 150, 1, 0, 0, 0, 0, "Open water. Squid."},
    {"Lionfish", C::Fish, 0.8f, 35, 1, 0, 0, 0, 0, "Invasive. The aquarium pays a bounty."},
    {"Spiny Lobster", C::Fish, 1.f, 60, 1, 0, 0, 0, 0, "Grab it from crevices."},
    // treasure
    {"Old Coin", C::Treasure, 0.01f, 40, 20, 0, 0, 0, 0, "Worn copper coin, 1800s."},
    {"Gold Ring", C::Treasure, 0.01f, 220, 10, 0, 0, 0, 0, "Someone's going to miss this."},
    {"Silver Necklace", C::Treasure, 0.03f, 140, 10, 0, 0, 0, 0, ""},
    {"Pocket Watch", C::Treasure, 0.1f, 180, 5, 0, 0, 0, 0, "Engraved: 'R.C. 1921'."},
    {"Spanish Doubloon", C::Treasure, 0.02f, 900, 10, 0, 0, 0, 0, "Gold escudo. The real deal."},
    {"Jeweled Brooch", C::Treasure, 0.03f, 450, 5, 0, 0, 0, 0, ""},
    {"Brass Compass", C::Treasure, 0.3f, 160, 3, 0, 0, 0, 0, "From an old ship."},
    {"Flintlock Pistol", C::Treasure, 1.1f, 1200, 1, 0, 0, 0, 0, "Encrusted relic. Museums love these."},
    {"Gold Bar", C::Treasure, 1.f, 3000, 3, 0, 0, 0, 0, "Stamped with a crown."},
    // trash
    {"Soda Can", C::Trash, 0.02f, 0, 20, 0, 0, 0, 0, "Trash. Put it in the bag."},
    {"Plastic Bottle", C::Trash, 0.03f, 0, 20, 0, 0, 0, 0, "Trash."},
    {"Bottle Cap", C::Trash, 0.005f, 0, 30, 0, 0, 0, 0, "Trash. The classic false signal."},
    {"Rusty Nail", C::Trash, 0.01f, 0, 30, 0, 0, 0, 0, "Trash."},
    {"Rusty Hook", C::Trash, 0.01f, 0, 30, 0, 0, 0, 0, "Trash."},
    {"Foil Wrapper", C::Trash, 0.003f, 0, 30, 0, 0, 0, 0, "Trash."},
    {"Broken Glass", C::Trash, 0.05f, 0, 20, 0, 0, 0, 0, "Trash. Careful."},
    // materials
    {"Stick", C::Material, 0.3f, 0, 20, 0, 0, 0, 0, ""},
    {"Log", C::Material, 6.f, 0, 4, 0, 0, 0, 0, "Chopped from a tree."},
    {"Palm Frond", C::Material, 0.5f, 0, 20, 0, 0, 0, 0, "Roofing and bedding."},
    {"Plant Fiber", C::Material, 0.05f, 0, 40, 0, 0, 0, 0, "Twist it into rope."},
    {"Rope", C::Material, 0.3f, 0, 20, 0, 0, 0, 0, ""},
    {"Stone", C::Material, 0.8f, 0, 20, 0, 0, 0, 0, ""},
    {"Flint", C::Material, 0.3f, 0, 20, 0, 0, 0, 0, "Sharp edges."},
    {"Bamboo", C::Material, 1.f, 0, 20, 0, 0, 0, 0, "Light and strong."},
    {"Scrap Metal", C::Material, 1.5f, 5, 20, 0, 0, 0, 0, "From the wreckage."},
    {"Animal Hide", C::Material, 1.5f, 20, 10, 0, 0, 0, 0, ""},
    {"Bone", C::Material, 0.3f, 0, 20, 0, 0, 0, 0, ""},
    {"Sail Cloth", C::Material, 0.8f, 0, 10, 0, 0, 0, 0, "Waterproof."},
    {"Metal Plate", C::Material, 3.f, 10, 5, 0, 0, 0, 0, "Patch for the wing strut."},
    {"Rubber Tubing", C::Material, 0.4f, 5, 5, 0, 0, 0, 0, "A new fuel line."},
    {"Battery", C::Material, 9.f, 60, 1, 0, 0, 0, 0, "12 V. Still has charge."},
    {"Propeller", C::Material, 8.f, 0, 1, 0, 0, 0, 0, "Bent in the crash."},
    {"Fuel Canister", C::Material, 5.f, 10, 4, 0, 0, 0, 0, "Avgas."},
    {"Duct Tape", C::Material, 0.2f, 4, 5, 0, 0, 0, 0, "Fixes anything. Almost."},
    {"Tree Resin", C::Material, 0.1f, 0, 20, 0, 0, 0, 0, "Glue and fire fuel."},
    // quest
    {"Torn Jacket", C::Quest, 0.4f, 0, 1, 0, 0, 0, 0, "Sam's jacket. Blood on the sleeve."},
    {"Flare Casing", C::Quest, 0.1f, 0, 1, 0, 0, 0, 0, "A spent flare. Sam was here."},
    {"Wallet", C::Quest, 0.1f, 0, 1, 0, 0, 0, 0, ""},
    // island survival
    {"Stone Knife", C::Tool, 0.25f, 2, 1, 0, 0, 0, 0, "Knapped flint on a stick. Cuts fiber, opens coconuts, skins animals."},
    {"Machete", C::Tool, 0.7f, 30, 1, 0, 0, 0, 0, "Clears brush, chops small trees, cuts palm fronds. A decent weapon."},
    {"Coconut Shell", C::Material, 0.15f, 0, 5, 0, 0, 0, 0, "Holds water. Fill it at the pool or the rain catcher, boil it on a fire."},
    {"Medicinal Leaf", C::Material, 0.02f, 0, 20, 0, 0, 0, 0, "Bitter jungle leaf. Uncle Ray swears by it for wounds."},
    {"Herbal Poultice", C::Tool, 0.05f, 4, 5, 0, 0, 0, 0, "Crushed leaves on a wound. Cures infection."},
    {"Boar Tusk", C::Material, 0.1f, 15, 10, 0, 0, 0, 0, "A trophy. Sharp enough for arrowheads."},
};
}  // namespace

const ItemDef& item(int id) { return kItems[(id >= 0 && id < IT_COUNT) ? id : 0]; }

const char* catName(ItemCat c) {
    switch (c) {
        case ItemCat::Tool: return "Gear";
        case ItemCat::Ammo: return "Ammo";
        case ItemCat::Bait: return "Bait";
        case ItemCat::Food: return "Food";
        case ItemCat::Drink: return "Drink";
        case ItemCat::Fish: return "Fish";
        case ItemCat::Treasure: return "Treasure";
        case ItemCat::Trash: return "Trash";
        case ItemCat::Material: return "Material";
        case ItemCat::Quest: return "Quest";
    }
    return "";
}
bool isFish(int id) { return item(id).cat == ItemCat::Fish; }
bool isTreasure(int id) { return item(id).cat == ItemCat::Treasure; }
bool isTrash(int id) { return item(id).cat == ItemCat::Trash; }
bool isEdible(int id) {
    auto c = item(id).cat;
    return (c == ItemCat::Food || c == ItemCat::Drink) && id != IT_COCONUT;
}

float Inventory::weight() const {
    float w = 0;
    for (auto& x : s) w += item(x.id).weight * x.count * (isFish(x.id) ? x.q : 1.f);
    return w;
}
int Inventory::count(int id) const {
    int n = 0;
    for (auto& x : s)
        if (x.id == id) n += x.count;
    return n;
}
int Inventory::freeSlots() const { return slots - (int)s.size(); }

bool Inventory::canAdd(int id, int n) const {
    const ItemDef& d = item(id);
    if (weight() + d.weight * n > maxWeight + 1e-4f) return false;
    int room = 0;
    for (auto& x : s)
        if (x.id == id && !isFish(id)) room += d.stack - x.count;
    room += freeSlots() * d.stack;
    return room >= n;
}

int Inventory::add(int id, int n, float q) {
    const ItemDef& d = item(id);
    int added = 0;
    while (added < n) {
        float w = d.weight * (isFish(id) ? q : 1.f);
        if (weight() + w > maxWeight + 1e-4f) break;
        Stack* st = nullptr;
        if (!isFish(id))
            for (auto& x : s)
                if (x.id == id && x.count < d.stack) {
                    st = &x;
                    break;
                }
        if (!st) {
            if ((int)s.size() >= slots) break;
            s.push_back({id, 0, q});
            st = &s.back();
        }
        st->count++;
        ++added;
    }
    return added;
}

int Inventory::remove(int id, int n) {
    int removed = 0;
    for (size_t k = s.size(); k-- > 0 && removed < n;) {
        if (s[k].id != id) continue;
        int t = std::min(n - removed, s[k].count);
        s[k].count -= t;
        removed += t;
        if (s[k].count <= 0) s.erase(s.begin() + k);
    }
    return removed;
}

void Inventory::removeAt(int slot, int n) {
    if (slot < 0 || slot >= (int)s.size()) return;
    s[slot].count -= n;
    if (s[slot].count <= 0) s.erase(s.begin() + slot);
}

int Inventory::value() const {
    int v = 0;
    for (auto& x : s) v += (int)(item(x.id).value * x.count * (isFish(x.id) ? x.q : 1.f));
    return v;
}
