#include "core/log.h"
#include "game/props.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

#include "game/items.h"
#include "gfx/texture.h"
#include "gfx/model.h"

using glm::mat4;
using glm::vec3;

namespace props {
namespace {

std::map<int, std::unique_ptr<Mesh>> g_items;
std::map<std::string, std::unique_ptr<Mesh>> g_named;
Mesh g_fallback;

constexpr float PI = 3.14159265f;

const vec3 kSteel(0.62f, 0.64f, 0.67f), kBlack(0.05f), kDark(0.15f), kGold(1.0f, 0.78f, 0.34f), kSilver(0.85f, 0.86f, 0.88f),
    kWood(0.45f, 0.28f, 0.14f), kRed(0.75f, 0.1f, 0.08f), kYellow(0.95f, 0.75f, 0.1f), kOrange(0.95f, 0.45f, 0.08f),
    kBrass(0.78f, 0.6f, 0.3f), kGreen(0.2f, 0.45f, 0.18f);

struct B {
    WorldMeshData w;
    mat4 xf{1.f};
    void box(vec3 c, vec3 h, vec3 col, int mat = MAT_PLAIN, mat4 r = mat4(1)) {
        w.add(meshgen::box(h), xf * glm::translate(mat4(1), c) * r, col, mat, 1.f);
    }
    // cylinder along -Z from z0, length len
    void cylZ(vec3 start, float r, float len, vec3 col, int mat = MAT_PLAIN, float rTop = -1, int seg = 12) {
        w.add(meshgen::cylinder(r, len, seg, true, rTop), xf * glm::translate(mat4(1), start) * glm::rotate(mat4(1), -PI / 2, vec3(1, 0, 0)), col, mat, 1.f);
    }
    void cylY(vec3 base, float r, float h, vec3 col, int mat = MAT_PLAIN, float rTop = -1, int seg = 12) {
        w.add(meshgen::cylinder(r, h, seg, true, rTop), xf * glm::translate(mat4(1), base), col, mat, 1.f);
    }
    void cylX(vec3 start, float r, float len, vec3 col, int mat = MAT_PLAIN, float rTop = -1, int seg = 12) {
        w.add(meshgen::cylinder(r, len, seg, true, rTop), xf * glm::translate(mat4(1), start) * glm::rotate(mat4(1), -PI / 2, vec3(0, 0, 1)), col, mat, 1.f);
    }
    void sphere(vec3 c, vec3 r, vec3 col, int mat = MAT_PLAIN, int seg = 12) {
        w.add(meshgen::sphere(1.f, seg, seg * 3 / 4), xf * glm::translate(mat4(1), c) * glm::scale(mat4(1), r), col, mat, 1.f);
    }
    void torus(vec3 c, float R, float r, vec3 col, mat4 rot = mat4(1), int mat = MAT_PLAIN) {
        w.add(meshgen::torus(R, r, 20, 8), xf * glm::translate(mat4(1), c) * rot, col, mat, 1.f);
    }
};

Mesh upload(B& b) { return b.w.upload(); }
void put(int id, B& b) { g_items[id] = std::make_unique<Mesh>(upload(b)); }
void putN(const std::string& n, B& b) { g_named[n] = std::make_unique<Mesh>(upload(b)); }

mat4 rx(float a) { return glm::rotate(mat4(1), a, vec3(1, 0, 0)); }
mat4 ry(float a) { return glm::rotate(mat4(1), a, vec3(0, 1, 0)); }
mat4 rz(float a) { return glm::rotate(mat4(1), a, vec3(0, 0, 1)); }

void fish(int id, vec3 top, vec3 belly, float len, float height, float width, bool stripes = false) {
    B b;
    // body: lathe-like ellipsoid segments along -Z, tail fin at +Z (head at -Z)
    b.sphere({0, 0, 0}, {width, height, len * 0.5f}, top, MAT_PLAIN, 16);
    b.sphere({0, -height * 0.35f, -len * 0.05f}, {width * 0.9f, height * 0.6f, len * 0.4f}, belly, MAT_PLAIN, 12);
    // tail
    b.box({0, 0, len * 0.55f}, {width * 0.15f, height * 0.85f, len * 0.09f}, top, MAT_PLAIN, rx(0.f));
    b.box({0, height * 0.35f, len * 0.6f}, {width * 0.12f, height * 0.4f, len * 0.08f}, top, MAT_PLAIN, rx(-0.6f));
    b.box({0, -height * 0.35f, len * 0.6f}, {width * 0.12f, height * 0.4f, len * 0.08f}, top, MAT_PLAIN, rx(0.6f));
    // dorsal fin
    b.box({0, height * 0.95f, len * 0.05f}, {width * 0.08f, height * 0.3f, len * 0.22f}, top * 0.8f);
    // eyes
    for (int s = -1; s <= 1; s += 2) b.sphere({s * width * 0.8f, height * 0.25f, -len * 0.36f}, vec3(width * 0.22f), kBlack);
    if (stripes)
        for (int k = 0; k < 4; ++k) b.box({0, 0, -len * 0.25f + k * len * 0.15f}, {width * 1.02f, height * 0.9f, len * 0.02f}, belly * 0.4f);
    put(id, b);
}

}  // namespace

void init() {
    {  // fallback
        B b;
        b.box({0, 0, 0}, {0.06f, 0.06f, 0.06f}, vec3(0.7f));
        g_fallback = upload(b);
    }
    // ---------------- held tools ----------------
    {
        B b;  // metal detector: armrest at the elbow end (+Z), grip at origin, coil at -Z
        b.cylZ({0, 0.02f, 0.25f}, 0.013f, 1.25f, kDark, MAT_PLAIN);
        b.box({0, 0.04f, 0.27f}, {0.045f, 0.012f, 0.07f}, kBlack);              // arm cuff
        b.box({0, 0.0f, 0.0f}, {0.018f, 0.05f, 0.025f}, kBlack);                // grip
        b.box({0, 0.065f, -0.1f}, {0.04f, 0.03f, 0.07f}, vec3(0.1f, 0.25f, 0.55f));  // control box
        b.box({0, 0.096f, -0.1f}, {0.03f, 0.002f, 0.05f}, vec3(0.6f, 0.85f, 0.7f));  // display
        b.box({0, 0.02f, -1.0f}, {0.01f, 0.03f, 0.03f}, kBlack);
        b.torus({0, -0.02f, -1.08f}, 0.12f, 0.016f, vec3(0.08f), glm::scale(mat4(1), vec3(0.85f, 1, 1.25f)) * rx(0.35f));
        b.box({0, -0.02f, -1.08f}, {0.09f, 0.005f, 0.13f}, vec3(0.12f), MAT_PLAIN, rx(0.35f));
        put(IT_DETECTOR, b);
    }
    {
        B b;  // first-person forearm for the detector (neoprene sleeve + glove), detector space
        b.cylZ({0, 0.05f, 0.3f}, 0.052f, 0.56f, vec3(0.035f), MAT_PLAIN);
        b.box({0, 0.02f, 0.0f}, {0.05f, 0.048f, 0.065f}, vec3(0.05f));
        b.box({0.0f, -0.035f, -0.03f}, {0.04f, 0.018f, 0.03f}, vec3(0.05f));
        putN("sleeve", b);
    }
    {
        B b;  // sand scoop
        b.cylZ({0, 0, 0.2f}, 0.014f, 1.15f, kSteel);
        b.box({0, -0.05f, -1.0f}, {0.09f, 0.08f, 0.1f}, kSteel, MAT_RUST);
        put(IT_SCOOP, b);
    }
    {
        B b;  // trash bag
        b.sphere({0, -0.15f, 0}, {0.16f, 0.2f, 0.14f}, vec3(0.08f, 0.09f, 0.1f));
        b.cylY({0, 0.03f, 0}, 0.03f, 0.08f, vec3(0.08f));
        put(IT_TRASHBAG, b);
    }
    {
        B b;  // fishing rod
        b.cylZ({0, 0, 0.35f}, 0.016f, 0.45f, kBlack, MAT_PLAIN, 0.014f);
        b.cylZ({0, 0, -0.1f}, 0.012f, 2.0f, vec3(0.2f, 0.25f, 0.5f), MAT_PLAIN, 0.003f, 8);
        b.cylX({-0.04f, -0.06f, 0.08f}, 0.035f, 0.08f, kSteel, MAT_PLAIN, -1, 16);  // reel
        b.box({0, -0.03f, 0.08f}, {0.006f, 0.03f, 0.006f}, kSteel);
        for (int k = 1; k < 6; ++k) b.torus({0, -0.02f, -0.1f - k * 0.35f}, 0.008f, 0.002f, kSteel, rx(PI / 2));
        put(IT_ROD, b);
    }
    {
        B b;  // speargun
        b.box({0, -0.06f, 0.0f}, {0.015f, 0.06f, 0.025f}, kBlack, MAT_PLAIN, rx(0.25f));  // pistol grip
        b.cylZ({0, 0.0f, 0.12f}, 0.02f, 0.95f, vec3(0.12f, 0.14f, 0.16f));               // barrel
        b.cylZ({0, 0.03f, 0.1f}, 0.005f, 1.25f, kSilver, MAT_PLAIN, -1, 6);              // shaft
        b.box({0, 0.03f, -1.16f}, {0.004f, 0.012f, 0.03f}, kSilver);                     // tip
        b.cylX({-0.035f, 0.02f, -0.78f}, 0.012f, 0.07f, vec3(0.08f), MAT_PLAIN, -1, 8);  // muzzle
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.022f, 0.01f, -0.55f}, {0.007f, 0.007f, 0.24f}, kRed);  // bands
        put(IT_SPEARGUN, b);
    }
    {
        B b;  // knife
        b.box({0, 0, 0.03f}, {0.012f, 0.016f, 0.055f}, kBlack);
        b.box({0, 0.005f, -0.09f}, {0.003f, 0.016f, 0.075f}, kSilver);
        b.box({0, 0.0f, -0.025f}, {0.02f, 0.022f, 0.006f}, kSteel);
        put(IT_KNIFE, b);
    }
    {
        B b;  // rifle (origin at the pistol grip)
        b.box({0, -0.02f, 0.25f}, {0.022f, 0.06f, 0.17f}, kWood, MAT_PLANKS);    // stock
        b.box({0, 0.01f, -0.1f}, {0.024f, 0.035f, 0.25f}, kWood, MAT_PLANKS);    // fore-end
        b.cylZ({0, 0.035f, 0.05f}, 0.012f, 0.82f, kDark);                         // barrel
        b.cylZ({0, 0.09f, 0.1f}, 0.02f, 0.3f, kBlack);                            // scope
        b.cylZ({0, 0.09f, 0.14f}, 0.025f, 0.04f, kBlack);
        b.cylZ({0, 0.09f, -0.18f}, 0.026f, 0.05f, kBlack);
        b.box({0.03f, 0.045f, 0.06f}, {0.025f, 0.006f, 0.006f}, kSteel);         // bolt
        b.box({0, -0.06f, 0.04f}, {0.012f, 0.05f, 0.02f}, kWood, MAT_PLANKS, rx(0.3f));
        put(IT_RIFLE, b);
    }
    {
        B b;
        b.cylZ({0, 0, 0.08f}, 0.018f, 0.18f, kBlack);
        b.cylZ({0, 0, -0.08f}, 0.025f, 0.05f, kDark);
        put(IT_FLASHLIGHT, b);
    }
    {
        B b;
        b.cylZ({0, 0, 0.04f}, 0.008f, 0.1f, vec3(0.3f));
        b.box({0, 0, 0.06f}, {0.012f, 0.012f, 0.03f}, kOrange);
        put(IT_FIRESTARTER, b);
    }
    {
        B b;  // scuba tank (worn on the back: vertical)
        b.cylY({0, -0.32f, 0}, 0.09f, 0.6f, kYellow, MAT_PLAIN, -1, 16);
        b.sphere({0, 0.28f, 0}, {0.09f, 0.05f, 0.09f}, kYellow);
        b.cylY({0, 0.3f, 0}, 0.02f, 0.08f, kSteel);
        b.box({0, 0.4f, 0.0f}, {0.035f, 0.02f, 0.02f}, kBlack);
        b.box({0, 0, -0.1f}, {0.11f, 0.25f, 0.015f}, kBlack);  // backplate
        put(IT_SCUBA, b);
    }
    {
        B b;  // mask (worn on the face)
        b.box({0, 0, 0}, {0.07f, 0.035f, 0.02f}, vec3(0.08f));
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.033f, 0, -0.02f}, {0.028f, 0.026f, 0.004f}, vec3(0.3f, 0.45f, 0.55f));
        b.torus({0, 0, 0.06f}, 0.085f, 0.008f, kBlack, glm::scale(mat4(1), vec3(1, 0.6f, 0.9f)));
        put(IT_MASKFINS, b);
        B f;  // fin (attached to the foot)
        f.box({0, -0.02f, -0.25f}, {0.09f, 0.008f, 0.22f}, vec3(0.1f, 0.25f, 0.65f));
        f.box({0, 0.0f, 0.0f}, {0.055f, 0.04f, 0.09f}, kBlack);
        putN("fin", f);
    }
    {
        B b;  // stone hatchet
        b.cylZ({0, 0, 0.15f}, 0.016f, 0.5f, kWood, MAT_BARK);
        b.box({0, 0.03f, -0.3f}, {0.02f, 0.07f, 0.05f}, vec3(0.45f), MAT_ROCK);
        b.box({0, 0.0f, -0.3f}, {0.022f, 0.02f, 0.03f}, vec3(0.6f, 0.5f, 0.3f));
        put(IT_HATCHET, b);
    }
    {
        B b;  // wooden spear
        b.cylZ({0, 0, 0.8f}, 0.016f, 2.0f, kWood, MAT_BARK, 0.012f, 8);
        b.box({0, 0, -1.25f}, {0.012f, 0.004f, 0.06f}, vec3(0.3f), MAT_ROCK);
        put(IT_SPEAR, b);
    }
    {
        B b;  // bow
        for (int k = -6; k < 6; ++k) {
            float a0 = k * 0.12f;
            b.box({0, std::sin(a0) * 0.6f, std::cos(a0) * 0.18f - 0.18f}, {0.01f, 0.06f, 0.012f}, kWood, MAT_BARK, rx(-a0));
        }
        b.box({0, 0, 0.0f}, {0.002f, 0.62f, 0.002f}, vec3(0.9f));
        put(IT_BOW, b);
    }
    {
        B b;  // torch
        b.cylZ({0, 0, 0.3f}, 0.022f, 0.55f, kWood, MAT_BARK);
        b.sphere({0, 0, -0.27f}, {0.04f, 0.04f, 0.07f}, vec3(0.2f, 0.15f, 0.1f));
        put(IT_TORCH, b);
    }
    {
        B b;
        b.box({0, 0, 0}, {0.1f, 0.07f, 0.04f}, vec3(0.85f, 0.1f, 0.1f));
        b.box({0, 0, -0.041f}, {0.03f, 0.008f, 0.001f}, vec3(1));
        b.box({0, 0, -0.041f}, {0.008f, 0.03f, 0.001f}, vec3(1));
        put(IT_FIRSTAID, b);
    }
    {
        B b;
        b.cylX({-0.04f, 0, 0}, 0.03f, 0.08f, vec3(0.95f, 0.9f, 0.85f));
        put(IT_BANDAGE, b);
    }
    {
        B b;
        b.box({0, 0, 0}, {0.15f, 0.06f, 0.07f}, vec3(0.75f, 0.1f, 0.1f), MAT_RUST);
        b.box({0, 0.08f, 0}, {0.05f, 0.015f, 0.015f}, kBlack);
        put(IT_TOOLKIT, b);
    }
    {
        B b;
        b.box({0, -0.05f, 0.02f}, {0.015f, 0.05f, 0.022f}, kOrange);
        b.cylZ({0, 0.01f, 0.06f}, 0.022f, 0.2f, kOrange);
        put(IT_FLAREGUN, b);
    }
    {
        B b;
        b.box({0, 0, 0}, {0.09f, 0.2f, 0.17f}, kRed, MAT_RUST);
        b.cylY({0, 0.2f, -0.1f}, 0.02f, 0.06f, kDark);
        put(IT_JERRYCAN, b);
        put(IT_FUEL, b);
    }
    {
        B b;  // phone: screen faces +Y when held flat
        b.box({0, 0, 0}, {0.037f, 0.004f, 0.078f}, vec3(0.05f));
        b.box({0, 0.0042f, 0}, {0.034f, 0.0005f, 0.074f}, vec3(0.1f, 0.25f, 0.45f));
        put(IT_PHONE, b);
    }
    {
        B b;
        b.box({0, 0, 0}, {0.075f, 0.012f, 0.1f}, vec3(0.35f, 0.22f, 0.12f), MAT_PLANKS);
        b.box({0.002f, 0, 0}, {0.072f, 0.01f, 0.097f}, vec3(0.92f, 0.88f, 0.78f));
        put(IT_NOTEBOOK, b);
    }
    {
        B b;
        b.cylY({0, -0.1f, 0}, 0.06f, 0.2f, kGreen);
        b.cylY({0, 0.1f, 0}, 0.02f, 0.03f, kBlack);
        put(IT_CANTEEN, b);
    }
    // ---------------- ammo / bait ----------------
    {
        B b;
        b.box({0, 0, 0}, {0.04f, 0.025f, 0.06f}, vec3(0.2f, 0.25f, 0.15f));
        put(IT_AMMO, b);
    }
    {
        B b;
        b.cylZ({0, 0, 0.6f}, 0.005f, 1.2f, kSilver);
        put(IT_BOLT, b);
        B a;
        a.cylZ({0, 0, 0.35f}, 0.005f, 0.7f, kWood);
        a.box({0, 0, -0.36f}, {0.006f, 0.002f, 0.025f}, vec3(0.2f), MAT_ROCK);
        put(IT_ARROW, a);
    }
    {
        B b;
        b.cylZ({0, 0, 0.08f}, 0.018f, 0.16f, kRed);
        put(IT_FLARE, b);
    }
    for (int id : {IT_WORMS, IT_SHRIMP, IT_SQUID}) {
        B b;
        b.cylY({0, 0, 0}, 0.05f, 0.06f, id == IT_WORMS ? vec3(0.35f, 0.25f, 0.15f) : id == IT_SHRIMP ? vec3(0.9f, 0.5f, 0.4f) : vec3(0.8f, 0.75f, 0.85f));
        b.cylY({0, 0.06f, 0}, 0.052f, 0.01f, vec3(0.9f));
        put(id, b);
    }
    {
        B b;
        b.sphere({0, 0, 0}, {0.015f, 0.003f, 0.035f}, kSilver);
        put(IT_LURE_SPOON, b);
        B c;
        c.sphere({0, 0, 0}, {0.012f, 0.012f, 0.03f}, vec3(0.9f, 0.3f, 0.6f));
        put(IT_LURE_JIG, c);
    }
    // ---------------- food / drink ----------------
    {
        B b;  // plate of eggs & toast
        b.cylY({0, 0, 0}, 0.12f, 0.012f, vec3(0.95f), MAT_PLAIN, -1, 20);
        b.sphere({-0.03f, 0.016f, 0}, {0.045f, 0.008f, 0.045f}, vec3(0.97f));
        b.sphere({-0.03f, 0.024f, 0}, {0.018f, 0.008f, 0.018f}, vec3(1.f, 0.7f, 0.1f));
        b.box({0.05f, 0.02f, 0}, {0.035f, 0.008f, 0.04f}, vec3(0.8f, 0.55f, 0.25f));
        put(IT_BREAKFAST, b);
    }
    {
        B b;
        b.box({0, 0, 0}, {0.06f, 0.012f, 0.06f}, vec3(0.9f, 0.75f, 0.5f));
        b.box({0, 0.016f, 0}, {0.058f, 0.006f, 0.058f}, vec3(0.3f, 0.6f, 0.2f));
        b.box({0, 0.03f, 0}, {0.06f, 0.012f, 0.06f}, vec3(0.9f, 0.75f, 0.5f));
        put(IT_SANDWICH, b);
    }
    auto can = [&](int id, vec3 col, float h = 0.11f, float r = 0.035f) {
        B b;
        b.cylY({0, -h / 2, 0}, r, h, col, MAT_PLAIN, -1, 14);
        b.cylY({0, h / 2, 0}, r * 0.9f, 0.005f, kSilver);
        put(id, b);
    };
    can(IT_BEANS, vec3(0.8f, 0.3f, 0.15f), 0.11f, 0.038f);
    can(IT_SODA, vec3(0.8f, 0.05f, 0.05f), 0.12f, 0.032f);
    can(IT_CAN, vec3(0.3f, 0.55f, 0.75f), 0.1f, 0.032f);
    {
        B b;
        b.box({0, 0, 0}, {0.06f, 0.008f, 0.02f}, vec3(0.9f, 0.6f, 0.1f));
        put(IT_ENERGYBAR, b);
    }
    {
        B b;
        b.sphere({0, 0, 0}, vec3(0.04f), vec3(0.75f, 0.1f, 0.08f));
        put(IT_APPLE, b);
        B c;
        for (int k = 0; k < 4; ++k) c.sphere({0, 0, -0.06f + k * 0.04f}, {0.018f, 0.018f, 0.03f}, vec3(0.95f, 0.85f, 0.2f), MAT_PLAIN, 8);
        put(IT_BANANA, c);
        B d;
        for (int k = 0; k < 6; ++k) d.sphere({0.02f * (k % 3) - 0.02f, 0.012f * (k / 3), 0.01f * (k % 2)}, vec3(0.012f), vec3(0.45f, 0.05f, 0.25f), MAT_PLAIN, 8);
        put(IT_BERRIES, d);
    }
    {
        B b;
        b.sphere({0, 0, 0}, {0.1f, 0.11f, 0.1f}, vec3(0.35f, 0.22f, 0.1f), MAT_BARK);
        put(IT_COCONUT, b);
        B c;
        c.sphere({0, 0, 0}, {0.1f, 0.1f, 0.1f}, vec3(0.35f, 0.22f, 0.1f), MAT_BARK);
        c.cylY({0, 0.07f, 0}, 0.05f, 0.04f, vec3(0.95f, 0.93f, 0.85f));
        put(IT_COCONUT_OPEN, c);
    }
    auto crab = [&](int id, vec3 col) {
        B b;
        b.sphere({0, 0.03f, 0}, {0.08f, 0.03f, 0.06f}, col);
        for (int s = -1; s <= 1; s += 2) {
            for (int k = 0; k < 3; ++k) b.box({s * 0.09f, 0.015f, -0.03f + k * 0.03f}, {0.04f, 0.006f, 0.006f}, col, MAT_PLAIN, rz(s * 0.4f));
            b.sphere({s * 0.07f, 0.03f, -0.08f}, {0.025f, 0.018f, 0.035f}, col);
            b.sphere({s * 0.02f, 0.065f, -0.05f}, vec3(0.008f), kBlack);
        }
        put(id, b);
    };
    crab(IT_CRAB, vec3(0.6f, 0.25f, 0.12f));
    crab(IT_CRAB_COOKED, vec3(0.9f, 0.3f, 0.1f));
    {
        // fillet: a tapered teardrop of flattened ellipsoids (thick shoulder, thin tail)
        auto fillet = [&](B& f, vec3 flesh, vec3 stripe) {
            for (int k = 0; k < 7; ++k) {
                float t = k / 6.f, w = 0.055f * (1.f - 0.65f * t * t), h = 0.022f * (1.f - 0.6f * t);
                f.sphere({0.004f * std::sin(t * 3.f), 0, -0.07f + t * 0.15f}, {w, h, 0.035f}, glm::mix(flesh, flesh * 0.85f, t), MAT_PLAIN, 12);
            }
            for (int k = 0; k < 5; ++k)  // muscle-flake lines along the top
                f.box({0, 0.019f - k * 0.0015f, -0.055f + k * 0.03f}, {0.045f * (1.f - 0.15f * k), 0.0015f, 0.0025f}, stripe, MAT_PLAIN, ry(0.35f));
        };
        B b;
        fillet(b, vec3(0.86f, 0.36f, 0.26f), vec3(0.97f, 0.78f, 0.7f));
        put(IT_FILLET, b);
        B c;
        fillet(c, vec3(0.62f, 0.37f, 0.14f), vec3(0.16f, 0.08f, 0.03f));
        put(IT_FILLET_COOKED, c);
        B m;
        m.sphere({0, 0, 0}, {0.08f, 0.04f, 0.11f}, vec3(0.62f, 0.08f, 0.1f));
        m.sphere({0.02f, 0.03f, 0.01f}, {0.05f, 0.012f, 0.06f}, vec3(0.9f, 0.82f, 0.75f));  // fat cap
        m.cylY({-0.06f, -0.005f, 0.07f}, 0.012f, 0.012f, vec3(0.92f, 0.9f, 0.82f));     // bone end
        put(IT_MEAT, m);
        B mc;
        mc.sphere({0, 0, 0}, {0.08f, 0.04f, 0.11f}, vec3(0.38f, 0.18f, 0.07f));
        for (int k = 0; k < 3; ++k) mc.box({0, 0.036f, -0.05f + k * 0.05f}, {0.06f, 0.003f, 0.005f}, vec3(0.08f, 0.04f, 0.02f), MAT_PLAIN, ry(0.4f));
        mc.cylY({-0.06f, -0.005f, 0.07f}, 0.012f, 0.012f, vec3(0.85f, 0.78f, 0.65f));
        put(IT_MEAT_COOKED, mc);
        B ms;
        ms.box({0, 0, 0}, {0.06f, 0.01f, 0.12f}, vec3(0.35f, 0.15f, 0.08f));
        put(IT_MEAT_SMOKED, ms);
        B bu;
        bu.sphere({0, 0, 0}, {0.08f, 0.035f, 0.1f}, vec3(0.04f, 0.03f, 0.02f));
        put(IT_BURNT, bu);
    }
    auto bottle = [&](int id, vec3 col, float h) {
        B b;
        b.cylY({0, -h / 2, 0}, 0.035f, h * 0.7f, col, MAT_PLAIN, -1, 14);
        b.cylY({0, -h / 2 + h * 0.7f, 0}, 0.035f, h * 0.2f, col, MAT_PLAIN, 0.014f, 14);
        b.cylY({0, -h / 2 + h * 0.9f, 0}, 0.015f, h * 0.1f, vec3(0.2f, 0.4f, 0.9f));
        put(id, b);
    };
    bottle(IT_WATER, vec3(0.75f, 0.85f, 0.95f), 0.22f);
    bottle(IT_BOTTLE, vec3(0.7f, 0.8f, 0.7f), 0.2f);
    bottle(IT_RAINWATER, vec3(0.6f, 0.75f, 0.85f), 0.2f);
    bottle(IT_DIRTYWATER, vec3(0.5f, 0.45f, 0.3f), 0.2f);
    bottle(IT_BOILEDWATER, vec3(0.75f, 0.85f, 0.95f), 0.2f);
    can(IT_COFFEE, vec3(0.95f, 0.95f, 0.92f), 0.1f, 0.04f);
    // ---------------- fish ----------------
    fish(IT_SNAPPER, vec3(0.85f, 0.25f, 0.2f), vec3(0.95f, 0.7f, 0.65f), 0.5f, 0.1f, 0.035f);
    fish(IT_GROUPER, vec3(0.35f, 0.3f, 0.22f), vec3(0.6f, 0.55f, 0.45f), 0.8f, 0.17f, 0.07f);
    fish(IT_MACKEREL, vec3(0.2f, 0.35f, 0.4f), vec3(0.85f, 0.88f, 0.9f), 0.38f, 0.055f, 0.03f, true);
    fish(IT_BARRACUDA, vec3(0.5f, 0.55f, 0.58f), vec3(0.85f, 0.88f, 0.9f), 1.1f, 0.08f, 0.05f, true);
    fish(IT_PARROTFISH, vec3(0.2f, 0.75f, 0.65f), vec3(0.4f, 0.55f, 0.95f), 0.45f, 0.11f, 0.04f);
    fish(IT_TUNA, vec3(0.1f, 0.15f, 0.35f), vec3(0.85f, 0.85f, 0.8f), 1.3f, 0.22f, 0.12f);
    fish(IT_MAHI, vec3(0.3f, 0.7f, 0.35f), vec3(0.95f, 0.85f, 0.2f), 1.1f, 0.2f, 0.05f);
    fish(IT_LIONFISH, vec3(0.8f, 0.4f, 0.3f), vec3(0.95f, 0.9f, 0.85f), 0.3f, 0.09f, 0.03f, true);
    {
        B b;  // lobster
        b.sphere({0, 0, 0}, {0.05f, 0.04f, 0.16f}, vec3(0.5f, 0.3f, 0.2f));
        b.box({0, 0, 0.2f}, {0.06f, 0.01f, 0.04f}, vec3(0.5f, 0.3f, 0.2f));
        for (int s = -1; s <= 1; s += 2) b.cylZ({s * 0.02f, 0.02f, -0.12f}, 0.004f, 0.3f, vec3(0.5f, 0.3f, 0.2f), MAT_PLAIN, -1, 6);
        put(IT_LOBSTER, b);
    }
    // ---------------- treasure ----------------
    auto coin = [&](int id, vec3 col, float r) {
        B b;
        b.cylY({0, 0, 0}, r, 0.004f, col, MAT_PLAIN, -1, 18);
        put(id, b);
    };
    coin(IT_COIN, vec3(0.65f, 0.4f, 0.25f), 0.016f);
    coin(IT_DOUBLOON, kGold, 0.02f);
    {
        B b;
        b.torus({0, 0, 0}, 0.012f, 0.0025f, kGold);
        b.sphere({0.012f, 0.004f, 0}, vec3(0.004f), vec3(0.6f, 0.9f, 1.f));
        put(IT_RING, b);
        B n;
        n.torus({0, 0, 0}, 0.05f, 0.002f, kSilver);
        n.sphere({0, 0, 0.05f}, vec3(0.008f), vec3(0.3f, 0.5f, 1.f));
        put(IT_NECKLACE, n);
        B w;
        w.cylY({0, 0, 0}, 0.025f, 0.01f, kGold, MAT_PLAIN, -1, 18);
        w.cylY({0, 0.0101f, 0}, 0.022f, 0.0005f, vec3(0.95f));
        w.torus({0, 0, -0.03f}, 0.006f, 0.0015f, kGold, rx(PI / 2));
        put(IT_WATCH, w);
        B br;
        br.sphere({0, 0, 0}, {0.025f, 0.006f, 0.02f}, kGold);
        br.sphere({0, 0.005f, 0}, vec3(0.008f), vec3(0.8f, 0.1f, 0.2f));
        put(IT_BROOCH, br);
        B c;
        c.cylY({0, 0, 0}, 0.04f, 0.015f, kBrass, MAT_PLAIN, -1, 18);
        c.box({0, 0.016f, 0}, {0.003f, 0.001f, 0.03f}, kRed);
        put(IT_COMPASS, c);
        B p;
        p.cylZ({0, 0.02f, 0.02f}, 0.012f, 0.25f, vec3(0.35f, 0.3f, 0.25f), MAT_RUST);
        p.box({0, -0.03f, 0.06f}, {0.012f, 0.05f, 0.02f}, kWood, MAT_PLANKS, rx(0.5f));
        put(IT_PISTOL_RELIC, p);
        B g;
        g.box({0, 0, 0}, {0.04f, 0.018f, 0.085f}, kGold);
        put(IT_GOLDBAR, g);
    }
    // ---------------- trash ----------------
    coin(IT_CAP, vec3(0.75f, 0.7f, 0.65f), 0.013f);
    {
        B b;
        b.cylZ({0, 0, 0.03f}, 0.002f, 0.06f, vec3(0.45f, 0.25f, 0.12f), MAT_RUST, -1, 6);
        put(IT_NAIL, b);
        B h;
        h.torus({0, 0, 0}, 0.012f, 0.0015f, vec3(0.45f, 0.25f, 0.12f));
        put(IT_HOOK_RUSTY, h);
        B f;
        f.box({0, 0, 0}, {0.03f, 0.002f, 0.025f}, kSilver, MAT_PLAIN, rx(0.2f));
        put(IT_FOIL, f);
        B gl;
        gl.box({0, 0, 0}, {0.03f, 0.003f, 0.02f}, vec3(0.5f, 0.7f, 0.55f), MAT_PLAIN, ry(0.4f));
        put(IT_GLASS, gl);
    }
    // ---------------- materials ----------------
    {
        B b;
        b.cylZ({0, 0, 0.4f}, 0.02f, 0.8f, kWood, MAT_BARK, 0.015f, 8);
        put(IT_STICK, b);
        B l;
        l.cylZ({0, 0, 0.9f}, 0.14f, 1.8f, vec3(0.5f, 0.35f, 0.22f), MAT_BARK, -1, 12);
        put(IT_LOG, l);
        B f;
        f.cylZ({0, 0, 0.6f}, 0.01f, 1.4f, vec3(0.5f, 0.55f, 0.2f));
        for (int k = 0; k < 9; ++k)
            for (int s = -1; s <= 1; s += 2)
                f.box({s * 0.15f, 0, 0.4f - k * 0.13f}, {0.15f, 0.003f, 0.02f}, vec3(0.3f, 0.55f, 0.15f), MAT_PLAIN, ry(s * 0.3f));
        put(IT_FROND, f);
        B fi;
        for (int k = 0; k < 5; ++k) fi.cylZ({-0.02f + k * 0.01f, 0, 0.2f}, 0.003f, 0.4f, vec3(0.6f, 0.65f, 0.35f), MAT_PLAIN, -1, 4);
        put(IT_FIBER, fi);
        B r;
        r.torus({0, 0, 0}, 0.09f, 0.015f, vec3(0.75f, 0.65f, 0.45f));
        r.torus({0, 0.02f, 0}, 0.085f, 0.015f, vec3(0.75f, 0.65f, 0.45f));
        put(IT_ROPE, r);
        B s;
        s.sphere({0, 0, 0}, {0.09f, 0.06f, 0.075f}, vec3(0.55f), MAT_ROCK, 8);
        put(IT_STONE, s);
        B fl;
        fl.sphere({0, 0, 0}, {0.05f, 0.025f, 0.035f}, vec3(0.25f, 0.25f, 0.28f), MAT_ROCK, 6);
        put(IT_FLINT, fl);
        B ba;
        ba.cylZ({0, 0, 1.f}, 0.04f, 2.f, vec3(0.65f, 0.65f, 0.3f), MAT_PLAIN, -1, 10);
        for (int k = 1; k < 5; ++k) ba.torus({0, 0, 1.f - k * 0.4f}, 0.041f, 0.006f, vec3(0.5f, 0.5f, 0.2f), rx(PI / 2));
        put(IT_BAMBOO, ba);
        B sc;
        sc.box({0, 0, 0}, {0.2f, 0.01f, 0.12f}, vec3(0.7f), MAT_RUST, ry(0.3f) * rx(0.15f));
        put(IT_SCRAP, sc);
        B hi;
        hi.box({0, 0, 0}, {0.35f, 0.01f, 0.25f}, vec3(0.5f, 0.35f, 0.2f));
        put(IT_HIDE, hi);
        B bo;
        bo.cylZ({0, 0, 0.12f}, 0.012f, 0.24f, vec3(0.92f, 0.9f, 0.82f));
        put(IT_BONE, bo);
        // ---- items that had no mesh (survival additions, wetsuit) ----
        B ws;  // folded wetsuit: black neoprene torso, arms and legs with blue panels
        ws.box({0, 0, 0}, {0.16f, 0.03f, 0.2f}, vec3(0.04f));
        ws.box({0, 0.031f, -0.05f}, {0.12f, 0.004f, 0.08f}, vec3(0.08f, 0.35f, 0.7f));
        ws.box({-0.22f, 0, -0.12f}, {0.06f, 0.025f, 0.14f}, vec3(0.05f), MAT_PLAIN, ry(0.5f));
        ws.box({0.22f, 0, -0.12f}, {0.06f, 0.025f, 0.14f}, vec3(0.05f), MAT_PLAIN, ry(-0.5f));
        ws.box({-0.08f, 0, 0.36f}, {0.06f, 0.025f, 0.18f}, vec3(0.05f));
        ws.box({0.08f, 0, 0.36f}, {0.06f, 0.025f, 0.18f}, vec3(0.05f));
        ws.cylY({0, 0.02f, -0.22f}, 0.045f, 0.03f, vec3(0.06f));
        put(IT_WETSUIT, ws);
        B sk;  // stone knife: knapped flint blade lashed to a stick
        sk.cylZ({0, 0, 0.12f}, 0.014f, 0.14f, kWood, MAT_BARK);
        for (int k = 0; k < 4; ++k) sk.torus({0, 0, -0.01f - k * 0.012f}, 0.016f, 0.004f, vec3(0.75f, 0.68f, 0.5f), rx(PI / 2));
        sk.box({0, 0, -0.11f}, {0.006f, 0.022f, 0.07f}, vec3(0.32f, 0.33f, 0.36f), MAT_ROCK, rx(0.05f));
        sk.box({0, 0.008f, -0.19f}, {0.005f, 0.012f, 0.025f}, vec3(0.3f, 0.31f, 0.34f), MAT_ROCK, rx(0.35f));
        put(IT_STONE_KNIFE, sk);
        B mc;  // machete
        mc.cylZ({0, 0, 0.14f}, 0.016f, 0.14f, vec3(0.08f));
        mc.box({0, 0, -0.01f}, {0.02f, 0.03f, 0.008f}, kSteel);
        mc.box({0, 0.008f, -0.26f}, {0.003f, 0.035f, 0.24f}, kSteel);
        mc.box({0, 0.02f, -0.5f}, {0.003f, 0.025f, 0.03f}, kSteel, MAT_PLAIN, rx(0.4f));
        put(IT_MACHETE, mc);
        B cs;  // half coconut shell (cup)
        cs.sphere({0, 0, 0}, {0.1f, 0.05f, 0.1f}, vec3(0.35f, 0.22f, 0.1f), MAT_BARK);
        cs.cylY({0, 0.045f, 0}, 0.088f, 0.008f, vec3(0.92f, 0.9f, 0.82f));
        put(IT_COCONUT_SHELL, cs);
        B ml;  // medicinal leaves
        for (int k = 0; k < 3; ++k) ml.sphere({0.03f * (k - 1), 0.005f * k, 0.02f * (k % 2)}, {0.035f, 0.006f, 0.09f}, vec3(0.16f, 0.48f, 0.14f), MAT_PLAIN, 10);
        ml.cylZ({0, 0.004f, 0.12f}, 0.004f, 0.08f, vec3(0.3f, 0.45f, 0.15f));
        put(IT_MEDLEAF, ml);
        B pl;  // herbal poultice: green paste wrapped in a leaf
        pl.sphere({0, 0, 0}, {0.08f, 0.008f, 0.11f}, vec3(0.18f, 0.5f, 0.16f), MAT_PLAIN, 12);
        pl.sphere({0, 0.02f, 0}, {0.05f, 0.025f, 0.06f}, vec3(0.42f, 0.55f, 0.2f), MAT_PLAIN, 12);
        put(IT_POULTICE, pl);
        B tk;  // boar tusk: a tapering ivory crescent (overlapping ellipsoids along an arc)
        for (int k = 0; k <= 16; ++k) {
            float t = k / 16.f, ang = t * 1.9f;
            float r = 0.022f * (1.f - t * 0.85f);
            vec3 c(0, 0.09f * (1.f - std::cos(ang)), 0.09f - 0.09f * std::sin(ang) * 1.6f);
            tk.sphere(c, vec3(r * 0.85f, r, r * 1.4f), vec3(0.94f, 0.9f, 0.8f) * (0.85f + 0.15f * t), MAT_PLAIN, 10);
        }
        put(IT_TUSK, tk);
        B cl;
        cl.box({0, 0, 0}, {0.2f, 0.03f, 0.15f}, vec3(0.9f, 0.88f, 0.8f));
        put(IT_CLOTH, cl);
        B mp;
        mp.box({0, 0, 0}, {0.3f, 0.006f, 0.2f}, vec3(0.8f), MAT_RUST);
        put(IT_METALPLATE, mp);
        B tu;
        tu.torus({0, 0, 0}, 0.12f, 0.01f, kBlack);
        put(IT_TUBING, tu);
        B bt;
        bt.box({0, 0, 0}, {0.13f, 0.1f, 0.09f}, vec3(0.1f));
        bt.cylY({0.07f, 0.1f, 0}, 0.012f, 0.02f, kRed);
        bt.cylY({-0.07f, 0.1f, 0}, 0.012f, 0.02f, kDark);
        put(IT_BATTERY, bt);
        B pr;
        pr.cylZ({0, 0, 0.06f}, 0.06f, 0.12f, kSilver);
        pr.box({0, 0.45f, 0}, {0.03f, 0.45f, 0.01f}, kBlack, MAT_PLAIN, rz(0.25f));
        pr.box({0, -0.45f, 0}, {0.03f, 0.45f, 0.01f}, kBlack, MAT_PLAIN, rz(0.1f));
        put(IT_PROPELLER, pr);
        B ta;
        ta.torus({0, 0, 0}, 0.04f, 0.02f, vec3(0.6f));
        put(IT_TAPE, ta);
        B re;
        re.sphere({0, 0, 0}, vec3(0.02f), vec3(0.8f, 0.55f, 0.1f));
        put(IT_RESIN, re);
        B ja;
        ja.box({0, 0, 0}, {0.22f, 0.02f, 0.18f}, vec3(0.2f, 0.3f, 0.5f));
        ja.box({0.05f, 0.021f, 0.05f}, {0.05f, 0.001f, 0.04f}, vec3(0.4f, 0.03f, 0.03f));
        put(IT_JACKET_SCRAP, ja);
        B fc;
        fc.cylZ({0, 0, 0.08f}, 0.018f, 0.16f, vec3(0.4f, 0.1f, 0.08f));
        put(IT_FLARE_CASING, fc);
        B wa;
        wa.box({0, 0, 0}, {0.05f, 0.008f, 0.04f}, vec3(0.3f, 0.2f, 0.1f));
        put(IT_WALLET, wa);
    }
    // ---------------- world props ----------------
    {
        B b;  // trash bin
        b.cylY({0, 0, 0}, 0.32f, 0.95f, vec3(0.15f, 0.35f, 0.2f), MAT_RUST, 0.3f, 16);
        b.cylY({0, 0.95f, 0}, 0.34f, 0.06f, vec3(0.1f, 0.25f, 0.15f), MAT_PLAIN, -1, 16);
        putN("bin", b);
        B c;  // campfire stones + logs
        for (int k = 0; k < 9; ++k) {
            float a = k * 2 * PI / 9;
            c.sphere({std::cos(a) * 0.45f, 0.05f, std::sin(a) * 0.45f}, {0.11f, 0.08f, 0.09f}, vec3(0.45f), MAT_ROCK, 8);
        }
        for (int k = 0; k < 4; ++k) {
            c.xf = ry(k * PI / 2 + 0.3f);
            c.cylZ({0, 0.12f, 0.3f}, 0.045f, 0.55f, vec3(0.35f, 0.22f, 0.12f), MAT_BARK, -1, 8);
            c.xf = mat4(1);
        }
        c.cylY({0, 0, 0}, 0.3f, 0.02f, vec3(0.08f), MAT_PLAIN, -1, 12);
        putN("campfire", c);
        B cr;
        cr.box({0, 0.3f, 0}, {0.4f, 0.3f, 0.3f}, vec3(0.75f, 0.6f, 0.4f), MAT_PLANKS);
        putN("crate", cr);
        B ch;  // treasure chest
        ch.box({0, 0.2f, 0}, {0.35f, 0.2f, 0.22f}, vec3(0.45f, 0.3f, 0.15f), MAT_PLANKS);
        ch.box({0, 0.45f, 0}, {0.36f, 0.06f, 0.23f}, vec3(0.4f, 0.27f, 0.13f), MAT_PLANKS);
        for (int s = -1; s <= 1; s += 2) ch.box({s * 0.25f, 0.25f, 0}, {0.02f, 0.26f, 0.235f}, kBrass, MAT_RUST);
        putN("chest", ch);
        B dm;  // dig mound
        dm.sphere({0, 0, 0}, {0.35f, 0.08f, 0.35f}, vec3(0.75f, 0.65f, 0.45f), MAT_SAND, 10);
        putN("mound", dm);
        B buoy;
        buoy.cylY({0, -0.4f, 0}, 0.3f, 0.8f, kOrange, MAT_PLAIN, -1, 14);
        buoy.cylY({0, 0.4f, 0}, 0.05f, 0.9f, kDark);
        buoy.box({0, 1.35f, 0}, {0.2f, 0.12f, 0.01f}, vec3(0.9f, 0.1f, 0.1f));
        putN("buoy", buoy);
        B fl;  // dive flag float
        fl.cylY({0, 0, 0}, 0.12f, 0.1f, kRed);
        fl.cylY({0, 0.1f, 0}, 0.01f, 0.8f, kDark);
        fl.box({0.15f, 0.75f, 0}, {0.15f, 0.1f, 0.005f}, kRed);
        fl.box({0.15f, 0.75f, 0}, {0.16f, 0.015f, 0.006f}, vec3(1), MAT_PLAIN, rz(0.55f));
        putN("diveflag", fl);
    }
}

