#pragma once

#include "hero_skin_registry.hpp"
#include "il2cpp_runtime.hpp"
#include "settings.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace skin_unified {

struct RuntimeSnapshot {
    bool worldReady{};
    bool storyActive{};
    bool dormActive{};
    std::int32_t storyId{};
    std::int32_t equippedClothId{};
    std::int32_t activeTargetCount{};
    std::uint32_t totalSyncedCount{};
    std::string storyClothPart;
    bool hooksAttached{};
    std::uint32_t equippedHeroSkinsCount{};
    std::uint32_t totalHeroSkinSwaps{};
    std::uint32_t heroHooksAttached{};
    std::uint32_t heroHooksDesired{};
    std::string lastHeroSwap;
};

class OutfitEngine final {
public:
    static constexpr const char* kGameFlow = "Azur.Gameplay.Flows.GameFlow";
    static constexpr const char* kWorld = "Lens.Gameplay.Modules.Azur.AzurWorld";
    static constexpr const char* kAvatarMgr = "Azur.Gameplay.PlayerModule.AvatarManager";
    static constexpr const char* kAvatarData = "Azur.Gameplay.PlayerModule.AvatarData";
    static constexpr const char* kAvatarCtrl = "Azur.Gameplay.PlayerModule.AvatarController";
    static constexpr const char* kModType = "Azur.Gameplay.PlayerModule.EPlayerModType";
    static constexpr const char* kAnimCtrlType = "Lens.Gameplay.Modules.BigWorld.AnimatorControllerType";
    static constexpr const char* kBiologyAvatar = "Lens.Gameplay.Managers.CostumeChangeManager.BiologyAvatar";
    static constexpr const char* kPartType = "Lens.Gameplay.Managers.CostumeChangeManager.PartAsset.PartType";
    static constexpr const char* kClothesRegion =
        "Lens.Gameplay.Managers.CostumeChangeManager.ClothesControl.EClothesRegion";
    static constexpr const char* kStoryMgr = "Lens.Gameplay.Story.StoryManager";
    static constexpr const char* kStoryCtrl = "Lens.Gameplay.Story.StoryController";
    static constexpr const char* kStorySection = "Lens.Gameplay.Story.StorySection";
    static constexpr const char* kStoryAvatar = "Lens.Gameplay.Story.StoryAvatar";
    static constexpr const char* kCharActor = "Lens.Gameplay.Story.CharacterActor";
    static constexpr const char* kStoryActor = "Lens.Gameplay.Story.StoryActor";
    static constexpr const char* kStoryRuntimeHelper = "Lens.Gameplay.Story.StoryRuntimeHelper";
    static constexpr const char* kStoryResMgr = "Lens.Gameplay.Story.StoryResManager";
    static constexpr const char* kStoryResUnit = "Lens.Gameplay.Story.ResStream.StoryResUnit";
    static constexpr const char* kStoryResEntry = "Lens.Gameplay.Story.ResStream.StoryResEntry";
    static constexpr const char* kCharResEntry = "Lens.Gameplay.Story.ResStream.CharacterResEntry";
    static constexpr const char* kCharResUnit = "Lens.Gameplay.Story.ResStream.CharacterResUnit";
    static constexpr const char* kMainPlayerResUnit = "Lens.Gameplay.Story.ResStream.MainPlayerResUnit";
    static constexpr const char* kDormMgr = "Lens.Gameplay.DormProcess.DormProcessManager";
    static constexpr const char* kDormCtrl = "Lens.Gameplay.DormProcess.DormProcessController";
    static constexpr const char* kDormActor = "Lens.Gameplay.DormProcess.DormProcessActor";
    static constexpr const char* kDormCharActor = "Lens.Gameplay.DormProcess.DormProcessCharacterActor";
    static constexpr const char* kDormRuntimeHelper = "Lens.Gameplay.DormProcess.DormProcessRuntimeHelper";
    static constexpr const char* kDormResMgr = "Lens.Gameplay.DormProcess.DormProcessResManager";
    static constexpr const char* kNpcData = "Lens.Gameplay.Modules.BigWorld.NpcData";
    static constexpr const char* kMc2ClothMgr = "MagicaCloth2.ClothManager";
    static constexpr const char* kUnityObject = "UnityEngine.Object";
    static constexpr const char* kUnityComponent = "UnityEngine.Component";
    static constexpr const char* kUnityGameObject = "UnityEngine.GameObject";
    static constexpr const char* kUnityTransform = "UnityEngine.Transform";
    static constexpr const char* kUnityScene = "UnityEngine.SceneManagement.Scene";
    static constexpr const char* kUnityTime = "UnityEngine.Time";

    static constexpr std::int32_t kHeroIdMale = 199001;
    static constexpr std::int32_t kHeroIdFemale = 199002;
    static constexpr double kIdleScanIntervalSec = 0.08;
    static constexpr double kActiveScanIntervalSec = 0.15;
    static constexpr double kRetryBackoffSec = 0.40;
    static constexpr std::int32_t kMaxRetriesPerTarget = 6;

    [[nodiscard]] HeroSkinRegistry& HeroSkins() noexcept { return heroSkins_; }
    [[nodiscard]] const HeroSkinRegistry& HeroSkins() const noexcept { return heroSkins_; }
    [[nodiscard]] rt::Cache& Cache() noexcept { return cache_; }

