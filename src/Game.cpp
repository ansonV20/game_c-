#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "raylib.h"

bool Game::Initialize() {
  InitWindow(screenWidth_, screenHeight_, "Defend Invaders");
  // Disable raylib default ESC-to-close so ESC can be used for pause/control flow.
  SetExitKey(KEY_NULL);
  SetTargetFPS(60);
  InitAudioDevice();

  rng_.seed(static_cast<unsigned int>(GetTime() * 1000.0));
  laneCenterYs_[0] = static_cast<float>(screenHeight_ / 2);
  laneCenterYs_[1] = static_cast<float>(screenHeight_ / 2);
  laneStartX_ = 170.0f;
  const float laneRightPadding = 30.0f;
  const float laneWidth = static_cast<float>(screenWidth_) - laneStartX_ - laneRightPadding;
  laneCellWidth_ = std::clamp(laneWidth / static_cast<float>(laneGridCount_), 30.0f, 42.0f);
  laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
  screenState_ = ScreenState::Start;
  gameOver_ = false;
  LoadMusicAssets();
  LoadSoundAssets();
  PlayBgmForCurrentState();
  InitializeBossConfigs();

  return true;
}

void Game::InitializeBossConfigs() {
  // Initialize default configs for all boss levels
  for (int i = 0; i < 21; ++i) {
    bossConfigs_[i] = BossData{
        .maxHealth = 100,
        .damagePerKill = 1,
        .damagePerNKill = 10,
        .waveMinSpawn = 1,
        .waveMaxSpawn = 3,
        .megaAttackSpawn = 15,
        .waveInterval = 10.0f,
        .megaAttackInterval = 30.0f,
        .infiniteShots = false,
    };
  }

  // Level 10 (index 10) boss has infinite shots
  bossConfigs_[10].infiniteShots = true;

  // Level 20 (index 20) boss - Purple Hexagram with continuous spawning
  // Phase 1: 100 HP, spawn at normal level 20 rate; stops 7s after 10+ damage
  // Phase 2: 50 HP, two triangles (red fast + purple normal)
  bossConfigs_[20].maxHealth = 150;  // Total: 100 + 50 HP across two phases
  bossConfigs_[20].damagePerKill = 1;
  bossConfigs_[20].damagePerNKill = 10;
  bossConfigs_[20].waveMinSpawn = 1;
  bossConfigs_[20].waveMaxSpawn = 3;
  bossConfigs_[20].waveInterval = 0.85f;  // Slightly faster than previous setting
  bossConfigs_[20].infiniteShots = false;
}

int Game::ScoreTargetForLevel(int level) const {
  if (level <= 1) {
    return 250;
  }
  if (level == 2) {
    return 500;
  }
  if (level == 3) {
    return 1000;
  }
  if (level == 4) {
    return 2000;
  }
  if (level == 5) {
    return 3000;
  }

  int target = 3000;
  int currentLevel = 5;
  int increment = 1500;
  while (currentLevel < level) {
    target += increment;
    currentLevel++;
    if ((currentLevel - 5) % 5 == 0) {
      increment += 500;
    }
  }
  return target;
}

int Game::ShotLimitForRound(int roundNumber) const {
  if (roundNumber == 10) {
    // Level 10 boss fight keeps infinite shots.
    return 9999;
  }

  const int roundsPerSet = 10;
  const int invaderBase = 5;
  const int invaderStep = 2;

  const int periodIndex = (roundNumber - 1) / roundsPerSet;
  const int setStartInvaders = invaderBase + periodIndex * invaderStep;

  // Round 10 is boss-only, so block 1 uses round 9 as its regular-wave benchmark.
  const int maxRoundIndexInBlock = periodIndex == 0 ? (roundsPerSet - 2) : (roundsPerSet - 1);
  const int maxRegularInvadersPerLaneInBlock =
      setStartInvaders + maxRoundIndexInBlock * invaderStep;

  const int benchmarkRound = periodIndex * roundsPerSet + maxRoundIndexInBlock + 1;
  const int laneCountAtBenchmark = benchmarkRound >= 5 ? 2 : 1;
  const int maxRegularInvadersInBlock = maxRegularInvadersPerLaneInBlock * laneCountAtBenchmark;

  int shotsLimit =
      static_cast<int>(std::ceil(static_cast<float>(maxRegularInvadersInBlock) * 1.5f)) +
      shotsLimitOffset_;

  if (roundNumber == 20) {
    shotsLimit += 20;
  }

  return shotsLimit;
}

void Game::ResizeLaneGrid(int newGridCount) {
  newGridCount = std::clamp(newGridCount, 10, laneGridCountMax_);
  if (newGridCount == laneGridCount_) {
    return;
  }

  laneGridCount_ = newGridCount;
  const float laneRightPadding = 30.0f;
  const float laneWidth = static_cast<float>(screenWidth_) - laneStartX_ - laneRightPadding;
  laneCellWidth_ = std::clamp(laneWidth / static_cast<float>(laneGridCount_), 30.0f, 42.0f);

  for (int laneIndex = 0; laneIndex < 2; ++laneIndex) {
    laneSlots_[laneIndex].resize(laneGridCount_, std::nullopt);
  }
}

bool Game::IsLevelUpOptionAvailable(LevelUpOption option) const {
  if (option == LevelUpOption::IncreaseLife) {
    return true;
  }
  if (option == LevelUpOption::IncreaseShots) {
    return true;
  }
  if (option == LevelUpOption::LongerLine) {
    return playerLevel_ >= 3 && laneGridCount_ < laneGridCountMax_;
  }
  if (option == LevelUpOption::UnlockExplode) {
    return playerLevel_ >= 5 && !hasExplodeSkill_;
  }
  if (option == LevelUpOption::UnlockUHitHints) {
    return playerLevel_ >= 5 && !hasUHitHintsSkill_;
  }
  if (option == LevelUpOption::UnlockTimeStop) {
    return playerLevel_ >= 7 && !hasTimeStopSkill_;
  }
  return false;
}

std::string Game::LevelUpOptionLabel(LevelUpOption option) const {
  if (option == LevelUpOption::IncreaseLife) {
    return "+1 Life";
  }
  if (option == LevelUpOption::IncreaseShots) {
    return "+3 Shot Limit";
  }
  if (option == LevelUpOption::LongerLine) {
    return "+1 Grid Line Length";
  }
  if (option == LevelUpOption::UnlockExplode) {
    return "Explosion";
  }
  if (option == LevelUpOption::UnlockUHitHints) {
    return "Hit Hints";
  }
  return "Time Stop";
}

void Game::RollLevelUpChoices() {
  std::vector<LevelUpOption> pool;
  const std::array<LevelUpOption, 6> options = {
      LevelUpOption::IncreaseLife,
      LevelUpOption::IncreaseShots,
      LevelUpOption::LongerLine,
      LevelUpOption::UnlockExplode,
      LevelUpOption::UnlockUHitHints,
      LevelUpOption::UnlockTimeStop,
  };

  for (LevelUpOption option : options) {
    if (IsLevelUpOptionAvailable(option)) {
      pool.push_back(option);
    }
  }

  if (pool.size() < 2) {
    levelUpChoices_[0] = LevelUpOption::IncreaseLife;
    levelUpChoices_[1] = LevelUpOption::IncreaseShots;
    return;
  }

  std::shuffle(pool.begin(), pool.end(), rng_);
  levelUpChoices_[0] = pool[0];
  levelUpChoices_[1] = pool[1];
}

void Game::TryQueueLevelUpChoices() {
  if (screenState_ != ScreenState::Playing || levelUpPending_) {
    return;
  }

  const int requiredScore = ScoreTargetForLevel(playerLevel_ + 1);
  if (score_ < requiredScore) {
    return;
  }

  playerLevel_++;
  nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
  RollLevelUpChoices();
  levelUpPending_ = true;
}

void Game::ApplyLevelUpOption(LevelUpOption option) {
  bool unlockedSkillThisChoice = false;

  if (option == LevelUpOption::IncreaseLife) {
    lives_ += 1;
  } else if (option == LevelUpOption::IncreaseShots) {
    shotsLimitOffset_ += 3;
    if (!HasInfiniteShots()) {
      shotsRemaining_ += 3;
    }
  } else if (option == LevelUpOption::LongerLine) {
    ResizeLaneGrid(laneGridCount_ + 1);
  } else if (option == LevelUpOption::UnlockExplode) {
    unlockedSkillThisChoice = !hasExplodeSkill_;
    hasExplodeSkill_ = true;
    explodeCharges_ = std::max(explodeCharges_, 1);
  } else if (option == LevelUpOption::UnlockUHitHints) {
    unlockedSkillThisChoice = !hasUHitHintsSkill_;
    hasUHitHintsSkill_ = true;
  } else if (option == LevelUpOption::UnlockTimeStop) {
    unlockedSkillThisChoice = !hasTimeStopSkill_;
    hasTimeStopSkill_ = true;
    timeStopCharges_ = std::max(timeStopCharges_, 1);
  }

  if (unlockedSkillThisChoice && !shownFirstSkillWhatsNew_) {
    shownFirstSkillWhatsNew_ = true;
    ShowWhatsNewPopup("You unlocked your first skill! Use keys 1/2/3 to cast skills.");
  }

  levelUpPending_ = false;
  if (creatorPregameLeveling_) {
    QueueCreatorPregameLevelUp();
    return;
  }
  TryQueueLevelUpChoices();
}

void Game::QueueCreatorPregameLevelUp() {
  if (!creatorPregameLeveling_) {
    return;
  }

  if (creatorPregameLevelUpRemaining_ <= 0) {
    creatorPregameLeveling_ = false;
    if (playerLevel_ < 1) {
      playerLevel_ = 1;
    }
    nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
    return;
  }

  playerLevel_ += 1;
  nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
  RollLevelUpChoices();
  levelUpPending_ = true;
  creatorPregameLevelUpRemaining_--;
}

void Game::OnEnemyDefeatedForSkills() {
  if (hasExplodeSkill_ && explodeCharges_ < explodeMaxHold_) {
    explodeKillCounter_++;
    if (explodeKillCounter_ >= explodeKillsPerCharge_) {
      explodeCharges_++;
      explodeKillCounter_ = 0;
    }
  }

  if (hasTimeStopSkill_ && timeStopCharges_ < timeStopMaxHold_) {
    timeStopKillCounter_++;
    if (timeStopKillCounter_ >= timeStopKillsPerCharge_) {
      timeStopCharges_++;
      timeStopKillCounter_ = 0;
    }
  }
}

void Game::RegisterEnemyDefeat(const Intruder& defeated, int laneIndex) {
  OnEnemyDefeatedForSkills();

  if (defeated.value == 0) {
    return;
  }

  if (defeated.isBoss) {
    score_ += 100;
    if (round_ == 10 && level10BossActive_) {
      PlaySoundIfValid(attackSound_, hasAttackSound_);
      DamageLevel10Boss(bossConfigs_[10].damagePerNKill);
    }

    if (round_ == 20 && level20BossActive_) {
      PlaySoundIfValid(attackSound_, hasAttackSound_);
      DamageLevel20Boss(bossConfigs_[20].damagePerNKill);

      // 1/100 chance: special attack - transform a random enemy on board to different value
      if (GetRandomValue(1, 100) == 1) {
        // Find a random enemy on the board and transform it
        for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
          for (int gridIndex = 0; gridIndex < laneGridCount_; ++gridIndex) {
            if (laneSlots_[laneIndex][gridIndex].has_value() &&
                laneSlots_[laneIndex][gridIndex]->value >= 1 &&
                laneSlots_[laneIndex][gridIndex]->value <= 9) {
              // Transform to random different value (1-9)
              int oldValue = laneSlots_[laneIndex][gridIndex]->value;
              int newValue = GetRandomValue(1, 9);
              // Ensure it's different
              while (newValue == oldValue) {
                newValue = GetRandomValue(1, 9);
              }
              laneSlots_[laneIndex][gridIndex]->value = newValue;
              return;  // Transform just one enemy per special attack
            }
          }
        }
      }
    }
  } else {
    score_ += 10;
    removedSumThisRound_ += defeated.value;
    if (laneIndex >= 0 && laneIndex < static_cast<int>(removedSumByLane_.size())) {
      removedSumByLane_[laneIndex] += defeated.value;
    }
    regularResolvedThisRound_++;

    if (round_ == 10 && level10BossActive_) {
      DamageLevel10Boss(bossConfigs_[10].damagePerKill);
    }

    if (round_ == 20 && level20BossActive_) {
      DamageLevel20Boss(bossConfigs_[20].damagePerKill);
    }

    if (defeated.value > 0 && laneIndex >= 0 && laneIndex < activeLaneCount_) {
      const int laneRemovedSum = removedSumByLane_[laneIndex];
      const bool blockRedLaneNBossInLevel20Phase2 =
          round_ == 20 && level20BossActive_ && level20BossPhase_ == 2 &&
          laneIndex == level20BossRedLaneIndex_;
      if (!blockRedLaneNBossInLevel20Phase2 &&
          laneRemovedSum >= nextBossThresholdByLane_[laneIndex] && laneRemovedSum % 10 == 0) {
        bossSpawnQueueByLane_[laneIndex]++;
        bossSpawnDelayTimerByLane_[laneIndex] = 0.18f;
        nextBossThresholdByLane_[laneIndex] += 10;
      }

      if (removedSumThisRound_ >= nextBossThreshold_ && removedSumThisRound_ % 10 == 0) {
        bossSpawnQueued_ = true;
        bossSpawnDelayTimer_ = 0.18f;
        nextBossThreshold_ += 10;
      }
    }
  }

  highestScore_ = std::max(highestScore_, score_);
  TryQueueLevelUpChoices();
}

void Game::UpdateSkillTimers(float deltaTime) {
  explodeCooldownRemaining_ = std::max(0.0f, explodeCooldownRemaining_ - deltaTime);
  uHitHintsCooldownRemaining_ = std::max(0.0f, uHitHintsCooldownRemaining_ - deltaTime);
  timeStopCooldownRemaining_ = std::max(0.0f, timeStopCooldownRemaining_ - deltaTime);
  uHitHintsActiveRemaining_ = std::max(0.0f, uHitHintsActiveRemaining_ - deltaTime);
  timeStopActiveRemaining_ = std::max(0.0f, timeStopActiveRemaining_ - deltaTime);
}

int Game::CountAndDefeatFrontEnemiesInLane(int laneIndex, int maxDefeatCount) {
  if (laneIndex < 0 || laneIndex >= activeLaneCount_ || maxDefeatCount <= 0) {
    return 0;
  }

  int defeatedCount = 0;
  for (int i = 0; i < laneGridCount_ && defeatedCount < maxDefeatCount; ++i) {
    if (!laneSlots_[laneIndex][i].has_value()) {
      continue;
    }

    const Intruder defeated = laneSlots_[laneIndex][i].value();
    laneSlots_[laneIndex][i] = std::nullopt;
    RegisterEnemyDefeat(defeated, laneIndex);
    defeatedCount++;
  }
  return defeatedCount;
}

void Game::TryUseExplodeSkill() {
  if (!hasExplodeSkill_ || explodeCharges_ <= 0 || explodeCooldownRemaining_ > 0.0f) {
    return;
  }

  explodeCharges_--;
  explodeCooldownRemaining_ = explodeCooldownSeconds_;
  CountAndDefeatFrontEnemiesInLane(selectedLaneIndex_, explodeTargetsPerUse_);
  PlaySoundIfValid(explodeSkillSound_, hasExplodeSkillSound_);
}

void Game::TryUseUHitHintsSkill() {
  if (!hasUHitHintsSkill_ || uHitHintsCooldownRemaining_ > 0.0f) {
    return;
  }

  uHitHintsActiveRemaining_ = uHitHintsDurationSeconds_;
  uHitHintsCooldownRemaining_ = uHitHintsCooldownSeconds_;
}

void Game::TryUseTimeStopSkill() {
  if (!hasTimeStopSkill_ || timeStopCharges_ <= 0 || timeStopCooldownRemaining_ > 0.0f) {
    return;
  }

  timeStopCharges_--;
  timeStopActiveRemaining_ = timeStopDurationSeconds_;
  timeStopCooldownRemaining_ = timeStopCooldownSeconds_;
}

void Game::TryUseSkillBySlot(int slotIndex) {
  if (slotIndex == 1) {
    TryUseExplodeSkill();
  } else if (slotIndex == 2) {
    TryUseUHitHintsSkill();
  } else if (slotIndex == 3) {
    TryUseTimeStopSkill();
  }
}

void Game::ResetForNewGame() {
  score_ = 0;
  lives_ = 3;
  playerValue_ = 0;
  playerLevel_ = 1;
  nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
  levelUpPending_ = false;
  creatorPregameLeveling_ = false;
  creatorPregameLevelUpRemaining_ = 0;

  hasExplodeSkill_ = false;
  hasUHitHintsSkill_ = false;
  hasTimeStopSkill_ = false;
  explodeCharges_ = 0;
  explodeKillCounter_ = 0;
  explodeCooldownRemaining_ = 0.0f;
  uHitHintsCooldownRemaining_ = 0.0f;
  uHitHintsActiveRemaining_ = 0.0f;
  timeStopCharges_ = 0;
  timeStopKillCounter_ = 0;
  timeStopCooldownRemaining_ = 0.0f;
  timeStopActiveRemaining_ = 0.0f;

  ResizeLaneGrid(15);
  postBossSpawnDelayTimer_ = 0.0f;
  whatsNewPopupVisible_ = false;
  whatsNewPopupMessage_.clear();
  shownFirstSkillWhatsNew_ = false;
  shownTwoLaneWhatsNew_ = false;
  shownEnemyZeroWhatsNew_ = false;
  gameOver_ = false;
  paused_ = false;
  StartRound(1);
}

