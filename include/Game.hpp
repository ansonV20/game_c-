#pragma once

#include <array>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "raylib.h"

class Game {
 public:
  bool Initialize();
  void Run();
  void Shutdown();

 private:
  enum class ScreenState {
    Start,
    Tutorial,
    CreatorTest,
    Playing,
    DemoEnd,
  };

  enum class TutorialStep {
    ExplainFlow,
    ExplainRound,
    ExplainScore,
    ExplainLives,
    ExplainShots,
    ExplainControl,
    TrySingleEnemy,
    ExplainNBoss,
    TryMakeNBoss,
    ExplainMouseLane,
    TryTwoLanes,
    Completed,
  };

  struct Intruder {
    int value = 0;  // 0-9 for digits, 10 for N/UFO target
    bool isBoss = false;
  };

  enum class BgmTrack {
    None,
    Main,
    Playing,
    Boss,
    Level20BossPhase1,
    Level20BossPhase2,
    DemoEnd,
  };

  struct BossData {
    int maxHealth = 100;
    int damagePerKill = 1;
    int damagePerNKill = 10;
    int waveMinSpawn = 2;
    int waveMaxSpawn = 4;
    int megaAttackSpawn = 10;
    float waveInterval = 5.0f;
    float megaAttackInterval = 15.0f;
    bool infiniteShots = false;
  };

  enum class LevelUpOption {
    IncreaseLife,
    IncreaseShots,
    LongerLine,
    UnlockExplode,
    UnlockUHitHints,
    UnlockTimeStop,
  };

  enum class SkillSlot {
    Explode,
    UHitHints,
    TimeStop,
  };

  void ResetForNewGame();
  void InitializeBossConfigs();
  void StartTutorial();
  void Update(float deltaTime);
  void UpdateStartScreen();
  void UpdateTutorialScreen();
  void UpdateCreatorTestScreen();
  void UpdateGameplay(float deltaTime);
  void UpdateDemoEndScreen();
  void Render() const;
  void RenderStartScreen() const;
  void RenderTutorialScreen() const;
  void RenderCreatorTestScreen() const;
  void RenderGameplay() const;
  void RenderDemoEndScreen() const;
  void StartRound(int roundNumber);
  bool SpawnRegularIntruder();
  bool SpawnBossIntruder(int preferredLane = -1);
  bool SpawnQueuedLevel10BossIntruder();
  void StartLevel10BossPhase();
  void UpdateLevel10BossPhase(float deltaTime);
  void SpawnLevel10BossWave();
  void SpawnLevel10BossMegaAttack();
  void DamageLevel10Boss(int damage);
  void StartLevel20BossPhase();
  void UpdateLevel20BossPhase(float deltaTime);
  void UpdateLevel20BossPhaseMovement(float deltaTime);
  void SpawnLevel20BossWave();
  void DamageLevel20Boss(int damage);
  void LoadMusicAssets();
  void UnloadMusicAssets();
  void PlayBgmForCurrentState();
  void SyncMusicPauseState();
  void SwitchBgm(BgmTrack track);
  Music* MusicForTrack(BgmTrack track);
  void LoadSoundAssets();
  void UnloadSoundAssets();
  void PlaySoundIfValid(const Sound& sound, bool enabled) const;
  bool HasInfiniteShots() const;
  void HandleFire();
  void StepLaneForward();
  void StepLevel20BossLaneForward(int laneIndex);
  void BackstepFrontToFillGap(int gapIndex);
  void UpdateSelectedLaneFromMouse();
  bool HasAnyIntruder() const;
  bool HasOpenSlotInLane(int laneIndex) const;
  bool HasOpenSlotInAnyActiveLane() const;
  bool HasBossOnScreen() const;
  std::string SymbolText(int value) const;
  void SpawnTutorialIntruder(int laneIndex, int value, bool isBoss, int slotIndex);
  int ScoreTargetForLevel(int level) const;
  int ShotLimitForRound(int roundNumber) const;
  void TryQueueLevelUpChoices();
  void RollLevelUpChoices();
  std::string LevelUpOptionLabel(LevelUpOption option) const;
  bool IsLevelUpOptionAvailable(LevelUpOption option) const;
  void ApplyLevelUpOption(LevelUpOption option);
  void QueueCreatorPregameLevelUp();
  void RegisterEnemyDefeat(const Intruder& defeated, int laneIndex);
  void OnEnemyDefeatedForSkills();
  void UpdateSkillTimers(float deltaTime);
  void TryUseSkillBySlot(int slotIndex);
  void TryUseExplodeSkill();
  void TryUseUHitHintsSkill();
  void TryUseTimeStopSkill();
  int CountAndDefeatFrontEnemiesInLane(int laneIndex, int maxDefeatCount);
  void ResizeLaneGrid(int newGridCount);
  void ShowWhatsNewPopup(const std::string& message);
  void EnterDemoEndScreen();

