// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The two ways to import an AAF: into the open project, and as a project of its own.

#pragma once

class ProjectStateContext;

namespace olaaf {

// The action "Import AAF into current project": the start window, then the AAFs are read and the import window opens
// next to REAPER. The import runs when that window is closed with Build session.
void importIntoProject();

// Opens an AAF as a new REAPER project: runs the import with the modal dialog, then hands REAPER the project text
// line by line. The audio goes next to the AAF unless the dialog says otherwise. Returns 0 on success and -1 when the
// import failed or was closed.
int openAafAsProject(const char *aaf, ProjectStateContext *project);

} // namespace olaaf