void Game::StartTutorial() {
  score_ = 0;
  lives_ = 3;
  shotsRemaining_ = 9999;  // Infinite shots in tutorial
  playerValue_ = 0;
  playerLevel_ = 1;
  nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
  levelUpPending_ = false;

  hasExplodeSkill_ = false;
  hasUHitHintsSkill_ = false;
  hasTimeStopSkill_ = false;
  explodeCharges_ = 0;
  explodeKillCounter_ = 0;
  explodeCooldownRemaining_ = 0.0f;
  uHitHintsCooldownRemaining_ = 0.0f;
  uHitHintsActiveRemaining_ = 0.0f;
  timeStopCharges_ = 0;
  timeStopKillCounter_ = 0;
  timeStopCooldownRemaining_ = 0.0f;
  timeStopActiveRemaining_ = 0.0f;

  ResizeLaneGrid(15);
  round_ = 1;
  activeLaneCount_ = 1;
  selectedLaneIndex_ = 0;
  gameOver_ = false;
  fireFlash_ = false;
  fireFlashTimer_ = 0.0f;
  regularSpawnedThisRound_ = 0;
  regularResolvedThisRound_ = 0;
  removedSumThisRound_ = 0;
  nextBossThreshold_ = 10;
  bossSpawnQueued_ = false;
  bossSpawnDelayTimer_ = 0.0f;
  laneCenterYs_[0] = static_cast<float>(screenHeight_ / 2);
  laneCenterYs_[1] = static_cast<float>(screenHeight_ / 2);
  laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
  backfillGapIndexByLane_ = {-1, -1};
  backfillTimerByLane_ = {0.0f, 0.0f};
  tutorialLaneStepTimer_ = 0.0f;
  tutorialLaneStepInterval_ = laneStepInterval_ * 2.0f;
  tutorialSpawnDelayTimer_ = 0.0f;
  tutorialBossSpawned_ = false;
  tutorialStep_ = TutorialStep::ExplainFlow;
  postBossSpawnDelayTimer_ = 0.0f;
  whatsNewPopupVisible_ = false;
  whatsNewPopupMessage_.clear();
  shownFirstSkillWhatsNew_ = false;
  shownTwoLaneWhatsNew_ = false;
  shownEnemyZeroWhatsNew_ = false;
  screenState_ = ScreenState::Tutorial;
  paused_ = false;
}

void Game::ShowWhatsNewPopup(const std::string& message) {
  if (screenState_ != ScreenState::Playing || message.empty()) {
    return;
  }

  whatsNewPopupVisible_ = true;
  whatsNewPopupMessage_ = message;
}

void Game::StartRound(int roundNumber) {
  if (roundNumber >= 21) {
    EnterDemoEndScreen();
    return;
  }

  round_ = roundNumber;
  highestLevel_ = std::max(highestLevel_, round_);

  const int roundsPerSet = 10;
  const int invaderBase = 5;
  const int invaderStep = 2;

  // Calculate which 10-round period this round belongs to (0-indexed: 0 = rounds 1-10, 1 = rounds 11-20, etc.)
  int periodIndex = (round_ - 1) / roundsPerSet;
  shotsRemaining_ = ShotLimitForRound(round_);

  regularSpawnedThisRound_ = 0;
  regularResolvedThisRound_ = 0;
  removedSumThisRound_ = 0;
  maxSpawnInCurrentPeriod_ = 0;  // Reset for this round
  nextBossThreshold_ = 10;
  removedSumByLane_ = {0, 0};
  nextBossThresholdByLane_ = {10, 10};
  bossSpawnQueueByLane_ = {0, 0};
  bossSpawnDelayTimerByLane_ = {0.0f, 0.0f};
  spawnTimer_ = 0.0f;
  laneStepTimer_ = 0.0f;
  bossSpawnQueued_ = false;
  bossSpawnDelayTimer_ = 0.0f;
  roundComplete_ = false;
  roundTransitionTimer_ = 0.0f;
  level10BossActive_ = (round_ == 10);
  level10BossHealth_ = level10BossActive_ ? bossConfigs_[10].maxHealth : 0;
  level10BossPendingSpawnByLane_ = {0, 0};
  level10BossSpawnCursor_ = 0;
  level10BossSpawnTimer_ = 0.0f;
  level10BossWaveTimer_ = 0.0f;
  level10BossMegaAttackTimer_ = 0.0f;
  level10BossWaveLeadLane_ = 0;
  level10BossWaveDelayedLane_ = -1;
  level10BossWaveDelayedCount_ = 0;
  level10BossWaveDelayedTimer_ = 0.0f;
  level10BossMegaAttackActive_ = false;
  level10BossMegaAttackLaneIndex_ = 0;
  level10BossMegaAttackLanesRemaining_ = 0;
  level10BossIntroVisible_ = false;

  // Reset Level 20 boss state
  level20BossActive_ = (round_ == 20);
  level20BossHealth_ = level20BossActive_ ? 100 : 0;  // Phase 1: 100 HP
  level20BossPhase_ = 1;
  level20BossPendingSpawnByLane_ = {0, 0};
  level20BossSpawnCursor_ = 0;
  level20BossSpawnTimer_ = 0.0f;
  level20BossSpawnStopTimer_ = 0.0f;
  level20BossLastDamageInAttack_ = 0;
  level20BossWaveLeadLane_ = 0;
  level20BossWaveDelayedLane_ = -1;
  level20BossWaveDelayedCount_ = 0;
  level20BossWaveDelayedTimer_ = 0.0f;
  level20BossRedLaneIndex_ = 0;
  level20BossPurpleLaneIndex_ = 1;
  level20BossIntroVisible_ = false;
  level20BossDeathSequenceActive_ = false;
  
  activeLaneCount_ = round_ >= 5 ? 2 : 1;
  if (activeLaneCount_ == 2 && !shownTwoLaneWhatsNew_) {
    shownTwoLaneWhatsNew_ = true;
    ShowWhatsNewPopup("Now enemy will spawn from two line.");
  }
  selectedLaneIndex_ = 0;
  laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
  backfillGapIndexByLane_ = {-1, -1};
  backfillTimerByLane_ = {0.0f, 0.0f};

  if (activeLaneCount_ == 1) {
    laneCenterYs_[0] = static_cast<float>(screenHeight_ / 2);
    laneCenterYs_[1] = static_cast<float>(screenHeight_ / 2);
  } else {
    laneCenterYs_[0] = static_cast<float>(screenHeight_) * 0.33f;
    laneCenterYs_[1] = static_cast<float>(screenHeight_) * 0.67f;
  }

  // Reset the N counter every round; the boss threshold starts again from 10.
  // Spawn cadence scales every 5 rounds; lane movement cadence scales every 10 rounds.
  const int spawnSpeedTier = (round_ - 1) / 5;
  spawnInterval_ = std::max(0.32f, 1.0f - static_cast<float>(spawnSpeedTier) * 0.13f);

  const int laneSpeedTier = (round_ - 1) / 10;
  laneStepInterval_ = std::max(0.32f, 1.0f - static_cast<float>(laneSpeedTier) * 0.2f);

  if (round_ == 10) {
    StartLevel10BossPhase();
  }

  if (round_ == 20) {
    StartLevel20BossPhase();
  }

  PlaySoundIfValid(roundStartSound_, hasRoundStartSound_);
}

std::string Game::SymbolText(int value) const {
  if (value == 10) {
    return "N";
  }
  return std::to_string(value);
}

bool Game::HasBossOnScreen() const {
  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    for (const std::optional<Intruder>& slot : laneSlots_[laneIndex]) {
      if (slot.has_value() && slot->isBoss) {
        return true;
      }
    }
  }
  return false;
}

bool Game::HasAnyIntruder() const {
  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    for (const std::optional<Intruder>& slot : laneSlots_[laneIndex]) {
      if (slot.has_value()) {
        return true;
      }
    }
  }
  return false;
}

bool Game::HasOpenSlotInLane(int laneIndex) const {
  if (laneIndex < 0 || laneIndex >= activeLaneCount_) {
    return false;
  }

  // New intruders enter from the back of the lane, so only that cell matters.
  return !laneSlots_[laneIndex][laneGridCount_ - 1].has_value();
}

bool Game::HasOpenSlotInAnyActiveLane() const {
  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    if (HasOpenSlotInLane(laneIndex)) {
      return true;
    }
  }
  return false;
}

void Game::SpawnTutorialIntruder(int laneIndex, int value, bool isBoss, int slotIndex) {
  if (laneIndex < 0 || laneIndex >= activeLaneCount_) {
    return;
  }
  if (slotIndex < 0 || slotIndex >= laneGridCount_) {
    return;
  }
  laneSlots_[laneIndex][slotIndex] = Intruder{value, isBoss};
}

void Game::BackstepFrontToFillGap(int gapIndex) {
  if (gapIndex <= 0 || gapIndex >= laneGridCount_) {
    return;
  }

  // Never backfill the spawn position (last slot). If gap is at spawn position,
  // leave it empty for new intruders to spawn into.
  if (gapIndex == laneGridCount_ - 1) {
    return;
  }

  // Shift only the front side (left segment) one grid to the right.
  for (int i = gapIndex; i > 0; --i) {
    laneSlots_[selectedLaneIndex_][i] = laneSlots_[selectedLaneIndex_][i - 1];
  }
  laneSlots_[selectedLaneIndex_][0] = std::nullopt;

  backfillGapIndexByLane_[selectedLaneIndex_] = gapIndex;
  backfillTimerByLane_[selectedLaneIndex_] = backfillDuration_;
}

void Game::UpdateSelectedLaneFromMouse() {
  if (activeLaneCount_ <= 1) {
    selectedLaneIndex_ = 0;
    return;
  }

  const int mouseY = GetMouseY();
  selectedLaneIndex_ = mouseY < screenHeight_ / 2 ? 0 : 1;
}

void Game::StepLaneForward() {
  if (round_ == 20 && level20BossActive_ && activeLaneCount_ >= 2) {
    for (int i = 0; i < laneGridCount_; ++i) {
      // Phase 1 uses a light cross-lane shuffle. Phase 2 is driven by its own per-lane stepper.
      if (level20BossPhase_ == 1) {
        if (laneSlots_[0][i].has_value() && !laneSlots_[1][i].has_value() &&
            GetRandomValue(1, 250) == 1) {
          laneSlots_[1][i] = laneSlots_[0][i];
          laneSlots_[0][i] = std::nullopt;
        } else if (laneSlots_[1][i].has_value() && !laneSlots_[0][i].has_value() &&
                   GetRandomValue(1, 250) == 1) {
          laneSlots_[0][i] = laneSlots_[1][i];
          laneSlots_[1][i] = std::nullopt;
        }
      }
    }
  }

  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    if (laneSlots_[laneIndex][0].has_value()) {
      if (!laneSlots_[laneIndex][0]->isBoss) {
        regularResolvedThisRound_++;
        lives_--;
        PlaySoundIfValid(hurtSound_, hasHurtSound_);
      }
    }

    for (int i = 0; i < laneGridCount_ - 1; ++i) {
      laneSlots_[laneIndex][i] = laneSlots_[laneIndex][i + 1];
    }
    laneSlots_[laneIndex][laneGridCount_ - 1] = std::nullopt;
    backfillGapIndexByLane_[laneIndex] = -1;
    backfillTimerByLane_[laneIndex] = 0.0f;
  }
}

void Game::StepLevel20BossLaneForward(int laneIndex) {
  if (laneIndex < 0 || laneIndex >= activeLaneCount_) {
    return;
  }

  if (laneSlots_[laneIndex][0].has_value()) {
    if (!laneSlots_[laneIndex][0]->isBoss) {
      regularResolvedThisRound_++;
      lives_--;
      PlaySoundIfValid(hurtSound_, hasHurtSound_);
    }
  }

  for (int i = 0; i < laneGridCount_ - 1; ++i) {
    laneSlots_[laneIndex][i] = laneSlots_[laneIndex][i + 1];
  }
  laneSlots_[laneIndex][laneGridCount_ - 1] = std::nullopt;
  backfillGapIndexByLane_[laneIndex] = -1;
  backfillTimerByLane_[laneIndex] = 0.0f;
}

void Game::UpdateLevel20BossPhaseMovement(float deltaTime) {
  if (!level20BossActive_ || level20BossDeathSequenceActive_ || level20BossPhase_ != 2 ||
      !level20BossPhase2SpawnStarted_ || activeLaneCount_ < 2) {
    return;
  }

  const float purpleMoveInterval = laneStepInterval_;
  const float redMoveInterval = std::max(0.18f, laneStepInterval_ * 0.65f);

  auto advanceLane = [&](int laneIndex, float moveInterval) {
    if (laneIndex < 0 || laneIndex >= activeLaneCount_ || moveInterval <= 0.0f) {
      return;
    }

    level20BossPhase2LaneMoveTimers_[laneIndex] += deltaTime;
    while (level20BossPhase2LaneMoveTimers_[laneIndex] >= moveInterval) {
      level20BossPhase2LaneMoveTimers_[laneIndex] -= moveInterval;
      StepLevel20BossLaneForward(laneIndex);
    }
  };

  advanceLane(level20BossPurpleLaneIndex_, purpleMoveInterval);
  advanceLane(level20BossRedLaneIndex_, redMoveInterval);
}

bool Game::SpawnRegularIntruder() {
  int value;
  
  // Special enemy type 0, 1/50 spawn rate
  if (round_ >= 11 && GetRandomValue(0, 49) == 0) {
    value = 0;
  } else {
    // Regular enemies, 1-9
    value = GetRandomValue(1, 9);
  }
  
  int laneIndex = 0;
  if (activeLaneCount_ > 1) {
    laneIndex = GetRandomValue(0, activeLaneCount_ - 1);
    if (!HasOpenSlotInLane(laneIndex)) {
      laneIndex = -1;
      for (int candidateLane = 0; candidateLane < activeLaneCount_; ++candidateLane) {
        if (HasOpenSlotInLane(candidateLane)) {
          laneIndex = candidateLane;
          break;
        }
      }
    }
  } else if (!HasOpenSlotInLane(laneIndex)) {
    return false;
  }

  if (laneIndex < 0) {
    return false;
  }

  laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{value, false};
  if (value == 0 && !shownEnemyZeroWhatsNew_) {
    shownEnemyZeroWhatsNew_ = true;
    ShowWhatsNewPopup("Special enemy 0, it will turn to another number!");
  }
  regularSpawnedThisRound_++;
  
  // Track max spawn
  int periodIndex = (round_ - 1) / 10;
  if (periodIndex >= 0 && periodIndex < 10) {
    maxSpawnPerPeriod_[periodIndex] = std::max(maxSpawnPerPeriod_[periodIndex], regularSpawnedThisRound_);
    maxSpawnInCurrentPeriod_ = std::max(maxSpawnInCurrentPeriod_, regularSpawnedThisRound_);
  }
  
  return true;
}

bool Game::SpawnBossIntruder(int preferredLane) {
  int laneIndex = preferredLane;
  if (laneIndex >= 0) {
    if (laneIndex >= activeLaneCount_ || !HasOpenSlotInLane(laneIndex)) {
      return false;
    }
  } else {
    laneIndex = 0;
    if (activeLaneCount_ > 1) {
      laneIndex = GetRandomValue(0, activeLaneCount_ - 1);
      if (!HasOpenSlotInLane(laneIndex)) {
        laneIndex = -1;
        for (int candidateLane = 0; candidateLane < activeLaneCount_; ++candidateLane) {
          if (HasOpenSlotInLane(candidateLane)) {
            laneIndex = candidateLane;
            break;
          }
        }
      }
    } else if (!HasOpenSlotInLane(laneIndex)) {
      return false;
    }
  }

  if (laneIndex < 0) {
    return false;
  }

  laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{10, true};
  return true;
}

bool Game::SpawnQueuedLevel10BossIntruder() {
  if (activeLaneCount_ <= 0) {
    return false;
  }

  if (level10BossMegaAttackActive_) {
    if (level10BossMegaAttackLanesRemaining_ <= 0) {
      level10BossMegaAttackActive_ = false;
      return false;
    }

    if (level10BossPendingSpawnByLane_[level10BossMegaAttackLaneIndex_] <= 0) {
      level10BossMegaAttackLanesRemaining_--;
      if (level10BossMegaAttackLanesRemaining_ <= 0) {
        level10BossMegaAttackActive_ = false;
        return false;
      }

      level10BossMegaAttackLaneIndex_ =
          (level10BossMegaAttackLaneIndex_ + 1) % activeLaneCount_;
      level10BossPendingSpawnByLane_[level10BossMegaAttackLaneIndex_] +=
          bossConfigs_[10].megaAttackSpawn;
    }

    const int laneIndex = level10BossMegaAttackLaneIndex_;
    if (!HasOpenSlotInLane(laneIndex)) {
      return false;
    }

    laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{GetRandomValue(1, 9), false};
    level10BossPendingSpawnByLane_[laneIndex]--;
    regularSpawnedThisRound_++;
    return true;
  }

  for (int laneOffset = 0; laneOffset < activeLaneCount_; ++laneOffset) {
    const int laneIndex = (level10BossSpawnCursor_ + laneOffset) % activeLaneCount_;
    if (level10BossPendingSpawnByLane_[laneIndex] <= 0) {
      continue;
    }
    if (!HasOpenSlotInLane(laneIndex)) {
      continue;
    }

    laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{GetRandomValue(1, 9), false};
    level10BossPendingSpawnByLane_[laneIndex]--;
    regularSpawnedThisRound_++;
    level10BossSpawnCursor_ = (laneIndex + 1) % activeLaneCount_;
    return true;
  }

  return false;
}

