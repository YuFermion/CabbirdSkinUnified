#include "companion_rig_guard.hpp"
#include "outfit_engine.hpp"
#include "plugin_metadata.hpp"
#include "settings.hpp"
#include "story_diagnostics.hpp"

#include <cabbird/sdk/cpp.hpp>
#include <cabbird/sdk/localization.hpp>
#include <cabbird/sdk/services/game_lifecycle.h>
#include <cabbird/sdk/services/unity_method_hook.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using cabbird::sdk::Ok;
using cabbird::sdk::StringView;
using cabbird::sdk::Succeeded;
using namespace skin_unified;

CabbirdStatusV1 MakeStatus(std::uint32_t code) noexcept {
    return {code, 0u, {nullptr, 0u}};
}

#define HAS_UI_FIELD(table, field) \
    ((table) != nullptr && \
     (table)->struct_size >= offsetof(CabbirdUiServiceV1, field) + sizeof((table)->field) && \
     (table)->field != nullptr)

struct MethodHookSlot {
    CabbirdUnityMethodHookInfoV1 info{sizeof(info)};
    std::uintptr_t passthrough{};
    const CabbirdMethodInfoV1* method{};
    bool attempted{};
};

struct MethodHookLease final {
    const CabbirdUnityMethodHookServiceV1* service{};
    CabbirdGenerationHandleV1 lease{};

    MethodHookLease(const CabbirdUnityMethodHookServiceV1* hooks, CabbirdGenerationHandleV1 hookHandle) noexcept
        : service(hooks) {
        if (service && service->begin_callback && hookHandle.id != 0u) {
            if (!Succeeded(service->begin_callback(service->user, hookHandle, &lease))) {
                lease = {};
            }
        }
    }
    MethodHookLease(const MethodHookLease&) = delete;
    MethodHookLease& operator=(const MethodHookLease&) = delete;
    ~MethodHookLease() {
        if (service && service->end_callback && lease.id != 0u) {
            static_cast<void>(service->end_callback(service->user, lease));
        }
    }
    [[nodiscard]] explicit operator bool() const noexcept { return lease.id != 0u; }
};

struct Context {
    explicit Context(const CabbirdHostApiV1* host) : text(host) {}

    cabbird::sdk::Localizer text;
    SettingsStore store;
    Settings settings{};
    std::mutex settingsMutex;

    const CabbirdCoreServiceV1* core{};
    const CabbirdUiServiceV1* ui{};
    const CabbirdWindowServiceV1* windows{};
    const CabbirdIl2CppServiceV2* il2cpp{};
    const CabbirdGameLifecycleServiceV1* lifecycle{};
    const CabbirdUnityMethodHookServiceV1* methodHooks{};

    CabbirdGenerationHandleV1 window{};
    CabbirdGenerationHandleV1 stopCleanup{};

    // Protagonist story trigger hooks
    MethodHookSlot tryCreateHook{};
    MethodHookSlot setMainPlayerHook{};

    // Companion hero skin hooks (Story ResStream, CharacterActor, RuntimeHelper, ResManager)
    MethodHookSlot resUnitLoadHook{};
    MethodHookSlot charActorAutoLoadHook{};
    MethodHookSlot charActorInitHook{};
    MethodHookSlot storyRealHeroPathHook{};
    MethodHookSlot storyResMgrLoadHook{};

    // Companion hero skin hooks (DormProcess)
    MethodHookSlot dormCharActorInitHook{};
    MethodHookSlot dormRealHeroPathHook{};
    MethodHookSlot dormResMgrLoadHook{};

    // Companion hero skin hook (World Quest Hero NPC / NpcDialog)
    MethodHookSlot npcDataModePathHook{};

    // Companion rig rest-pose & MagicaCloth2 hooks
    MethodHookSlot charActorSetCharHook{};
    MethodHookSlot charResUnitMountedHook{};
    MethodHookSlot dormSetCharHook{};
    MethodHookSlot clothUpdateHook{};

    OutfitEngine engine;
    CompanionRigGuard rigGuard;

    std::atomic<bool> running{};
    std::atomic<DWORD> gameThreadId{};
    std::atomic<bool> storySignalPending{};
    std::atomic<bool> forceReapplyPending{};
    std::atomic<bool> dumpDiagPending{};

    // Diagnostics clipboard/log handoff (Game thread -> UI thread)
    std::mutex diagReportMutex;
    std::string pendingClipboardReport;
    std::atomic<bool> clipboardCopyPending{};
    std::atomic<std::uint32_t> lastDiagLineCount{};
    std::atomic<bool> lastDiagClipboardOk{};
    std::uint32_t rigFallbackTickCounter{};

    // Lock-free cached setting flags for ultra-fast detour guards
    std::atomic<bool> flagEnabled{true};
    std::atomic<bool> flagSyncHeroSkins{true};
    std::atomic<bool> flagIncludeDorm{true};
    std::atomic<bool> flagSyncWorldNpcs{true};
    std::atomic<bool> flagFixCompanionPose{true};
    std::atomic<bool> flagEnableCompanionCloth{true};
    std::atomic<bool> flagFullCompanionCloth{true};

    std::mutex statusMutex;
    RuntimeSnapshot status{};

    std::mutex logMutex;
    std::string lastWarning;
};

std::atomic<Context*> g_active{};

void LogWarningOnce(Context& c, std::string_view message) noexcept {
    if (message.empty() || !c.core || !c.core->log) return;
    try {
        std::scoped_lock lock(c.logMutex);
        if (c.lastWarning == message) return;
        c.lastWarning = std::string(message);
        const std::string line = "Story Outfit Sync: " + c.lastWarning;
        c.core->log(c.core->user, CABBIRD_CORE_LOG_LEVEL_V1_WARNING, StringView(line));
    } catch (...) {}
}

void LogInfoChunks(Context& c, std::string_view report) noexcept {
    if (report.empty() || !c.core || !c.core->log) return;
    try {
        constexpr std::size_t kMaxChunk = 1800u;
        std::size_t pos = 0u;
        while (pos < report.size()) {
            std::size_t end = (pos + kMaxChunk < report.size()) ? (pos + kMaxChunk) : report.size();
            if (end < report.size()) {
                const auto nl = report.rfind('\n', end);
                if (nl != std::string_view::npos && nl > pos) {
                    end = nl + 1u;
                }
            }
            const auto chunk = report.substr(pos, end - pos);
            if (!chunk.empty()) {
                c.core->log(c.core->user, CABBIRD_CORE_LOG_LEVEL_V1_INFO, StringView(chunk));
            }
            pos = end;
        }
    } catch (...) {}
}

bool CopyUtf8ToClipboard(std::string_view utf8) noexcept {
    if (utf8.empty()) return false;
    try {
        const int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if (wlen <= 0) return false;
        const std::size_t bytes = (static_cast<std::size_t>(wlen) + 1u) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (!hMem) return false;
        auto* dst = static_cast<wchar_t*>(GlobalLock(hMem));
        if (!dst) {
            GlobalFree(hMem);
            return false;
        }
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), dst, wlen);
        dst[wlen] = L'\0';
        GlobalUnlock(hMem);
        if (!OpenClipboard(nullptr)) {
            GlobalFree(hMem);
            return false;
        }
        EmptyClipboard();
        const bool ok = SetClipboardData(CF_UNICODETEXT, hMem) != nullptr;
        CloseClipboard();
        if (!ok) GlobalFree(hMem);
        return ok;
    } catch (...) {
        return false;
    }
}

bool MatchesHookMethod(const MethodHookSlot& slot, const CabbirdMethodInfoV1* method) noexcept {
    return (slot.info.flags & CABBIRD_UNITY_METHOD_HOOK_V1_INTERPRETED) == 0u ||
           (method != nullptr && method == slot.method);
}

bool CanRunGameDetour(const Context& c, const MethodHookSlot& slot, const CabbirdMethodInfoV1* method) noexcept {
    return MatchesHookMethod(slot, method) && c.running.load(std::memory_order_acquire) &&
           GetCurrentThreadId() == c.gameThreadId.load(std::memory_order_acquire);
}

// ============================================================================
// Protagonist signal detours (Phase 1)
// ============================================================================

using TryCreateMainPlayerFn = void(CABBIRD_CALL*)(rt::Object*, const CabbirdMethodInfoV1*);
using SetMainPlayerFn = void(CABBIRD_CALL*)(rt::Object*, rt::Object*, const CabbirdMethodInfoV1*);

void CABBIRD_CALL TryCreateMainPlayerDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<TryCreateMainPlayerFn>(c->tryCreateHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->tryCreateHook.info.handle);
    if (!lease) {
        original(self, method);
        return;
    }

    const bool matches = CanRunGameDetour(*c, c->tryCreateHook, method);
    original(self, method);
    if (matches) {
        c->storySignalPending.store(true, std::memory_order_release);
    }
}

void CABBIRD_CALL SetMainPlayerDetour(rt::Object* self, rt::Object* playGo,
                                      const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<SetMainPlayerFn>(c->setMainPlayerHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->setMainPlayerHook.info.handle);
    if (!lease) {
        original(self, playGo, method);
        return;
    }

    const bool matches = CanRunGameDetour(*c, c->setMainPlayerHook, method);
    original(self, playGo, method);
    if (matches) {
        c->storySignalPending.store(true, std::memory_order_release);
    }
}

// ============================================================================
// Companion hero skin runtime helpers (executed inside methodHooks->with_runtime)
// ============================================================================

bool IsUnityAliveInRuntime(rt::Runtime& r, rt::Object* obj) noexcept {
    if (!obj) return false;
    try {
        const auto* opImp = r.TryMethod(OutfitEngine::kUnityObject, "op_Implicit", "System.Boolean",
                                        {OutfitEngine::kUnityObject}, true);
        if (!opImp) return true;
        return r.Value<bool>(r.Invoke(opImp, nullptr, {obj}));
    } catch (...) {
        return false;
    }
}

