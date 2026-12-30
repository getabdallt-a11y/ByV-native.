#include "mod/GameBridge.hpp"

#include "mod/Signatures2671.hpp"
#include "mod/byv_physics.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <link.h>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

#include <pl/Logger.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

namespace byv_native {

namespace {

std::mutex g_configMutex;
ModConfig g_config;
std::filesystem::path g_dataDir;
pl::log::Logger *g_logger = nullptr;

std::atomic_bool g_enabled{false};
std::atomic_bool g_launched{false};
std::atomic_size_t g_gluedCount{0};

std::atomic_bool g_keyForward{false};
std::atomic_bool g_keyBackward{false};
std::atomic_bool g_keyLeft{false};
std::atomic_bool g_keyRight{false};
std::atomic_bool g_keyLift{false};
std::atomic_bool g_keyBrake{false};

std::mutex g_stateMutex;
std::set<byv::Cell> g_selectedCells;
std::unordered_map<std::string, byv::GluedBlock> g_selectedMeta;
byv::Body g_body;
std::vector<byv::GluedBlock> g_originalLaunchedBlocks;
std::deque<std::string> g_commandQueue;
std::string g_lastInspected;
std::chrono::steady_clock::time_point g_lastTickTime{};
std::chrono::steady_clock::time_point g_lastActionbarTime{};
std::string g_pendingActionbar;

std::string cellKey(byv::Cell c) {
    auto [x, y, z] = c;
    return std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z);
}

ModConfig copyConfig() {
    std::lock_guard lock(g_configMutex);
    return g_config;
}

void logInfo(std::string_view msg) {
    if (g_logger)
        g_logger->info("[BYV] {}", msg);
}

void logWarn(std::string_view msg) {
    if (g_logger)
        g_logger->warn("[BYV] {}", msg);
}

void appendInspectorLog(const std::string &line) {
    if (g_dataDir.empty())
        return;
    std::error_code ec;
    std::filesystem::create_directories(g_dataDir, ec);
    std::ofstream out(g_dataDir / "inspector.log", std::ios::app);
    if (out)
        out << line << '\n';
}

std::string sanitizeForActionbar(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        if (ch == '"' || ch == '\\' || ch == '\n' || ch == '\r')
            continue;
        out.push_back(ch);
    }
    if (out.size() > 90)
        out.resize(90);
    return out;
}

void queueActionbar(std::string_view text) {
    const auto cfg = copyConfig();
    if (!cfg.actionbarFeedback)
        return;
    std::lock_guard lock(g_stateMutex);
    g_pendingActionbar = sanitizeForActionbar(text);
}

#if defined(__aarch64__)

using ClientInstanceUpdateFn = bool (*)(void *, bool, bool);
using GetLocalPlayerFn = void *(*)(void *);
using GetRegionFn = void *(*)(void *);
using GetPacketSenderFn = void *(*)(void *);
using CreatePacketFn = std::shared_ptr<void> (*)(int);
using SendToServerFn = void (*)(void *, void *);
using RenderLevelFn = void (*)(void *, void *, void *);
using TessBeginFn = void (*)(void *, void *, int, int, int);
using TessColorFn = void (*)(void *, float, float, float, float);
using TessVertexFn = void (*)(void *, float, float, float);
using RenderMeshImmediatelyFn = void (*)(void *, void *, void *, char *);
using ItemUseOnFn = std::uint32_t (*)(void *, void *, const void *, std::uint8_t, const void *,
                                      std::uint32_t, const void *, bool);
using InteractFn = bool (*)(void *, void *, const void *, std::uint32_t);
using BlockSourceGetBlockFn = const void *(*)(void *, const mc::BlockPos &);
using BlockSourceIsSolidFn = bool (*)(void *, const mc::BlockPos &);
using ItemStackGetRawNameIdFn = std::string (*)(void *);
using ActorGetNameTagFn = const std::string &(*)(void *);
using DlopenFn = void *(*)(const char *, int);

struct ResolvedFns {
    std::uintptr_t clientUpdate = 0;
    std::uintptr_t clientVtableRef = 0;
    GetLocalPlayerFn getLocalPlayer = nullptr;
    GetRegionFn getRegion = nullptr;
    GetPacketSenderFn getPacketSender = nullptr;
    CreatePacketFn createPacket = nullptr;
    std::uintptr_t renderLevel = 0;
    TessBeginFn tessBegin = nullptr;
    TessColorFn tessColor = nullptr;
    TessVertexFn tessVertex = nullptr;
    RenderMeshImmediatelyFn renderMesh = nullptr;
    std::uintptr_t gameModeUseItemOn = 0;
    std::uintptr_t survivalModeUseItemOn = 0;
    std::uintptr_t gameModeInteract = 0;
    std::uintptr_t survivalModeInteract = 0;
    BlockSourceGetBlockFn getBlock = nullptr;
    BlockSourceIsSolidFn isSolid = nullptr;
    ItemStackGetRawNameIdFn itemRawName = nullptr;
    ActorGetNameTagFn actorNameTag = nullptr;
};

ResolvedFns g_fns;
std::atomic<void *> g_clientInstance{nullptr};

std::mutex g_hookMutex;
bool g_sigsResolved = false;
bool g_hooksInstalled = false;
thread_local bool g_inDlopenResolve = false;

DlopenFn g_dlopenOrig = nullptr;
pl::memory::HookHandle g_dlopenHook;
ClientInstanceUpdateFn g_clientUpdateOrig = nullptr;
ClientInstanceUpdateFn *g_clientUpdateSlot = nullptr;
RenderLevelFn g_renderLevelOrig = nullptr;
ItemUseOnFn g_gameModeUseItemOnOrig = nullptr;
ItemUseOnFn g_survivalModeUseItemOnOrig = nullptr;
InteractFn g_gameModeInteractOrig = nullptr;
InteractFn g_survivalModeInteractOrig = nullptr;