void Game::StartLevel10BossPhase() {
  level10BossActive_ = true;
  level10BossHealth_ = bossConfigs_[10].maxHealth;
  level10BossPendingSpawnByLane_ = {0, 0};
  level10BossSpawnCursor_ = 0;
  level10BossSpawnTimer_ = 0.0f;
  level10BossWaveTimer_ = 0.0f;
  level10BossMegaAttackTimer_ = 0.0f;
  level10BossWaveLeadLane_ = 0;
  level10BossWaveDelayedLane_ = -1;
  level10BossWaveDelayedCount_ = 0;
  level10BossWaveDelayedTimer_ = 0.0f;
  level10BossMegaAttackActive_ = false;
  level10BossMegaAttackLaneIndex_ = 0;
  level10BossMegaAttackLanesRemaining_ = 0;
  level10BossIntroVisible_ = true;
  level10BossDeathSequenceActive_ = false;
  level10BossDeathSequenceTimer_ = 0.0f;
  level10BossEyeCloseProgress_ = 0.0f;
  level10BossDeathEnterSoundPlayed_ = false;
}

void Game::UpdateLevel10BossPhase(float deltaTime) {
  if (!level10BossActive_ || level10BossHealth_ <= 0) {
    return;
  }

  if (!level10BossMegaAttackActive_) {
    level10BossWaveTimer_ += deltaTime;
    if (level10BossWaveTimer_ >= bossConfigs_[10].waveInterval) {
      level10BossWaveTimer_ -= bossConfigs_[10].waveInterval;
      SpawnLevel10BossWave();
    }

    if (level10BossWaveDelayedLane_ >= 0 && level10BossWaveDelayedCount_ > 0) {
      level10BossWaveDelayedTimer_ -= deltaTime;
      if (level10BossWaveDelayedTimer_ <= 0.0f) {
        level10BossPendingSpawnByLane_[level10BossWaveDelayedLane_] +=
            level10BossWaveDelayedCount_;
        level10BossWaveDelayedLane_ = -1;
        level10BossWaveDelayedCount_ = 0;
        level10BossWaveDelayedTimer_ = 0.0f;
      }
    }

    level10BossMegaAttackTimer_ += deltaTime;
    if (level10BossMegaAttackTimer_ >= bossConfigs_[10].megaAttackInterval) {
      level10BossMegaAttackTimer_ -= bossConfigs_[10].megaAttackInterval;
      SpawnLevel10BossMegaAttack();
    }
  }

  level10BossSpawnTimer_ += deltaTime;
  if (level10BossSpawnTimer_ >= spawnInterval_) {
    if (SpawnQueuedLevel10BossIntruder()) {
      level10BossSpawnTimer_ = 0.0f;
    }
  }
}

void Game::SpawnLevel10BossWave() {
  if (activeLaneCount_ <= 0) {
    return;
  }

  if (activeLaneCount_ == 1) {
    level10BossPendingSpawnByLane_[0] +=
        GetRandomValue(bossConfigs_[10].waveMinSpawn, bossConfigs_[10].waveMaxSpawn);
    return;
  }

  const int firstLane = level10BossWaveLeadLane_ % activeLaneCount_;
  const int secondLane = (firstLane + 1) % activeLaneCount_;
  const int firstLaneCount =
      GetRandomValue(bossConfigs_[10].waveMinSpawn, bossConfigs_[10].waveMaxSpawn);
  const int secondLaneCount =
      GetRandomValue(bossConfigs_[10].waveMinSpawn, bossConfigs_[10].waveMaxSpawn);

  level10BossPendingSpawnByLane_[firstLane] += firstLaneCount;
  level10BossWaveDelayedLane_ = secondLane;
  level10BossWaveDelayedCount_ = secondLaneCount;
  level10BossWaveDelayedTimer_ = 0.45f;
  level10BossWaveLeadLane_ = secondLane;
}

void Game::SpawnLevel10BossMegaAttack() {
  PlaySoundIfValid(explodeSkillSound_, hasExplodeSkillSound_);
  level10BossPendingSpawnByLane_ = {0, 0};
  level10BossWaveDelayedLane_ = -1;
  level10BossWaveDelayedCount_ = 0;
  level10BossWaveDelayedTimer_ = 0.0f;
  level10BossMegaAttackActive_ = true;
  level10BossMegaAttackLaneIndex_ = 0;
  level10BossMegaAttackLanesRemaining_ = activeLaneCount_;
  if (activeLaneCount_ > 0) {
    level10BossPendingSpawnByLane_[level10BossMegaAttackLaneIndex_] +=
        bossConfigs_[10].megaAttackSpawn;
  }
}

void Game::DamageLevel10Boss(int damage) {
  if (!level10BossActive_ || damage <= 0 || level10BossHealth_ <= 0) {
    return;
  }

  const int previousHealth = level10BossHealth_;
  level10BossHealth_ = std::max(0, level10BossHealth_ - damage);
  if (previousHealth > 0 && level10BossHealth_ == 0) {
    score_ += 300 * (round_ / 10);
    highestScore_ = std::max(highestScore_, score_);
    TryQueueLevelUpChoices();
    PlaySoundIfValid(bossExplodeSound_, hasBossExplodeSound_);

    // Start boss death outro: clear board, close eye, then advance level.
    for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
      for (int i = 0; i < laneGridCount_; ++i) {
        laneSlots_[laneIndex][i] = std::nullopt;
      }
      level10BossPendingSpawnByLane_[laneIndex] = 0;
      bossSpawnQueueByLane_[laneIndex] = 0;
      bossSpawnDelayTimerByLane_[laneIndex] = 0.0f;
      backfillGapIndexByLane_[laneIndex] = -1;
      backfillTimerByLane_[laneIndex] = 0.0f;
    }

    level10BossWaveDelayedLane_ = -1;
    level10BossWaveDelayedCount_ = 0;
    level10BossWaveDelayedTimer_ = 0.0f;
    level10BossMegaAttackActive_ = false;
    level10BossMegaAttackLanesRemaining_ = 0;
    level10BossIntroVisible_ = false;
    level10BossDeathSequenceActive_ = true;
    level10BossDeathSequenceTimer_ = 5.0f;
    level10BossEyeCloseProgress_ = 0.0f;
    level10BossDeathEnterSoundPlayed_ = false;
  }
}

bool Game::HasInfiniteShots() const {
  if (screenState_ == ScreenState::Tutorial) {
    return true;
  }
  return round_ == 10 && level10BossActive_ && bossConfigs_[10].infiniteShots;
}

void Game::StartLevel20BossPhase() {
  level20BossActive_ = true;
  level20BossHealth_ = 100;  // Phase 1: 100 HP
  level20BossPhase_ = 1;
  level20BossPendingSpawnByLane_ = {0, 0};
  level20BossSpawnCursor_ = 0;
  level20BossSpawnTimer_ = 0.0f;
  level20BossSpawnStopTimer_ = 0.0f;
  level20BossLastDamageInAttack_ = 0;
  level20BossWaveLeadLane_ = 0;
  level20BossWaveDelayedLane_ = -1;
  level20BossWaveDelayedCount_ = 0;
  level20BossWaveDelayedTimer_ = 0.0f;
  level20BossRedLaneIndex_ = GetRandomValue(0, 1);
  level20BossPurpleLaneIndex_ = 1 - level20BossRedLaneIndex_;
  level20BossPhase2DelayTimer_ = 0.0f;
  level20BossPhase2SpawnStarted_ = false;
  level20BossPhase2PurpleSpawnTimer_ = 0.0f;
  level20BossPhase2RedWaveTimer_ = 0.0f;
  level20BossPhase2SwapTimer_ = 0.0f;
  level20BossPhase2SwapWarningCount_ = 0;
  level20BossPhase2LaneMoveTimers_ = {0.0f, 0.0f};
  level20BossIntroVisible_ = true;
  level20BossDeathSequenceActive_ = false;
  level20BossDeathSequenceTimer_ = 0.0f;

  // Initialize enemy tracking vectors for Phase 2
  level20BossEnemyOnFastLane_[0].clear();
  level20BossEnemyOnFastLane_[1].clear();
  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    level20BossEnemyOnFastLane_[laneIndex].resize(laneGridCount_, false);
  }

  // Start Phase 1 music
  SwitchBgm(BgmTrack::Level20BossPhase1);
}

void Game::UpdateLevel20BossPhase(float deltaTime) {
  if (!level20BossActive_ || level20BossDeathSequenceActive_) {
    return;
  }

  if (level20BossPhase_ == 1) {
    if (level20BossHealth_ <= 0) {
      return;
    }

    if (level20BossSpawnStopTimer_ > 0.0f) {
      level20BossSpawnStopTimer_ -= deltaTime;
      if (level20BossSpawnStopTimer_ <= 0.0f) {
        level20BossSpawnStopTimer_ = 0.0f;
      }
    } else {
      level20BossSpawnTimer_ += deltaTime;
      if (level20BossSpawnTimer_ >= bossConfigs_[20].waveInterval) {
        level20BossSpawnTimer_ -= bossConfigs_[20].waveInterval;
        SpawnLevel20BossWave();
      }
    }

    if (level20BossPendingSpawnByLane_[0] > 0 || level20BossPendingSpawnByLane_[1] > 0) {
      for (int laneOffset = 0; laneOffset < activeLaneCount_; ++laneOffset) {
        const int laneIndex = (level20BossSpawnCursor_ + laneOffset) % activeLaneCount_;
        if (level20BossPendingSpawnByLane_[laneIndex] > 0 && HasOpenSlotInLane(laneIndex)) {
          const int newEnemyValue = GetRandomValue(1, 9);
          laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{newEnemyValue, false};
          level20BossPendingSpawnByLane_[laneIndex]--;
          regularSpawnedThisRound_++;
          break;
        }
      }
    }
    return;
  }

  if (level20BossPhase2DelayTimer_ > 0.0f) {
    level20BossPhase2DelayTimer_ = std::max(0.0f, level20BossPhase2DelayTimer_ - deltaTime);
    if (level20BossPhase2DelayTimer_ > 0.0f) {
      return;
    }

    level20BossPhase2SpawnStarted_ = true;
    level20BossPhase2PurpleSpawnTimer_ = 0.0f;
    level20BossPhase2RedWaveTimer_ = 0.0f;
    level20BossPhase2SwapTimer_ = 30.0f;
    level20BossPhase2SwapWarningCount_ = 0;
    level20BossPhase2LaneMoveTimers_ = {0.0f, 0.0f};
    if (level20BossHealth_ > 0) {
      SwitchBgm(BgmTrack::Level20BossPhase2);
    }
    level20BossPendingSpawnByLane_[level20BossPurpleLaneIndex_] += 1;
  }

  if (!level20BossPhase2SpawnStarted_ || level20BossHealth_ <= 0) {
    return;
  }

  const float phase2PurpleSpawnInterval = bossConfigs_[20].waveInterval * 1.4f;
  level20BossPhase2PurpleSpawnTimer_ += deltaTime;
  while (level20BossPhase2PurpleSpawnTimer_ >= phase2PurpleSpawnInterval) {
    level20BossPhase2PurpleSpawnTimer_ -= phase2PurpleSpawnInterval;
    level20BossPendingSpawnByLane_[level20BossPurpleLaneIndex_] += 1;
  }

  const float previousSwapTimer = level20BossPhase2SwapTimer_;
  level20BossPhase2SwapTimer_ -= deltaTime;
  while (level20BossPhase2SwapWarningCount_ < 3) {
    const float triggerTime = 3.0f - static_cast<float>(level20BossPhase2SwapWarningCount_);
    if (previousSwapTimer > triggerTime && level20BossPhase2SwapTimer_ <= triggerTime) {
      PlaySoundIfValid(level20BossPhase2SwapStartSound_, hasLevel20BossPhase2SwapStartSound_);
      level20BossPhase2SwapWarningCount_++;
      continue;
    }
    break;
  }

  if (level20BossPhase2SwapTimer_ <= 0.0f) {
    const int oldRedLane = level20BossRedLaneIndex_;
    const int oldPurpleLane = level20BossPurpleLaneIndex_;

    if (oldRedLane >= 0 && oldRedLane < activeLaneCount_ && oldPurpleLane >= 0 &&
        oldPurpleLane < activeLaneCount_) {
      std::swap(laneSlots_[oldRedLane], laneSlots_[oldPurpleLane]);
      std::swap(level20BossPendingSpawnByLane_[oldRedLane],
                level20BossPendingSpawnByLane_[oldPurpleLane]);
      std::swap(bossSpawnQueueByLane_[oldRedLane], bossSpawnQueueByLane_[oldPurpleLane]);
      std::swap(bossSpawnDelayTimerByLane_[oldRedLane], bossSpawnDelayTimerByLane_[oldPurpleLane]);
      std::swap(backfillGapIndexByLane_[oldRedLane], backfillGapIndexByLane_[oldPurpleLane]);
      std::swap(backfillTimerByLane_[oldRedLane], backfillTimerByLane_[oldPurpleLane]);
      std::swap(level20BossPhase2LaneMoveTimers_[oldRedLane],
                level20BossPhase2LaneMoveTimers_[oldPurpleLane]);
    }

    std::swap(level20BossRedLaneIndex_, level20BossPurpleLaneIndex_);
    level20BossPhase2SwapTimer_ += 30.0f;
    level20BossPhase2SwapWarningCount_ = 0;
  }

  const int purpleLane = level20BossPurpleLaneIndex_;
  const int redLane = level20BossRedLaneIndex_;
  if (purpleLane >= 0 && purpleLane < activeLaneCount_ && redLane >= 0 && redLane < activeLaneCount_) {
    for (int slotIndex = 0; slotIndex < laneGridCount_; ++slotIndex) {
      if (!laneSlots_[purpleLane][slotIndex].has_value()) {
        continue;
      }
      if (laneSlots_[redLane][slotIndex].has_value()) {
        continue;
      }
      if (GetRandomValue(1, 500) != 1) {
        continue;
      }

      laneSlots_[redLane][slotIndex] = laneSlots_[purpleLane][slotIndex];
      laneSlots_[purpleLane][slotIndex] = std::nullopt;
    }
  }

  const int phase2SpawnOrder[2] = {level20BossRedLaneIndex_, level20BossPurpleLaneIndex_};
  for (int orderIndex = 0; orderIndex < 2; ++orderIndex) {
    const int laneIndex = phase2SpawnOrder[orderIndex];
    if (laneIndex < 0 || laneIndex >= activeLaneCount_) {
      continue;
    }
    if (level20BossPendingSpawnByLane_[laneIndex] <= 0) {
      continue;
    }

    if (!HasOpenSlotInLane(laneIndex)) {
      continue;
    }

    laneSlots_[laneIndex][laneGridCount_ - 1] = Intruder{GetRandomValue(1, 9), false};
    level20BossPendingSpawnByLane_[laneIndex]--;
    regularSpawnedThisRound_++;
  }
}

void Game::SpawnLevel20BossWave() {
  if (activeLaneCount_ <= 0) {
    return;
  }

  // Spawn one enemy at a time, alternating between lanes
  const int spawnLane = level20BossWaveLeadLane_ % activeLaneCount_;
  level20BossPendingSpawnByLane_[spawnLane] += 1;
  
  // Alternate to next lane for next spawn
  level20BossWaveLeadLane_ = (spawnLane + 1) % activeLaneCount_;
}

void Game::DamageLevel20Boss(int damage) {
  if (!level20BossActive_ || damage <= 0 || level20BossHealth_ <= 0) {
    return;
  }

  const int previousHealth = level20BossHealth_;
  level20BossHealth_ = std::max(0, level20BossHealth_ - damage);

  // Trigger reset pause on a 10-damage hit and play reset SFX only when the pause starts.
  const bool triggerSpawnPause = damage >= 10 && level20BossSpawnStopTimer_ <= 0.0f;
  if (damage >= 10) {
    level20BossSpawnStopTimer_ = level20BossSpawnStopDuration_;  // Pause for 7s
    if (triggerSpawnPause) {
      PlaySoundIfValid(level20BossResetSound_, hasLevel20BossResetSound_);
    }
  }

  if (level20BossPhase_ == 1 && previousHealth > 0 && level20BossHealth_ == 0) {
    for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
      for (int slotIndex = 0; slotIndex < laneGridCount_; ++slotIndex) {
        laneSlots_[laneIndex][slotIndex] = std::nullopt;
      }
      level20BossPendingSpawnByLane_[laneIndex] = 0;
      bossSpawnQueueByLane_[laneIndex] = 0;
      bossSpawnDelayTimerByLane_[laneIndex] = 0.0f;
      backfillGapIndexByLane_[laneIndex] = -1;
      backfillTimerByLane_[laneIndex] = 0.0f;
    }

    level20BossPhase_ = 2;
    level20BossHealth_ = 50;
    level20BossPhase2DelayTimer_ = 5.0f;
    level20BossPhase2SpawnStarted_ = false;
    level20BossPhase2PurpleSpawnTimer_ = 0.0f;
    level20BossPhase2RedWaveTimer_ = 0.0f;
    level20BossPhase2SwapTimer_ = 0.0f;
    level20BossPhase2SwapWarningCount_ = 0;
    level20BossPhase2LaneMoveTimers_ = {0.0f, 0.0f};
    level20BossPendingSpawnByLane_ = {0, 0};
    level20BossSpawnTimer_ = 0.0f;
    level20BossSpawnStopTimer_ = 0.0f;
    level20BossIntroVisible_ = false;
    shotsRemaining_ = ShotLimitForRound(20);
    return;
  }

  // Boss defeated
  if (previousHealth > 0 && level20BossHealth_ == 0) {
    score_ += 500;  // Bonus score for defeating Level 20 boss
    highestScore_ = std::max(highestScore_, score_);
    TryQueueLevelUpChoices();
    PlaySoundIfValid(level20BossDieSound_, hasLevel20BossDieSound_);

    for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
      level20BossPendingSpawnByLane_[laneIndex] = 0;
      bossSpawnQueueByLane_[laneIndex] = 0;
      bossSpawnDelayTimerByLane_[laneIndex] = 0.0f;
      backfillGapIndexByLane_[laneIndex] = -1;
      backfillTimerByLane_[laneIndex] = 0.0f;
    }
    level20BossWaveDelayedLane_ = -1;
    level20BossWaveDelayedCount_ = 0;
    level20BossWaveDelayedTimer_ = 0.0f;
    level20BossIntroVisible_ = false;
    level20BossDeathSequenceActive_ = true;
    level20BossDeathSequenceTimer_ = 5.0f;
  }
}