  int screenWidth_ = 960;
  int screenHeight_ = 540;

  int round_ = 1;
  int score_ = 0;
  int highestScore_ = 0;
  int highestLevel_ = 1;
  int lives_ = 3;
  int shotsRemaining_ = 30;
  int playerValue_ = 0;
  int playerLevel_ = 1;
  int nextLevelScore_ = 500;
  bool levelUpPending_ = false;
  std::array<LevelUpOption, 2> levelUpChoices_{LevelUpOption::IncreaseLife,
                                                LevelUpOption::IncreaseShots};

  int laneGridCount_ = 15;
  int laneGridCountMax_ = 28;
  float laneStartX_ = 210.0f;
  std::array<float, 2> laneCenterYs_{};
  float laneCellWidth_ = 46.0f;
  int activeLaneCount_ = 1;
  int selectedLaneIndex_ = 0;

  // Shots limit configuration
  int shotsLimitOffset_ = 3;  // x value for calculating shots limit
  int maxSpawnInCurrentPeriod_ = 0;
  std::array<int, 10> maxSpawnPerPeriod_{0};  // Track max spawn for rounds 1-10, 11-20, 21-30, etc.

  int regularSpawnedThisRound_ = 0;
  int regularResolvedThisRound_ = 0;
  int removedSumThisRound_ = 0;
  int nextBossThreshold_ = 10;
  std::array<int, 2> removedSumByLane_{0, 0};
  std::array<int, 2> nextBossThresholdByLane_{10, 10};
  std::array<int, 2> bossSpawnQueueByLane_{0, 0};
  std::array<float, 2> bossSpawnDelayTimerByLane_{0.0f, 0.0f};
  std::array<int, 2> backfillGapIndexByLane_{-1, -1};
  std::array<float, 2> backfillTimerByLane_{0.0f, 0.0f};
  float backfillDuration_ = 0.12f;

  ScreenState screenState_ = ScreenState::Start;
  TutorialStep tutorialStep_ = TutorialStep::ExplainRound;
  float tutorialLaneStepTimer_ = 0.0f;
  float tutorialLaneStepInterval_ = 1.8f;
  float tutorialSpawnDelayTimer_ = 0.0f;
  bool tutorialBossSpawned_ = false;
  bool gameOver_ = false;
  bool paused_ = false;
  bool requestQuit_ = false;
  bool fireFlash_ = false;
  float fireFlashTimer_ = 0.0f;
  float spawnTimer_ = 0.0f;
  float spawnInterval_ = 1.0f;
  float postBossSpawnDelayTimer_ = 0.0f;
  float laneStepTimer_ = 0.0f;
  float laneStepInterval_ = 1.0f;
  bool bossSpawnQueued_ = false;
  float bossSpawnDelayTimer_ = 0.0f;
  bool roundComplete_ = false;
  float roundTransitionTimer_ = 0.0f;
  int creatorTestSelectedLevel_ = 1;
  int creatorTestSelectedPlayerLevel_ = 1;
  int creatorPregameLevelUpRemaining_ = 0;
  bool creatorPregameLeveling_ = false;
  bool whatsNewPopupVisible_ = false;
  std::string whatsNewPopupMessage_;
  bool shownFirstSkillWhatsNew_ = false;
  bool shownTwoLaneWhatsNew_ = false;
  bool shownEnemyZeroWhatsNew_ = false;
  bool level10BossActive_ = false;
  BossData bossConfigs_[21];  // Configs for levels 1-10, 20 and other bosses
  int level10BossHealth_ = 0;
  std::array<int, 2> level10BossPendingSpawnByLane_{0, 0};
  int level10BossSpawnCursor_ = 0;
  float level10BossSpawnTimer_ = 0.0f;
  float level10BossWaveTimer_ = 0.0f;
  float level10BossMegaAttackTimer_ = 0.0f;
  int level10BossWaveLeadLane_ = 0;
  int level10BossWaveDelayedLane_ = -1;
  int level10BossWaveDelayedCount_ = 0;
  float level10BossWaveDelayedTimer_ = 0.0f;
  bool level10BossMegaAttackActive_ = false;
  int level10BossMegaAttackLaneIndex_ = 0;
  int level10BossMegaAttackLanesRemaining_ = 0;
  bool level10BossIntroVisible_ = false;
  bool level10BossDeathSequenceActive_ = false;
  float level10BossDeathSequenceTimer_ = 0.0f;
  float level10BossEyeCloseProgress_ = 0.0f;
  bool level10BossDeathEnterSoundPlayed_ = false;