pl::memory::HookHandle g_renderLevelHook;
pl::memory::HookHandle g_gmUseItemOnHook;
pl::memory::HookHandle g_smUseItemOnHook;
pl::memory::HookHandle g_gmInteractHook;
pl::memory::HookHandle g_smInteractHook;

bool isTargetProcess() {
    int fd = open("/proc/self/cmdline", O_RDONLY);
    if (fd < 0)
        return true;
    char cmdline[256]{};
    const ssize_t n = read(fd, cmdline, sizeof(cmdline) - 1);
    close(fd);
    if (n <= 0)
        return true;
    const std::string_view proc(cmdline);
    return proc == "org.levimc.launcher" || proc == "org.levimc.launcher:minecraft" ||
           proc == "com.mojang.minecraftpe";
}

bool itemStackHasItem(const void *itemStack) {
    if (!itemStack || reinterpret_cast<std::uintptr_t>(itemStack) < 0x1000)
        return false;
    auto *counter = mc::field<void *const>(itemStack, mc::off::ItemStackBase_mItem);
    if (!counter || reinterpret_cast<std::uintptr_t>(counter) < 0x1000)
        return false;
    return *reinterpret_cast<void *const *>(counter) != nullptr;
}

std::string safeItemId(void *itemStack) {
    if (!g_fns.itemRawName || !itemStackHasItem(itemStack))
        return {};
    return g_fns.itemRawName(itemStack);
}

std::string safeBlockName(const void *block) {
    if (!block || reinterpret_cast<std::uintptr_t>(block) < 0x1000)
        return {};
    auto *type = mc::field<const std::byte *>(block, mc::off::Block_mBlockType);
    if (!type || reinterpret_cast<std::uintptr_t>(type) < 0x1000)
        return {};
    const std::byte *hashed = type + mc::off::BlockType_mNameInfo + mc::off::NameInfo_mFullName;
    const auto kind = mc::field<std::uint32_t>(hashed, mc::off::HashedString_mStringKind);
    if (kind == 0) {
        const auto &str = mc::field<std::string>(hashed, mc::off::HashedString_mString);
        return str;
    }
    if (kind == 1) {
        const auto sv = mc::field<std::string_view>(hashed, mc::off::HashedString_mString);
        return std::string(sv);
    }
    return {};
}

bool isAirBlockName(std::string_view name) {
    return name.empty() || name == "minecraft:air" || name == "air" ||
           name.ends_with(":air") || name == "minecraft:structure_void";
}

bool sendCommandPacket(void *client, const std::string &command) {
    if (!client || command.empty() || !g_fns.getPacketSender || !g_fns.createPacket ||
        !g_fns.getLocalPlayer)
        return false;
    if (!g_fns.getLocalPlayer(client))
        return false;
    auto packet = g_fns.createPacket(0x4D); // CommandRequestPacket
    if (!packet)
        return false;
    auto *payload = reinterpret_cast<std::byte *>(packet.get()) + mc::off::Packet_Size;
    mc::field<std::string>(payload, mc::off::CommandRequest_mCommand) = command;
    mc::field<std::uint8_t>(
        payload, mc::off::CommandRequest_mOrigin + mc::off::CommandOrigin_mType) = 0;

    void *sender = g_fns.getPacketSender(client);
    if (!sender)
        return false;
    auto *vtable = mc::field<SendToServerFn *>(sender, 0);
    if (!vtable || !vtable[mc::off::PacketSender_SendToServerSlot])
        return false;
    vtable[mc::off::PacketSender_SendToServerSlot](sender, packet.get());
    return true;
}

class ScopedShaderColor {
  public:
    explicit ScopedShaderColor(void *screenContext) {
        if (!screenContext)
            return;
        mHolder = mc::field<std::byte *>(screenContext, mc::off::ScreenContext_mColorHolder);
        if (!mHolder || reinterpret_cast<std::uintptr_t>(mHolder) < 0x1000) {
            mHolder = nullptr;
            return;
        }
        std::memcpy(mSaved.data(), mHolder, sizeof(mSaved));
        const std::array<float, 4> white{1.0f, 1.0f, 1.0f, 1.0f};
        std::memcpy(mHolder, white.data(), sizeof(white));
        mHolder[mc::off::ShaderColor_mDirty] = std::byte{1};
    }

    ~ScopedShaderColor() {
        if (!mHolder)
            return;
        std::memcpy(mHolder, mSaved.data(), sizeof(mSaved));
        mHolder[mc::off::ShaderColor_mDirty] = std::byte{1};
    }

    explicit operator bool() const { return mHolder != nullptr; }

  private:
    std::byte *mHolder = nullptr;
    std::array<float, 4> mSaved{};
};

void *selectionBoxMaterial(void *lrp) {
    if (!lrp)
        return nullptr;
    auto *mat = static_cast<std::byte *>(lrp) + mc::off::LevelRendererPlayer_mSelectionBoxMaterial;
    return mc::field<void *>(mat, 0) ? mat : nullptr;
}

struct LineSeg {
    byv::V a;
    byv::V b;
    byv::ColorRGBA color;
};