// 1. StoryResUnit.Load prepare / restore
struct ResUnitSwapPayload {
    Context* context{};
    rt::Object* unit{};
    bool didSwapEntryPath{};
    std::string origSourcePath;
};

CabbirdStatusV1 CABBIRD_CALL PrepareResUnitLoad(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<ResUnitSwapPayload*>(raw);
    if (!api || !p.context || !p.unit) return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    try {
        rt::Runtime r(*api);
        auto* charUnitCls = r.TryClass(OutfitEngine::kCharResUnit);
        if (!charUnitCls || !r.Is(p.unit, charUnitCls)) return Ok();
        if (auto* mainUnitCls = r.TryClass(OutfitEngine::kMainPlayerResUnit); mainUnitCls && r.Is(p.unit, mainUnitCls)) {
            return Ok();
        }

        auto* fEntry = r.TryField(OutfitEngine::kStoryResUnit, "entry", OutfitEngine::kStoryResEntry);
        auto* fRealPath = r.TryField(OutfitEngine::kStoryResUnit, "realPath", "System.String");
        auto* fSourcePath = r.TryField(OutfitEngine::kStoryResEntry, "sourcePath", "System.String");
        if (!fEntry || !fSourcePath) return Ok();

        auto* entry = r.Read<rt::Object*>(p.unit, fEntry);
        if (!entry) return Ok();

        if (auto* charEntryCls = r.TryClass(OutfitEngine::kCharResEntry); charEntryCls && r.Is(entry, charEntryCls)) {
            if (auto* fMain = r.TryField(charEntryCls, "isMainPlayer", "System.Boolean")) {
                if (r.Read<bool>(entry, fMain)) return Ok();
            }
        }

        std::string sourcePath;
        if (auto* sObj = r.Read<rt::Object*>(entry, fSourcePath)) {
            if (auto s = r.View().ReadString(sObj)) sourcePath = *s;
        }
        std::string realPath;
        if (fRealPath) {
            if (auto* rObj = r.Read<rt::Object*>(p.unit, fRealPath)) {
                if (auto s = r.View().ReadString(rObj)) realPath = *s;
            }
        }

        const std::string& probePath = !sourcePath.empty() ? sourcePath : realPath;
        if (probePath.empty()) return Ok();

        const auto match = p.context->engine.HeroSkins().MatchPath(probePath);
        if (!match) return Ok();

        const auto verified = HeroSkinRegistry::VerifyReplacementPath(r, probePath, *match);
        if (!verified || verified->empty() || *verified == probePath) return Ok();

        auto* newStr = r.String(*verified);
        if (!sourcePath.empty()) {
            p.origSourcePath = sourcePath;
            r.SetRef(entry, fSourcePath, newStr);
            p.didSwapEntryPath = true;
        }
        if (fRealPath && !realPath.empty()) {
            r.SetRef(p.unit, fRealPath, newStr);
        }
        std::string note;
        try {
            int underBp = -1;
            if (auto* fBp = r.TryField(OutfitEngine::kStoryResEntry, "isUnderBPlus", "System.Boolean")) {
                underBp = r.Read<bool>(entry, fBp) ? 1 : 0;
            }
            note = "bp=" + std::to_string(underBp);
            if (auto* fOv = r.TryField(OutfitEngine::kStoryResEntry, "overrides", "@value")) {
                if (auto* ovBox = r.FieldBox(entry, fOv)) {
                    auto* oc = r.ClassOf(ovBox);
                    auto cnt = [&](const char* fn) {
                        auto* f = r.TryField(oc, fn, "@ref");
                        return f ? diag_detail::CollectionCount(r, r.Read<rt::Object*>(ovBox, f)) : -1;
                    };
                    note += ",ov=" + std::to_string(cnt("removedComponents")) + "/" +
                            std::to_string(cnt("enabledStates")) + "/" + std::to_string(cnt("childStates")) + "/" +
                            std::to_string(cnt("addedComponents"));
                }
            }
        } catch (...) {}
        p.context->engine.HeroSkins().RecordSwap(match->heroId, match->skinUnitId, match->skinStem,
                                                 "StoryResUnit.Load", match->defaultUnitId, probePath, *verified,
                                                 note);
    } catch (...) {}
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL RestoreResUnitLoad(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<ResUnitSwapPayload*>(raw);
    if (!api || !p.unit || !p.didSwapEntryPath) return Ok();
    try {
        rt::Runtime r(*api);
        auto* fEntry = r.TryField(OutfitEngine::kStoryResUnit, "entry", OutfitEngine::kStoryResEntry);
        auto* fSourcePath = r.TryField(OutfitEngine::kStoryResEntry, "sourcePath", "System.String");
        if (!fEntry || !fSourcePath) return Ok();
        if (auto* entry = r.Read<rt::Object*>(p.unit, fEntry)) {
            r.SetRef(entry, fSourcePath, r.String(p.origSourcePath));
        }
    } catch (...) {}
    return Ok();
}

// 2. CharacterActor.AutoLoadAssetReferernce & DormProcessCharacterActor.Init prepare / restore
struct ActorSwapPayload {
    Context* context{};
    rt::Object* actor{};
    const char* actorType{};
    const char* hookLabel{};
    bool checkIsMainPlayer{};
    bool swappedUnit{};
    bool swappedPath{};
    std::int32_t origUnitId{};
    std::string origResPath;
};

CabbirdStatusV1 CABBIRD_CALL PrepareActorLoad(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<ActorSwapPayload*>(raw);
    if (!api || !p.context || !p.actor || !p.actorType) return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    try {
        rt::Runtime r(*api);
        if (p.checkIsMainPlayer) {
            if (auto* fMain = r.TryField(p.actorType, "isMainPlayer", "System.Boolean")) {
                if (r.Read<bool>(p.actor, fMain)) return Ok();
            }
        }
        auto* fUnit = r.TryField(p.actorType, "unitId", "System.Int32");
        auto* fPath = r.TryField(p.actorType, "resPath", "System.String");
        if (!fUnit && !fPath) return Ok();

        const std::int32_t origUnitId = fUnit ? r.Read<std::int32_t>(p.actor, fUnit) : 0;
        if (origUnitId == OutfitEngine::kHeroIdMale || origUnitId == OutfitEngine::kHeroIdFemale) {
            return Ok();
        }
        std::string origResPath;
        if (fPath) {
            if (auto* pathObj = r.Read<rt::Object*>(p.actor, fPath)) {
                if (auto s = r.View().ReadString(pathObj)) origResPath = *s;
            }
        }

        std::optional<HeroSkinMatch> match;
        if (origUnitId > 0) {
            match = p.context->engine.HeroSkins().MatchUnitId(origUnitId);
        }
        if (!match && !origResPath.empty()) {
            match = p.context->engine.HeroSkins().MatchPath(origResPath);
        }
        if (!match) return Ok();

        std::optional<std::string> verifiedPath;
        if (!origResPath.empty()) {
            verifiedPath = HeroSkinRegistry::VerifyReplacementPath(r, origResPath, *match);
            if (!verifiedPath || verifiedPath->empty()) return Ok();
        } else {
            if (!HeroSkinRegistry::VerifySkinAssetAvailable(r, *match)) return Ok();
        }

        p.origUnitId = origUnitId;
        p.origResPath = origResPath;

        if (fUnit && (origUnitId == match->defaultUnitId || origUnitId == 0)) {
            r.Set<std::int32_t>(p.actor, fUnit, match->skinUnitId);
            p.swappedUnit = true;
        }
        if (fPath && !origResPath.empty() && verifiedPath && *verifiedPath != origResPath) {
            r.SetRef(p.actor, fPath, r.String(*verifiedPath));
            p.swappedPath = true;
        }
        if (p.swappedUnit || p.swappedPath) {
            const std::string newPathLog = verifiedPath ? *verifiedPath : match->canonicalSkinPath;
            const std::string note =
                std::string("u=") + (p.swappedUnit ? "1" : "0") + ",p=" + (p.swappedPath ? "1" : "0");
            p.context->engine.HeroSkins().RecordSwap(match->heroId, match->skinUnitId, match->skinStem,
                                                     p.hookLabel ? p.hookLabel : "Actor.Load", origUnitId, origResPath,
                                                     newPathLog, note);
        }
    } catch (...) {}
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL RestoreActorLoad(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<ActorSwapPayload*>(raw);
    if (!api || !p.actor || !p.actorType || (!p.swappedUnit && !p.swappedPath)) return Ok();
    try {
        rt::Runtime r(*api);
        if (p.swappedUnit) {
            if (auto* fUnit = r.TryField(p.actorType, "unitId", "System.Int32")) {
                r.Set<std::int32_t>(p.actor, fUnit, p.origUnitId);
            }
        }
        if (p.swappedPath) {
            if (auto* fPath = r.TryField(p.actorType, "resPath", "System.String")) {
                r.SetRef(p.actor, fPath, p.origResPath.empty() ? nullptr : r.String(p.origResPath));
            }
        }
    } catch (...) {}
    return Ok();
}

// 3. CharacterActor.Init: redirect uninstantiated prefab assetReference to AutoLoadAssetReferernce
struct CharActorInitPayload {
    Context* context{};
    rt::Object* actor{};
    bool restoreFields{};
    std::int32_t origUnitId{};
    std::string origResPath;
};

CabbirdStatusV1 CABBIRD_CALL PrepareCharActorInit(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<CharActorInitPayload*>(raw);
    if (!api || !p.context || !p.actor) return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    try {
        rt::Runtime r(*api);
        if (auto* fMain = r.TryField(OutfitEngine::kCharActor, "isMainPlayer", "System.Boolean")) {
            if (r.Read<bool>(p.actor, fMain)) return Ok();
        }
        if (auto* fInit = r.TryField(OutfitEngine::kCharActor, "m_isInit", "System.Boolean")) {
            if (r.Read<bool>(p.actor, fInit)) return Ok();
        }
        if (auto* fModelUid = r.TryField(OutfitEngine::kCharActor, "modelUid", "System.Int64")) {
            if (r.Read<std::int64_t>(p.actor, fModelUid) != 0) return Ok();
        }
        if (auto* fEntityGo = r.TryField(OutfitEngine::kStoryActor, "m_entityGo", OutfitEngine::kUnityGameObject)) {
            if (IsUnityAliveInRuntime(r, r.Read<rt::Object*>(p.actor, fEntityGo))) return Ok();
        }
        auto* fAssetRef = r.TryField(OutfitEngine::kCharActor, "assetReference", OutfitEngine::kUnityGameObject);
        if (!fAssetRef) return Ok();
        auto* assetRef = r.Read<rt::Object*>(p.actor, fAssetRef);
        if (!IsUnityAliveInRuntime(r, assetRef)) return Ok();

        // Only redirect uninstantiated Prefab assets (Scene.IsValid() == false). Never touch live scene children.
        const auto* getScene = r.TryMethod(OutfitEngine::kUnityGameObject, "get_scene", OutfitEngine::kUnityScene);
        const auto* isValid = r.TryMethod(OutfitEngine::kUnityScene, "IsValid", "System.Boolean");
        if (!getScene || !isValid) return Ok();
        auto* sceneBox = r.Invoke(getScene, assetRef);
        if (!sceneBox || r.Value<bool>(r.Invoke(isValid, sceneBox))) return Ok();

        auto* fUnit = r.TryField(OutfitEngine::kCharActor, "unitId", "System.Int32");
        auto* fPath = r.TryField(OutfitEngine::kCharActor, "resPath", "System.String");
        const std::int32_t origUnitId = fUnit ? r.Read<std::int32_t>(p.actor, fUnit) : 0;
        if (origUnitId == OutfitEngine::kHeroIdMale || origUnitId == OutfitEngine::kHeroIdFemale) return Ok();

        std::string origResPath;
        if (fPath) {
            if (auto* pathObj = r.Read<rt::Object*>(p.actor, fPath)) {
                if (auto s = r.View().ReadString(pathObj)) origResPath = *s;
            }
        }

        std::optional<HeroSkinMatch> match;
        if (origUnitId > 0) match = p.context->engine.HeroSkins().MatchUnitId(origUnitId);
        if (!match && !origResPath.empty()) match = p.context->engine.HeroSkins().MatchPath(origResPath);
        if (!match) {
            if (const auto* getName = r.TryMethod(OutfitEngine::kUnityObject, "get_name", "System.String")) {
                if (auto* nameObj = r.Invoke(getName, assetRef)) {
                    if (auto nameStr = r.View().ReadString(nameObj)) {
                        match = p.context->engine.HeroSkins().MatchPath(*nameStr);
                    }
                }
            }
        }
        if (!match) return Ok();
        if (!HeroSkinRegistry::VerifySkinAssetAvailable(r, *match)) return Ok();

        // Clear assetReference so CharacterActor.Init falls into AutoLoadAssetReferernce().
        r.SetRef(p.actor, fAssetRef, nullptr);
        if (origUnitId == 0 || origResPath.empty()) {
            p.origUnitId = origUnitId;
            p.origResPath = origResPath;
            if (origUnitId == 0 && fUnit) {
                r.Set<std::int32_t>(p.actor, fUnit, match->skinUnitId);
            }
            if (origResPath.empty() && fPath && !match->canonicalSkinPath.empty()) {
                r.SetRef(p.actor, fPath, r.String(match->canonicalSkinPath));
            }
            p.restoreFields = true;
        }
        p.context->engine.HeroSkins().RecordSwap(match->heroId, match->skinUnitId, match->skinStem,
                                                 "CharacterActor.Init", origUnitId, origResPath,
                                                 match->canonicalSkinPath,
                                                 p.restoreFields ? "clearedAssetRef+filled" : "clearedAssetRef");
    } catch (...) {}
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL RestoreCharActorInit(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<CharActorInitPayload*>(raw);
    if (!api || !p.actor || !p.restoreFields) return Ok();
    try {
        rt::Runtime r(*api);
        if (auto* fUnit = r.TryField(OutfitEngine::kCharActor, "unitId", "System.Int32")) {
            r.Set<std::int32_t>(p.actor, fUnit, p.origUnitId);
        }
        if (auto* fPath = r.TryField(OutfitEngine::kCharActor, "resPath", "System.String")) {
            r.SetRef(p.actor, fPath, p.origResPath.empty() ? nullptr : r.String(p.origResPath));
        }
    } catch (...) {}
    return Ok();
}

// 4. Path-rewriting helper for GetRealHeroPath / LoadRes / NpcData.GetModePath
struct PathRewritePayload {
    Context* context{};
    rt::Object* inputPathObj{};
    rt::Object* replacementPathObj{};
    const char* hookLabel{};
};

CabbirdStatusV1 CABBIRD_CALL RewritePathRuntime(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<PathRewritePayload*>(raw);
    p.replacementPathObj = nullptr;
    if (!api || !p.context || !p.inputPathObj || !api->il2cpp_string_new_len) {
        return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    }
    try {
        rt::Runtime r(*api);
        const auto inputOpt = r.View().ReadString(p.inputPathObj);
        if (!inputOpt || inputOpt->empty()) return Ok();

        const auto match = p.context->engine.HeroSkins().MatchPath(*inputOpt);
        if (!match) return Ok();

        const auto verified = HeroSkinRegistry::VerifyReplacementPath(r, *inputOpt, *match);
        if (!verified || verified->empty() || *verified == *inputOpt) return Ok();

        // Allocate returned Il2CppString directly without keeping a cross-call GC handle;
        // caller immediately returns it to managed IL2CPP or passes it into original().
        auto* newStr = api->il2cpp_string_new_len(verified->data(), static_cast<std::uint32_t>(verified->size()));
        if (newStr) {
            p.replacementPathObj = newStr;
            p.context->engine.HeroSkins().RecordSwap(match->heroId, match->skinUnitId, match->skinStem,
                                                     p.hookLabel ? p.hookLabel : "PathRewrite", match->defaultUnitId,
                                                     *inputOpt, *verified);
        }
    } catch (...) {}
    return Ok();
}

// ============================================================================
// Companion hero skin detours (Phase 2)
// ============================================================================

using ResUnitLoadFn = void(CABBIRD_CALL*)(rt::Object*, rt::Object*, const CabbirdMethodInfoV1*);
using VoidInstanceFn = void(CABBIRD_CALL*)(rt::Object*, const CabbirdMethodInfoV1*);
using GetRealHeroPathFn = rt::Object*(CABBIRD_CALL*)(rt::Object*, bool, bool*, const CabbirdMethodInfoV1*);
using LoadResOutFn = rt::Object*(CABBIRD_CALL*)(rt::Object*, rt::Object**, rt::Object*, const CabbirdMethodInfoV1*);
using StringInstanceFn = rt::Object*(CABBIRD_CALL*)(rt::Object*, const CabbirdMethodInfoV1*);

void CABBIRD_CALL StoryResUnitLoadDetour(rt::Object* self, rt::Object* onLoaded,
                                         const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<ResUnitLoadFn>(c->resUnitLoadHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->resUnitLoadHook.info.handle);
    if (!lease) {
        original(self, onLoaded, method);
        return;
    }

    if (!CanRunGameDetour(*c, c->resUnitLoadHook, method) || !c->flagEnabled.load(std::memory_order_acquire) ||
        !c->flagSyncHeroSkins.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        original(self, onLoaded, method);
        return;
    }

    ResUnitSwapPayload payload{c, self, false, {}};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PrepareResUnitLoad, &payload));
    original(self, onLoaded, method);
    if (payload.didSwapEntryPath) {
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RestoreResUnitLoad, &payload));
    }
}

