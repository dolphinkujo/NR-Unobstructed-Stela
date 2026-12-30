#pragma once

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

#include "aob.hpp"
#include "config.hpp"
#include "MinHook.h"

namespace stela {

// ============================================================
// Global state, lock-free config snapshot & logger
// ============================================================
inline std::mutex g_log_mtx;
inline std::ofstream g_log_file;

inline ModConfig g_cfg_slots[2]{};
inline std::atomic<int> g_cfg_active_idx{0};
inline std::wstring g_dll_dir;
inline std::wstring g_cfg_path;
inline FILETIME g_cfg_last_write{};
inline bool g_cfg_has_mtime = false;
inline std::atomic<bool> g_running{true};

inline const ModConfig& GetConfigFast() {
    return g_cfg_slots[g_cfg_active_idx.load(std::memory_order_acquire)];
}

inline ModConfig GetConfigSnapshot() {
    return GetConfigFast();
}

inline void Log(const char* fmt, ...) {
    if (!GetConfigFast().log_enabled) return;
    std::lock_guard<std::mutex> lock(g_log_mtx);
    if (!g_log_file.is_open()) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char prefix[32];
    std::snprintf(prefix, sizeof(prefix), "[%02u:%02u:%02u.%03u] ",
                  st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    g_log_file << prefix << buf << "\n";
    g_log_file.flush();
}

inline bool QueryFileWriteTime(const std::wstring& path, FILETIME& out_ft) {
    if (path.empty()) return false;
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return false;
    }
    out_ft = fad.ftLastWriteTime;
    return true;
}

inline void ReloadConfig(const char* reason) {
    ModConfig next{};
    if (!cfg_util::LoadIni(std::filesystem::path(g_cfg_path), next)) {
        return;
    }
    int cur = g_cfg_active_idx.load(std::memory_order_relaxed);
    int nxt = cur ^ 1;
    g_cfg_slots[nxt] = next;
    g_cfg_active_idx.store(nxt, std::memory_order_release);

    FILETIME ft{};
    if (QueryFileWriteTime(g_cfg_path, ft)) {
        g_cfg_last_write = ft;
        g_cfg_has_mtime = true;
    }

    Log("[Config:%s] enabled=%d | phys(side=%d walljump=%d top2way=%d thr=%.2f topMinY=%.2f margin=%.2f airT=%.2f) | combat(bullet=%d noBacklash=%d noCover=%d) | cam(cam=%d lock=%d) | vis(trans=%d alpha=%.2f inside=%.2f r=%.2f h=%.2f) | verbose=%d",
        reason,
        next.enabled ? 1 : 0,
        next.side_pass_through ? 1 : 0,
        next.airborne_outside_wall_jump ? 1 : 0,
        next.top_two_way_solid ? 1 : 0,
        next.top_normal_threshold,
        next.top_min_height,
        next.outside_plane_margin,
        next.wall_jump_min_air_time,
        next.friendly_bullet_pass_through ? 1 : 0,
        next.friendly_melee_no_backlash ? 1 : 0,
        next.friendly_melee_ignore_cover ? 1 : 0,
        next.ignore_camera_collision ? 1 : 0,
        next.ignore_lock_on_los ? 1 : 0,
        next.semi_transparent ? 1 : 0,
        next.normal_alpha,
        next.inside_alpha,
        next.inside_radius,
        next.inside_height,
        next.verbose_log ? 1 : 0);
}

// ============================================================
// Nightreign Engine Structures (Verified in nightreign.exe)
// ============================================================
struct alignas(16) HknpCollisionResult {
    float position[4];          // +0x00: world contact position (x, y, z, w)
    float normal[4];            // +0x10: outward surface normal (nx, ny, nz, w)
    float fraction;             // +0x20: hit fraction / distance
    uint32_t pad24;             // +0x24
    uint32_t queryBodyId;       // +0x28: querying hknpBodyId
    uint16_t queryMaterialId;   // +0x2C
    uint16_t pad2e;             // +0x2E
    uint32_t queryShapeKey;     // +0x30
    uint32_t queryFilterInfo;   // +0x34
    uint32_t pad38[4];          // +0x38..+0x47
    uint32_t hitBodyId;         // +0x48: hit hknpBodyId
    uint16_t hitMaterialId;     // +0x4C
    uint16_t pad4e;             // +0x4E
    uint32_t hitShapeKey;       // +0x50
    uint32_t hitFilterInfo;     // +0x54
    uint32_t pad58[6];          // +0x58..+0x6F
};
static_assert(sizeof(HknpCollisionResult) == 0x70, "HknpCollisionResult size mismatch");

// Verified offsets in nightreign.exe
constexpr int32_t TOTEM_STELA_AEG_ID = 302000;

constexpr uintptr_t OFF_HAVOKMAN_PHYSWORLD      = 0x98;
constexpr uintptr_t OFF_PHYSWORLD_HKNPWORLD     = 0x08;
constexpr uintptr_t OFF_HKNPWORLD_BODIES        = 0x28;
constexpr uintptr_t STRIDE_HKNPBODY             = 0xB0;
constexpr uintptr_t OFF_HKNPBODY_POS            = 0x30;

constexpr uintptr_t OFF_WCM_MAIN_PLAYER         = 0x174E8;

constexpr uintptr_t OFF_PHYSINS_TYPE            = 0x08;   // u16: 2=Chr, 5=GeomIns, 6=GeomHitIns
constexpr uintptr_t OFF_PHYSINS_OWNER           = 0x10;   // void*

constexpr uintptr_t OFF_GEOMINS_INFO            = 0x18;   // CSWorldGeomInfo embedded
constexpr uintptr_t OFF_GEOMINS_AEG_PARAM       = 0x20;   // CSWorldGeomInfo + 0x08 -> AssetEnvironmentGeometryParam*
constexpr uintptr_t OFF_GEOMINS_FRIENDLY_OWNER  = 0x1A4;  // CSWorldGeomInfo + 0x18C -> bit 0 == spawned by player/ally
constexpr uintptr_t OFF_GEOMINS_WORLD_POS       = 0x260;  // 4x4 matrix at +0x230, row 3 translation at +0x260
constexpr uintptr_t OFF_GEOMINS_FADE_MOD        = 0x290;  // GeomFadeModule embedded

constexpr uintptr_t OFF_GEOMINFO_AEG_PARAM      = 0x08;
constexpr uintptr_t OFF_GEOMINFO_FRIENDLY_OWNER = 0x18C;

constexpr uintptr_t OFF_CHRINS_TEAM_TYPE        = 0x74;   // u8
constexpr uintptr_t OFF_CHRINS_MODULES          = 0x1B8;  // ChrModules*
constexpr uintptr_t OFF_CHRINS_FLAGS_1F8        = 0x1F8;  // bit 0x40 = friendly/ally flag
constexpr uintptr_t OFF_CHRMODS_PHYSICS         = 0x68;   // CSChrPhysicsModule* (slot 0xD)

constexpr uintptr_t OFF_CHRPHYS_OWNER_CHR       = 0x08;   // ChrIns* (verified via 0x14042C120)
constexpr uintptr_t OFF_CHRPHYS_POS             = 0x70;   // float[4]
constexpr uintptr_t OFF_CHRPHYS_STANDING_GROUND = 0x92;   // u8
constexpr uintptr_t OFF_CHRPHYS_TOUCHING_GROUND = 0x93;   // u8
constexpr uintptr_t OFF_CHRPHYS_PROXY1          = 0x98;   // CSPhysChrProxy* #1
constexpr uintptr_t OFF_CHRPHYS_PROXY2          = 0xA0;   // CSPhysChrProxy* #2
constexpr uintptr_t OFF_CHRPHYS_AIR_TIME        = 0x1C8;  // float (seconds airborne; 0 on ground)
constexpr uintptr_t OFF_CHRPHYS_PROXY3          = 0x3D0;  // CSPhysChrProxy* #3
constexpr uintptr_t OFF_CHRPHYS_PHASE_FLAG      = 0x4F1;  // u8: switches all 12 CSChrPhysicsModule queries to ignore layer 0x60

constexpr uintptr_t OFF_PROXY_HKPROXY           = 0x88;   // hknpCharacterProxy*
constexpr uintptr_t OFF_PROXY_COL_A             = 0xA8;   // CSCharacterProxyHitsCollector* #1
constexpr uintptr_t OFF_PROXY_COL_B             = 0xB0;   // CSCharacterProxyHitsCollector* #2

constexpr uintptr_t OFF_BULLET_OWNER_HANDLE     = 0xB0;   // u64 FieldInsHandle

// ============================================================
// Resolved game pointers & function signatures
// ============================================================
using FnBodyIdToPhysIns            = void*(__fastcall*)(uint32_t bodyId);
using FnGetAnyWorldGeomIns         = void*(__fastcall*)(void* physIns);
using FnGetGeomDynamicIns          = void*(__fastcall*)(void* physIns);
using FnGetChrInsByHandle          = void*(__fastcall*)(void* worldChrMan, const uint64_t* handle);
using FnChrInsGetTeamType          = uint8_t*(__fastcall*)(void* chrIns, uint8_t* outTeam);
using FnTeamRelationIsHostile      = uint32_t(__fastcall*)(void* chrA, void* chrB);
using FnChrInsIsMainPlayer         = uint8_t(__fastcall*)(void* chrIns);
using FnHitInfoToFieldIns          = void*(__fastcall*)(const void* hitInfo);

using FnCollectorAddHit            = void(__fastcall*)(void* self, const HknpCollisionResult* hit);
using FnChrProxyStep               = uint64_t(__fastcall*)(void* proxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6);
using FnProxySetIgnoreStela        = void(__fastcall*)(void* proxy, uint8_t ignore);
using FnUpdateStelaPhaseThrough    = void(__fastcall*)(void* physMod, void* dtStruct);
using FnChrProxyCheckSupport       = uint64_t(__fastcall*)(void* hkProxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6);
using FnBulletCheckStopA           = uint8_t(__fastcall*)(void* bullet, void* hitInfo);
using FnBulletCheckStopB           = uint8_t(__fastcall*)(void* bullet, void* hitInfo, uint8_t a3);
using FnBulletDoesAssetBlock       = uint8_t(__fastcall*)(void* bulletState, void* geomInfo);
using FnBulletOnHit1               = void(__fastcall*)(void* bullet, void* hitInfo, void* geomIns);
using FnBulletOnHit2               = void(__fastcall*)(void* bullet, void* hitInfo, uint8_t a3, uint8_t a4);
using FnBulletOnHit3               = void(__fastcall*)(void* bullet, void* hitInfo);
using FnBulletHitGeomDispatch      = uint8_t(__fastcall*)(void* dmgData, void* geomIns, void* bulletIns);
using FnBulletHitGeomHitDispatch   = uint8_t(__fastcall*)(void* dmgData, void* geomHitIns, void* bulletIns);
using FnDmgManOnHitGeom            = uint8_t(__fastcall*)(void* dmgData, void* geomIns, void* attackerChrIns);
using FnDmgManOnHitGeomHit         = uint8_t(__fastcall*)(void* dmgData, void* geomHitIns, void* attackerChrIns);
using FnCheckDamageCover           = uint8_t(__fastcall*)(uint64_t fieldInsHandle, void* startPos, void* delta);
using FnWeaponBacklashUpdate       = void(__fastcall*)(void* backlashMod, uint8_t a2);
using FnGeomFadeUpdate             = uint8_t(__fastcall*)(void* fadeMod, void* dtStruct);

inline uintptr_t* g_worldChrManPtr     = nullptr;
inline uintptr_t* g_havokManPtr        = nullptr;
inline uintptr_t* g_soloParamRepoPtr   = nullptr;

inline FnBodyIdToPhysIns       g_fnBodyIdToPhysIns       = nullptr;
inline FnGetAnyWorldGeomIns    g_fnGetAnyWorldGeomIns    = nullptr;
inline FnGetChrInsByHandle     g_fnGetChrInsByHandle     = nullptr;
inline FnChrInsGetTeamType     g_fnChrInsGetTeamType     = nullptr;
inline FnTeamRelationIsHostile g_fnTeamRelationIsHostile = nullptr;
inline FnChrInsIsMainPlayer    g_fnChrInsIsMainPlayer    = nullptr;
inline FnHitInfoToFieldIns     g_fnHitInfoToFieldIns     = nullptr;

// Original trampolines
inline FnCollectorAddHit           g_origChrProxyAddHit       = nullptr;
inline FnCollectorAddHit           g_origAllHitsAddHit        = nullptr;
inline FnCollectorAddHit           g_origLockAddHit           = nullptr;
inline FnCollectorAddHit           g_origCamAddHit            = nullptr;
inline FnCollectorAddHit           g_origLimitedAddHit        = nullptr;
inline FnChrProxyStep              g_origChrProxyStep1        = nullptr;
inline FnChrProxyStep              g_origChrProxyStep2        = nullptr;
inline FnChrProxyStep              g_origChrProxyStep3        = nullptr;
inline FnChrProxyStep              g_origChrProxyStep4        = nullptr;
inline FnProxySetIgnoreStela       g_origProxySetIgnoreStela  = nullptr;
inline FnUpdateStelaPhaseThrough   g_origUpdateStelaPhase     = nullptr;
inline FnChrProxyCheckSupport      g_origChrProxyCheckSupport = nullptr;
inline FnBulletCheckStopA          g_origBulletCheckStopA     = nullptr;
inline FnBulletCheckStopB          g_origBulletCheckStopB     = nullptr;
inline FnBulletDoesAssetBlock      g_origBulletDoesBlock      = nullptr;
inline FnBulletOnHit1              g_origBulletOnHit1         = nullptr;
inline FnBulletOnHit2              g_origBulletOnHit2         = nullptr;
inline FnBulletOnHit3              g_origBulletOnHit3         = nullptr;
inline FnBulletHitGeomDispatch     g_origBulletHitGeomDisp    = nullptr;
inline FnBulletHitGeomHitDispatch  g_origBulletHitGeomHitDisp = nullptr;
inline FnDmgManOnHitGeom           g_origDmgManOnHitGeom      = nullptr;
inline FnDmgManOnHitGeomHit        g_origDmgManOnHitGeomHit   = nullptr;
inline FnCheckDamageCover          g_origCheckDamageCover     = nullptr;
inline FnGetGeomDynamicIns         g_origGetGeomDynamicIns    = nullptr;
inline FnWeaponBacklashUpdate      g_origWeaponBacklashUpd    = nullptr;
inline FnGeomFadeUpdate            g_origGeomFadeUpdate       = nullptr;

// Cached pointer to AssetEnvironmentGeometryParam row 302000
inline std::atomic<const void*> g_stelaParamRow{nullptr};

// Thread-local context for callers that invoke shared collectors / helpers
inline thread_local void* g_tlsMovingChrIns        = nullptr;
inline thread_local void* g_tlsCheckSupportChrIns  = nullptr;
inline thread_local void* g_tlsBulletIns           = nullptr;
inline thread_local bool  g_tlsInDamageCover       = false;
inline thread_local bool  g_tlsFriendlyBacklash    = false;

// ============================================================
// Thread-safe Proxy/Collector -> ChrIns Registry
// Needed because Step4 enqueues deferred Havok worker jobs
// (TtCharacterProxyDeferredUpdate) onto worker threads where
// TLS is empty and shape-cast hits can have queryBodyId=-1.
// ============================================================
struct ProxyRegEntry {
    uintptr_t key = 0;
    void*     chr = nullptr;
    uint64_t  tick = 0;
};

constexpr size_t PROXY_REG_SIZE = 512; // power of 2
inline SRWLOCK g_proxyRegLock = SRWLOCK_INIT;
inline ProxyRegEntry g_proxyReg[PROXY_REG_SIZE]{};

inline size_t HashPtr(uintptr_t p) {
    p ^= p >> 33;
    p *= 0xff51afd7ed558ccdULL;
    p ^= p >> 33;
    return static_cast<size_t>(p) & (PROXY_REG_SIZE - 1);
}

inline void* LookupChrByKey(const void* keyPtr) {
    if (!keyPtr) return nullptr;
    uintptr_t key = reinterpret_cast<uintptr_t>(keyPtr);
    uint64_t now = GetTickCount64();
    void* found = nullptr;

    AcquireSRWLockShared(&g_proxyRegLock);
    size_t idx = HashPtr(key);
    for (size_t i = 0; i < 32; ++i) {
        const ProxyRegEntry& e = g_proxyReg[(idx + i) & (PROXY_REG_SIZE - 1)];
        if (e.key == 0) break;
        if (e.key == key) {
            if (now - e.tick <= 5000 && aob::IsValidUserPtr(e.chr)) {
                found = e.chr;
            }
            break;
        }
    }
    ReleaseSRWLockShared(&g_proxyRegLock);
    return found;
}

inline void UpsertProxyKey(const void* keyPtr, void* chrIns, uint64_t now) {
    if (!aob::IsValidUserPtr(keyPtr) || !aob::IsValidUserPtr(chrIns)) return;
    uintptr_t key = reinterpret_cast<uintptr_t>(keyPtr);

    // Fast path: check under shared lock if already up-to-date within 500ms
    bool fresh = false;
    AcquireSRWLockShared(&g_proxyRegLock);
    size_t idx = HashPtr(key);
    for (size_t i = 0; i < 32; ++i) {
        const ProxyRegEntry& e = g_proxyReg[(idx + i) & (PROXY_REG_SIZE - 1)];
        if (e.key == 0) break;
        if (e.key == key) {
            if (e.chr == chrIns && (now - e.tick) < 500) {
                fresh = true;
            }
            break;
        }
    }
    ReleaseSRWLockShared(&g_proxyRegLock);
    if (fresh) return;

    AcquireSRWLockExclusive(&g_proxyRegLock);
    size_t emptyOrStale = PROXY_REG_SIZE;
    for (size_t i = 0; i < 64; ++i) {
        size_t pos = (idx + i) & (PROXY_REG_SIZE - 1);
        ProxyRegEntry& e = g_proxyReg[pos];
        if (e.key == key) {
            e.chr = chrIns;
            e.tick = now;
            ReleaseSRWLockExclusive(&g_proxyRegLock);
            return;
        }
        if (e.key == 0) {
            if (emptyOrStale == PROXY_REG_SIZE) emptyOrStale = pos;
            break;
        }
        if (emptyOrStale == PROXY_REG_SIZE && (now - e.tick) > 5000) {
            emptyOrStale = pos;
        }
    }
    if (emptyOrStale == PROXY_REG_SIZE) {
        emptyOrStale = idx; // overwrite home bucket if saturated
    }
    g_proxyReg[emptyOrStale].key = key;
    g_proxyReg[emptyOrStale].chr = chrIns;
    g_proxyReg[emptyOrStale].tick = now;
    ReleaseSRWLockExclusive(&g_proxyRegLock);
}

inline void* RegisterChrProxy(void* proxy) {
    if (!aob::IsValidUserPtr(proxy)) return nullptr;
    auto base = reinterpret_cast<uintptr_t>(proxy);
    uint16_t ty = *reinterpret_cast<const uint16_t*>(base + OFF_PHYSINS_TYPE);
    if (ty != 2) return nullptr;
    void* chr = *reinterpret_cast<void* const*>(base + OFF_PHYSINS_OWNER);
    if (!aob::IsValidUserPtr(chr)) return nullptr;

    uint64_t now = GetTickCount64();
    void* hkProxy = *reinterpret_cast<void* const*>(base + OFF_PROXY_HKPROXY);
    void* colA    = *reinterpret_cast<void* const*>(base + OFF_PROXY_COL_A);
    void* colB    = *reinterpret_cast<void* const*>(base + OFF_PROXY_COL_B);
    UpsertProxyKey(hkProxy, chr, now);
    UpsertProxyKey(colA,    chr, now);
    UpsertProxyKey(colB,    chr, now);
    return chr;
}

// ============================================================
// Active Totem Stela Tracker (friendly & hostile)
// Updated every frame by Hook_GeomFadeUpdate so
// Hook_UpdateStelaPhaseThrough knows nearby friendly/enemy stelas.
// ============================================================
struct ActiveStelaEntry {
    const void* geomIns = nullptr;
    float       pos[3]{};
    bool        isFriendly = false;
    uint64_t    tick = 0;
};

constexpr size_t MAX_ACTIVE_STELAS = 16;
inline SRWLOCK g_stelaTrackLock = SRWLOCK_INIT;
inline ActiveStelaEntry g_activeStelas[MAX_ACTIVE_STELAS]{};

inline void RecordActiveStela(const void* geomIns, const float pos[3], bool isFriendly) {
    if (!geomIns || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return;
    uint64_t now = GetTickCount64();

    AcquireSRWLockExclusive(&g_stelaTrackLock);
    size_t freeIdx = MAX_ACTIVE_STELAS;
    for (size_t i = 0; i < MAX_ACTIVE_STELAS; ++i) {
        auto& e = g_activeStelas[i];
        if (e.geomIns == geomIns) {
            e.pos[0] = pos[0];
            e.pos[1] = pos[1];
            e.pos[2] = pos[2];
            e.isFriendly = isFriendly;
            e.tick = now;
            ReleaseSRWLockExclusive(&g_stelaTrackLock);
            return;
        }
        if (freeIdx == MAX_ACTIVE_STELAS && (e.geomIns == nullptr || (now - e.tick) > 600)) {
            freeIdx = i;
        }
    }
    if (freeIdx == MAX_ACTIVE_STELAS) freeIdx = 0;
    auto& dst = g_activeStelas[freeIdx];
    dst.geomIns = geomIns;
    dst.pos[0] = pos[0];
    dst.pos[1] = pos[1];
    dst.pos[2] = pos[2];
    dst.isFriendly = isFriendly;
    dst.tick = now;
    ReleaseSRWLockExclusive(&g_stelaTrackLock);
}

struct NearbyStelaQuery {
    bool  hasFriendly = false;
    bool  hasEnemy    = false;
    float friendlyDistXZ = 999.0f;
    float friendlyDy     = 0.0f; // chrY - stelaY
};

inline NearbyStelaQuery QueryNearbyStelas(const float chrPos[3], float maxDistXZ) {
    NearbyStelaQuery q{};
    uint64_t now = GetTickCount64();
    float maxDistSq = maxDistXZ * maxDistXZ;

    AcquireSRWLockShared(&g_stelaTrackLock);
    for (size_t i = 0; i < MAX_ACTIVE_STELAS; ++i) {
        const auto& e = g_activeStelas[i];
        if (!e.geomIns || (now - e.tick) > 600) continue;
        float dx = chrPos[0] - e.pos[0];
        float dz = chrPos[2] - e.pos[2];
        float dSq = dx * dx + dz * dz;
        if (dSq > maxDistSq) continue;
        if (e.isFriendly) {
            float d = std::sqrt(dSq);
            if (!q.hasFriendly || d < q.friendlyDistXZ) {
                q.hasFriendly = true;
                q.friendlyDistXZ = d;
                q.friendlyDy = chrPos[1] - e.pos[1];
            }
        } else {
            q.hasEnemy = true;
        }
    }
    ReleaseSRWLockShared(&g_stelaTrackLock);
    return q;
}

// Rate-limited verbose log throttle (prevents log spam while capturing events across an entire test session)
struct LogThrottle {
    std::atomic<uint64_t> lastMs{0};
    std::atomic<uint32_t> count{0};
    bool Allow(uint64_t intervalMs = 200, uint32_t maxCount = 200) {
        uint32_t c = count.load(std::memory_order_relaxed);
        if (c >= maxCount) return false;
        uint64_t now = GetTickCount64();
        uint64_t prev = lastMs.load(std::memory_order_relaxed);
        if (now - prev < intervalMs) return false;
        if (lastMs.compare_exchange_strong(prev, now, std::memory_order_relaxed)) {
            count.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
        return false;
    }
};

// ============================================================
// SoloParamRepository lookup for AssetEnvironmentGeometryParam 302000
// ============================================================
inline const char* GetParamTypeName(const uint8_t* param_data) {
    if (!aob::IsValidUserPtr(param_data)) return nullptr;
    uint8_t fmt2d = param_data[0x2D];
    if (fmt2d & 0x80) {
        int64_t tp_off = *reinterpret_cast<const int64_t*>(param_data + 0x10);
        if (tp_off <= 0 || tp_off > 64 * 1024 * 1024) return nullptr;
        return reinterpret_cast<const char*>(param_data + tp_off);
    }
    return reinterpret_cast<const char*>(param_data + 0x0C);
}

inline const uint8_t* FindParamDataByType(const char* target_type) {
    if (!g_soloParamRepoPtr || !aob::IsValidUserPtr(g_soloParamRepoPtr)) return nullptr;
    uintptr_t repo = *g_soloParamRepoPtr;
    if (!aob::IsValidUserPtr(repo)) return nullptr;

    for (uint32_t i = 0; i < 0xFE; ++i) {
        uintptr_t slot = repo + static_cast<uintptr_t>(i) * 0x48 + 0x80;
        uint32_t cnt = *reinterpret_cast<const uint32_t*>(slot);
        if (cnt == 0 || cnt > 16) continue;
        uintptr_t res_cap = *reinterpret_cast<const uintptr_t*>(slot + 8);
        if (!aob::IsValidUserPtr(res_cap)) continue;
        uintptr_t hdr = *reinterpret_cast<const uintptr_t*>(res_cap + 0x80);
        if (!aob::IsValidUserPtr(hdr)) continue;
        uintptr_t pdata = *reinterpret_cast<const uintptr_t*>(hdr + 0x80);
        if (!aob::IsValidUserPtr(pdata)) continue;

        const char* tp = GetParamTypeName(reinterpret_cast<const uint8_t*>(pdata));
        if (tp && aob::IsValidUserPtr(tp) && std::strncmp(tp, target_type, 64) == 0) {
            return reinterpret_cast<const uint8_t*>(pdata);
        }
    }
    return nullptr;
}

inline const void* LookupParamRow(const uint8_t* param_data, int32_t target_id) {
    if (!aob::IsValidUserPtr(param_data)) return nullptr;
    uint16_t row_count = *reinterpret_cast<const uint16_t*>(param_data + 0x0A);
    uint8_t fmt2d = param_data[0x2D];
    bool long_hdr = (fmt2d & 0x04) != 0;
    size_t hdr_end = long_hdr ? 0x40 : 0x30;
    size_t row_hdr_sz = long_hdr ? 24 : 12;

    uint32_t lo = 0;
    uint32_t hi = row_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        const uint8_t* rh = param_data + hdr_end + mid * row_hdr_sz;
        int64_t rid = long_hdr ? *reinterpret_cast<const int64_t*>(rh)
                               : static_cast<int64_t>(*reinterpret_cast<const int32_t*>(rh));
        if (rid < target_id) {
            lo = mid + 1;
        } else if (rid > target_id) {
            hi = mid;
        } else {
            int64_t doff = long_hdr ? *reinterpret_cast<const int64_t*>(rh + 8)
                                    : static_cast<int64_t>(*reinterpret_cast<const int32_t*>(rh + 4));
            if (doff <= 0) return nullptr;
            return param_data + doff;
        }
    }
    return nullptr;
}

inline const void* GetTotemStelaParamRow() {
    const void* cached = g_stelaParamRow.load(std::memory_order_acquire);
    if (cached) return cached;

    const uint8_t* aeg_param = FindParamDataByType("ASSET_GEOMETORY_PARAM_ST");
    if (!aeg_param) return nullptr;

    const void* row = LookupParamRow(aeg_param, TOTEM_STELA_AEG_ID);
    if (row) {
        g_stelaParamRow.store(row, std::memory_order_release);
        Log("[Param] Resolved ASSET_GEOMETORY_PARAM_ST[%d] = 0x%llX",
            TOTEM_STELA_AEG_ID, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(row)));
    }
    return row;
}

// ============================================================
// Engine Entity & Geometry Helpers
// ============================================================
inline void* GetMainPlayer() {
    if (!g_worldChrManPtr || !aob::IsValidUserPtr(g_worldChrManPtr)) return nullptr;
    uintptr_t wcm = *g_worldChrManPtr;
    if (!aob::IsValidUserPtr(wcm)) return nullptr;
    uintptr_t player = *reinterpret_cast<const uintptr_t*>(wcm + OFF_WCM_MAIN_PLAYER);
    return aob::IsValidUserPtr(player) ? reinterpret_cast<void*>(player) : nullptr;
}

inline uintptr_t GetHknpBodyAddr(uint32_t bodyId) {
    uint32_t idx = bodyId & 0xFFFFFFu;
    if (idx == 0xFFFFFFu) return 0;
    if (!g_havokManPtr || !aob::IsValidUserPtr(g_havokManPtr)) return 0;
    uintptr_t hm = *g_havokManPtr;
    if (!aob::IsValidUserPtr(hm)) return 0;
    uintptr_t pw = *reinterpret_cast<const uintptr_t*>(hm + OFF_HAVOKMAN_PHYSWORLD);
    if (!aob::IsValidUserPtr(pw)) return 0;
    uintptr_t hw = *reinterpret_cast<const uintptr_t*>(pw + OFF_PHYSWORLD_HKNPWORLD);
    if (!aob::IsValidUserPtr(hw)) return 0;
    uintptr_t bodies = *reinterpret_cast<const uintptr_t*>(hw + OFF_HKNPWORLD_BODIES);
    if (!aob::IsValidUserPtr(bodies)) return 0;
    return bodies + static_cast<uintptr_t>(idx) * STRIDE_HKNPBODY;
}

inline bool IsAnyTotemStelaInfo(const void* geomInfo, bool& outFriendly) {
    if (!aob::IsValidUserPtr(geomInfo)) return false;
    const void* stelaRow = GetTotemStelaParamRow();
    if (!stelaRow) return false;

    auto base = reinterpret_cast<uintptr_t>(geomInfo);
    const void* paramPtr = *reinterpret_cast<const void* const*>(base + OFF_GEOMINFO_AEG_PARAM);
    if (paramPtr != stelaRow) return false;

    uint8_t friendlyFlag = *reinterpret_cast<const uint8_t*>(base + OFF_GEOMINFO_FRIENDLY_OWNER);
    outFriendly = (friendlyFlag & 1u) != 0;
    return true;
}

inline bool IsAnyTotemStela(const void* geomIns, bool& outFriendly) {
    if (!aob::IsValidUserPtr(geomIns)) return false;
    return IsAnyTotemStelaInfo(reinterpret_cast<const uint8_t*>(geomIns) + OFF_GEOMINS_INFO, outFriendly);
}

inline bool IsFriendlyTotemStelaInfo(const void* geomInfo) {
    bool isFriendly = false;
    return IsAnyTotemStelaInfo(geomInfo, isFriendly) && isFriendly;
}

inline bool IsFriendlyTotemStela(const void* geomIns) {
    if (!aob::IsValidUserPtr(geomIns)) return false;
    return IsFriendlyTotemStelaInfo(reinterpret_cast<const uint8_t*>(geomIns) + OFF_GEOMINS_INFO);
}

inline void* GetFriendlyTotemStelaByBodyId(uint32_t bodyId) {
    if ((bodyId & 0xFFFFFFu) == 0xFFFFFFu) return nullptr;
    if (!g_fnBodyIdToPhysIns || !g_fnGetAnyWorldGeomIns) return nullptr;
    void* physIns = g_fnBodyIdToPhysIns(bodyId);
    if (!aob::IsValidUserPtr(physIns)) return nullptr;
    void* geomIns = g_fnGetAnyWorldGeomIns(physIns);
    if (!IsFriendlyTotemStela(geomIns)) return nullptr;
    return geomIns;
}

inline bool IsFriendlyTeamType(uint8_t team) {
    switch (team) {
        case 1:  // Player
        case 2:  // White Ghost (co-op teammate)
        case 8:  // Ally
        case 12: // Battle Ally
        case 26: // Friendly NPC
        case 28: // Co-op NPC
        case 47: // Spirit Summon (Revenant spirits / Spirit Ashes)
        case 77: // Near Death (downed teammate in Nightreign)
            return true;
        default:
            return false;
    }
}

inline bool IsFriendlyChr(void* chrIns) {
    if (!aob::IsValidUserPtr(chrIns)) return false;
    if (g_fnChrInsIsMainPlayer && g_fnChrInsIsMainPlayer(chrIns)) return true;

    void* mainPlayer = GetMainPlayer();
    if (mainPlayer && chrIns == mainPlayer) return true;

    uint8_t team = 0;
    if (g_fnChrInsGetTeamType) {
        g_fnChrInsGetTeamType(chrIns, &team);
    } else {
        team = *reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(chrIns) + OFF_CHRINS_TEAM_TYPE);
    }