void Game::HandleFire() {
  if (gameOver_ || (!HasInfiniteShots() && shotsRemaining_ <= 0)) {
    return;
  }

  if (!HasInfiniteShots()) {
    shotsRemaining_--;
  }
  fireFlash_ = true;
  fireFlashTimer_ = 0.08f;
  PlaySoundIfValid(laserSound_, hasLaserSound_);

  int bestIndex = -1;
  for (int i = 0; i < laneGridCount_; ++i) {
    if (laneSlots_[selectedLaneIndex_][i].has_value() &&
        laneSlots_[selectedLaneIndex_][i]->value == playerValue_) {
      bestIndex = i;
      break;
    }
  }

  if (bestIndex >= 0) {
    const Intruder defeated = laneSlots_[selectedLaneIndex_][bestIndex].value();
    PlaySoundIfValid(dieSound_, hasDieSound_);

    // Special enemy type 0: transform instead of die
    if (defeated.value == 0) {
      // Transform type 0 into a random 1-9
      int newValue = GetRandomValue(1, 9);
      laneSlots_[selectedLaneIndex_][bestIndex] = Intruder{newValue, false};
      // Type 0 doesn't contribute to score or removedSum
    } else {
      RegisterEnemyDefeat(defeated, selectedLaneIndex_);

      laneSlots_[selectedLaneIndex_][bestIndex] = std::nullopt;
      // Fill the hole by stepping only the front segment backward.
      BackstepFrontToFillGap(bestIndex);
    }
  }

  if (!HasInfiniteShots() && shotsRemaining_ <= 0) {
    gameOver_ = true;
  }
}

void Game::Run() {
  while (!WindowShouldClose() && !requestQuit_) {
    const float deltaTime = GetFrameTime();
    Update(deltaTime);
    Render();
  }
}

void Game::Shutdown() {
  UnloadSoundAssets();
  UnloadMusicAssets();
  if (IsAudioDeviceReady()) {
    CloseAudioDevice();
  }
  CloseWindow();
}

void Game::Update(float deltaTime) {
  if (screenState_ == ScreenState::Start) {
    UpdateStartScreen();
  } else if (screenState_ == ScreenState::Tutorial) {
    UpdateTutorialScreen();
  } else if (screenState_ == ScreenState::CreatorTest) {
    UpdateCreatorTestScreen();
  } else if (screenState_ == ScreenState::DemoEnd) {
    UpdateDemoEndScreen();
  } else {
    UpdateGameplay(deltaTime);
  }

  PlayBgmForCurrentState();
  SyncMusicPauseState();
  Music* activeMusic = MusicForTrack(currentBgmTrack_);
  if (!paused_ && activeMusic != nullptr && IsMusicValid(*activeMusic)) {
    UpdateMusicStream(*activeMusic);
  }
}