void CABBIRD_CALL CharActorAutoLoadDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidInstanceFn>(c->charActorAutoLoadHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->charActorAutoLoadHook.info.handle);
    if (!lease) {
        original(self, method);
        return;
    }

    if (!CanRunGameDetour(*c, c->charActorAutoLoadHook, method) || !c->flagEnabled.load(std::memory_order_acquire) ||
        !c->flagSyncHeroSkins.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        original(self, method);
        return;
    }

    ActorSwapPayload payload{c, self, OutfitEngine::kCharActor, "CharacterActor.AutoLoad", true, false, false, 0, {}};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PrepareActorLoad, &payload));
    original(self, method);
    if (payload.swappedUnit || payload.swappedPath) {
        static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RestoreActorLoad, &payload));
    }
}

void CABBIRD_CALL CharActorInitDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidInstanceFn>(c->charActorInitHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->charActorInitHook.info.handle);
    if (!lease) {
        original(self, method);
        return;
    }

    if (!CanRunGameDetour(*c, c->charActorInitHook, method) || !c->flagEnabled.load(std::memory_order_acquire) ||
        !c->flagSyncHeroSkins.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        original(self, method);
        return;
    }

    CharActorInitPayload payload{c, self, false, 0, {}};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PrepareCharActorInit, &payload));
    original(self, method);
    if (payload.restoreFields) {
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RestoreCharActorInit, &payload));
    }
}

