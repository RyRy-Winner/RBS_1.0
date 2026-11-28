#pragma once
#include "raylib.h"

// Sprite helpers in the current camera space (canvas or world).
// originNorm: {0,0} = top-left of the sprite, {0.5,0.5} = center, {1,0} = top-right.

void DrawSprite(Texture2D tex, Vector2 pos, float scale = 1.0f, float rotation = 0.0f,
                Vector2 originNorm = { 0.0f, 0.0f }, Color tint = WHITE);

void DrawSpriteSrc(Texture2D tex, Rectangle source, Vector2 pos, float scale = 1.0f,
                   float rotation = 0.0f, Vector2 originNorm = { 0.0f, 0.0f }, Color tint = WHITE);
