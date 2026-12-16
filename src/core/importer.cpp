// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import pipeline (see importer.h): loading, sorting tracks into folders, finding linked media, combining .L / .R
// tracks, the event edits of the dialog, preparing the media files, and writing REAPER track chunks. Sections are
// marked with "----" lines.

#include <cstdlib>
#include "importer.h"
#include "audiofile.h"
#include "util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <map>
#include <set>

namespace olaaf {

// Lower-cases a name for matching, including the German capitals Ä, Ö and Ü ("GERÄUSCHE" = "geräusche"), which
// std::tolower leaves alone in UTF-8.
// Why (2026-11-25, commit 8803e14): sorting words are never case sensitive, umlauts included.
static std::string foldCase(const std::string &in) {
  std::string s = lower(in);
  for (size_t i = 0; i + 1 < s.size(); i++)
    if ((unsigned char)s[i] == 0xC3) {
      unsigned char &b = (unsigned char &)s[i + 1];
      if (b == 0x84 || b == 0x96 || b == 0x9C) b = (unsigned char)(b + 0x20); // Ä Ö Ü -> ä ö ü
    }
  return s;
}

// Splits a name into lower-case words at every character that is not a letter or digit (UTF-8 letters count as
// letters).
static std::vector<std::string> tokens(const std::string &name) {
  std::vector<std::string> out;
  std::string cur;
  for (unsigned char c : foldCase(name)) {
    if (std::isalnum(c) || c >= 0x80) cur += (char)c;
    else if (!cur.empty()) {
      out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// ---- Sorting tracks into folders ----
//
// The sort rules: folder name, color and the words that send a track there (the first rule that matches wins). The
// user can edit them in the dialog; they are remembered in REAPER's settings.
static std::vector<SortRule> g_rules = defaultSortRules();

// Returns the built-in rules for DX, FX, MX and BG with common English and German track words.
// Why (2026-11-25, commits f08e1ee, b81a420, 8803e14, 0aed3c1): the folders were renamed DIA, MUS, ATMO -> DX, MX, BG
// and got new colors; NT moved from BG to FX (FX is checked first, so it went there anyway); DX also takes off,
// narration, narr and voice over; MX also takes source, temp and layout.
std::vector<SortRule> defaultSortRules() {
  return {
      {"DX", 0xE8923A, {"dia",       "dx",      "dlg", "dial", "dialog",    "dialogue", "boom",      "lav",
                        "anstecker", "fr",      "vo",  "adr",  "voice",     "ot",       "o-ton",     "oton",
                        "guide",     "sprache", "mic", "off",  "narration", "narr",     "voice over"}},
      {"FX",
       0xF2A6C8,
       {"sfx",
        "fx",
        "effect",
        "effects",
        "hardfx",
        "design",
        "sd",
        "foley",
        "fol",
        "ger\xc3\xa4usche",
        "ger\xc3\xa4usch",
        "gerausche",
        "steps",
        "fs",
        "spot",
        "moves",
        "zs",
        "prop",
        "nt",
        "wildtrack"}},
      {"MX", 0x7DB4F0, {"mus", "music", "musik", "mx", "score", "song", "source", "temp", "layout"}},
      {"BG", 0x8FD48A, {"atmo", "atmos", "amb", "ambi", "ambience", "bg", "bgs", "roomtone", "rt", "at", "raum"}},
  };
}
// Turns folders saved by older OLAAF versions (DIA, MUS, ATMO and their old colors) into today's DX, FX, MX, BG. A
// color the user picked stays; only the old default colors are replaced. Returns true when something changed.
// Why (2026-11-25, commit ee611a6): choices and rules saved before the renaming should come back as today's DX, FX, MX,
// BG instead of as unknown folders.
bool migrateFolder(std::string &name, uint32_t &color) {
  static const std::pair<const char *, const char *> oldNames[] = {{"DIA", "DX"}, {"MUS", "MX"}, {"ATMO", "BG"}};
  static const uint32_t oldColors[] = {0x5580d4, 0xd9822b, 0xc8423b, 0x1f9a8a, 0x4a86e8};
  bool changed = false;
  for (auto &o : oldNames)
    if (foldCase(name) == foldCase(o.first)) {
      name = o.second;
      changed = true;
    }
  bool oldColor = std::find(std::begin(oldColors), std::end(oldColors), color & 0xffffff) != std::end(oldColors);
  if (oldColor)
    for (auto &d : defaultSortRules())
      if (d.name == name) {
        color = d.color;
        changed = true;
      }
  return changed;
}

// Sets the rules (an empty list means the defaults) and returns the rules in use.
void setSortRules(const std::vector<SortRule> &rules) { g_rules = rules.empty() ? defaultSortRules() : rules; }
const std::vector<SortRule> &sortRules() { return g_rules; }

// Writes the rules as one line for REAPER's settings: "DX|e8923a|boom,lav,...;FX|d9822b|...".
std::string sortRulesToText(const std::vector<SortRule> &rules) {
  std::string out;
  for (auto &r : rules) {
    if (!out.empty()) out += ";";
    out += r.name + "|" + strprintf("%06x", r.color & 0xffffff) + "|";
    for (size_t i = 0; i < r.words.size(); i++) out += (i ? "," : "") + r.words[i];
  }
  return out;
}

// Reads rules written by sortRulesToText. Folders of older versions are renamed and get today's words added to their
// own.
std::vector<SortRule> sortRulesFromText(const std::string &text) {
  std::vector<SortRule> out;
  size_t a = 0;
  while (a < text.size()) {
    size_t e = text.find(';', a);
    if (e == std::string::npos) e = text.size();
    std::string row = text.substr(a, e - a);
    size_t p1 = row.find('|'), p2 = p1 == std::string::npos ? p1 : row.find('|', p1 + 1);
    if (p2 != std::string::npos) {
      SortRule r;
      r.name = row.substr(0, p1);
      r.color = (uint32_t)strtoul(row.substr(p1 + 1, p2 - p1 - 1).c_str(), nullptr, 16);
      r.words = splitWords(row.substr(p2 + 1));
      if (migrateFolder(r.name, r.color)) // an older version's folder: it also gets today's words
        for (auto &d : defaultSortRules())
          if (d.name == r.name)
            for (auto &w : d.words)
              if (std::find(r.words.begin(), r.words.end(), w) == r.words.end()) r.words.push_back(w);
      if (!r.name.empty()) out.push_back(r);
    }
    a = e + 1;
  }
  return out;
}

// Splits typed words at commas or semicolons: "boom, lav,  dia" -> {"boom", "lav", "dia"} (lower case, no empty
// ones).
std::vector<std::string> splitWords(const std::string &text) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i <= text.size(); i++) {
    char c = i < text.size() ? text[i] : ',';
    if (c == ',' || c == ';') {
      size_t b = cur.find_first_not_of(" \t"), e = cur.find_last_not_of(" \t");
      if (b != std::string::npos) out.push_back(lower(cur.substr(b, e - b + 1)));
      cur.clear();
    } else cur += c;
  }
  return out;
}

// Returns the folder a track belongs in by its name, or "OTHER". Rule words with a separator ("o-ton") match anywhere
// in the name; other words must be a whole word of the name (a number may follow: "dx1"), and in a second pass words
// of four letters or more may also start a longer word ("dialogue" in "dialogueedit").
// Why (2026-11-25, commit 314f103): a number right after a word still matches (dx1, FX12, BG_2).
std::string trackGroup(const std::string &trackName) {
  auto tk = tokens(trackName);
  std::string low = foldCase(trackName); // never case sensitive
  for (auto &row : g_rules)              // words with a separator ("o-ton"): anywhere in the name
    for (auto &k : row.words)
      if (k.find_first_of(" -_.") != std::string::npos && low.find(foldCase(k)) != std::string::npos) return row.name;
  // Whole words first (so "FX Boom" is not caught by a longer word elsewhere), then word starts.
  for (int pass = 0; pass < 2; pass++)
    for (auto &row : g_rules)
      for (auto &t : tk)
        for (auto &k : row.words) {
          std::string kl = foldCase(k);
          // A number right after the word still counts: "dx1", "FX12", "BG_2".
          bool whole = t == kl || (t.size() > kl.size() && t.compare(0, kl.size(), kl) == 0 &&
                                   t.find_first_not_of("0123456789", kl.size()) == std::string::npos);
          if (pass == 0 ? whole : (kl.size() >= 4 && t.compare(0, kl.size(), kl) == 0)) return row.name;
        }
  return "OTHER";
}

// Declared here, defined with the stereo merge below.
static bool splitSide(const std::string &name, std::string *base, char *side);

// Reduces a name to lower-case letters and digits, so different spellings compare equal: "FX_A", "fx-a", "FX A" ->
// "fxa".
static std::string squash(const std::string &in) {
  std::string out;
  for (unsigned char c : foldCase(in))
    if (std::isalnum(c) || c >= 0x80) out += (char)c;
  return out;
}

// Finds the group name of a numbered track name by removing a side suffix (.L / .R), a note in brackets at the end,
// the number at the end and a number in front. "FX_A_01" -> key "fxa", shown "FX A". Returns false when nothing is
// left.
bool numberedGroup(const std::string &trackName, std::string *key, std::string *shown) {
  std::string n = trackName, b;
  char side;
  if (splitSide(n, &b, &side)) n = b; // "FX A 1.L" -> "FX A 1"
  auto sep = [](unsigned char c) { return !(std::isalnum(c) || c >= 0x80); };
  auto digit = [](unsigned char c) { return c >= '0' && c <= '9'; };
  // A note in brackets at the end: "Boom 1 (D)", "FX A 2 [M]", "Atmo 3 (Stereo)" -> "Boom 1". A number alone in
  // brackets, "FX A (6)", is the number itself.
  for (int pass = 0; pass < 2; pass++) {
    size_t z = n.find_last_not_of(" \t");
    if (z == std::string::npos || (n[z] != ')' && n[z] != ']')) break;
    size_t o = n.find_last_of(n[z] == ')' ? '(' : '[', z);
    if (o == std::string::npos || o == 0) break;
    std::string inner = n.substr(o + 1, z - o - 1);
    if (inner.find_first_not_of("0123456789 ") == std::string::npos) break;
    n.erase(o);
  }
  // The number at the end, with whatever stands around it: "FX_A_01", "FX-A (2)", "FXA3", "FX A #4".
  size_t e = n.size();
  while (e > 0 && sep((unsigned char)n[e - 1])) e--;
  size_t d = e;
  while (d > 0 && digit((unsigned char)n[d - 1])) d--;
  if (d < e && d > 0) {
    e = d;
    while (e > 0 && sep((unsigned char)n[e - 1])) e--;
  }
  // A number in front: "01 FX A", "(2)_FX_A" (only when a word follows, so "5.1 Mix" stays).
  size_t a = 0;
  while (a < e && sep((unsigned char)n[a])) a++;
  size_t a2 = a;
  while (a2 < e && digit((unsigned char)n[a2])) a2++;
  if (a2 > a && a2 < e && sep((unsigned char)n[a2])) {
    size_t a3 = a2;
    while (a3 < e && sep((unsigned char)n[a3])) a3++;
    if (a3 < e && !digit((unsigned char)n[a3])) a = a3;
  }
  // The shown name has single spaces between the words.
  std::string sh;
  bool gap = false;
  for (size_t i = a; i < e; i++) {
    unsigned char c = (unsigned char)n[i];
    if (c == '.' && i > a && i + 1 < e && digit((unsigned char)n[i - 1]) && digit((unsigned char)n[i + 1])) {
      sh += '.'; // "5.1 Mix" stays "5.1"
      continue;
    }
    if (sep(c)) {
      gap = true;
      continue;
    }
    if (gap && !sh.empty()) sh += ' ';
    gap = false;
    sh += (char)c;
  }
  std::string k = squash(sh);
  if (k.empty()) return false;
  if (key) *key = k;
  if (shown) *shown = sh;
  return true;
}

// Returns the color of a folder rule, or gray for folders without a rule (OTHER and folders the user added).
uint32_t groupColor(const std::string &g) {
  for (auto &r : g_rules)
    if (r.name == g) return r.color;
  return 0x6B7480;
}

// Finds a folder by its key (declared in model.h).
Folder *Session::folder(const std::string &key) {
  for (auto &f : folders)
    if (f.key == key) return &f;
  return nullptr;
}

// Sorts every track into a folder by its name. With subFolders, numbered groups of at least two tracks get a folder
// of their own inside their folder, unless the group is the whole folder. When everything would land in one folder,
// there are no folders at all.
// Why (2026-11-26, 0.8.5, commit 7053447): sub groups were added so numbered groups (FX A 1, FX_A_2 ...) get a folder
// of their own inside DX, FX, MX or BG.
void Importer::assignDefaultFolders(bool subFolders) {
  std::set<std::string> present;
  for (auto &t : s_.tracks) present.insert(trackGroup(t.name));
  s_.folders.clear();
  for (auto &r : g_rules)
    if (present.count(r.name)) s_.folders.push_back({r.name, r.name, r.color, ""});
  if (present.count("OTHER")) s_.folders.push_back({"OTHER", "OTHER", groupColor("OTHER"), ""});
  for (auto &t : s_.tracks) t.group = trackGroup(t.name);
  int subs = 0;
  if (subFolders) {
    // Numbered groups inside each folder: "FX A 1", "FX_A_2", "fx-a3" -> FX > FX A. A group needs two tracks and must
    // not be the whole folder; names like the folder's own ("FX 1", "FX 2") stay in the folder itself.
    std::vector<Folder> all;
    for (auto &f : s_.folders) {
      all.push_back(f);
      std::set<std::string> plain{squash(f.name), squash(f.key)};
      std::vector<std::string> keys;
      std::map<std::string, std::string> shownOf;
      std::map<std::string, int> count;
      int total = 0;
      for (auto &t : s_.tracks) {
        if (t.group != f.key) continue;
        total++;
        std::string k, sh;
        if (!numberedGroup(t.name, &k, &sh) || plain.count(k)) continue;
        if (!count[k]++) {
          keys.push_back(k);
          shownOf[k] = sh;
        }
      }
      for (auto &k : keys) {
        if (count[k] < 2 || count[k] == total) continue;
        std::string sk = f.key + "/" + k;
        all.push_back({sk, shownOf[k], f.color, f.key});
        subs++;
        for (auto &t : s_.tracks) {
          std::string tk;
          if (t.group == f.key && numberedGroup(t.name, &tk, nullptr) && tk == k) t.group = sk;
        }
      }
    }
    s_.folders = std::move(all);
  }
  // One folder for everything does not help.
  if (present.size() < 2 && subs == 0) {
    s_.folders.clear();
    for (auto &t : s_.tracks) t.group.clear();
  }
}

// Returns the folder a track goes back to by its name, if that folder still exists: its numbered sub-folder first,
// then its folder, else "" (outside any folder).
std::string Importer::groupFor(const Track &t) const {
  auto has = [&](const std::string &key) {
    for (auto &f : s_.folders)
      if (f.key == key) return true;
    return false;
  };
  std::string top = trackGroup(t.name), k;
  if (numberedGroup(t.name, &k, nullptr) && has(top + "/" + k)) return top + "/" + k;
  return has(top) ? top : std::string();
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
  static const uint32_t pal[] = {0x5580d4, 0x1F9A8A, 0x4E8F3A, 0xB8962E, 0xD9822B, 0xC8423B, 0xB0457E, 0x7A5AC8};
  int n = 1;
  while (s_.folder("F" + std::to_string(n))) n++;
  std::string key = "F" + std::to_string(n);
  s_.folders.push_back({key, name, pal[(s_.folders.size()) % 8], ""});
  return key;
}

// Removes a folder and its sub-folders. Their tracks go into the folder around them, or outside any folder.
void Importer::removeFolder(const std::string &key) {
  std::string parent;
  for (auto &f : s_.folders)
    if (f.key == key) parent = f.parent;
  std::set<std::string> gone{key};
  for (auto &f : s_.folders)
    if (f.parent == key) gone.insert(f.key);
  s_.folders.erase(
      std::remove_if(s_.folders.begin(), s_.folders.end(), [&](const Folder &f) { return gone.count(f.key) > 0; }),
      s_.folders.end());
  for (auto &t : s_.tracks)
    if (gone.count(t.group)) t.group = parent; // out of a sub-folder: into the folder around it
}

// ---- Embedded audio ----
//
// Returns a folder name for an AAF's unpacked embedded audio: a hash of its path, size and date, so a changed AAF
// gets a new folder.
std::string embeddedCacheName(const std::string &aafPath) {
  uint64_t size = 0, h = 1469598103934665603ull;
  int64_t changed = 0;
  fileStamp(aafPath, &size, &changed);
  for (unsigned char c : lower(aafPath) + strprintf("|%llu|%lld", (unsigned long long)size, (long long)changed))
    h = (h ^ c) * 1099511628211ull;
  return strprintf("%016llx", (unsigned long long)h);
}

// Counts the embedded files that have no preview file yet, and their size in bytes (for the question whether to
// unpack them).
int Importer::embeddedCount(uint64_t *bytes) const {
  int n = 0;
  uint64_t b = 0;
  for (auto &m : s_.media)
    if (m.kind == MediaKind::Embedded && m.foundPath.empty()) {
      n++;
      b += (uint64_t)std::max<int64_t>(0, m.length) * (uint64_t)std::max(1, m.channels) *
           (uint64_t)(std::max(8, m.bits) / 8);
    }
  if (bytes) *bytes = b;
  return n;
}

// Unpacks one embedded file into `dir` for the dialog's waveforms and listening. Returns its path, or "".
std::string Importer::extractEmbeddedPreview(int media, const std::string &dir) {
  if (!aaf_ || media < 0 || media >= (int)s_.media.size() || !makeDirs(dir)) return "";
  return aaf_->extractEmbedded(s_.media[(size_t)media], dir);
}

// Uses an earlier, complete unpacking: index.txt has one line per embedded file, "media index <tab> file name". Only
// when every embedded file is listed and still there are the paths taken over.
bool Importer::loadEmbeddedCache(const std::string &dir) {
  FILE *f = openUtf8(joinPath(dir, "index.txt"), "rb");
  if (!f) return false;
  std::map<int, std::string> got;
  char line[4096];
  while (fgets(line, sizeof(line), f)) {
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    std::string name = tab + 1;
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) name.pop_back();
    got[atoi(line)] = joinPath(dir, name);
  }
  fclose(f);
  for (size_t i = 0; i < s_.media.size(); i++)
    if (s_.media[i].kind == MediaKind::Embedded && (!got.count((int)i) || !fileExists(got[(int)i]))) return false;
  for (size_t i = 0; i < s_.media.size(); i++)
    if (s_.media[i].kind == MediaKind::Embedded) s_.media[i].foundPath = got[(int)i];
  return true;
}

// Writes index.txt for a complete unpacking (nothing when any embedded file is still missing).
void Importer::saveEmbeddedCache(const std::string &dir) const {
  std::string text;
  for (size_t i = 0; i < s_.media.size(); i++) {
    if (s_.media[i].kind != MediaKind::Embedded) continue;
    if (s_.media[i].foundPath.empty()) return; // not complete: no index
    text += strprintf("%d\t", (int)i) + baseName(s_.media[i].foundPath) + "\n";
  }
  if (text.empty()) return;
  if (FILE *f = openUtf8(joinPath(dir, "index.txt"), "wb")) {
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
  }
}

// ---- Loading ----
//
// Returns the default audio subfolder name: the composition's (or the AAF's) name plus "_Audio".
std::string defaultSubdir(const Session &s) {
  return safeFileName((s.name.empty() ? stemName(s.aafPath) : s.name) + "_Audio");
}

// Reads an AAF into a fresh session and numbers its clips and tracks. Returns false with a message in `error` when
// the file can't be read.
bool Importer::load(const std::string &aafPath, const ImportOptions &opt, std::string *error) {
  s_ = Session();
  unmerged_.clear();
  haveUnmerged_ = false;
  aaf_.reset(new AafFile());
  if (!aaf_->load(aafPath, opt.read, &s_, error)) return false;
  int id = 1;
  for (auto &t : s_.tracks) {
    t.aafName = t.name;
    for (auto &c : t.clips) c.id = id++;
  }
  // No sorting on its own: the tracks come in as the AAF has them ("Sort" in the dialog sorts them).
  // Why (2026-11-25, commit 47c21b0): tracks used to be sorted into folders on import. Now they come in the AAF's order
  // and the Sort button sorts them; Unsort takes it back.
  assignUids();
  return true;
}

// ------------------------------------------------------------------ Locate

// Finds every linked media file and the video on disk. A file is first looked for at the path in the AAF (also
// without the macOS volume name, or under /Volumes); otherwise by its name in the search folders, the AAF's folder
// and the folder around it, matching exactly (ignoring case) and then loosely (spaces, "_" and "-" count as equal).
// Embedded audio is skipped; nothing is written.
void Importer::locateMedia(const ImportOptions &opt) {
  std::vector<std::pair<std::string, std::string>> index;
  // Where to look, in this order (the first match of a name wins): the folders the user pointed to, the AAF's folder,
  // then the folder around it (an AAF often sits in its own subfolder next to "Audio Files" or "Media"), each with
  // all their subfolders.
  for (auto &f : opt.searchFolders) indexFolder(f, 12, &index);
  std::string aafDir = dirName(s_.aafPath);
  indexFolder(aafDir, 8, &index);
  std::string parent = dirName(aafDir);
  // True for a folder too wide to walk: a disk, /Users, a home folder or one of its standard folders.
  auto broad = [](const std::string &d) {
    if (d.empty() || d == "/" || d == "/Volumes" || d == "/Users" || d == "/home") return true;
    if (d.size() <= 3 && d.size() >= 2 && d[1] == ':') return true; // C:\ ...
    const char *home = getenv("HOME");
    if (!home) home = getenv("USERPROFILE");
    // The home folder itself and its big standard folders.
    // Why (2026-11-23, 0.6.0, commit 508bb39): the broad media search was limited to typical user folders to make it
    // faster.
    if (home) {
      std::string h = home;
      for (const char *sub : {"", "/Desktop", "/Documents", "/Downloads", "/Music", "/Movies", "/Pictures", "/Videos"})
        if (d == h + sub || d == h + sub + "/") return true;
    }
    int depth = 0;
    for (char c : d) depth += c == '/' || c == '\\';
    return depth < 2;
  };
  if (!broad(parent) && parent != aafDir) indexFolder(parent, 6, &index, 150000);
  // Exact (case-insensitive) name, then a loose name where spaces, _ and - count as equal (files copied through some
  // tools or uploads lose their spaces).
  auto loose = [](const std::string &n) {
    std::string o;
    for (char c : n) o += (c == ' ' || c == '-' || c == '_') ? '_' : c;
    return o;
  };
  std::map<std::string, std::string> byName, byLoose;
  for (auto &e : index) {
    byName.emplace(e.first, e.second);
    byLoose.emplace(loose(e.first), e.second);
  }

  // Finds a file for a URI: at its path (also without the volume name or under /Volumes), then by name.
  auto findFile = [&](const std::string &uri) -> std::string {
    std::string p = uriToPath(uri);
    std::vector<std::string> tries = {p};
    if (p.size() > 1 && p[0] == '/') {
      size_t s2 = p.find('/', 1);
      if (s2 != std::string::npos) {
        tries.push_back(p.substr(s2));
        tries.push_back("/Volumes" + p);
      }
    }
    for (auto &t : tries)
      if (fileExists(t)) return t;
    std::string b = lower(baseName(p));
    auto it = byName.find(b);
    if (it != byName.end()) return it->second;
    auto il = byLoose.find(loose(b));
    if (il != byLoose.end()) return il->second;
    return "";
  };
  for (auto &v : s_.video)
    if (!fileExists(v.foundPath)) v.foundPath = findFile(v.originalUri);

  for (auto &m : s_.media) {
    if (m.kind == MediaKind::Embedded) continue;
    if (fileExists(m.foundPath)) continue;
    m.foundPath.clear();
    std::string p = uriToPath(m.originalUri);
    // macOS editors write the volume name first: "/Macintosh HD/Users/..." -> "/Users/...". Other disks live under
    // /Volumes: "/Media SSD/Project/..." -> "/Volumes/Media SSD/Project/...".
    std::vector<std::string> tries = {p};
    if (p.size() > 1 && p[0] == '/') {
      size_t s2 = p.find('/', 1);
      if (s2 != std::string::npos) {
        tries.push_back(p.substr(s2));
        tries.push_back("/Volumes" + p);
      }
    }
    for (auto &t : tries)
      if (m.foundPath.empty() && fileExists(t)) m.foundPath = t;
    if (m.foundPath.empty()) {
      std::string b = lower(baseName(p));
      auto it = byName.find(b);
      if (it != byName.end()) m.foundPath = it->second;
      else {
        auto il = byLoose.find(loose(b));
        if (il != byLoose.end()) m.foundPath = il->second;
      }
    }
    if (!m.foundPath.empty() && m.kind == MediaKind::Unknown) {
      std::string e = lower(fileExt(m.foundPath));
      m.kind = e == "mxf"                                   ? MediaKind::Mxf
               : (e == "aif" || e == "aiff" || e == "aifc") ? MediaKind::Aiff
                                                            : MediaKind::Wav;
    }
  }
}

// ------------------------------------------------------------------ Stereo merge

// Splits a track name with a side suffix into its base and 'L' or 'R'. Returns false when the name has no side
// suffix.
static bool splitSide(const std::string &name, std::string *base, char *side) {
  // "SFX 1.L", "SFX 1.R", "SFX 1_L", "SFX 1 L", "SFX 1.Left".
  static const char *suf[][2] = {{".L", "L"}, {".R", "R"},    {"_L", "L"},     {"_R", "R"}, {" L", "L"},
                                 {" R", "R"}, {".Left", "L"}, {".Right", "R"}, {".l", "L"}, {".r", "R"}};
  for (auto &s : suf) {
    size_t n = strlen(s[0]);
    if (name.size() > n && name.compare(name.size() - n, n, s[0]) == 0) {
      *base = name.substr(0, name.size() - n);
      *side = s[1][0];
      return true;
    }
  }
  return false;
}

// True when two mono tracks have the same events at the same places (within half a sample at 48 kHz): the two halves
// of a stereo recording.
static bool sameTimeline(const Track &a, const Track &b) {
  if (a.clips.size() != b.clips.size() || a.clips.empty()) return false;
  const double eps = 0.5 / 48000.0;
  for (size_t i = 0; i < a.clips.size(); i++) {
    const Clip &x = a.clips[i], &y = b.clips[i];
    if (std::fabs(x.pos - y.pos) > eps || std::fabs(x.len - y.len) > eps || std::fabs(x.srcOffset - y.srcOffset) > eps)
      return false;
    if (x.sources.size() != 1 || y.sources.size() != 1) return false;
  }
  return true;
}

// ------------------------------------------------------------------ Event edits

// Returns an envelope's value at time t, with straight lines between the points and `def` for an empty envelope.
static double envAt(const std::vector<GainPoint> &env, double t, double def) {
  if (env.empty()) return def;
  if (t <= env.front().time) return env.front().gain;
  if (t >= env.back().time) return env.back().gain;
  for (size_t i = 1; i < env.size(); i++)
    if (t <= env[i].time) {
      const GainPoint &a = env[i - 1], &b = env[i];
      double f = b.time > a.time ? (t - a.time) / (b.time - a.time) : 0;
      return a.gain + (b.gain - a.gain) * f;
    }
  return def;
}

// Copies the source envelope over [t0, t1] into dst and keeps dst's own values outside. Points just outside the range
// keep the change sharp at its edges.
static void spliceEnv(const std::vector<GainPoint> &src, double srcDef, std::vector<GainPoint> &dst, double dstDef,
                      double t0, double t1) {
  if (src.empty() && dst.empty()) return;
  std::vector<GainPoint> out;
  const double eps = 1e-4;
  for (auto &p : dst)
    if (p.time < t0 - eps) out.push_back(p);
  out.push_back({t0 - eps, envAt(dst, t0, dstDef)});
  out.push_back({t0, envAt(src, t0, srcDef)});
  for (auto &p : src)
    if (p.time > t0 && p.time < t1) out.push_back(p);
  out.push_back({t1, envAt(src, t1, srcDef)});
  out.push_back({t1 + eps, envAt(dst, t1, dstDef)});
  for (auto &p : dst)
    if (p.time > t1 + eps) out.push_back(p);
  dst.swap(out);
}

// Finds a clip by id on any track; `track` gets its track index. Returns nullptr if there is none.
Clip *Importer::findClip(int id, int *track) {
  for (size_t t = 0; t < s_.tracks.size(); t++)
    for (auto &c : s_.tracks[t].clips)
      if (c.id == id) {
        if (track) *track = (int)t;
        return &c;
      }
  return nullptr;
}

// Removes events from the import or brings them back.
void Importer::setExcluded(const std::vector<int> &ids, bool ex) {
  for (int id : ids)
    if (Clip *c = findClip(id)) c->excluded = ex;
}

// Moves events to another track, keeping the target's events sorted by position. With withAutomation the source
// track's volume and pan automation under each event goes along. The target grows to the widest event's channel
// count.
void Importer::moveClips(const std::vector<int> &ids, int target, bool withAutomation) {
  if (target < 0 || target >= (int)s_.tracks.size()) return;
  for (int id : ids) {
    int from = -1;
    Clip *c = findClip(id, &from);
    if (!c || from == target) continue;
    Clip moved = *c;
    Track &src = s_.tracks[(size_t)from];
    Track &dst = s_.tracks[(size_t)target];
    if (withAutomation) {
      double t0 = moved.pos, t1 = moved.pos + moved.len;
      if (!src.volEnv.empty() || !dst.volEnv.empty()) {
        // A target without automation still plays at its fader level outside the clip.
        spliceEnv(src.volEnv, src.volume, dst.volEnv, dst.volume, t0, t1);
      }
      if (!src.panEnv.empty() || !dst.panEnv.empty()) spliceEnv(src.panEnv, src.pan, dst.panEnv, dst.pan, t0, t1);
    }
    src.clips.erase(src.clips.begin() + (c - src.clips.data()));
    auto at = std::lower_bound(dst.clips.begin(), dst.clips.end(), moved,
                               [](const Clip &a, const Clip &b) { return a.pos < b.pos; });
    dst.clips.insert(at, moved);
    if ((int)moved.sources.size() > dst.channels) dst.channels = (int)moved.sources.size();
  }
}

// Numbers the tracks 1, 2, 3 ... and makes each track the home of its own events.
void Importer::assignUids() {
  int u = 1;
  for (auto &t : s_.tracks) {
    t.uid = u++;
    for (auto &c : t.clips) c.home = t.uid;
  }
}

// Deletes a track added in the dialog. Its events go back to the AAF tracks they came from. Returns false for AAF
// tracks, which cannot be deleted.
bool Importer::removeCreatedTrack(int track, bool withAutomation) {
  if (track < 0 || track >= (int)s_.tracks.size() || !s_.tracks[(size_t)track].created) return false;
  std::vector<int> ids;
  for (auto &c : s_.tracks[(size_t)track].clips) ids.push_back(c.id);
  for (int id : ids) {
    Clip *c = findClip(id);
    if (!c) continue;
    int home = -1;
    for (size_t i = 0; i < s_.tracks.size(); i++)
      if (s_.tracks[i].uid == c->home && !s_.tracks[i].created) home = (int)i;
    // Its AAF track is gone (should not happen): leave the event out instead of losing it silently.
    if (home < 0)
      for (size_t i = 0; i < s_.tracks.size(); i++)
        if (!s_.tracks[i].created) {
          home = (int)i;
          c->excluded = true;
          break;
        }
    if (home >= 0) moveClips({id}, home, withAutomation);
  }
  s_.tracks.erase(s_.tracks.begin() + track);
  return true;
}

// Returns the other half of a mono track with a side suffix ("Dia.L" <-> "Dia.R"), or -1 if there is none.
int Importer::stereoPartner(int track) const {
  if (track < 0 || track >= (int)s_.tracks.size()) return -1;
  const Track &t = s_.tracks[(size_t)track];
  std::string base, b2;
  char side, s2;
  if (t.channels != 1 || !t.mergedFrom.empty() || !splitSide(t.name, &base, &side)) return -1;
  for (size_t j = 0; j < s_.tracks.size(); j++) {
    const Track &o = s_.tracks[j];
    if ((int)j != track && o.channels == 1 && splitSide(o.name, &b2, &s2) && b2 == base && s2 != side && s2 != 0 &&
        ((side == 'L' && s2 == 'R') || (side == 'R' && s2 == 'L')))
      return (int)j;
  }
  return -1;
}

// Combines a .L / .R pair (the button on the track) and names the stereo track after the pair's base name.
int Importer::combineStereo(int track, std::string *why) {
  int p = stereoPartner(track);
  if (p < 0) {
    if (why) *why = "This track has no .L / .R partner.";
    return -1;
  }
  std::string base;
  char side;
  splitSide(s_.tracks[(size_t)track].name, &base, &side);
  int r = side == 'L' ? combineTracks(track, p, why) : combineTracks(p, track, why);
  if (r >= 0) s_.tracks[(size_t)r].name = s_.tracks[(size_t)r].aafName = base;
  return r;
}

// Returns the name two combined tracks share, without side words at its end; when they share too little, "left +
// right".
std::string Importer::stereoName(const std::string &left, const std::string &right) {
  size_t n = 0;
  while (n < left.size() && n < right.size() && foldCase(left.substr(n, 1)) == foldCase(right.substr(n, 1))) n++;
  std::string stem = left.substr(0, n);
  // "Boom 1" / "Boom 2", "OH Left" / "OH Right", "Atmo_L_01": cut what only one side has.
  while (!stem.empty() && strchr(" ._-()[]", stem.back())) stem.pop_back();
  for (const char *cut : {" L", " R", " Left", " Right", " Lt", " Rt"})
    if (stem.size() > strlen(cut) && foldCase(stem.substr(stem.size() - strlen(cut))) == foldCase(cut)) {
      stem.resize(stem.size() - strlen(cut));
      break;
    }
  while (!stem.empty() && strchr(" ._-()[]", stem.back())) stem.pop_back();
  return stem.size() >= 2 ? stem : left + " + " + right;
}

// Combines two mono tracks into one stereo track at the left track's place. Events that line up become stereo events;
// otherwise every event stays as it is and plays on its side. The pans of the halves are kept for splitting again.
// Returns the stereo track's index, or -1 with the reason in `why` ("sides" in `why` means the events stayed
// one-sided).
int Importer::combineTracks(int left, int right, std::string *why) {
  int n = (int)s_.tracks.size();
  if (left < 0 || right < 0 || left >= n || right >= n || left == right) {
    if (why) *why = "Select two tracks to combine.";
    return -1;
  }
  size_t i = (size_t)left, j = (size_t)right;
  for (size_t k : {i, j})
    if (s_.tracks[k].channels != 1 || !s_.tracks[k].mergedFrom.empty()) {
      if (why) *why = "\"" + s_.tracks[k].name + "\" isn't mono, so it can't be one side of a stereo track.";
      return -1;
    }
  // Events that line up (an L / R pair) become stereo events; otherwise every event stays as it is and plays on its
  // side: the left track's events on the left, the right track's on the right.
  bool aligned = sameTimeline(s_.tracks[i], s_.tracks[j]);
  if (why) *why = aligned ? "" : "sides";
  Track &L = s_.tracks[i];
  Track &R = s_.tracks[j];
  // Events that came from R now belong to the stereo track.
  for (auto &o : s_.tracks)
    for (auto &c : o.clips)
      if (c.home == R.uid) c.home = L.uid;
  L.mergedFrom = L.name + " + " + R.name;
  L.panL = L.pan;
  L.panR = R.pan;
  L.pan = 0.0;
  L.panEnv.clear();
  L.name = stereoName(L.name, R.name);
  L.aafName = L.name;
  L.channels = 2;
  if (aligned)
    for (size_t c = 0; c < L.clips.size(); c++) {
      L.clips[c].sources.push_back(R.clips[c].sources[0]);
      L.clips[c].excluded = L.clips[c].excluded && R.clips[c].excluded; // removed only if both halves were
      L.clips[c].side = 0;
    }
  else {
    for (auto &c : L.clips) c.side = 1;
    for (Clip c : R.clips) {
      c.side = 2;
      L.clips.push_back(c);
    }
    std::stable_sort(L.clips.begin(), L.clips.end(), [](const Clip &a, const Clip &b) { return a.pos < b.pos; });
  }
  s_.tracks.erase(s_.tracks.begin() + (long)j);
  return (int)(j < i ? i - 1 : i);
}

// Splits a combined stereo track into its two mono tracks again. Stereo events are divided into a left and a right
// half (an exchanged event the other way round), one-sided events go back to their side. Returns the index of the L
// track, or -1 with the reason in `why`.
int Importer::splitStereo(int track, std::string *why) {
  if (track < 0 || track >= (int)s_.tracks.size()) return -1;
  Track &M = s_.tracks[(size_t)track];
  size_t plus = M.mergedFrom.find(" + ");
  if (M.channels != 2 || plus == std::string::npos) {
    if (why) *why = "Only a combined stereo track can be split.";
    return -1;
  }
  int maxId = 0, maxUid = 0;
  for (auto &t : s_.tracks) {
    maxUid = std::max(maxUid, t.uid);
    for (auto &c : t.clips) maxId = std::max(maxId, c.id);
  }
  Track R = M;
  R.name = M.mergedFrom.substr(plus + 3);
  R.aafName = R.name;
  R.uid = maxUid + 1;
  R.channels = 1;
  R.pan = M.panR;
  R.mergedFrom.clear();
  R.clips.clear();
  M.name = M.mergedFrom.substr(0, plus);
  M.aafName = M.name;
  M.channels = 1;
  M.pan = M.panL;
  M.mergedFrom.clear();
  std::vector<Clip> keepL;
  for (auto &c : M.clips) {
    // An event of the right side goes back to R.
    if (c.side == 2 && c.sources.size() == 1) {
      Clip r = c;
      r.side = 0;
      if (r.home == M.uid) r.home = R.uid;
      R.clips.push_back(r);
    } else if (c.sources.size() == 2) {
      // The left half stays, the right half goes to R (for an exchanged event the other way round).
      Clip r = c;
      r.id = ++maxId;
      r.home = c.home == M.uid ? R.uid : c.home;
      r.sources = {c.sources[c.swapLR ? 0 : 1]};
      r.swapLR = false;
      R.clips.push_back(r);
      Clip l = c;
      l.sources = {c.sources[c.swapLR ? 1 : 0]};
      l.swapLR = false;
      keepL.push_back(l);
    } else {
      // A left-side event, or one moved here that was not a pair, stays on the L track.
      keepL.push_back(c);
      keepL.back().side = 0;
    }
  }
  M.clips = keepL;
  s_.tracks.insert(s_.tracks.begin() + track + 1, R);
  return track;
}

// True when deleting the track can't lose anything: no events (not even removed ones), no events that belong to it
// elsewhere, no automation.
// Why (2026-11-25, commit 9851784): empty tracks can be deleted before the import, so only tracks where nothing can be
// lost count as empty: removed events, events moved away (Reset brings them back) and automation all keep a track.
bool Importer::trackIsEmpty(int track) const {
  if (track < 0 || track >= (int)s_.tracks.size()) return false;
  const Track &t = s_.tracks[(size_t)track];
  if (!t.clips.empty() || !t.volEnv.empty() || !t.panEnv.empty()) return false;
  // An event moved away from it still belongs to it.
  for (auto &o : s_.tracks)
    for (auto &c : o.clips)
      if (c.home == t.uid) return false;
  return true;
}

// Returns the indexes of all empty tracks.
std::vector<int> Importer::emptyTracks() const {
  std::vector<int> out;
  for (size_t i = 0; i < s_.tracks.size(); i++)
    if (trackIsEmpty((int)i)) out.push_back((int)i);
  return out;
}

// Deletes the empty tracks, also from the copy kept for switching the .L / .R setting. `names` gets their names.
// Returns how many went.
int Importer::removeEmptyTracks(std::vector<std::string> *names) {
  std::vector<std::string> own;
  if (!names) names = &own;
  int n = 0;
  // From the end, so the indexes stay right.
  for (int i = (int)s_.tracks.size() - 1; i >= 0; i--)
    if (trackIsEmpty(i)) {
      if (names) names->insert(names->begin(), s_.tracks[(size_t)i].name);
      s_.tracks.erase(s_.tracks.begin() + i);
      n++;
    }
  // The copy kept for the .L / .R setting: the same (empty) tracks go there too, by name.
  if (n && haveUnmerged_ && names)
    for (int i = (int)unmerged_.size() - 1; i >= 0; i--) {
      const Track &t = unmerged_[(size_t)i];
      bool gone = std::find(names->begin(), names->end(), t.name) != names->end();
      if (gone && t.clips.empty() && t.volEnv.empty() && t.panEnv.empty()) unmerged_.erase(unmerged_.begin() + i);
    }
  return n;
}

// Adds an empty track ("New track <n>") to move events onto, with the channel count and folder of the track `like`.
// Returns its index.
int Importer::addTrack(int like) {
  Track t;
  int n = 1;
  for (auto &x : s_.tracks)
    if (x.created) n++;
  t.name = strprintf("New track %d", n);
  t.created = true;
  int maxUid = 0;
  for (auto &x : s_.tracks) maxUid = std::max(maxUid, x.uid);
  t.uid = maxUid + 1;
  if (like >= 0 && like < (int)s_.tracks.size()) {
    t.channels = s_.tracks[(size_t)like].channels;
    t.group = s_.tracks[(size_t)like].group;
  }
  s_.tracks.push_back(t);
  return (int)s_.tracks.size() - 1;
}

// Puts the tracks into a new order (newOrder[new position] = old index). A list of the wrong size is ignored.
void Importer::reorderTracks(const std::vector<int> &newOrder) {
  if (newOrder.size() != s_.tracks.size()) return;
  std::vector<Track> t;
  t.reserve(newOrder.size());
  for (int i : newOrder) t.push_back(std::move(s_.tracks[(size_t)i]));
  s_.tracks = std::move(t);
}

// Returns the clip gain (constant times clip automation) of the clip that plays at time t, or 1 where nothing plays.
static double clipGainAt(const Track &t, double time) {
  for (auto &c : t.clips) {
    if (c.excluded || time < c.pos || time > c.pos + c.len) continue;
    return c.gain * (c.gainEnv.empty() ? 1.0 : envAt(c.gainEnv, time - c.pos, 1.0));
  }
  return 1.0;
}

// Returns the track volume as imported at time t: the track automation (or fader), times the clip gain when that is
// folded into the track.
double Importer::trackVolumeAt(const Track &t, double time, const ImportOptions &opt) const {
  double v = t.volEnv.empty() ? t.volume : envAt(t.volEnv, time, t.volume);
  if (opt.clipGain && opt.clipGainToTrack) v *= clipGainAt(t, time);
  return v;
}

// Returns the track volume envelope as written. Without folding it is the track's own automation; with clip gain
// folded in, the envelope is sampled at every place the volume can change (track points, clip edges with a short
// step, clip gain points), and repeated values are thinned out.
std::vector<GainPoint> Importer::trackVolumeEnvelope(const Track &t, const ImportOptions &opt) const {
  if (!(opt.clipGain && opt.clipGainToTrack)) return t.volEnv;
  // Every place where the volume changes: the track's own points, each clip's edges and its gain points.
  bool any = !t.volEnv.empty();
  std::vector<double> times;
  for (auto &p : t.volEnv) times.push_back(p.time);
  const double e = 0.0005; // a hard step at a clip edge (half a millisecond)
  for (auto &c : t.clips) {
    if (c.excluded) continue;
    if (std::fabs(c.gain - 1.0) > 1e-6 || !c.gainEnv.empty()) any = true;
    times.push_back(c.pos - e);
    times.push_back(c.pos);
    for (auto &p : c.gainEnv) times.push_back(c.pos + p.time);
    times.push_back(c.pos + c.len);
    times.push_back(c.pos + c.len + e);
  }
  std::vector<GainPoint> out;
  if (!any) return out;
  std::sort(times.begin(), times.end());
  double last = -1e18;
  for (double tm : times) {
    if (tm - last < 1e-7) continue;
    last = tm;
    double v = trackVolumeAt(t, tm, opt);
    if (out.size() >= 2 && std::fabs(out.back().gain - v) < 1e-9 && std::fabs(out[out.size() - 2].gain - v) < 1e-9)
      out.back().time = tm; // the same value three times: keep the line, drop the middle point
    else out.push_back({tm, v});
  }
  return out;
}

// Returns the color a track is imported with: its own, else its folder's (when folders are on), else none.
uint32_t Importer::trackColor(const Track &t, const ImportOptions &opt) const {
  if (t.color) return t.color;
  if (opt.folders && !t.group.empty())
    for (auto &f : s_.folders)
      if (f.key == t.group) return f.color;
  return 0;
}

// Switches the automatic .L / .R merge. The tracks are rebuilt from the copy taken at the first switch, so event
// edits are reset; folders stay, and tracks go back into them by name. Returns the number of merged pairs.
int Importer::setMergeStereo(bool on) {
  if (!haveUnmerged_) {
    unmerged_ = s_.tracks;
    haveUnmerged_ = true;
  }
  s_.tracks = unmerged_;
  int n = on ? mergeStereoTracks() : 0;
  assignUids();
  // Keep the folders as the user set them up; tracks go back to their folder by name.
  for (auto &t : s_.tracks) t.group = groupFor(t);
  return n;
}

// True when a and b use channel 1 and channel 2 of the same stereo files, event for event: one stereo file that the
// AAF splits into two mono tracks, whatever their names.
static bool channelPair(const Session &s, const Track &a, const Track &b) {
  if (a.channels != 1 || b.channels != 1 || !a.mergedFrom.empty() || !b.mergedFrom.empty() || !sameTimeline(a, b))
    return false;
  auto fileOf = [&](int m) -> std::string {
    if (m < 0 || m >= (int)s.media.size()) return std::string();
    const Media &md = s.media[(size_t)m];
    if (md.channels != 2) return std::string();
    return !md.originalUri.empty() ? md.originalUri : !md.foundPath.empty() ? md.foundPath : md.name;
  };
  for (size_t i = 0; i < a.clips.size(); i++) {
    const Source &x = a.clips[i].sources[0], &y = b.clips[i].sources[0];
    if (x.channel != 1 || y.channel != 2) return false;
    std::string fx = fileOf(x.media);
    if (fx.empty() || fx != fileOf(y.media)) return false;
  }
  return true;
}

// Merges stereo pairs in place: first neighboring tracks that are the two channels of the same stereo files, then
// tracks named .L / .R whose events line up. Pairs that don't line up get a warning. Returns how many pairs were
// merged.
int Importer::mergeStereoTracks() {
  int merged = 0;
  // Neighbors that are the two channels of the same stereo files become one stereo track.
  for (size_t i = 0; i + 1 < s_.tracks.size(); i++) {
    if (!channelPair(s_, s_.tracks[i], s_.tracks[i + 1])) continue;
    std::string ln = s_.tracks[i].name, rn = s_.tracks[i + 1].name;
    std::string base, b2;
    char sd, sd2;
    std::string name = splitSide(ln, &base, &sd) && splitSide(rn, &b2, &sd2) && base == b2 ? base : stereoName(ln, rn);
    if (combineTracks((int)i, (int)i + 1, nullptr) < 0) continue;
    s_.tracks[i].name = s_.tracks[i].aafName = name;
    merged++;
  }

  // Tracks named .L / .R with the same base name.
  for (size_t i = 0; i < s_.tracks.size(); i++) {
    std::string bl;
    char sl;
    if (!splitSide(s_.tracks[i].name, &bl, &sl) || sl != 'L' || s_.tracks[i].channels != 1) continue;
    for (size_t j = 0; j < s_.tracks.size(); j++) {
      std::string br;
      char sr;
      if (j == i || !splitSide(s_.tracks[j].name, &br, &sr) || sr != 'R' || br != bl || s_.tracks[j].channels != 1)
        continue;
      if (!sameTimeline(s_.tracks[i], s_.tracks[j])) {
        s_.warnings.push_back("\"" + s_.tracks[i].name + "\" and \"" + s_.tracks[j].name +
                              "\" were not merged: their clips do not line up.");
        break;
      }
      Track &L = s_.tracks[i];
      Track &R = s_.tracks[j];
      L.mergedFrom = L.name + " + " + R.name;
      L.panL = L.pan;
      L.panR = R.pan;
      L.pan = 0.0; // the hard L / hard R pan of the halves is now the stereo file itself
      if (!L.panEnv.empty() || !R.panEnv.empty())
        s_.warnings.push_back("\"" + bl +
                              "\": pan automation of the L/R tracks is not carried over to the stereo track.");
      L.panEnv.clear();
      L.name = bl;
      L.aafName = bl;
      L.channels = 2;
      for (size_t c = 0; c < L.clips.size(); c++) {
        L.clips[c].sources.push_back(R.clips[c].sources[0]);
        if (std::fabs(L.clips[c].gain - R.clips[c].gain) > 1e-6)
          s_.warnings.push_back("\"" + bl + "\": clip gain differs between L and R at " +
                                formatTC(L.clips[c].pos, s_.fps) + ", the L value is used.");
      }
      s_.tracks.erase(s_.tracks.begin() + (long)j);
      if (j < i) i--;
      merged++;
      break;
    }
  }
  return merged;
}

// ------------------------------------------------------------------ Media

// Makes every media file the imported events use ready for REAPER: embedded audio is extracted, MXF and AIFF are
// converted to Broadcast WAV, WAV is copied or linked in place, and missing files keep their original path so REAPER
// shows them offline. Then every event gets its file (mono files of one multichannel event are interleaved), files
// nobody uses are deleted again, and a log is written next to the audio. Returns false when cancelled through
// `progress`.
bool Importer::prepareMedia(const ImportOptions &opt, MediaReport *rep, const Progress &progress) {
  MediaReport r;
  std::string dest = opt.destDir.empty() ? dirName(s_.aafPath) : opt.destDir;
  std::string sub = opt.subdir.empty() ? defaultSubdir(s_) : safeFileName(opt.subdir);
  std::string target = opt.copyToSubdir ? joinPath(dest, sub) : dest;
  bool madeDir = false;
  auto ensureDir = [&]() {
    if (!madeDir) madeDir = makeDirs(target);
    return madeDir;
  };

  // Which media are used by imported tracks.
  std::set<int> used;
  for (auto &t : s_.tracks)
    if (t.import)
      for (auto &c : t.clips)
        if (!c.excluded)
          for (auto &src : c.sources)
            if (src.media >= 0) used.insert(src.media);

  // One step per media file, plus one for the rest.
  size_t step = 0, total = used.size() + 1;
  for (int mi : used) {
    Media &m = s_.media[(size_t)mi];
    if (progress) {
      const char *verb = m.kind == MediaKind::Embedded                             ? "Extracting"
                         : (m.kind == MediaKind::Mxf || m.kind == MediaKind::Aiff) ? "Converting"
                         : opt.copyToSubdir                                        ? "Copying"
                                                                                   : "Linking";
      std::string fn = m.kind == MediaKind::Embedded || m.foundPath.empty() ? m.name : baseName(m.foundPath);
      if (!progress((double)step / (double)total,
                    strprintf("%s %s  \xc2\xb7  %d / %d", verb, fn.c_str(), (int)step + 1, (int)used.size())))
        return false;
    }
    step++;
    std::string err;
    std::string desc = m.name;

    if (m.kind == MediaKind::Embedded) {
      if (!ensureDir()) {
        s_.warnings.push_back("Cannot create folder " + target);
        continue;
      }
      // Already unpacked for the dialog's waveforms: that file is copied.
      if (fileExists(m.foundPath)) {
        std::string out = joinPath(target, baseName(m.foundPath));
        if (fileExists(out) || copyFile(m.foundPath, out)) {
          m.outPath = out;
          r.extracted++;
          continue;
        }
      }
      m.outPath = aaf_->extractEmbedded(m, target);
      if (m.outPath.empty()) s_.warnings.push_back("Could not extract embedded audio \"" + m.name + "\".");
      else r.extracted++;
      continue;
    }
    if (!fileExists(m.foundPath)) {
      r.missing++;
      r.missingNames.push_back(m.name);
      // Keep the original location so REAPER shows the item offline and it can be relinked.
      m.outPath = uriToPath(m.originalUri);
      continue;
    }
    r.found++;

    // MXF and AIFF are rewritten as Broadcast WAV with their timecode; WAV is used as it is (copied when asked).
    PcmInfo info;
    if (m.kind == MediaKind::Mxf || m.kind == MediaKind::Aiff) {
      bool ok = m.kind == MediaKind::Mxf ? readMxfInfo(m.foundPath, &info) : readAiffInfo(m.foundPath, &info);
      if (!ok) {
        s_.warnings.push_back("\"" + baseName(m.foundPath) + "\": " + info.error + ".");
        m.outPath = m.foundPath;
        continue;
      }
      if (!ensureDir()) {
        s_.warnings.push_back("Cannot create folder " + target);
        continue;
      }
      std::string out = uniquePath(joinPath(target, safeFileName(stemName(m.foundPath)) + ".wav"));
      int64_t tref = info.timeReference >= 0 ? info.timeReference : m.timeReference;
      if (convertToBwf(m.foundPath, info, out, tref, desc, &err)) {
        m.outPath = out;
        r.converted++;
      } else {
        s_.warnings.push_back(err);
        m.outPath = m.foundPath;
      }
    } else {
      // WAV stays WAV.
      if (opt.copyToSubdir) {
        if (!ensureDir()) {
          s_.warnings.push_back("Cannot create folder " + target);
          continue;
        }
        std::string out = joinPath(target, baseName(m.foundPath));
        // The same source may be listed twice; copy once.
        if (fileExists(out) || copyFile(m.foundPath, out)) {
          m.outPath = out;
          r.copied++;
        } else {
          s_.warnings.push_back("Could not copy " + m.foundPath);
          m.outPath = m.foundPath;
        }
      } else m.outPath = m.foundPath;
    }
  }

  // Clips get their files. Multichannel clips built from mono files get one interleaved BWF.
  std::map<std::vector<int>, std::string> interleaved;
  for (auto &t : s_.tracks) {
    if (!t.import) continue;
    for (auto &c : t.clips) {
      if (c.excluded) continue;
      c.chanMode = 0;
      if (c.sources.empty() || c.sources[0].media < 0) continue;
      // Left and right exchanged: an L / R pair is interleaved the other way round (this is the last step before the
      // session is written, so the clip can be changed here).
      if (c.swapLR && c.sources.size() == 2) {
        std::swap(c.sources[0], c.sources[1]);
        c.swapLR = false;
      }

      // One source: the file itself, with a channel mode when only one channel of it is used.
      const Media &m0 = s_.media[(size_t)c.sources[0].media];
      if (c.sources.size() == 1) {
        c.outPath = m0.outPath;
        int ch = c.sources[0].channel;
        if (ch > 0 && m0.channels == 2) c.chanMode = ch == 1 ? 3 : 4;
        else if (ch > 0 && m0.channels > 2) c.chanMode = 2 + ch;          // REAPER: 3+ = mono channel n-2
        else if (ch == 0 && m0.channels == 2 && c.swapLR) c.chanMode = 1; // REAPER: reverse stereo
        continue;
      }
      // Several sources.
      std::vector<int> key;
      bool allMono = true, allThere = true;
      for (auto &src : c.sources) {
        key.push_back(src.media);
        if (src.media < 0) {
          allThere = false;
          break;
        }
        const Media &m = s_.media[(size_t)src.media];
        if (m.channels != 1) allMono = false;
        if (!fileExists(m.outPath)) allThere = false;
      }
      // All channels of one multichannel file.
      bool sameFile = true;
      for (auto &src : c.sources) sameFile = sameFile && src.media == c.sources[0].media;
      if (sameFile) {
        c.outPath = m0.outPath;
        continue;
      }

      auto it = interleaved.find(key);
      if (it != interleaved.end()) {
        c.outPath = it->second;
        continue;
      }
      if (!allMono || !allThere) {
        if (!allThere) {
          // Offline: point at the first channel so the item is visible and relinkable.
          c.outPath = m0.outPath;
        } else {
          s_.warnings.push_back("\"" + c.name +
                                "\": channels from multichannel files are not combined yet, only the first is used.");
          c.outPath = m0.outPath;
        }
        continue;
      }

      // Mono files: interleave them into one file (once per combination of sources).
      std::vector<std::string> srcs;
      std::vector<PcmInfo> infos;
      bool ok = true;
      for (auto &src : c.sources) {
        PcmInfo pi;
        const std::string &p = s_.media[(size_t)src.media].outPath;
        if (!readWavInfo(p, &pi)) {
          ok = false;
          break;
        }
        srcs.push_back(p);
        infos.push_back(pi);
      }
      if (!ok || !ensureDir()) {
        c.outPath = m0.outPath;
        continue;
      }
      std::string base = safeFileName(stemName(m0.outPath));
      std::string out = uniquePath(joinPath(target, base + "_" + std::to_string(c.sources.size()) + "ch.wav"));
      int64_t tref = infos[0].timeReference >= 0 ? infos[0].timeReference : m0.timeReference;
      std::string err;
      if (progress && !progress((double)step / (double)total,
                                "Combining " + base + " to " + std::to_string(c.sources.size()) + " channels"))
        return false;
      if (interleaveToBwf(srcs, infos, out, tref, m0.name, &err)) {
        interleaved[key] = out;
        c.outPath = out;
        r.interleaved++;
      } else {
        s_.warnings.push_back(err);
        c.outPath = m0.outPath;
      }
    }
  }
  // Files OLAAF wrote that no clip uses any more (for example the mono halves of a combined stereo file) are deleted.
  std::set<std::string> usedFiles;
  for (auto &t : s_.tracks)
    if (t.import)
      for (auto &c : t.clips) usedFiles.insert(c.outPath);
  for (int mi : used) {
    const Media &m = s_.media[(size_t)mi];
    bool written = m.kind == MediaKind::Embedded || m.kind == MediaKind::Mxf || m.kind == MediaKind::Aiff ||
                   (opt.copyToSubdir && m.outPath != m.foundPath);
    if (written && !m.outPath.empty() && !usedFiles.count(m.outPath) && m.outPath != m.foundPath &&
        fileExists(m.outPath))
      std::remove(m.outPath.c_str());
  }

  // A plain text log next to the audio, so problems can be traced on any machine. It is appended to the import report
  // later.
  if (ensureDir()) {
    r.logPath = joinPath(target, "OLAAF import log.txt");
    if (FILE *lf = openUtf8(r.logPath, "wb")) {
      fprintf(lf, "OLAAF import log\nAAF: %s\n%s %s %s\n%d Hz, %.3g fps, start %s\ndestination: %s\n\n",
              s_.aafPath.c_str(), s_.company.c_str(), s_.product.c_str(), s_.version.c_str(), s_.sampleRate, s_.fps,
              formatTC(s_.start, s_.fps).c_str(), target.c_str());
      for (int mi : used) {
        const Media &m = s_.media[(size_t)mi];
        const char *k = m.kind == MediaKind::Embedded ? "embedded"
                        : m.kind == MediaKind::Mxf    ? "mxf"
                        : m.kind == MediaKind::Aiff   ? "aiff"
                        : m.kind == MediaKind::Wav    ? "wav"
                                                      : "?";
        fprintf(lf, "[%s] %s\n  aaf:  %s\n  found: %s\n  used: %s%s\n", k, m.name.c_str(), m.originalUri.c_str(),
                m.foundPath.empty() ? "-" : m.foundPath.c_str(), m.outPath.c_str(),
                fileExists(m.outPath)        ? ""
                : usedFiles.count(m.outPath) ? "   (MISSING)"
                                             : "   (combined into a multichannel file)");
      }
      fprintf(lf, "\ntracks:\n");
      for (auto &t : s_.tracks) {
        if (!t.import) continue;
        fprintf(lf, "  %s (%d ch, %zu clips)\n", t.name.c_str(), t.channels, t.clips.size());
        for (auto &c : t.clips)
          fprintf(lf, "    %s  %.3f s  %s%s\n", formatTC(c.pos, s_.fps).c_str(), c.len, c.outPath.c_str(),
                  fileExists(c.outPath) ? "" : "   (MISSING)");
      }
      if (!s_.warnings.empty()) fprintf(lf, "\nnotes:\n");
      for (auto &w : s_.warnings) fprintf(lf, "  %s\n", w.c_str());
      fclose(lf);
    }
  }

  if (progress) progress(1.0, "Done");
  if (rep) *rep = r;
  return true;
}

// ------------------------------------------------------------------ REAPER chunks

// Quotes a string for a REAPER project file.
static std::string q(const std::string &s) {
  // RPP strings: use a quote character the text does not contain.
  if (s.find('"') == std::string::npos) return "\"" + s + "\"";
  if (s.find('\'') == std::string::npos) return "'" + s + "'";
  std::string t = s;
  std::replace(t.begin(), t.end(), '`', '\'');
  return "`" + t + "`";
}

// Formats a number for a REAPER project file, precise enough for sample-accurate positions.
static std::string num(double v) { return strprintf("%.10f", v); }

// Returns a color for the project file: 0x01000000 ("a color of its own") plus the color in the system's order.
static uint32_t nativeColor(uint32_t rgb, const ImportOptions &opt) {
  if (!rgb) return 0;
  rgb &= 0xffffff;
  if (opt.toNative) return 0x1000000u | (opt.toNative(rgb) & 0xffffff);
  uint32_t r = (rgb >> 16) & 0xff, g = (rgb >> 8) & 0xff, b = rgb & 0xff;
  return 0x1000000u | (b << 16) | (g << 8) | r;
}

// True for a track added in the dialog that nothing was moved onto (it is not written).
static bool emptyCreated(const Track &t) {
  if (!t.created) return false;
  for (auto &c : t.clips)
    if (!c.excluded) return false;
  return true;
}

// Writes the REAPER track chunks of the import: the video track on top, then the folders with their tracks (each
// folder opened right before its first track and closed after its last), then the tracks outside any folder. Each
// track carries its volume and pan automation, and each event becomes an item with its fades, clip gain, pan, source
// offset, channel mode and file. Tracks put on existing REAPER tracks also get their items and envelopes separately,
// for the extension to add.
std::vector<TrackChunk> Importer::trackChunks(const ImportOptions &opt) const {
  std::vector<TrackChunk> out;

  // The video reference on top.
  if (opt.video && !s_.video.empty()) {
    TrackChunk v;
    v.text = "<TRACK\nNAME \"VIDEO\"\nNCHAN 2\n";
    for (auto &vc : s_.video) {
      std::string f = vc.foundPath.empty() ? uriToPath(vc.originalUri) : vc.foundPath;
      double len = vc.len;
      // Length unknown here: the AAF's length for now; REAPER sets the file's own later.
      if (vc.manual || len <= 0) {
        len = std::max(1.0, s_.end - vc.pos);
        v.videoFromFile = true;
      }
      v.text += "<ITEM\nPOSITION " + num(vc.pos + opt.tcOffset) + "\nLENGTH " + num(len) + "\nLOOP 0\n";
      v.text += "NAME " + q(vc.name.empty() ? baseName(f) : vc.name) + "\nSOFFS " + num(vc.srcOffset) + "\n";
      v.text += "<SOURCE VIDEO\nFILE " + q(f) + "\n>\n>\n";
    }
    v.text += ">\n";
    out.push_back(v);
  }

  // The order tracks are written in: folder by folder (as listed, each with its sub-folders), then the tracks outside
  // any folder. Each entry knows the folders that open right before it and how many close after it.
  struct Entry {
    std::vector<std::string> open;
    const Track *t;
    int closes;
    std::string grp;
  };
  std::vector<Entry> order;
  if (opt.folders && !s_.folders.empty()) {
    auto in = [&](const Track &t, const std::string &key) {
      return t.import && t.target.empty() && t.group == key && !emptyCreated(t);
    };
    for (auto &f : s_.folders) {
      if (!f.parent.empty()) continue;
      size_t first = order.size();
      std::vector<std::string> pending{f.key}; // opened with the next track written
      for (auto &t : s_.tracks)
        if (in(t, f.key)) {
          order.push_back({pending, &t, 0, f.key});
          pending.clear();
        }
      for (auto &sub : s_.folders) {
        if (sub.parent != f.key) continue;
        size_t subFirst = order.size();
        std::vector<std::string> op = pending;
        op.push_back(sub.key);
        for (auto &t : s_.tracks)
          if (in(t, sub.key)) {
            order.push_back({op, &t, 0, sub.key});
            op.clear();
          }
        if (order.size() > subFirst) {
          order.back().closes++;
          pending.clear();
        }
      }
      if (order.size() > first) order.back().closes++;
    }
    for (auto &t : s_.tracks)
      if (t.import && !emptyCreated(t) &&
          (!t.target.empty() || t.group.empty() || !const_cast<Session &>(s_).folder(t.group)))
        order.push_back({{}, &t, 0, ""});
  } else
    for (auto &t : s_.tracks)
      if (t.import && !emptyCreated(t)) order.push_back({{}, &t, 0, ""});

  // Write the tracks in that order, each preceded by the folder tracks that open before it.
  for (size_t oi = 0; oi < order.size(); oi++) {
    const Track &t = *order[oi].t;
    const std::string &grp = order[oi].grp;
    int closes = order[oi].closes;
    for (auto &key : order[oi].open) {
      const Folder *fd = const_cast<Session &>(s_).folder(key);
      TrackChunk f;
      f.text = "<TRACK\nNAME " + q(fd->name) + "\n" +
               (fd->color ? strprintf("PEAKCOL %u\n", nativeColor(fd->color, opt)) : std::string()) +
               "ISBUS 1 1\nNCHAN 2\n>\n";
      f.folderDepth = 1;
      f.color = fd->color;
      f.folderKey = key;
      f.isFolder = true;
      out.push_back(f);
    }
    std::string c;
    c += "<TRACK\n";
    c += "NAME " + q(t.name) + "\n";
    uint32_t tcol = trackColor(t, opt);
    if (tcol) c += strprintf("PEAKCOL %u\n", nativeColor(tcol, opt));
    c += "VOLPAN " + num(t.volume) + " " + num(t.pan) + " -1 -1 1\n";
    int nch = t.channels <= 2 ? 2 : (t.channels + 1) / 2 * 2;
    c += strprintf("NCHAN %d\n", nch);
    // A track put on an existing REAPER track keeps that track's envelopes, unless they are overwritten.
    bool matched = !t.target.empty();
    bool envToTrack = !matched || opt.overwriteEnvelopes;
    std::vector<GainPoint> vol = trackVolumeEnvelope(t, opt);
    std::string volChunk, panChunk;
    if (!vol.empty()) {
      volChunk = "<VOLENV2\nACT 1 -1\nVIS 1 1 1\nLANEHEIGHT 0 0\nARM 0\nDEFSHAPE 0 -1 -1\n";
      for (auto &pt : vol) volChunk += "PT " + num(pt.time + opt.tcOffset) + " " + num(pt.gain) + " 0\n";
      volChunk += ">\n";
    }
    if (!t.panEnv.empty()) {
      // REAPER pan envelopes run the other way round: +1 = left, -1 = right.
      panChunk = "<PANENV2\nACT 1 -1\nVIS 1 1 1\nLANEHEIGHT 0 0\nARM 0\nDEFSHAPE 0 -1 -1\n";
      for (auto &pt : t.panEnv) panChunk += "PT " + num(pt.time + opt.tcOffset) + " " + num(-pt.gain) + " 0\n";
      panChunk += ">\n";
    }
    c += volChunk + panChunk;

    // One item per event that is not removed.
    std::vector<std::string> items;
    for (auto &k : t.clips) {
      if (k.excluded) continue;
      size_t itemStart = c.size();
      c += "<ITEM\n";
      c += "POSITION " + num(k.pos + opt.tcOffset) + "\n";
      c += "LENGTH " + num(k.len) + "\n";
      c += "LOOP 0\n";
      double fi = opt.fades ? k.fadeIn.len : 0.0, fo = opt.fades ? k.fadeOut.len : 0.0;
      c += strprintf("FADEIN %d %s 0\n", opt.fades ? k.fadeIn.shape : 0, num(fi).c_str());
      c += strprintf("FADEOUT %d %s 0\n", opt.fades ? k.fadeOut.shape : 0, num(fo).c_str());
      if (k.mute) c += "MUTE 1 0\n";
      c += "NAME " + q(k.name) + "\n";
      // Clip gain on the item, or folded into the track envelope (not when that envelope is not written).
      bool onItem = opt.clipGain && (!opt.clipGainToTrack || !envToTrack);
      // An event of one side of a combined stereo track is panned hard to its side.
      double itemPan = (t.channels == 2 && !t.mergedFrom.empty() && k.sources.size() == 1) ? (k.side == 1   ? -1.0
                                                                                              : k.side == 2 ? 1.0
                                                                                                            : 0.0)
                                                                                           : 0.0;
      c += "VOLPAN " + num(onItem ? k.gain : 1.0) + " " + num(itemPan) + " 1 -1\n";
      c += "SOFFS " + num(k.srcOffset) + "\n";
      if (k.chanMode) c += strprintf("CHANMODE %d\n", k.chanMode);
      std::string f = k.outPath;
      if (!opt.relativeTo.empty()) {
        std::string base = opt.relativeTo;
        if (base.back() != '/' && base.back() != '\\') base += "/";
        if (f.compare(0, base.size(), base) == 0) f = f.substr(base.size());
      }
      std::string type = lower(fileExt(f)) == "mxf" ? "VIDEO" : "WAVE";
      c += "<SOURCE " + type + "\n";
      c += "FILE " + q(f) + "\n";
      c += ">\n";
      if (onItem && !k.gainEnv.empty()) {
        // Clip gain automation becomes the take volume envelope (times from the item start, linear amplitude).
        c += "<VOLENV\nACT 1 -1\nVIS 1 1 1\nLANEHEIGHT 0 0\nARM 0\nDEFSHAPE 0 -1 -1\n";
        for (auto &pt : k.gainEnv) c += "PT " + num(pt.time) + " " + num(pt.gain) + " 0\n";
        c += ">\n";
      }
      c += ">\n";
      items.push_back(c.substr(itemStart));
    }
    c += ">\n";
    if (closes) {
      // ISBUS 2 -1 closes the folder (-2: a sub-folder and the folder around it).
      size_t pos = c.find("\nNCHAN");
      c.insert(pos, strprintf("\nISBUS 2 -%d", closes));
    }
    TrackChunk tc;
    tc.text = c;
    tc.folderDepth = -closes;
    tc.folderKey = grp;
    tc.color = tcol;
    tc.targetGuid = t.target;
    tc.items = std::move(items);

    // For an existing REAPER track: the envelopes and the time range they replace there.
    if (matched && opt.overwriteEnvelopes) {
      for (auto &pt : vol) tc.volEnv.push_back({pt.time + opt.tcOffset, pt.gain});
      for (auto &pt : t.panEnv) tc.panEnv.push_back({pt.time + opt.tcOffset, -pt.gain});
      tc.volEnvChunk = volChunk;
      tc.panEnvChunk = panChunk;
      bool first = true;
      for (auto &k : t.clips) {
        if (k.excluded) continue;
        if (first || k.pos < tc.rangeStart) tc.rangeStart = k.pos;
        if (first || k.pos + k.len > tc.rangeEnd) tc.rangeEnd = k.pos + k.len;
        first = false;
      }
      for (auto &pt : vol)
        tc.rangeStart = std::min(tc.rangeStart, pt.time), tc.rangeEnd = std::max(tc.rangeEnd, pt.time);
      for (auto &pt : t.panEnv)
        tc.rangeStart = std::min(tc.rangeStart, pt.time), tc.rangeEnd = std::max(tc.rangeEnd, pt.time);
      tc.rangeStart += opt.tcOffset;
      tc.rangeEnd += opt.tcOffset;
    }
    out.push_back(tc);
  }
  return out;
}

// Writes a complete REAPER project with the sample rate, the markers and all tracks, for the command line tool and
// REAPER's project import.
std::string Importer::projectRpp(const ImportOptions &opt) const {
  std::string r = "<REAPER_PROJECT 0.1 \"7.0/OLAAF\" 0\n";
  r += strprintf("SAMPLERATE %d 0 0\n", s_.sampleRate);
  if (opt.markers) {
    int n = 1;
    for (auto &m : s_.markers)
      r += strprintf("MARKER %d %s %s 0\n", n++, num(m.pos + opt.tcOffset).c_str(),
                     q(m.name.empty() ? m.comment : m.name).c_str());
  }
  for (auto &c : trackChunks(opt)) r += c.text; // (a new project: there are no existing tracks to match)
  r += ">\n";
  return r;
}

} // namespace olaaf