rt::Object* CABBIRD_CALL StoryGetRealHeroPathDetour(rt::Object* heroPath, bool isMale, bool* changed,
                                                    const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return nullptr;
    const auto original = reinterpret_cast<GetRealHeroPathFn>(c->storyRealHeroPathHook.passthrough);
    if (!original) return nullptr;

    const MethodHookLease lease(c->methodHooks, c->storyRealHeroPathHook.info.handle);
    if (!lease) return original(heroPath, isMale, changed, method);

    auto* result = original(heroPath, isMale, changed, method);
    if ((changed && *changed) || !CanRunGameDetour(*c, c->storyRealHeroPathHook, method) ||
        !c->flagEnabled.load(std::memory_order_acquire) || !c->flagSyncHeroSkins.load(std::memory_order_acquire) ||
        !c->engine.HeroSkins().HasActiveSkins() || !c->methodHooks->with_runtime) {
        return result;
    }

    rt::Object* targetStr = result ? result : heroPath;
    if (!targetStr) return result;
    PathRewritePayload payload{c, targetStr, nullptr, "StoryRuntimeHelper.GetRealHeroPath"};
    if (Succeeded(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RewritePathRuntime, &payload)) &&
        payload.replacementPathObj) {
        if (changed) *changed = true;
        return payload.replacementPathObj;
    }
    return result;
}

rt::Object* CABBIRD_CALL StoryResMgrLoadResDetour(rt::Object* path, rt::Object** goRef, rt::Object* parent,
                                                  const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return nullptr;
    const auto original = reinterpret_cast<LoadResOutFn>(c->storyResMgrLoadHook.passthrough);
    if (!original) return nullptr;

    const MethodHookLease lease(c->methodHooks, c->storyResMgrLoadHook.info.handle);
    if (!lease) return original(path, goRef, parent, method);

    if (!path || !CanRunGameDetour(*c, c->storyResMgrLoadHook, method) ||
        !c->flagEnabled.load(std::memory_order_acquire) || !c->flagSyncHeroSkins.load(std::memory_order_acquire) ||
        !c->engine.HeroSkins().HasActiveSkins() || !c->methodHooks->with_runtime) {
        return original(path, goRef, parent, method);
    }

    PathRewritePayload payload{c, path, nullptr, "StoryResManager.LoadRes"};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RewritePathRuntime, &payload));
    return original(payload.replacementPathObj ? payload.replacementPathObj : path, goRef, parent, method);
}

void CABBIRD_CALL DormCharActorInitDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidInstanceFn>(c->dormCharActorInitHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->dormCharActorInitHook.info.handle);
    if (!lease) {
        original(self, method);
        return;
    }

    if (!CanRunGameDetour(*c, c->dormCharActorInitHook, method) || !c->flagEnabled.load(std::memory_order_acquire) ||
        !c->flagSyncHeroSkins.load(std::memory_order_acquire) || !c->flagIncludeDorm.load(std::memory_order_acquire) ||
        !c->engine.HeroSkins().HasActiveSkins() || !c->methodHooks->with_runtime) {
        original(self, method);
        return;
    }

    ActorSwapPayload payload{c, self, OutfitEngine::kDormCharActor, "DormCharActor.Init", false, false, false, 0, {}};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PrepareActorLoad, &payload));
    original(self, method);
    if (payload.swappedUnit || payload.swappedPath) {
        static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RestoreActorLoad, &payload));
    }
}

rt::Object* CABBIRD_CALL DormGetRealHeroPathDetour(rt::Object* heroPath, bool isMale, bool* changed,
                                                   const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return nullptr;
    const auto original = reinterpret_cast<GetRealHeroPathFn>(c->dormRealHeroPathHook.passthrough);
    if (!original) return nullptr;

    const MethodHookLease lease(c->methodHooks, c->dormRealHeroPathHook.info.handle);
    if (!lease) return original(heroPath, isMale, changed, method);

    auto* result = original(heroPath, isMale, changed, method);
    if ((changed && *changed) || !CanRunGameDetour(*c, c->dormRealHeroPathHook, method) ||
        !c->flagEnabled.load(std::memory_order_acquire) || !c->flagSyncHeroSkins.load(std::memory_order_acquire) ||
        !c->flagIncludeDorm.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        return result;
    }

    rt::Object* targetStr = result ? result : heroPath;
    if (!targetStr) return result;
    PathRewritePayload payload{c, targetStr, nullptr, "DormRuntimeHelper.GetRealHeroPath"};
    if (Succeeded(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RewritePathRuntime, &payload)) &&
        payload.replacementPathObj) {
        if (changed) *changed = true;
        return payload.replacementPathObj;
    }
    return result;
}

rt::Object* CABBIRD_CALL DormResMgrLoadResDetour(rt::Object* path, rt::Object** goRef, rt::Object* parent,
                                                 const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return nullptr;
    const auto original = reinterpret_cast<LoadResOutFn>(c->dormResMgrLoadHook.passthrough);
    if (!original) return nullptr;

    const MethodHookLease lease(c->methodHooks, c->dormResMgrLoadHook.info.handle);
    if (!lease) return original(path, goRef, parent, method);

    if (!path || !CanRunGameDetour(*c, c->dormResMgrLoadHook, method) ||
        !c->flagEnabled.load(std::memory_order_acquire) || !c->flagSyncHeroSkins.load(std::memory_order_acquire) ||
        !c->flagIncludeDorm.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        return original(path, goRef, parent, method);
    }

    PathRewritePayload payload{c, path, nullptr, "DormResManager.LoadRes"};
    static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RewritePathRuntime, &payload));
    return original(payload.replacementPathObj ? payload.replacementPathObj : path, goRef, parent, method);
}

rt::Object* CABBIRD_CALL NpcDataGetModePathDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return nullptr;
    const auto original = reinterpret_cast<StringInstanceFn>(c->npcDataModePathHook.passthrough);
    if (!original) return nullptr;

    const MethodHookLease lease(c->methodHooks, c->npcDataModePathHook.info.handle);
    if (!lease) return original(self, method);

    auto* result = original(self, method);
    if (!result || !CanRunGameDetour(*c, c->npcDataModePathHook, method) ||
        !c->flagEnabled.load(std::memory_order_acquire) || !c->flagSyncHeroSkins.load(std::memory_order_acquire) ||
        !c->flagSyncWorldNpcs.load(std::memory_order_acquire) || !c->engine.HeroSkins().HasActiveSkins() ||
        !c->methodHooks->with_runtime) {
        return result;
    }

    PathRewritePayload payload{c, result, nullptr, "NpcData.GetModePath"};
    if (Succeeded(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, RewritePathRuntime, &payload)) &&
        payload.replacementPathObj) {
        return payload.replacementPathObj;
    }
    return result;
}

// ============================================================================
// Companion rig pose-isolation & MagicaCloth2 detours
// ============================================================================

struct RigCapturePayload {
    Context* context{};
    rt::Object* actor{};
    rt::Object* argObj{};
    const char* actorBaseType{};
    const char* sourceTag{};
    bool checkIsMainPlayer{};
    bool argIsTransform{};
    bool isDorm{};
    bool didCapture{};
    TrackedCompanionRig captured{};
};

CabbirdStatusV1 CABBIRD_CALL PreCaptureCompanionRig(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<RigCapturePayload*>(raw);
    if (!api || !p.context || !p.argObj) return Ok();
    try {
        rt::Runtime r(*api, &p.context->engine.Cache());
        if (p.checkIsMainPlayer && p.actor) {
            if (auto* fMain = r.TryField(OutfitEngine::kCharActor, "isMainPlayer", "System.Boolean")) {
                if (r.Read<bool>(p.actor, fMain)) return Ok();
            }
        }
        rt::Object* sourceGo = p.argObj;
        if (p.argIsTransform) {
            const auto* mGo =
                r.TryMethod(OutfitEngine::kUnityComponent, "get_gameObject", OutfitEngine::kUnityGameObject);
            sourceGo = mGo ? r.Invoke(mGo, p.argObj) : nullptr;
        }
        if (sourceGo) {
            p.didCapture = p.context->rigGuard.CapturePristineSnapshot(
                r, p.context->engine.HeroSkins(), sourceGo, p.isDorm, p.sourceTag ? p.sourceTag : "SetCharacter",
                p.captured);
        }
    } catch (...) {}
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL PostCommitCompanionRig(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& p = *static_cast<RigCapturePayload*>(raw);
    if (!api || !p.context || !p.didCapture) return Ok();
    try {
        rt::Runtime r(*api, &p.context->engine.Cache());
        rt::Object* liveGo{};
        if (p.actor && p.actorBaseType) {
            if (auto* fEnt = r.TryField(p.actorBaseType, "m_entityGo", OutfitEngine::kUnityGameObject)) {
                liveGo = r.Read<rt::Object*>(p.actor, fEnt);
            }
        }
        if (!liveGo && p.argObj) {
            if (p.argIsTransform) {
                const auto* mGo =
                    r.TryMethod(OutfitEngine::kUnityComponent, "get_gameObject", OutfitEngine::kUnityGameObject);
                liveGo = mGo ? r.Invoke(mGo, p.argObj) : nullptr;
            } else {
                liveGo = p.argObj;
            }
        }
        p.context->rigGuard.CommitCapturedRig(r, std::move(p.captured), liveGo, p.actor);
    } catch (...) {}
    return Ok();
}

using VoidObjArgFn = void(CABBIRD_CALL*)(rt::Object*, rt::Object*, const CabbirdMethodInfoV1*);
using VoidObjBoolArgFn = void(CABBIRD_CALL*)(rt::Object*, rt::Object*, bool, const CabbirdMethodInfoV1*);
using VoidNoArgFn = void(CABBIRD_CALL*)(rt::Object*, const CabbirdMethodInfoV1*);

void CABBIRD_CALL CharActorSetCharacterDetour(rt::Object* self, rt::Object* entityGo,
                                              const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidObjArgFn>(c->charActorSetCharHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->charActorSetCharHook.info.handle);
    if (!lease) {
        original(self, entityGo, method);
        return;
    }

    RigCapturePayload payload{};
    if (entityGo && CanRunGameDetour(*c, c->charActorSetCharHook, method) &&
        c->flagEnabled.load(std::memory_order_acquire) && c->flagSyncHeroSkins.load(std::memory_order_acquire) &&
        c->engine.HeroSkins().HasActiveSkins() && c->methodHooks->with_runtime) {
        payload.context = c;
        payload.actor = self;
        payload.argObj = entityGo;
        payload.actorBaseType = OutfitEngine::kStoryActor;
        payload.sourceTag = "CharacterActor.SetCharacter";
        payload.checkIsMainPlayer = true;
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PreCaptureCompanionRig, &payload));
    }

    original(self, entityGo, method);

    if (payload.didCapture && c->methodHooks->with_runtime) {
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PostCommitCompanionRig, &payload));
    }
}

