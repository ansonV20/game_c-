#pragma once

#include "Player.hpp"

class Game {
 public:
  bool Initialize();
  void Run();
  void Shutdown();

 private:
  void Update(float deltaTime);
  void Render() const;

  int screenWidth_ = 960;
  int screenHeight_ = 540;
  Player player_;
};
