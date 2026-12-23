// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reading REAPER track templates and merging them with the imported tracks (see track_template.h). A template is
// plain REAPER chunk text; only NAME, ISBUS and AUXRECV lines are interpreted, everything else is passed through
// unchanged.

#include "track_template.h"
#include "audiofile.h"
#include "sort_rules.h"
#include "util.h"

#include <cstdio>
#include <set>
#include <sstream>

namespace olaaf {

// Returns a line without blanks, tabs and carriage returns at either end.
static std::string trimmed(const std::string &l) {
  size_t a = l.find_first_not_of(" \t\r"), b = l.find_last_not_of(" \t\r");
  return a == std::string::npos ? std::string() : l.substr(a, b - a + 1);
}

// Removes the quotes REAPER puts around a value ("...", '...' or `...`).
static std::string unquote(std::string v) {
  v = trimmed(v);
  if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'' || v[0] == '`') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
  return v;
}

// Splits a template's text into its tracks. Each <TRACK ...> block is collected with its nesting; its name and folder
// depth (from ISBUS) are read on the way. ID and GUID lines are dropped.
std::vector<TemplateTrack> parseTrackTemplate(const std::string &text) {
  std::vector<TemplateTrack> out;
  std::istringstream in(text);
  std::string line;
  int level = 0;
  TemplateTrack cur;
  while (std::getline(in, line)) {
    std::string t = trimmed(line);
    if (t.empty()) continue;
    if (level == 0) {
      if (t.rfind("<TRACK", 0) == 0) {
        cur = TemplateTrack();
        cur.chunk = "<TRACK\n";
        level = 1;
      }
      continue;
    }
    // A new GUID for everything: REAPER makes them when they are missing, so the same template can be added more than
    // once.
    std::string head = t.substr(0, t.find(' '));
    if (head == "TRACKID" || head == "GUID" || head == "IGUID" || head == "FXID") continue;
    if (level == 1 && head == "NAME") cur.name = unquote(t.substr(4));
    if (level == 1 && head == "ISBUS") {
      int a = 0, b = 0;
      if (sscanf(t.c_str() + 5, "%d %d", &a, &b) == 2) cur.depth = a == 1 ? 1 : (a == 2 ? b : 0);
    }
    if (t[0] == '<') level++;
    else if (t == ">") level--;
    cur.chunk += t + "\n";
    if (level == 0) out.push_back(cur);
  }
  return out;
}

// Reads and parses a .RTrackTemplate file. Returns false with a readable message when the file can't be opened or
// holds no tracks.
bool readTrackTemplate(const std::string &path, std::vector<TemplateTrack> *out, std::string *error) {
  FILE *f = openUtf8(path, "rb");
  if (!f) {
    if (error) *error = "The track template " + baseName(path) + " can't be opened.";
    return false;
  }
  std::string text;
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
  fclose(f);
  *out = parseTrackTemplate(text);
  if (out->empty()) {
    if (error) *error = baseName(path) + " holds no tracks.";
    return false;
  }
  return true;
}

// Pairs the AAF's top-level folders with template tracks: first by the same name, then by the same kind (a template
// track called "Dialog" takes DX), preferring template folder tracks. Every template track is used once at most.
std::map<std::string, int> matchTemplate(const std::vector<TemplateTrack> &tpl, const std::vector<Folder> &all) {
  std::map<std::string, int> out;
  std::vector<Folder> folders; // The top-level folders: a sub-folder's tracks go with the folder around it.
  for (auto &f : all)
    if (f.parent.empty()) folders.push_back(f);
  std::set<int> used;
  // The same name first ("FX" -> "FX"), then the same kind ("Dialog" -> DX), folder tracks first.
  for (auto &f : folders)
    for (size_t i = 0; i < tpl.size(); i++)
      if (!used.count((int)i) && lower(trimmed(tpl[i].name)) == lower(trimmed(f.name))) {
        out[f.key] = (int)i;
        used.insert((int)i);
        break;
      }
  for (int pass = 0; pass < 2; pass++)
    for (auto &f : folders) {
      if (out.count(f.key)) continue;
      std::string kind = trackGroup(f.name);
      if (kind == "OTHER") kind = f.key;
      for (size_t i = 0; i < tpl.size(); i++) {
        if (used.count((int)i) || (pass == 0 && tpl[i].depth != 1)) continue;
        if (tpl[i].name.empty() || trackGroup(tpl[i].name) != kind) continue;
        out[f.key] = (int)i;
        used.insert((int)i);
        break;
      }
    }
  return out;
}

