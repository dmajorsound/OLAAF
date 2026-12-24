// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The folder tracks of an import: sorting the tracks into them by their names, and adding and removing folders.

#include "importer.h"

#include <algorithm>
#include <set>
#include <utility>

#include "sort_rules.h"
#include "track_names.h"

namespace olaaf {

namespace {

// Tracks that belong together by their numbered names: "FX A 1", "FX_A_2", "fx-a3".
struct NumberedGroup {
  std::string key;   // "fxa"
  std::string shown; // "FX A"
  std::vector<Track *> tracks;
};

} // namespace

// Collects the numbered groups in a folder. Names like the folder's own ("FX 1", "FX 2") are not a group: they stay in
// the folder itself. `total` gets the number of all its tracks.
static std::vector<NumberedGroup> numberedGroups(std::vector<Track> &tracks, const Folder &folder, size_t *total) {
  std::vector<NumberedGroup> groups;
  *total = 0;
  for (Track &t : tracks) {
    if (t.group != folder.key) continue;
    (*total)++;
    std::string key, shown;
    if (!numberedGroup(t.name, &key, &shown) || key == squash(folder.name) || key == squash(folder.key)) continue;
    auto g = std::find_if(groups.begin(), groups.end(), [&](const NumberedGroup &x) { return x.key == key; });
    if (g == groups.end()) g = groups.insert(g, {key, shown, {}});
    g->tracks.push_back(&t);
  }
  return groups;
}

// A group needs two tracks and must not be the whole folder.
bool Importer::addSubFolders() {
  std::vector<Folder> all;
  for (const Folder &f : s_.folders) {
    all.push_back(f);
    size_t total = 0;
    for (const NumberedGroup &g : numberedGroups(s_.tracks, f, &total)) {
      if (g.tracks.size() < 2 || g.tracks.size() == total) continue;
      const std::string key = f.key + "/" + g.key;
      all.push_back({key, g.shown, f.color, f.key});
      for (Track *t : g.tracks) t->group = key;
    }
  }
  const bool any = all.size() > s_.folders.size();
  s_.folders = std::move(all);
  return any;
}

// Sorts every track into a folder by its name. With subFolders, numbered groups get a folder of their own inside their
// folder. When everything would land in one folder, there are no folders at all.
// Why (2026-11-26, 0.8.5, commit 7053447): sub groups were added so numbered groups (FX A 1, FX_A_2 ...) get a folder
// of their own inside DX, FX, MX or BG.
void Importer::assignDefaultFolders(bool subFolders) {
  std::set<std::string> present;
  for (Track &t : s_.tracks) {
    t.group = trackGroup(t.name);
    present.insert(t.group);
  }
  s_.folders.clear();
  for (const SortRule &r : sortRules())
    if (present.count(r.name)) s_.folders.push_back({r.name, r.name, r.color, ""});
  if (present.count("OTHER")) s_.folders.push_back({"OTHER", "OTHER", groupColor("OTHER"), ""});
  const bool subs = subFolders && addSubFolders();
  if (present.size() >= 2 || subs) return;

  // One folder for everything does not help.
  s_.folders.clear();
  for (Track &t : s_.tracks) t.group.clear();
}

// Returns the folder a track goes back to by its name, if that folder still exists: its numbered sub-folder first,
// then its folder, else "" (outside any folder).
std::string Importer::groupFor(const Track &t) const {
  const std::string top = trackGroup(t.name);
  std::string key;
  if (numberedGroup(t.name, &key, nullptr) && s_.folder(top + "/" + key)) return top + "/" + key;
  return s_.folder(top) ? top : std::string();
}

// Removes all folders and puts the tracks back in the AAF's order.
void Importer::clearFolders() {
  s_.folders.clear();
  for (auto &t : s_.tracks) t.group.clear();
  // Back in the AAF's order (uids count up in it; tracks made here come last).
  std::stable_sort(s_.tracks.begin(), s_.tracks.end(), [](const Track &a, const Track &b) { return a.uid < b.uid; });
}

// Adds a folder the user named, with the next free key (F1, F2 ...) and a color from a small palette. Returns its
// key.
std::string Importer::addFolder(const std::string &name) {
  static const uint32_t colors[] = {0x5580d4, 0x1F9A8A, 0x4E8F3A, 0xB8962E, 0xD9822B, 0xC8423B, 0xB0457E, 0x7A5AC8};
  int n = 1;
  while (s_.folder("F" + std::to_string(n))) n++;
  std::string key = "F" + std::to_string(n);
  s_.folders.push_back({key, name, colors[s_.folders.size() % std::size(colors)], ""});
  return key;
}

// Removes a folder and its sub-folders. Their tracks go into the folder around them, or outside any folder.
void Importer::removeFolder(const std::string &key) {
  const Folder *f = s_.folder(key);
  if (!f) return;
  const std::string parent = f->parent;
  std::set<std::string> gone{key};
  for (const Folder &sub : s_.folders)
    if (sub.parent == key) gone.insert(sub.key);
  for (Track &t : s_.tracks)
    if (gone.count(t.group)) t.group = parent;
  s_.folders.erase(
      std::remove_if(s_.folders.begin(), s_.folders.end(), [&](const Folder &x) { return gone.count(x.key) > 0; }),
      s_.folders.end());
}

} // namespace olaaf
