// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Small helpers used everywhere: path and file name handling, file system access that works with
// UTF-8 paths on every platform, the session's temporary folder, and printf-style formatting into
// a std::string. Nothing here knows about AAF or REAPER.

#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace olaaf {

// ---- Paths and file names ----

// Returns the string in lower case (ASCII letters only).
std::string lower(std::string s);

// Returns the extension of a path without the dot ("wav"), or "" when there is none.
std::string fileExt(const std::string &path);

// Returns the last part of a path ("file.wav").
std::string baseName(const std::string &path);

// Returns the last part of a path without its extension ("file").
std::string stemName(const std::string &path);

// Returns the folder part of a path, or "." when the path has no folder.
std::string dirName(const std::string &path);

// Joins a folder and a name with the platform's separator (no double separator).
std::string joinPath(const std::string &a, const std::string &b);

// ---- Files and folders ----

// True when the path names an existing regular file.
bool fileExists(const std::string &path);

// Creates a folder and all missing parent folders. True when the folder exists afterwards.
bool makeDirs(const std::string &path);

// Renames or moves a file or folder; an existing `to` is replaced. True on success.
bool renamePath(const std::string &from, const std::string &to);

// Deletes one file (or an empty folder); errors are ignored.
void removePath(const std::string &path);

// Deletes the oldest files directly in a folder (not in its subfolders) until the folder holds at
// most maxBytes.
void trimFolder(const std::string &dir, uint64_t maxBytes);

// Returns the folder for this REAPER's working files in the system temp folder
// ("OLAAF-<process id>"). The folder is not created here.
std::string sessionTempFolder();

// Removes OLAAF-* folders in the system temp folder that nothing has written to for a day. Such
// folders are left behind when REAPER crashes during an import.
void cleanOldTempFolders();

// Deletes a folder and everything in it. Returns false if something is left.
bool removeTree(const std::string &dir);

// Returns the names of the files in a folder (not in its subfolders).
std::vector<std::string> listFiles(const std::string &dir);

// Reads the size and the last change time of a file, used to tell whether a cache is still valid.
// Returns false if the file isn't there.
bool fileStamp(const std::string &path, uint64_t *size, int64_t *changed);

// Copies a file, replacing an existing target. True on success.
bool copyFile(const std::string &from, const std::string &to);

// Returns a name that is safe as a file name: / \ : * ? " < > | and control characters become "_".
std::string safeFileName(const std::string &name);

// Returns the path itself if it is free, otherwise the first free variant with -1, -2 ... added.
std::string uniquePath(const std::string &path);

// Turns a file URI into a local path: "file:///Volumes/x/a%20b.wav" -> "/Volumes/x/a b.wav".
std::string uriToPath(const std::string &uri);

// Lists all files below `dir` (at most maxDepth folders deep and at most maxFiles entries) as
// pairs of lower-case file name and full path. Used to find media files by name quickly.
void indexFolder(const std::string &dir, int maxDepth, std::vector<std::pair<std::string, std::string>> *out,
                 size_t maxFiles = 400000);

// ---- Text ----

// Splits a text at every `separator`. An empty text gives one empty part.
std::vector<std::string> splitText(const std::string &text, char separator);

// Joins the parts with `separator` between them.
std::string joinText(const std::vector<std::string> &parts, const std::string &separator);

// printf into a std::string (up to 4095 characters).
std::string strprintf(const char *fmt, ...);

} // namespace olaaf