void pushBoxLines(std::vector<LineSeg> &out, byv::V center, byv::Q rot, float halfSize,
                  byv::ColorRGBA color, bool diagonals) {
    static const auto edges = byv::unitCubeEdges();
    for (const auto &e : edges) {
        const byv::V a = center + byv::rotate(rot, e[0] * (halfSize * 2.0f));
        const byv::V b = center + byv::rotate(rot, e[1] * (halfSize * 2.0f));
        out.push_back(LineSeg{a, b, color});
    }
    if (diagonals) {
        const byv::ColorRGBA inner{color.r * 0.72f, color.g * 0.72f, color.b * 0.72f, 0.85f};
        const float s = halfSize;
        const std::array<std::array<byv::V, 2>, 6> diag{{
            {{{-s, -s, -s}, {s, s, -s}}},
            {{{-s, -s, s}, {s, s, s}}},
            {{{-s, -s, -s}, {-s, s, s}}},
            {{{s, -s, -s}, {s, s, s}}},
            {{{-s, s, -s}, {s, s, s}}},
            {{{-s, -s, -s}, {s, -s, s}}},
        }};
        for (const auto &d : diag) {
            out.push_back(LineSeg{center + byv::rotate(rot, d[0]),
                                  center + byv::rotate(rot, d[1]), inner});
        }
    }
}

void flushLines(void *screenContext, void *tess, void *mat, float camX, float camY, float camZ,
                const std::vector<LineSeg> &lines) {
    if (lines.empty())
        return;
    constexpr std::size_t maxPerBatch = 1024;
    for (std::size_t start = 0; start < lines.size(); start += maxPerBatch) {
        const std::size_t count = std::min(maxPerBatch, lines.size() - start);
        g_fns.tessBegin(tess, nullptr, 4, static_cast<int>(count * 2), 0);
        for (std::size_t i = 0; i < count; ++i) {
            const auto &seg = lines[start + i];
            g_fns.tessColor(tess, seg.color.r, seg.color.g, seg.color.b, seg.color.a);
            g_fns.tessVertex(tess, seg.a.x - camX, seg.a.y - camY, seg.a.z - camZ);
            g_fns.tessVertex(tess, seg.b.x - camX, seg.b.y - camY, seg.b.z - camZ);
        }
        alignas(8) char renderData[mc::off::RenderMeshDataSize]{};
        g_fns.renderMesh(screenContext, tess, mat, renderData);
    }
}

void renderLevelDetour(void *levelRenderer, void *screenContext, void *view) {
    if (g_renderLevelOrig)
        g_renderLevelOrig(levelRenderer, screenContext, view);

    if (!g_enabled.load(std::memory_order_acquire))
        return;
    if (!levelRenderer || !screenContext || !g_fns.tessBegin || !g_fns.tessColor ||
        !g_fns.tessVertex || !g_fns.renderMesh)
        return;

    const auto cfg = copyConfig();
    if (!cfg.enabled)
        return;

    auto *tess = mc::field<void *>(screenContext, mc::off::ScreenContext_mTessellator);
    auto *lrp = mc::field<void *>(levelRenderer, mc::off::LevelRenderer_mLevelRendererPlayer);
    if (!tess || !lrp || reinterpret_cast<std::uintptr_t>(tess) < 0x1000 ||
        reinterpret_cast<std::uintptr_t>(lrp) < 0x1000)
        return;

    auto *mat = selectionBoxMaterial(lrp);
    if (!mat)
        return;

    const float camX = mc::field<float>(lrp, mc::off::LevelRendererPlayer_mCamPos);
    const float camY = mc::field<float>(lrp, mc::off::LevelRendererPlayer_mCamPos + 4);
    const float camZ = mc::field<float>(lrp, mc::off::LevelRendererPlayer_mCamPos + 8);

    std::vector<LineSeg> lines;
    {
        std::lock_guard lock(g_stateMutex);
        if (g_launched.load(std::memory_order_relaxed)) {
            lines.reserve(g_body.blocks.size() * 18 + 8);
            for (const auto &b : g_body.blocks) {
                const byv::V worldCenter = g_body.pos + byv::rotate(g_body.rot, b.localOffset);
                pushBoxLines(lines, worldCenter, g_body.rot, 0.5f, b.color, cfg.drawSolidFaces);
            }
            // Forward heading indicator arrow from center of mass.
            const byv::V fwd = g_body.forward();
            const byv::V tip = g_body.pos + fwd * 2.2f;
            const byv::V right = g_body.right() * 0.45f;
            const byv::ColorRGBA arrow{1.0f, 0.95f, 0.15f, 1.0f};
            lines.push_back(LineSeg{g_body.pos, tip, arrow});
            lines.push_back(LineSeg{tip, tip - fwd * 0.5f + right, arrow});
            lines.push_back(LineSeg{tip, tip - fwd * 0.5f - right, arrow});
        } else if (!g_selectedCells.empty()) {
            lines.reserve(g_selectedCells.size() * 12);
            const byv::Q identity{};
            for (const auto &cell : g_selectedCells) {
                auto [x, y, z] = cell;
                byv::ColorRGBA col{0.18f, 0.95f, 0.65f, 1.0f};
                if (auto it = g_selectedMeta.find(cellKey(cell)); it != g_selectedMeta.end()) {
                    if (it->second.isSeat)
                        col = {1.0f, 0.64f, 0.10f, 1.0f};
                    else if (it->second.isWheel)
                        col = {1.0f, 0.30f, 0.30f, 1.0f};
                }
                pushBoxLines(lines, {x + 0.5f, y + 0.5f, z + 0.5f}, identity, 0.506f, col, false);
            }
        }
    }

    if (lines.empty())
        return;

    ScopedShaderColor shaderColor(screenContext);
    if (!shaderColor)
        return;

    flushLines(screenContext, tess, mat, camX, camY, camZ, lines);
}

