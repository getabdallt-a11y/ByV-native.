#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace byv_native::mc {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct BlockPos {
    int x = 0;
    int y = 0;
    int z = 0;
};

struct Pattern {
    std::string_view bytes;
    std::ptrdiff_t adjustment = 0;
};

// Verified ARM64 patterns for Minecraft Bedrock 26.71 (from MIT-licensed QYCottage/BedrockTools).
namespace sig {
inline constexpr Pattern ClientInstanceUpdate{
    "59 D0 3B D5 ? ? ? 52 F5 03 02 2A 28 17 40 F9 F4 03 01 2A F3 03 00 AA", -36};
inline constexpr Pattern ClientInstanceVtableAddress{
    "? ? ? ? ? ? ? 91 FC 03 13 AA ? ? ? 91 ? ? ? 91 68 02 00 F9 69 AA 01 A9 ? ? ? 91 ? ? ? 91 69 2A 06 A9"};
inline constexpr Pattern ClientInstanceGetLocalPlayer{
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? C0 03 5F D6 C0 03 5F D6 ? ? ? A9 ? ? ? F9"};
inline constexpr Pattern ClientInstanceGetRegion{
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? B4 ? ? ? F9"};
inline constexpr Pattern ClientInstanceGetPacketSender{
    "? ? ? F9 C0 03 5F D6 ? ? ? F9 ? ? ? F9 ? ? ? F9 20 00 1F D6 ? ? ? F9 ? ? ? F9 ? ? ? F9 20 00 1F D6 ? ? ? A9 ? ? ? F9"};
inline constexpr Pattern MinecraftPacketsCreatePacket{
    "? ? ? 71 ? ? ? 54 E9 03 00 2A ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 78 6B 09 0C 8B"};
inline constexpr Pattern RenderLevel{
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F3 03 00 AA"};
inline constexpr Pattern TessellatorBegin{
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? 39 ? ? ? 39 08 01 09 2A"};
inline constexpr Pattern TessellatorColor{
    "? ? ? 52 ? ? ? 39 04 01 27 1E 00 08 24 1E 21 08 24 1E 42 08 24 1E 63 08 24 1E 08 00 38 1E"};
inline constexpr Pattern TessellatorVertex{
    "? ? ? A9 FD 43 01 91 5B D0 3B D5 68 17 40 F9 E8 17 00 F9 08 90 42 B9 09 94 42 B9 1F 01 09 6B", -32};
inline constexpr Pattern MeshHelpersRenderMeshImmediately2{
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 57 D0 3B D5 F6 03 00 AA E0 03 01 AA ? ? ? F9 F4 03 03 AA F5 03 02 AA"};
inline constexpr Pattern GameModeUseItemOn{
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 ? ? ? B9 F4 03 00 AA"};
inline constexpr Pattern SurvivalModeUseItemOn{
    "? ? ? 39 ? ? ? 34 ? ? ? ? ? ? ? 39 ? ? ? 34 ? ? ? A9 FD 03 00 91 E1 03 1F 2A ? ? ? ? E0 03 1F 2A ? ? ? A8 C0 03 5F D6 ? ? ? 12 ? ? ? ?"};
inline constexpr Pattern GameModeInteract{
    "? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 58 D0 3B D5 F4 03 00 AA ? ? ? 52 ? ? ? F9"};
inline constexpr Pattern SurvivalModeInteract{
    "? ? ? 39 ? ? ? 34 ? ? ? ? ? ? ? 39 ? ? ? 34 E0 03 1F 2A C0 03 5F D6 ? ? ? ? ? ? ? 39 ? ? ? 34 ? ? ? ? ? ? ? 39 ? ? ? 34 E0 03 1F 2A"};
inline constexpr Pattern BlockSourceGetBlock{
    "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 ? ? ? F9 ? ? ? F9 ? ? ? B9 ? ? ? 79 1F 01 09 6B ? ? ? 54 ? ? ? 79 F3 03 00 AA 1F 01 09 6B ? ? ? 54 E0 03 00 91 F4 03 01 AA ? ? ? ?"};
inline constexpr Pattern BlockSourceIsSolidBlockingBlock{
    "? ? ? F9 ? ? ? B9 ? ? ? 29 ? ? ? F9 E1 03 08 2A 80 00 1F D6 ? ? ? D1 ? ? ? A9"};
inline constexpr Pattern ItemStackBaseGetRawNameId{
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 08 AA ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? A9 ? ? ? F9 ? ? ? B4 ? ? ? F9"};
inline constexpr Pattern ActorGetNameTag{
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 08 AA F4 03 00 AA ? ? ? F9 ? ? ? F8 E8 03 00 91 ? ? ? ? E0 03 00 91 ? ? ? ?"};
} // namespace sig

namespace off {
inline constexpr std::size_t ClientInstance_UpdateSlot = 11;

inline constexpr std::size_t Actor_mStateVectorComponent = 0x230;
inline constexpr std::size_t Actor_mActorRotationComponent = 0x240;

inline constexpr std::size_t BlockSource_mMaxHeight = 0x40;
inline constexpr std::size_t BlockSource_mMinHeight = 0x42;

inline constexpr std::size_t Block_mBlockType = 0x68;
inline constexpr std::size_t BlockType_mNameInfo = 0x88;
inline constexpr std::size_t NameInfo_mFullName = 0x48;
inline constexpr std::size_t HashedString_mString = 0x8;
inline constexpr std::size_t HashedString_mStringKind = 0x20;

inline constexpr std::size_t ItemStackBase_mItem = 0x8;

inline constexpr std::size_t LevelRenderer_mLevelRendererPlayer = 0x440;
inline constexpr std::size_t LevelRendererPlayer_mCamPos = 0x61C;
inline constexpr std::size_t LevelRendererPlayer_mSelectionBoxMaterial = 0x1090;

inline constexpr std::size_t ScreenContext_mColorHolder = 0x30;
inline constexpr std::size_t ScreenContext_mTessellator = 0xB0;
inline constexpr std::size_t ShaderColor_mDirty = 0x10;
inline constexpr std::size_t RenderMeshDataSize = 0x58;

inline constexpr std::size_t Packet_Size = 0x30;
inline constexpr std::size_t PacketSender_SendToServerSlot = 3;
inline constexpr std::size_t CommandRequest_mCommand = 0;
inline constexpr std::size_t CommandRequest_mOrigin = 24;
inline constexpr std::size_t CommandOrigin_mType = 0;
} // namespace off

template <class T> inline T &field(void *obj, std::size_t offset) {
    return *reinterpret_cast<T *>(reinterpret_cast<std::uintptr_t>(obj) + offset);
}

template <class T> inline const T &field(const void *obj, std::size_t offset) {
    return *reinterpret_cast<const T *>(reinterpret_cast<std::uintptr_t>(obj) + offset);
}

inline std::uintptr_t resolveArm64AdrpAdd(std::uintptr_t address) {
    if (!address)
        return 0;
    std::uint32_t insn[2]{};
    std::memcpy(insn, reinterpret_cast<const void *>(address), sizeof(insn));
    const std::uint32_t page = insn[0];
    const std::uint32_t add = insn[1];
    const std::uint32_t reg = page & 31u;
    if ((page & 0x9f000000u) != 0x90000000u || (add & 0xffc00000u) != 0x91000000u ||
        ((add >> 5) & 31u) != reg || (add & 31u) != reg)
        return 0;
    const auto imm = static_cast<std::int64_t>(((page >> 29) & 3u) | ((page >> 3) & 0x1ffffcu));
    const auto offset = (imm >= 0x100000 ? imm - 0x200000 : imm) * 4096;
    return static_cast<std::uintptr_t>(static_cast<std::intptr_t>(address & ~std::uintptr_t{4095}) +
                                       offset + ((add >> 10) & 4095u));
}

} // namespace byv_native::mc
