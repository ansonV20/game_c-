#include "Game.hpp"

#include "raylib.h"

bool Game::Initialize() {
  InitWindow(screenWidth_, screenHeight_, "2D C++ Game - Starter");
  SetTargetFPS(60);

  player_.Initialize(
      static_cast<float>(screenWidth_ / 2 - 20),
      static_cast<float>(screenHeight_ / 2 - 20));
  return true;
}

void Game::Run() {
  while (!WindowShouldClose()) {
    const float deltaTime = GetFrameTime();
    Update(deltaTime);
    Render();
  }
}

void Game::Shutdown() {
  CloseWindow();
}

void Game::Update(float deltaTime) {
  player_.Update(deltaTime, screenWidth_, screenHeight_);
}

void Game::Render() const {
  BeginDrawing();
  ClearBackground(Color{20, 25, 38, 255});

  DrawText("2D C++ Starter", 20, 20, 30, RAYWHITE);
  DrawText("Move with WASD or Arrow Keys", 20, 60, 20, LIGHTGRAY);

  player_.Draw();

  EndDrawing();
}
