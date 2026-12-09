// Save / load: small text files in the user folder. Slot 0 is the autosave (written after every
// objective), slots 1..5 are the player's own saves.
// The story is checkpointed by chapter + step: loading restarts the chapter and fast-forwards through
// the finished steps (their skip handlers put the world in the right state), enters the current step,
// then restores the exact moment: position, time of day, vehicles, containers, items, needs, counters.
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "game/story.h"
#include "ui/ui.h"
#include "vehicles/vehicles.h"

namespace {
std::string savePath(int slot) {
    return paths::userDir() + (slot <= 0 ? std::string("/savegame.txt") : "/save" + std::to_string(slot) + ".txt");
}
void writeInv(std::ostream& f, const Inventory& inv) {
    f << inv.s.size();
    for (const Stack& s : inv.s) f << " " << s.id << " " << s.count << " " << s.q;
}
std::vector<Stack> readInv(std::istream& s) {
    std::vector<Stack> out;
    size_t n = 0;
    s >> n;
    for (size_t k = 0; k < n && s; ++k) {
        Stack st;
        s >> st.id >> st.count >> st.q;
        if (s && st.id > IT_NONE && st.id < IT_COUNT && st.count > 0) out.push_back(st);
    }
    return out;
}
void writeV3(std::ostream& f, const glm::vec3& v) { f << " " << v.x << " " << v.y << " " << v.z; }
glm::vec3 readV3(std::istream& s) {
    glm::vec3 v(0);
    s >> v.x >> v.y >> v.z;
    return v;
}
// Anything after the name (which may contain spaces) on a "cont" line: "cont <len> <name> <inventory>".
}  // namespace

bool Game::hasSave(int slot) const {
    std::ifstream f(savePath(slot));
    return f.good();
}

std::string Game::saveInfo(int slot) const {
    std::ifstream f(savePath(slot));
    std::string line;
    while (std::getline(f, line))
        if (line.rfind("info ", 0) == 0) return line.substr(5);
    return "";
}

bool Game::saveGame(int slot, bool quiet) {
    if (mode_ != Mode::Play || st_.chapter < 0) return false;
    std::ofstream f(savePath(slot), std::ios::trunc);
    if (!f) {
        logWarn("save failed: %s", savePath(slot).c_str());
        return false;
    }
    std::time_t now = std::time(nullptr);
    char when[64], clock[16];
    std::strftime(when, sizeof when, "%d %b, %H:%M", std::localtime(&now));
    int hh = (int)env_.hours, mm = (int)((env_.hours - hh) * 60.f);
    std::snprintf(clock, sizeof clock, "%02d:%02d", hh, mm);
    std::string obj = st_.step < (int)st_.steps.size() ? st_.steps[st_.step].objective : "";
    if (obj.size() > 46) obj = obj.substr(0, 44) + "..";
    f << "info " << story::chapterName(st_.chapter) << "  (" << clock << ")  " << obj << "  -  saved " << when << "\n";
    f << "version 2\n";
    f << "chapter " << st_.chapter << "\n";
    f << "step " << st_.step << "\n";
    f << "money " << player_.money << "\n";
    const Appearance& a = creatorLook_;
    f << "look " << a.female << " " << a.skinTone << " " << a.hairStyle << " " << a.hairColor << " " << a.topColor << " " << a.bottomColor
      << " " << (int)a.outfit << " " << a.height << " " << a.build << " " << a.avatar << "\n";
    const Needs& n = player_.needs;
    f << "needs " << n.hunger << " " << n.thirst << " " << n.energy << " " << n.health << "\n";
    f << "pouch ";
    writeInv(f, player_.pouch);
    f << "\n";
    f << "trash ";
    writeInv(f, player_.trashBag);
    f << "\n";
    f << "cargo ";
    writeInv(f, st_.cargo);
    f << "\n";
    // the exact moment
    f << "time " << env_.hours << " " << day_ << "\n";
    f << "player";
    writeV3(f, player_.pos);
    f << " " << player_.yaw << " " << player_.camYaw << " " << player_.camPitch << " " << (int)player_.state << "\n";
    f << "garage " << garageTarget_ << "\n";
    f << "drive " << veh::driving() << "\n";
    for (int k = 0; k < veh::COUNT; ++k) {
        const veh::Vehicle& v = veh::get((veh::Kind)k);
        f << "veh " << k;
        writeV3(f, v.pos);
        f << " " << v.yaw << " " << v.fuel << " " << v.damage << " " << v.present << " " << v.hitched << " " << v.onTrailer << " " << v.gear
          << " " << v.manual << "\n";
    }
    f << "counters " << K_COUNTERS;
    for (int c : st_.counters) f << " " << c;
    f << "\n";
    f << "flags " << st_.license << " " << st_.planeOwned << " " << st_.notebook << " " << st_.shelter << " " << st_.shelter2 << " "
      << st_.rainCollector << " " << st_.smokeRack << " " << st_.rainWater << " " << st_.repaired[0] << " " << st_.repaired[1] << " "
      << st_.repaired[2] << " " << st_.repaired[3] << " " << st_.fueled << " " << st_.fines << "\n";
    for (const Container& c : containers_) {
        f << "cont " << c.name.size() << " " << c.name << " ";
        writeInv(f, c.inv);
        f << "\n";
    }
    if (!quiet) ui::toast(slot <= 0 ? "Autosaved" : "Saved to slot " + std::to_string(slot), story::chapterName(st_.chapter), ui::kGreen, 2.5f);
    if (slot <= 0) {
        savedChapter_ = st_.chapter;
        savedStep_ = st_.step;
    }
    return true;
}