void collectGlueAt(void *region, mc::BlockPos startPos, const ModConfig &cfg) {
    if (!region || !g_fns.getBlock)
        return;

    const int minY = mc::field<std::int16_t>(region, mc::off::BlockSource_mMinHeight);
    const int maxY = mc::field<std::int16_t>(region, mc::off::BlockSource_mMaxHeight);
    const int maxCount = std::clamp(cfg.maxBlocks, 1, 512);

    auto readName = [&](int x, int y, int z) -> std::string {
        if (y < minY || y >= maxY)
            return {};
        const mc::BlockPos pos{x, y, z};
        const void *blk = g_fns.getBlock(region, pos);
        return safeBlockName(blk);
    };

    const std::string startName = readName(startPos.x, startPos.y, startPos.z);
    if (isAirBlockName(startName))
        return;

    std::size_t total = 0;
    std::size_t added = 0;
    {
        std::lock_guard lock(g_stateMutex);
        if (g_launched.load(std::memory_order_relaxed)) {
            queueActionbar("Park vehicle first before gluing");
            return;
        }

        if (!cfg.floodFillGlue) {
            const byv::Cell cell{startPos.x, startPos.y, startPos.z};
            if (g_selectedCells.count(cell)) {
                g_selectedCells.erase(cell);
                g_selectedMeta.erase(cellKey(cell));
            } else if (static_cast<int>(g_selectedCells.size()) < maxCount) {
                g_selectedCells.insert(cell);
                byv::GluedBlock meta;
                meta.worldCell = cell;
                meta.blockName = startName;
                meta.color = byv::colorForBlockName(startName);
                meta.isSeat = !cfg.seatBlockId.empty() && startName == cfg.seatBlockId;
                meta.isWheel = !cfg.wheelBlockId.empty() && startName == cfg.wheelBlockId;
                g_selectedMeta[cellKey(cell)] = std::move(meta);
                added = 1;
            }
            total = g_selectedCells.size();
        } else {
            // Bounded BFS flood-fill starting from tapped block.
            std::deque<byv::Cell> queue;
            std::set<byv::Cell> visited;
            const byv::Cell startCell{startPos.x, startPos.y, startPos.z};
            queue.push_back(startCell);
            visited.insert(startCell);

            const int dirs[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                                    {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            while (!queue.empty() && static_cast<int>(g_selectedCells.size()) < maxCount) {
                const byv::Cell cur = queue.front();
                queue.pop_front();
                auto [cx, cy, cz] = cur;
                // Avoid grabbing the entire terrain floor far away from tap point.
                if (std::abs(cx - startPos.x) > 10 || std::abs(cy - startPos.y) > 8 ||
                    std::abs(cz - startPos.z) > 10)
                    continue;

                const std::string name = readName(cx, cy, cz);
                if (isAirBlockName(name))
                    continue;

                if (g_selectedCells.insert(cur).second) {
                    byv::GluedBlock meta;
                    meta.worldCell = cur;
                    meta.blockName = name;
                    meta.color = byv::colorForBlockName(name);
                    meta.isSeat = !cfg.seatBlockId.empty() && name == cfg.seatBlockId;
                    meta.isWheel = !cfg.wheelBlockId.empty() && name == cfg.wheelBlockId;
                    g_selectedMeta[cellKey(cur)] = std::move(meta);
                    ++added;
                }

                for (const auto &d : dirs) {
                    const byv::Cell next{cx + d[0], cy + d[1], cz + d[2]};
                    if (visited.insert(next).second)
                        queue.push_back(next);
                }
            }
            total = g_selectedCells.size();
        }
    }

    g_gluedCount.store(total, std::memory_order_release);
    const std::string msg =
        "Glued +" + std::to_string(added) + " (total " + std::to_string(total) + " blocks)";
    logInfo(msg);
    queueActionbar(msg);
}

void handleUseItemOn(void *item, const void *position, bool firstEvent) {
    if (!firstEvent || !g_enabled.load(std::memory_order_acquire) || !position)
        return;

    const auto cfg = copyConfig();
    if (!cfg.enabled)
        return;

    void *client = g_clientInstance.load(std::memory_order_acquire);
    if (!client || !g_fns.getRegion)
        return;
    void *region = g_fns.getRegion(client);
    if (!region)
        return;

    const auto &pos = *reinterpret_cast<const mc::BlockPos *>(position);
    const std::string itemId = safeItemId(item);
    const std::string blockId =
        g_fns.getBlock ? safeBlockName(g_fns.getBlock(region, pos)) : std::string{};

    if (cfg.inspectorMode) {
        const std::string summary =
            "item=" + (itemId.empty() ? "<hand>" : itemId) + " block=" +
            (blockId.empty() ? "<unknown>" : blockId) + " @" + std::to_string(pos.x) + "," +
            std::to_string(pos.y) + "," + std::to_string(pos.z);
        {
            std::lock_guard lock(g_stateMutex);
            g_lastInspected = summary;
        }
        logInfo("INSPECT " + summary);
        appendInspectorLog("USE_ITEM_ON " + summary);
        queueActionbar("ID: " + (itemId.empty() ? blockId : itemId));
    }

    if (!cfg.glueMode)
        return;

    if (!cfg.glueItemId.empty() && itemId != cfg.glueItemId)
        return;

    collectGlueAt(region, pos, cfg);
}

std::uint32_t gmUseItemOnDetour(void *gm, void *item, const void *position, std::uint8_t face,
                                const void *hit, std::uint32_t mode, const void *block,
                                bool firstEvent) {
    handleUseItemOn(item, position, firstEvent);
    return g_gameModeUseItemOnOrig
               ? g_gameModeUseItemOnOrig(gm, item, position, face, hit, mode, block, firstEvent)
               : 0;
}

std::uint32_t smUseItemOnDetour(void *gm, void *item, const void *position, std::uint8_t face,
                                const void *hit, std::uint32_t mode, const void *block,
                                bool firstEvent) {
    handleUseItemOn(item, position, firstEvent);
    return g_survivalModeUseItemOnOrig
               ? g_survivalModeUseItemOnOrig(gm, item, position, face, hit, mode, block, firstEvent)
               : 0;
}

void handleInteract(void *target) {
    if (!target || !g_enabled.load(std::memory_order_acquire))
        return;
    const auto cfg = copyConfig();
    if (!cfg.enabled || !cfg.inspectorMode || !g_fns.actorNameTag)
        return;
    const std::string tag = g_fns.actorNameTag(target);
    const std::string summary = "entity_tag=" + (tag.empty() ? "<empty>" : tag);
    {
        std::lock_guard lock(g_stateMutex);
        g_lastInspected = summary;
    }
    logInfo("INSPECT " + summary);
    appendInspectorLog("INTERACT " + summary);
    queueActionbar("Entity: " + (tag.empty() ? "<no tag>" : tag));
}

bool gmInteractDetour(void *gm, void *target, const void *loc, std::uint32_t mode) {
    handleInteract(target);
    return g_gameModeInteractOrig ? g_gameModeInteractOrig(gm, target, loc, mode) : false;
}

bool smInteractDetour(void *gm, void *target, const void *loc, std::uint32_t mode) {
    handleInteract(target);
    return g_survivalModeInteractOrig ? g_survivalModeInteractOrig(gm, target, loc, mode) : false;
}

bool clientUpdateDetour(void *clientInstance, bool a, bool b) {
    if (clientInstance)
        g_clientInstance.store(clientInstance, std::memory_order_release);

    const bool res =
        g_clientUpdateOrig ? g_clientUpdateOrig(clientInstance, a, b) : false;

    if (!g_enabled.load(std::memory_order_acquire) || !clientInstance)
        return res;

    const auto cfg = copyConfig();
    if (!cfg.enabled)
        return res;

    const auto now = std::chrono::steady_clock::now();
    float dt = 0.016f;
    std::string actionbarToSend;
    std::vector<std::string> cmdsToSend;

    {
        std::lock_guard lock(g_stateMutex);
        if (g_lastTickTime.time_since_epoch().count() != 0) {
            dt = std::chrono::duration<float>(now - g_lastTickTime).count();
        }
        g_lastTickTime = now;
        dt = std::clamp(dt, 0.001f, 0.05f);

        // Step active contraption physics against real world BlockSource.
        if (g_launched.load(std::memory_order_relaxed) && !g_body.blocks.empty()) {
            byv::PhysicsParams params;
            params.gravity = cfg.gravity;
            params.driveForce = cfg.driveForce;
            params.turnSpeed = cfg.turnSpeed;
            params.jumpImpulse = cfg.jumpImpulse;
            params.fallbackGroundY = g_body.pos.y + g_body.lowestLocalY;

            byv::ControlInput input;
            if (g_keyForward.load(std::memory_order_relaxed))
                input.throttle += 1.0f;
            if (g_keyBackward.load(std::memory_order_relaxed))
                input.throttle -= 1.0f;
            if (g_keyRight.load(std::memory_order_relaxed))
                input.steer += 1.0f;
            if (g_keyLeft.load(std::memory_order_relaxed))
                input.steer -= 1.0f;
            input.lift = g_keyLift.load(std::memory_order_relaxed);
            input.brake = g_keyBrake.load(std::memory_order_relaxed);

            void *region = g_fns.getRegion ? g_fns.getRegion(clientInstance) : nullptr;
            byv::SolidQuery solidQuery;
            if (region && g_fns.isSolid) {
                const int minY = mc::field<std::int16_t>(region, mc::off::BlockSource_mMinHeight);
                const int maxY = mc::field<std::int16_t>(region, mc::off::BlockSource_mMaxHeight);
                solidQuery = [region, minY, maxY](int x, int y, int z) -> bool {
                    if (y < minY || y >= maxY)
                        return false;
                    return g_fns.isSolid(region, mc::BlockPos{x, y, z});
                };
            }
            g_body.step(dt, params, solidQuery, input);
        }

        // Drain a small batch of queued /setblock commands per frame to avoid packet spikes.
        int sent = 0;
        while (!g_commandQueue.empty() && sent < 6) {
            cmdsToSend.push_back(std::move(g_commandQueue.front()));
            g_commandQueue.pop_front();
            ++sent;
        }

        if (!g_pendingActionbar.empty() &&
            (g_lastActionbarTime.time_since_epoch().count() == 0 ||
             now - g_lastActionbarTime > std::chrono::milliseconds(150))) {
            actionbarToSend = std::move(g_pendingActionbar);
            g_pendingActionbar.clear();
            g_lastActionbarTime = now;
        }
    }

    for (const auto &cmd : cmdsToSend)
        sendCommandPacket(clientInstance, cmd);

    if (!actionbarToSend.empty()) {
        sendCommandPacket(clientInstance, "title @s actionbar " + actionbarToSend);
    }

    return res;
}

bool replaceVtableSlot(ClientInstanceUpdateFn *slot, ClientInstanceUpdateFn expected,
                       ClientInstanceUpdateFn replacement) {
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0)
        return false;
    const auto addr = reinterpret_cast<std::uintptr_t>(slot);
    const auto page = addr - addr % static_cast<std::uintptr_t>(pageSize);
    auto *mapping = reinterpret_cast<void *>(page);
    if (mprotect(mapping, pageSize, PROT_READ | PROT_WRITE) != 0)
        return false;
    const bool ok = __atomic_compare_exchange_n(slot, &expected, replacement, false,
                                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    if (mprotect(mapping, pageSize, PROT_READ) == 0)
        return ok;
    if (ok) {
        __atomic_compare_exchange_n(slot, &replacement, expected, false, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE);
    }
    mprotect(mapping, pageSize, PROT_READ);
    return false;
}

bool installClientUpdateVtableHook() {
    if (g_clientUpdateSlot)
        return true;
    const std::uintptr_t vtable = mc::resolveArm64AdrpAdd(g_fns.clientVtableRef);
    if (!vtable || !g_fns.clientUpdate)
        return false;
    const std::uintptr_t slotAddr =
        vtable + mc::off::ClientInstance_UpdateSlot * sizeof(ClientInstanceUpdateFn);

    Dl_info game{};
    if (!dladdr(reinterpret_cast<const void *>(g_fns.clientUpdate), &game))
        return false;

    std::array<std::uintptr_t, 2> binding{reinterpret_cast<std::uintptr_t>(game.dli_fbase),
                                          slotAddr};
    const bool inRelro = dl_iterate_phdr(
                             [](dl_phdr_info *info, std::size_t, void *data) {
                                 const auto &[base, slot] =
                                     *static_cast<const std::array<std::uintptr_t, 2> *>(data);
                                 if (info->dlpi_addr != base)
                                     return 0;
                                 for (std::size_t i = 0; i < info->dlpi_phnum; ++i) {
                                     const auto &h = info->dlpi_phdr[i];
                                     const auto start = base + h.p_vaddr;
                                     if (h.p_type == PT_GNU_RELRO &&
                                         h.p_memsz >= sizeof(ClientInstanceUpdateFn) &&
                                         slot >= start &&
                                         slot - start <= h.p_memsz - sizeof(ClientInstanceUpdateFn))
                                         return 1;
                                 }
                                 return 0;
                             },
                             &binding) != 0;
    if (!inRelro || slotAddr % alignof(ClientInstanceUpdateFn))
        return false;

    auto *slot = reinterpret_cast<ClientInstanceUpdateFn *>(slotAddr);
    g_clientUpdateOrig = reinterpret_cast<ClientInstanceUpdateFn>(g_fns.clientUpdate);
    if (!replaceVtableSlot(slot, g_clientUpdateOrig, clientUpdateDetour))
        return false;
    g_clientUpdateSlot = slot;
    return true;
}

bool resolveAll2671Signatures() {
    if (g_sigsResolved)
        return true;

    const std::vector<std::string> patterns{
        std::string(mc::sig::ClientInstanceUpdate.bytes),
        std::string(mc::sig::ClientInstanceVtableAddress.bytes),
        std::string(mc::sig::ClientInstanceGetLocalPlayer.bytes),
        std::string(mc::sig::ClientInstanceGetRegion.bytes),
        std::string(mc::sig::ClientInstanceGetPacketSender.bytes),
        std::string(mc::sig::MinecraftPacketsCreatePacket.bytes),
        std::string(mc::sig::RenderLevel.bytes),
        std::string(mc::sig::TessellatorBegin.bytes),
        std::string(mc::sig::TessellatorColor.bytes),
        std::string(mc::sig::TessellatorVertex.bytes),
        std::string(mc::sig::MeshHelpersRenderMeshImmediately2.bytes),
        std::string(mc::sig::GameModeUseItemOn.bytes),
        std::string(mc::sig::SurvivalModeUseItemOn.bytes),
        std::string(mc::sig::GameModeInteract.bytes),
        std::string(mc::sig::SurvivalModeInteract.bytes),
        std::string(mc::sig::BlockSourceGetBlock.bytes),
        std::string(mc::sig::BlockSourceIsSolidBlockingBlock.bytes),
        std::string(mc::sig::ItemStackBaseGetRawNameId.bytes),
        std::string(mc::sig::ActorGetNameTag.bytes),
    };

    const auto map = pl::memory::resolveSignatures(patterns, "libminecraftpe.so");
    auto get = [&](mc::Pattern p) -> std::uintptr_t {
        auto it = map.find(std::string(p.bytes));
        if (it == map.end() || it->second == 0)
            return 0;
        return static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(it->second) + p.adjustment);
    };

    g_fns.clientUpdate = get(mc::sig::ClientInstanceUpdate);
    g_fns.clientVtableRef = get(mc::sig::ClientInstanceVtableAddress);
    g_fns.getLocalPlayer = reinterpret_cast<GetLocalPlayerFn>(get(mc::sig::ClientInstanceGetLocalPlayer));
    g_fns.getRegion = reinterpret_cast<GetRegionFn>(get(mc::sig::ClientInstanceGetRegion));
    g_fns.getPacketSender = reinterpret_cast<GetPacketSenderFn>(get(mc::sig::ClientInstanceGetPacketSender));
    g_fns.createPacket = reinterpret_cast<CreatePacketFn>(get(mc::sig::MinecraftPacketsCreatePacket));
    g_fns.renderLevel = get(mc::sig::RenderLevel);
    g_fns.tessBegin = reinterpret_cast<TessBeginFn>(get(mc::sig::TessellatorBegin));
    g_fns.tessColor = reinterpret_cast<TessColorFn>(get(mc::sig::TessellatorColor));
    g_fns.tessVertex = reinterpret_cast<TessVertexFn>(get(mc::sig::TessellatorVertex));
    g_fns.renderMesh = reinterpret_cast<RenderMeshImmediatelyFn>(get(mc::sig::MeshHelpersRenderMeshImmediately2));
    g_fns.gameModeUseItemOn = get(mc::sig::GameModeUseItemOn);
    g_fns.survivalModeUseItemOn = get(mc::sig::SurvivalModeUseItemOn);
    g_fns.gameModeInteract = get(mc::sig::GameModeInteract);
    g_fns.survivalModeInteract = get(mc::sig::SurvivalModeInteract);
    g_fns.getBlock = reinterpret_cast<BlockSourceGetBlockFn>(get(mc::sig::BlockSourceGetBlock));
    g_fns.isSolid = reinterpret_cast<BlockSourceIsSolidFn>(get(mc::sig::BlockSourceIsSolidBlockingBlock));
    g_fns.itemRawName = reinterpret_cast<ItemStackGetRawNameIdFn>(get(mc::sig::ItemStackBaseGetRawNameId));
    g_fns.actorNameTag = reinterpret_cast<ActorGetNameTagFn>(get(mc::sig::ActorGetNameTag));

    int found = 0;
    for (const auto &p : patterns) {
        if (auto it = map.find(p); it != map.end() && it->second != 0)
            ++found;
    }
    logInfo("Resolved " + std::to_string(found) + "/" + std::to_string(patterns.size()) +
            " Minecraft 26.71 signatures");
    g_sigsResolved = (found > 0);
    return g_sigsResolved;
}

void installGameHooksIfReady() {
    std::lock_guard lock(g_hookMutex);
    if (g_hooksInstalled)
        return;

    void *handle = dlopen("libminecraftpe.so", RTLD_NOLOAD);
    if (!handle)
        return;

    if (!resolveAll2671Signatures())
        return;

    bool okUpdate = installClientUpdateVtableHook();
    if (!okUpdate)
        logWarn("ClientInstance::update RELRO hook not installed");

    if (g_fns.renderLevel) {
        g_renderLevelHook = pl::memory::HookHandle(
            reinterpret_cast<void *>(g_fns.renderLevel), reinterpret_cast<void *>(renderLevelDetour),
            reinterpret_cast<void **>(&g_renderLevelOrig));
    }
    if (g_fns.gameModeUseItemOn) {
        g_gmUseItemOnHook = pl::memory::HookHandle(
            reinterpret_cast<void *>(g_fns.gameModeUseItemOn),
            reinterpret_cast<void *>(gmUseItemOnDetour),
            reinterpret_cast<void **>(&g_gameModeUseItemOnOrig));
    }
    if (g_fns.survivalModeUseItemOn) {
        g_smUseItemOnHook = pl::memory::HookHandle(
            reinterpret_cast<void *>(g_fns.survivalModeUseItemOn),
            reinterpret_cast<void *>(smUseItemOnDetour),
            reinterpret_cast<void **>(&g_survivalModeUseItemOnOrig));
    }
    if (g_fns.gameModeInteract) {
        g_gmInteractHook = pl::memory::HookHandle(
            reinterpret_cast<void *>(g_fns.gameModeInteract),
            reinterpret_cast<void *>(gmInteractDetour),
            reinterpret_cast<void **>(&g_gameModeInteractOrig));
    }
    if (g_fns.survivalModeInteract) {
        g_smInteractHook = pl::memory::HookHandle(
            reinterpret_cast<void *>(g_fns.survivalModeInteract),
            reinterpret_cast<void *>(smInteractDetour),
            reinterpret_cast<void **>(&g_survivalModeInteractOrig));
    }

    g_hooksInstalled = true;
    const std::string summary =
        "Hooks active (update=" + std::to_string(okUpdate) +
        " render=" + std::to_string(g_renderLevelHook.installed()) +
        " useItemOn=" + std::to_string(g_gmUseItemOnHook.installed() || g_smUseItemOnHook.installed()) +
        " interact=" + std::to_string(g_gmInteractHook.installed() || g_smInteractHook.installed()) + ")";
    logInfo(summary);
    if (!g_dataDir.empty()) {
        std::ofstream status(g_dataDir / "status.txt", std::ios::app);
        if (status)
            status << "hooks=" << summary << "\n";
    }
}

void *dlopenDetour(const char *filename, int flags) {
    void *result = g_dlopenOrig ? g_dlopenOrig(filename, flags) : nullptr;
    if (result && filename && !(flags & RTLD_NOLOAD) && !g_inDlopenResolve &&
        std::strstr(filename, "libminecraftpe.so")) {
        g_inDlopenResolve = true;
        installGameHooksIfReady();
        g_inDlopenResolve = false;
    }
    return result;
}

#endif // defined(__aarch64__)

} // namespace

