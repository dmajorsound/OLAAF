// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The REAPER extension's entry point: it registers OLAAF's action, its menu, the import of .aaf files as projects and
// the keyboard hook. There are two ways in:
//   * File > Open project, or dropping an .aaf on REAPER, opens the AAF as a new REAPER project.
//   * The action "OLAAF: Import AAF into current project..." (also under Extensions > dmajorsound > OLAAF) adds the
//     AAF's tracks to the open project, with the import window open next to REAPER.
// Both read the AAF with a progress window, show the import dialog and then write the media and build the tracks (see
// reaper/import_action.h). Everything that talks to REAPER's API is in the folder reaper.
//
// Comments that start with "Why (date, trigger)" record the reasons behind the code: why a feature exists, why it works
// this way and which alternative was dropped. When the code changes, these comments are updated, not deleted (Bernd's
// standing rule of 2026-12-16).

#define REAPERAPI_IMPLEMENT // this file holds the pointers to REAPER's functions
#include "reaper/api.h"

#include "../core/util.h"
#include "dialog.h"
#include "errorlog.h"
#include "native_window.h"
#include "reaper/choices_store.h"
#include "reaper/import_action.h"
#include "reaper/problems.h"

#include <cstring>
#include <string>

using namespace olaaf;

// ---------------------------------------------------------------- The action

// The command id REAPER gave the import action; 0 until it is registered.
static int g_cmdImport = 0;

// REAPER's action hook: runs the import action and leaves every other command to REAPER.
static bool onAction(KbdSectionInfo *sec, int command, int val, int val2, int relmode, HWND hwnd) {
  (void)sec;
  (void)val;
  (void)val2;
  (void)relmode;
  (void)hwnd;
  if (command == g_cmdImport && g_cmdImport) {
    guarded("importing an AAF", importIntoProject);
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- Extensions menu

// All dmajorsound REAPER extensions share one submenu: Extensions > dmajorsound > <tool> > <items>.
// Whichever loads first makes "dmajorsound"; the others find it by its name and add their own
// submenu, so it never shows twice. Every tool uses this same helper.
// Why (2026-12-09, 1.0.2, commit 2f47823): the import action moved from the top of the Extensions menu into a shared
// dmajorsound submenu, so it shows once however many dmajorsound tools are installed.
static HMENU findOrAddSubmenu(HMENU parent, const char *name) {
  int n = GetMenuItemCount(parent);
  for (int i = 0; i < n; i++) {
    char buf[256] = "";
    MENUITEMINFO mi;
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    mi.fMask = MIIM_TYPE | MIIM_SUBMENU;
    mi.dwTypeData = buf;
    mi.cch = sizeof(buf);
    if (GetMenuItemInfo(parent, i, TRUE, &mi) && mi.hSubMenu && !strcmp(buf, name)) return mi.hSubMenu;
  }
  HMENU sub = CreatePopupMenu();
  MENUITEMINFO mi;
  memset(&mi, 0, sizeof(mi));
  mi.cbSize = sizeof(mi);
  mi.fMask = MIIM_TYPE | MIIM_SUBMENU;
  mi.fType = MFT_STRING;
  mi.hSubMenu = sub;
  mi.dwTypeData = (char *)name;
  InsertMenuItem(parent, 0, TRUE, &mi); // on top: the extensions' own entries come before third-party submenus
  return sub;
}

// Adds "Import AAF..." to Extensions > dmajorsound > OLAAF when REAPER builds its Extensions menu.
static void menuHook(const char *menuId, void *menu, int flag) {
  if (flag != 0 || !menu || !g_cmdImport || strcmp(menuId, "Main extensions")) return;
  HMENU tool = findOrAddSubmenu(findOrAddSubmenu((HMENU)menu, "dmajorsound"), "OLAAF");
  MENUITEMINFO mi;
  memset(&mi, 0, sizeof(mi));
  mi.cbSize = sizeof(mi);
  mi.fMask = MIIM_TYPE | MIIM_ID;
  mi.fType = MFT_STRING;
  mi.wID = (UINT)g_cmdImport;
  mi.dwTypeData = (char *)"Import AAF...";
  InsertMenuItem(tool, GetMenuItemCount(tool), TRUE, &mi);
}

// ---------------------------------------------------------------- Project import (an .aaf opened as a project)

// Tells REAPER which files OLAAF opens as projects: those ending in .aaf.
static bool wantProjectFile(const char *fn) { return fn && lower(fileExt(fn)) == "aaf"; }

// Lists the file types for REAPER's Open project dialog: just AAF.
static const char *enumFileExtensions(int i, char **desc) {
  if (i == 0) {
    if (desc) *desc = (char *)"AAF projects (OLAAF)";
    return "AAF";
  }
  if (desc) *desc = nullptr;
  return nullptr;
}

// REAPER's project import hook: openAafAsProject, with any exception caught and logged (see guarded). Returns 0 on
// success and -1 when the import failed or was closed.
static int loadProject(const char *fn, ProjectStateContext *ctx) {
  int result = -1;
  guarded("opening an AAF as a project", [&]() { result = openAafAsProject(fn, ctx); });
  return result;
}

// The project import registration for REAPER.
static project_import_register_t g_projImport = {wantProjectFile, enumFileExtensions, loadProject};

// ---------------------------------------------------------------- Entry

// The keyboard hook: keys go to the import dialog first while it is open (see dialogTranslateKey).
// Why (2026-11-23, commit 24de691): keys reach the import window through REAPER's accelerator hook: without it M (mute)
// did not work in the window on Windows.
static int translateAccel(MSG *msg, accelerator_register_t *) { return dialogTranslateKey(msg); }
static accelerator_register_t g_accel = {translateAccel, true, nullptr};

// REAPER calls this when it loads the extension (with `rec`) and when it quits (without). Loading checks the API,
// cleans up what older versions and earlier sessions left behind, and registers the action, the project import, the
// menu and the keyboard hook. Quitting deletes the session's temp folder and unregisters everything.
extern "C" REAPER_PLUGIN_DLL_EXPORT int REAPER_PLUGIN_ENTRYPOINT(REAPER_PLUGIN_HINSTANCE hInstance,
                                                                 reaper_plugin_info_t *rec) {
  if (!rec) {
    errorLogShutdown(); // REAPER quits normally: not a crash
    removeTree(sessionTempFolder());
    plugin_register("-hookcommand2", (void *)onAction);
    plugin_register("-projectimport", &g_projImport);
    plugin_register("-hookcustommenu", (void *)menuHook);
    plugin_register("-accelerator", &g_accel);
    return 0;
  }
  if (rec->caller_version != REAPER_PLUGIN_VERSION || !rec->GetFunc) return 0;
  if (REAPERAPI_LoadAPI(rec->GetFunc) != 0) return 0;
  moveOldOlaafFolder();
  cleanOldTempFolders();
  errorLogInit(); // also notes a REAPER session that ended while OLAAF was busy
  setModuleInstance((void *)hInstance);

  // Why (2026-12-09, 1.0.2, commit 2f47823): the action's name in the action list stayed the same when the menu
  // moved.
  static custom_action_register_t act = {0, "DMAJORSOUND_OLAAF_IMPORT", "OLAAF: Import AAF into current project...",
                                         nullptr};
  g_cmdImport = plugin_register("custom_action", &act);
  plugin_register("hookcommand2", (void *)onAction);
  plugin_register("projectimport", &g_projImport);
  AddExtensionsMainMenu();
  plugin_register("hookcustommenu", (void *)menuHook);
  plugin_register("accelerator", &g_accel);
  return 1;
}