    if (IsFriendlyTeamType(team)) return true;

    // Fallback: explicit friendly bit + non-hostile to local player
    uint8_t flags = *reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(chrIns) + OFF_CHRINS_FLAGS_1F8);
    if ((flags & 0x40u) != 0) {
        if (!mainPlayer || !g_fnTeamRelationIsHostile || g_fnTeamRelationIsHostile(mainPlayer, chrIns) == 0) {
            return true;
        }
    }
    return false;
}

inline uintptr_t GetChrPhysicsModule(void* chrIns) {
    if (!aob::IsValidUserPtr(chrIns)) return 0;
    uintptr_t mods = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(chrIns) + OFF_CHRINS_MODULES);
    if (!aob::IsValidUserPtr(mods)) return 0;
    uintptr_t phys = *reinterpret_cast<const uintptr_t*>(mods + OFF_CHRMODS_PHYSICS);
    return aob::IsValidUserPtr(phys) ? phys : 0;
}

inline bool GetChrPosGroundedAndAirTime(void* chrIns, float outPos[3], bool& outGrounded, float& outAirTime) {
    uintptr_t phys = GetChrPhysicsModule(chrIns);
    if (!phys) return false;
    const auto* p = reinterpret_cast<const float*>(phys + OFF_CHRPHYS_POS);
    outPos[0] = p[0];
    outPos[1] = p[1];
    outPos[2] = p[2];

    uint8_t stand = *reinterpret_cast<const uint8_t*>(phys + OFF_CHRPHYS_STANDING_GROUND);
    uint8_t touch = *reinterpret_cast<const uint8_t*>(phys + OFF_CHRPHYS_TOUCHING_GROUND);
    outGrounded = (stand != 0 || touch != 0);
    float air = *reinterpret_cast<const float*>(phys + OFF_CHRPHYS_AIR_TIME);
    outAirTime = std::isfinite(air) ? air : 0.0f;
    return true;
}