GameBridge &GameBridge::instance() {
    static GameBridge bridge;
    return bridge;
}

void GameBridge::configure(const ModConfig &config, const std::filesystem::path &dataDir,
                           pl::log::Logger *logger) {
    std::lock_guard lock(g_configMutex);
    g_config = config;
    g_dataDir = dataDir;
    g_logger = logger;
}

void GameBridge::updateConfig(const ModConfig &config) {
    std::lock_guard lock(g_configMutex);
    g_config = config;
}

bool GameBridge::install() {
    g_enabled.store(true, std::memory_order_release);
#if defined(__aarch64__)
    if (!isTargetProcess()) {
        logInfo("Skipping hooks in non-Minecraft process");
        return true;
    }
    installGameHooksIfReady();
    if (!g_hooksInstalled) {
        void *dlSym = dlsym(RTLD_DEFAULT, "dlopen");
        if (dlSym) {
            g_dlopenHook = pl::memory::HookHandle(dlSym, reinterpret_cast<void *>(dlopenDetour),
                                                  reinterpret_cast<void **>(&g_dlopenOrig));
            logInfo("Waiting for libminecraftpe.so via dlopen hook...");
        }
    }
#else
    logWarn("armeabi-v7a build: ARM64 26.71 hooks disabled on 32-bit ABI");
#endif
    return true;
}

