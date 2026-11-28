#pragma once
#include "game/LevelData.h"
#include <vector>

namespace Game {

struct Vec2f {
    float x = 0.0f;
    float y = 0.0f;
};

struct RoadProjection {
    int edgeU = -1;
    int edgeV = -1;
    float t = 0.0f;
    Vec2f point;
    float distSq = 1e18f;
};

class RoadGraph {
public:
    std::vector<Vec2f> mNodes;
    std::vector<std::vector<int>> mAdj;
    std::vector<int> mEdgeSpawnNodes; // Nodes off-screen or at map borders

    void Build(const std::vector<RoadNodeInit>& nodes);
    bool IsEmpty() const { return mNodes.empty(); }

    RoadProjection ProjectPointToRoad(Vec2f p) const;
    std::vector<Vec2f> FindRoadPath(Vec2f startPos, Vec2f endPos) const;
    int PickRandomSpawnNode(int excludeNode = -1) const;
};

} // namespace Game
