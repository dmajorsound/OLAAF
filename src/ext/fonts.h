// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The UI fonts, embedded in the extension and registered for this process only, so OLAAF looks the same on
// Mac and Windows: Mulish for text, Red Hat Mono for timecodes and numbers (as MARK). Built from the
// originals by tools/make_fonts.py: text Regular 400 / Bold = SemiBold 600, mono Regular = Medium 500.

#pragma once

namespace olaaf {

// Returns the face name to pass to CreateFont, for text or (mono) for timecodes and numbers. The embedded
// fonts are registered on first use; if that fails, a system font is returned.
const char *uiFontFace(bool mono);

} // namespace olaaf