void GameBridge::uninstall() {
    g_enabled.store(false, std::memory_order_release);
#if defined(__aarch64__)
    std::lock_guard lock(g_hookMutex);
    if (g_clientUpdateSlot) {
        replaceVtableSlot(g_clientUpdateSlot, clientUpdateDetour, g_clientUpdateOrig);
        g_clientUpdateSlot = nullptr;
    }
    g_renderLevelHook.reset();
    g_gmUseItemOnHook.reset();
    g_smUseItemOnHook.reset();
    g_gmInteractHook.reset();
    g_smInteractHook.reset();
    g_dlopenHook.reset();
    g_hooksInstalled = false;
#endif
}

void GameBridge::toggleGlueMode() {
    bool nowOn = false;
    {
        std::lock_guard lock(g_configMutex);
        g_config.glueMode = !g_config.glueMode;
        nowOn = g_config.glueMode;
    }
    const std::string msg = nowOn ? "Glue Mode: ON (tap blocks)" : "Glue Mode: OFF";
    logInfo(msg);
    queueActionbar(msg);
}

void GameBridge::toggleInspectorMode() {
    bool nowOn = false;
    {
        std::lock_guard lock(g_configMutex);
        g_config.inspectorMode = !g_config.inspectorMode;
        nowOn = g_config.inspectorMode;
    }
    const std::string msg = nowOn ? "ID Inspector: ON (tap item/block/entity)" : "ID Inspector: OFF";
    logInfo(msg);
    queueActionbar(msg);
}