inline bool GetChrPosAndGrounded(void* chrIns, float outPos[3], bool& outGrounded) {
    float airTime = 0.0f;
    return GetChrPosGroundedAndAirTime(chrIns, outPos, outGrounded, airTime);
}

inline bool IsStelaTopSlabHit(const ModConfig& cfg, const void* stelaGeom, const HknpCollisionResult* hit, float* outRelY = nullptr) {
    const auto* gPos = reinterpret_cast<const float*>(
        reinterpret_cast<const uint8_t*>(stelaGeom) + OFF_GEOMINS_WORLD_POS);
    float relY = std::isfinite(gPos[1]) ? (hit->position[1] - gPos[1]) : 99.0f;
    if (outRelY) *outRelY = relY;

    if (!cfg.top_two_way_solid) return false;
    float absNy = std::fabs(hit->normal[1]);
    return (absNy > cfg.top_normal_threshold) && (relY >= cfg.top_min_height);
}

inline void* ResolveChrFromBodyId(uint32_t bodyId) {
    if ((bodyId & 0xFFFFFFu) == 0xFFFFFFu || !g_fnBodyIdToPhysIns) return nullptr;
    void* physIns = g_fnBodyIdToPhysIns(bodyId);
    if (!aob::IsValidUserPtr(physIns)) return nullptr;
    uint16_t ty = *reinterpret_cast<const uint16_t*>(reinterpret_cast<uintptr_t>(physIns) + OFF_PHYSINS_TYPE);
    if (ty != 2) return nullptr;
    void* owner = *reinterpret_cast<void* const*>(reinterpret_cast<uintptr_t>(physIns) + OFF_PHYSINS_OWNER);
    return aob::IsValidUserPtr(owner) ? owner : nullptr;
}

