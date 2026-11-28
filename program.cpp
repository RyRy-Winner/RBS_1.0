#include "raylib.h"
#include "bridge.h"
#include "draw.h"

// UserInit runs AFTER the window/GL context exists. Load textures and fonts here.
void UserInit()
{

}

// Canvas is height-locked: GetWorldHeight() is always config.virtualHeight (1080).
// GetWorldWidth() grows on wider windows. Mouse is in those units.
// HUD: Align(1, 0, {-16, 16}) for top-right. World: BeginWorld(playerPos) ... EndWorld().
void UserUpdate()
{

}

void UserDraw()
{

}

void UserShutdown()
{

}