void GameBridge::launchOrPark() {
    const auto cfg = copyConfig();
    std::string msg;

    {
        std::lock_guard lock(g_stateMutex);
        if (!g_launched.load(std::memory_order_relaxed)) {
            if (g_selectedCells.empty()) {
                msg = "Glue some blocks first!";
            } else {
                std::vector<byv::GluedBlock> blocks;
                blocks.reserve(g_selectedCells.size());
                for (const auto &cell : g_selectedCells) {
                    if (auto it = g_selectedMeta.find(cellKey(cell)); it != g_selectedMeta.end())
                        blocks.push_back(it->second);
                }

                byv::V initialFwd{0.0f, 0.0f, 1.0f};
#if defined(__aarch64__)
                void *client = g_clientInstance.load(std::memory_order_acquire);
                if (client && g_fns.getLocalPlayer) {
                    void *player = g_fns.getLocalPlayer(client);
                    if (player) {
                        void *rotComp = mc::field<void *>(player, mc::off::Actor_mActorRotationComponent);
                        if (rotComp) {
                            const float yawDeg = mc::field<float>(rotComp, 4);
                            const float yawRad = yawDeg * 0.01745329252f;
                            initialFwd = {-std::sin(yawRad), 0.0f, std::cos(yawRad)};
                        }
                    }
                }
#endif
                g_originalLaunchedBlocks = blocks;
                g_body = byv::Body(blocks, initialFwd);
                g_launched.store(true, std::memory_order_release);

                if (cfg.replaceWorldBlocks) {
                    for (const auto &b : blocks) {
                        auto [x, y, z] = b.worldCell;
                        g_commandQueue.push_back("setblock " + std::to_string(x) + " " +
                                                 std::to_string(y) + " " + std::to_string(z) +
                                                 " air");
                    }
                }

                msg = "LAUNCHED " + std::to_string(blocks.size()) + " moving blocks!";
            }
        } else {
            const auto parked = g_body.computeParkedBlocks();
            if (cfg.replaceWorldBlocks) {
                for (const auto &p : parked) {
                    if (p.blockName.empty())
                        continue;
                    auto [x, y, z] = p.cell;
                    g_commandQueue.push_back("setblock " + std::to_string(x) + " " +
                                             std::to_string(y) + " " + std::to_string(z) + " " +
                                             p.blockName);
                }
            }
            g_launched.store(false, std::memory_order_release);
            g_body = {};
            g_originalLaunchedBlocks.clear();
            msg = "PARKED (" + std::to_string(parked.size()) + " blocks)";
        }
    }

    logInfo(msg);
    queueActionbar(msg);
}

