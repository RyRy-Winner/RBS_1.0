#include "raylib.h"
#include "rlgl.h"

#include "bridge.h"
#include "draw.h"
#include <cstdint>
#include <algorithm>
#include <iostream>

//Define variables here
const int gridRows = 12;
const int gridCols = 24;

const float gridSquareSize = GetWorldHeight()/gridRows;

uint8_t glowGrid[gridRows][gridCols] = {};

Color colorGrid[gridRows][gridCols] = {};
uint8_t pieceGrid[gridRows][gridCols] = {}; //Width, Height
// 0 = No piece
// 1 = Scout
// 2 = Tank
// 3 = Artillery
// 4 = Cargo
// 5 = Spread shot
// 6 = Road Builder
// 7 = Turret

int gridLineThickness = 2;
Rectangle board = {-gridLineThickness/2.f,-gridLineThickness/2.f,gridCols * gridSquareSize + gridLineThickness,1080.f + gridLineThickness};

Vector2 camPos = {gridCols * gridSquareSize / 2, 541};
float camScale = 1;
Vector2 camPosOriginal;
Vector2 mousePosOriginal;

float speedDecel = 2;
Vector2 speed = Vector2();

//Define custom functions here
void SetMousePositionWorld(float x, float y)
{
    float s = GetWorldScale();
    int screenX = (int)(x * s);
    int screenY = (int)(y * s);

    // Add title-bar height (custom chrome)
    screenY += (int)(40.0f * GetWindowScaleDPI().x);

    SetMousePosition(screenX, screenY);
}

void mouseWrap()
{
    Vector2 mousePos = GetMousePosition();
    Vector2 newPos = mousePos;
    bool wrapped = false;

    float w = GetWorldWidth();
    float h = GetWorldHeight();
    const float margin = 8.0f;

    if (mousePos.x <= margin)          { newPos.x = w - margin - 2.0f; wrapped = true; }
    else if (mousePos.x >= w - margin) { newPos.x = margin + 2.0f;     wrapped = true; }

    if (mousePos.y <= margin)          { newPos.y = h - margin - 2.0f; wrapped = true; }
    else if (mousePos.y >= h - margin) { newPos.y = margin + 2.0f;     wrapped = true; }

    if (wrapped) {
        mousePosOriginal.x += (newPos.x - mousePos.x);
        mousePosOriginal.y += (newPos.y - mousePos.y);
        SetMousePositionWorld(newPos.x, newPos.y);

        // Force origin to the position we just set
        // (GetMousePosition won't reflect it until next frame)
        mousePosOriginal = newPos;
    }
}

void DrawRotatedCorner(float x, float y, float size, float angleDegrees, Color innerColor, Color outerColor) {
    rlPushMatrix();
        // 1. Move the origin to the center of the corner square
        rlTranslatef(x + size * 0.5f, y + size * 0.5f, 0.0f);
        // 2. Rotate 90 (or -90) degrees
        rlRotatef(angleDegrees, 0.0f, 0.0f, 1.0f);
        // 3. Draw centered at (0, 0) with the standard Top-Left style
        Rectangle rec = { -size * 0.5f, -size * 0.5f, size, size };
        DrawRectangleGradientEx(rec, outerColor, outerColor, innerColor, outerColor);
        rlPopMatrix();
}

void DrawOutsideFade(Rectangle rect, float fadeDist, Color innerColor, Color outerColor) {
    float left   = rect.x;
    float right  = rect.x + rect.width;
    float top    = rect.y;
    float bottom = rect.y + rect.height;

    // The 4 fading edges touching the rectangle
    DrawRectangleGradientV(left, top - fadeDist, rect.width, fadeDist, outerColor, innerColor);  // Top
    DrawRectangleGradientV(left, bottom, rect.width, fadeDist, innerColor, outerColor);          // Bottom
    DrawRectangleGradientH(left - fadeDist, top, fadeDist, rect.height, outerColor, innerColor); // Left
    DrawRectangleGradientH(right, top, fadeDist, rect.height, innerColor, outerColor);           // Right

    // The 4 rotated corner squares
    DrawRotatedCorner(left - fadeDist, top - fadeDist, fadeDist, 0.0f, innerColor, outerColor);
    DrawRotatedCorner(left - fadeDist, bottom, fadeDist, -90.0f, innerColor, outerColor);
    DrawRotatedCorner(right, bottom, fadeDist, 180.0f, innerColor, outerColor);
    DrawRotatedCorner(right, top - fadeDist, fadeDist, 90.0f, innerColor, outerColor);
}