  // Level 20 boss - Purple Hexagram with two phases
  bool level20BossActive_ = false;
  int level20BossHealth_ = 0;
  int level20BossPhase_ = 1;  // 1 = 100 HP, 2 = 50 HP
  std::array<int, 2> level20BossPendingSpawnByLane_{0, 0};
  int level20BossSpawnCursor_ = 0;
  float level20BossSpawnTimer_ = 0.0f;
  float level20BossSpawnStopTimer_ = 0.0f;  // Pause spawning for 7s after 10+ damage
  int level20BossLastDamageInAttack_ = 0;   // Track damage in current attack
  float level20BossSpawnStopDuration_ = 7.0f;  // Duration to stop spawning
  int level20BossWaveLeadLane_ = 0;  // Which lane leads in wave spawn
  int level20BossWaveDelayedLane_ = -1;  // Lane for delayed spawn
  int level20BossWaveDelayedCount_ = 0;  // Count for delayed spawn
  float level20BossWaveDelayedTimer_ = 0.0f;  // Timer for delayed spawn
  
  // Phase 2 specific: red/purple lane tracking
  int level20BossRedLaneIndex_ = 0;      // Which lane is red (fast)
  int level20BossPurpleLaneIndex_ = 1;   // Which lane is purple (normal)
  std::array<std::vector<bool>, 2> level20BossEnemyOnFastLane_;  // Track if enemy is on fast lane
  float level20BossPhase2DelayTimer_ = 0.0f;
  bool level20BossPhase2SpawnStarted_ = false;
  float level20BossPhase2PurpleSpawnTimer_ = 0.0f;
  float level20BossPhase2RedWaveTimer_ = 0.0f;
  float level20BossPhase2SwapTimer_ = 0.0f;
  int level20BossPhase2SwapWarningCount_ = 0;
  std::array<float, 2> level20BossPhase2LaneMoveTimers_{0.0f, 0.0f};
  
  // Intro and death sequence
  bool level20BossIntroVisible_ = false;
  bool level20BossDeathSequenceActive_ = false;
  float level20BossDeathSequenceTimer_ = 0.0f;

  // Skill system tuning values. Edit these to balance cooldowns/charges.
  float explodeCooldownSeconds_ = 10.0f;
  int explodeMaxHold_ = 2;
  int explodeKillsPerCharge_ = 15;
  int explodeTargetsPerUse_ = 5;

  float uHitHintsCooldownSeconds_ = 30.0f;
  float uHitHintsDurationSeconds_ = 10.0f;

  float timeStopCooldownSeconds_ = 40.0f;
  float timeStopDurationSeconds_ = 5.0f;
  int timeStopMaxHold_ = 1;
  int timeStopKillsPerCharge_ = 25;

  bool hasExplodeSkill_ = false;
  bool hasUHitHintsSkill_ = false;
  bool hasTimeStopSkill_ = false;

  int explodeCharges_ = 0;
  int explodeKillCounter_ = 0;
  float explodeCooldownRemaining_ = 0.0f;

  int timeStopCharges_ = 0;
  int timeStopKillCounter_ = 0;
  float timeStopCooldownRemaining_ = 0.0f;
  float timeStopActiveRemaining_ = 0.0f;

  float uHitHintsCooldownRemaining_ = 0.0f;
  float uHitHintsActiveRemaining_ = 0.0f;

  Music mainMenuMusic_{};
  Music gameplayMusic_{};
  Music bossMusic_{};
  Music level20BossMusicPhase1_{};
  Music level20BossMusicPhase2_{};
  Music demoEndMusic_{};
  bool hasMainMenuMusic_ = false;
  bool hasGameplayMusic_ = false;
  bool hasBossMusic_ = false;
  bool hasLevel20BossMusicPhase1_ = false;
  bool hasLevel20BossMusicPhase2_ = false;
  bool hasDemoEndMusic_ = false;
  BgmTrack currentBgmTrack_ = BgmTrack::None;

  Sound enterSound_{};
  Sound laserSound_{};
  Sound dieSound_{};
  Sound attackSound_{};
  Sound extSound_{};
  Sound roundStartSound_{};
  Sound hurtSound_{};
  Sound bossExplodeSound_{};
  Sound explodeSkillSound_{};
  Sound level20BossResetSound_{};
  Sound level20BossLaneSwitchSound_{};
  Sound level20BossPhase2SwapStartSound_{};
  Sound level20BossDieSound_{};
  bool hasEnterSound_ = false;
  bool hasLaserSound_ = false;
  bool hasDieSound_ = false;
  bool hasAttackSound_ = false;
  bool hasExtSound_ = false;
  bool hasRoundStartSound_ = false;
  bool hasHurtSound_ = false;
  bool hasBossExplodeSound_ = false;
  bool hasExplodeSkillSound_ = false;
  bool hasLevel20BossResetSound_ = false;
  bool hasLevel20BossLaneSwitchSound_ = false;
  bool hasLevel20BossPhase2SwapStartSound_ = false;
  bool hasLevel20BossDieSound_ = false;

  std::vector<std::vector<std::optional<Intruder>>> laneSlots_;
  std::mt19937 rng_;
};