void Game::LoadMusicAssets() {
  hasMainMenuMusic_ = false;
  hasGameplayMusic_ = false;
  hasBossMusic_ = false;
  hasLevel20BossMusicPhase1_ = false;
  hasLevel20BossMusicPhase2_ = false;
  hasDemoEndMusic_ = false;

  if (!IsAudioDeviceReady()) {
    return;
  }

  mainMenuMusic_ = LoadMusicStream("src/sound/mainbgm.mp3");
  if (IsMusicValid(mainMenuMusic_)) {
    hasMainMenuMusic_ = true;
    mainMenuMusic_.looping = true;
    SetMusicVolume(mainMenuMusic_, 0.4f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/mainbgm.mp3");
  }

  gameplayMusic_ = LoadMusicStream("src/sound/bgm.mp3");
  if (IsMusicValid(gameplayMusic_)) {
    hasGameplayMusic_ = true;
    gameplayMusic_.looping = true;
    SetMusicVolume(gameplayMusic_, 0.3f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/bgm.mp3");
  }

  bossMusic_ = LoadMusicStream("src/sound/10_boss/bossbgm.mp3");
  if (IsMusicValid(bossMusic_)) {
    hasBossMusic_ = true;
    bossMusic_.looping = true;
    SetMusicVolume(bossMusic_, 0.65f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/10_boss/bossbgm.mp3");
  }

  level20BossMusicPhase1_ = LoadMusicStream("src/sound/20_boss/bossbgm_1.mp3");
  if (IsMusicValid(level20BossMusicPhase1_)) {
    hasLevel20BossMusicPhase1_ = true;
    level20BossMusicPhase1_.looping = true;
    SetMusicVolume(level20BossMusicPhase1_, 0.4f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/20_boss/bossbgm_1.mp3");
  }

  level20BossMusicPhase2_ = LoadMusicStream("src/sound/20_boss/bossbgm_2.mp3");
  if (IsMusicValid(level20BossMusicPhase2_)) {
    hasLevel20BossMusicPhase2_ = true;
    level20BossMusicPhase2_.looping = true;
    SetMusicVolume(level20BossMusicPhase2_, 0.4f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/20_boss/bossbgm_2.mp3");
  }

  demoEndMusic_ = LoadMusicStream("src/sound/rest.mp3");
  if (IsMusicValid(demoEndMusic_)) {
    hasDemoEndMusic_ = true;
    demoEndMusic_.looping = true;
    SetMusicVolume(demoEndMusic_, 0.6f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load music: src/sound/rest.mp3");
  }
}

void Game::UnloadMusicAssets() {
  if (hasMainMenuMusic_ && IsMusicValid(mainMenuMusic_)) {
    StopMusicStream(mainMenuMusic_);
    UnloadMusicStream(mainMenuMusic_);
  }
  if (hasGameplayMusic_ && IsMusicValid(gameplayMusic_)) {
    StopMusicStream(gameplayMusic_);
    UnloadMusicStream(gameplayMusic_);
  }
  if (hasBossMusic_ && IsMusicValid(bossMusic_)) {
    StopMusicStream(bossMusic_);
    UnloadMusicStream(bossMusic_);
  }
  if (hasLevel20BossMusicPhase1_ && IsMusicValid(level20BossMusicPhase1_)) {
    StopMusicStream(level20BossMusicPhase1_);
    UnloadMusicStream(level20BossMusicPhase1_);
  }
  if (hasLevel20BossMusicPhase2_ && IsMusicValid(level20BossMusicPhase2_)) {
    StopMusicStream(level20BossMusicPhase2_);
    UnloadMusicStream(level20BossMusicPhase2_);
  }
  if (hasDemoEndMusic_ && IsMusicValid(demoEndMusic_)) {
    StopMusicStream(demoEndMusic_);
    UnloadMusicStream(demoEndMusic_);
  }

  hasMainMenuMusic_ = false;
  hasGameplayMusic_ = false;
  hasBossMusic_ = false;
  hasLevel20BossMusicPhase1_ = false;
  hasLevel20BossMusicPhase2_ = false;
  hasDemoEndMusic_ = false;
  currentBgmTrack_ = BgmTrack::None;
}

void Game::LoadSoundAssets() {
  hasEnterSound_ = false;
  hasLaserSound_ = false;
  hasDieSound_ = false;
  hasAttackSound_ = false;
  hasExtSound_ = false;
  hasRoundStartSound_ = false;
  hasHurtSound_ = false;
  hasBossExplodeSound_ = false;
  hasExplodeSkillSound_ = false;
  hasLevel20BossResetSound_ = false;
  hasLevel20BossLaneSwitchSound_ = false;
  hasLevel20BossPhase2SwapStartSound_ = false;
  hasLevel20BossDieSound_ = false;

  if (!IsAudioDeviceReady()) {
    return;
  }

  enterSound_ = LoadSound("src/sound/effect/enter.mp3");
  if (IsSoundValid(enterSound_)) {
    hasEnterSound_ = true;
    SetSoundVolume(enterSound_, 0.7f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/enter.mp3");
  }

  laserSound_ = LoadSound("src/sound/effect/laser.mp3");
  if (IsSoundValid(laserSound_)) {
    hasLaserSound_ = true;
    SetSoundVolume(laserSound_, 0.5f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/laser.mp3");
  }

  dieSound_ = LoadSound("src/sound/effect/die.mp3");
  if (IsSoundValid(dieSound_)) {
    hasDieSound_ = true;
    SetSoundVolume(dieSound_, 0.85f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/die.mp3");
  }

  attackSound_ = LoadSound("src/sound/effect/attack.mp3");
  if (IsSoundValid(attackSound_)) {
    hasAttackSound_ = true;
    SetSoundVolume(attackSound_, 0.8f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/attack.mp3");
  }

  extSound_ = LoadSound("src/sound/ext.mp3");
  if (IsSoundValid(extSound_)) {
    hasExtSound_ = true;
    SetSoundVolume(extSound_, 0.5f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/ext.mp3");
  }

  roundStartSound_ = LoadSound("src/sound/effect/drump.mp3");
  if (IsSoundValid(roundStartSound_)) {
    hasRoundStartSound_ = true;
    SetSoundVolume(roundStartSound_, 0.7f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/drump.mp3");
  }

  hurtSound_ = LoadSound("src/sound/effect/hurt.mp3");
  if (IsSoundValid(hurtSound_)) {
    hasHurtSound_ = true;
    SetSoundVolume(hurtSound_, 0.7f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/hurt.mp3");
  }

  bossExplodeSound_ = LoadSound("src/sound/10_boss/explode.mp3");
  if (IsSoundValid(bossExplodeSound_)) {
    hasBossExplodeSound_ = true;
    SetSoundVolume(bossExplodeSound_, 0.9f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/10_boss/explode.mp3");
  }

  explodeSkillSound_ = LoadSound("src/sound/effect/small_explode.mp3");
  if (IsSoundValid(explodeSkillSound_)) {
    hasExplodeSkillSound_ = true;
    SetSoundVolume(explodeSkillSound_, 0.6f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/small_explode.mp3");
  }

  level20BossResetSound_ = LoadSound("src/sound/effect/small_explode.mp3");
  if (IsSoundValid(level20BossResetSound_)) {
    hasLevel20BossResetSound_ = true;
    SetSoundVolume(level20BossResetSound_, 0.6f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/small_explode.mp3");
  }
  level20BossLaneSwitchSound_ = LoadSound("src/sound/effect/hzz.mp3");
  if (IsSoundValid(level20BossLaneSwitchSound_)) {
    hasLevel20BossLaneSwitchSound_ = true;
    SetSoundVolume(level20BossLaneSwitchSound_, 0.75f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/hzz.mp3");
  }

  level20BossPhase2SwapStartSound_ = LoadSound("src/sound/effect/start.mp3");
  if (IsSoundValid(level20BossPhase2SwapStartSound_)) {
    hasLevel20BossPhase2SwapStartSound_ = true;
    SetSoundVolume(level20BossPhase2SwapStartSound_, 0.75f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/effect/start.mp3");
  }

  level20BossDieSound_ = LoadSound("src/sound/20_boss/explode.mp3");
  if (IsSoundValid(level20BossDieSound_)) {
    hasLevel20BossDieSound_ = true;
    SetSoundVolume(level20BossDieSound_, 0.9f);
  } else {
    TraceLog(LOG_WARNING, "Failed to load sound: src/sound/20_boss/explode.mp3");
  }
}

void Game::UnloadSoundAssets() {
  if (hasEnterSound_ && IsSoundValid(enterSound_)) {
    UnloadSound(enterSound_);
  }
  if (hasLaserSound_ && IsSoundValid(laserSound_)) {
    UnloadSound(laserSound_);
  }
  if (hasDieSound_ && IsSoundValid(dieSound_)) {
    UnloadSound(dieSound_);
  }
  if (hasAttackSound_ && IsSoundValid(attackSound_)) {
    UnloadSound(attackSound_);
  }
  if (hasExtSound_ && IsSoundValid(extSound_)) {
    UnloadSound(extSound_);
  }
  if (hasRoundStartSound_ && IsSoundValid(roundStartSound_)) {
    UnloadSound(roundStartSound_);
  }
  if (hasHurtSound_ && IsSoundValid(hurtSound_)) {
    UnloadSound(hurtSound_);
  }
  if (hasBossExplodeSound_ && IsSoundValid(bossExplodeSound_)) {
    UnloadSound(bossExplodeSound_);
  }
  if (hasExplodeSkillSound_ && IsSoundValid(explodeSkillSound_)) {
    UnloadSound(explodeSkillSound_);
  }
  if (hasLevel20BossResetSound_ && IsSoundValid(level20BossResetSound_)) {
    UnloadSound(level20BossResetSound_);
  }
  if (hasLevel20BossLaneSwitchSound_ && IsSoundValid(level20BossLaneSwitchSound_)) {
    UnloadSound(level20BossLaneSwitchSound_);
  }
  if (hasLevel20BossPhase2SwapStartSound_ && IsSoundValid(level20BossPhase2SwapStartSound_)) {
    UnloadSound(level20BossPhase2SwapStartSound_);
  }
  if (hasLevel20BossDieSound_ && IsSoundValid(level20BossDieSound_)) {
    UnloadSound(level20BossDieSound_);
  }

  hasEnterSound_ = false;
  hasLaserSound_ = false;
  hasDieSound_ = false;
  hasAttackSound_ = false;
  hasExtSound_ = false;
  hasRoundStartSound_ = false;
  hasHurtSound_ = false;
  hasBossExplodeSound_ = false;
  hasExplodeSkillSound_ = false;
  hasLevel20BossResetSound_ = false;
  hasLevel20BossLaneSwitchSound_ = false;
  hasLevel20BossPhase2SwapStartSound_ = false;
  hasLevel20BossDieSound_ = false;
}

void Game::PlaySoundIfValid(const Sound& sound, bool enabled) const {
  if (enabled && IsSoundValid(sound)) {
    PlaySound(sound);
  }
}

Music* Game::MusicForTrack(BgmTrack track) {
  if (track == BgmTrack::Main && hasMainMenuMusic_) {
    return &mainMenuMusic_;
  }
  if (track == BgmTrack::Playing && hasGameplayMusic_) {
    return &gameplayMusic_;
  }
  if (track == BgmTrack::Boss && hasBossMusic_) {
    return &bossMusic_;
  }
  if (track == BgmTrack::Level20BossPhase1 && hasLevel20BossMusicPhase1_) {
    return &level20BossMusicPhase1_;
  }
  if (track == BgmTrack::Level20BossPhase2 && hasLevel20BossMusicPhase2_) {
    return &level20BossMusicPhase2_;
  }
  if (track == BgmTrack::DemoEnd && hasDemoEndMusic_) {
    return &demoEndMusic_;
  }
  return nullptr;
}

void Game::SwitchBgm(BgmTrack track) {
  if (currentBgmTrack_ == track) {
    return;
  }

  Music* currentMusic = MusicForTrack(currentBgmTrack_);
  if (currentMusic != nullptr && IsMusicValid(*currentMusic)) {
    StopMusicStream(*currentMusic);
  }

  currentBgmTrack_ = track;

  Music* nextMusic = MusicForTrack(currentBgmTrack_);
  if (nextMusic != nullptr && IsMusicValid(*nextMusic)) {
    PlayMusicStream(*nextMusic);
  }
}

void Game::PlayBgmForCurrentState() {
  if (!IsAudioDeviceReady()) {
    return;
  }

  if (screenState_ == ScreenState::Start || screenState_ == ScreenState::Tutorial ||
      screenState_ == ScreenState::CreatorTest) {
    SwitchBgm(BgmTrack::Main);
    return;
  }

  if (screenState_ == ScreenState::DemoEnd) {
    SwitchBgm(BgmTrack::DemoEnd);
    return;
  }

  if (round_ == 10 && level10BossActive_ && level10BossHealth_ > 0) {
    SwitchBgm(BgmTrack::Boss);
    return;
  }

  if (round_ == 20 && level20BossActive_ && level20BossHealth_ > 0) {
    if (level20BossPhase_ == 1) {
      SwitchBgm(BgmTrack::Level20BossPhase1);
    } else {
      SwitchBgm(BgmTrack::Level20BossPhase2);
    }
    return;
  }

  SwitchBgm(BgmTrack::Playing);
}

void Game::SyncMusicPauseState() {
  Music* activeMusic = MusicForTrack(currentBgmTrack_);
  if (activeMusic == nullptr || !IsMusicValid(*activeMusic)) {
    return;
  }

  if (paused_) {
    PauseMusicStream(*activeMusic);
  } else {
    ResumeMusicStream(*activeMusic);
  }
}

void Game::UpdateStartScreen() {
  const float buttonWidth = 300.0f;
  const float buttonHeight = 62.0f;
  const float scoreBoxWidth = 420.0f;
  const float scoreBoxHeight = 84.0f;
  const float titleHeight = 62.0f;
  const float groupHeight = titleHeight + 24.0f + buttonHeight * 3.0f + 16.0f * 2.0f +
                            24.0f + scoreBoxHeight;
  const float groupTop = (static_cast<float>(screenHeight_) - groupHeight) * 0.5f;
  const float centerX = static_cast<float>(screenWidth_) * 0.5f;

  const float titleY = groupTop;
  const float playY = titleY + titleHeight + 24.0f;
  const float tutorialY = playY + buttonHeight + 16.0f;
  const float leaveY = tutorialY + buttonHeight + 16.0f;

  const Rectangle playButton{centerX - buttonWidth * 0.5f, playY, buttonWidth, buttonHeight};
  const Rectangle tutorialButton{centerX - buttonWidth * 0.5f, tutorialY, buttonWidth,
                                 buttonHeight};
  const Rectangle leaveButton{centerX - buttonWidth * 0.5f, leaveY, buttonWidth,
                              buttonHeight};

  const Vector2 mousePos = GetMousePosition();
  const bool playClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                           CheckCollisionPointRec(mousePos, playButton);
  const bool tutorialClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                               CheckCollisionPointRec(mousePos, tutorialButton);
  const bool leaveClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                            CheckCollisionPointRec(mousePos, leaveButton);
  const bool creatorTestModifierHeld = IsKeyDown(KEY_W) && IsKeyDown(KEY_S);
  const bool creatorTestTriggerKey = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);
  const bool creatorTestCombo = creatorTestModifierHeld && creatorTestTriggerKey;

  if (creatorTestCombo) {
    creatorTestSelectedLevel_ = std::max(1, highestLevel_);
    creatorTestSelectedPlayerLevel_ = std::max(1, playerLevel_);
    screenState_ = ScreenState::CreatorTest;
    return;
  }

  if (playClicked) {
    if (playClicked) {
      PlaySoundIfValid(enterSound_, hasEnterSound_);
    }
    ResetForNewGame();
    screenState_ = ScreenState::Playing;
    return;
  }

  if (tutorialClicked) {
    if (tutorialClicked) {
      PlaySoundIfValid(enterSound_, hasEnterSound_);
    }
    StartTutorial();
    return;
  }

  if (leaveClicked) {
    if (leaveClicked) {
      PlaySoundIfValid(enterSound_, hasEnterSound_);
    }
    requestQuit_ = true;
  }
}

void Game::UpdateCreatorTestScreen() {
  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) {
    paused_ = false;
    screenState_ = ScreenState::Start;
    return;
  }

  const float panelX = static_cast<float>(screenWidth_ / 2 - 240);
  const float panelY = 208.0f;
  const float col1CenterX = panelX + 130.0f;
  const float col2CenterX = panelX + 350.0f;
  const float valueY = 302.0f;
  const float valueFont = 74.0f;
  const float arrowButtonHeight = 42.0f;
  const float arrowButtonY = valueY + valueFont * 0.5f - arrowButtonHeight * 0.5f;
  const Rectangle gameLevelDecBtn{col1CenterX - 74.0f, arrowButtonY, 36.0f, arrowButtonHeight};
  const Rectangle gameLevelIncBtn{col1CenterX + 38.0f, arrowButtonY, 36.0f, arrowButtonHeight};
  const Rectangle playerLevelDecBtn{col2CenterX - 74.0f, arrowButtonY, 36.0f,
                                    arrowButtonHeight};
  const Rectangle playerLevelIncBtn{col2CenterX + 38.0f, arrowButtonY, 36.0f,
                                    arrowButtonHeight};

  const Vector2 mousePos = GetMousePosition();
  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    if (CheckCollisionPointRec(mousePos, gameLevelDecBtn)) {
      creatorTestSelectedLevel_--;
    }
    if (CheckCollisionPointRec(mousePos, gameLevelIncBtn)) {
      creatorTestSelectedLevel_++;
    }
    if (CheckCollisionPointRec(mousePos, playerLevelDecBtn)) {
      creatorTestSelectedPlayerLevel_--;
    }
    if (CheckCollisionPointRec(mousePos, playerLevelIncBtn)) {
      creatorTestSelectedPlayerLevel_++;
    }
  }

  creatorTestSelectedLevel_ = std::clamp(creatorTestSelectedLevel_, 1, 99);
  creatorTestSelectedPlayerLevel_ = std::clamp(creatorTestSelectedPlayerLevel_, 1, 99);

  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
    ResetForNewGame();
    StartRound(creatorTestSelectedLevel_);
    playerLevel_ = 0;
    nextLevelScore_ = ScoreTargetForLevel(playerLevel_ + 1);
    creatorPregameLeveling_ = creatorTestSelectedPlayerLevel_ > 0;
    creatorPregameLevelUpRemaining_ = std::max(0, creatorTestSelectedPlayerLevel_);
    levelUpPending_ = false;
    QueueCreatorPregameLevelUp();
    screenState_ = ScreenState::Playing;
  }
}

void Game::EnterDemoEndScreen() {
  screenState_ = ScreenState::DemoEnd;
  gameOver_ = false;
  paused_ = false;
  levelUpPending_ = false;
  whatsNewPopupVisible_ = false;
  whatsNewPopupMessage_.clear();
}

void Game::UpdateDemoEndScreen() {
  const float buttonWidth = 220.0f;
  const float buttonHeight = 58.0f;
  const float centerX = static_cast<float>(screenWidth_) * 0.5f;
  const float centerY = static_cast<float>(screenHeight_) * 0.5f;
  const Rectangle menuButton{centerX - buttonWidth * 0.5f, centerY + 88.0f, buttonWidth,
                             buttonHeight};

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
      CheckCollisionPointRec(GetMousePosition(), menuButton)) {
    PlaySoundIfValid(enterSound_, hasEnterSound_);
    screenState_ = ScreenState::Start;
  }
}

void Game::UpdateTutorialScreen() {
  const Rectangle backButton{static_cast<float>(screenWidth_ / 2 - 120), 468.0f, 240.0f,
                             48.0f};
  const Vector2 mousePos = GetMousePosition();
  const bool backClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                           CheckCollisionPointRec(mousePos, backButton);

  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_B) ||
      IsKeyPressed(KEY_BACKSPACE) || backClicked) {
    paused_ = false;
    screenState_ = ScreenState::Start;
    return;
  }

  const float deltaTime = GetFrameTime();
  for (int laneIndex = 0; laneIndex < 2; ++laneIndex) {
    if (backfillTimerByLane_[laneIndex] > 0.0f) {
      backfillTimerByLane_[laneIndex] =
          std::max(0.0f, backfillTimerByLane_[laneIndex] - deltaTime);
      if (backfillTimerByLane_[laneIndex] <= 0.0f) {
        backfillGapIndexByLane_[laneIndex] = -1;
      }
    }
  }

  const bool tutorialTextVisible =
      tutorialStep_ == TutorialStep::ExplainFlow ||
      tutorialStep_ == TutorialStep::ExplainRound ||
      tutorialStep_ == TutorialStep::ExplainScore ||
      tutorialStep_ == TutorialStep::ExplainLives ||
      tutorialStep_ == TutorialStep::ExplainShots ||
      tutorialStep_ == TutorialStep::ExplainControl ||
      tutorialStep_ == TutorialStep::ExplainNBoss ||
      tutorialStep_ == TutorialStep::ExplainMouseLane ||
      tutorialStep_ == TutorialStep::Completed;

  if (tutorialTextVisible) {
    if (IsKeyPressed(KEY_SPACE)) {
      if (tutorialStep_ == TutorialStep::ExplainFlow) {
        tutorialStep_ = TutorialStep::ExplainRound;
      } else if (tutorialStep_ == TutorialStep::ExplainRound) {
        tutorialStep_ = TutorialStep::ExplainScore;
      } else if (tutorialStep_ == TutorialStep::ExplainScore) {
        tutorialStep_ = TutorialStep::ExplainLives;
      } else if (tutorialStep_ == TutorialStep::ExplainLives) {
        tutorialStep_ = TutorialStep::ExplainShots;
      } else if (tutorialStep_ == TutorialStep::ExplainShots) {
        tutorialStep_ = TutorialStep::ExplainControl;
      } else if (tutorialStep_ == TutorialStep::ExplainControl) {
        laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
        regularResolvedThisRound_ = 0;
        removedSumThisRound_ = 0;
        nextBossThreshold_ = 10;
        activeLaneCount_ = 1;
        selectedLaneIndex_ = 0;
        laneCenterYs_[0] = static_cast<float>(screenHeight_ / 2);
        laneCenterYs_[1] = static_cast<float>(screenHeight_ / 2);
        tutorialSpawnDelayTimer_ = spawnInterval_ * 2.0f;
        tutorialLaneStepTimer_ = 0.0f;
        tutorialStep_ = TutorialStep::TrySingleEnemy;
      } else if (tutorialStep_ == TutorialStep::ExplainNBoss) {
        laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
        regularResolvedThisRound_ = 0;
        removedSumThisRound_ = 0;
        nextBossThreshold_ = 10;
        bossSpawnQueued_ = false;
        tutorialBossSpawned_ = false;
        tutorialSpawnDelayTimer_ = spawnInterval_ * 2.0f;
        tutorialLaneStepTimer_ = 0.0f;
        tutorialStep_ = TutorialStep::TryMakeNBoss;
      } else if (tutorialStep_ == TutorialStep::ExplainMouseLane) {
        laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));
        regularResolvedThisRound_ = 0;
        removedSumThisRound_ = 0;
        activeLaneCount_ = 2;
        laneCenterYs_[0] = static_cast<float>(screenHeight_) * 0.33f;
        laneCenterYs_[1] = static_cast<float>(screenHeight_) * 0.67f;
        selectedLaneIndex_ = 0;
        tutorialSpawnDelayTimer_ = spawnInterval_ * 2.0f;
        tutorialLaneStepTimer_ = 0.0f;
        tutorialStep_ = TutorialStep::TryTwoLanes;
      }
    }
    return;
  }

  if ((lives_ <= 0 || (!HasInfiniteShots() && shotsRemaining_ <= 0)) && !gameOver_) {
    gameOver_ = true;
  }

  if (gameOver_) {
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_R)) {
      lives_ = 3;
      shotsRemaining_ = 9999;  // Infinite shots in tutorial
      playerValue_ = 0;
      fireFlash_ = false;
      fireFlashTimer_ = 0.0f;
      regularResolvedThisRound_ = 0;
      removedSumThisRound_ = 0;
      nextBossThreshold_ = 10;
      bossSpawnQueued_ = false;
      tutorialBossSpawned_ = false;
      tutorialSpawnDelayTimer_ = spawnInterval_ * 2.0f;
      tutorialLaneStepTimer_ = 0.0f;
      laneSlots_.assign(2, std::vector<std::optional<Intruder>>(laneGridCount_, std::nullopt));

      if (tutorialStep_ == TutorialStep::TryTwoLanes) {
        activeLaneCount_ = 2;
        laneCenterYs_[0] = static_cast<float>(screenHeight_) * 0.33f;
        laneCenterYs_[1] = static_cast<float>(screenHeight_) * 0.67f;
      } else {
        activeLaneCount_ = 1;
        laneCenterYs_[0] = static_cast<float>(screenHeight_ / 2);
        laneCenterYs_[1] = static_cast<float>(screenHeight_ / 2);
      }
      selectedLaneIndex_ = 0;
      gameOver_ = false;
    }
    return;
  }

  UpdateSelectedLaneFromMouse();

  if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP)) {
    playerValue_ = (playerValue_ + 1) % 11;
  }

  if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_F) ||
      IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    HandleFire();
  }

  if (fireFlash_) {
    fireFlashTimer_ -= deltaTime;
    if (fireFlashTimer_ <= 0.0f) {
      fireFlash_ = false;
      fireFlashTimer_ = 0.0f;
    }
  }

  tutorialLaneStepTimer_ += deltaTime;
  while (tutorialLaneStepTimer_ >= tutorialLaneStepInterval_) {
    tutorialLaneStepTimer_ -= tutorialLaneStepInterval_;
    StepLaneForward();
  }

  if (tutorialStep_ == TutorialStep::TrySingleEnemy) {
    if (!HasAnyIntruder()) {
      if (removedSumThisRound_ > 0) {
        tutorialStep_ = TutorialStep::ExplainNBoss;
        return;
      }

      tutorialSpawnDelayTimer_ -= deltaTime;
      if (tutorialSpawnDelayTimer_ <= 0.0f) {
        SpawnTutorialIntruder(0, 3, false, 12);
        tutorialSpawnDelayTimer_ = spawnInterval_ * 2.0f;
      }
    }
    return;
  }

  if (tutorialStep_ == TutorialStep::TryMakeNBoss) {
    if (!HasAnyIntruder() && removedSumThisRound_ == 0 && !tutorialBossSpawned_) {
      tutorialSpawnDelayTimer_ -= deltaTime;
      if (tutorialSpawnDelayTimer_ <= 0.0f) {
        SpawnTutorialIntruder(0, 1, false, 10);
        SpawnTutorialIntruder(0, 9, false, 13);
      }
      return;
    }

    if (!tutorialBossSpawned_ && bossSpawnQueued_ && !HasBossOnScreen() && !HasAnyIntruder()) {
      tutorialSpawnDelayTimer_ -= deltaTime;
      if (tutorialSpawnDelayTimer_ <= 0.0f) {
        SpawnTutorialIntruder(0, 10, true, 12);
        tutorialBossSpawned_ = true;
      }
      return;
    }

    if (tutorialBossSpawned_ && !HasBossOnScreen()) {
      tutorialStep_ = TutorialStep::ExplainMouseLane;
      return;
    }
    return;
  }

  if (tutorialStep_ == TutorialStep::TryTwoLanes) {
    if (!HasAnyIntruder()) {
      if (regularResolvedThisRound_ >= 4) {
        tutorialStep_ = TutorialStep::Completed;
        return;
      }

      tutorialSpawnDelayTimer_ -= deltaTime;
      if (tutorialSpawnDelayTimer_ <= 0.0f) {
        SpawnTutorialIntruder(0, 2, false, 11);
        SpawnTutorialIntruder(0, 7, false, 13);
        SpawnTutorialIntruder(1, 4, false, 10);
        SpawnTutorialIntruder(1, 6, false, 12);
      }
    }
  }
}

void Game::UpdateGameplay(float deltaTime) {
  for (int laneIndex = 0; laneIndex < 2; ++laneIndex) {
    if (backfillTimerByLane_[laneIndex] > 0.0f) {
      backfillTimerByLane_[laneIndex] =
          std::max(0.0f, backfillTimerByLane_[laneIndex] - deltaTime);
      if (backfillTimerByLane_[laneIndex] <= 0.0f) {
        backfillGapIndexByLane_[laneIndex] = -1;
      }
    }
  }

  const bool escPressed = IsKeyPressed(KEY_ESCAPE);

  if (paused_) {
    const Rectangle continueButton{static_cast<float>(screenWidth_ / 2 - 150),
                                   static_cast<float>(screenHeight_ / 2 - 24), 300.0f,
                                   58.0f};
    const Rectangle menuButton{static_cast<float>(screenWidth_ / 2 - 150),
                               static_cast<float>(screenHeight_ / 2 + 52), 300.0f,
                               58.0f};
    const Vector2 mousePos = GetMousePosition();
    const bool continueClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                                 CheckCollisionPointRec(mousePos, continueButton);
    const bool menuClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                             CheckCollisionPointRec(mousePos, menuButton);

    if (continueClicked) {
      paused_ = false;
      return;
    }

    if (menuClicked) {
      paused_ = false;
      screenState_ = ScreenState::Start;
    }
    return;
  }

  if (!gameOver_ && escPressed) {
    paused_ = true;
    return;
  }

  if (whatsNewPopupVisible_) {
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
      whatsNewPopupVisible_ = false;
      whatsNewPopupMessage_.clear();
    }
    return;
  }

  if (levelUpPending_) {
    const Rectangle option1{static_cast<float>(screenWidth_ / 2 - 240),
                            static_cast<float>(screenHeight_ / 2 - 10), 220.0f, 72.0f};
    const Rectangle option2{static_cast<float>(screenWidth_ / 2 + 20),
                            static_cast<float>(screenHeight_ / 2 - 10), 220.0f, 72.0f};
    const Vector2 mousePos = GetMousePosition();

    const bool choose1ByMouse = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                                CheckCollisionPointRec(mousePos, option1);
    const bool choose2ByMouse = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                                CheckCollisionPointRec(mousePos, option2);
    const bool choose1ByKey = IsKeyPressed(KEY_ONE);
    const bool choose2ByKey = IsKeyPressed(KEY_TWO);

    if (choose1ByMouse || choose1ByKey) {
      ApplyLevelUpOption(levelUpChoices_[0]);
    } else if (choose2ByMouse || choose2ByKey) {
      ApplyLevelUpOption(levelUpChoices_[1]);
    }
    return;
  }

  UpdateSkillTimers(deltaTime);
  const bool timeStopActive = timeStopActiveRemaining_ > 0.0f;

  UpdateSelectedLaneFromMouse();

  const int roundsPerSet = 10;
  const int invaderBase = 5;
  const int invaderStep = 2;
  const int setIndex = (round_ - 1) / roundsPerSet;
  const int roundIndexInSet = (round_ - 1) % roundsPerSet;
  const int setStartInvaders = invaderBase + setIndex * invaderStep;
  const int regularInvadersTarget = setStartInvaders + roundIndexInSet * invaderStep;

  const bool level10BossPhase = round_ == 10 && level10BossActive_;

  if (level10BossPhase && level10BossDeathSequenceActive_) {
    constexpr float kEyeCloseDuration = 1.0f;
    level10BossEyeCloseProgress_ =
        std::clamp(level10BossEyeCloseProgress_ + deltaTime / kEyeCloseDuration, 0.0f, 1.0f);

    if (!level10BossDeathEnterSoundPlayed_ && level10BossEyeCloseProgress_ >= 1.0f) {
      PlaySoundIfValid(enterSound_, hasEnterSound_);
      level10BossDeathEnterSoundPlayed_ = true;
    }

    level10BossDeathSequenceTimer_ = std::max(0.0f, level10BossDeathSequenceTimer_ - deltaTime);
    if (level10BossDeathSequenceTimer_ <= 0.0f) {
      postBossSpawnDelayTimer_ = 5.0f;
      StartRound(round_ + 1);
    }
    return;
  }

  if (level10BossPhase && level10BossIntroVisible_) {
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
      level10BossIntroVisible_ = false;
    }
    return;
  }

  if (round_ == 20 && level20BossActive_ && level20BossDeathSequenceActive_) {
    level20BossDeathSequenceTimer_ = std::max(0.0f, level20BossDeathSequenceTimer_ - deltaTime);
    if (level20BossDeathSequenceTimer_ <= 0.0f) {
      postBossSpawnDelayTimer_ = 5.0f;
      StartRound(round_ + 1);
    }
    return;
  }

  if (round_ == 20 && level20BossActive_ && level20BossIntroVisible_) {
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
      level20BossIntroVisible_ = false;
    }
    return;
  }

  if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP)) {
    playerValue_ = (playerValue_ + 1) % 11;
  }

  if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_F) ||
      IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    HandleFire();
  }

  if (IsKeyPressed(KEY_ONE)) {
    TryUseSkillBySlot(1);
  }
  if (IsKeyPressed(KEY_TWO)) {
    TryUseSkillBySlot(2);
  }
  if (IsKeyPressed(KEY_THREE)) {
    TryUseSkillBySlot(3);
  }

  if (fireFlash_) {
    fireFlashTimer_ -= deltaTime;
    if (fireFlashTimer_ <= 0.0f) {
      fireFlash_ = false;
      fireFlashTimer_ = 0.0f;
    }
  }

  if (gameOver_) {
    if (IsKeyPressed(KEY_ENTER)) {
      paused_ = false;
      screenState_ = ScreenState::Start;
    }
    return;
  }

  if (level10BossPhase && !timeStopActive) {
    UpdateLevel10BossPhase(deltaTime);
  } else if (round_ == 20 && level20BossActive_ && !timeStopActive) {
    UpdateLevel20BossPhase(deltaTime);
  } else {
    if (timeStopActive) {
      // Freeze enemy spawn while Time Stop is active.
    } else if (postBossSpawnDelayTimer_ > 0.0f) {
      postBossSpawnDelayTimer_ = std::max(0.0f, postBossSpawnDelayTimer_ - deltaTime);
    } else {
      spawnTimer_ += deltaTime;
      if (regularSpawnedThisRound_ < regularInvadersTarget && spawnTimer_ >= spawnInterval_ &&
          HasOpenSlotInAnyActiveLane()) {
        if (SpawnRegularIntruder()) {
          spawnTimer_ = 0.0f;
        }
      }
    }
  }

  if (!timeStopActive) {
    for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
      if (bossSpawnQueueByLane_[laneIndex] <= 0) {
        continue;
      }

      bossSpawnDelayTimerByLane_[laneIndex] -= deltaTime;
      if (bossSpawnDelayTimerByLane_[laneIndex] <= 0.0f && SpawnBossIntruder(laneIndex)) {
        bossSpawnQueueByLane_[laneIndex]--;
        bossSpawnDelayTimerByLane_[laneIndex] =
            bossSpawnQueueByLane_[laneIndex] > 0 ? 0.18f : 0.0f;
      }
    }
  }

  if (!timeStopActive) {
    if (round_ == 20 && level20BossActive_ && level20BossPhase_ == 2) {
      UpdateLevel20BossPhaseMovement(deltaTime);
    } else {
      // During level 10 mega attack, speed up lane movement temporarily.
      float effectiveLaneStepInterval = laneStepInterval_;
      if (level10BossPhase && level10BossMegaAttackActive_) {
        constexpr float kMegaAttackMoveSpeedMultiplier = 1.65f;
        effectiveLaneStepInterval =
            std::max(0.08f, laneStepInterval_ / kMegaAttackMoveSpeedMultiplier);
      }

      laneStepTimer_ += deltaTime;
      while (laneStepTimer_ >= effectiveLaneStepInterval) {
        laneStepTimer_ -= effectiveLaneStepInterval;
        StepLaneForward();
      }
    }
  }

  if (lives_ <= 0) {
    gameOver_ = true;
    highestScore_ = std::max(highestScore_, score_);
    return;
  }

  if (level10BossPhase) {
    if (level10BossHealth_ <= 0 && !level10BossDeathSequenceActive_) {
      StartRound(round_ + 1);
    }
  } else if (round_ == 20 && level20BossActive_) {
    if (level20BossHealth_ <= 0 && !level20BossDeathSequenceActive_) {
      StartRound(round_ + 1);
    }
  } else if (regularResolvedThisRound_ >= regularInvadersTarget && !HasAnyIntruder()) {
    if (!roundComplete_) {
      roundComplete_ = true;
      roundTransitionTimer_ = 3.0f;  // 3 second delay before next round
    } else {
      roundTransitionTimer_ -= deltaTime;
      if (roundTransitionTimer_ <= 0.0f) {
        StartRound(round_ + 1);
      }
    }
  }
}

