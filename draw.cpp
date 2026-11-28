#include "draw.h"

void DrawSpriteSrc(Texture2D tex, Rectangle source, Vector2 pos, float scale,
                   float rotation, Vector2 originNorm, Color tint) {
    float dw = source.width * scale;
    float dh = source.height * scale;
    Rectangle dest = { pos.x, pos.y, dw, dh };
    Vector2 origin = { dw * originNorm.x, dh * originNorm.y };
    DrawTexturePro(tex, source, dest, origin, rotation, tint);
}

void DrawSprite(Texture2D tex, Vector2 pos, float scale, float rotation,
                Vector2 originNorm, Color tint) {
    Rectangle source = { 0, 0, (float)tex.width, (float)tex.height };
    DrawSpriteSrc(tex, source, pos, scale, rotation, originNorm, tint);
}