void CABBIRD_CALL CharResUnitOnMountedDetour(rt::Object* self, rt::Object* instanceTr,
                                             const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidObjArgFn>(c->charResUnitMountedHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->charResUnitMountedHook.info.handle);
    if (!lease) {
        original(self, instanceTr, method);
        return;
    }

    RigCapturePayload payload{};
    if (instanceTr && CanRunGameDetour(*c, c->charResUnitMountedHook, method) &&
        c->flagEnabled.load(std::memory_order_acquire) && c->flagSyncHeroSkins.load(std::memory_order_acquire) &&
        c->engine.HeroSkins().HasActiveSkins() && c->methodHooks->with_runtime) {
        payload.context = c;
        payload.argObj = instanceTr;
        payload.sourceTag = "CharacterResUnit.OnMounted";
        payload.argIsTransform = true;
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PreCaptureCompanionRig, &payload));
    }

    original(self, instanceTr, method);

    if (payload.didCapture && c->methodHooks->with_runtime) {
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PostCommitCompanionRig, &payload));
    }
}

void CABBIRD_CALL DormSetCharacterDetour(rt::Object* self, rt::Object* entityGo, bool flag,
                                         const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidObjBoolArgFn>(c->dormSetCharHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->dormSetCharHook.info.handle);
    if (!lease) {
        original(self, entityGo, flag, method);
        return;
    }

    RigCapturePayload payload{};
    if (entityGo && CanRunGameDetour(*c, c->dormSetCharHook, method) &&
        c->flagEnabled.load(std::memory_order_acquire) && c->flagSyncHeroSkins.load(std::memory_order_acquire) &&
        c->flagIncludeDorm.load(std::memory_order_acquire) && c->engine.HeroSkins().HasActiveSkins() &&
        c->methodHooks->with_runtime) {
        payload.context = c;
        payload.actor = self;
        payload.argObj = entityGo;
        payload.actorBaseType = OutfitEngine::kDormActor;
        payload.sourceTag = "DormCharActor.SetCharacter";
        payload.isDorm = true;
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PreCaptureCompanionRig, &payload));
    }

    original(self, entityGo, flag, method);

    if (payload.didCapture && c->methodHooks->with_runtime) {
        static_cast<void>(
            c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PostCommitCompanionRig, &payload));
    }
}

CabbirdStatusV1 CABBIRD_CALL PreClothUpdateRuntime(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto* c = static_cast<Context*>(raw);
    if (!api || !c) return Ok();
    try {
        rt::Runtime r(*api, &c->engine.Cache());
        c->rigGuard.OnPreClothUpdate(r, c->flagFixCompanionPose.load(std::memory_order_acquire),
                                     c->flagEnableCompanionCloth.load(std::memory_order_acquire),
                                     c->flagFullCompanionCloth.load(std::memory_order_acquire),
                                     c->flagIncludeDorm.load(std::memory_order_acquire));
    } catch (...) {}
    return Ok();
}

void CABBIRD_CALL ClothUpdateDetour(rt::Object* self, const CabbirdMethodInfoV1* method) noexcept {
    auto* c = g_active.load(std::memory_order_acquire);
    if (!c) return;
    const auto original = reinterpret_cast<VoidNoArgFn>(c->clothUpdateHook.passthrough);
    if (!original) return;

    const MethodHookLease lease(c->methodHooks, c->clothUpdateHook.info.handle);
    if (!lease) {
        original(self, method);
        return;
    }

    if (c->rigGuard.HasActiveRigs() && CanRunGameDetour(*c, c->clothUpdateHook, method) &&
        c->flagEnabled.load(std::memory_order_acquire) && c->flagSyncHeroSkins.load(std::memory_order_acquire) &&
        c->methodHooks->with_runtime) {
        static_cast<void>(c->methodHooks->with_runtime(c->methodHooks->user, lease.lease, PreClothUpdateRuntime, c));
    }

    original(self, method);
}

// ============================================================================
// Method hook management
// ============================================================================

void ReleaseHookSlot(const CabbirdUnityMethodHookServiceV1* hooks, MethodHookSlot& slot) noexcept {
    if (hooks && hooks->release && slot.info.handle.id != 0u) {
        static_cast<void>(hooks->release(hooks->user, slot.info.handle));
    }
    slot.info = {sizeof(slot.info)};
    slot.passthrough = 0u;
    slot.method = nullptr;
}

void ReleaseMethodHooks(Context& c) noexcept {
    ReleaseHookSlot(c.methodHooks, c.clothUpdateHook);
    ReleaseHookSlot(c.methodHooks, c.dormSetCharHook);
    ReleaseHookSlot(c.methodHooks, c.charResUnitMountedHook);
    ReleaseHookSlot(c.methodHooks, c.charActorSetCharHook);
    ReleaseHookSlot(c.methodHooks, c.npcDataModePathHook);
    ReleaseHookSlot(c.methodHooks, c.dormResMgrLoadHook);
    ReleaseHookSlot(c.methodHooks, c.dormRealHeroPathHook);
    ReleaseHookSlot(c.methodHooks, c.dormCharActorInitHook);
    ReleaseHookSlot(c.methodHooks, c.storyResMgrLoadHook);
    ReleaseHookSlot(c.methodHooks, c.storyRealHeroPathHook);
    ReleaseHookSlot(c.methodHooks, c.charActorInitHook);
    ReleaseHookSlot(c.methodHooks, c.charActorAutoLoadHook);
    ReleaseHookSlot(c.methodHooks, c.resUnitLoadHook);
    ReleaseHookSlot(c.methodHooks, c.setMainPlayerHook);
    ReleaseHookSlot(c.methodHooks, c.tryCreateHook);
}

bool MatchParamSpec(std::string_view actualType, std::string_view spec) noexcept {
    if (spec.starts_with('~')) {
        std::string_view rest = spec.substr(1u);
        while (!rest.empty()) {
            const auto bar = rest.find('|');
            const auto token = (bar == std::string_view::npos) ? rest : rest.substr(0u, bar);
            if (!token.empty() && actualType.find(token) == std::string_view::npos) return false;
            if (bar == std::string_view::npos) break;
            rest = rest.substr(bar + 1u);
        }
        return true;
    }
    return actualType == spec;
}

void SyncOneHookAuto(Context& c, const CabbirdIl2CppApiV2& api, MethodHookSlot& slot, bool wantHook,
                     bool needsWithRuntime, std::uint32_t methodKind, std::string_view typeName,
                     std::string_view methodName, std::string_view expectedRetType,
                     std::initializer_list<std::string_view> paramSpecs, void* detour,
                     std::string_view label) noexcept {
    if (!c.methodHooks || !c.methodHooks->create || !c.methodHooks->release || !c.methodHooks->begin_callback ||
        !c.methodHooks->end_callback || (needsWithRuntime && !c.methodHooks->with_runtime)) {
        return;
    }
    if (!wantHook) {
        if (slot.info.handle.id != 0u) ReleaseHookSlot(c.methodHooks, slot);
        slot.attempted = false;
        return;
    }
    if (slot.info.handle.id != 0u) {
        if (c.methodHooks->refresh &&
            !Succeeded(c.methodHooks->refresh(c.methodHooks->user, slot.info.handle))) {
            ReleaseHookSlot(c.methodHooks, slot);
            slot.attempted = true;
            LogWarningOnce(c, "A method hook dispatch owner changed; keeping remaining hooks active");
        }
        return;
    }
    if (slot.attempted) return;
    slot.attempted = true;

    try {
        rt::Runtime r(api);
        auto* cls = r.TryClass(typeName);
        if (!cls) return;

        const bool wantStatic = (methodKind == CABBIRD_UNITY_METHOD_V1_STATIC);
        const rt::MethodInfo* selected{};
        std::string actualRetType;
        std::vector<std::string> actualParamTypes;

        void* iter{};
        while (const auto* m = api.v1.il2cpp_class_get_methods(cls, &iter)) {
            const char* actualName = api.v1.il2cpp_method_get_name(m);
            if (!actualName || methodName != actualName) continue;
            if (api.v1.il2cpp_method_get_param_count(m) != paramSpecs.size()) continue;
            std::uint32_t impl{};
            const bool isStatic = (api.v1.il2cpp_method_get_flags(m, &impl) & 0x10u) != 0u;
            if (isStatic != wantStatic) continue;

            const std::string retName = r.TypeName(api.v1.il2cpp_method_get_return_type(m));
            if (!MatchParamSpec(retName, expectedRetType)) continue;

            std::vector<std::string> params;
            params.reserve(paramSpecs.size());
            bool match = true;
            std::uint32_t idx = 0u;
            for (const auto spec : paramSpecs) {
                const std::string pName = r.TypeName(api.v1.il2cpp_method_get_param(m, idx++));
                if (!MatchParamSpec(pName, spec)) {
                    match = false;
                    break;
                }
                params.push_back(pName);
            }
            if (!match) continue;
            if (selected != nullptr) return; // Ambiguous overload; abort safely.
            selected = m;
            actualRetType = retName;
            actualParamTypes = std::move(params);
        }
        if (!selected) return;

        std::vector<CabbirdStringViewV1> paramViews;
        paramViews.reserve(actualParamTypes.size());
        for (const auto& p : actualParamTypes) {
            paramViews.push_back(StringView(p));
        }

        CabbirdUnityMethodHookRequestV1 req{sizeof(req)};
        req.method = {sizeof(req.method),
                      methodKind,
                      StringView("GameAssembly.dll"),
                      StringView(typeName),
                      StringView(methodName),
                      StringView(actualRetType),
                      paramViews.empty() ? nullptr : paramViews.data(),
                      paramViews.size()};
        req.detour = detour;
        req.passthrough = &slot.passthrough;
        req.label = StringView(label);
        slot.method = selected;

        const auto status = c.methodHooks->create(c.methodHooks->user, &req, &slot.info);
        if (!Succeeded(status) || slot.info.handle.id == 0u || slot.passthrough == 0u) {
            slot.info = {sizeof(slot.info)};
            slot.passthrough = 0u;
            slot.method = nullptr;
        }
    } catch (...) {
        slot.info = {sizeof(slot.info)};
        slot.passthrough = 0u;
        slot.method = nullptr;
    }
}