void Game::Render() const {
  BeginDrawing();
  ClearBackground(Color{13, 16, 24, 255});

  if (screenState_ == ScreenState::Start) {
    RenderStartScreen();
    EndDrawing();
    return;
  }

  if (screenState_ == ScreenState::Tutorial) {
    RenderTutorialScreen();
    EndDrawing();
    return;
  }

  if (screenState_ == ScreenState::CreatorTest) {
    RenderCreatorTestScreen();
    EndDrawing();
    return;
  }

  if (screenState_ == ScreenState::DemoEnd) {
    RenderDemoEndScreen();
    EndDrawing();
    return;
  }

  RenderGameplay();
  EndDrawing();
}

void Game::RenderDemoEndScreen() const {
  const float panelWidth = 560.0f;
  const float panelHeight = 300.0f;
  const float centerX = static_cast<float>(screenWidth_) * 0.5f;
  const float centerY = static_cast<float>(screenHeight_) * 0.5f;
  const Rectangle panel{centerX - panelWidth * 0.5f, centerY - panelHeight * 0.5f,
                        panelWidth, panelHeight};
  const Rectangle menuButton{centerX - 110.0f, centerY + 88.0f, 220.0f, 58.0f};
  const bool menuHover = CheckCollisionPointRec(GetMousePosition(), menuButton);

  DrawRectangle(0, 0, screenWidth_, screenHeight_, Color{6, 9, 16, 255});
  DrawCircleGradient(screenWidth_ / 2, screenHeight_ / 2 - 80, 260.0f,
                     Color{45, 58, 98, 120}, Color{6, 9, 16, 0});
  DrawRectangleRounded(panel, 0.22f, 10, Color{20, 28, 42, 245});
  DrawRectangleLinesEx(panel, 2.0f, Color{118, 145, 188, 255});

  const char* title = "Demo Is End";
  const int titleSize = 42;
  DrawText(title, screenWidth_ / 2 - MeasureText(title, titleSize) / 2,
           static_cast<int>(panel.y + 34.0f), titleSize, RAYWHITE);

  const char* thanks = "Thankyou for playing";
  const int thanksSize = 28;
  DrawText(thanks, screenWidth_ / 2 - MeasureText(thanks, thanksSize) / 2,
           static_cast<int>(panel.y + 92.0f), thanksSize, Color{210, 220, 240, 255});

  const std::string scoreText = TextFormat("Your score: %d", score_);
  const int scoreSize = 30;
  DrawText(scoreText.c_str(), screenWidth_ / 2 - MeasureText(scoreText.c_str(), scoreSize) / 2,
           static_cast<int>(panel.y + 146.0f), scoreSize, Color{255, 214, 121, 255});

  DrawRectangleRounded(menuButton, 0.26f, 8,
                       menuHover ? Color{89, 140, 240, 255} : Color{65, 112, 205, 255});
  const int menuFont = 30;
  DrawText("Menu", screenWidth_ / 2 - MeasureText("Menu", menuFont) / 2,
           static_cast<int>(menuButton.y + (menuButton.height - static_cast<float>(menuFont)) * 0.5f),
           menuFont, RAYWHITE);
}

void Game::RenderStartScreen() const {
  const float buttonWidth = 300.0f;
  const float buttonHeight = 62.0f;
  const float scoreBoxWidth = 420.0f;
  const float scoreBoxHeight = 84.0f;
  const float titleHeight = 62.0f;
  const float groupHeight = titleHeight + 24.0f + buttonHeight * 3.0f + 16.0f * 2.0f +
                            24.0f + scoreBoxHeight;
  const float groupTop = (static_cast<float>(screenHeight_) - groupHeight) * 0.5f;
  const float centerX = static_cast<float>(screenWidth_) * 0.5f;

  const float titleY = groupTop;
  const float playY = titleY + titleHeight + 24.0f;
  const float tutorialY = playY + buttonHeight + 16.0f;
  const float leaveY = tutorialY + buttonHeight + 16.0f;
  const float scoreY = leaveY + buttonHeight + 24.0f;

  const Rectangle playButton{centerX - buttonWidth * 0.5f, playY, buttonWidth, buttonHeight};
  const Rectangle tutorialButton{centerX - buttonWidth * 0.5f, tutorialY, buttonWidth,
                                 buttonHeight};
  const Rectangle leaveButton{centerX - buttonWidth * 0.5f, leaveY, buttonWidth,
                              buttonHeight};
  const Rectangle scoreBox{centerX - scoreBoxWidth * 0.5f, scoreY, scoreBoxWidth,
                           scoreBoxHeight};

  const Vector2 mousePos = GetMousePosition();
  const bool playHover = CheckCollisionPointRec(mousePos, playButton);
  const bool tutorialHover = CheckCollisionPointRec(mousePos, tutorialButton);
  const bool leaveHover = CheckCollisionPointRec(mousePos, leaveButton);

  const int titleSize = 62;
  const int titleWidth = MeasureText("DEFEND INVADERS", titleSize);
  DrawText("DEFEND INVADERS", static_cast<int>(centerX - titleWidth * 0.5f),
           static_cast<int>(titleY), titleSize, RAYWHITE);
  // DrawText("MG-880 RETRO DEFENSE", screenWidth_ / 2 - 165, 152, 24, SKYBLUE);

  DrawRectangleRounded(playButton, 0.26f, 8,
                       playHover ? Color{99, 155, 255, 255} : Color{67, 119, 219, 255});
  DrawRectangleRounded(tutorialButton, 0.26f, 8,
                       tutorialHover ? Color{89, 118, 176, 255}
                                     : Color{65, 90, 138, 255});
  DrawRectangleRounded(leaveButton, 0.26f, 8,
                       leaveHover ? Color{160, 88, 88, 255} : Color{133, 66, 66, 255});

  const int playFont = 36;
  const int tutorialFont = 36;
  const int leaveFont = 36;
  const int playTextWidth = MeasureText("PLAY", playFont);
  DrawText("PLAY", static_cast<int>(centerX - playTextWidth * 0.5f),
           static_cast<int>(playButton.y + (buttonHeight - static_cast<float>(playFont)) * 0.5f),
           playFont, RAYWHITE);
  const int tutorialTextWidth = MeasureText("TUTORIAL", tutorialFont);
  DrawText(
      "TUTORIAL", static_cast<int>(centerX - tutorialTextWidth * 0.5f),
      static_cast<int>(tutorialButton.y +
                       (buttonHeight - static_cast<float>(tutorialFont)) * 0.5f),
      tutorialFont, RAYWHITE);
  const int leaveTextWidth = MeasureText("LEAVE", leaveFont);
  DrawText("LEAVE", static_cast<int>(centerX - leaveTextWidth * 0.5f),
           static_cast<int>(leaveButton.y + (buttonHeight - static_cast<float>(leaveFont)) * 0.5f),
           leaveFont, RAYWHITE);

  DrawRectangleRounded(scoreBox, 0.18f, 6, Color{26, 38, 56, 255});
  const std::string scoreLabel = TextFormat("HIGHEST SCORE: %d", highestScore_);
  const std::string levelLabel = TextFormat("HIGHEST LEVEL: %d", highestLevel_);
  const int scoreFont = 24;
  const int levelFont = 22;
  const int scoreLabelWidth = MeasureText(scoreLabel.c_str(), scoreFont);
  const int levelLabelWidth = MeasureText(levelLabel.c_str(), levelFont);
  DrawText(scoreLabel.c_str(), static_cast<int>(centerX - scoreLabelWidth * 0.5f),
           static_cast<int>(scoreBox.y + 14.0f), scoreFont, GOLD);
  DrawText(levelLabel.c_str(), static_cast<int>(centerX - levelLabelWidth * 0.5f),
           static_cast<int>(scoreBox.y + 46.0f), levelFont, ORANGE);

  // DrawText("CLICK PLAY TO START", 28, screenHeight_ - 90, 20, LIGHTGRAY);
  // DrawText("CLICK TUTORIAL FOR GUIDE", 28, screenHeight_ - 62, 20, LIGHTGRAY);
  // DrawText("CLICK LEAVE TO EXIT", 28, screenHeight_ - 34, 20, LIGHTGRAY);
}

void Game::RenderTutorialScreen() const {
  RenderGameplay();

  const bool tutorialTextVisible =
      tutorialStep_ == TutorialStep::ExplainFlow ||
      tutorialStep_ == TutorialStep::ExplainRound ||
      tutorialStep_ == TutorialStep::ExplainScore ||
      tutorialStep_ == TutorialStep::ExplainLives ||
      tutorialStep_ == TutorialStep::ExplainShots ||
      tutorialStep_ == TutorialStep::ExplainControl ||
      tutorialStep_ == TutorialStep::ExplainNBoss ||
      tutorialStep_ == TutorialStep::ExplainMouseLane ||
      tutorialStep_ == TutorialStep::Completed;

  if (!tutorialTextVisible) {
    DrawText("Tutorial Practice: text hidden while you play.", 32, screenHeight_ - 38, 22,
             Color{150, 191, 245, 255});

    if (gameOver_) {
      DrawRectangle(40, 120, screenWidth_ - 80, 180, Color{7, 10, 18, 215});
      DrawRectangleLines(40, 120, screenWidth_ - 80, 180, Color{94, 132, 188, 255});
      DrawText("GUIDED TUTORIAL", 62, 140, 34, SKYBLUE);

      DrawText("You are dead, Let's try again", 62, 190, 32, RAYWHITE);
      DrawText("Press SPACE/ENTER/R to retry.", 62, 232, 24, LIGHTGRAY);
    }
    return;
  }

  DrawRectangle(40, 120, screenWidth_ - 80, 180, Color{7, 10, 18, 215});
  DrawRectangleLines(40, 120, screenWidth_ - 80, 180, Color{94, 132, 188, 255});
  DrawText("GUIDED TUTORIAL", 62, 140, 34, SKYBLUE);

  const int textX = 62;
  const int textMaxWidth = screenWidth_ - 124;
  auto drawWrappedText = [textX, textMaxWidth](const std::string& text, int startY,
                                                int fontSize, Color color) {
    int y = startY;
    const int lineHeight = fontSize + 6;
    size_t paragraphStart = 0;

    while (paragraphStart <= text.size()) {
      const size_t paragraphEnd = text.find('\n', paragraphStart);
      const std::string paragraph = text.substr(
          paragraphStart, paragraphEnd == std::string::npos ? std::string::npos
                                                             : paragraphEnd - paragraphStart);

      if (paragraph.empty()) {
        y += lineHeight;
      } else {
        std::istringstream words(paragraph);
        std::string word;
        std::string line;

        while (words >> word) {
          const std::string candidate = line.empty() ? word : (line + " " + word);
          if (MeasureText(candidate.c_str(), fontSize) <= textMaxWidth) {
            line = candidate;
          } else {
            if (!line.empty()) {
              DrawText(line.c_str(), textX, y, fontSize, color);
              y += lineHeight;
            }
            line = word;
          }
        }

        if (!line.empty()) {
          DrawText(line.c_str(), textX, y, fontSize, color);
          y += lineHeight;
        }
      }

      if (paragraphEnd == std::string::npos) {
        break;
      }
      paragraphStart = paragraphEnd + 1;
    }

    return y;
  };

  std::string tutorialMessage;
  std::string tutorialPrompt;
  int messageFont = 24;
  int promptFont = 24;
  if (tutorialStep_ == TutorialStep::ExplainFlow) {
    tutorialMessage =
        "Game process: match values, clear waves, level up, survive with lives/shots.";
    tutorialPrompt = "Press SPACE to continue.";
    messageFont = 23;
  } else if (tutorialStep_ == TutorialStep::ExplainRound) {
    tutorialMessage = "ROUND: current level. Higher rounds add pressure and eventually 2 lanes.";
    tutorialPrompt = "Press SPACE to continue.";
    messageFont = 23;
  } else if (tutorialStep_ == TutorialStep::ExplainScore) {
    tutorialMessage = "SCORE: points from regular enemies and N bosses.";
    tutorialPrompt = "Press SPACE to continue.";
  } else if (tutorialStep_ == TutorialStep::ExplainLives) {
    tutorialMessage = "LIVES: lose one if a regular enemy reaches the left side.";
    tutorialPrompt = "Press SPACE to continue.";
  } else if (tutorialStep_ == TutorialStep::ExplainShots) {
    tutorialMessage = "SHOTS: every fire uses one shot. If it reaches 0, game over.";
    tutorialPrompt = "Press SPACE to continue.";
  } else if (tutorialStep_ == TutorialStep::ExplainControl) {
    tutorialMessage = "Control: W/UP changes value, SPACE/ENTER/F fires at matching enemy.";
    tutorialPrompt = "Press SPACE to try (text will hide).";
    messageFont = 23;
  } else if (tutorialStep_ == TutorialStep::ExplainNBoss) {
    tutorialMessage = "To get N boss: destroy 1 and 9 so removed sum reaches 10.";
    tutorialPrompt = "Press SPACE to try 1 + 9 -> N.";
  } else if (tutorialStep_ == TutorialStep::ExplainMouseLane) {
    tutorialMessage = "Mouse lane switch: move mouse up/down to select top/bottom lane.";
    tutorialPrompt = "Press SPACE for 2-lane practice.";
    messageFont = 23;
  } else {
    tutorialMessage = "Tutorial complete. Great job.";
    tutorialPrompt = "Use BACK to return to start page.";
    messageFont = 30;

    const Rectangle backButton{static_cast<float>(screenWidth_ / 2 - 120), 468.0f, 240.0f,
                               48.0f};
    const bool hover = CheckCollisionPointRec(GetMousePosition(), backButton);
    DrawRectangleRounded(backButton, 0.24f, 8,
                         hover ? Color{92, 131, 192, 255} : Color{68, 98, 148, 255});
    const int backTextWidth = MeasureText("BACK", 30);
    DrawText("BACK", screenWidth_ / 2 - backTextWidth / 2, 476, 30, RAYWHITE);
  }

  const int promptStartY = drawWrappedText(tutorialMessage, 186, messageFont, RAYWHITE) + 6;
  drawWrappedText(tutorialPrompt, promptStartY, promptFont, LIGHTGRAY);
}

