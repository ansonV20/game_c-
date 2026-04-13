# Windows Build Instructions

Here are the steps to build `game.exe` on Windows:

## Prerequisites

Choose **one** of these:
- **Visual Studio 17 2022** (recommended) – install from https://visualstudio.microsoft.com/
- **MinGW** – install via package manager or https://www.mingw-w64.org/

Install **CMake** from https://cmake.org/download/ (or `winget install cmake`, `choco install cmake`, etc.)

## Build Steps

### Option A: Visual Studio (recommended)

```cmd
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

**Output:** `build/Release/game.exe`

### Option B: MinGW Makefiles

```cmd
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
```

**Output:** `build/game.exe`

### Option C: Using CMake Presets (easiest)

If you have VS Code with CMake Tools installed:

```cmd
cmake --preset windows-release
cmake --build --preset windows-release
```

The `.exe` will be in `build/Release/game.exe`.

---

The executable is self-contained and ready to run:
```cmd
./build/Release/game.exe
```

Make sure the `assets/` folder exists in the same directory for sounds and textures.  


# User Menu (Game Manual)

## 1. How To Play (Tutorial Copy)

This section copies the tutorial flow shown in-game.

1. Game process: match values, clear waves, level up, survive with lives/shots.
2. ROUND: current level. Higher rounds add pressure and eventually 2 lanes.
3. SCORE: points from regular enemies and N bosses.
4. LIVES: lose one if a regular enemy reaches the left side.
5. SHOTS: every fire uses one shot. If it reaches 0, game over.
6. Control: W/UP changes value, SPACE/ENTER/F fires at matching enemy.
7. To get N boss: destroy 1 and 9 so removed sum reaches 10.
8. Mouse lane switch: move mouse up/down to select top/bottom lane.

Tutorial practice goals:
- Practice single-lane shooting.
- Practice making N boss by summing removed values to 10.
- Practice 2-lane aiming with mouse lane select.

## 2. Controls

Main menu:
- Click PLAY: start game.
- Click TUTORIAL: guided tutorial.
- Click LEAVE: exit game.

Gameplay:
- W or UP: cycle cannon value (0 to N).
- SPACE / ENTER / F / Left Mouse: fire.
- Mouse move (in 2-lane mode): select top or bottom lane.
- 1: use Explode (when unlocked).
- 2: use U Hit Hints (when unlocked).
- 3: use Time Stop (when unlocked).
- ESC: pause.

Pause menu:
- Continue: resume.
- Menu: return to start page.

Level-up popup:
- Press 1 or 2, or click one option.

## 3. Core Game Data

Scoring:
- Regular enemy kill: +10 score.
- N boss kill on board: +100 score.
- Round 10 boss defeated: bonus score = 300 * (round / 10).
- Round 20 boss defeated: +500 score.

Lives and failure:
- A regular enemy reaching the left edge costs 1 life.
- Game over when lives <= 0.
- Game over also happens when shots reach 0 (except infinite-shot states).

Shots:
- Normal rounds use a dynamic shot limit from round scaling.
- Round 10 boss fight has infinite shots.
- Tutorial has infinite shots.

## 4. Player Level System

How level-up works:
- Player starts at Level 1.
- Next level is unlocked when score reaches its level target.
- Each level-up gives 2 random choices from currently available options.

Score target formula:
- Level 1 -> target for Level 2: 500
- Level 2 -> target for Level 3: 1000
- Level 3 -> target for Level 4: 2000
- Level 4 -> target for Level 5: 3000
- Level 5+ -> target increases by step growth (progressively larger gaps)

Level-up option pool:
- +1 Life: always available.
- +3 Shot Limit: always available.
- +1 Grid Line Length: available from player level >= 3.
- Explosion skill unlock: available from player level >= 5 (one-time unlock).
- Hit Hints skill unlock: available from player level >= 5 (one-time unlock).
- Time Stop skill unlock: available from player level >= 7 (one-time unlock).

What each level can get:
- Level 1-2: +1 Life, +3 Shot Limit.
- Level 3-4: +1 Life, +3 Shot Limit, +1 Grid Line Length.
- Level 5-6: all above, plus Explosion and Hit Hints unlock chances.
- Level 7+: all above, plus Time Stop unlock chance.
- After a skill is already unlocked, it is removed from future random choices.

Skill details:
- Explosion:
  - Front-target clear skill on selected lane.
  - Has charges and cooldown.
  - Charges recharge by kills.
- U Hit Hints:
  - Highlights enemies matching current cannon value.
  - Duration + cooldown behavior.
- Time Stop:
  - Temporarily freezes enemy movement/spawn behavior.
  - Uses charges and cooldown.

## 5. What Happens Across Rounds

Round progression events:
- Rounds 1-4: one spawn lane.
- Round 5 and later: two spawn lanes.
- Round 10: first boss fight.
- Round 11 and later: special enemy 0 can spawn (chance 1/50 per spawn roll).
- Round 20: second boss fight with two phases.

Enemy N (value 10):
- N is treated as a boss-type intruder on lane grid.
- N spawns when removed sum hits thresholds of 10 (queue-based spawn).
- Defeating N gives high score and can deal heavy damage to round bosses.

Enemy 0 behavior:
- Starts appearing from round 11.
- If shot while matched, it does not die immediately.
- It transforms into a random value 1-9.

Enemy switch line behavior:
- Level 20 boss phase includes cross-lane behavior.
- Phase 1: low-probability cross-lane shuffle (same slot index).
- Phase 2: periodic full lane swap (red lane <-> purple lane) with warning sounds.
- Phase 2 also includes low-probability transfer from purple lane to red lane.

## 6. Boss Guide

### 6.1 Boss 1 (Round 10)

Basic data:
- HP: 100.
- Player shots: infinite during this fight.

How it attacks:
- Wave attack:
  - Runs on interval timer.
  - Spawns random counts per lane.
  - Two-lane attack has slight delay between lanes.
- Mega attack:
  - Runs on separate interval timer.
  - Spawns many enemies in sequence across lanes.
  - During mega attack, lane movement speed is increased.

Special behavior:
- Damage sources:
  - Regular enemy defeated: small boss damage.
  - N boss defeated: large boss damage.
- Death sequence:
  - Board clears.
  - Outro animation/timer plays.
  - Then next round starts.

### 6.2 Boss 2 (Round 20, Hexagram)

Phase overview:
- Total fight uses 2 phases.
- Phase 1 HP: 100.
- Phase 2 HP: 50.

Phase 1 behavior:
- Continuous alternating lane spawn.
- If boss receives a 10+ damage hit, spawn pauses for 7 seconds.
- On Phase 1 defeat:
  - Board is cleared.
  - Transition delay starts.
  - Fight enters Phase 2.

Phase 2 behavior:
- Red lane and purple lane roles are assigned.
- Red lane moves faster than purple lane.
- Purple lane keeps periodic spawn pressure.
- Every 30 seconds:
  - 3-2-1 warning sounds play.
  - Red and purple lanes are swapped.
- Includes low-probability cross-lane enemy transfer.

Final defeat:
- Grants boss bonus score.
- Plays death sequence timer.
- Advances to next stage flow after outro.

## 7. Quick Start

1. Start at PLAY.
2. Use W/UP to pick value.
3. Fire with SPACE/ENTER/F/left-click.
4. Keep lives above 0 and shots above 0.
5. Use level-up choices to build your playstyle.
6. Learn N threshold timing for boss pressure.
7. Save strong skills for boss rounds 10 and 20.
