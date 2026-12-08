#pragma once
// Story / chapters (owned by the story system). The menu's chapter select calls Game::startChapter(i).
namespace story {
int chapterCount();
const char* chapterName(int i);     // "Prologue: The Dream", "Day 1: Treasure", ...
const char* chapterSubtitle(int i);
}  // namespace story