// ============================================================
// Hook 1: Character Movement, checkSupport & Wall-Jump Filtering
// ============================================================
struct ScopedMovingChr {
    void* prev;
    explicit ScopedMovingChr(void* proxy) : prev(g_tlsMovingChrIns) {
        void* chr = RegisterChrProxy(proxy);
        if (chr) {
            g_tlsMovingChrIns = chr;
        }
    }
    ~ScopedMovingChr() { g_tlsMovingChrIns = prev; }
};

inline void __fastcall Hook_ProxySetIgnoreStela(void* proxy, uint8_t ignore) {
    RegisterChrProxy(proxy);
    g_origProxySetIgnoreStela(proxy, ignore);
}

// Master per-frame stela phase-through controller in CSChrPhysicsModule (0x140469D90).
// Setting [physMod + 0x4F1] = 1 switches ALL 12 CSChrPhysicsModule movement/step/slide/ground
// raycasts & shapecasts to use the layer-0x60-excluding filter mask ([+0x1DC]/[+0x0CC]).
// We enable it ONLY for friendly characters when grounded & below the top deck near a
// friendly Totem Stela (and never near an enemy stela), and disable it when airborne
// (for wall-jumping) or standing on top (dy >= 3.60m, top deck is ~5.0m).
inline void __fastcall Hook_UpdateStelaPhaseThrough(void* physMod, void* dtStruct) {
    g_origUpdateStelaPhase(physMod, dtStruct);

    const ModConfig& cfg = GetConfigFast();
    if (!cfg.enabled || !cfg.side_pass_through || !aob::IsValidUserPtr(physMod)) {
        return;
    }

    auto base = reinterpret_cast<uintptr_t>(physMod);
    void* chrIns = *reinterpret_cast<void* const*>(base + OFF_CHRPHYS_OWNER_CHR);
    if (!IsFriendlyChr(chrIns)) {
        return;
    }

    const auto* pos = reinterpret_cast<const float*>(base + OFF_CHRPHYS_POS);
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) {
        return;
    }

    NearbyStelaQuery q = QueryNearbyStelas(pos, 7.0f);
    if (!q.hasFriendly || q.hasEnemy) {
        return;
    }

    uint8_t stand = *reinterpret_cast<const uint8_t*>(base + OFF_CHRPHYS_STANDING_GROUND);
    uint8_t touch = *reinterpret_cast<const uint8_t*>(base + OFF_CHRPHYS_TOUCHING_GROUND);
    bool grounded = (stand != 0 || touch != 0);
    float airTime = *reinterpret_cast<const float*>(base + OFF_CHRPHYS_AIR_TIME);
    if (!std::isfinite(airTime)) airTime = 0.0f;

    // Stela top deck is ~5.0m above stela base; underside ceiling is ~3.1m.
    // Enable full phase-through (+0x4F1 = 1) while grounded (or < wall_jump_min_air_time)
    // and below the top deck (dy < 3.60m).
    // Disable (+0x4F1 = 0) while standing on top (dy >= 3.60m) or airborne (wall-jump / head bump).
    bool isGroundedEffective = grounded || (airTime < cfg.wall_jump_min_air_time);
    bool belowTopDeck = (q.friendlyDy >= -2.5f && q.friendlyDy < 3.60f);
    uint8_t wantPhase = (isGroundedEffective && belowTopDeck) ? 1u : 0u;

    auto* phaseFlag = reinterpret_cast<uint8_t*>(base + OFF_CHRPHYS_PHASE_FLAG);
    uint8_t prevPhase = *phaseFlag;
    *phaseFlag = wantPhase;

    void* p1 = *reinterpret_cast<void* const*>(base + OFF_CHRPHYS_PROXY1);
    void* p2 = *reinterpret_cast<void* const*>(base + OFF_CHRPHYS_PROXY2);
    void* p3 = *reinterpret_cast<void* const*>(base + OFF_CHRPHYS_PROXY3);
    if (aob::IsValidUserPtr(p1)) { RegisterChrProxy(p1); g_origProxySetIgnoreStela(p1, wantPhase); }
    if (aob::IsValidUserPtr(p2)) { RegisterChrProxy(p2); g_origProxySetIgnoreStela(p2, wantPhase); }
    if (aob::IsValidUserPtr(p3)) { RegisterChrProxy(p3); g_origProxySetIgnoreStela(p3, wantPhase); }

    if (cfg.verbose_log && chrIns == GetMainPlayer() && prevPhase != wantPhase) {
        static LogThrottle s_pf;
        if (s_pf.Allow(100, 200)) {
            Log("[Phys:PhaseFlag] %u -> %u | gnd=%d airT=%.3f dy=%.2f distXZ=%.2f",
                static_cast<unsigned>(prevPhase), static_cast<unsigned>(wantPhase),
                grounded ? 1 : 0, airTime, q.friendlyDy, q.friendlyDistXZ);
        }
    }
}

inline uint64_t __fastcall Hook_ChrProxyStep1(void* proxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    ScopedMovingChr guard(proxy);
    return g_origChrProxyStep1(proxy, a2, a3, a4, a5, a6);
}
inline uint64_t __fastcall Hook_ChrProxyStep2(void* proxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    ScopedMovingChr guard(proxy);
    return g_origChrProxyStep2(proxy, a2, a3, a4, a5, a6);
}
inline uint64_t __fastcall Hook_ChrProxyStep3(void* proxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    ScopedMovingChr guard(proxy);
    return g_origChrProxyStep3(proxy, a2, a3, a4, a5, a6);
}
inline uint64_t __fastcall Hook_ChrProxyStep4(void* proxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    ScopedMovingChr guard(proxy);
    return g_origChrProxyStep4(proxy, a2, a3, a4, a5, a6);
}