    void Tick(const CabbirdIl2CppApiV2& api, const Settings& settings, bool signalPending, bool forceReapply,
              bool hooksAttached, std::uint32_t heroHooksAttached, std::uint32_t heroHooksDesired,
              RuntimeSnapshot& outSnapshot, std::string& outWarning) {
        rt::Runtime r(api, &cache_);
        RuntimeSnapshot snap{};
        snap.hooksAttached = hooksAttached;
        snap.heroHooksAttached = heroHooksAttached;
        snap.heroHooksDesired = heroHooksDesired;
        snap.totalSyncedCount = totalSyncedCount_;
        snap.totalHeroSkinSwaps = heroSkins_.TotalSwaps();
        snap.lastHeroSwap = heroSkins_.LastSwapSummary();

        if (!WorldReady(r)) {
            ClearTracking();
            heroSkins_.Clear();
            outSnapshot = snap;
            return;
        }
        snap.worldReady = true;

        const double now = ReadRealtime(r);
        if (now < lastTickTime_) {
            ClearTracking();
            heroSkins_.Clear();
        }
        lastTickTime_ = now;

        auto* storyMgr = TryGetStoryMgr(r);
        auto* storyCtrl = storyMgr ? TryGetStoryController(r, storyMgr) : nullptr;
        const bool storyPlaying = storyMgr && IsStoryPlaying(r, storyMgr);
        const bool storyActive = (storyCtrl != nullptr) || storyPlaying;

        auto* dormMgr = settings.includeDormStory ? TryGetDormMgr(r) : nullptr;
        auto* dormCtrl = dormMgr ? TryGetDormController(r, dormMgr) : nullptr;
        const bool dormPlaying = dormMgr && IsDormPlaying(r, dormMgr);
        const bool dormActive = (dormCtrl != nullptr) || dormPlaying;

        snap.storyActive = storyActive;
        snap.dormActive = dormActive;
        if (storyMgr && storyActive) {
            snap.storyId = ReadStoryId(r, storyMgr);
        }

        // Throttle idle scans to keep overhead near zero outside cutscenes, while keeping companion skin map fresh.
        const bool anyStory = storyActive || dormActive;
        if (!anyStory) {
            if (!appliedTargets_.empty() || !pendingNoCtrlSince_.empty()) {
                ClearTracking();
            }
            if (!forceReapply && !signalPending && (now - lastIdleSelfRead_) < 0.5) {
                snap.equippedClothId = lastKnownClothId_;
                snap.equippedHeroSkinsCount = heroSkins_.ActiveSkinCount();
                outSnapshot = snap;
                return;
            }
            lastIdleSelfRead_ = now;
            auto* avatarMgr = TryGetAvatarMgr(r);
            auto* selfData = avatarMgr ? TryGetSelfData(r, avatarMgr) : nullptr;
            if (selfData) {
                lastKnownClothId_ = ReadClothId(r, selfData);
            }
            if (settings.enabled && settings.syncHeroSkins) {
                heroSkins_.Refresh(r, forceReapply);
            }
            snap.equippedClothId = lastKnownClothId_;
            snap.equippedHeroSkinsCount = heroSkins_.ActiveSkinCount();
            outSnapshot = snap;
            return;
        }

        const bool settingsChanged = !hasLastSettings_ || !(settings == lastSettings_);
        lastSettings_ = settings;
        hasLastSettings_ = true;

        if (settings.enabled && settings.syncHeroSkins &&
            (forceReapply || settingsChanged || !heroSkins_.HasActiveSkins() || (now - lastHeroScanTime_) >= 1.5)) {
            lastHeroScanTime_ = now;
            heroSkins_.Refresh(r, forceReapply);
        }
        snap.equippedHeroSkinsCount = heroSkins_.ActiveSkinCount();

        // During story: run immediately on hook signal, force button, settings change, or first-time detection;
        // otherwise re-scan periodically to catch newly spawned actors or post-load blendshape rebinding.
        const bool urgent = signalPending || forceReapply || settingsChanged || appliedTargets_.empty() ||
                            !pendingNoCtrlSince_.empty() || HasPendingPostLoadRebind();
        if (!urgent && (now - lastActiveScanTime_) < kActiveScanIntervalSec) {
            snap.equippedClothId = lastKnownClothId_;
            snap.activeTargetCount = lastTargetCount_;
            snap.storyClothPart = lastStoryClothPart_;
            outSnapshot = snap;
            return;
        }
        lastActiveScanTime_ = now;

        BindEnums(r);

        auto* avatarMgr = TryGetAvatarMgr(r);
        auto* selfData = avatarMgr ? TryGetSelfData(r, avatarMgr) : nullptr;
        if (!avatarMgr || !selfData) {
            outSnapshot = snap;
            return;
        }

        const std::int32_t selfSex = ReadAvatarSex(r, selfData);
        const std::int32_t selfClothId = ReadClothId(r, selfData);
        lastKnownClothId_ = selfClothId;
        snap.equippedClothId = selfClothId;

        const std::int32_t defaultClothId = ReadDefaultClothId(r, avatarMgr, selfSex);
        const std::uint64_t outfitSignature = ComputeOutfitSignature(r, selfData, settings);

        std::vector<StoryTarget> targets;
        std::unordered_set<std::int32_t> seenIds;
        if (storyMgr && storyActive) {
            CollectStoryTargets(r, storyMgr, storyCtrl, targets, seenIds);
        }
        if (dormMgr && dormActive) {
            CollectDormTargets(r, dormMgr, dormCtrl, targets, seenIds);
        }

        PruneStaleTargets(seenIds);
        lastTargetCount_ = static_cast<std::int32_t>(targets.size());
        snap.activeTargetCount = lastTargetCount_;

        std::string observedClothPart;
        for (auto& target : targets) {
            try {
                ProcessTarget(r, avatarMgr, selfData, selfSex, selfClothId, defaultClothId, outfitSignature,
                              settings, forceReapply, now, target, observedClothPart, outWarning);
            } catch (const std::exception& e) {
                if (outWarning.empty()) outWarning = e.what();
            } catch (...) {
                if (outWarning.empty()) outWarning = "Failed while syncing story protagonist outfit";
            }
        }

        if (!observedClothPart.empty()) {
            lastStoryClothPart_ = observedClothPart;
        }
        snap.storyClothPart = lastStoryClothPart_;
        snap.totalSyncedCount = totalSyncedCount_;
        snap.equippedHeroSkinsCount = heroSkins_.ActiveSkinCount();
        snap.totalHeroSkinSwaps = heroSkins_.TotalSwaps();
        snap.lastHeroSwap = heroSkins_.LastSwapSummary();
        outSnapshot = snap;
    }

    void CleanupGame(const CabbirdIl2CppApiV2&) noexcept {
        ClearTracking();
        heroSkins_.Clear();
        ResetEnums();
        cache_.Clear();
        lastTickTime_ = -1.0;
        lastActiveScanTime_ = -10.0;
        lastIdleSelfRead_ = -10.0;
        lastHeroScanTime_ = -10.0;
        lastKnownClothId_ = 0;
        lastTargetCount_ = 0;
        lastStoryClothPart_.clear();
    }

    bool ReleaseHandlesLifecycle(const CabbirdIl2CppServiceV2*) noexcept {
        // No persistent managed GC handles are stored across frames.
        return true;
    }

private:
    struct StoryTarget {
        std::int32_t bioInstanceId{};
        rt::Object* bio{};
        rt::Object* ctrl{};
        rt::Object* go{};
        rt::Object* actor{}; // CharacterActor if available
        std::int32_t hintHeroId{};
    };

    struct AppliedTargetState {
        std::uint64_t appliedSignature{};
        std::int32_t expectedClothId{};
        bool appliedCustom{};
        std::int32_t retryCount{};
        double lastApplyTime{-10.0};
        bool postLoadRebound{};
    };

    void ClearTracking() noexcept {
        appliedTargets_.clear();
        pendingNoCtrlSince_.clear();
        lastTargetCount_ = 0;
        lastStoryClothPart_.clear();
    }

    void ResetEnums() noexcept {
        enumsBound_ = false;
        modTypeCloth_ = -1;
        regionCloth_ = -1;
        regionHead_ = -1;
        regionBreast_ = -1;
        regionBack_ = -1;
        regionWeapon_ = -1;
        regionStocking_ = -1;
        partTypeCloth_ = -1;
        defaultAnimType_ = 1;
    }