const Mesh* item(int id) {
    auto it = g_items.find(id);
    return it != g_items.end() ? it->second.get() : &g_fallback;
}

const Mesh* get(const std::string& n) {
    auto it = g_named.find(n);
    return it != g_named.end() ? it->second.get() : &g_fallback;
}

glm::mat4 handOffset(int id) {
    // hand bone: forearm direction = local -Y; palm faces the body. Grip ~9 cm below the wrist.
    mat4 base = glm::translate(mat4(1), vec3(0, -0.085f, -0.01f)) * glm::rotate(mat4(1), -PI / 2, vec3(1, 0, 0));
    switch (id) {
        case IT_ROD: return base * glm::rotate(mat4(1), 0.35f, vec3(1, 0, 0));
        case IT_DETECTOR: return base * glm::translate(mat4(1), vec3(0, 0, 0.12f)) * glm::rotate(mat4(1), 0.15f, vec3(1, 0, 0));
        case IT_SCOOP: return base * glm::translate(mat4(1), vec3(0, 0, 0.35f));
        case IT_HATCHET:
        case IT_KNIFE:
        case IT_STONE_KNIFE:
        case IT_MACHETE: return base * glm::rotate(mat4(1), 0.45f, vec3(1, 0, 0));  // blade angled down-forward: reads from behind
        case IT_TORCH:
        case IT_FLASHLIGHT: return base * glm::rotate(mat4(1), 1.2f, vec3(1, 0, 0));
        case IT_PHONE: return glm::translate(mat4(1), vec3(0, -0.09f, -0.02f)) * glm::rotate(mat4(1), PI / 2, vec3(0, 0, 1));
        case IT_TRASHBAG: return glm::translate(mat4(1), vec3(0, -0.1f, 0));
        case IT_SPEAR: return base * glm::translate(mat4(1), vec3(0, 0, -0.1f));
        default: return base;
    }
}

