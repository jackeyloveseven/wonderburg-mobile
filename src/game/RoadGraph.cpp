#include "game/RoadGraph.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <queue>

namespace Game {

static float Dist(Vec2f a, Vec2f b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

void RoadGraph::Build(const std::vector<RoadNodeInit>& nodes) {
    mNodes.clear();
    mAdj.clear();
    mEdgeSpawnNodes.clear();

    int n = (int)nodes.size();
    mNodes.resize(n);
    mAdj.resize(n);
    for (int i = 0; i < n; ++i) {
        mNodes[i] = {(float)nodes[i].x, (float)nodes[i].y};
        if (nodes[i].x < 0 || nodes[i].x > 1024 || nodes[i].y < 0 || nodes[i].y > 630) {
            mEdgeSpawnNodes.push_back(i);
        }
        for (int k = 0; k < 4; ++k) {
            int nb = nodes[i].neighbors[k];
            if (nb >= 0 && nb < n && nb != i) {
                if (std::find(mAdj[i].begin(), mAdj[i].end(), nb) == mAdj[i].end()) {
                    mAdj[i].push_back(nb);
                }
                if (std::find(mAdj[nb].begin(), mAdj[nb].end(), i) == mAdj[nb].end()) {
                    mAdj[nb].push_back(i);
                }
            }
        }
    }
    if (mEdgeSpawnNodes.empty() && n > 0) {
        mEdgeSpawnNodes.push_back(0);
    }
}

RoadProjection RoadGraph::ProjectPointToRoad(Vec2f p) const {
    RoadProjection best;
    int n = (int)mNodes.size();
    for (int u = 0; u < n; ++u) {
        for (int v : mAdj[u]) {
            if (v < u) continue;
            Vec2f a = mNodes[u];
            Vec2f b = mNodes[v];
            float vx = b.x - a.x;
            float vy = b.y - a.y;
            float lenSq = vx * vx + vy * vy;
            float t = 0.0f;
            if (lenSq > 1e-4f) {
                t = ((p.x - a.x) * vx + (p.y - a.y) * vy) / lenSq;
                t = std::clamp(t, 0.0f, 1.0f);
            }
            Vec2f proj{a.x + vx * t, a.y + vy * t};
            float dx = p.x - proj.x;
            float dy = p.y - proj.y;
            float dSq = dx * dx + dy * dy;
            if (dSq < best.distSq) {
                best.edgeU = u;
                best.edgeV = v;
                best.t = t;
                best.point = proj;
                best.distSq = dSq;
            }
        }
    }
    if (best.edgeU < 0 && !mNodes.empty()) {
        best.edgeU = best.edgeV = 0;
        best.point = mNodes[0];
        best.distSq = 0.0f;
    }
    return best;
}

std::vector<Vec2f> RoadGraph::FindRoadPath(Vec2f startPos, Vec2f endPos) const {
    std::vector<Vec2f> out;
    if (mNodes.empty()) {
        out.push_back(endPos);
        return out;
    }

    RoadProjection sp = ProjectPointToRoad(startPos);
    RoadProjection ep = ProjectPointToRoad(endPos);

    // If startPos isn't already on the road, step straight to its road projection first
    if (Dist(startPos, sp.point) > 2.0f) {
        out.push_back(sp.point);
    }

    // Same road segment: move directly along the road!
    if ((sp.edgeU == ep.edgeU && sp.edgeV == ep.edgeV) ||
        (sp.edgeU == ep.edgeV && sp.edgeV == ep.edgeU)) {
        if (Dist(sp.point, ep.point) > 1.0f) {
            out.push_back(ep.point);
        }
        if (Dist(ep.point, endPos) > 2.0f) {
            out.push_back(endPos);
        }
        return out;
    }

    // Dijkstra from {sp.edgeU, sp.edgeV} to {ep.edgeU, ep.edgeV}
    int n = (int)mNodes.size();
    const float INF = 1e18f;
    std::vector<float> dist(n, INF);
    std::vector<int> prev(n, -1);

    using P = std::pair<float, int>;
    std::priority_queue<P, std::vector<P>, std::greater<P>> pq;

    if (sp.edgeU >= 0) {
        float du = Dist(sp.point, mNodes[sp.edgeU]);
        dist[sp.edgeU] = du;
        pq.push({du, sp.edgeU});
    }
    if (sp.edgeV >= 0 && sp.edgeV != sp.edgeU) {
        float dv = Dist(sp.point, mNodes[sp.edgeV]);
        if (dv < dist[sp.edgeV]) {
            dist[sp.edgeV] = dv;
            pq.push({dv, sp.edgeV});
        }
    }

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u]) continue;
        for (int v : mAdj[u]) {
            float nd = d + Dist(mNodes[u], mNodes[v]);
            if (nd < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.push({nd, v});
            }
        }
    }

    // Pick best target endpoint between ep.edgeU and ep.edgeV
    int endNode = ep.edgeU;
    float bestTotal = INF;
    if (ep.edgeU >= 0) {
        float tot = dist[ep.edgeU] + Dist(mNodes[ep.edgeU], ep.point);
        if (tot < bestTotal) { bestTotal = tot; endNode = ep.edgeU; }
    }
    if (ep.edgeV >= 0) {
        float tot = dist[ep.edgeV] + Dist(mNodes[ep.edgeV], ep.point);
        if (tot < bestTotal) { bestTotal = tot; endNode = ep.edgeV; }
    }

    std::vector<int> nodeChain;
    for (int cur = endNode; cur != -1; cur = prev[cur]) {
        nodeChain.push_back(cur);
    }
    std::reverse(nodeChain.begin(), nodeChain.end());

    for (int nid : nodeChain) {
        if (out.empty() || Dist(out.back(), mNodes[nid]) > 1.0f) {
            out.push_back(mNodes[nid]);
        }
    }
    if (out.empty() || Dist(out.back(), ep.point) > 1.0f) {
        out.push_back(ep.point);
    }
    if (Dist(ep.point, endPos) > 2.0f) {
        out.push_back(endPos);
    }
    return out;
}

int RoadGraph::PickRandomSpawnNode(int excludeNode) const {
    if (mEdgeSpawnNodes.empty()) return 0;
    if (mEdgeSpawnNodes.size() == 1) return mEdgeSpawnNodes[0];
    for (int attempt = 0; attempt < 8; ++attempt) {
        int cand = mEdgeSpawnNodes[std::rand() % mEdgeSpawnNodes.size()];
        if (cand != excludeNode) return cand;
    }
    return mEdgeSpawnNodes[0];
}

} // namespace Game
