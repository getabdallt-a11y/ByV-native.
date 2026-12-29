#pragma once
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <tuple>
#include <vector>

namespace byv {

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
};
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct Q { float w = 1; V v; };
inline V rotate(Q q, V p) {
    V t = cross(q.v, p) * 2.0f;
    return p + t * q.w + cross(q.v, t);
}

using Cell = std::tuple<int, int, int>;

inline std::vector<Cell> glueGroup(const std::set<Cell> &glued, Cell start) {
    std::vector<Cell> out;
    if (!glued.count(start)) return out;
    std::set<Cell> seen{start};
    out.push_back(start);
    const int d[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for (size_t i = 0; i < out.size(); ++i) {
        auto [x, y, z] = out[i];
        for (auto &n : d) {
            Cell c{x + n[0], y + n[1], z + n[2]};
            if (glued.count(c) && seen.insert(c).second) out.push_back(c);
        }
    }
    return out;
}

struct Body {
    V pos, vel, spin, invI;
    Q rot;
    float invMass = 1;
    std::vector<V> corners;

    explicit Body(const std::vector<Cell> &cells) {
        float m = static_cast<float>(cells.size());
        for (auto [x, y, z] : cells) pos = pos + V{x + 0.5f, y + 0.5f, z + 0.5f} * (1 / m);
        V I;
        for (auto [x, y, z] : cells) {
            V r = V{x + 0.5f, y + 0.5f, z + 0.5f} - pos;
            I = I + V{r.y * r.y + r.z * r.z + 1.0f / 6,
                      r.x * r.x + r.z * r.z + 1.0f / 6,
                      r.x * r.x + r.y * r.y + 1.0f / 6};
            for (int i = 0; i < 8; ++i)
                corners.push_back(r + V{(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f,
                                        (i & 4) ? 0.5f : -0.5f});
        }
        invMass = 1 / m;
        invI = {1 / I.x, 1 / I.y, 1 / I.z};
    }

    V applyInvI(V a) const {
        V l = rotate(Q{rot.w, rot.v * -1}, a);
        return rotate(rot, V{l.x * invI.x, l.y * invI.y, l.z * invI.z});
    }

    void impulse(V r, V j) {
        vel = vel + j * invMass;
        spin = spin + applyInvI(cross(r, j));
    }

    float effMass(V r, V n) const {
        return 1 / (invMass + dot(n, cross(applyInvI(cross(r, n)), r)));
    }

    void step(float dt) {
        const float h = dt / 4;
        for (int s = 0; s < 4; ++s) {
            vel.y -= 11 * h;
            vel = vel * (1 - 0.09f * h);
            spin = spin * (1 - 0.09f * h);
            for (int it = 0; it < 8; ++it) {
                for (V c : corners) {
                    V r = rotate(rot, c);
                    float y = pos.y + r.y;
                    if (y >= 0) continue;
                    V n{0, 1, 0};
                    V v = vel + cross(spin, r);
                    float bias = 0.2f * std::max(0.0f, -y - 0.005f) / h;
                    float jn = (std::min(bias, 2.0f) - v.y) * effMass(r, n);
                    if (jn <= 0) continue;
                    impulse(r, n * jn);
                    v = vel + cross(spin, r);
                    V t{v.x, 0, v.z};
                    float speed = std::sqrt(dot(t, t));
                    if (speed < 0.0001f) continue;
                    t = t * (1 / speed);
                    float jt = std::min(speed * effMass(r, t), 0.6f * jn);
                    impulse(r, t * -jt);
                }
            }
            pos = pos + vel * h;
            V w = spin * (0.5f * h);
            Q q{rot.w - dot(w, rot.v), rot.v + w * rot.w + cross(w, rot.v)};
            float len = std::sqrt(q.w * q.w + dot(q.v, q.v));
            rot = {q.w / len, q.v * (1 / len)};
        }
    }
};

inline void runSelfTest(const std::filesystem::path &dir) {
    std::set<Cell> glued{{0,5,0},{1,5,0},{2,5,0},{0,6,0},{9,5,0}};
    auto group = glueGroup(glued, {0,5,0});
    Body body(group);
    body.spin = {0, 0, 1};
    std::ofstream out(dir / "physics.txt");
    out << "glued blocks in group: " << group.size() << "\n";
    for (int tick = 0; tick <= 100; ++tick) {
        if (tick % 10 == 0) out << "tick " << tick << " height " << body.pos.y << "\n";
        body.step(0.05f);
    }
}

} // namespace byv
