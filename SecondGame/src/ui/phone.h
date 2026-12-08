#pragma once
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "gfx/texture.h"

struct ImDrawList;
struct ImVec2;

class Player;

enum Contact { C_UNCLE, C_SAM, C_DIVESHOP, C_FISHMARKET, C_BANK, C_COUNT };

struct PhoneMessage {
    std::string text;
    bool fromMe = false;
    std::string stamp;
};

struct MapMarker {
    glm::vec2 p;
    std::string label;
    unsigned color;
    char icon;
};

// The in-game smartphone (Tab). Apps: Messages (with quick replies driven by the story),
// Maps (GPS map rendered from the world data, click to set a waypoint), Bank, Tasks, Delivery
// (groceries to the doorstep + fee), Weather, Flashlight. No signal on the island.
class Phone {
public:
    void init();
    void draw(Player& pl, float dt, const std::string& clock, int day);
    void receive(int contact, const std::string& text, const std::string& stamp, bool notify = true);
    void send(int contact, const std::string& text, const std::string& stamp);
    void setReplies(int contact, std::vector<std::string> options, std::function<void(int)> cb);
    void bank(const std::string& what, int amount);
    // Round north-up minimap for the HUD (GPS map + markers + waypoint + player arrow). Needs signal.
    void drawMinimap(Player& pl, ImDrawList* dl, ImVec2 center, float radius, float metres);
    void openApp(int app) {
        open = true;
        app_ = app;
    }

    bool open = false;
    bool signal = true;
    std::vector<std::string> tasks;           // current objectives (story)
    std::vector<MapMarker> markers;           // shops etc.
    bool hasWaypoint = false;
    glm::vec2 waypoint{0};
    std::string waypointLabel;
    bool hasPin = false;          // the player's own pin (M map / Maps app), separate from the story objective
    glm::vec2 pin{0};
    std::string pinLabel;
    void drawBigMap(Player& pl, bool& open);  // full-screen map (M)
    std::function<void(const std::vector<std::pair<int, int>>&, int)> onOrder;  // (item, qty), total
    std::function<void(bool)> onFlashlight;
    std::string weatherText = "Sunny, 27\xC2\xB0""C, light breeze";
    int unreadTotal() const;
    bool deliveryPending = false;

private:
    void drawHome(Player& pl);
    void drawMessages(Player& pl);
    void drawMap(Player& pl);
    void mapView(Player& pl, ImVec2 o, ImVec2 size, bool big);
    void drawBank(Player& pl);
    void drawTasks();
    void drawDelivery(Player& pl);
    void drawWeather();

    int app_ = 0, contact_ = -1;
    std::vector<PhoneMessage> msgs_[C_COUNT];
    int unread_[C_COUNT] = {};
    std::vector<std::string> replies_[C_COUNT];
    std::function<void(int)> replyCb_[C_COUNT];
    std::vector<std::pair<std::string, int>> ledger_;
    Texture map_;
    bool mapReady_ = false;
    float mapZoom_ = 1.f;
    glm::vec2 mapCenter_{300, -900};
    int cart_[16] = {};
    float buzz_ = 0;
};

const char* contactName(int c);
