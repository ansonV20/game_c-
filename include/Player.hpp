#pragma once

#include "raylib.h"

class Player {
 public:
  void Initialize(float x, float y);
  void Update(float deltaTime, int screenWidth, int screenHeight);
  void Draw() const;

 private:
  Rectangle rect_{};
  float speed_ = 280.0f;
};
