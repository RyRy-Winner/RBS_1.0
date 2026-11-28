#pragma once
#include "raylib.h"

// Called after InitWindow (GL context exists — LoadTexture / LoadFont are safe here).
void UserInit();

// Logic, once per frame. Mouse is in canvas units (see GetWorldWidth / GetWorldHeight).
void UserUpdate();

// Drawing, once per frame. (0, 0) is the top-left of the playable canvas.
void UserDraw();

// Called after the loop, before CloseWindow. Unload textures / disconnect here.
void UserShutdown();

// Playable area in window pixels (excludes the Windows title bar).
int GetContentWidth();
int GetContentHeight();
Rectangle GetContentRect();

// Height-locked canvas: vertical size is always config.virtualHeight units.
// Width = virtualHeight * (contentWidth / contentHeight), so wide screens show more.
float GetWorldScale();
float GetWorldWidth();
float GetWorldHeight();

// Mouse in canvas units. Same as GetMousePosition() during UserUpdate / UserDraw.
Vector2 GetContentMouse();

// HUD helper. nx/ny are 0..1 (left/top → right/bottom). pad is extra canvas units.
// Align(1, 0, {-24, 16}) = 24 from the right, 16 from the top.
Vector2 Align(float nx, float ny, Vector2 pad = { 0.0f, 0.0f });

// Optional scrolling world. Target is the world-space point to put at view center.
// EndWorld() returns you to canvas/HUD space.
void BeginWorld(Vector2 target, float zoom = 1.0f);
void EndWorld();
