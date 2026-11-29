#include "raylib.h"
#include "bridge.h"
#include "draw.h"
#include <algorithm>

//Define variables here
const int gridRows = 12;
const int gridCols = 24;

const float gridSquareSize = GetWorldHeight()/gridRows;

int grid[gridRows][gridCols]; //Width, Height

Vector2 camPos = {gridCols * gridSquareSize / 2, 541};
float camScale = 1;
Vector2 camPosOriginal;
Vector2 mousePosOriginal;

float speedDecel = 2;
Vector2 speed = Vector2();

// UserInit runs AFTER the window/GL context exists. Load textures and fonts here.
void UserInit()
{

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
        camPosOriginal = camPos;
    }
    if (IsMouseButtonDown(MOUSE_RIGHT_BUTTON))
    {
        camPos.x = camPosOriginal.x + (mousePosOriginal.x - mousePos.x) / camScale;
        camPos.y = camPosOriginal.y + (mousePosOriginal.y - mousePos.y) / camScale;
    }
    if (GetMouseWheelMove() != 0)
    {
        float zoomBy = (GetMouseWheelMove() * camScale) * .05;
        camScale = camScale + zoomBy;
    }
}

void UserDraw()
{
    int lineThickness = 2.f;
    int worldW = (int)GetWorldWidth();
    int worldH = (int)GetWorldHeight();

    float gridSquareSize = worldH/gridRows;

    BeginWorld(camPos, camScale); //Everything between here and EndWorld(); follows the camera.
    // Horizontal lines
    for (int i = 0; i <= gridRows; ++i)
    {
        float y = gridSquareSize * i;
        DrawRectangle(0, y, gridCols * gridSquareSize, lineThickness, DARKGRAY);

        if ((float)gridRows / 2.f == (float)i)
        {
            DrawRectangle(0, y, gridCols * gridSquareSize, lineThickness * 4.f, DARKGRAY);
        }
        else if ((float)gridRows / 4.f == (float)i || (float)gridRows * 3 / 4.f == (float)i)
        {
            DrawRectangle(0, y, gridCols * gridSquareSize, lineThickness * 2.f, DARKGRAY);
        }
        else
        {
            DrawRectangle(0, y, gridCols * gridSquareSize, lineThickness, DARKGRAY);
        }
    }

    // Vertical lines
    for (int i = 0; i < gridCols + 1; ++i)
    {
        float x = gridSquareSize * i;
        if ((float)gridCols / 2.f == (float)i)
        {
            DrawRectangle((int)x, 0, lineThickness * 4.f, gridRows * gridSquareSize, DARKGRAY);
        }
        else if ((float)gridCols / 4.f == (float)i || (float)gridCols * 3 / 4.f == (float)i)
        {
            DrawRectangle((int)x, 0, lineThickness * 2.f, gridRows * gridSquareSize, DARKGRAY);
        }
        else
        {
            DrawRectangle((int)x, 0, lineThickness, gridRows * gridSquareSize, DARKGRAY);
        }


    }
    EndWorld();
}

void UserShutdown()
{

}