void drawGrid()
{
    int lineThickness = gridLineThickness;

    //Glow grid squares
    for (int i = 0; i < gridRows; ++i)
    {
        for (int j = 0; j < gridCols; ++j)
        {
            DrawRectangle(gridSquareSize * i, gridSquareSize * j, gridSquareSize, gridSquareSize, DARKGRAY);
        }
    }

    // Horizontal lines
    for (int i = 0; i <= gridRows; ++i)
    {
        float y = gridSquareSize * i;

        if ((float)gridRows / 2.f == (float)i)
        {
            DrawRectangle(-lineThickness/2, y-lineThickness/2, gridCols * gridSquareSize, lineThickness * 4.f, DARKGRAY);
        }
        else if ((float)gridRows / 4.f == (float)i || (float)gridRows * 3 / 4.f == (float)i)
        {
            DrawRectangle(-lineThickness/2, y-lineThickness/2, gridCols * gridSquareSize, lineThickness * 2.f, DARKGRAY);
        }
        else
        {
            DrawRectangle(-lineThickness/2, y-lineThickness/2, gridCols * gridSquareSize, lineThickness, DARKGRAY);
        }
    }

    // Vertical lines
    for (int i = 0; i < gridCols + 1; ++i)
    {
        float x = gridSquareSize * i;

        if ((float)gridCols / 2.f == (float)i)
        {
            DrawRectangle((int)x-lineThickness/2, 0-lineThickness/2, lineThickness * 4.f, gridRows * gridSquareSize, DARKGRAY);
        }
        else if ((float)gridCols / 4.f == (float)i || (float)gridCols * 3 / 4.f == (float)i)
        {
            DrawRectangle((int)x-lineThickness/2, 0-lineThickness/2, lineThickness * 2.f, gridRows * gridSquareSize, DARKGRAY);
        }
        else
        {
            DrawRectangle((int)x-lineThickness/2, 0-lineThickness/2, lineThickness, gridRows * gridSquareSize, DARKGRAY);
        }
    }

    // Fade ouside of grid
    DrawOutsideFade(board, 50.f, BLACK, {0,0,0,0});
}