inline uint64_t __fastcall Hook_ChrProxyCheckSupport(void* hkProxy, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    void* prev = g_tlsCheckSupportChrIns;
    void* chr = LookupChrByKey(hkProxy);
    if (!chr) chr = g_tlsMovingChrIns;
    g_tlsCheckSupportChrIns = chr;
    uint64_t ret = g_origChrProxyCheckSupport(hkProxy, a2, a3, a4, a5, a6);
    g_tlsCheckSupportChrIns = prev;
    return ret;
}

inline void __fastcall Hook_AllHitsCollector_AddHit(void* self, const HknpCollisionResult* hit) {
    void* chrIns = g_tlsCheckSupportChrIns;
    if (chrIns && hit) {
        const ModConfig& cfg = GetConfigFast();
        if (cfg.enabled && cfg.side_pass_through) {
            void* stelaGeom = GetFriendlyTotemStelaByBodyId(hit->hitBodyId);
            if (stelaGeom && IsFriendlyChr(chrIns)) {
                float relY = 0.0f;
                if (!IsStelaTopSlabHit(cfg, stelaGeom, hit, &relY)) {
                    if (cfg.verbose_log) {
                        static LogThrottle s_cs_drop;
                        if (s_cs_drop.Allow(250, 200)) {
                            Log("[Phys:CheckSupportDrop] ny=%.2f relY=%.2f filter=0x%X",
                                hit->normal[1], relY, hit->hitFilterInfo);
                        }
                    }
                    return; // Drop side bevels from checkSupport so ground support never breaks!
                }
            }
        }
    }
    g_origAllHitsAddHit(self, hit);
}

// Helper: invoke original CSCharacterProxyHitsCollector::addHit while temporarily masking
// FromSoft's own stela-pass flag (+0x530) so intentional Keep decisions (TopSlab / WallJump)
// are never silently dropped by vanilla's delayed phase-through state.
inline void CallOrigChrProxyAddHitForceKeep(void* self, const HknpCollisionResult* hit) {
    if (aob::IsValidUserPtr(self)) {
        auto* ignoreFlag = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(self) + 0x530);
        uint8_t saved = *ignoreFlag;
        *ignoreFlag = 0;
        g_origChrProxyAddHit(self, hit);
        *ignoreFlag = saved;
    } else {
        g_origChrProxyAddHit(self, hit);
    }
}

inline void __fastcall Hook_ChrProxyHitsCollector_AddHit(void* self, const HknpCollisionResult* hit) {
    const ModConfig& cfg = GetConfigFast();
    if (!cfg.enabled || !cfg.side_pass_through || !hit) {
        g_origChrProxyAddHit(self, hit);
        return;
    }

    void* stelaGeom = GetFriendlyTotemStelaByBodyId(hit->hitBodyId);
    if (!stelaGeom) {
        g_origChrProxyAddHit(self, hit);
        return;
    }

    // 1. Identify the moving character (Collector registry works on ALL threads including deferred jobs!)
    const char* chrSrc = "reg";
    void* chrIns = LookupChrByKey(self);
    if (!chrIns) {
        chrIns = g_tlsMovingChrIns;
        chrSrc = "tls";
    }
    if (!chrIns) {
        chrIns = ResolveChrFromBodyId(hit->queryBodyId);
        chrSrc = "qbody";
    }

    // Unknown or hostile character -> keep full vanilla solid collision!
    if (!chrIns || !IsFriendlyChr(chrIns)) {
        if (cfg.verbose_log && !chrIns) {
            static LogThrottle s_unk;
            if (s_unk.Allow(250, 100)) {
                Log("[Phys:UnknownChrKeep] col=0x%llX bodyId=0x%X qBodyId=0x%X filter=0x%X ny=%.2f",
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(self)),
                    hit->hitBodyId, hit->queryBodyId, hit->hitFilterInfo, hit->normal[1]);
            }
        }
        g_origChrProxyAddHit(self, hit);
        return;
    }

    // 2. Top / Bottom slab check (2-way solid: requires BOTH high |ny| AND height >= top_min_height)
    float relY = 0.0f;
    if (IsStelaTopSlabHit(cfg, stelaGeom, hit, &relY)) {
        if (cfg.verbose_log) {
            static LogThrottle s_top;
            if (s_top.Allow(250, 200)) {
                Log("[Phys:TopKeep] src=%s ny=%.2f relY=%.2f filter=0x%X",
                    chrSrc, hit->normal[1], relY, hit->hitFilterInfo);
            }
        }
        CallOrigChrProxyAddHitForceKeep(self, hit);
        return;
    }

    // 3. Friendly character touching a side face:
    //    - Grounded / rolling / 1-frame step flicker -> ignore hit (free pass-through)
    //    - Airborne (airTime >= wall_jump_min_air_time) OUTSIDE stela -> keep hit (enables Wall-Jump up to top)
    //    - Airborne INSIDE stela -> ignore hit (jumping inside never traps player)
    float chrPos[3]{};
    bool grounded = true;
    float airTime = 0.0f;
    bool hasPhys = GetChrPosGroundedAndAirTime(chrIns, chrPos, grounded, airTime);

    if (cfg.airborne_outside_wall_jump && hasPhys && !grounded && airTime >= cfg.wall_jump_min_air_time) {
        float nx = hit->normal[0];
        float nz = hit->normal[2];
        float nLen = std::sqrt(nx * nx + nz * nz);
        if (nLen > 1e-4f) {
            nx /= nLen;
            nz /= nLen;
            float signedDist = (chrPos[0] - hit->position[0]) * nx +
                               (chrPos[2] - hit->position[2]) * nz;

            // Secondary check against stela center (from hknpBody) so outward normals are unambiguous
            bool fartherThanWall = true;
            uintptr_t bodyAddr = GetHknpBodyAddr(hit->hitBodyId);
            if (bodyAddr) {
                const auto* bpos = reinterpret_cast<const float*>(bodyAddr + OFF_HKNPBODY_POS);
                float dChrSq = (chrPos[0] - bpos[0]) * (chrPos[0] - bpos[0]) +
                               (chrPos[2] - bpos[2]) * (chrPos[2] - bpos[2]);
                float dHitSq = (hit->position[0] - bpos[0]) * (hit->position[0] - bpos[0]) +
                               (hit->position[2] - bpos[2]) * (hit->position[2] - bpos[2]);
                float dChr = std::sqrt(dChrSq);
                float dHit = std::sqrt(dHitSq);
                fartherThanWall = (dChr >= dHit - cfg.outside_plane_margin);
            }

            if (signedDist >= -cfg.outside_plane_margin && fartherThanWall) {
                if (cfg.verbose_log) {
                    static LogThrottle s_wj;
                    if (s_wj.Allow(200, 200)) {
                        Log("[Phys:WallJumpKeep] src=%s ny=%.2f relY=%.2f airT=%.3f signedDist=%.2f filter=0x%X",
                            chrSrc, hit->normal[1], relY, airTime, signedDist, hit->hitFilterInfo);
                    }
                }
                CallOrigChrProxyAddHitForceKeep(self, hit);
                return;
            }
        }
    }

    // Drop side collision hit -> friendly character passes straight through seamlessly!
    if (cfg.verbose_log) {
        static LogThrottle s_pass;
        if (s_pass.Allow(200, 200)) {
            Log("[Phys:SidePass] src=%s gnd=%d airT=%.3f ny=%.2f relY=%.2f qBody=0x%X filter=0x%X",
                chrSrc, grounded ? 1 : 0, airTime, hit->normal[1], relY, hit->queryBodyId, hit->hitFilterInfo);
        }
    }
}

// ============================================================
// Hook 2 & 3: Lock-on LOS & Camera Collision Filtering
// ============================================================
inline void __fastcall Hook_LockCollector_AddHit(void* self, const HknpCollisionResult* hit) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.ignore_lock_on_los && hit && GetFriendlyTotemStelaByBodyId(hit->hitBodyId)) {
        return;
    }
    g_origLockAddHit(self, hit);
}

inline void __fastcall Hook_CamCollector_AddHit(void* self, const HknpCollisionResult* hit) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.ignore_camera_collision && hit && GetFriendlyTotemStelaByBodyId(hit->hitBodyId)) {
        return;
    }
    g_origCamAddHit(self, hit);
}

// ============================================================
// Hook 4: Friendly Bullet Pass-Through (Spells / Incantations / AoW / Bows / Thrown)
// ============================================================
inline bool IsBulletFromFriendly(void* bulletIns) {
    if (!aob::IsValidUserPtr(bulletIns) || !g_fnGetChrInsByHandle || !g_worldChrManPtr) return false;
    uintptr_t wcm = *g_worldChrManPtr;
    if (!aob::IsValidUserPtr(wcm)) return false;

    const auto* handle = reinterpret_cast<const uint64_t*>(
        reinterpret_cast<uintptr_t>(bulletIns) + OFF_BULLET_OWNER_HANDLE);
    void* ownerChr = g_fnGetChrInsByHandle(reinterpret_cast<void*>(wcm), handle);
    return IsFriendlyChr(ownerChr);
}

inline uint8_t __fastcall Hook_BulletCheckStopA(void* bullet, void* hitInfo) {
    void* prev = g_tlsBulletIns;
    g_tlsBulletIns = bullet;
    uint8_t ret = g_origBulletCheckStopA(bullet, hitInfo);
    g_tlsBulletIns = prev;
    return ret;
}

inline uint8_t __fastcall Hook_BulletCheckStopB(void* bullet, void* hitInfo, uint8_t a3) {
    void* prev = g_tlsBulletIns;
    g_tlsBulletIns = bullet;
    uint8_t ret = g_origBulletCheckStopB(bullet, hitInfo, a3);
    g_tlsBulletIns = prev;
    return ret;
}

inline uint8_t __fastcall Hook_BulletDoesAssetBlock(void* bulletState, void* geomInfo) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through && IsFriendlyTotemStelaInfo(geomInfo)) {
        if (g_tlsBulletIns && IsBulletFromFriendly(g_tlsBulletIns)) {
            if (cfg.verbose_log) {
                static std::atomic<uint32_t> s_bul_logs{0};
                if (s_bul_logs.fetch_add(1) < 20) {
                    Log("[Combat:BulletPass] friendly bullet=0x%llX passed through friendly stela",
                        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_tlsBulletIns)));
                }
            }
            return 0; // Do not block / penetrate!
        }
    }
    return g_origBulletDoesBlock(bulletState, geomInfo);
}