void Game::RenderCreatorTestScreen() const {
  const std::string title = "CREATOR TEST MODE";
  const int titleSize = 54;
  const int titleWidth = MeasureText(title.c_str(), titleSize);
  DrawText(title.c_str(), screenWidth_ / 2 - titleWidth / 2, 82, titleSize,
           Color{255, 119, 119, 255});

  const std::string subtitle = "Set game level and player level before start";
  const int subtitleSize = 24;
  const int subtitleWidth = MeasureText(subtitle.c_str(), subtitleSize);
  DrawText(subtitle.c_str(), screenWidth_ / 2 - subtitleWidth / 2, 148, subtitleSize, LIGHTGRAY);

  const Rectangle panel{static_cast<float>(screenWidth_ / 2 - 240), 208.0f, 480.0f, 260.0f};
  DrawRectangleRounded(panel, 0.14f, 8, Color{25, 34, 52, 255});
  DrawRectangleLinesEx(panel, 2.0f, Color{112, 138, 181, 255});

  const float col1CenterX = panel.x + 130.0f;
  const float col2CenterX = panel.x + 350.0f;
  const float labelY = panel.y + 30.0f;
  const float valueY = panel.y + 94.0f;
  const int valueFont = 74;
  const float arrowButtonHeight = 42.0f;
  const float arrowButtonY = valueY + static_cast<float>(valueFont) * 0.5f -
                             arrowButtonHeight * 0.5f;

  const Rectangle gameLevelDecBtn{col1CenterX - 74.0f, arrowButtonY, 36.0f, arrowButtonHeight};
  const Rectangle gameLevelIncBtn{col1CenterX + 38.0f, arrowButtonY, 36.0f, arrowButtonHeight};
  const Rectangle playerLevelDecBtn{col2CenterX - 74.0f, arrowButtonY, 36.0f,
                                    arrowButtonHeight};
  const Rectangle playerLevelIncBtn{col2CenterX + 38.0f, arrowButtonY, 36.0f,
                                    arrowButtonHeight};

  const Vector2 mousePos = GetMousePosition();
  const bool gameDecHover = CheckCollisionPointRec(mousePos, gameLevelDecBtn);
  const bool gameIncHover = CheckCollisionPointRec(mousePos, gameLevelIncBtn);
  const bool playerDecHover = CheckCollisionPointRec(mousePos, playerLevelDecBtn);
  const bool playerIncHover = CheckCollisionPointRec(mousePos, playerLevelIncBtn);

  const int labelFont = 28;
  const int gameLabelWidth = MeasureText("GAME LEVEL", labelFont);
  DrawText("GAME LEVEL", static_cast<int>(col1CenterX) - gameLabelWidth / 2,
           static_cast<int>(labelY), labelFont, SKYBLUE);
  const std::string levelLabel = TextFormat("%d", creatorTestSelectedLevel_);
  const int levelTextWidth = MeasureText(levelLabel.c_str(), valueFont);
  DrawText(levelLabel.c_str(), static_cast<int>(col1CenterX) - levelTextWidth / 2,
           static_cast<int>(valueY), valueFont, Color{245, 245, 255, 255});

  const int playerLabelWidth = MeasureText("PLAYER LEVEL", labelFont);
  DrawText("PLAYER LEVEL", static_cast<int>(col2CenterX) - playerLabelWidth / 2,
           static_cast<int>(labelY), labelFont, Color{152, 238, 188, 255});
  const std::string playerLevelLabel = TextFormat("%d", creatorTestSelectedPlayerLevel_);
  const int playerLevelTextWidth = MeasureText(playerLevelLabel.c_str(), valueFont);
  DrawText(playerLevelLabel.c_str(), static_cast<int>(col2CenterX) - playerLevelTextWidth / 2,
           static_cast<int>(valueY), valueFont, Color{245, 255, 245, 255});

  const auto drawArrowButton = [](const Rectangle& button, const char* symbol, bool hover,
                                  Color baseColor) {
    DrawRectangleRounded(button, 0.22f, 6,
                         hover ? Color{baseColor.r, baseColor.g, baseColor.b, 255}
                               : Color{static_cast<unsigned char>(baseColor.r * 0.8f),
                                       static_cast<unsigned char>(baseColor.g * 0.8f),
                                       static_cast<unsigned char>(baseColor.b * 0.8f), 255});
    const int fontSize = 26;
    const int textWidth = MeasureText(symbol, fontSize);
    DrawText(symbol, static_cast<int>(button.x + button.width / 2.0f - textWidth / 2.0f),
             static_cast<int>(button.y + button.height / 2.0f - fontSize / 2.0f), fontSize,
             RAYWHITE);
  };

  drawArrowButton(gameLevelDecBtn, "<", gameDecHover, Color{89, 140, 240, 255});
  drawArrowButton(gameLevelIncBtn, ">", gameIncHover, Color{89, 140, 240, 255});
  drawArrowButton(playerLevelDecBtn, "<", playerDecHover, Color{84, 170, 120, 255});
  drawArrowButton(playerLevelIncBtn, ">", playerIncHover, Color{84, 170, 120, 255});

  // const int hintFont = 20;
  // const std::string clickHint = "Click < or > to decrease/increase values";
  // const int clickHintWidth = MeasureText(clickHint.c_str(), hintFont);
  // DrawText(clickHint.c_str(), screenWidth_ / 2 - clickHintWidth / 2, 382, hintFont, LIGHTGRAY);

  // const std::string popupHint = "Before play: upgrade popup shows N times (N = player level)";
  // const int popupHintWidth = MeasureText(popupHint.c_str(), 18);
  // DrawText(popupHint.c_str(), screenWidth_ / 2 - popupHintWidth / 2, 414, 18,
  //          Color{183, 206, 238, 255});

  const std::string startHint = "ENTER or SPACE: Start";
  const int startHintWidth = MeasureText(startHint.c_str(), 24);
  DrawText(startHint.c_str(), screenWidth_ / 2 - startHintWidth / 2, 440, 24,
           Color{255, 231, 163, 255});

  const std::string backHint = "ESC: Back to menu";
  const int backHintWidth = MeasureText(backHint.c_str(), 22);
  DrawText(backHint.c_str(), screenWidth_ / 2 - backHintWidth / 2, 470, 22, LIGHTGRAY);
}