// Registers (or replaces) the mesh of an item; used by systems that add items (survival).
void define(int id, Mesh&& m) { g_items[id] = std::make_unique<Mesh>(std::move(m)); }

float groundScale(int id) {
    if (isTreasure(id) || id == IT_CAP || id == IT_NAIL || id == IT_HOOK_RUSTY) return 1.6f;  // slightly exaggerated so they read
    return 1.f;
}

}  // namespace props

// ---------------------------------------------------------------------------------------------
// Real models for items. Each entry: model folder, and the rotation that takes the model's own
// frame to the item convention (-Z forward / business end, +Y up). The model is then scaled to the
// procedural mesh's longest side and centred on it, so hand offsets and ground placement still fit.
namespace props {
namespace {
struct RealItem {
    int id;
    const char* model;
    glm::vec3 rot;   // euler XYZ (radians), applied to the model first
    float size = 1.f; // multiplier on the fitted size
};
const float H = 1.5707963f;
const RealItem kRealItems[] = {
    {IT_DETECTOR, "metal_detector", {-0.912f, 2 * H, 0}},  // stands tilted: lay the shaft level, coil forward
    {IT_RIFLE, "bolt_action_rifle_7_62", {0, H, 0}, 1.15f},
    {IT_FLAREGUN, "pistol", {0, H, 0}, 1.1f},
    {IT_PISTOL_RELIC, "pistol", {0, H, 0}},
    {IT_KNIFE, "fish_knife", {-H, 0, 0}},
    {IT_MACHETE, "machete", {-H, 0, 0}},
    {IT_HATCHET, "hatchet", {-H, 0, 0}},
    {IT_SCOOP, "rusted_spade_01", {H, 0, 0}},
    {IT_FLASHLIGHT, "vintage_flashlight", {0, 2 * H, 0}},
    {IT_AMMO, "ammo_box", {0, 0, 0}, 1.4f},
    {IT_TRASHBAG, "trashbag", {0, 0, 0}},
    {IT_FIRSTAID, "medical_box", {0, 0, 0}},
    {IT_TOOLKIT, "metal_toolbox", {0, 0, 0}},
    {IT_JERRYCAN, "metal_jerrycan", {0, 0, 0}},
    {IT_FUEL, "metal_jerrycan", {0, 0, 0}},
    {IT_BANDAGE, "medical_tape", {0, 0, 0}, 1.5f},
    {IT_NOTEBOOK, "binder_notebook", {0, 0, 0}},
    {IT_CAN, "can_rusted", {0, 0, 0}},
    {IT_COMPASS, "seadogs_compass", {0, 0, 0}},
    {IT_WATCH, "pocket_watch", {0, 0, 0}},
    {IT_BANANA, "bananas", {0, 0, 0}},
    {IT_APPLE, "food_apple_01", {0, 0, 0}},
    {IT_BEANS, "russian_food_cans_01", {0, 0, 0}},
    {IT_WATER, "plastic_bottle_gallon", {0, 0, 0}},
};
struct Fitted {
    const Model* m = nullptr;
    glm::mat4 fit{1.f};
};
std::map<int, Fitted> g_fitted;
}  // namespace

const Model* itemModel(int id, glm::mat4* fit) {
    auto it = g_fitted.find(id);
    if (it == g_fitted.end()) {
        Fitted f;
        for (const RealItem& r : kRealItems) {
            if (r.id != id) continue;
            const Model* m = models::get(r.model);
            if (!m) break;
            mat4 R = glm::rotate(mat4(1), r.rot.z, vec3(0, 0, 1)) * glm::rotate(mat4(1), r.rot.y, vec3(0, 1, 0)) * glm::rotate(mat4(1), r.rot.x, vec3(1, 0, 0));
            vec3 lo(1e9f), hi(-1e9f);
            for (int c = 0; c < 8; ++c) {
                vec3 p((c & 1) ? m->bmax.x : m->bmin.x, (c & 2) ? m->bmax.y : m->bmin.y, (c & 4) ? m->bmax.z : m->bmin.z);
                p = vec3(R * glm::vec4(p, 1));
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            const Mesh* pm = item(id);
            vec3 ms = hi - lo, ps = pm->bmax - pm->bmin;
            float mL = std::max({ms.x, ms.y, ms.z}), pL = std::max({ps.x, ps.y, ps.z});
            float s = (mL > 1e-4f && pL > 1e-4f) ? r.size * pL / mL : 1.f;
            vec3 pc = (pm->bmin + pm->bmax) * 0.5f, mc = (lo + hi) * 0.5f;
            f.m = m;
            f.fit = glm::translate(mat4(1), pc) * glm::scale(mat4(1), vec3(s)) * glm::translate(mat4(1), -mc) * R;
            break;
        }
        it = g_fitted.emplace(id, f).first;
    }
    if (fit) *fit = it->second.fit;
    return it->second.m;
}

void drawItem(RenderList& list, int id, const glm::mat4& M, bool shadows) {
    glm::mat4 fit;
    if (const Model* m = itemModel(id, &fit)) {
        size_t n0 = list.items.size();
        m->submit(list, M * fit, 0);
        if (!shadows)
            for (size_t k = n0; k < list.items.size(); ++k) list.items[k].mat.castShadow = false;
        return;
    }
    DrawItem d;
    d.mesh = item(id);
    d.model = M;
    d.world = true;
    d.mat.castShadow = shadows;
    list.items.push_back(d);
}
}  // namespace props