void SyncMethodHooks(Context& c, const CabbirdIl2CppApiV2& api, const Settings& settings,
                     std::uint32_t& outHeroAttached, std::uint32_t& outHeroDesired) noexcept {
    const bool wantProtagHooks = settings.enabled != 0 && settings.useMethodHook != 0;
    SyncOneHookAuto(c, api, c.tryCreateHook, wantProtagHooks, false, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kStoryCtrl, "TryCreateMainPlayer", "System.Void", {},
                    reinterpret_cast<void*>(&TryCreateMainPlayerDetour),
                    "io.github.yufermion.skin-unified.try-create-main-player");
    SyncOneHookAuto(c, api, c.setMainPlayerHook, wantProtagHooks, false, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kStoryCtrl, "SetMainPlayer", "System.Void", {OutfitEngine::kUnityGameObject},
                    reinterpret_cast<void*>(&SetMainPlayerDetour),
                    "io.github.yufermion.skin-unified.set-main-player");

    const bool wantStoryCompanions = settings.enabled != 0 && settings.syncHeroSkins != 0;
    const bool wantDormCompanions = wantStoryCompanions && settings.includeDormStory != 0;
    const bool wantWorldNpcs = wantStoryCompanions && settings.syncWorldHeroNpcs != 0;

    SyncOneHookAuto(c, api, c.resUnitLoadHook, wantStoryCompanions, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kStoryResUnit, "Load", "System.Void", {"~Action|StoryResUnit"},
                    reinterpret_cast<void*>(&StoryResUnitLoadDetour),
                    "io.github.yufermion.skin-unified.res-unit-load");
    SyncOneHookAuto(c, api, c.charActorAutoLoadHook, wantStoryCompanions, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kCharActor, "AutoLoadAssetReferernce", "System.Void", {},
                    reinterpret_cast<void*>(&CharActorAutoLoadDetour),
                    "io.github.yufermion.skin-unified.char-actor-autoload");
    SyncOneHookAuto(c, api, c.charActorInitHook, wantStoryCompanions, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kCharActor, "Init", "System.Void", {},
                    reinterpret_cast<void*>(&CharActorInitDetour),
                    "io.github.yufermion.skin-unified.char-actor-init");
    SyncOneHookAuto(c, api, c.storyRealHeroPathHook, wantStoryCompanions, true, CABBIRD_UNITY_METHOD_V1_STATIC,
                    OutfitEngine::kStoryRuntimeHelper, "GetRealHeroPath", "System.String",
                    {"System.String", "System.Boolean", "System.Boolean&"},
                    reinterpret_cast<void*>(&StoryGetRealHeroPathDetour),
                    "io.github.yufermion.skin-unified.story-real-hero-path");
    SyncOneHookAuto(c, api, c.storyResMgrLoadHook, wantStoryCompanions, true, CABBIRD_UNITY_METHOD_V1_STATIC,
                    OutfitEngine::kStoryResMgr, "LoadRes", OutfitEngine::kUnityGameObject,
                    {"System.String", "UnityEngine.GameObject&", "UnityEngine.Transform"},
                    reinterpret_cast<void*>(&StoryResMgrLoadResDetour),
                    "io.github.yufermion.skin-unified.story-res-mgr-load");

    SyncOneHookAuto(c, api, c.dormCharActorInitHook, wantDormCompanions, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kDormCharActor, "Init", "System.Void", {},
                    reinterpret_cast<void*>(&DormCharActorInitDetour),
                    "io.github.yufermion.skin-unified.dorm-char-actor-init");
    SyncOneHookAuto(c, api, c.dormRealHeroPathHook, wantDormCompanions, true, CABBIRD_UNITY_METHOD_V1_STATIC,
                    OutfitEngine::kDormRuntimeHelper, "GetRealHeroPath", "System.String",
                    {"System.String", "System.Boolean", "System.Boolean&"},
                    reinterpret_cast<void*>(&DormGetRealHeroPathDetour),
                    "io.github.yufermion.skin-unified.dorm-real-hero-path");
    SyncOneHookAuto(c, api, c.dormResMgrLoadHook, wantDormCompanions, true, CABBIRD_UNITY_METHOD_V1_STATIC,
                    OutfitEngine::kDormResMgr, "LoadRes", OutfitEngine::kUnityGameObject,
                    {"System.String", "UnityEngine.GameObject&", "UnityEngine.Transform"},
                    reinterpret_cast<void*>(&DormResMgrLoadResDetour),
                    "io.github.yufermion.skin-unified.dorm-res-mgr-load");

    SyncOneHookAuto(c, api, c.npcDataModePathHook, wantWorldNpcs, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kNpcData, "GetModePath", "System.String", {},
                    reinterpret_cast<void*>(&NpcDataGetModePathDetour),
                    "io.github.yufermion.skin-unified.npc-data-mode-path");

    const bool wantRigGuard = wantStoryCompanions &&
                              (settings.fixCompanionHairPose != 0 || settings.enableCompanionClothPhysics != 0);
    SyncOneHookAuto(c, api, c.charActorSetCharHook, wantRigGuard, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kCharActor, "SetCharacter", "System.Void", {OutfitEngine::kUnityGameObject},
                    reinterpret_cast<void*>(&CharActorSetCharacterDetour),
                    "io.github.yufermion.skin-unified.char-actor-set-character");
    SyncOneHookAuto(c, api, c.charResUnitMountedHook, wantRigGuard, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kCharResUnit, "OnMounted", "System.Void", {OutfitEngine::kUnityTransform},
                    reinterpret_cast<void*>(&CharResUnitOnMountedDetour),
                    "io.github.yufermion.skin-unified.char-res-unit-mounted");
    SyncOneHookAuto(c, api, c.dormSetCharHook, wantRigGuard && wantDormCompanions, true,
                    CABBIRD_UNITY_METHOD_V1_INSTANCE, OutfitEngine::kDormCharActor, "SetCharacter", "System.Void",
                    {OutfitEngine::kUnityGameObject, "System.Boolean"},
                    reinterpret_cast<void*>(&DormSetCharacterDetour),
                    "io.github.yufermion.skin-unified.dorm-set-character");
    SyncOneHookAuto(c, api, c.clothUpdateHook, wantRigGuard, true, CABBIRD_UNITY_METHOD_V1_INSTANCE,
                    OutfitEngine::kMc2ClothMgr, "ClothUpdate", "System.Void", {},
                    reinterpret_cast<void*>(&ClothUpdateDetour),
                    "io.github.yufermion.skin-unified.mc2-cloth-update");

    outHeroDesired = (wantStoryCompanions ? 5u : 0u) + (wantDormCompanions ? 3u : 0u) + (wantWorldNpcs ? 1u : 0u) +
                     (wantRigGuard ? (wantDormCompanions ? 4u : 3u) : 0u);
    outHeroAttached = 0u;
    const MethodHookSlot* heroSlots[] = {
        &c.resUnitLoadHook,       &c.charActorAutoLoadHook, &c.charActorInitHook,    &c.storyRealHeroPathHook,
        &c.storyResMgrLoadHook,   &c.dormCharActorInitHook, &c.dormRealHeroPathHook, &c.dormResMgrLoadHook,
        &c.npcDataModePathHook,   &c.charActorSetCharHook,  &c.charResUnitMountedHook,
        &c.dormSetCharHook,       &c.clothUpdateHook};
    for (const auto* s : heroSlots) {
        if (s->info.handle.id != 0u) ++outHeroAttached;
    }
}

struct TickPayload {
    Context* context{};
    Settings settings{};
    bool signalPending{};
    bool forceReapply{};
    bool dumpDiag{};
};

