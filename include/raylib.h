#pragma once

// Prefer the real raylib header fetched by CMake when available.
#if __has_include("../build/_deps/raylib-src/src/raylib.h")
#include "../build/_deps/raylib-src/src/raylib.h"
#elif defined(__INTELLISENSE__)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Color {
  unsigned char r;
  unsigned char g;
  unsigned char b;
  unsigned char a;
} Color;

typedef struct Rectangle {
  float x;
  float y;
  float width;
  float height;
} Rectangle;

static const Color RAYWHITE = {245, 245, 245, 255};
static const Color LIGHTGRAY = {200, 200, 200, 255};
static const Color SKYBLUE = {102, 191, 255, 255};

#define KEY_A 65
#define KEY_D 68
#define KEY_S 83
#define KEY_W 87
#define KEY_LEFT 263
#define KEY_RIGHT 262
#define KEY_UP 265
#define KEY_DOWN 264

void InitWindow(int width, int height, const char* title);
void CloseWindow(void);
int WindowShouldClose(void);
void SetTargetFPS(int fps);
float GetFrameTime(void);

void BeginDrawing(void);
void EndDrawing(void);
void ClearBackground(Color color);
void DrawText(const char* text, int posX, int posY, int fontSize, Color color);
void DrawRectangleRounded(Rectangle rec, float roundness, int segments, Color color);
int IsKeyDown(int key);

#ifdef __cplusplus
}
#endif

#else
#error "raylib.h not found. Run CMake configure to fetch raylib into build/_deps."
#endif
