#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace byv {

struct V {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr V operator+(V o) const noexcept { return {x + o.x, y + o.y, z + o.z}; }
    constexpr V operator-(V o) const noexcept { return {x - o.x, y - o.y, z - o.z}; }
    constexpr V operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
    constexpr V operator-() const noexcept { return {-x, -y, -z}; }
    V &operator+=(V o) noexcept {
        x += o.x;
        y += o.y;
        z += o.z;
        return *this;
    }
};

inline constexpr float dot(V a, V b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline constexpr V cross(V a, V b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float length(V a) noexcept { return std::sqrt(dot(a, a)); }

struct Q {
    float w = 1.0f;
    V v{};

    Q conjugate() const noexcept { return {w, -v}; }

    Q normalized() const noexcept {
        const float len = std::sqrt(w * w + dot(v, v));
        if (len < 1e-6f)
            return {};
        const float inv = 1.0f / len;
        return {w * inv, v * inv};
    }

    static Q fromAxisAngle(V axis, float radians) noexcept {
        const float len = length(axis);
        if (len < 1e-6f)
            return {};
        const float half = 0.5f * radians;
        const float s = std::sin(half) / len;
        return Q{std::cos(half), axis * s}.normalized();
    }
};

inline V rotate(Q q, V p) noexcept {
    const V t = cross(q.v, p) * 2.0f;
    return p + t * q.w + cross(q.v, t);
}

using Cell = std::tuple<int, int, int>;

struct ColorRGBA {
    float r = 0.2f;
    float g = 0.85f;
    float b = 1.0f;
    float a = 1.0f;
};

inline ColorRGBA colorForBlockName(std::string_view fullName) noexcept {
    auto has = [&](std::string_view token) { return fullName.find(token) != std::string_view::npos; };

    if (has("redstone") || has("tnt") || has("crimson") || has("red_") || has("brick"))
        return {0.95f, 0.28f, 0.24f, 1.0f};
    if (has("gold") || has("yellow") || has("honey") || has("glowstone") || has("brass"))
        return {0.98f, 0.82f, 0.20f, 1.0f};
    if (has("iron") || has("steel") || has("quartz") || has("white_") || has("smooth_stone"))
        return {0.88f, 0.90f, 0.94f, 1.0f};
    if (has("glass") || has("ice") || has("diamond") || has("cyan") || has("light_blue"))
        return {0.25f, 0.88f, 0.98f, 1.0f};
    if (has("emerald") || has("slime") || has("green") || has("lime") || has("grass") || has("leaves"))
        return {0.30f, 0.90f, 0.40f, 1.0f};
    if (has("copper") || has("orange") || has("terracotta"))
        return {0.92f, 0.52f, 0.22f, 1.0f};
    if (has("oak") || has("spruce") || has("birch") || has("jungle") || has("acacia") ||
        has("dark_oak") || has("mangrove") || has("cherry") || has("plank") || has("log") ||
        has("wood") || has("brown"))
        return {0.72f, 0.50f, 0.28f, 1.0f};
    if (has("obsidian") || has("coal") || has("black") || has("netherite") || has("deepslate") ||
        has("basalt"))
        return {0.35f, 0.36f, 0.44f, 1.0f};
    if (has("blue") || has("lapis") || has("water"))
        return {0.28f, 0.48f, 0.96f, 1.0f};
    if (has("purple") || has("amethyst") || has("magenta"))
        return {0.76f, 0.38f, 0.96f, 1.0f};
    if (has("stone") || has("cobble") || has("andesite") || has("granite") || has("diorite") ||
        has("gray") || has("grey") || has("concrete"))
        return {0.62f, 0.65f, 0.70f, 1.0f};
    if (has("seat") || has("wheel"))
        return {1.0f, 0.64f, 0.14f, 1.0f};

    return {0.42f, 0.78f, 0.95f, 1.0f};
}

struct GluedBlock {
    Cell worldCell{};
    V localOffset{};
    std::string blockName;
    ColorRGBA color{};
    bool isSeat = false;
    bool isWheel = false;
};

struct ControlInput {
    float throttle = 0.0f; // -1..+1
    float steer = 0.0f;    // -1 (left)..+1 (right)
    bool lift = false;
    bool brake = false;
};

struct PhysicsParams {
    float gravity = 11.0f;
    float driveForce = 14.0f;
    float turnSpeed = 1.8f;
    float jumpImpulse = 6.5f;
    float linearDrag = 0.14f;
    float angularDrag = 0.22f;
    float friction = 0.55f;
    float fallbackGroundY = 0.0f;
};

using SolidQuery = std::function<bool(int x, int y, int z)>;

inline std::vector<Cell> glueGroup(const std::set<Cell> &glued, Cell start,
                                   std::size_t maxCount = 256) {
    std::vector<Cell> out;
    if (!glued.count(start) || maxCount == 0)
        return out;
    std::set<Cell> seen{start};
    out.push_back(start);
    const int d[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (size_t i = 0; i < out.size() && out.size() < maxCount; ++i) {
        auto [x, y, z] = out[i];
        for (auto &n : d) {
            if (out.size() >= maxCount)
                break;
            Cell c{x + n[0], y + n[1], z + n[2]};
            if (glued.count(c) && seen.insert(c).second)
                out.push_back(c);
        }
    }
    return out;
}

inline std::vector<std::array<V, 2>> unitCubeEdges() noexcept {
    static constexpr std::array<V, 8> c{{
        {-0.5f, -0.5f, -0.5f},
        {0.5f, -0.5f, -0.5f},
        {-0.5f, 0.5f, -0.5f},
        {0.5f, 0.5f, -0.5f},
        {-0.5f, -0.5f, 0.5f},
        {0.5f, -0.5f, 0.5f},
        {-0.5f, 0.5f, 0.5f},
        {0.5f, 0.5f, 0.5f},
    }};
    return {
        {c[0], c[1]}, {c[1], c[3]}, {c[3], c[2]}, {c[2], c[0]},
        {c[4], c[5]}, {c[5], c[7]}, {c[7], c[6]}, {c[6], c[4]},
        {c[0], c[4]}, {c[1], c[5]}, {c[2], c[6]}, {c[3], c[7]},
    };
}

struct ParkedBlock {
    Cell cell{};
    std::string blockName;
};

struct Body {
    V pos{};
    V vel{};
    V spin{};
    V invI{1.0f, 1.0f, 1.0f};
    Q rot{};
    float invMass = 1.0f;
    float lowestLocalY = -0.5f;
    bool grounded = false;
    std::vector<V> corners;
    std::vector<GluedBlock> blocks;

    Body() = default;

    explicit Body(const std::vector<Cell> &cells) {
        std::vector<GluedBlock> wrapped;
        wrapped.reserve(cells.size());
        for (const auto &cell : cells) {
            wrapped.push_back(GluedBlock{cell, {}, "minecraft:stone", colorForBlockName("stone")});
        }
        buildFromBlocks(wrapped, {});
    }

    Body(const std::vector<GluedBlock> &sourceBlocks, V initialForward) {
        buildFromBlocks(sourceBlocks, initialForward);
    }

    void buildFromBlocks(const std::vector<GluedBlock> &sourceBlocks, V initialForward) {
        pos = {};
        vel = {};
        spin = {};
        rot = {};
        invMass = 1.0f;
        invI = {1.0f, 1.0f, 1.0f};
        lowestLocalY = -0.5f;
        grounded = false;
        corners.clear();
        blocks.clear();

        if (sourceBlocks.empty())
            return;

        const float m = static_cast<float>(sourceBlocks.size());
        for (const auto &b : sourceBlocks) {
            auto [x, y, z] = b.worldCell;
            pos += V{x + 0.5f, y + 0.5f, z + 0.5f} * (1.0f / m);
        }

        // Align forward (+Z local) loosely with player yaw when launched if provided.
        if (length(V{initialForward.x, 0.0f, initialForward.z}) > 0.1f) {
            const float yaw = std::atan2(initialForward.x, initialForward.z);
            rot = Q::fromAxisAngle({0.0f, 1.0f, 0.0f}, yaw);
        }

        const Q invRot = rot.conjugate();
        V I{};
        float minY = 1e9f;
        blocks.reserve(sourceBlocks.size());
        corners.reserve(sourceBlocks.size() * 8);

        for (const auto &src : sourceBlocks) {
            auto [x, y, z] = src.worldCell;
            const V worldDelta = V{x + 0.5f, y + 0.5f, z + 0.5f} - pos;
            const V r = rotate(invRot, worldDelta);
            I += V{r.y * r.y + r.z * r.z + 1.0f / 6.0f,
                   r.x * r.x + r.z * r.z + 1.0f / 6.0f,
                   r.x * r.x + r.y * r.y + 1.0f / 6.0f};

            GluedBlock copy = src;
            copy.localOffset = r;
            blocks.push_back(std::move(copy));

            for (int i = 0; i < 8; ++i) {
                const V corner = r + V{(i & 1) ? 0.5f : -0.5f,
                                       (i & 2) ? 0.5f : -0.5f,
                                       (i & 4) ? 0.5f : -0.5f};
                minY = std::min(minY, corner.y);
                corners.push_back(corner);
            }
        }

        lowestLocalY = minY;
        invMass = 1.0f / m;
        invI = {1.0f / std::max(I.x, 0.25f), 1.0f / std::max(I.y, 0.25f), 1.0f / std::max(I.z, 0.25f)};
    }

    V forward() const noexcept { return rotate(rot, V{0.0f, 0.0f, 1.0f}); }
    V up() const noexcept { return rotate(rot, V{0.0f, 1.0f, 0.0f}); }
    V right() const noexcept { return rotate(rot, V{1.0f, 0.0f, 0.0f}); }

    V applyInvI(V a) const noexcept {
        const V l = rotate(rot.conjugate(), a);
        return rotate(rot, V{l.x * invI.x, l.y * invI.y, l.z * invI.z});
    }

    void impulse(V r, V j) noexcept {
        vel += j * invMass;
        spin += applyInvI(cross(r, j));
    }

    float effMass(V r, V n) const noexcept {
        return 1.0f / std::max(0.0001f, invMass + dot(n, cross(applyInvI(cross(r, n)), r)));
    }

    void step(float dt, const PhysicsParams &params = {}, const SolidQuery &isSolid = {},
              const ControlInput &input = {}) {
        if (corners.empty())
            return;

        const float clampedDt = std::clamp(dt, 0.001f, 0.05f);
        constexpr int substeps = 4;
        const float h = clampedDt / static_cast<float>(substeps);

        for (int s = 0; s < substeps; ++s) {
            // Driving forces in world XZ plane aligned with vehicle forward.
            V fwd = forward();
            fwd.y = 0.0f;
            const float fwdLen = length(fwd);
            if (fwdLen > 1e-4f)
                fwd = fwd * (1.0f / fwdLen);

            if (std::fabs(input.throttle) > 0.01f) {
                vel += fwd * (input.throttle * params.driveForce * h);
            }
            if (input.lift) {
                vel.y += (params.gravity + params.jumpImpulse) * h;
            }
            if (std::fabs(input.steer) > 0.01f) {
                spin.y -= input.steer * params.turnSpeed * h;
            }
            if (input.brake) {
                vel.x *= std::max(0.0f, 1.0f - 4.0f * h);
                vel.z *= std::max(0.0f, 1.0f - 4.0f * h);
                spin = spin * std::max(0.0f, 1.0f - 4.0f * h);
            }

            // Gentle upright stabilization so vehicles feel drivable on uneven terrain.
            const V upVec = up();
            const V tiltAxis = cross(upVec, V{0.0f, 1.0f, 0.0f});
            spin += tiltAxis * (3.2f * h);

            // Gravity & damping.
            vel.y -= params.gravity * h;
            const float linDamp = std::max(0.0f, 1.0f - params.linearDrag * h);
            const float angDamp = std::max(0.0f, 1.0f - params.angularDrag * h);
            vel = vel * linDamp;
            spin = spin * angDamp;

            // Clamp extreme speeds to keep simulation stable.
            const float maxSpd = 24.0f;
            if (const float spd = length(vel); spd > maxSpd)
                vel = vel * (maxSpd / spd);
            const float maxSpin = 6.0f;
            if (const float sp = length(spin); sp > maxSpin)
                spin = spin * (maxSpin / sp);

            grounded = false;
            const int iterations = corners.size() > 160 ? 3 : 6;

            for (int it = 0; it < iterations; ++it) {
                for (const V &c : corners) {
                    const V r = rotate(rot, c);
                    const V wp = pos + r;

                    float penetration = 0.0f;
                    V normal{0.0f, 1.0f, 0.0f};

                    if (isSolid) {
                        const int bx = static_cast<int>(std::floor(wp.x));
                        const int by = static_cast<int>(std::floor(wp.y));
                        const int bz = static_cast<int>(std::floor(wp.z));
                        if (isSolid(bx, by, bz)) {
                            const float topY = static_cast<float>(by + 1);
                            const float py = topY - wp.y;
                            const float dx0 = wp.x - static_cast<float>(bx);
                            const float dx1 = static_cast<float>(bx + 1) - wp.x;
                            const float dz0 = wp.z - static_cast<float>(bz);
                            const float dz1 = static_cast<float>(bz + 1) - wp.z;

                            // Favor vertical support when near the top surface of a block.
                            if (py >= 0.0f && py <= 0.45f && !isSolid(bx, by + 1, bz)) {
                                penetration = py;
                                normal = {0.0f, 1.0f, 0.0f};
                                grounded = true;
                            } else {
                                const float minH = std::min({dx0, dx1, dz0, dz1});
                                penetration = std::min(minH, 0.35f);
                                if (minH == dx0)
                                    normal = {-1.0f, 0.0f, 0.0f};
                                else if (minH == dx1)
                                    normal = {1.0f, 0.0f, 0.0f};
                                else if (minH == dz0)
                                    normal = {0.0f, 0.0f, -1.0f};
                                else
                                    normal = {0.0f, 0.0f, 1.0f};
                            }
                        }
                    } else {
                        const float y = wp.y - params.fallbackGroundY;
                        if (y < 0.0f) {
                            penetration = -y;
                            normal = {0.0f, 1.0f, 0.0f};
                            grounded = true;
                        }
                    }

                    if (penetration <= 0.0f)
                        continue;

                    V v = vel + cross(spin, r);
                    const float vn = dot(v, normal);
                    const float bias = 0.25f * std::max(0.0f, penetration - 0.005f) / h;
                    const float jn = (std::min(bias, 2.5f) - vn) * effMass(r, normal);
                    if (jn <= 0.0f)
                        continue;

                    impulse(r, normal * jn);

                    // Tangent friction.
                    v = vel + cross(spin, r);
                    V t = v - normal * dot(v, normal);
                    const float tSpeed = length(t);
                    if (tSpeed < 0.0001f)
                        continue;
                    t = t * (1.0f / tSpeed);
                    const float jt = std::min(tSpeed * effMass(r, t), params.friction * jn);
                    impulse(r, t * -jt);
                }
            }

            pos += vel * h;
            const V w = spin * (0.5f * h);
            const Q dq{rot.w - dot(w, rot.v), rot.v + w * rot.w + cross(w, rot.v)};
            rot = dq.normalized();
        }
    }

    std::vector<ParkedBlock> computeParkedBlocks() const {
        std::vector<ParkedBlock> out;
        out.reserve(blocks.size());
        const V fwd = forward();
        const float yaw = std::atan2(fwd.x, fwd.z);
        constexpr float halfPi = 1.57079632679f;
        const float snappedYaw = std::round(yaw / halfPi) * halfPi;
        const Q snapRot = Q::fromAxisAngle({0.0f, 1.0f, 0.0f}, snappedYaw);

        std::set<Cell> used;
        for (const auto &b : blocks) {
            const V wp = pos + rotate(snapRot, b.localOffset);
            Cell cell{
                static_cast<int>(std::floor(wp.x)),
                static_cast<int>(std::floor(wp.y)),
                static_cast<int>(std::floor(wp.z)),
            };
            if (used.insert(cell).second) {
                out.push_back(ParkedBlock{cell, b.blockName});
            }
        }
        return out;
    }
};

inline void runSelfTest(const std::filesystem::path &dir) {
    std::set<Cell> glued{{0, 5, 0}, {1, 5, 0}, {2, 5, 0}, {0, 6, 0}, {9, 5, 0}};
    auto group = glueGroup(glued, {0, 5, 0});
    Body body(group);
    body.spin = {0.0f, 0.0f, 1.0f};
    std::ofstream out(dir / "physics.txt");
    out << "glued blocks in group: " << group.size() << "\n";
    for (int tick = 0; tick <= 100; ++tick) {
        if (tick % 10 == 0)
            out << "tick " << tick << " height " << body.pos.y << "\n";
        body.step(0.05f);
    }
}

} // namespace byv
