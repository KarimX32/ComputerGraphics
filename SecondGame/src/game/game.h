#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "actors/character.h"
#include "actors/humanoid.h"
#include "game/items.h"
#include "game/player.h"
#include "game/storystate.h"
#include "gfx/camera.h"
#include "render/particles.h"
#include "render/renderer.h"
#include "ui/phone.h"
#include "world/terrain.h"
#include "world/vegetation.h"

struct GLFWwindow;

enum class Mode { Menu, Creator, Play, FreeCam };

// Something the player can use with E (built fresh every frame by the systems that own it).
struct Interaction {
    glm::vec3 pos;
    float radius = 1.6f;
    std::string text;
    std::function<void()> act;
    bool enabled = true;
    std::string key = "E";
    float priority = 0;  // wins over nearby prompts by this many "metres"
};

// An item lying in the world (drops, delivery box contents, island loot, ...).
struct WorldItem {
    glm::vec3 pos;
    float yaw = 0;
    int id = IT_NONE;
    int count = 1;
    float q = 1.f;
    bool buried = false;  // found with the metal detector (not visible until dug up)
    int tag = 0;          // story tag
};

struct Container {
    std::string name;
    glm::vec3 pos;
    Inventory inv;
};

class Game {
public:
    void init(GLFWwindow* win);
    void frame(float dt, int fbw, int fbh);
    void endFrame(int fbw, int fbh);  // after the UI is drawn (screenshots)
    bool wantsQuit() const { return quit_; }
    void setAutoShot(const std::string& path, const std::string& view, float hours, int frames) {
        shotPath_ = path;
        shotView_ = view;
        shotHours_ = hours;
        shotFrames_ = frames;
    }

    // ---- services used by gameplay systems ----
    Player& player() { return player_; }
    Phone& phone() { return phone_; }
    Particles& particles() { return particles_; }
    Environment& env() { return env_; }
    ScreenFx& fx() { return fx_; }
    Vegetation& vegetation() { return vegetation_; }
    int day() const { return day_; }
    std::string clockText() const;
    std::string stamp() const;  // "Day 2, 07:45"
    void addMoney(int amount, const std::string& why);
    bool giveItem(int id, int n = 1, float q = 1.f, bool toast = true);  // to the pouch (drops the rest)
    void dropItem(int id, int n, float q, const glm::vec3& at);
    void interact(const Interaction& i) { interactions_.push_back(i); }
    void sleepUntil(float hour, bool skipDay);
    void startChapter(int chapter);  // story.cpp (chapter select)
    // savegame.cpp: slot 0 = autosave, 1..kSaveSlots = player saves. Each keeps the exact moment
    // (story step, position, time, vehicles, containers, items, needs).
    static constexpr int kSaveSlots = 5;
    bool saveGame(int slot = 0, bool quiet = false);
    bool loadGame(int slot = 0);
    bool hasSave(int slot = 0) const;
    std::string saveInfo(int slot = 0) const;  // "Day 2: Fish (14:05) <objective> - saved 3 Dec, 14:05"
    bool anySave() const;
    void slotMenu();     // save / load slot picker (slotMenu_: 1 save, 2 load)
    int slotMenu_ = 0;
    float hours() const { return env_.hours; }
    StoryState& story() { return st_; }
    glm::vec3 spot(const std::string& name) const;  // dive/fishing spots + pois

private:
    // modes
    void startNewGame();
    void updateMenu(float dt);
    void updateCreator(float dt);
    void updatePlay(float dt);
    void updateFreeCamera(float dt);
    void applyView(const std::string& name);
    void showcasePanel();
    void pauseMenu();
    // gameplay (gameplay.cpp)
    void initGameplay();
    void homeInteractions();
    void worldItemInteractions();
    void pickInteraction();
    void drawHUD();
    void drawInventory();
    void drawBeacons();  // glowing light pillars over the objective and your map pin
    void drawContainer();
    void useItem(int slot);
    void updateNeedsFx(float dt);
    void updateTime(float dt);
    float clockRate() const;  // game minutes per real second right now (story pace + slow dusk)
    void submitWorldItems();
    void submitLab();
    void setupMarkers();

    // story (story.cpp)
    void setChapter(int c);
    void buildChapter(int c);
    void chapterSetup(int c);
    void setupIsland(int c);
    void homeMorning(int day);
    void updateStory(float dt);
    void updateStoryFlight(float dt);
    void drawCredits(float dt);
    void skipSteps(int n);
    void autoRunTick();
    void updateAudio(float dt);
    void submitSigns();
    glm::vec3 waterfallPos_{0.f, -1e6f, 0.f};
    // activities (activities.cpp)
    void initActivities();
    void updateActivities(float dt, bool controls);
    void submitActivities();
    void drawShop();
    void drawCooking();
    void drawCrafting();
    void drawActivityHUD();
    void spawnBuried(glm::vec3 c, float r, int n, const std::vector<int>& ids, int tag, bool land);
    void scatter(glm::vec3 c, float r, int id, int n, bool island);
    StoryState st_;
    bool chapterSelect_ = false;

    // ---- engine ----
    GLFWwindow* win_ = nullptr;
    Renderer renderer_;
    Terrain terrain_;
    Vegetation vegetation_;
    Particles particles_;
    Camera cam_;
    Environment env_;
    ScreenFx fx_;
    RenderList list_;
    float time_ = 0;
    uint64_t frameNo_ = 0;
    bool quit_ = false;
    float fps_ = 0, fpsAcc_ = 0;
    int fpsFrames_ = 0;
    std::string shotPath_, shotView_;
    float shotHours_ = 12.f;
    int shotFrames_ = 0;

    // ---- modes / ui ----
    Mode mode_ = Mode::Menu;
    bool showcase_ = false, paused_ = false, inventoryOpen_ = false, bigMap_ = false, iconSheet_ = false;
    float timeScale_ = 1.0f;  // game minutes per real second
    float menuT_ = 0;
    Appearance creatorLook_;
    float creatorSpin_ = 0;
    Humanoid creatorBody_;
    Character creatorAvatar_;
    bool creatorDirty_ = true;

    // ---- gameplay ----
    Player player_;
    Phone phone_;
    int day_ = 1;
    int savedChapter_ = -1, savedStep_ = -1;  // last autosave checkpoint
    float sleepFade_ = 0;  // sleeping transition
    float sleepTarget_ = -1;
    bool sleepSkipDay_ = false;
    std::vector<Interaction> interactions_;
    int bestInteraction_ = -1;
    std::vector<WorldItem> worldItems_;
    std::vector<Container> containers_;
    int openContainer_ = -1;
    int cookOpen_ = -2;  // cooking window: -2 closed, -1 kitchen stove, >= 0 campfire index
    float garageOpen_ = 0, garageTarget_ = 0;
    float deliveryTimer_ = -1;
    std::vector<std::pair<int, int>> deliveryOrder_;
    float wakeTimer_ = 0;
    float breakfastDay_ = 0;
};