bool Game::loadGame(int slot) {
    std::ifstream f(savePath(slot));
    if (!f) return false;
    std::vector<std::string> lines;
    for (std::string line; std::getline(f, line);) lines.push_back(line);
    int chapter = -1, step = 0;
    for (const std::string& line : lines) {
        std::istringstream s(line);
        std::string key;
        s >> key;
        if (key == "chapter") s >> chapter;
        else if (key == "step") s >> step;
        else if (key == "look") {
            Appearance& a = creatorLook_;
            int outfit = 0;
            s >> a.female >> a.skinTone >> a.hairStyle >> a.hairColor >> a.topColor >> a.bottomColor >> outfit >> a.height >> a.build >> a.avatar;
            a.outfit = (Outfit)outfit;
        }
    }
    if (chapter < 0 || chapter >= story::chapterCount()) return false;
    logInfo("load slot %d: chapter %d step %d", slot, chapter, step);
    // 1) rebuild the story world up to the saved objective and enter it
    startChapter(chapter);
    if (step > 0) skipSteps(step);
    if (st_.cs.running()) st_.cs.finish();
    updateStory(0.f);
    if (st_.cs.running()) st_.cs.finish();
    // 2) put back the exact moment
    int drive = -1;
    bool exact = false;
    for (const std::string& line : lines) {
        std::istringstream s(line);
        std::string key;
        s >> key;
        if (key == "money") s >> player_.money;
        else if (key == "needs") {
            Needs& n = player_.needs;
            s >> n.hunger >> n.thirst >> n.energy >> n.health;
            n.health = std::max(30.f, n.health);
        } else if (key == "pouch") player_.pouch.s = readInv(s);
        else if (key == "trash") player_.trashBag.s = readInv(s);
        else if (key == "cargo") st_.cargo.s = readInv(s);
        else if (key == "time") {
            float h = env_.hours;
            int d = day_;
            if (s >> h >> d) env_.hours = h, day_ = d;
        } else if (key == "player") {
            glm::vec3 p = readV3(s);
            float yaw = 0, cy = 0, cp = -0.15f;
            int state = 0;
            if (s >> yaw >> cy >> cp >> state) {
                // cancel the chapter's wake-up-in-bed intro (it would teleport us home when it ends)
                wakeTimer_ = 0;
                sleepTarget_ = -1;
                fx_.fade = 0;
                fx_.blink = 0;
                player_.teleport(p, yaw);
                player_.camYaw = cy;
                player_.camPitch = cp;
                player_.state = state == (int)PState::Swim ? PState::Swim : PState::Walk;
                exact = true;
            }
        } else if (key == "garage") {
            float g = 0;
            if (s >> g) garageTarget_ = garageOpen_ = g;
        } else if (key == "drive") s >> drive;
        else if (key == "veh") {
            int k = -1;
            s >> k;
            glm::vec3 p = readV3(s);
            float yaw = 0, fuel = 1, dmg = 0;
            int present = 1, hitched = 0, onTrailer = 0, gear = 1, manual = 0;
            if (k < 0 || k >= veh::COUNT || !(s >> yaw >> fuel >> dmg >> present >> hitched >> onTrailer >> gear >> manual)) continue;
            veh::Vehicle& v = veh::get((veh::Kind)k);
            if (present) veh::place((veh::Kind)k, p, yaw);
            v.pos = p;  // keep the saved height too (boats afloat, plane parked)
            v.present = present;
            v.fuel = fuel;
            v.damage = dmg;
            v.hitched = hitched;
            v.onTrailer = onTrailer;
            v.gear = gear;
            v.manual = manual;
        } else if (key == "counters") {
            int n = 0;
            s >> n;
            for (int i = 0; i < n && s; ++i) {
                int c = 0;
                s >> c;
                if (s && i < K_COUNTERS) st_.counters[i] = c;
            }
        } else if (key == "flags") {
            s >> st_.license >> st_.planeOwned >> st_.notebook >> st_.shelter >> st_.shelter2 >> st_.rainCollector >> st_.smokeRack >> st_.rainWater >>
                st_.repaired[0] >> st_.repaired[1] >> st_.repaired[2] >> st_.repaired[3] >> st_.fueled >> st_.fines;
        } else if (key == "cont") {
            size_t len = 0;
            s >> len;
            s.get();
            std::string name(len, ' ');
            s.read(name.data(), (std::streamsize)len);
            auto items = readInv(s);
            for (Container& c : containers_)
                if (c.name == name) c.inv.s = items;
        }
    }
    if (exact && drive >= 0 && drive < veh::COUNT && veh::driving() != drive) {
        if (veh::isDriving()) veh::exit(*this);
        veh::enter(*this, (veh::Kind)drive);
    } else if (exact && drive < 0 && veh::isDriving()) {
        glm::vec3 p = player_.pos;
        float y = player_.yaw;
        veh::exit(*this);
        player_.teleport(p, y);
    }
    savedChapter_ = st_.chapter;
    savedStep_ = st_.step;
    ui::toast(slot <= 0 ? "Autosave loaded" : "Slot " + std::to_string(slot) + " loaded", story::chapterName(chapter), ui::kAccent, 3.f);
    return true;
}