    void BindEnums(rt::Runtime& r) noexcept {
        if (enumsBound_) return;
        enumsBound_ = true;
        if (auto v = r.TryEnum(kModType, "Cloth")) modTypeCloth_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Cloth")) regionCloth_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Head")) regionHead_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Breast")) regionBreast_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Back")) regionBack_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Weapon")) regionWeapon_ = *v;
        if (auto v = r.TryEnum(kClothesRegion, "Stocking")) regionStocking_ = *v;
        if (auto v = r.TryEnum(kPartType, "cloth")) partTypeCloth_ = *v;
        if (auto v = r.TryEnum(kAnimCtrlType, "World")) defaultAnimType_ = *v;
    }

    [[nodiscard]] bool HasPendingPostLoadRebind() const noexcept {
        for (const auto& [_, st] : appliedTargets_) {
            if (st.appliedCustom && !st.postLoadRebound) return true;
        }
        return false;
    }

    void PruneStaleTargets(const std::unordered_set<std::int32_t>& liveIds) noexcept {
        for (auto it = appliedTargets_.begin(); it != appliedTargets_.end();) {
            if (liveIds.find(it->first) == liveIds.end()) it = appliedTargets_.erase(it);
            else ++it;
        }
        for (auto it = pendingNoCtrlSince_.begin(); it != pendingNoCtrlSince_.end();) {
            if (liveIds.find(it->first) == liveIds.end()) it = pendingNoCtrlSince_.erase(it);
            else ++it;
        }
    }

    static bool WorldReady(rt::Runtime& r) noexcept {
        try {
            if (const auto* inLoad = r.TryMethod(kGameFlow, "get_inLoading", "System.Boolean", {}, true)) {
                if (r.Value<bool>(r.Invoke(inLoad))) return false;
            }
            if (const auto* created = r.TryMethod(kWorld, "get_WorldCreated", "System.Boolean", {}, true)) {
                if (!r.Value<bool>(r.Invoke(created))) return false;
            }
            if (const auto* exiting = r.TryMethod(kWorld, "get_IsExiting", "System.Boolean", {}, true)) {
                if (r.Value<bool>(r.Invoke(exiting))) return false;
            }
            const auto* getInst = r.TryMethod(kWorld, "get_Instance", kWorld, {}, true);
            if (!getInst || !r.Invoke(getInst)) return false;
            return true;
        } catch (...) {
            return false;
        }
    }

    static double ReadRealtime(rt::Runtime& r) noexcept {
        try {
            if (const auto* m = r.TryMethod(kUnityTime, "get_realtimeSinceStartupAsDouble", "System.Double", {}, true)) {
                return r.Value<double>(r.Invoke(m));
            }
        } catch (...) {}
        return 0.0;
    }

    static bool IsUnityAlive(rt::Runtime& r, rt::Object* obj) noexcept {
        if (!obj) return false;
        try {
            const auto* opImp = r.TryMethod(kUnityObject, "op_Implicit", "System.Boolean", {kUnityObject}, true);
            if (!opImp) return true;
            return r.Value<bool>(r.Invoke(opImp, nullptr, {obj}));
        } catch (...) {
            return false;
        }
    }

    static std::int32_t GetInstanceId(rt::Runtime& r, rt::Object* obj) noexcept {
        if (!obj) return 0;
        try {
            const auto* m = r.TryMethod(kUnityObject, "GetInstanceID", "System.Int32");
            if (!m) return 0;
            return r.Value<std::int32_t>(r.Invoke(m, obj));
        } catch (...) {
            return 0;
        }
    }

    static rt::Object* TryGetAvatarMgr(rt::Runtime& r) noexcept {
        try {
            const auto* m = r.TryMethod(kWorld, "get_avatarMgr", kAvatarMgr, {}, true);
            return m ? r.Invoke(m) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* TryGetSelfData(rt::Runtime& r, rt::Object* avatarMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kAvatarMgr, "GetSelfData", kAvatarData);
            return m ? r.Invoke(m, avatarMgr) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* TryGetStoryMgr(rt::Runtime& r) noexcept {
        try {
            const auto* m = r.TryMethod(kWorld, "get_StoryMgr", kStoryMgr, {}, true);
            return m ? r.Invoke(m) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* TryGetStoryController(rt::Runtime& r, rt::Object* storyMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kStoryMgr, "get_controller", kStoryCtrl);
            return m ? r.Invoke(m, storyMgr) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static bool IsStoryPlaying(rt::Runtime& r, rt::Object* storyMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kStoryMgr, "get_IsPlaying", "System.Boolean");
            return m && r.Value<bool>(r.Invoke(m, storyMgr));
        } catch (...) {
            return false;
        }
    }

    static std::int32_t ReadStoryId(rt::Runtime& r, rt::Object* storyMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kStoryMgr, "get_storyId", "System.Int32");
            return m ? r.Value<std::int32_t>(r.Invoke(m, storyMgr)) : 0;
        } catch (...) {
            return 0;
        }
    }

    static rt::Object* TryGetDormMgr(rt::Runtime& r) noexcept {
        try {
            const auto* m = r.TryMethod(kWorld, "get_DormProcessMgr", kDormMgr, {}, true);
            return m ? r.Invoke(m) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* TryGetDormController(rt::Runtime& r, rt::Object* dormMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kDormMgr, "get_controller", kDormCtrl);
            return m ? r.Invoke(m, dormMgr) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static bool IsDormPlaying(rt::Runtime& r, rt::Object* dormMgr) noexcept {
        try {
            const auto* m = r.TryMethod(kDormMgr, "get_IsPlaying", "System.Boolean");
            return m && r.Value<bool>(r.Invoke(m, dormMgr));
        } catch (...) {
            return false;
        }
    }

    static std::int32_t ReadAvatarSex(rt::Runtime& r, rt::Object* avatarData) noexcept {
        if (!avatarData) return 0;
        try {
            const auto* m = r.TryMethod(kAvatarData, "get_Sex", "System.Int32");
            return m ? r.Value<std::int32_t>(r.Invoke(m, avatarData)) : 0;
        } catch (...) {
            return 0;
        }
    }

    static std::int32_t ReadClothId(rt::Runtime& r, rt::Object* avatarData) noexcept {
        if (!avatarData) return 0;
        try {
            const auto* m = r.TryMethod(kAvatarData, "GetClothId", "System.Int32");
            return m ? r.Value<std::int32_t>(r.Invoke(m, avatarData)) : 0;
        } catch (...) {
            return 0;
        }
    }

    static std::int32_t ReadDefaultClothId(rt::Runtime& r, rt::Object* avatarMgr, std::int32_t sex) noexcept {
        try {
            if (sex > 0) {
                if (const auto* getDef = r.TryMethod(kAvatarMgr, "GetDefaultData", kAvatarData, {"System.Int32"})) {
                    auto arg = sex;
                    if (auto* defData = r.Invoke(getDef, avatarMgr, {&arg})) {
                        const auto id = ReadClothId(r, defData);
                        if (id > 0) return id;
                    }
                }
            }
            if (auto* f = r.TryField(kAvatarData, "Default_Cloth_ID", "System.Int32", true)) {
                return r.Static<std::int32_t>(f);
            }
        } catch (...) {}
        return 0;
    }

    static rt::Object* FindBioInGameObject(rt::Runtime& r, rt::Object* go) noexcept {
        if (!IsUnityAlive(r, go)) return nullptr;
        try {
            const auto* getComp = r.TryMethod(kUnityGameObject, "GetComponentInChildren", kUnityComponent,
                                              {"System.Type", "System.Boolean"});
            auto* bioType = r.SystemType(kBiologyAvatar);
            if (!getComp || !bioType) return nullptr;
            bool includeInactive = true;
            auto* comp = r.Invoke(getComp, go, {bioType, &includeInactive});
            return IsUnityAlive(r, comp) ? comp : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* GetAvatarControllerFromBio(rt::Runtime& r, rt::Object* bio) noexcept {
        if (!IsUnityAlive(r, bio)) return nullptr;
        try {
            const auto* m = r.TryMethod(kBiologyAvatar, "get_avatarController", kAvatarCtrl);
            return m ? r.Invoke(m, bio) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static void AddOrMergeTarget(rt::Runtime& r, std::vector<StoryTarget>& targets,
                                 std::unordered_set<std::int32_t>& seenIds, rt::Object* bio, rt::Object* ctrl,
                                 rt::Object* go, rt::Object* actor, std::int32_t hintHeroId) noexcept {
        if (!IsUnityAlive(r, bio)) return;
        const auto bioId = GetInstanceId(r, bio);
        if (bioId == 0) return;

        if (!ctrl) ctrl = GetAvatarControllerFromBio(r, bio);
        if (seenIds.find(bioId) != seenIds.end()) {
            for (auto& existing : targets) {
                if (existing.bioInstanceId != bioId) continue;
                if (!existing.ctrl && ctrl) existing.ctrl = ctrl;
                if (!existing.go && go) existing.go = go;
                if (!existing.actor && actor) existing.actor = actor;
                if (existing.hintHeroId == 0 && hintHeroId != 0) existing.hintHeroId = hintHeroId;
                break;
            }
            return;
        }
        seenIds.insert(bioId);
        targets.push_back(StoryTarget{bioId, bio, ctrl, go, actor, hintHeroId});
    }

    static void CollectStoryTargets(rt::Runtime& r, rt::Object* storyMgr, rt::Object* storyCtrl,
                                    std::vector<StoryTarget>& targets,
                                    std::unordered_set<std::int32_t>& seenIds) noexcept {
        std::int32_t defaultHeroId = kHeroIdFemale;
        try {
            if (const auto* isMaleM = r.TryMethod(kStoryMgr, "get_IsMale", "System.Boolean")) {
                defaultHeroId = r.Value<bool>(r.Invoke(isMaleM, storyMgr)) ? kHeroIdMale : kHeroIdFemale;
            }
        } catch (...) {}

        // 1. Primary path: StoryController.m_MainPlayerAvatarController / mainPlayerGo / mainPlayerAvatar
        if (storyCtrl) {
            try {
                rt::Object* ctrl{};
                if (auto* fCtrl = r.TryField(kStoryCtrl, "m_MainPlayerAvatarController", kAvatarCtrl)) {
                    ctrl = r.Read<rt::Object*>(storyCtrl, fCtrl);
                }
                rt::Object* go{};
                if (const auto* getGo = r.TryMethod(kStoryCtrl, "get_mainPlayerGo", kUnityGameObject)) {
                    go = r.Invoke(getGo, storyCtrl);
                }
                rt::Object* bio{};
                if (ctrl) {
                    if (const auto* getBio = r.TryMethod(kAvatarCtrl, "get_BiologyData", kBiologyAvatar)) {
                        bio = r.Invoke(getBio, ctrl);
                    }
                }
                if (!IsUnityAlive(r, bio)) {
                    if (const auto* getAv = r.TryMethod(kStoryCtrl, "get_mainPlayerAvatar", kStoryAvatar)) {
                        if (auto* stAv = r.Invoke(getAv, storyCtrl)) {
                            if (const auto* getBio = r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                                bio = r.Invoke(getBio, stAv);
                            }
                        }
                    }
                }
                if (!IsUnityAlive(r, bio) && IsUnityAlive(r, go)) {
                    bio = FindBioInGameObject(r, go);
                }
                if (IsUnityAlive(r, bio)) {
                    AddOrMergeTarget(r, targets, seenIds, bio, ctrl, IsUnityAlive(r, go) ? go : nullptr, nullptr,
                                     defaultHeroId);
                }
            } catch (...) {}
        }

        // 2. Secondary path: CharacterActor components under StoryRoot with isMainPlayer == true or hero unitId
        try {
            rt::Object* storyRoot{};
            if (const auto* getRoot = r.TryMethod(kStoryMgr, "get_StoryRoot", kUnityGameObject)) {
                storyRoot = r.Invoke(getRoot, storyMgr);
            }
            if (IsUnityAlive(r, storyRoot)) {
                const auto* getComps = r.TryMethod(kUnityGameObject, "GetComponentsInChildren",
                                                   "UnityEngine.Component[]", {"System.Type", "System.Boolean"});
                auto* actorType = r.SystemType(kCharActor);
                if (getComps && actorType) {
                    bool includeInactive = true;
                    auto* arr = r.Invoke(getComps, storyRoot, {actorType, &includeInactive});
                    for (auto* actor : r.Items(arr, 256u)) {
                        try {
                            if (!IsUnityAlive(r, actor)) continue;
                            bool isMain = false;
                            if (auto* fMain = r.TryField(kCharActor, "isMainPlayer", "System.Boolean")) {
                                isMain = r.Read<bool>(actor, fMain);
                            }
                            std::int32_t unitId = 0;
                            if (auto* fUnit = r.TryField(kCharActor, "unitId", "System.Int32")) {
                                unitId = r.Read<std::int32_t>(actor, fUnit);
                            }
                            if (!isMain && unitId != kHeroIdMale && unitId != kHeroIdFemale) continue;

                            rt::Object* bio{};
                            if (const auto* getAv = r.TryMethod(kCharActor, "get_avatar", kStoryAvatar)) {
                                if (auto* stAv = r.Invoke(getAv, actor)) {
                                    if (const auto* getBio =
                                            r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                                        bio = r.Invoke(getBio, stAv);
                                    }
                                }
                            }
                            rt::Object* actorGo{};
                            if (const auto* getGo = r.TryMethod(kUnityComponent, "get_gameObject", kUnityGameObject)) {
                                actorGo = r.Invoke(getGo, actor);
                            }
                            if (!IsUnityAlive(r, bio) && IsUnityAlive(r, actorGo)) {
                                bio = FindBioInGameObject(r, actorGo);
                            }
                            if (IsUnityAlive(r, bio)) {
                                const auto heroHint =
                                    (unitId == kHeroIdMale || unitId == kHeroIdFemale) ? unitId : defaultHeroId;
                                AddOrMergeTarget(r, targets, seenIds, bio, nullptr, actorGo, actor, heroHint);
                            }
                        } catch (...) {}
                    }
                }
            }
        } catch (...) {}

        // 3. BPlus avatars list on StorySection (in case B+ timeline is mounted outside StoryRoot)
        try {
            rt::Object* section{};
            if (const auto* getSec = r.TryMethod(kStoryMgr, "get_Section", kStorySection)) {
                section = r.Invoke(getSec, storyMgr);
            }
            if (IsUnityAlive(r, section)) {
                if (auto* fBPlus = r.TryField(kStorySection, "m_BPlusAvatars", "@ref")) {
                    if (auto* list = r.Read<rt::Object*>(section, fBPlus)) {
                        for (auto* stAv : r.Items(list, 128u)) {
                            try {
                                if (!stAv) continue;
                                rt::Object* actor{};
                                if (const auto* getActor =
                                        r.TryMethod(kStoryAvatar, "get_characterActor", kCharActor)) {
                                    actor = r.Invoke(getActor, stAv);
                                }
                                if (!IsUnityAlive(r, actor)) continue;
                                bool isMain = false;
                                if (auto* fMain = r.TryField(kCharActor, "isMainPlayer", "System.Boolean")) {
                                    isMain = r.Read<bool>(actor, fMain);
                                }
                                std::int32_t unitId = 0;
                                if (auto* fUnit = r.TryField(kCharActor, "unitId", "System.Int32")) {
                                    unitId = r.Read<std::int32_t>(actor, fUnit);
                                }
                                if (!isMain && unitId != kHeroIdMale && unitId != kHeroIdFemale) continue;
                                rt::Object* bio{};
                                if (const auto* getBio =
                                        r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                                    bio = r.Invoke(getBio, stAv);
                                }
                                if (IsUnityAlive(r, bio)) {
                                    const auto heroHint =
                                        (unitId == kHeroIdMale || unitId == kHeroIdFemale) ? unitId : defaultHeroId;
                                    AddOrMergeTarget(r, targets, seenIds, bio, nullptr, nullptr, actor, heroHint);
                                }
                            } catch (...) {}
                        }
                    }
                }
            }
        } catch (...) {}
    }

    static void CollectDormTargets(rt::Runtime& r, rt::Object* dormMgr, rt::Object* dormCtrl,
                                   std::vector<StoryTarget>& targets,
                                   std::unordered_set<std::int32_t>& seenIds) noexcept {
        std::int32_t defaultHeroId = kHeroIdFemale;
        try {
            if (const auto* isMaleM = r.TryMethod(kDormMgr, "get_IsMale", "System.Boolean")) {
                defaultHeroId = r.Value<bool>(r.Invoke(isMaleM, dormMgr)) ? kHeroIdMale : kHeroIdFemale;
            }
        } catch (...) {}

        if (dormCtrl) {
            try {
                if (const auto* getGo = r.TryMethod(kDormCtrl, "get_mainPlayerGo", kUnityGameObject)) {
                    if (auto* go = r.Invoke(getGo, dormCtrl); IsUnityAlive(r, go)) {
                        if (auto* bio = FindBioInGameObject(r, go)) {
                            AddOrMergeTarget(r, targets, seenIds, bio, nullptr, go, nullptr, defaultHeroId);
                        }
                    }
                }
            } catch (...) {}
        }

        try {
            if (const auto* getRoot = r.TryMethod(kDormMgr, "get_DormProcessRoot", kUnityGameObject)) {
                if (auto* root = r.Invoke(getRoot, dormMgr); IsUnityAlive(r, root)) {
                    const auto* getComps = r.TryMethod(kUnityGameObject, "GetComponentsInChildren",
                                                       "UnityEngine.Component[]", {"System.Type", "System.Boolean"});
                    auto* actorType = r.SystemType(kDormCharActor);
                    if (getComps && actorType) {
                        bool includeInactive = true;
                        auto* arr = r.Invoke(getComps, root, {actorType, &includeInactive});
                        for (auto* actor : r.Items(arr, 128u)) {
                            try {
                                if (!IsUnityAlive(r, actor)) continue;
                                std::int32_t unitId = 0;
                                if (auto* fUnit = r.TryField(kDormCharActor, "unitId", "System.Int32")) {
                                    unitId = r.Read<std::int32_t>(actor, fUnit);
                                }
                                if (unitId != kHeroIdMale && unitId != kHeroIdFemale) continue;
                                rt::Object* bio{};
                                if (auto* fBio = r.TryField(kDormCharActor, "m_BiologyData", kBiologyAvatar)) {
                                    bio = r.Read<rt::Object*>(actor, fBio);
                                }
                                if (IsUnityAlive(r, bio)) {
                                    AddOrMergeTarget(r, targets, seenIds, bio, nullptr, nullptr, nullptr, unitId);
                                }
                            } catch (...) {}
                        }
                    }
                }
            }
        } catch (...) {}
    }

    static void HashMix(std::uint64_t& h, std::uint64_t v) noexcept {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6u) + (h >> 2u);
    }

    std::uint64_t ComputeOutfitSignature(rt::Runtime& r, rt::Object* selfData, const Settings& settings) noexcept {
        std::uint64_t h = 0xcbf29ce484222325ULL;
        HashMix(h, static_cast<std::uint64_t>(ReadAvatarSex(r, selfData)));
        HashMix(h, static_cast<std::uint64_t>(ReadClothId(r, selfData)));
        HashMix(h, static_cast<std::uint64_t>(settings.includeAccessories));
        HashMix(h, static_cast<std::uint64_t>(settings.includeStockings));
        HashMix(h, static_cast<std::uint64_t>(settings.includeWeapon));

        // Hash m_ClothesDict entries
        try {
            if (auto* fDict = r.TryField(kAvatarData, "m_ClothesDict", "@ref")) {
                if (auto* dict = r.Read<rt::Object*>(selfData, fDict)) {
                    auto* dCls = r.ClassOf(dict);
                    const auto* getItem = r.TryMethod(dCls, "get_Item", "@ref", {"System.Int32"});
                    if (getItem) {
                        for (auto* kObj : r.Keys(dict, 32u)) {
                            if (!kObj) continue;
                            auto key = r.Value<std::int32_t>(kObj);
                            HashMix(h, static_cast<std::uint64_t>(key));
                            if (auto* list = r.Invoke(getItem, dict, {&key})) {
                                for (const auto id : r.Ints(list, 64u)) {
                                    HashMix(h, static_cast<std::uint64_t>(id));
                                }
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        // Hash m_dicClothesColorFormula entries
        try {
            if (auto* fDict = r.TryField(kAvatarData, "m_dicClothesColorFormula", "@ref")) {
                if (auto* dict = r.Read<rt::Object*>(selfData, fDict)) {
                    auto* dCls = r.ClassOf(dict);
                    const auto* getItem = r.TryMethod(dCls, "get_Item", "@ref", {"System.Int32"});
                    if (getItem) {
                        for (auto* kObj : r.Keys(dict, 64u)) {
                            if (!kObj) continue;
                            auto key = r.Value<std::int32_t>(kObj);
                            HashMix(h, static_cast<std::uint64_t>(key) ^ 0x1111ULL);
                            if (auto* list = r.Invoke(getItem, dict, {&key})) {
                                for (const auto fid : r.Ints(list, 32u)) {
                                    HashMix(h, static_cast<std::uint64_t>(fid));
                                }
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        // Hash m_dicClothesColorPair entries (custom RGB dye channels)
        try {
            if (auto* fDict = r.TryField(kAvatarData, "m_dicClothesColorPair", "@ref")) {
                if (auto* dict = r.Read<rt::Object*>(selfData, fDict)) {
                    auto* dCls = r.ClassOf(dict);
                    const auto* getItem = r.TryMethod(dCls, "get_Item", "@ref", {"System.Int32"});
                    if (getItem) {
                        for (auto* kObj : r.Keys(dict, 64u)) {
                            if (!kObj) continue;
                            auto key = r.Value<std::int32_t>(kObj);
                            HashMix(h, static_cast<std::uint64_t>(key) ^ 0x2222ULL);
                            if (auto* list = r.Invoke(getItem, dict, {&key})) {
                                for (auto* pair : r.Items(list, 32u)) {
                                    if (!pair) continue;
                                    auto* pCls = r.ClassOf(pair);
                                    if (const auto* gIdx = r.TryMethod(pCls, "get_index", "System.UInt32")) {
                                        HashMix(h, r.Value<std::uint32_t>(r.Invoke(gIdx, pair)));
                                    }
                                    if (const auto* gCol = r.TryMethod(pCls, "get_colorId", "System.UInt32")) {
                                        HashMix(h, r.Value<std::uint32_t>(r.Invoke(gCol, pair)));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        // Hash m_stockingValueDict entries (denier / texture selection)
        try {
            if (auto* fDict = r.TryField(kAvatarData, "m_stockingValueDict", "@ref")) {
                if (auto* dict = r.Read<rt::Object*>(selfData, fDict)) {
                    auto* dCls = r.ClassOf(dict);
                    const auto* getItem = r.TryMethod(dCls, "get_Item", "@ref", {"System.Int32"});
                    if (getItem) {
                        for (auto* kObj : r.Keys(dict, 32u)) {
                            if (!kObj) continue;
                            auto key = r.Value<std::int32_t>(kObj);
                            HashMix(h, static_cast<std::uint64_t>(key) ^ 0x3333ULL);
                            if (auto* inner = r.Invoke(getItem, dict, {&key})) {
                                auto* iCls = r.ClassOf(inner);
                                const auto* iGet = r.TryMethod(iCls, "get_Item", "@value", {"System.Int32"});
                                if (iGet) {
                                    for (auto* ikObj : r.Keys(inner, 32u)) {
                                        if (!ikObj) continue;
                                        auto ikey = r.Value<std::int32_t>(ikObj);
                                        HashMix(h, static_cast<std::uint64_t>(ikey));
                                        if (auto* info = r.Invoke(iGet, inner, {&ikey})) {
                                            auto* sCls = r.ClassOf(info);
                                            if (auto* fCfg = r.TryField(sCls, "configId", "System.Int32")) {
                                                HashMix(h, static_cast<std::uint64_t>(r.Read<std::int32_t>(info, fCfg)));
                                            }
                                            if (auto* fVal = r.TryField(sCls, "value", "System.Int32")) {
                                                HashMix(h, static_cast<std::uint64_t>(r.Read<std::int32_t>(info, fVal)));
                                            }
                                            if (auto* fUse = r.TryField(sCls, "bUse", "System.Boolean")) {
                                                HashMix(h, r.Read<bool>(info, fUse) ? 1u : 0u);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        return h == 0u ? 1u : h;
    }

    static std::string ReadCurrentClothPartName(rt::Runtime& r, rt::Object* ctrl, rt::Object* bio) noexcept {
        // First try AvatarController.curClothName
        if (ctrl) {
            try {
                if (auto* f = r.TryField(kAvatarCtrl, "curClothName", "System.String")) {
                    if (auto* str = r.Read<rt::Object*>(ctrl, f)) {
                        if (auto val = r.View().ReadString(str); val && !val->empty()) {
                            return *val;
                        }
                    }
                }
            } catch (...) {}
        }
        // Fallback: inspect BiologyAvatar.GetListPart() for cloth part
        if (IsUnityAlive(r, bio)) {
            try {
                if (const auto* getList = r.TryMethod(kBiologyAvatar, "GetListPart", "@ref")) {
                    if (auto* parts = r.Invoke(getList, bio)) {
                        for (auto* part : r.Items(parts, 64u)) {
                            if (!part) continue;
                            auto* pCls = r.ClassOf(part);
                            if (auto* fName = r.TryField(pCls, "partName", "System.String")) {
                                if (auto* str = r.Read<rt::Object*>(part, fName)) {
                                    if (auto val = r.View().ReadString(str); val && val->find("_cloth_") != std::string::npos) {
                                        return *val;
                                    }
                                }
                            }
                        }
                    }
                }
            } catch (...) {}
        }
        return {};
    }

    static bool IsDefaultClothPartName(std::string_view partName) noexcept {
        return partName.empty() || partName == "06_cloth_p1_00" || partName == "15_cloth_p1_00" ||
               partName.ends_with("_cloth_p1_00");
    }

    static bool IsBiologyPartsLoaded(rt::Runtime& r, rt::Object* bio) noexcept {
        if (!IsUnityAlive(r, bio)) return false;
        try {
            const auto* getPart = r.TryMethod(kBiologyAvatar, "get_part", "@ref");
            if (!getPart) return false;
            auto* partData = r.Invoke(getPart, bio);
            if (!partData) return false;
            const auto* isLoaded = r.TryMethod(r.ClassOf(partData), "IsAllLoaded", "System.Boolean");
            return isLoaded && r.Value<bool>(r.Invoke(isLoaded, partData));
        } catch (...) {
            return false;
        }
    }

    void StripClothesRegions(rt::Runtime& r, rt::Object* clonedData,
                             const std::vector<std::int32_t>& regions) const noexcept {
        try {
            auto* fDict = r.TryField(kAvatarData, "m_ClothesDict", "@ref");
            if (!fDict) return;
            auto* dict = r.Read<rt::Object*>(clonedData, fDict);
            if (!dict) return;
            auto* dCls = r.ClassOf(dict);
            const auto* containsKey = r.TryMethod(dCls, "ContainsKey", "System.Boolean", {"System.Int32"});
            const auto* getItem = r.TryMethod(dCls, "get_Item", "@ref", {"System.Int32"});
            const auto* removeKey = r.TryMethod(dCls, "Remove", "System.Boolean", {"System.Int32"});
            const auto* removeClothId = r.TryMethod(kAvatarData, "RemoveClothesId", "System.Void", {"System.Int32"});
            if (!containsKey || !getItem) return;

            for (auto region : regions) {
                try {
                    auto key = region;
                    if (!r.Value<bool>(r.Invoke(containsKey, dict, {&key}))) continue;
                    if (removeClothId) {
                        if (auto* list = r.Invoke(getItem, dict, {&key})) {
                            for (auto itemId : r.Ints(list, 64u)) {
                                try {
                                    auto id = itemId;
                                    r.Invoke(removeClothId, clonedData, {&id});
                                } catch (...) {}
                            }
                        }
                    }
                    if (removeKey && r.Value<bool>(r.Invoke(containsKey, dict, {&key}))) {
                        r.Invoke(removeKey, dict, {&key});
                    }
                } catch (...) {}
            }
        } catch (...) {}
    }

    rt::Object* BuildDesiredAvatarData(rt::Runtime& r, rt::Object* selfData, const Settings& settings) {
        const auto* cloneM = r.TryMethod(kAvatarData, "Clone", kAvatarData);
        if (!cloneM) return nullptr;
        auto* cloned = r.Invoke(cloneM, selfData);
        if (!cloned) return nullptr;

        std::vector<std::int32_t> stripRegions;
        if (!settings.includeAccessories) {
            if (regionHead_ >= 0) stripRegions.push_back(regionHead_);
            if (regionBreast_ >= 0) stripRegions.push_back(regionBreast_);
            if (regionBack_ >= 0) stripRegions.push_back(regionBack_);
        }
        if (!settings.includeStockings && regionStocking_ >= 0) {
            stripRegions.push_back(regionStocking_);
        }
        if (!settings.includeWeapon && regionWeapon_ >= 0) {
            stripRegions.push_back(regionWeapon_);
        }

        if (!stripRegions.empty()) {
            StripClothesRegions(r, cloned, stripRegions);
        }
        if (!settings.includeStockings) {
            try {
                if (auto* fStock = r.TryField(kAvatarData, "m_stockingValueDict", "@ref")) {
                    if (auto* sDict = r.Read<rt::Object*>(cloned, fStock)) {
                        if (const auto* clearM = r.TryMethod(r.ClassOf(sDict), "Clear", "System.Void")) {
                            r.Invoke(clearM, sDict);
                        }
                    }
                }
            } catch (...) {}
        }
        return cloned;
    }

    rt::Object* BuildRevertAvatarData(rt::Runtime& r, rt::Object* avatarMgr, rt::Object* selfData,
                                      std::int32_t sex) {
        if (sex <= 0) return nullptr;
        const auto* getDef = r.TryMethod(kAvatarMgr, "GetDefaultData", kAvatarData, {"System.Int32"});
        const auto* cloneM = r.TryMethod(kAvatarData, "Clone", kAvatarData);
        if (!getDef || !cloneM) return nullptr;
        auto sexArg = sex;
        auto* defData = r.Invoke(getDef, avatarMgr, {&sexArg});
        if (!defData) return nullptr;
        auto* revert = r.Invoke(cloneM, defData);
        if (!revert) return nullptr;

        std::int32_t defClothWardrobeId = 0;
        if (modTypeCloth_ >= 0) {
            try {
                if (const auto* getW = r.TryMethod(kAvatarData, "GetWardrobeId", "System.Int32", {kModType})) {
                    auto modArg = modTypeCloth_;
                    defClothWardrobeId = r.Value<std::int32_t>(r.Invoke(getW, defData, {&modArg}));
                }
            } catch (...) {}
        }

        try {
            if (const auto* copyPart = r.TryMethod(kAvatarData, "CopyPartInfoFrom", "System.Void", {kAvatarData})) {
                r.Invoke(copyPart, revert, {selfData});
            }
            if (modTypeCloth_ >= 0 && defClothWardrobeId > 0) {
                if (const auto* setW =
                        r.TryMethod(kAvatarData, "SetWardrobeId", "System.Void", {kModType, "System.Int32"})) {
                    auto modArg = modTypeCloth_;
                    auto idArg = defClothWardrobeId;
                    r.Invoke(setW, revert, {&modArg, &idArg});
                }
            }
        } catch (...) {}
        return revert;
    }

    bool ApplyAvatarDataSafe(rt::Runtime& r, rt::Object* ctrl, rt::Object* bio, rt::Object* avatarData) const {
        if (!ctrl || !avatarData) return false;
        auto* ctrlCls = r.ClassOf(ctrl);

        // Ensure m_BiologyData is bound if AvatarController was freshly created.
        if (IsUnityAlive(r, bio)) {
            rt::Object* boundBio{};
            if (const auto* getBio = r.TryMethod(ctrlCls, "get_BiologyData", kBiologyAvatar)) {
                boundBio = r.Invoke(getBio, ctrl);
            }
            if (!IsUnityAlive(r, boundBio)) {
                if (const auto* setModel =
                        r.TryMethod(ctrlCls, "SetModel", "System.Void", {kBiologyAvatar, "System.Boolean"})) {
                    bool refreshCtrl = false;
                    r.Invoke(setModel, ctrl, {bio, &refreshCtrl});
                }
            }
        }

        // Preserve story cutscene Animator/Timeline control: never recreate PlayableAnimator when
        // m_dontCreateAnimator is already set or no PlayableAnimator is bound.
        bool dontCreate = true;
        if (auto* fDont = r.TryField(ctrlCls, "m_dontCreateAnimator", "System.Boolean")) {
            dontCreate = r.Read<bool>(ctrl, fDont);
        }
        rt::Object* playableAnim{};
        if (auto* fAnim = r.TryField(ctrlCls, "m_Animator", "@ref")) {
            playableAnim = r.Read<rt::Object*>(ctrl, fAnim);
        }
        if (dontCreate || !playableAnim) {
            if (const auto* setDont =
                    r.TryMethod(ctrlCls, "SetDontRecreateAnimator", "System.Void", {"System.Boolean"})) {
                bool flag = true;
                r.Invoke(setDont, ctrl, {&flag});
            }
        }

        std::int32_t animType = defaultAnimType_;
        if (auto* fType = r.TryField(ctrlCls, "m_AnimType", kAnimCtrlType)) {
            animType = r.Read<std::int32_t>(ctrl, fType);
        }
        rt::Object* loadStateNames{};
        if (auto* fStates = r.TryField(ctrlCls, "m_loadStateNames", "@ref")) {
            loadStateNames = r.Read<rt::Object*>(ctrl, fStates);
        }

        const auto* setAvatarData =
            r.TryMethod(ctrlCls, "SetAvatarData", "System.Void", {kAvatarData, kAnimCtrlType, "System.String[]"});
        if (!setAvatarData) {
            setAvatarData =
                r.TryMethod(ctrlCls, "SetAvatarData", "System.Void", {kAvatarData, kAnimCtrlType, "@ref"});
        }
        if (!setAvatarData) return false;

        r.Invoke(setAvatarData, ctrl, {avatarData, &animType, loadStateNames});
        return true;
    }

    static void RunPostLoadRebind(rt::Runtime& r, const StoryTarget& target) noexcept {
        if (IsUnityAlive(r, target.actor)) {
            try {
                bool isInit = false;
                if (auto* fInit = r.TryField(kCharActor, "m_isInit", "System.Boolean")) {
                    isInit = r.Read<bool>(target.actor, fInit);
                }
                if (isInit) {
                    if (const auto* applyHide = r.TryMethod(kCharActor, "ApplyHideFaceHair", "System.Void")) {
                        r.Invoke(applyHide, target.actor);
                    }
                    if (const auto* rebind = r.TryMethod(kCharActor, "ReBindBlendShape", "System.Void")) {
                        r.Invoke(rebind, target.actor);
                    }
                }
            } catch (...) {}
        }
        if (IsUnityAlive(r, target.go)) {
            try {
                if (const auto* setMotion = r.TryMethod(kStoryCtrl, "SetMotionRenderElements", "System.Void",
                                                        {kUnityGameObject}, true)) {
                    r.Invoke(setMotion, nullptr, {target.go});
                }
            } catch (...) {}
        }
    }

    void ProcessTarget(rt::Runtime& r, rt::Object* avatarMgr, rt::Object* selfData, std::int32_t selfSex,
                       std::int32_t selfClothId, std::int32_t defaultClothId, std::uint64_t outfitSignature,
                       const Settings& settings, bool forceReapply, double now, StoryTarget& target,
                       std::string& observedClothPart, std::string& outWarning) {
        if (!target.ctrl) {
            // Wait briefly for the game's own initialization to attach AvatarController before creating one.
            auto [it, inserted] = pendingNoCtrlSince_.emplace(target.bioInstanceId, now);
            if (!settings.enabled || (!forceReapply && (now - it->second) < 0.20)) {
                return;
            }
            const auto* getOrCreate =
                r.TryMethod(kBiologyAvatar, "GetOrCreateAvatarController", kAvatarCtrl, {"System.Int32"});
            if (!getOrCreate) return;
            auto heroId = target.hintHeroId != 0 ? target.hintHeroId : (selfSex == 1 ? kHeroIdMale : kHeroIdFemale);
            target.ctrl = r.Invoke(getOrCreate, target.bio, {&heroId});
            if (!target.ctrl) return;
            pendingNoCtrlSince_.erase(target.bioInstanceId);
        } else {
            pendingNoCtrlSince_.erase(target.bioInstanceId);
        }

        // Gender safety guard: never apply female clothes to a male rig or vice versa.
        std::int32_t ctrlSex = 0;
        try {
            if (const auto* getSex = r.TryMethod(kAvatarCtrl, "get_Sex", "System.Int32")) {
                ctrlSex = r.Value<std::int32_t>(r.Invoke(getSex, target.ctrl));
            }
        } catch (...) {}
        if (ctrlSex > 0 && selfSex > 0 && ctrlSex != selfSex) {
            return;
        }

        const auto curClothPart = ReadCurrentClothPartName(r, target.ctrl, target.bio);
        if (observedClothPart.empty() && !curClothPart.empty()) {
            observedClothPart = curClothPart;
        }

        rt::Object* curAvatarData{};
        try {
            if (const auto* getData = r.TryMethod(kAvatarCtrl, "get_AvatarData", kAvatarData)) {
                curAvatarData = r.Invoke(getData, target.ctrl);
            }
        } catch (...) {}
        const std::int32_t curClothId = ReadClothId(r, curAvatarData);

        auto it = appliedTargets_.find(target.bioInstanceId);

        // If disabled, revert any target that we previously replaced so toggling OFF mid-story works cleanly.
        if (!settings.enabled) {
            if (it != appliedTargets_.end() && it->second.appliedCustom) {
                if (auto* revertData = BuildRevertAvatarData(r, avatarMgr, selfData, selfSex)) {
                    if (ApplyAvatarDataSafe(r, target.ctrl, target.bio, revertData)) {
                        it->second.appliedCustom = false;
                        it->second.appliedSignature = 0u;
                        it->second.postLoadRebound = false;
                        it->second.lastApplyTime = now;
                        observedClothPart = ReadCurrentClothPartName(r, target.ctrl, target.bio);
                    }
                }
            }
            return;
        }

        bool needApply = false;
        if (forceReapply) {
            needApply = true;
        } else if (it == appliedTargets_.end() || !it->second.appliedCustom) {
            needApply = true;
        } else if (it->second.appliedSignature != outfitSignature) {
            needApply = true;
        } else {
            // Detect if a later story step reverted the outfit back to default.
            const bool clothIdDrifted = (selfClothId > 0 && curClothId != selfClothId);
            const bool clothPartStuckDefault =
                (selfClothId > 0 && defaultClothId > 0 && selfClothId != defaultClothId &&
                 IsDefaultClothPartName(curClothPart));
            if ((clothIdDrifted || clothPartStuckDefault) && it->second.retryCount < kMaxRetriesPerTarget &&
                (now - it->second.lastApplyTime) >= kRetryBackoffSec) {
                needApply = true;
            }
        }

        if (needApply) {
            auto* desiredData = BuildDesiredAvatarData(r, selfData, settings);
            if (!desiredData) {
                if (outWarning.empty()) outWarning = "Failed to clone player AvatarData";
                return;
            }
            if (ApplyAvatarDataSafe(r, target.ctrl, target.bio, desiredData)) {
                auto& state = appliedTargets_[target.bioInstanceId];
                const bool isRetry = state.appliedCustom && state.appliedSignature == outfitSignature && !forceReapply;
                state.appliedSignature = outfitSignature;
                state.expectedClothId = selfClothId;
                state.appliedCustom = true;
                state.retryCount = isRetry ? (state.retryCount + 1) : 0;
                state.lastApplyTime = now;
                state.postLoadRebound = false;
                ++totalSyncedCount_;

                const auto updatedPart = ReadCurrentClothPartName(r, target.ctrl, target.bio);
                if (!updatedPart.empty()) observedClothPart = updatedPart;
            }
            return;
        }

        // Once the newly swapped cloth part finishes async loading, refresh blendshapes and motion render elements.
        if (it != appliedTargets_.end() && it->second.appliedCustom && !it->second.postLoadRebound) {
            if ((now - it->second.lastApplyTime) >= 0.10 && IsBiologyPartsLoaded(r, target.bio)) {
                RunPostLoadRebind(r, target);
                it->second.postLoadRebound = true;
            }
        }
    }

    rt::Cache cache_;
    HeroSkinRegistry heroSkins_;
    std::unordered_map<std::int32_t, AppliedTargetState> appliedTargets_;
    std::unordered_map<std::int32_t, double> pendingNoCtrlSince_;

    bool enumsBound_{};
    std::int32_t modTypeCloth_{-1};
    std::int32_t regionCloth_{-1};
    std::int32_t regionHead_{-1};
    std::int32_t regionBreast_{-1};
    std::int32_t regionBack_{-1};
    std::int32_t regionWeapon_{-1};
    std::int32_t regionStocking_{-1};
    std::int32_t partTypeCloth_{-1};
    std::int32_t defaultAnimType_{1};

    bool hasLastSettings_{};
    Settings lastSettings_{};
    double lastTickTime_{-1.0};
    double lastActiveScanTime_{-10.0};
    double lastIdleSelfRead_{-10.0};
    double lastHeroScanTime_{-10.0};
    std::int32_t lastKnownClothId_{};
    std::int32_t lastTargetCount_{};
    std::uint32_t totalSyncedCount_{};
    std::string lastStoryClothPart_;
};

} // namespace skin_unified