inline void* ResolveGeomFromBulletHitInfo(const void* hitInfo) {
    if (!aob::IsValidUserPtr(hitInfo) || !g_fnHitInfoToFieldIns) return nullptr;
    uint64_t handle = *reinterpret_cast<const uint64_t*>(reinterpret_cast<uintptr_t>(hitInfo) + 0x20);
    uint32_t ftype = static_cast<uint32_t>((handle >> 28) & 0xFu);
    // Verified in 0x14034EFF5 / 0x14052CFE8: 6 = CSWorldGeomIns, 8 = CSWorldGeomHitIns
    if (ftype != 6u && ftype != 8u) return nullptr;
    void* obj = g_fnHitInfoToFieldIns(hitInfo);
    if (!aob::IsValidUserPtr(obj)) return nullptr;
    if (ftype == 6u) return obj; // CSWorldGeomIns*
    // ftype == 8u -> CSWorldGeomHitIns* -> +0x18 is CSWorldGeomIns*
    void* geom = *reinterpret_cast<void* const*>(reinterpret_cast<uintptr_t>(obj) + 0x18);
    return aob::IsValidUserPtr(geom) ? geom : nullptr;
}

inline void* ResolveGeomFromGeomHitIns(const void* geomHitIns) {
    if (!aob::IsValidUserPtr(geomHitIns)) return nullptr;
    auto base = reinterpret_cast<uintptr_t>(geomHitIns);
    if (*reinterpret_cast<const uint32_t*>(base + 0x10) != 1u) return nullptr;
    void* geom = *reinterpret_cast<void* const*>(base + 0x18);
    return aob::IsValidUserPtr(geom) ? geom : nullptr;
}

inline uint8_t __fastcall Hook_BulletHitGeomDispatch(void* dmgData, void* geomIns, void* bulletIns) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through &&
        IsFriendlyTotemStela(geomIns) && IsBulletFromFriendly(bulletIns)) {
        if (cfg.verbose_log) {
            static LogThrottle s_bgd;
            if (s_bgd.Allow(250, 100)) {
                Log("[Combat:BulletHitGeomDisp] bypassed wall sparks/VFX/stick for bullet=0x%llX",
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(bulletIns)));
            }
        }
        return 0;
    }
    return g_origBulletHitGeomDisp(dmgData, geomIns, bulletIns);
}

inline uint8_t __fastcall Hook_BulletHitGeomHitDispatch(void* dmgData, void* geomHitIns, void* bulletIns) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through) {
        void* geom = ResolveGeomFromGeomHitIns(geomHitIns);
        if (geom && IsFriendlyTotemStela(geom) && IsBulletFromFriendly(bulletIns)) {
            if (cfg.verbose_log) {
                static LogThrottle s_bghd;
                if (s_bghd.Allow(250, 100)) {
                    Log("[Combat:BulletHitGeomHitDisp] bypassed wall sparks/VFX/stick for bullet=0x%llX",
                        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(bulletIns)));
                }
            }
            return 0;
        }
    }
    return g_origBulletHitGeomHitDisp(dmgData, geomHitIns, bulletIns);
}

inline void __fastcall Hook_BulletOnHit1(void* bullet, void* hitInfo, void* geomIns) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through &&
        IsFriendlyTotemStela(geomIns) && IsBulletFromFriendly(bullet)) {
        if (cfg.verbose_log) {
            static LogThrottle s_h1;
            if (s_h1.Allow(250, 100)) {
                Log("[Combat:BulletOnHit1] suppressed wall VFX/explosion/stick for bullet=0x%llX",
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(bullet)));
            }
        }
        return;
    }
    g_origBulletOnHit1(bullet, hitInfo, geomIns);
}

inline void __fastcall Hook_BulletOnHit2(void* bullet, void* hitInfo, uint8_t a3, uint8_t a4) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through) {
        void* geom = ResolveGeomFromBulletHitInfo(hitInfo);
        if (geom && IsFriendlyTotemStela(geom) && IsBulletFromFriendly(bullet)) {
            if (cfg.verbose_log) {
                static LogThrottle s_h2;
                if (s_h2.Allow(250, 100)) {
                    Log("[Combat:BulletOnHit2] suppressed wall VFX/explosion/stick for bullet=0x%llX",
                        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(bullet)));
                }
            }
            return;
        }
    }
    g_origBulletOnHit2(bullet, hitInfo, a3, a4);
}

inline void __fastcall Hook_BulletOnHit3(void* bullet, void* hitInfo) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && cfg.friendly_bullet_pass_through) {
        void* geom = ResolveGeomFromBulletHitInfo(hitInfo);
        if (geom && IsFriendlyTotemStela(geom) && IsBulletFromFriendly(bullet)) {
            return;
        }
    }
    g_origBulletOnHit3(bullet, hitInfo);
}

// ============================================================
// Hook 5: Friendly Melee Damage Cover & Wall Backlash Bypass
// ============================================================
inline uint8_t __fastcall Hook_DmgManOnHitGeom(void* dmgData, void* geomIns, void* attackerChrIns) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && (cfg.friendly_melee_no_backlash || cfg.friendly_bullet_pass_through) &&
        IsFriendlyTotemStela(geomIns) && IsFriendlyChr(attackerChrIns)) {
        if (cfg.verbose_log) {
            static LogThrottle s_dmg_g;
            if (s_dmg_g.Allow(250, 100)) {
                Log("[Combat:DmgManOnHitGeom] bypassed backlash/impact on friendly stela for attacker=0x%llX",
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(attackerChrIns)));
            }
        }
        return 0;
    }
    return g_origDmgManOnHitGeom(dmgData, geomIns, attackerChrIns);
}

inline uint8_t __fastcall Hook_DmgManOnHitGeomHit(void* dmgData, void* geomHitIns, void* attackerChrIns) {
    const ModConfig& cfg = GetConfigFast();
    if (cfg.enabled && (cfg.friendly_melee_no_backlash || cfg.friendly_bullet_pass_through)) {
        void* geom = ResolveGeomFromGeomHitIns(geomHitIns);
        if (geom && IsFriendlyTotemStela(geom) && IsFriendlyChr(attackerChrIns)) {
            return 0;
        }
    }
    return g_origDmgManOnHitGeomHit(dmgData, geomHitIns, attackerChrIns);
}

inline uint8_t __fastcall Hook_CheckDamageCover(uint64_t fieldInsHandle, void* startPos, void* delta) {
    const ModConfig& cfg = GetConfigFast();
    bool prev = g_tlsInDamageCover;
    if (cfg.enabled && cfg.friendly_melee_ignore_cover) {
        g_tlsInDamageCover = true;
    }
    uint8_t ret = g_origCheckDamageCover(fieldInsHandle, startPos, delta);
    g_tlsInDamageCover = prev;
    return ret;
}

inline void* __fastcall Hook_GetGeomDynamicIns(void* physIns) {
    void* geom = g_origGetGeomDynamicIns(physIns);
    if (g_tlsInDamageCover && geom && IsFriendlyTotemStela(geom)) {
        return nullptr; // Skip friendly stela in isDamageCover loop (still checks real walls behind it)
    }
    return geom;
}

// ============================================================
// Hook 6: Friendly Melee Wall Backlash Bypass (isAttackBacklash)
// ============================================================
inline void __fastcall Hook_WeaponBacklashUpdate(void* backlashMod, uint8_t a2) {
    const ModConfig& cfg = GetConfigFast();
    bool prev = g_tlsFriendlyBacklash;
    if (cfg.enabled && cfg.friendly_melee_no_backlash && aob::IsValidUserPtr(backlashMod)) {
        void* ownerChr = *reinterpret_cast<void* const*>(reinterpret_cast<uintptr_t>(backlashMod) + 0x08);
        if (IsFriendlyChr(ownerChr)) {
            g_tlsFriendlyBacklash = true;
        }
    }
    g_origWeaponBacklashUpd(backlashMod, a2);
    g_tlsFriendlyBacklash = prev;
}

inline void __fastcall Hook_LimitedHitsCollector_AddHit(void* self, const HknpCollisionResult* hit) {
    if (g_tlsFriendlyBacklash && hit && GetFriendlyTotemStelaByBodyId(hit->hitBodyId)) {
        return; // Drop friendly stela hit from friendly weapon bounce sweep
    }
    g_origLimitedAddHit(self, hit);
}

// ============================================================
// Hook 7: Runtime Semi-Transparency (with Dynamic Inside Fade)
// ============================================================
inline uint8_t __fastcall Hook_GeomFadeUpdate(void* fadeMod, void* dtStruct) {
    const ModConfig& cfg = GetConfigFast();
    if (!aob::IsValidUserPtr(fadeMod)) {
        return g_origGeomFadeUpdate(fadeMod, dtStruct);
    }

    auto* geomIns = reinterpret_cast<uint8_t*>(fadeMod) - OFF_GEOMINS_FADE_MOD;
    bool isFriendly = false;
    if (!IsAnyTotemStela(geomIns, isFriendly)) {
        return g_origGeomFadeUpdate(fadeMod, dtStruct);
    }

    // Track every active Totem Stela (both friendly and hostile) for physics phase-through control
    const auto* gPos = reinterpret_cast<const float*>(geomIns + OFF_GEOMINS_WORLD_POS);
    RecordActiveStela(geomIns, gPos, isFriendly);

    if (!cfg.enabled || !cfg.semi_transparent || !isFriendly) {
        return g_origGeomFadeUpdate(fadeMod, dtStruct);
    }

    float targetAlpha = cfg.normal_alpha;

    // Check if local player is inside the stela footprint for extra fade
    void* mainPlayer = GetMainPlayer();
    if (mainPlayer) {
        float pPos[3]{};
        bool grounded = false;
        if (GetChrPosAndGrounded(mainPlayer, pPos, grounded)) {
            if (std::isfinite(gPos[0]) && std::isfinite(gPos[1]) && std::isfinite(gPos[2])) {
                float dx = pPos[0] - gPos[0];
                float dz = pPos[2] - gPos[2];
                float dy = pPos[1] - gPos[1];
                float distXZ = std::sqrt(dx * dx + dz * dz);
                if (distXZ <= cfg.inside_radius && dy >= -0.8f && dy <= cfg.inside_height) {
                    targetAlpha = cfg.inside_alpha;
                }
            }
        }
    }

    auto* fadeBytes = reinterpret_cast<uint8_t*>(fadeMod);
    auto* chan1 = reinterpret_cast<float*>(fadeBytes + 0x74); // CSWorldGeomIns + 0x304
    auto* outAlpha = reinterpret_cast<float*>(fadeBytes + 0x0C);
    auto* outRate  = reinterpret_cast<float*>(fadeBytes + 0x60);

    float prevAlpha = *outAlpha;
    *chan1 = targetAlpha;

    uint8_t dirty = g_origGeomFadeUpdate(fadeMod, dtStruct);

    // Ensure final rendered alpha does not exceed targetAlpha (while preserving engine fade-in/fade-out below it)
    if (*outAlpha > targetAlpha) {
        *outAlpha = targetAlpha;
    }
    if (*outRate > targetAlpha) {
        *outRate = targetAlpha;
    }
    if (std::fabs(*outAlpha - prevAlpha) > 0.002f) {
        dirty = 1;
    }

    if (cfg.verbose_log) {
        static std::atomic<uint32_t> s_vis_logs{0};
        if (s_vis_logs.fetch_add(1) < 10) {
            Log("[Visual:Fade] geom=0x%llX target=%.2f outAlpha=%.2f outRate=%.2f dirty=%u",
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(geomIns)),
                targetAlpha, *outAlpha, *outRate, static_cast<unsigned>(dirty));
        }
    }

    return dirty;
}