CabbirdStatusV1 CABBIRD_CALL RunGameTick(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& payload = *static_cast<TickPayload*>(raw);
    auto& c = *payload.context;
    try {
        if (!api || api->struct_size < sizeof(*api) || api->api_version != 2u) {
            return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
        }

        std::uint32_t heroHooksAttached{};
        std::uint32_t heroHooksDesired{};
        SyncMethodHooks(c, *api, payload.settings, heroHooksAttached, heroHooksDesired);

        const bool hooksAttached =
            (c.tryCreateHook.info.handle.id != 0u) || (c.setMainPlayerHook.info.handle.id != 0u);

        RuntimeSnapshot snapshot{};
        std::string warning;
        c.engine.Tick(*api, payload.settings, payload.signalPending, payload.forceReapply, hooksAttached,
                      heroHooksAttached, heroHooksDesired, snapshot, warning);

        if (!snapshot.worldReady) {
            c.rigGuard.Clear();
            c.rigFallbackTickCounter = 0u;
        } else if ((snapshot.storyActive || snapshot.dormActive) && payload.settings.enabled != 0 &&
                   payload.settings.syncHeroSkins != 0 &&
                   (payload.settings.fixCompanionHairPose != 0 || payload.settings.enableCompanionClothPhysics != 0)) {
            if (payload.forceReapply || (!c.rigGuard.HasActiveRigs() && (++c.rigFallbackTickCounter % 30u == 1u))) {
                rt::Runtime guardRt(*api, &c.engine.Cache());
                c.rigGuard.EnsureLiveStoryRigsTracked(guardRt, c.engine.HeroSkins(),
                                                      payload.settings.includeDormStory != 0);
            }
        } else {
            c.rigFallbackTickCounter = 0u;
        }

        if (payload.dumpDiag) {
            rt::Runtime diagRt(*api, &c.engine.Cache());
            std::string report =
                BuildStoryDiagnosticsReport(diagRt, c.engine.HeroSkins(), &c.rigGuard, plugin_metadata::version);
            LogInfoChunks(c, report);
            const auto lines = static_cast<std::uint32_t>(std::count(report.begin(), report.end(), '\n'));
            {
                std::scoped_lock lock(c.diagReportMutex);
                c.pendingClipboardReport = std::move(report);
            }
            c.lastDiagLineCount.store(lines > 0u ? lines : 1u, std::memory_order_release);
            c.clipboardCopyPending.store(true, std::memory_order_release);
        }

        {
            std::scoped_lock lock(c.statusMutex);
            c.status = std::move(snapshot);
        }
        if (!warning.empty()) LogWarningOnce(c, warning);
        return Ok();
    } catch (const std::exception& e) {
        LogWarningOnce(c, e.what());
        return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    } catch (...) {
        LogWarningOnce(c, "Unexpected game runtime failure");
        return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
    }
}