void Game::RenderGameplay() const {

  const float gridHalfHeight = std::max(16.0f, laneCellWidth_ * 0.45f);
  const float intruderWidth = laneCellWidth_ * 0.78f;
  const float intruderHeight = intruderWidth * 1.20f;
  const float intruderHalfWidth = intruderWidth * 0.5f;
  const float intruderHalfHeight = intruderHeight * 0.5f;
  const float gameplayScale = laneCellWidth_ / 46.0f;
  const float cannonBodyWidth = 54.0f * gameplayScale;
  const float cannonBodyHeight = 48.0f * gameplayScale;
  const float cannonBodyX = 40.0f;
  const float cannonBodyY = static_cast<float>(screenHeight_ / 2) - cannonBodyHeight * 0.5f;
  const float cannonTextCenterX = cannonBodyX + cannonBodyWidth * 0.5f;
  const int cannonFont = std::max(24, static_cast<int>(34.0f * gameplayScale));
  const int intruderFont = std::max(20, static_cast<int>(intruderHeight * 0.58f));
  const float laneLabelYOffset = gridHalfHeight + 22.0f;
  float movementProgress = 0.0f;
  if (screenState_ == ScreenState::Tutorial && tutorialLaneStepInterval_ > 0.0f) {
    movementProgress = std::clamp(tutorialLaneStepTimer_ / tutorialLaneStepInterval_, 0.0f, 1.0f);
  } else if (screenState_ == ScreenState::Playing && laneStepInterval_ > 0.0f) {
    float renderLaneStepInterval = laneStepInterval_;
    if (round_ == 10 && level10BossActive_ && level10BossMegaAttackActive_) {
      constexpr float kMegaAttackMoveSpeedMultiplier = 1.65f;
      renderLaneStepInterval = std::max(0.08f, laneStepInterval_ / kMegaAttackMoveSpeedMultiplier);
    }
    movementProgress = std::clamp(laneStepTimer_ / renderLaneStepInterval, 0.0f, 1.0f);
  }
  const float movementOffsetX = movementProgress * laneCellWidth_;

  DrawRectangle(20, 20, screenWidth_ - 40, 96, Color{22, 30, 42, 255});
  DrawText(TextFormat("ROUND %d", round_), 36, 34, 26, RAYWHITE);
  DrawText(TextFormat("SCORE %d", score_), 220, 34, 26, SKYBLUE);
  DrawText(TextFormat("LIFES %d", lives_), 410, 34, 26, ORANGE);
  if (HasInfiniteShots()) {
    DrawText("SHOTS INF", 580, 34, 26, GOLD);
  } else {
    DrawText(TextFormat("SHOTS %d", shotsRemaining_), 580, 34, 26, GOLD);
  }

  const int prevLevelScore = playerLevel_ <= 1 ? 0 : ScoreTargetForLevel(playerLevel_);
  const int nextLevelScore = ScoreTargetForLevel(playerLevel_ + 1);
  const int levelScoreSpan = std::max(1, nextLevelScore - prevLevelScore);
  const float levelProgress =
      std::clamp(static_cast<float>(score_ - prevLevelScore) / static_cast<float>(levelScoreSpan),
                 0.0f, 1.0f);

  const int barX = 140;
  const int barY = 80;
  const int barWidth = screenWidth_ - 200;
  const int barHeight = 16;
  const int fillWidth = static_cast<int>(std::round(static_cast<float>(barWidth - 4) * levelProgress));

  DrawText(TextFormat("LV %d", playerLevel_), 36, 74, 20, Color{132, 228, 176, 255});
  DrawRectangle(barX, barY, barWidth, barHeight, Color{38, 52, 74, 255});
  DrawRectangle(barX + 2, barY + 2, fillWidth, barHeight - 4, Color{132, 228, 176, 255});
  DrawRectangleLines(barX, barY, barWidth, barHeight, Color{100, 136, 181, 255});

  const int cannonX = static_cast<int>(cannonTextCenterX);
  const int cannonY = screenHeight_ / 2;
  DrawRectangleRounded(Rectangle{cannonBodyX, cannonBodyY, cannonBodyWidth, cannonBodyHeight},
                       0.24f, 6, Color{88, 124, 250, 255});
  const int playerTextWidth = MeasureText(SymbolText(playerValue_).c_str(), cannonFont);
  DrawText(SymbolText(playerValue_).c_str(), cannonX - playerTextWidth / 2,
           cannonY - cannonFont / 2, cannonFont,
           RAYWHITE);

  DrawLine(120, cannonY, screenWidth_ - 24, cannonY, Color{40, 54, 73, 255});
  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    const float laneY = laneCenterYs_[laneIndex];
    const Color laneColor = (laneIndex == selectedLaneIndex_) ? Color{90, 138, 255, 255}
                                                              : Color{58, 74, 96, 255};
    DrawLine(120, static_cast<int>(laneY), screenWidth_ - 24, static_cast<int>(laneY), laneColor);
    for (int i = 0; i <= laneGridCount_; ++i) {
      const float x = laneStartX_ + static_cast<float>(i) * laneCellWidth_;
      DrawLineEx(Vector2{x, laneY - gridHalfHeight}, Vector2{x, laneY + gridHalfHeight}, 1.0f,
                 laneColor);
    }
    const std::string laneName = laneIndex == 0 ? "TOP" : "BOTTOM";
    std::string laneLabel = laneName;
    if (round_ <= 20) {
      laneLabel += TextFormat(" %d", removedSumByLane_[laneIndex] % 10);
    }
    DrawText(laneLabel.c_str(), 140, static_cast<int>(laneY - laneLabelYOffset), 18,
             laneIndex == selectedLaneIndex_ ? SKYBLUE : LIGHTGRAY);
  }

  if (round_ == 10 && level10BossActive_) {
    const float bossWidth = 96.0f;
    const float bossHeight = 96.0f;
    const float bossX = static_cast<float>(screenWidth_) - 134.0f;
    const float bossY = static_cast<float>(screenHeight_) * 0.5f - bossHeight * 0.5f;

    // Two lane-adjacent lines at the left side of the boss.
    DrawLineEx(Vector2{bossX - 60.0f, bossY + 30.0f}, Vector2{bossX - 8.0f, bossY + 30.0f},
               3.0f, Color{255, 122, 122, 255});
    DrawLineEx(Vector2{bossX - 60.0f, bossY + 66.0f}, Vector2{bossX - 8.0f, bossY + 66.0f},
               3.0f, Color{255, 122, 122, 255});

    const float bossCenterX = bossX + bossWidth * 0.5f;
    const float bossCenterY = bossY + bossHeight * 0.5f;
    const float diamondHalfWidth = bossWidth * 0.3f;
    const float diamondHalfHeight = bossHeight * 0.50f;
    const Vector2 bossTop{bossCenterX, bossCenterY - diamondHalfHeight};
    const Vector2 bossRight{bossCenterX + diamondHalfWidth, bossCenterY};
    const Vector2 bossBottom{bossCenterX, bossCenterY + diamondHalfHeight};
    const Vector2 bossLeft{bossCenterX - diamondHalfWidth, bossCenterY};
    const Color bossFill{205, 36, 36, 255};
    const Color bossOutline{255, 190, 190, 255};

    DrawTriangle(bossTop, bossRight, bossBottom, bossFill);
    DrawTriangle(bossTop, bossBottom, bossLeft, bossFill);
    DrawLineEx(bossTop, bossRight, 3.0f, bossOutline);
    DrawLineEx(bossRight, bossBottom, 3.0f, bossOutline);
    DrawLineEx(bossBottom, bossLeft, 3.0f, bossOutline);
    DrawLineEx(bossLeft, bossTop, 3.0f, bossOutline);

    const int eyeCenterX = static_cast<int>(bossX + bossWidth * 0.5f);
    const int eyeCenterY = static_cast<int>(bossY + bossHeight * 0.5f);
    const Color eyeFill = level10BossMegaAttackActive_ ? Color{255, 82, 82, 255} : WHITE;
    const float eyeCloseRatio =
        level10BossDeathSequenceActive_ ? std::clamp(level10BossEyeCloseProgress_, 0.0f, 1.0f)
                                        : 0.0f;
    const float eyeRadiusX = 10.0f * (1.0f - eyeCloseRatio);
    const float eyeRadiusY = 20.0f;
    if (eyeRadiusX > 0.5f) {
      DrawEllipse(eyeCenterX, eyeCenterY, eyeRadiusX, eyeRadiusY, eyeFill);
      DrawEllipseLines(eyeCenterX, eyeCenterY, eyeRadiusX + 1.0f, eyeRadiusY + 1.0f, GRAY);
      DrawCircle(eyeCenterX, eyeCenterY, 7.0f * (1.0f - eyeCloseRatio), Color{22, 22, 22, 255});
    } else {
      DrawLineEx(Vector2{static_cast<float>(eyeCenterX) - 10.0f, static_cast<float>(eyeCenterY)},
                 Vector2{static_cast<float>(eyeCenterX) + 10.0f, static_cast<float>(eyeCenterY)},
                 2.0f, GRAY);
    }
  }

  if (round_ == 20 && level20BossActive_) {
    const float bossWidth = 120.0f;
    const float bossHeight = 120.0f;
    const float bossX = static_cast<float>(screenWidth_) - 150.0f;
    const float bossY = static_cast<float>(screenHeight_) * 0.5f - bossHeight * 0.5f;
    const float bossCenterX = bossX + bossWidth * 0.5f;
    const float bossCenterY = bossY + bossHeight * 0.5f;
    const Color redColor{255, 80, 80, 255};
    const Color purpleColor{147, 51, 234, 255};
    const Color outlineColor{216, 191, 216, 255};
    const float laneLineStartX = bossX - 72.0f;
    const float laneLineEndX = bossX - 8.0f;
    const float triangleRadius = bossWidth * 0.36f;
    const float triangleSpread = level20BossPhase_ == 1 ? 0.0f : 18.0f;

    const Color topLineColor =
        level20BossPhase_ == 2 && level20BossRedLaneIndex_ == 0 ? redColor : purpleColor;
    const Color bottomLineColor =
        level20BossPhase_ == 2 && level20BossRedLaneIndex_ == 1 ? redColor : purpleColor;

    const Vector2 topTriangleA{bossCenterX, bossCenterY - triangleRadius - triangleSpread};
    const Vector2 topTriangleB{bossCenterX - triangleRadius * 0.866f,
                               bossCenterY + triangleRadius * 0.5f - triangleSpread};
    const Vector2 topTriangleC{bossCenterX + triangleRadius * 0.866f,
                               bossCenterY + triangleRadius * 0.5f - triangleSpread};

    const Vector2 bottomTriangleA{bossCenterX, bossCenterY + triangleRadius + triangleSpread};
    const Vector2 bottomTriangleB{bossCenterX - triangleRadius * 0.866f,
                                  bossCenterY - triangleRadius * 0.5f + triangleSpread};
    const Vector2 bottomTriangleC{bossCenterX + triangleRadius * 0.866f,
                                  bossCenterY - triangleRadius * 0.5f + triangleSpread};

    const Color topFill = level20BossPhase_ == 2 ? topLineColor : Color{147, 51, 234, 190};
    const Color bottomFill = level20BossPhase_ == 2 ? bottomLineColor : Color{147, 51, 234, 190};

    DrawLineEx(Vector2{laneLineStartX, bossY + 30.0f}, Vector2{laneLineEndX, bossY + 30.0f}, 4.0f,
               topLineColor);
    DrawLineEx(Vector2{laneLineStartX, bossY + 90.0f}, Vector2{laneLineEndX, bossY + 90.0f}, 4.0f,
               bottomLineColor);

    DrawTriangle(topTriangleA, topTriangleC, topTriangleB, topFill);
    DrawTriangle(bottomTriangleA, bottomTriangleB, bottomTriangleC, bottomFill);

    DrawLineEx(topTriangleA, topTriangleC, 2.5f, outlineColor);
    DrawLineEx(topTriangleC, topTriangleB, 2.5f, outlineColor);
    DrawLineEx(topTriangleB, topTriangleA, 2.5f, outlineColor);
    DrawLineEx(bottomTriangleA, bottomTriangleB, 2.5f, outlineColor);
    DrawLineEx(bottomTriangleB, bottomTriangleC, 2.5f, outlineColor);
    DrawLineEx(bottomTriangleC, bottomTriangleA, 2.5f, outlineColor);

    // Draw Phase 2 lane indicator if in phase 2
    if (level20BossPhase_ == 2 && !level20BossPhase2SpawnStarted_) {
      DrawText(TextFormat("PHASE 2 IN %.1fs", level20BossPhase2DelayTimer_),
               static_cast<int>(bossX - 84.0f), static_cast<int>(bossY - 18.0f), 16,
               Color{255, 230, 255, 255});
    }
  }

  if (fireFlash_) {
    DrawLineEx(Vector2{98.0f, static_cast<float>(cannonY)},
               Vector2{static_cast<float>(screenWidth_ - 22),
                       static_cast<float>(cannonY)},
               4.0f, YELLOW);
  }

  for (int laneIndex = 0; laneIndex < activeLaneCount_; ++laneIndex) {
    for (int i = 0; i < laneGridCount_; ++i) {
      if (!laneSlots_[laneIndex][i].has_value()) {
        continue;
      }
      const Intruder& intruder = laneSlots_[laneIndex][i].value();
      const float laneY = laneCenterYs_[laneIndex];
      float backfillOffsetX = 0.0f;
      if (backfillGapIndexByLane_[laneIndex] >= 0 && i > 0 &&
          i <= backfillGapIndexByLane_[laneIndex] && backfillDuration_ > 0.0f) {
        const float backfillProgress =
            1.0f - std::clamp(backfillTimerByLane_[laneIndex] / backfillDuration_, 0.0f, 1.0f);
        backfillOffsetX = -(1.0f - backfillProgress) * laneCellWidth_;
      }
      const float centerX = laneStartX_ + static_cast<float>(i) * laneCellWidth_ +
                            laneCellWidth_ * 0.5f - movementOffsetX + backfillOffsetX;
      const Rectangle body{centerX - intruderHalfWidth, laneY - intruderHalfHeight, intruderWidth,
                           intruderHeight};
        const bool showHintMatch =
          hasUHitHintsSkill_ && uHitHintsActiveRemaining_ > 0.0f && intruder.value == playerValue_;
        const Color fill = intruder.isBoss ? Color{230, 80, 80, 255} : Color{55, 70, 98, 255};
        const Color outline = showHintMatch ? Color{255, 232, 96, 255}
                          : (intruder.isBoss ? YELLOW : GRAY);
      DrawRectangleRounded(body, 0.2f, 6, fill);
      DrawRectangleLinesEx(body, 2.0f, outline);

      const std::string label = SymbolText(intruder.value);
      const int labelWidth = MeasureText(label.c_str(), intruderFont);
      DrawText(label.c_str(), static_cast<int>(centerX - labelWidth / 2.0f),
               static_cast<int>(laneY - intruderFont * 0.5f), intruderFont,
               intruder.isBoss ? RAYWHITE : GREEN);
    }
  }

  DrawRectangleRounded(Rectangle{18.0f, static_cast<float>(screenHeight_ - 108), 430.0f, 88.0f},
                     0.16f, 6, Color{17, 24, 36, 220});
  DrawRectangleLines(18, screenHeight_ - 108, 430, 88, Color{76, 98, 134, 255});
  DrawText("SKILLS", 28, screenHeight_ - 102, 18, Color{163, 198, 255, 255});

  int skillY = screenHeight_ - 76;
  if (hasExplodeSkill_) {
    const std::string state = explodeCooldownRemaining_ > 0.0f
                                  ? TextFormat("CD %.1fs", explodeCooldownRemaining_)
                                  : "READY";
    DrawText(TextFormat("1) Explode x%d [%s]", explodeCharges_, state.c_str()), 28, skillY, 18,
             RAYWHITE);
    skillY += 22;
  }
  if (hasUHitHintsSkill_) {
    const std::string state = uHitHintsActiveRemaining_ > 0.0f
                                  ? TextFormat("ON %.1fs", uHitHintsActiveRemaining_)
                                  : (uHitHintsCooldownRemaining_ > 0.0f
                                         ? TextFormat("CD %.1fs", uHitHintsCooldownRemaining_)
                                         : "READY");
    DrawText(TextFormat("2) U Hit Hints [%s]", state.c_str()), 28, skillY, 18, RAYWHITE);
    skillY += 22;
  }
  if (hasTimeStopSkill_) {
    const std::string state = timeStopActiveRemaining_ > 0.0f
                                  ? TextFormat("ON %.1fs", timeStopActiveRemaining_)
                                  : (timeStopCooldownRemaining_ > 0.0f
                                         ? TextFormat("CD %.1fs", timeStopCooldownRemaining_)
                                         : "READY");
    DrawText(TextFormat("3) Time Stop x%d [%s]", timeStopCharges_, state.c_str()), 28, skillY,
             18, RAYWHITE);
    skillY += 22;
  }

  if (timeStopActiveRemaining_ > 0.0f) {
    DrawText("TIME STOP ACTIVE", screenWidth_ / 2 - 100, 114, 24, Color{196, 236, 255, 255});
  }

  if (round_ == 10 && level10BossActive_) {
    const int healthBarWidth = 360;
    const int healthBarHeight = 14;
    const int healthBarX = screenWidth_ / 2 - healthBarWidth / 2;
    const int healthBarY = 500;
    const float healthRatio =
        static_cast<float>(level10BossHealth_) / static_cast<float>(bossConfigs_[10].maxHealth);
    const int fillWidth =
        static_cast<int>((healthBarWidth - 4) * std::clamp(healthRatio, 0.0f, 1.0f));

    DrawText("BOSS", healthBarX - 109, 497, 22, Color{255, 132, 132, 255});
    DrawRectangle(healthBarX, healthBarY, healthBarWidth, healthBarHeight,
                  Color{54, 22, 22, 255});
    DrawRectangle(healthBarX + 2, healthBarY + 2, fillWidth, healthBarHeight - 4,
                  Color{255, 88, 88, 255});
    DrawRectangleLines(healthBarX, healthBarY, healthBarWidth, healthBarHeight,
                       Color{255, 178, 178, 255});
  }

  if (round_ == 20 && level20BossActive_) {
    const int healthBarWidth = 360;
    const int healthBarHeight = 14;
    const int healthBarX = screenWidth_ / 2 - healthBarWidth / 2;
    const int healthBarY = 500;
    
    // For Phase 2, calculate health ratio based on phase
    float healthRatio = 0.0f;
    if (level20BossPhase_ == 1) {
      healthRatio = static_cast<float>(level20BossHealth_) / 100.0f;  // Phase 1: 0-100 HP
    } else {
      healthRatio = static_cast<float>(level20BossHealth_) / 50.0f;   // Phase 2: 0-50 HP
    }
    const int fillWidth = static_cast<int>((healthBarWidth - 4) * std::clamp(healthRatio, 0.0f, 1.0f));

    const char* bossName = "BOSS";
    const Color barBgColor = level20BossPhase_ == 1 ? Color{54, 22, 54, 255} : Color{42, 10, 10, 255};
    const Color barFillColor = level20BossPhase_ == 1 ? Color{186, 85, 211, 255} : Color{120, 20, 20, 255};
    const Color barOutlineColor = level20BossPhase_ == 1 ? Color{200, 150, 200, 255} : Color{180, 60, 60, 255};
    const Color textColor = level20BossPhase_ == 1 ? Color{200, 100, 220, 255} : Color{210, 70, 70, 255};
    
    DrawText(bossName, healthBarX - 140, 497, 22, textColor);
    DrawRectangle(healthBarX, healthBarY, healthBarWidth, healthBarHeight, barBgColor);
    DrawRectangle(healthBarX + 2, healthBarY + 2, fillWidth, healthBarHeight - 4, barFillColor);
    DrawRectangleLines(healthBarX, healthBarY, healthBarWidth, healthBarHeight, barOutlineColor);
    
    // Show phase info
    if (level20BossPhase_ == 2) {
      if (!level20BossPhase2SpawnStarted_) {
        DrawText(TextFormat("PHASE 2 IN %.1fs", level20BossPhase2DelayTimer_), healthBarX,
                 healthBarY - 20, 16, Color{255, 230, 255, 255});
      }
      const char* phaseInfo =
          level20BossRedLaneIndex_ == 0 ? "RED: Top lane | PURPLE: Bottom lane"
                                         : "RED: Bottom lane | PURPLE: Top lane";
      DrawText(phaseInfo, healthBarX, healthBarY - 38, 16, Color{200, 100, 220, 255});
    }
  }

  if (gameOver_ && screenState_ != ScreenState::Tutorial) {
    DrawRectangle(0, 0, screenWidth_, screenHeight_, Color{0, 0, 0, 150});
    const char* gameOverTitle = "GAME OVER";
    const char* gameOverHint = "Out of lives or beams";
    const char* restartHint = "Press ENTER for main page";
    const int titleFont = 56;
    const int hintFont = 24;
    const int menuFont = 22;
    DrawText(gameOverTitle,
             screenWidth_ / 2 - MeasureText(gameOverTitle, titleFont) / 2,
             screenHeight_ / 2 - 70, titleFont, RED);
    DrawText(gameOverHint,
             screenWidth_ / 2 - MeasureText(gameOverHint, hintFont) / 2,
             screenHeight_ / 2 - 12, hintFont, RAYWHITE);
    DrawText(restartHint,
             screenWidth_ / 2 - MeasureText(restartHint, hintFont) / 2,
             screenHeight_ / 2 + 28, hintFont, LIGHTGRAY);
    // DrawText("Only ENTER is available on this screen", screenWidth_ / 2 - 208,
    //      screenHeight_ / 2 + 62, menuFont, LIGHTGRAY);
  }

  if (round_ == 10 && level10BossActive_ && level10BossIntroVisible_) {
    DrawRectangle(40, 120, screenWidth_ - 80, 200, Color{7, 10, 18, 225});
    DrawRectangleLines(40, 120, screenWidth_ - 80, 200, Color{255, 124, 124, 255});
    DrawText("BOSS FIGHT: BIG BOSS", 62, 142, 34, Color{255, 156, 156, 255});
    DrawText("Your boss is waiting for you!", 62, 188, 24, RAYWHITE);
    DrawText("Press SPACE or ENTER to start.", 62, 294, 24, LIGHTGRAY);
  }

  if (round_ == 20 && level20BossActive_ && level20BossIntroVisible_) {
    DrawRectangle(40, 120, screenWidth_ - 80, 200, Color{7, 10, 18, 225});
    DrawRectangleLines(40, 120, screenWidth_ - 80, 200, Color{138, 43, 226, 255});
    DrawText("BOSS FIGHT: HEXAGRAM", 62, 142, 32, Color{186, 85, 211, 255});
    DrawText("Add Oil!", 62, 188, 20, RAYWHITE);
    DrawText("Press SPACE or ENTER to start.", 62, 290, 24, LIGHTGRAY);
  }

  if (levelUpPending_) {
    const Rectangle option1{static_cast<float>(screenWidth_ / 2 - 240),
                            static_cast<float>(screenHeight_ / 2 - 10), 220.0f, 72.0f};
    const Rectangle option2{static_cast<float>(screenWidth_ / 2 + 20),
                            static_cast<float>(screenHeight_ / 2 - 10), 220.0f, 72.0f};

    DrawRectangle(0, 0, screenWidth_, screenHeight_, Color{0, 0, 0, 165});
    DrawText("LEVEL UP! CHOOSE ONE", screenWidth_ / 2 - 180, screenHeight_ / 2 - 82, 34,
             Color{152, 238, 188, 255});
    DrawText(TextFormat("Level %d", playerLevel_), screenWidth_ / 2 - 46, screenHeight_ / 2 - 48,
             24, RAYWHITE);

    const bool hover1 = CheckCollisionPointRec(GetMousePosition(), option1);
    const bool hover2 = CheckCollisionPointRec(GetMousePosition(), option2);
    DrawRectangleRounded(option1, 0.18f, 8,
                         hover1 ? Color{89, 142, 227, 255} : Color{62, 109, 187, 255});
    DrawRectangleRounded(option2, 0.18f, 8,
                         hover2 ? Color{89, 142, 227, 255} : Color{62, 109, 187, 255});

    const std::string label1 = LevelUpOptionLabel(levelUpChoices_[0]);
    const std::string label2 = LevelUpOptionLabel(levelUpChoices_[1]);
    DrawText(TextFormat("1) %s", label1.c_str()), static_cast<int>(option1.x) + 12,
             static_cast<int>(option1.y) + 22, 19, RAYWHITE);
    DrawText(TextFormat("2) %s", label2.c_str()), static_cast<int>(option2.x) + 12,
             static_cast<int>(option2.y) + 22, 19, RAYWHITE);
    DrawText("Press 1 or 2, or click", screenWidth_ / 2 - 112, screenHeight_ / 2 + 76, 22,
             LIGHTGRAY);
  }

  if (paused_) {
    const Rectangle continueButton{static_cast<float>(screenWidth_ / 2 - 150),
                                   static_cast<float>(screenHeight_ / 2 - 24), 300.0f,
                                   58.0f};
    const Rectangle menuButton{static_cast<float>(screenWidth_ / 2 - 150),
                               static_cast<float>(screenHeight_ / 2 + 52), 300.0f,
                               58.0f};
    const Vector2 mousePos = GetMousePosition();
    const bool continueHover = CheckCollisionPointRec(mousePos, continueButton);
    const bool menuHover = CheckCollisionPointRec(mousePos, menuButton);

    DrawRectangle(0, 0, screenWidth_, screenHeight_, Color{0, 0, 0, 155});
    DrawText("PAUSED", screenWidth_ / 2 - 104, screenHeight_ / 2 - 108, 56,
             Color{241, 246, 255, 255});

    DrawRectangleRounded(continueButton, 0.26f, 8,
                         continueHover ? Color{89, 140, 240, 255}
                                       : Color{65, 112, 205, 255});
    DrawRectangleRounded(menuButton, 0.26f, 8,
                         menuHover ? Color{109, 124, 156, 255}
                                   : Color{80, 95, 128, 255});

    const int continueTextWidth = MeasureText("CONTINUE", 34);
    DrawText("CONTINUE", screenWidth_ / 2 - continueTextWidth / 2,
             screenHeight_ / 2 - 8, 34, RAYWHITE);
    const int menuTextWidth = MeasureText("MENU", 34);
    DrawText("MENU", screenWidth_ / 2 - menuTextWidth / 2, screenHeight_ / 2 + 68, 34,
             RAYWHITE);
  }

  if (whatsNewPopupVisible_) {
    DrawRectangle(40, 120, screenWidth_ - 80, 200, Color{7, 10, 18, 225});
    DrawRectangleLines(40, 120, screenWidth_ - 80, 200, Color{124, 186, 255, 255});
    DrawText("WHAT'S NEW", 62, 142, 34, Color{166, 217, 255, 255});
    DrawText(whatsNewPopupMessage_.c_str(), 62, 208, 26, RAYWHITE);
    DrawText("Press SPACE or ENTER to continue.", 62, 276, 24, LIGHTGRAY);
  }
}