// ============================================================
// Initialization & Hot-Reload Background Loop
// ============================================================
template <typename Fn>
inline bool InstallHook(const char* name, uintptr_t addr, LPVOID detour, Fn* origOut) {
    if (!addr) {
        Log("[Init] WARN: %s not found by AOB.", name);
        return false;
    }
    MH_STATUS st = MH_CreateHook(reinterpret_cast<LPVOID>(addr), detour, reinterpret_cast<LPVOID*>(origOut));
    if (st != MH_OK) {
        Log("[Init] ERROR: MH_CreateHook failed for %s @ 0x%llX (status=%d)",
            name, static_cast<unsigned long long>(addr), static_cast<int>(st));
        return false;
    }
    st = MH_EnableHook(reinterpret_cast<LPVOID>(addr));
    if (st != MH_OK) {
        Log("[Init] ERROR: MH_EnableHook failed for %s @ 0x%llX (status=%d)",
            name, static_cast<unsigned long long>(addr), static_cast<int>(st));
        return false;
    }
    Log("[Init] Hooked %-36s @ 0x%llX", name, static_cast<unsigned long long>(addr));
    return true;
}

inline bool InitHooks() {
    uintptr_t a_chrProxyAdd      = 0;
    uintptr_t a_allHitsAdd       = 0;
    uintptr_t a_lockAdd          = 0;
    uintptr_t a_camAdd           = 0;
    uintptr_t a_limitedAdd       = 0;
    uintptr_t a_step1            = 0;
    uintptr_t a_step2            = 0;
    uintptr_t a_step3            = 0;
    uintptr_t a_step4            = 0;
    uintptr_t a_setIgnoreStela   = 0;
    uintptr_t a_updatePhase      = 0;
    uintptr_t a_checkSupport     = 0;
    uintptr_t a_bulStopA         = 0;
    uintptr_t a_bulStopB         = 0;
    uintptr_t a_bulDoesBlock     = 0;
    uintptr_t a_bulOnHit1        = 0;
    uintptr_t a_bulOnHit2        = 0;
    uintptr_t a_bulOnHit3        = 0;
    uintptr_t a_bulHitGeomDisp   = 0;
    uintptr_t a_bulHitGeomHitDsp = 0;
    uintptr_t a_dmgOnHitGeom     = 0;
    uintptr_t a_dmgOnHitGeomHit  = 0;
    uintptr_t a_hitInfoToPtr     = 0;
    uintptr_t a_dmgCover         = 0;
    uintptr_t a_backlashUpd      = 0;
    uintptr_t a_geomFadeUpd      = 0;
    uintptr_t a_getGeomDyn       = 0;
    uintptr_t a_getAnyGeom       = 0;
    uintptr_t a_bodyToPhys       = 0;
    uintptr_t a_getChrByHdl      = 0;
    uintptr_t a_getTeamType      = 0;
    uintptr_t a_isHostile        = 0;
    uintptr_t a_isMainPlayer     = 0;
    uintptr_t a_soloParamPat     = 0;

    for (int attempt = 0; attempt < 20; ++attempt) {
        if (!a_chrProxyAdd)      a_chrProxyAdd      = aob::ScanText("48 89 5C 24 08 57 48 83 EC 20 80 B9 30 05 00 00 00");
        if (!a_allHitsAdd)       a_allHitsAdd       = aob::ScanText("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B F2 48 8B F9 E8 ?? ?? ?? ?? 44 8B 4F 38");
        if (!a_lockAdd)          a_lockAdd          = aob::ScanText("48 89 5C 24 08 57 48 83 EC 20 8B 42 48 4C 8D 44 24 40");
        if (!a_camAdd)           a_camAdd           = aob::ScanText("48 89 5C 24 18 57 48 83 EC 20 F3 0F 10 4A 20 48 8B DA 0F 10 41 10 48 8B F9 0F C6 C9 00 0F 2E C1 0F 86 ?? ?? ?? ?? E9 ?? ?? ?? ??");
        if (!a_limitedAdd)       a_limitedAdd       = aob::ScanText("40 53 56 57 48 83 EC 30 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 28 48 8B F2");
        if (!a_step1)            a_step1            = aob::ScanText("48 89 5C 24 18 48 89 74 24 20 55 57 41 56 48 8D AC 24 F0 FB FF FF");
        if (!a_step2)            a_step2            = aob::ScanText("48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 48 81 EC 80 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 48 8B 3D ?? ?? ?? ??");
        if (!a_step3)            a_step3            = aob::ScanText("48 89 5C 24 10 48 89 74 24 18 55 57 41 56 48 8D AC 24 E0 FB FF FF 48 81 EC 20 05 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 10 04 00 00 49 8B F8");
        if (!a_step4)            a_step4            = aob::ScanText("48 89 5C 24 10 48 89 74 24 18 55 57 41 56 48 8D AC 24 E0 FB FF FF 48 81 EC 20 05 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 10 04 00 00 49 8B F1");
        if (!a_setIgnoreStela)   a_setIgnoreStela   = aob::ScanText("48 89 5C 24 08 57 48 83 EC 20 48 8B D9 0F B6 FA 48 8B 89 B0 00 00 00 48 85 C9 74 05");
        if (!a_updatePhase)      a_updatePhase      = aob::ScanText("48 89 5C 24 18 55 48 83 EC 20 48 8B D9 48 8B EA 48 8B 89 A8 00 00 00 48 85 C9 0F 84 39 01 00 00 48 89 7C 24 38 E8 ?? ?? ?? ?? 80 BB F1 04 00 00 00 74 65");
        if (!a_checkSupport)     a_checkSupport     = aob::ScanText("48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 55 41 57 48 8D 6C 24 A0");
        if (!a_bulStopA)         a_bulStopA         = aob::ScanText("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 44 8B 89 90 00 00 00");
        if (!a_bulStopB)         a_bulStopB         = aob::ScanText("48 89 5C 24 18 48 89 6C 24 20 56 57 41 56 48 81 EC D0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 C0 00 00 00 44 8B 91 90 00 00 00");
        if (!a_bulDoesBlock)     a_bulDoesBlock     = aob::ScanText("48 8B 42 08 4C 8B C1 48 85 C0 74 07 0F B6 80 DA 00 00 00");
        if (!a_bulOnHit1)        a_bulOnHit1        = aob::ScanText("4C 8B DC 53 48 81 EC B0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00");
        if (!a_bulOnHit2)        a_bulOnHit2        = aob::ScanText("48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 20 45 0F B6 F9");
        if (!a_bulOnHit3)        a_bulOnHit3        = aob::ScanText("48 89 5C 24 08 57 48 83 EC 20 44 8B 89 90 00 00 00");
        if (!a_bulHitGeomDisp)   a_bulHitGeomDisp   = aob::ScanText("48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 81 EC E0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 D0 00 00 00 49 8B F0 4C 8B FA 48 8B E9 32 DB");
        if (!a_bulHitGeomHitDsp) a_bulHitGeomHitDsp = aob::ScanText("48 89 5C 24 20 55 56 57 41 56 41 57 48 81 EC B0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 A0 00 00 00 40 32 FF 41 B7 01");
        if (!a_dmgOnHitGeom)     a_dmgOnHitGeom     = aob::ScanText("48 89 5C 24 20 55 56 57 41 56 41 57 48 83 EC 70 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 60 49 8B F8");
        if (!a_dmgOnHitGeomHit)  a_dmgOnHitGeomHit  = aob::ScanText("48 89 5C 24 20 55 56 57 48 83 EC 50 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 40 48 8B FA 48 8B F1");
        if (!a_hitInfoToPtr)     a_hitInfoToPtr     = aob::ScanText("48 8B 49 20 E9 ?? ?? ?? ?? 8B CA E9 ?? ?? ?? ??");
        if (!a_dmgCover)         a_dmgCover         = aob::ScanText("48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 D0 FB FF FF");
        if (!a_backlashUpd)      a_backlashUpd      = aob::ScanText("48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D A8 D8 F8 FF FF");
        if (!a_geomFadeUpd)      a_geomFadeUpd      = aob::ScanText("48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 50 0F 29 74 24 40 0F 29 7C 24 30 48 8B F9");
        if (!a_getGeomDyn)       a_getGeomDyn       = aob::ScanText("33 C0 66 83 79 08 05 75 13 48 8B 51 10 48 85 D2 74 0A 38 82 90 01 00 00 48 0F 44 C2 C3 90 66 48 33 C0");
        if (!a_getAnyGeom)       a_getAnyGeom       = aob::ScanText("0F B7 41 08 66 83 F8 05 75 05 48 8B 41 10 C3 66 83 F8 06 75 09 48 8B 41 10 48 8B 40 18 C3 33 C0 C3 48 89 6C 24 F8");
        if (!a_bodyToPhys)       a_bodyToPhys       = aob::ScanText("40 53 48 83 EC 20 8B C1 8B D9 25 FF FF FF 00 3D FF FF FF 00 74 5D");
        if (!a_getChrByHdl)      a_getChrByHdl      = aob::ScanText("48 89 5C 24 18 56 48 83 EC 20 83 3A FF 48 8B DA 48 8B F1 0F 84 ?? ?? ?? ?? 48 8B 12 48 8B C2 48 C1 E8 1C 24 0F 3C 01 0F 85 ?? ?? ?? ?? 48 8B C2 48 89 7C 24 30");
        if (!a_getTeamType)      a_getTeamType      = aob::ScanText("48 89 5C 24 10 57 48 83 EC 20 0F B6 41 74 48 8B F9");
        if (!a_isHostile)        a_isHostile        = aob::ScanText("40 56 48 83 EC 30 48 8B F2 48 85 C9 74 71 48 85 D2 74 6C 48 3B CA 48 89 5C 24 28 48 8D 54 24 40 48 89 7C 24 20 0F 94 C3 66 C7 44 24 58 01 00");
        if (!a_isMainPlayer)     a_isMainPlayer     = aob::ScanText("48 8B 05 ?? ?? ?? ?? 48 85 C0 74 0C 48 39 88 E8 74 01 00");
        if (!a_soloParamPat)     a_soloParamPat     = aob::ScanText("48 8B 0D ?? ?? ?? ?? 45 33 C0 BA BA 00 00 00 E8 ?? ?? ?? ?? 48 8B E8 48 85 C0 74 4F");

        if (a_chrProxyAdd && a_allHitsAdd && a_lockAdd && a_camAdd && a_limitedAdd &&
            a_step1 && a_step2 && a_step3 && a_step4 && a_setIgnoreStela && a_updatePhase && a_checkSupport &&
            a_bulStopA && a_bulStopB && a_bulDoesBlock &&
            a_bulOnHit1 && a_bulOnHit2 && a_bulOnHit3 &&
            a_bulHitGeomDisp && a_bulHitGeomHitDsp &&
            a_dmgOnHitGeom && a_dmgOnHitGeomHit && a_hitInfoToPtr &&
            a_dmgCover && a_backlashUpd && a_geomFadeUpd &&
            a_getGeomDyn && a_getAnyGeom && a_bodyToPhys &&
            a_getChrByHdl && a_getTeamType && a_isHostile &&
            a_isMainPlayer && a_soloParamPat) {
            break;
        }
        Sleep(250);
    }

    auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    Log("[Init] Module Base = 0x%llX", static_cast<unsigned long long>(base));

    g_fnBodyIdToPhysIns       = reinterpret_cast<FnBodyIdToPhysIns>(a_bodyToPhys);
    g_fnGetAnyWorldGeomIns    = reinterpret_cast<FnGetAnyWorldGeomIns>(a_getAnyGeom);
    g_fnGetChrInsByHandle     = reinterpret_cast<FnGetChrInsByHandle>(a_getChrByHdl);
    g_fnChrInsGetTeamType     = reinterpret_cast<FnChrInsGetTeamType>(a_getTeamType);
    g_fnTeamRelationIsHostile = reinterpret_cast<FnTeamRelationIsHostile>(a_isHostile);
    g_fnChrInsIsMainPlayer    = reinterpret_cast<FnChrInsIsMainPlayer>(a_isMainPlayer);
    g_fnHitInfoToFieldIns     = reinterpret_cast<FnHitInfoToFieldIns>(a_hitInfoToPtr);

    if (a_isMainPlayer) {
        g_worldChrManPtr = reinterpret_cast<uintptr_t*>(aob::ResolveRip(a_isMainPlayer, 3, 7));
        Log("[Init] WorldChrMan*         = 0x%llX (RVA 0x%llX)",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_worldChrManPtr)),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_worldChrManPtr) - base));
    }
    if (a_bodyToPhys) {
        g_havokManPtr = reinterpret_cast<uintptr_t*>(aob::ResolveRip(a_bodyToPhys + 0x16, 3, 7));
        Log("[Init] CSHavokMan*          = 0x%llX (RVA 0x%llX)",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_havokManPtr)),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_havokManPtr) - base));
    }
    if (a_soloParamPat) {
        g_soloParamRepoPtr = reinterpret_cast<uintptr_t*>(aob::ResolveRip(a_soloParamPat, 3, 7));
        Log("[Init] SoloParamRepository* = 0x%llX (RVA 0x%llX)",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_soloParamRepoPtr)),
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g_soloParamRepoPtr) - base));
    }

    if (MH_Initialize() != MH_OK) {
        Log("[Init] ERROR: MH_Initialize failed.");
        return false;
    }

    int hooked = 0;
    hooked += InstallHook("CSCharacterProxyHitsCollector::addHit", a_chrProxyAdd,      reinterpret_cast<LPVOID>(&Hook_ChrProxyHitsCollector_AddHit), &g_origChrProxyAddHit) ? 1 : 0;
    hooked += InstallHook("hknpAllHitsCollector::addHit",          a_allHitsAdd,       reinterpret_cast<LPVOID>(&Hook_AllHitsCollector_AddHit),      &g_origAllHitsAddHit) ? 1 : 0;
    hooked += InstallHook("CSAnyHitCollectorForLock::addHit",      a_lockAdd,          reinterpret_cast<LPVOID>(&Hook_LockCollector_AddHit),          &g_origLockAddHit) ? 1 : 0;
    hooked += InstallHook("CSClosestHitCollectorForCam::addHit",   a_camAdd,           reinterpret_cast<LPVOID>(&Hook_CamCollector_AddHit),           &g_origCamAddHit) ? 1 : 0;
    hooked += InstallHook("CSLimitedHitsCollector::addHit",        a_limitedAdd,       reinterpret_cast<LPVOID>(&Hook_LimitedHitsCollector_AddHit),   &g_origLimitedAddHit) ? 1 : 0;
    hooked += InstallHook("CSPhysChrProxy::Step1",                 a_step1,            reinterpret_cast<LPVOID>(&Hook_ChrProxyStep1),                 &g_origChrProxyStep1) ? 1 : 0;
    hooked += InstallHook("CSPhysChrProxy::Step2",                 a_step2,            reinterpret_cast<LPVOID>(&Hook_ChrProxyStep2),                 &g_origChrProxyStep2) ? 1 : 0;
    hooked += InstallHook("CSPhysChrProxy::Step3",                 a_step3,            reinterpret_cast<LPVOID>(&Hook_ChrProxyStep3),                 &g_origChrProxyStep3) ? 1 : 0;
    hooked += InstallHook("CSPhysChrProxy::Step4",                 a_step4,            reinterpret_cast<LPVOID>(&Hook_ChrProxyStep4),                 &g_origChrProxyStep4) ? 1 : 0;
    hooked += InstallHook("CSPhysChrProxy::SetIgnoreStela",        a_setIgnoreStela,   reinterpret_cast<LPVOID>(&Hook_ProxySetIgnoreStela),           &g_origProxySetIgnoreStela) ? 1 : 0;
    hooked += InstallHook("CSChrPhysicsModule::UpdateStelaPhase",  a_updatePhase,      reinterpret_cast<LPVOID>(&Hook_UpdateStelaPhaseThrough),       &g_origUpdateStelaPhase) ? 1 : 0;
    hooked += InstallHook("hknpCharacterProxy::checkSupport",      a_checkSupport,     reinterpret_cast<LPVOID>(&Hook_ChrProxyCheckSupport),          &g_origChrProxyCheckSupport) ? 1 : 0;
    hooked += InstallHook("BulletCheckStop_A",                     a_bulStopA,         reinterpret_cast<LPVOID>(&Hook_BulletCheckStopA),              &g_origBulletCheckStopA) ? 1 : 0;
    hooked += InstallHook("BulletCheckStop_B",                     a_bulStopB,         reinterpret_cast<LPVOID>(&Hook_BulletCheckStopB),              &g_origBulletCheckStopB) ? 1 : 0;
    hooked += InstallHook("BulletDoesAssetBlock",                  a_bulDoesBlock,     reinterpret_cast<LPVOID>(&Hook_BulletDoesAssetBlock),          &g_origBulletDoesBlock) ? 1 : 0;
    hooked += InstallHook("BulletOnHit_1",                         a_bulOnHit1,        reinterpret_cast<LPVOID>(&Hook_BulletOnHit1),                  &g_origBulletOnHit1) ? 1 : 0;
    hooked += InstallHook("BulletOnHit_2",                         a_bulOnHit2,        reinterpret_cast<LPVOID>(&Hook_BulletOnHit2),                  &g_origBulletOnHit2) ? 1 : 0;
    hooked += InstallHook("BulletOnHit_3",                         a_bulOnHit3,        reinterpret_cast<LPVOID>(&Hook_BulletOnHit3),                  &g_origBulletOnHit3) ? 1 : 0;
    hooked += InstallHook("BulletHitGeom_Dispatch",                a_bulHitGeomDisp,   reinterpret_cast<LPVOID>(&Hook_BulletHitGeomDispatch),         &g_origBulletHitGeomDisp) ? 1 : 0;
    hooked += InstallHook("BulletHitGeomHit_Dispatch",             a_bulHitGeomHitDsp, reinterpret_cast<LPVOID>(&Hook_BulletHitGeomHitDispatch),      &g_origBulletHitGeomHitDisp) ? 1 : 0;
    hooked += InstallHook("DmgMan::OnHitGeom",                     a_dmgOnHitGeom,     reinterpret_cast<LPVOID>(&Hook_DmgManOnHitGeom),               &g_origDmgManOnHitGeom) ? 1 : 0;
    hooked += InstallHook("DmgMan::OnHitGeomHit",                  a_dmgOnHitGeomHit,  reinterpret_cast<LPVOID>(&Hook_DmgManOnHitGeomHit),            &g_origDmgManOnHitGeomHit) ? 1 : 0;
    hooked += InstallHook("CheckDamageCover",                      a_dmgCover,         reinterpret_cast<LPVOID>(&Hook_CheckDamageCover),              &g_origCheckDamageCover) ? 1 : 0;
    hooked += InstallHook("GetGeomDynamicIns",                     a_getGeomDyn,       reinterpret_cast<LPVOID>(&Hook_GetGeomDynamicIns),             &g_origGetGeomDynamicIns) ? 1 : 0;
    hooked += InstallHook("WeaponBacklashUpdate",                  a_backlashUpd,      reinterpret_cast<LPVOID>(&Hook_WeaponBacklashUpdate),          &g_origWeaponBacklashUpd) ? 1 : 0;
    hooked += InstallHook("GeomFadeUpdate",                        a_geomFadeUpd,      reinterpret_cast<LPVOID>(&Hook_GeomFadeUpdate),                &g_origGeomFadeUpdate) ? 1 : 0;

    Log("[Init] Installed %d / 26 hooks.", hooked);
    return hooked > 0;
}

inline void RunConfigWatchLoop() {
    while (g_running.load(std::memory_order_relaxed)) {
        Sleep(1000);
        if (!g_running.load(std::memory_order_relaxed)) break;

        // Warm up Totem Stela param row lookup once params are loaded
        if (!g_stelaParamRow.load(std::memory_order_acquire)) {
            GetTotemStelaParamRow();
        }

        const ModConfig& cfg = GetConfigFast();
        if (!cfg.auto_reload) continue;

        FILETIME ft{};
        if (QueryFileWriteTime(g_cfg_path, ft)) {
            if (!g_cfg_has_mtime ||
                ft.dwLowDateTime != g_cfg_last_write.dwLowDateTime ||
                ft.dwHighDateTime != g_cfg_last_write.dwHighDateTime) {
                ReloadConfig("hot_reload");
            }
        }
    }
}

} // namespace stela