CabbirdStatusV1 CABBIRD_CALL RunCleanupGame(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& c = *static_cast<Context*>(raw);
    c.rigGuard.Clear();
    if (api && api->struct_size >= sizeof(*api) && api->api_version == 2u) {
        c.engine.CleanupGame(*api);
    }
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL OnGameStopCleanup(void* raw) noexcept {
    auto& c = *static_cast<Context*>(raw);
    c.running.store(false, std::memory_order_release);
    if (c.il2cpp && c.il2cpp->with_runtime_v2) {
        static_cast<void>(c.il2cpp->with_runtime_v2(c.il2cpp->user, RunCleanupGame, &c));
    }
    return Ok();
}

CabbirdStatusV1 CABBIRD_CALL Load(const CabbirdHostApiV1* host, void** output) noexcept {
    if (!host || !output) return MakeStatus(CABBIRD_STATUS_V1_INVALID_ARGUMENT);
    *output = nullptr;
    try {
        auto c = std::make_unique<Context>(host);
        const cabbird::sdk::Host services(host);
        c->core = services.Query<CabbirdCoreServiceV1>(CABBIRD_CORE_SERVICE_V1_ID).get();
        c->ui = services.Query<CabbirdUiServiceV1>(CABBIRD_UI_SERVICE_V1_ID).get();
        c->windows = services.Query<CabbirdWindowServiceV1>(CABBIRD_WINDOW_SERVICE_V1_ID).get();
        c->il2cpp = services.Query<CabbirdIl2CppServiceV2>(CABBIRD_IL2CPP_SERVICE_V2_ID, 2u).get();
        c->lifecycle = services.Query<CabbirdGameLifecycleServiceV1>(CABBIRD_GAME_LIFECYCLE_SERVICE_V1_ID).get();
        c->methodHooks =
            services.Query<CabbirdUnityMethodHookServiceV1>(CABBIRD_UNITY_METHOD_HOOK_SERVICE_V1_ID).get();

        if (!c->core || !c->ui || !c->windows || !c->windows->register_window || !c->windows->release_window ||
            !c->windows->state || !c->windows->begin || !c->windows->end || !c->il2cpp ||
            c->il2cpp->struct_size < sizeof(CabbirdIl2CppServiceV2) || !c->il2cpp->with_runtime_v2 ||
            !c->lifecycle || !c->lifecycle->register_stop_cleanup || !c->lifecycle->unregister_stop_cleanup) {
            return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
        }

        c->store.Bind(host, c->settings);
        c->flagEnabled.store(c->settings.enabled != 0, std::memory_order_release);
        c->flagSyncHeroSkins.store(c->settings.syncHeroSkins != 0, std::memory_order_release);
        c->flagIncludeDorm.store(c->settings.includeDormStory != 0, std::memory_order_release);
        c->flagSyncWorldNpcs.store(c->settings.syncWorldHeroNpcs != 0, std::memory_order_release);
        c->flagFixCompanionPose.store(c->settings.fixCompanionHairPose != 0, std::memory_order_release);
        c->flagEnableCompanionCloth.store(c->settings.enableCompanionClothPhysics != 0, std::memory_order_release);
        c->flagFullCompanionCloth.store(c->settings.fullCompanionClothPhysics != 0, std::memory_order_release);

        const auto reg = c->lifecycle->register_stop_cleanup(c->lifecycle->user, OnGameStopCleanup, c.get(),
                                                             &c->stopCleanup);
        if (!Succeeded(reg)) return reg;

        *output = c.release();
        return Ok();
    } catch (...) {
        return MakeStatus(CABBIRD_STATUS_V1_FAILED);
    }
}

CabbirdStatusV1 CABBIRD_CALL Start(void* raw) noexcept {
    try {
        auto& c = *static_cast<Context*>(raw);
        const auto title = c.text.Text("window.title", "Story Outfit Sync");
        CabbirdWindowSpecV1 spec{sizeof(spec)};
        spec.id = StringView(plugin_metadata::id);
        spec.title = StringView(title);
        spec.initial_width = 430.0f;
        spec.initial_height = 600.0f;
        spec.minimum_width = 330.0f;
        spec.minimum_height = 320.0f;
        spec.default_open = 1;
        const auto status = c.windows->register_window(c.windows->user, &spec, &c.window);
        if (!Succeeded(status)) return status;

        g_active.store(&c, std::memory_order_release);
        c.running.store(true, std::memory_order_release);
        return Ok();
    } catch (...) {
        return MakeStatus(CABBIRD_STATUS_V1_FAILED);
    }
}

CabbirdStatusV1 CABBIRD_CALL Stop(void* raw, std::uint32_t) noexcept {
    try {
        auto& c = *static_cast<Context*>(raw);
        c.running.store(false, std::memory_order_release);

        ReleaseMethodHooks(c);
        c.rigGuard.Clear();

        CabbirdStatusV1 result = Ok();
        if (c.stopCleanup.id != 0u) {
            const auto released = c.lifecycle->unregister_stop_cleanup(c.lifecycle->user, c.stopCleanup);
            if (Succeeded(released) || released.code == CABBIRD_STATUS_V1_NOT_FOUND) c.stopCleanup = {};
            else result = released;
        }

        if (!c.engine.ReleaseHandlesLifecycle(c.il2cpp)) {
            result = MakeStatus(CABBIRD_STATUS_V1_FAILED);
        }
        if (!c.store.Stop()) {
            LogWarningOnce(c, "Failed to flush settings on stop");
        }
        if (c.window.id != 0u) {
            const auto released = c.windows->release_window(c.windows->user, c.window);
            if (Succeeded(released) || released.code == CABBIRD_STATUS_V1_NOT_FOUND) c.window = {};
            else result = released;
        }
        return result;
    } catch (...) {
        return MakeStatus(CABBIRD_STATUS_V1_FAILED);
    }
}

void CABBIRD_CALL Unload(void* raw) noexcept {
    g_active.store(nullptr, std::memory_order_release);
    try {
        delete static_cast<Context*>(raw);
    } catch (...) {}
}

void CABBIRD_CALL Update(void* raw, double) noexcept {
    try {
        auto& c = *static_cast<Context*>(raw);
        if (!c.running.load(std::memory_order_acquire)) return;
        c.gameThreadId.store(GetCurrentThreadId(), std::memory_order_release);

        Settings settings{};
        {
            std::scoped_lock lock(c.settingsMutex);
            settings = c.settings;
        }
        c.flagEnabled.store(settings.enabled != 0, std::memory_order_release);
        c.flagSyncHeroSkins.store(settings.syncHeroSkins != 0, std::memory_order_release);
        c.flagIncludeDorm.store(settings.includeDormStory != 0, std::memory_order_release);
        c.flagSyncWorldNpcs.store(settings.syncWorldHeroNpcs != 0, std::memory_order_release);
        c.flagFixCompanionPose.store(settings.fixCompanionHairPose != 0, std::memory_order_release);
        c.flagEnableCompanionCloth.store(settings.enableCompanionClothPhysics != 0, std::memory_order_release);
        c.flagFullCompanionCloth.store(settings.fullCompanionClothPhysics != 0, std::memory_order_release);

        TickPayload payload{};
        payload.context = &c;
        payload.settings = settings;
        payload.signalPending = c.storySignalPending.exchange(false, std::memory_order_acq_rel);
        payload.forceReapply = c.forceReapplyPending.exchange(false, std::memory_order_acq_rel);
        payload.dumpDiag = c.dumpDiagPending.exchange(false, std::memory_order_acq_rel);

        static_cast<void>(c.il2cpp->with_runtime_v2(c.il2cpp->user, RunGameTick, &payload));
    } catch (...) {}
}

void CABBIRD_CALL Draw(void* raw, const CabbirdUiServiceV1* ui) noexcept {
    try {
        auto& c = *static_cast<Context*>(raw);
        if (c.clipboardCopyPending.exchange(false, std::memory_order_acq_rel)) {
            std::string report;
            {
                std::scoped_lock lock(c.diagReportMutex);
                report = std::move(c.pendingClipboardReport);
            }
            const bool ok = CopyUtf8ToClipboard(report);
            c.lastDiagClipboardOk.store(ok, std::memory_order_release);
        }

        if (!ui || !HAS_UI_FIELD(ui, text) || !HAS_UI_FIELD(ui, checkbox) || !HAS_UI_FIELD(ui, button) ||
            !HAS_UI_FIELD(ui, separator) || c.window.id == 0u) {
            return;
        }

        CabbirdWindowStateV1 state{sizeof(state)};
        if (!Succeeded(c.windows->state(c.windows->user, c.window, &state)) || state.open == 0) {
            return;
        }
        std::int32_t visible{};
        if (!Succeeded(c.windows->begin(c.windows->user, c.window, 0u, &visible))) {
            return;
        }
        struct EndWin {
            const CabbirdWindowServiceV1* windows;
            CabbirdGenerationHandleV1 handle;
            ~EndWin() { static_cast<void>(windows->end(windows->user, handle)); }
        } endWin{c.windows, c.window};

        if (visible == 0) return;

        {
            std::scoped_lock lock(c.settingsMutex);
            const Settings before = c.settings;

            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.enabled",
                                                 "Sync equipped outfits to story cutscenes", "su.enabled")),
                         &c.settings.enabled);

            ui->separator(ui->user);
            ui->text(ui->user, StringView(c.text.Text("settings.section_companions", "Companion hero skins")));
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.sync_hero_skins",
                                                 "Sync equipped companion hero skins in story", "su.hero_skins")),
                         &c.settings.syncHeroSkins);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.sync_world_hero_npcs",
                                                 "Also sync companion skins for world quest NPCs", "su.world_npcs")),
                         &c.settings.syncWorldHeroNpcs);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.fix_companion_hair_pose",
                                                 "Fix hair & cloth bone conflict for companion skins", "su.fix_pose")),
                         &c.settings.fixCompanionHairPose);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.enable_companion_cloth",
                                                 "Enable cloth & hair physics for companion skins (MagicaCloth2)",
                                                 "su.mc2_on")),
                         &c.settings.enableCompanionClothPhysics);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.full_companion_cloth_weight",
                                                 "Full cloth physics strength (1.0; off uses default 0.2)",
                                                 "su.mc2_full")),
                         &c.settings.fullCompanionClothPhysics);

            ui->separator(ui->user);
            ui->text(ui->user, StringView(c.text.Text("settings.section_parts", "Protagonist outfit parts")));
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.include_accessories",
                                                 "Include accessories (head / chest / back)", "su.acc")),
                         &c.settings.includeAccessories);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.include_stockings",
                                                 "Include stockings and denier settings", "su.stock")),
                         &c.settings.includeStockings);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.include_weapon", "Include weapon appearance slot",
                                                 "su.weapon")),
                         &c.settings.includeWeapon);

            ui->separator(ui->user);
            ui->text(ui->user, StringView(c.text.Text("settings.section_scope", "Coverage & trigger")));
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.include_dorm",
                                                 "Also sync dormitory story cutscenes", "su.dorm")),
                         &c.settings.includeDormStory);
            ui->checkbox(ui->user,
                         StringView(c.text.Label("settings.use_hook",
                                                 "Use instant StoryController hook (recommended)", "su.hook")),
                         &c.settings.useMethodHook);

            if (ui->button(ui->user, StringView(c.text.Label("actions.reapply", "Re-apply outfits now", "su.reapply")),
                           0.0f, 0.0f) != 0) {
                c.forceReapplyPending.store(true, std::memory_order_release);
            }
            if (ui->button(ui->user,
                           StringView(c.text.Label("actions.copy_diag", "Copy story diagnostics", "su.copy_diag")),
                           0.0f, 0.0f) != 0) {
                c.dumpDiagPending.store(true, std::memory_order_release);
            }
            const auto diagLines = c.lastDiagLineCount.load(std::memory_order_acquire);
            if (diagLines > 0u) {
                const auto linesStr = std::to_string(diagLines);
                const std::string_view diagArgs[]{linesStr};
                if (c.lastDiagClipboardOk.load(std::memory_order_acquire)) {
                    ui->text(ui->user,
                             StringView(c.text.Format("status.diag_copied",
                                                      "Diagnostics copied to clipboard & log ({0} lines)", diagArgs)));
                } else {
                    ui->text(ui->user,
                             StringView(c.text.Format("status.diag_logged",
                                                      "Diagnostics written to Cabbird log ({0} lines)", diagArgs)));
                }
            }

            Sanitize(c.settings);
            if (c.settings != before) {
                static_cast<void>(c.store.QueueSave(c.settings));
            }
        }

        RuntimeSnapshot snap{};
        {
            std::scoped_lock lock(c.statusMutex);
            snap = c.status;
        }

        ui->separator(ui->user);
        ui->text(ui->user, StringView(c.text.Text("status.section", "Live status")));
        if (!snap.worldReady) {
            ui->text(ui->user, StringView(c.text.Text("status.waiting_world", "Waiting for game world")));
            return;
        }

        const auto clothStr = std::to_string(snap.equippedClothId);
        const std::string_view clothArgs[]{clothStr};
        ui->text(ui->user,
                 StringView(c.text.Format("status.equipped_cloth", "Protagonist outfit ID: {0}", clothArgs)));

        const auto heroSkinsStr = std::to_string(snap.equippedHeroSkinsCount);
        const std::string_view heroSkinsArgs[]{heroSkinsStr};
        ui->text(ui->user,
                 StringView(c.text.Format("status.hero_skins_ready", "Equipped companion skins: {0}", heroSkinsArgs)));

        if (snap.storyActive) {
            const auto storyIdStr = std::to_string(snap.storyId);
            const auto targetStr = std::to_string(snap.activeTargetCount);
            const std::string_view storyArgs[]{storyIdStr, targetStr};
            ui->text(ui->user,
                     StringView(c.text.Format("status.story_active",
                                              "Story state: Active (Story #{0}, targets: {1})", storyArgs)));
        } else if (snap.dormActive) {
            const auto targetStr = std::to_string(snap.activeTargetCount);
            const std::string_view dormArgs[]{targetStr};
            ui->text(ui->user,
                     StringView(c.text.Format("status.dorm_active",
                                              "Story state: Dorm story active (targets: {0})", dormArgs)));
        } else {
            ui->text(ui->user, StringView(c.text.Text("status.story_idle", "Story state: Idle (standing by)")));
        }

        if (!snap.storyClothPart.empty()) {
            const std::string_view partArgs[]{snap.storyClothPart};
            ui->text(ui->user,
                     StringView(c.text.Format("status.story_cloth_part", "Story cloth part: {0}", partArgs)));
        }

        const auto syncStr = std::to_string(snap.totalSyncedCount);
        const std::string_view syncArgs[]{syncStr};
        ui->text(ui->user, StringView(c.text.Format("status.sync_count", "Protagonist outfit syncs: {0}", syncArgs)));

        const auto heroSwapStr = std::to_string(snap.totalHeroSkinSwaps);
        const std::string_view heroSwapArgs[]{heroSwapStr};
        ui->text(ui->user,
                 StringView(c.text.Format("status.hero_sync_count", "Companion skin swaps: {0}", heroSwapArgs)));

        if (!snap.lastHeroSwap.empty()) {
            const std::string_view lastArgs[]{snap.lastHeroSwap};
            ui->text(ui->user,
                     StringView(c.text.Format("status.last_hero_swap", "Last companion swap: {0}", lastArgs)));
        }

        if (snap.hooksAttached) {
            ui->text(ui->user, StringView(c.text.Text("status.hook_attached",
                                                      "Protagonist trigger: Instant Hook + frame guard")));
        } else {
            ui->text(ui->user, StringView(c.text.Text("status.hook_polling", "Protagonist trigger: Frame polling")));
        }

        if (snap.heroHooksDesired > 0u && snap.heroHooksAttached > 0u) {
            const auto attachedStr = std::to_string(snap.heroHooksAttached);
            const auto desiredStr = std::to_string(snap.heroHooksDesired);
            const std::string_view hArgs[]{attachedStr, desiredStr};
            ui->text(ui->user,
                     StringView(c.text.Format("status.hero_hooks_active",
                                              "Companion hooks: Active ({0}/{1})", hArgs)));
        } else {
            ui->text(ui->user, StringView(c.text.Text("status.hero_hooks_inactive", "Companion hooks: Inactive")));
        }
    } catch (...) {}
}

} // namespace

CABBIRD_SDK_EXPORT CabbirdStatusV1 CABBIRD_CALL CabbirdPluginEntryV1(
    CabbirdPluginDescriptorV1* descriptor) {
    if (!descriptor || descriptor->struct_size < sizeof(*descriptor)) {
        return {CABBIRD_STATUS_V1_INVALID_ARGUMENT, 0u, {nullptr, 0u}};
    }
    *descriptor = {sizeof(*descriptor),
                   CABBIRD_PLUGIN_API_V1_MAJOR,
                   CABBIRD_PLUGIN_API_V1_MINOR,
                   StringView(plugin_metadata::id),
                   StringView(plugin_metadata::name),
                   StringView(plugin_metadata::author),
                   StringView(plugin_metadata::version),
                   Load,
                   Start,
                   Stop,
                   Unload,
                   Update,
                   Draw};
    return Ok();
}