// Builds the final track list with the template in it. Template tracks keep their order; AAF tracks of a matched
// folder go inside their template track (a plain template track becomes a folder for them), sends between template
// tracks are renumbered for their new positions, and folder depths are balanced so the remaining AAF tracks come
// after the template.
std::vector<TrackChunk> applyTrackTemplate(const std::vector<TrackChunk> &chunks, const std::vector<TemplateTrack> &tpl,
                                           const std::vector<Folder> &folders, int base) {
  std::map<std::string, int> match = matchTemplate(tpl, folders);
  // A sub-folder counts as the folder around it: its tracks go into that folder's template track.
  for (auto &f : folders)
    if (!f.parent.empty() && match.count(f.parent)) match[f.key] = match[f.parent];
  std::map<int, std::vector<const TrackChunk *>> into; // template index -> AAF tracks going in
  for (auto &c : chunks)
    if (c.targetGuid.empty() && !c.isFolder && match.count(c.folderKey)) into[match[c.folderKey]].push_back(&c);

  std::vector<TrackChunk> out, rest;
  for (auto &c : chunks) {
    // Tracks put on existing REAPER tracks get no new index; tracks going into the template (and their folder
    // tracks, not needed there) are placed below.
    if (!c.targetGuid.empty()) {
      out.push_back(c);
      continue;
    }
    if (match.count(c.folderKey)) continue;
    if (c.text.find("NAME \"VIDEO\"") != std::string::npos && c.folderKey.empty() && rest.empty()) out.push_back(c);
    else rest.push_back(c);
  }
  // Where each template track ends up (for the sends between them).
  int at = 0;
  for (auto &c : out)
    if (c.targetGuid.empty()) at++;
  std::vector<int> pos(tpl.size());
  {
    int p = at;
    for (size_t i = 0; i < tpl.size(); i++) {
      pos[i] = p;
      p += 1 + (into.count((int)i) ? (int)into[(int)i].size() : 0);
    }
  }
  int sum = 0;
  size_t firstTpl = out.size();
  for (size_t i = 0; i < tpl.size(); i++) {
    TrackChunk t;
    std::string text;
    std::istringstream in(tpl[i].chunk);
    std::string line;
    // AUXRECV <source track> ...: the source is renumbered for where that template track ends up.
    while (std::getline(in, line)) {
      if (line.rfind("AUXRECV ", 0) == 0) {
        int src = atoi(line.c_str() + 8);
        size_t sp = line.find(' ', 8);
        if (src >= 0 && src < (int)tpl.size() && sp != std::string::npos)
          line = "AUXRECV " + std::to_string(base + pos[(size_t)src]) + line.substr(sp);
      }
      text += line + "\n";
    }
    t.text = text;
    t.folderDepth = tpl[i].depth;
    auto kids = into.find((int)i);
    if (kids == into.end() || kids->second.empty()) {
      sum += t.folderDepth;
      out.push_back(t);
      continue;
    }
    // A plain track becomes a folder; its own depth change moves to its last AAF track.
    int closes = tpl[i].depth == 1 ? 0 : tpl[i].depth - 1;
    t.folderDepth = 1;
    out.push_back(t);
    sum += 1;
    for (size_t k = 0; k < kids->second.size(); k++) {
      TrackChunk c = *kids->second[k];
      c.folderDepth = k + 1 == kids->second.size() ? closes : 0;
      sum += c.folderDepth;
      out.push_back(c);
    }
  }
  // A template that leaves folders open: close them before the other AAF tracks.
  if (sum > 0 && out.size() > firstTpl) out.back().folderDepth -= sum;
  for (auto &c : rest) out.push_back(c);
  return out;
}

} // namespace olaaf
