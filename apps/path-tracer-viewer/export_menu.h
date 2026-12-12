#pragma once
#include <SDL3/SDL.h>

/* On macOS, adds a File menu to the menu bar with "Export Image..." (Cmd+S), which pushes an SDL
 * user event of type `eventType` with code `code` when chosen. Call it once, after the window is
 * created (SDL has made the menu bar by then). Nothing elsewhere: SDL has no menus, so there the S
 * key is the way to export. */
#ifdef __APPLE__
void installExportMenu(Uint32 eventType, Sint32 code);
#else
inline void installExportMenu(Uint32 /*eventType*/, Sint32 /*code*/) {}
#endif
