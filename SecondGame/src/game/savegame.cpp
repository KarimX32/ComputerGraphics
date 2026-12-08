// Save / load: a small text file in the user folder. The story is checkpointed by chapter + step:
// loading restarts the chapter and fast-forwards through the finished steps (their skip handlers put
// the world in the right state), then restores money, pouch, needs and the character's look.
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "game/story.h"
#include "ui/ui.h"

namespace {
std::string savePath() { return paths::userDir() + "/savegame.txt"; }
}  // namespace

bool Game::hasSave() const {
    std::ifstream f(savePath());
    return f.good();
}

std::string Game::saveInfo() const {
    std::ifstream f(savePath());
    std::string line;
    while (std::getline(f, line))
        if (line.rfind("info ", 0) == 0) return line.substr(5);
    return "";
}

bool Game::saveGame(bool quiet) {
    if (mode_ != Mode::Play || st_.chapter < 0) return false;
    std::ofstream f(savePath(), std::ios::trunc);
    if (!f) {
        logWarn("save failed: %s", savePath().c_str());
        return false;
    }
    std::time_t now = std::time(nullptr);
    char when[64];
    std::strftime(when, sizeof when, "%d %b, %H:%M", std::localtime(&now));
    f << "info " << story::chapterName(st_.chapter) << "  -  saved " << when << "\n";
    f << "chapter " << st_.chapter << "\n";
    f << "step " << st_.step << "\n";
    f << "money " << player_.money << "\n";
    const Appearance& a = creatorLook_;
    f << "look " << a.female << " " << a.skinTone << " " << a.hairStyle << " " << a.hairColor << " " << a.topColor << " " << a.bottomColor
      << " " << (int)a.outfit << " " << a.height << " " << a.build << " " << a.avatar << "\n";
    const Needs& n = player_.needs;
    f << "needs " << n.hunger << " " << n.thirst << " " << n.energy << " " << n.health << "\n";
    f << "pouch " << player_.pouch.s.size();
    for (const Stack& s : player_.pouch.s) f << " " << s.id << " " << s.count << " " << s.q;
    f << "\n";
    if (!quiet) ui::toast("Game saved", story::chapterName(st_.chapter), ui::kGreen, 2.5f);
    savedChapter_ = st_.chapter;
    savedStep_ = st_.step;
    return true;
}

bool Game::loadGame() {
    std::ifstream f(savePath());
    if (!f) return false;
    int chapter = -1, step = 0, money = -1;
    Needs needs;
    bool haveNeeds = false;
    std::vector<Stack> pouch;
    bool havePouch = false;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string key;
        s >> key;
        if (key == "chapter") s >> chapter;
        else if (key == "step") s >> step;
        else if (key == "money") s >> money;
        else if (key == "look") {
            Appearance& a = creatorLook_;
            int outfit = 0;
            s >> a.female >> a.skinTone >> a.hairStyle >> a.hairColor >> a.topColor >> a.bottomColor >> outfit >> a.height >> a.build >> a.avatar;
            a.outfit = (Outfit)outfit;
        } else if (key == "needs") {
            s >> needs.hunger >> needs.thirst >> needs.energy >> needs.health;
            haveNeeds = true;
        } else if (key == "pouch") {
            size_t n = 0;
            s >> n;
            for (size_t k = 0; k < n && s; ++k) {
                Stack st;
                s >> st.id >> st.count >> st.q;
                if (s && st.id > IT_NONE && st.id < IT_COUNT && st.count > 0) pouch.push_back(st);
            }
            havePouch = true;
        }
    }
    if (chapter < 0 || chapter >= story::chapterCount()) return false;
    logInfo("load: chapter %d step %d", chapter, step);
    startChapter(chapter);
    if (step > 0) skipSteps(step);
    if (money >= 0) player_.money = money;
    if (havePouch) player_.pouch.s = pouch;
    if (haveNeeds) {
        player_.needs.hunger = needs.hunger;
        player_.needs.thirst = needs.thirst;
        player_.needs.energy = needs.energy;
        player_.needs.health = std::max(30.f, needs.health);
    }
    savedChapter_ = st_.chapter;
    savedStep_ = st_.step;
    ui::toast("Game loaded", story::chapterName(chapter), ui::kAccent, 3.f);
    return true;
}
