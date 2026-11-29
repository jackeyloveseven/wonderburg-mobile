#pragma once
#include "game/LevelData.h"
#include "game/RoadGraph.h"
#include <string>
#include <vector>

namespace Game {

enum class PlotJobType {
    NONE = 0,
    BUILD = 1,
    DEMOLISH = 2,
    REPAIR = 3,
    UPGRADE = 4,
    REINFORCE = 5,
    PROTECT = 6,
    UNCURSE = 7,
};

struct PlotState {
    int index = 0;
    Vec2f pos;      // Top-left of 256x256 building sprite
    Vec2f doorPos;  // Door position for worker/villager entry
    int buildingType = 0; // 0 = empty, 1..18 = building
    bool isOwned = false;
    bool isBroken = false;
    bool isForSale = false;
    bool hasOffer = false;
    int offerPrice = 0;
    float saleTimer = 0.0f;
    float saleDuration = 7.0f;
    bool isReinforced = false;
    bool isCursed = false;
    bool isProtected = false;
    bool hasPermit = false;
    int curseKind = 0;    // 0=none, 1..6 = episode 2..7 curses
    float curseAnim = 0.0f;
    int upgradeLevel = 0; // 0..3 (or 4 with Permit)

    PlotJobType jobType = PlotJobType::NONE;
    int targetBuildingType = 0;
    float jobProgress = 0.0f; // 0..100
    float jobDuration = 6.0f;
    int workersRequired = 1;
    int arrivedWorkers = 0;
    bool jobStarted = false;

    float hoverAlpha = 0.0f;
    float selectAlpha = 0.0f;
    float onSaleAnim = 0.0f;
    float hammerPhase = 0.0f;
    float dustTimer = 0.0f;
    float graceTimer = 0.0f;
    float starPopTimer = 0.0f;
    int repairCount = 0;
};

enum class AgentKind {
    WORKER = 0,   // C01_* (12 frames/dir)
    VILLAGER = 1, // C02..C05_* (8 frames/dir)
};

enum class WorkerState {
    WALKING_IN = 0,
    IDLE_ON_ROAD = 1,
    WALKING_TO_JOB = 2,
    WORKING = 3,
    WALKING_OUT = 4,
};

enum class CharDir {
    BOTTOM = 0,
    RIGHT = 1,
    TOP = 2,
    LEFT = 3,
};

struct CharacterAgent {
    int id = 0;
    AgentKind kind = AgentKind::VILLAGER;
    int variant = 1; // 1 for C01, 2..5 for villagers
    WorkerState state = WorkerState::IDLE_ON_ROAD;
    Vec2f pos;
    std::vector<Vec2f> path;
    int pathIdx = 0;
    CharDir dir = CharDir::BOTTOM;
    float animFrame = 0.0f;
    float speed = 95.0f;
    int targetPlotIdx = -1;
    float idleTimer = 0.0f;
    float hammerTimer = 0.0f;
    float tapCooldown = 0.0f;
    float jumpTimer = 0.0f;
    int spawnNode = 0;
    bool active = true;
};

struct VictoryFirework {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float life = 1.0f;
    float scale = 0.7f;
    uint8_t r = 255, g = 220, b = 80;
    bool isStar = false;
};

struct GoalRuntime {
    int type = 0;
    int paramBldg = 0;
    int targetVal = 0;
    int targetCount = 0;
    int currentVal = 0;
    bool completed = false;
    bool hidden = false;
};

struct FloatingRentEffect {
    Vec2f pos;
    int amount = 0;
    float age = 0.0f;
    float duration = 1.6f;
    float coinFrame = 0.0f;
};

struct BoardDustPuff {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age = 0.0f;
    float duration = 0.7f;
    float scale = 0.35f;
};

} // namespace Game
