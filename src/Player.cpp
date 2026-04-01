#include "Player.hpp"

void Player::Initialize(float x, float y) {
  rect_ = Rectangle{x, y, 40.0f, 40.0f};
}

void Player::Update(float deltaTime, int screenWidth, int screenHeight) {
  float moveX = 0.0f;
  float moveY = 0.0f;

  if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) {
    moveX -= 1.0f;
  }
  if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) {
    moveX += 1.0f;
  }
  if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) {
    moveY -= 1.0f;
  }
  if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) {
    moveY += 1.0f;
  }

  rect_.x += moveX * speed_ * deltaTime;
  rect_.y += moveY * speed_ * deltaTime;

  if (rect_.x < 0.0f) {
    rect_.x = 0.0f;
  }
  if (rect_.y < 0.0f) {
    rect_.y = 0.0f;
  }
  if (rect_.x + rect_.width > static_cast<float>(screenWidth)) {
    rect_.x = static_cast<float>(screenWidth) - rect_.width;
  }
  if (rect_.y + rect_.height > static_cast<float>(screenHeight)) {
    rect_.y = static_cast<float>(screenHeight) - rect_.height;
  }
}

void Player::Draw() const {
  DrawRectangleRounded(rect_, 0.2f, 6, SKYBLUE);
}