void drawPieces()
{
    for (int i = 0; i < gridRows; ++i) // Give the next loop each row, top to bottom
    {
        for (int j = 0; j < gridCols; ++j)
        {
            Vector2 position = {gridSquareSize * i, gridSquareSize * j};

            if (pieceGrid[i][j] == 0)
            {
                continue;
            }
            if (pieceGrid[i][j] == 1)
            {
                DrawCircle(gridSquareSize * j + gridSquareSize / 2, gridSquareSize * i + gridSquareSize / 2, gridSquareSize * .3f, colorGrid[i][j]);
                DrawCircle(gridSquareSize * j + gridSquareSize / 2, gridSquareSize * i + gridSquareSize / 2, gridSquareSize * .25f, {18, 18, 22, 255});
                continue;
            }
            if (pieceGrid[i][j] == 2)
            {
                DrawRectangle(gridSquareSize * j + gridSquareSize * .1875f, gridSquareSize * i + gridSquareSize * .1875f, gridSquareSize * .65f, gridSquareSize * .65f, colorGrid[i][j]);
                DrawRectangle(gridSquareSize * j + gridSquareSize * .235f, gridSquareSize * i + gridSquareSize * .235f, gridSquareSize * .54f, gridSquareSize * .54f, {18, 18, 22, 255});
                continue;
            }
            if (pieceGrid[i][j] == 3)
            {
                DrawPoly({gridSquareSize * j + gridSquareSize / 2 ,gridSquareSize * i + gridSquareSize / 2 + gridSquareSize * .1f}, 3, gridSquareSize * .4f, 30, colorGrid[i][j]);
                DrawPoly({gridSquareSize * j + gridSquareSize / 2, gridSquareSize * i + gridSquareSize / 2 + gridSquareSize * .1f}, 3, gridSquareSize * .3f, 30, {18, 18, 22, 255});
                continue;
            }
            if (pieceGrid[i][j] == 4)
            {
                DrawRectangle(gridSquareSize * j + gridSquareSize * .25f, gridSquareSize * i + gridSquareSize * .1375f, gridSquareSize * .52f, gridSquareSize * .75f, colorGrid[i][j]);
                DrawRectangle(gridSquareSize * j + gridSquareSize * .3f, gridSquareSize * i + gridSquareSize * .19f, gridSquareSize * .4f, gridSquareSize * .64f, {18, 18, 22, 255});
                DrawRectangle(gridSquareSize * j + gridSquareSize * .25f, gridSquareSize * i + gridSquareSize / 2 - gridSquareSize * .05, gridSquareSize * .52f, gridSquareSize * .09f, colorGrid[i][j]);
                continue;
            }
        }
    }
}




// UserInit runs AFTER the window/GL context exists. Load textures and fonts here.
void UserInit()
{
    colorGrid[0][0] = DARKBLUE;
    pieceGrid[0][0] = 1;

    colorGrid[10][2] = DARKBLUE;
    pieceGrid[10][2] = 1;


    colorGrid[2][4] = DARKBLUE;
    pieceGrid[2][4] = 2;

    colorGrid[11][23] = DARKBLUE;
    pieceGrid[11][23] = 2;


    colorGrid[3][11] = DARKBLUE;
    pieceGrid[3][11] = 3;

    colorGrid[7][2] = DARKBLUE;
    pieceGrid[7][2] = 3;


    colorGrid[8][22] = DARKBLUE;
    pieceGrid[8][22] = 4;

    colorGrid[7][19] = DARKBLUE;
    pieceGrid[7][19] = 4;
}

// Canvas is height-locked: GetWorldHeight() is always config.virtualHeight (1080).
// GetWorldWidth() grows on wider windows. Mouse is in those units.
// HUD: Align(1, 0, {-16, 16}) for top-right. World: BeginWorld(playerPos) ... EndWorld().

void UserUpdate()
{
    Vector2 mousePos = GetMousePosition();

    if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON))
    {
        mousePosOriginal = mousePos;
    }

    if (IsMouseButtonDown(MOUSE_RIGHT_BUTTON))
    {
        float dx = mousePos.x - mousePosOriginal.x;
        float dy = mousePos.y - mousePosOriginal.y;

        camPos.x -= dx / camScale;
        camPos.y -= dy / camScale;

        Vector2 before = mousePosOriginal;
        mouseWrap();

        // Only re-sync if wrap didn't already set the origin
        if (mousePosOriginal.x == before.x && mousePosOriginal.y == before.y)
        {
            mousePosOriginal = mousePos;
        }
    }
    if (GetMouseWheelMove() != 0)
    {
        float zoomBy = (GetMouseWheelMove() * camScale) * .05;
        camScale = camScale + zoomBy;
    }
}

void UserDraw()
{
    int worldW = (int)GetWorldWidth();
    int worldH = (int)GetWorldHeight();

    float gridSquareSize = worldH/gridRows - 2 / gridCols;

    BeginWorld(camPos, camScale); // Everything between here and EndWorld(); follows the camera.

    drawGrid();
    drawPieces();

    EndWorld();
}

void UserShutdown()
{

}
