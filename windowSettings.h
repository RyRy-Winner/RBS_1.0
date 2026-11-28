#pragma once
#include "raylib.h"

struct WindowSettings {
    const char* windowTitle;
    const char* iconPath;   // .png; empty or missing file is fine

    int windowWidth;
    int windowHeight;
    int minWidth;
    int minHeight;

    // Layout is height-locked: this many vertical units always fill the playable area.
    // Horizontal units grow/shrink with aspect ratio (ultrawide sees more world).
    int virtualHeight;

    // 0 = no extra cap (FLAG_VSYNC_HINT still applies when vsync is true)
    int targetFPS;
    // KEY_NULL = do not quit on Esc. Set KEY_ESCAPE if you want that.
    int exitKey;
    bool vsync;

    Color backgroundColor;
    Color gridColor;
    Color titleBarColor;
    Color titleTextColor;

    Color iconColor;
    Color closeHoverColor;
    Color maxHoverColor;
    Color minHoverColor;
};

extern WindowSettings config;