void GameBridge::clearAll() {
    {
        std::lock_guard lock(g_stateMutex);
        g_launched.store(false, std::memory_order_release);
        g_selectedCells.clear();
        g_selectedMeta.clear();
        g_originalLaunchedBlocks.clear();
        g_commandQueue.clear();
        g_body = {};
    }
    g_gluedCount.store(0, std::memory_order_release);
    logInfo("Cleared selection & contraption");
    queueActionbar("BYV Cleared");
}

void GameBridge::setDriveKey(DriveKey key, bool pressed) {
    switch (key) {
    case DriveKey::Forward:
        g_keyForward.store(pressed, std::memory_order_relaxed);
        break;
    case DriveKey::Backward:
        g_keyBackward.store(pressed, std::memory_order_relaxed);
        break;
    case DriveKey::Left:
        g_keyLeft.store(pressed, std::memory_order_relaxed);
        break;
    case DriveKey::Right:
        g_keyRight.store(pressed, std::memory_order_relaxed);
        break;
    case DriveKey::Lift:
        g_keyLift.store(pressed, std::memory_order_relaxed);
        break;
    case DriveKey::Brake:
        g_keyBrake.store(pressed, std::memory_order_relaxed);
        break;
    }
}

bool GameBridge::isActive() const noexcept {
#if defined(__aarch64__)
    return g_hooksInstalled;
#else
    return false;
#endif
}

bool GameBridge::isLaunched() const noexcept {
    return g_launched.load(std::memory_order_acquire);
}

std::size_t GameBridge::gluedCount() const noexcept {
    return g_gluedCount.load(std::memory_order_acquire);
}

std::string GameBridge::lastInspectedSummary() const {
    std::lock_guard lock(g_stateMutex);
    return g_lastInspected;
}

} // namespace byv_native
