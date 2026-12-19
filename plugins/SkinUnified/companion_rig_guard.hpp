#pragma once

#include "hero_skin_registry.hpp"
#include "il2cpp_runtime.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace skin_unified {

struct Quat {
    float x{};
    float y{};
    float z{};
    float w{1.0f};
};
static_assert(sizeof(Quat) == 16);

struct SnapshotBone {
    std::string relPath;
    std::string boneName;
    std::int32_t boneHash{};
    rt::Vec3 localPos{};
    Quat localRot{};
    rt::Vec3 localScale{1.0f, 1.0f, 1.0f};
    bool isProtected{};
};

struct TrackedCompanionRig {
    std::int32_t entityGoId{};
    std::int32_t actorId{};
    std::int32_t bioId{};
    std::string entityName;
    std::string sourceTag;
    bool isDorm{};
    std::vector<SnapshotBone> bones;
    std::vector<std::size_t> protectedIndices;
    std::unordered_map<std::int32_t, float> origDefWeights;
    bool hashesResolved{};
    bool mc2RootsMerged{};
    bool clothEnabledByUs{};
    bool clothWeightsBoosted{};
    std::uint32_t enableAttempts{};
    std::uint32_t lastEnableFrame{};
    std::uint32_t framesRestored{};
    std::uint32_t lastSeenFrame{};
};

// Protects swapped companion hero skins in story/dorm cutscenes:
// 1. Captures pristine prefab bone rest poses at instantiation time (before any cutscene animation runs).
// 2. Right before MagicaCloth2.ClothManager.ClothUpdate(), restores dynamic hair & cloth bones to their
//    pristine rest poses so default-model cutscene clips cannot twist/shift skin hair or cloth bones.
// 3. Activates MagicaCloth2 cleanly after bones are pristine, with optional full-strength (1.0) physics weight.
// Zero raw managed object pointers are ever stored across frames.
class CompanionRigGuard final {
public:
    static constexpr const char* kWorld = "Lens.Gameplay.Modules.Azur.AzurWorld";
    static constexpr const char* kStoryMgr = "Lens.Gameplay.Story.StoryManager";
    static constexpr const char* kStorySection = "Lens.Gameplay.Story.StorySection";
    static constexpr const char* kStoryLayout = "Lens.Gameplay.Story.StoryLayout";
    static constexpr const char* kStoryActor = "Lens.Gameplay.Story.StoryActor";
    static constexpr const char* kCharActor = "Lens.Gameplay.Story.CharacterActor";
    static constexpr const char* kStoryAvatar = "Lens.Gameplay.Story.StoryAvatar";
    static constexpr const char* kStoryResCtrl = "Lens.Gameplay.Story.ResStream.StoryResController";
    static constexpr const char* kStoryResUnit = "Lens.Gameplay.Story.ResStream.StoryResUnit";
    static constexpr const char* kDormMgr = "Lens.Gameplay.DormProcess.DormProcessManager";
    static constexpr const char* kDormActor = "Lens.Gameplay.DormProcess.DormProcessActor";
    static constexpr const char* kDormCharActor = "Lens.Gameplay.DormProcess.DormProcessCharacterActor";
    static constexpr const char* kBiologyAvatar = "Lens.Gameplay.Managers.CostumeChangeManager.BiologyAvatar";
    static constexpr const char* kAvatarPart = "Lens.Gameplay.Managers.CostumeChangeManager.AvatarPart";
    static constexpr const char* kMeshData = "Lens.Gameplay.Managers.CostumeChangeManager.MeshData";
    static constexpr const char* kBoneData = "Lens.Gameplay.Managers.CostumeChangeManager.BoneData";
    static constexpr const char* kBoneTransform = "Lens.Gameplay.Managers.CostumeChangeManager.BoneTransform";
    static constexpr const char* kMc2Data = "Lens.Gameplay.Managers.CostumeChangeManager.MagicaCloth2Data";
    static constexpr const char* kMagicaCloth2 = "MagicaCloth2.MagicaCloth";
    static constexpr const char* kUnityObject = "UnityEngine.Object";
    static constexpr const char* kUnityGameObject = "UnityEngine.GameObject";
    static constexpr const char* kUnityComponent = "UnityEngine.Component";
    static constexpr const char* kUnityTransform = "UnityEngine.Transform";

    static constexpr std::int32_t kClothTypeBoneCloth = 1;

    [[nodiscard]] bool HasActiveRigs() const noexcept {
        return hasActiveRigs_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::uint64_t ClothUpdateHits() const noexcept {
        return clothUpdateHits_.load(std::memory_order_relaxed);
    }

    void Clear() noexcept {
        std::scoped_lock lock(mutex_);
        rigs_.clear();
        hasDormRigs_ = false;
        hasActiveRigs_.store(false, std::memory_order_release);
    }

    // Stage 1 (PRE-call): Captures pristine rest poses from a prefab or freshly instantiated GameObject
    // BEFORE SetCharacter / OnMounted runs any animation or init.
    bool CapturePristineSnapshot(rt::Runtime& r, const HeroSkinRegistry& registry, rt::Object* sourceGo,
                                 bool isDorm, std::string_view sourceTag, TrackedCompanionRig& outRig) const noexcept {
        try {
            if (!IsAlive(r, sourceGo)) return false;
            const auto stems = registry.ActiveSkinStems();
            if (stems.empty()) return false;

            const auto goName = ObjName(r, sourceGo);
            if (!MatchesAnySkinStem(goName, stems)) return false;

            auto* rootTr = GoTransform(r, sourceGo);
            if (!IsAlive(r, rootTr)) return false;

            outRig = TrackedCompanionRig{};
            outRig.entityGoId = InstId(r, sourceGo);
            outRig.entityName = goName;
            outRig.sourceTag = std::string(sourceTag);
            outRig.isDorm = isDorm;
            CaptureHierarchy(r, rootTr, outRig);
            return !outRig.bones.empty();
        } catch (...) {
            return false;
        }
    }

    // Stage 2 (POST-call): Commits the captured snapshot keyed to the live actor's m_entityGo instance ID
    // (works whether SetCharacter received a prefab asset or an already-instantiated GameObject).
    void CommitCapturedRig(rt::Runtime& r, TrackedCompanionRig&& rig, rt::Object* liveEntityGo,
                           rt::Object* actorOrNull) noexcept {
        try {
            if (rig.bones.empty()) return;
            if (IsAlive(r, liveEntityGo)) {
                const auto liveId = InstId(r, liveEntityGo);
                if (liveId != 0) {
                    rig.entityGoId = liveId;
                    const auto liveName = ObjName(r, liveEntityGo);
                    if (!liveName.empty()) rig.entityName = liveName;
                }
            }
            if (rig.entityGoId == 0) return;
            if (IsAlive(r, actorOrNull)) {
                rig.actorId = InstId(r, actorOrNull);
            }
            rig.lastSeenFrame = frameSeq_;

            std::scoped_lock lock(mutex_);
            const bool isDorm = rig.isDorm;
            const auto key = rig.entityGoId;
            rigs_[key] = std::move(rig);
            if (isDorm) hasDormRigs_ = true;
            hasActiveRigs_.store(true, std::memory_order_release);
        } catch (...) {}
    }

    // Fallback recovery for swapped companion skins already active when the plugin starts or hot-reloads mid-story.
    // Copies pristine rest poses from a matching BigWorld BiologyAvatar (outside StoryRoot) or from AvatarPart BoneData.
    void EnsureLiveStoryRigsTracked(rt::Runtime& r, const HeroSkinRegistry& registry, bool includeDorm) noexcept {
        try {
            const auto stems = registry.ActiveSkinStems();
            if (stems.empty()) return;

            std::vector<LiveTarget> live;
            CollectLiveStoryTargets(r, includeDorm, live);
            if (live.empty()) return;

            std::unordered_set<std::int32_t> storyBioIds;
            for (const auto& t : live) {
                if (t.bioId != 0) storyBioIds.insert(t.bioId);
            }

            for (const auto& t : live) {
                if (t.entityGoId == 0 || !IsAlive(r, t.entityGo)) continue;
                const auto goName = ObjName(r, t.entityGo);
                if (!MatchesAnySkinStem(goName, stems)) continue;

                {
                    std::scoped_lock lock(mutex_);
                    if (rigs_.find(t.entityGoId) != rigs_.end()) continue;
                }

                // Attempt 1: copy pristine bone transforms from a matching BigWorld BiologyAvatar outside StoryRoot.
                TrackedCompanionRig rig{};
                rig.entityGoId = t.entityGoId;
                rig.actorId = t.actorId;
                rig.bioId = t.bioId;
                rig.entityName = goName;
                rig.isDorm = t.isDorm;
                rig.lastSeenFrame = frameSeq_;

                bool captured = false;
                if (auto* worldGo = FindMatchingWorldSkinGo(r, goName, storyBioIds); IsAlive(r, worldGo)) {
                    if (auto* worldTr = GoTransform(r, worldGo); IsAlive(r, worldTr)) {
                        CaptureHierarchy(r, worldTr, rig);
                        if (!rig.protectedIndices.empty()) {
                            rig.sourceTag = "WorldFallback";
                            captured = true;
                        }
                    }
                }

                // Attempt 2: reconstruct protected bones from AvatarPart MeshData BoneData (works when LOD0+ is loaded).
                if (!captured && IsAlive(r, t.bio)) {
                    CaptureFromAvatarParts(r, t.bio, rig);
                    if (!rig.protectedIndices.empty()) {
                        rig.sourceTag = "PartBoneData";
                        captured = true;
                    }
                }

                if (captured) {
                    std::scoped_lock lock(mutex_);
                    rigs_[t.entityGoId] = std::move(rig);
                    if (t.isDorm) hasDormRigs_ = true;
                    hasActiveRigs_.store(true, std::memory_order_release);
                }
            }
        } catch (...) {}
    }

    // Executed on the Game thread RIGHT BEFORE MagicaCloth2.ClothManager.ClothUpdate().
    void OnPreClothUpdate(rt::Runtime& r, bool fixPose, bool enableClothPhysics, bool fullClothWeight,
                          bool includeDorm) noexcept {
        clothUpdateHits_.fetch_add(1u, std::memory_order_relaxed);
        if (!HasActiveRigs()) return;

        try {
            ++frameSeq_;
            const std::uint32_t curFrame = frameSeq_;

            std::vector<LiveTarget> live;
            bool anyStoryOrDormActive = false;
            {
                bool scanDorm = false;
                {
                    std::scoped_lock lock(mutex_);
                    if (rigs_.empty()) {
                        hasActiveRigs_.store(false, std::memory_order_release);
                        return;
                    }
                    scanDorm = includeDorm && hasDormRigs_;
                }
                anyStoryOrDormActive = CollectLiveStoryTargets(r, scanDorm, live);
            }

            if (!anyStoryOrDormActive) {
                // Story and Dorm both ended: drop stale rig snapshots so gameplay returns to zero overhead.
                std::scoped_lock lock(mutex_);
                rigs_.clear();
                hasDormRigs_ = false;
                hasActiveRigs_.store(false, std::memory_order_release);
                return;
            }

            const auto* mGetBone = r.TryMethod(kBiologyAvatar, "GetBone", kUnityTransform, {"System.Int32"});
            const auto* mFind = r.TryMethod(kUnityTransform, "Find", kUnityTransform, {"System.String"});
            const auto* mSetPosRot = r.TryMethod(kUnityTransform, "SetLocalPositionAndRotation", "System.Void",
                                                 {"UnityEngine.Vector3", "UnityEngine.Quaternion"});
            const auto* mSetPos =
                r.TryMethod(kUnityTransform, "set_localPosition", "System.Void", {"UnityEngine.Vector3"});
            const auto* mSetRot =
                r.TryMethod(kUnityTransform, "set_localRotation", "System.Void", {"UnityEngine.Quaternion"});
            const auto* mSetScl =
                r.TryMethod(kUnityTransform, "set_localScale", "System.Void", {"UnityEngine.Vector3"});
            const auto* mGetMc = r.TryMethod(kBiologyAvatar, "get_magicaClothActive", "System.Boolean");
            const auto* mSetMc =
                r.TryMethod(kBiologyAvatar, "set_magicaClothActive", "System.Void", {"System.Boolean"});

            for (const auto& t : live) {
                if (t.entityGoId == 0 || !IsAlive(r, t.entityGo)) continue;

                // Hold mutex only briefly around map lookup; we mutate rig strictly on the single Game thread.
                TrackedCompanionRig* rig{};
                {
                    std::scoped_lock lock(mutex_);
                    auto it = rigs_.find(t.entityGoId);
                    if (it == rigs_.end()) continue;
                    rig = &it->second;
                }

                rig->lastSeenFrame = curFrame;
                if (t.bioId != 0) rig->bioId = t.bioId;
                if (t.actorId != 0) rig->actorId = t.actorId;

                auto* entityTr = GoTransform(r, t.entityGo);
                if (!IsAlive(r, entityTr)) continue;

                // 1. Lazily resolve BiologyAvatar bone hashes once so every subsequent frame uses O(1) GetBone(hash)
                //    with zero C# string allocations.
                if (!rig->hashesResolved && IsAlive(r, t.bio)) {
                    ResolveBoneHashes(r, t.bio, entityTr, mFind, *rig);
                }

                // 2. Once MagicaCloth2 has assembled BoneCloth components, union any additional BoneCloth root chains
                //    (not in our body/face denylist) into protectedIndices using our pristine instantiation snapshot.
                if (!rig->mc2RootsMerged && IsAlive(r, t.bio)) {
                    TryMergeBoneClothRoots(r, t.bio, entityTr, *rig);
                }

                // 3. Restore all protected skin hair & cloth bones to their pristine rest poses right before
                //    MagicaCloth2 reads transforms for this frame's simulation (and before rendering if MC2 is off).
                if (fixPose && !rig->protectedIndices.empty() && ((mSetPosRot != nullptr) || (mSetPos && mSetRot))) {
                    RestoreProtectedBones(r, t.bio, entityTr, mGetBone, mFind, mSetPosRot, mSetPos, mSetRot, mSetScl,
                                          *rig);
                    ++rig->framesRestored;
                }

                // 4. Enable/manage MagicaCloth2 on swapped companion skins once actor load completes.
                //    Because step 3 JUST restored pristine rest poses, MagicaCloth2 always builds from clean bones.
                if (t.loadDone && IsAlive(r, t.bio) && mGetMc && mSetMc) {
                    const bool curMc = r.Value<bool>(r.Invoke(mGetMc, t.bio));
                    if (enableClothPhysics) {
                        if (!curMc) {
                            if (rig->enableAttempts == 0u ||
                                (rig->enableAttempts < 4u && (curFrame - rig->lastEnableFrame) >= 15u)) {
                                bool on = true;
                                r.Invoke(mSetMc, t.bio, {&on});
                                rig->clothEnabledByUs = true;
                                rig->clothWeightsBoosted = false;
                                rig->mc2RootsMerged = false;
                                ++rig->enableAttempts;
                                rig->lastEnableFrame = curFrame;
                            }
                        } else {
                            ApplyClothWeightState(r, t.bio, fullClothWeight, *rig);
                        }
                    } else if (rig->clothEnabledByUs && curMc) {
                        bool off = false;
                        r.Invoke(mSetMc, t.bio, {&off});
                        rig->clothEnabledByUs = false;
                        rig->clothWeightsBoosted = false;
                        rig->enableAttempts = 0u;
                    }
                }
            }

            // Prune unloaded actors that have not been seen for > 180 frames.
            {
                std::scoped_lock lock(mutex_);
                bool anyDorm = false;
                for (auto it = rigs_.begin(); it != rigs_.end();) {
                    if ((curFrame - it->second.lastSeenFrame) > 180u) {
                        it = rigs_.erase(it);
                    } else {
                        if (it->second.isDorm) anyDorm = true;
                        ++it;
                    }
                }
                hasDormRigs_ = anyDorm;
                hasActiveRigs_.store(!rigs_.empty(), std::memory_order_release);
            }
        } catch (...) {}
    }

    void AppendDiagnostics(std::ostringstream& out) const noexcept {
        try {
            std::scoped_lock lock(mutex_);
            out << "[CompanionRigGuard] clothUpdateHits=" << clothUpdateHits_.load(std::memory_order_relaxed)
                << " trackedRigs=" << rigs_.size() << "\n";
            for (const auto& [goId, rig] : rigs_) {
                out << "  rig go=\"" << rig.entityName << "\" goId=" << goId << " bioId=" << rig.bioId
                    << " src=" << rig.sourceTag << " dorm=" << (rig.isDorm ? 1 : 0)
                    << " allBones=" << rig.bones.size() << " protected=" << rig.protectedIndices.size()
                    << " hashOk=" << (rig.hashesResolved ? 1 : 0) << " mc2Merged=" << (rig.mc2RootsMerged ? 1 : 0)
                    << " mcOn=" << (rig.clothEnabledByUs ? 1 : 0)
                    << " fullW=" << (rig.clothWeightsBoosted ? 1 : 0)
                    << " restoredFrames=" << rig.framesRestored << "\n";
                if (!rig.protectedIndices.empty()) {
                    out << "    protectedSample:";
                    const std::size_t cap = rig.protectedIndices.size() < 16u ? rig.protectedIndices.size() : 16u;
                    for (std::size_t i = 0; i < cap; ++i) {
                        const auto& b = rig.bones[rig.protectedIndices[i]];
                        out << " " << b.boneName << "(h=" << (b.boneHash != 0 ? 1 : 0) << ")";
                    }
                    if (rig.protectedIndices.size() > cap) {
                        out << " +" << (rig.protectedIndices.size() - cap);
                    }
                    out << "\n";
                }
            }
        } catch (...) {}
    }

private:
    struct LiveTarget {
        std::int32_t entityGoId{};
        std::int32_t actorId{};
        std::int32_t bioId{};
        rt::Object* entityGo{};
        rt::Object* bio{};
        bool loadDone{};
        bool isDorm{};
    };

    static std::string ToLowerAscii(std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (unsigned char ch : sv) out.push_back(static_cast<char>(std::tolower(ch)));
        return out;
    }

    static bool IsAlive(rt::Runtime& r, rt::Object* obj) noexcept {
        if (!obj) return false;
        try {
            const auto* op =
                r.TryMethod(kUnityObject, "op_Implicit", "System.Boolean", {kUnityObject}, true);
            return !op || r.Value<bool>(r.Invoke(op, nullptr, {obj}));
        } catch (...) {
            return false;
        }
    }

    static std::int32_t InstId(rt::Runtime& r, rt::Object* obj) noexcept {
        if (!IsAlive(r, obj)) return 0;
        try {
            if (const auto* m = r.TryMethod(kUnityObject, "GetInstanceID", "System.Int32")) {
                return r.Value<std::int32_t>(r.Invoke(m, obj));
            }
        } catch (...) {}
        return 0;
    }

    static std::string ObjName(rt::Runtime& r, rt::Object* obj) noexcept {
        if (!IsAlive(r, obj)) return {};
        try {
            if (const auto* m = r.TryMethod(kUnityObject, "get_name", "System.String")) {
                if (auto* s = r.Invoke(m, obj)) {
                    if (auto v = r.View().ReadString(s)) return *v;
                }
            }
        } catch (...) {}
        return {};
    }

    static rt::Object* GoTransform(rt::Runtime& r, rt::Object* go) noexcept {
        if (!IsAlive(r, go)) return nullptr;
        try {
            if (const auto* m = r.TryMethod(kUnityGameObject, "get_transform", kUnityTransform)) {
                auto* tr = r.Invoke(m, go);
                return IsAlive(r, tr) ? tr : nullptr;
            }
        } catch (...) {}
        return nullptr;
    }

    static rt::Object* CompGo(rt::Runtime& r, rt::Object* comp) noexcept {
        if (!IsAlive(r, comp)) return nullptr;
        try {
            if (const auto* m = r.TryMethod(kUnityComponent, "get_gameObject", kUnityGameObject)) {
                auto* go = r.Invoke(m, comp);
                return IsAlive(r, go) ? go : nullptr;
            }
        } catch (...) {}
        return nullptr;
    }

    static rt::Object* FindBioOnGo(rt::Runtime& r, rt::Object* go) noexcept {
        if (!IsAlive(r, go)) return nullptr;
        try {
            auto* bioType = r.SystemType(kBiologyAvatar);
            if (!bioType) return nullptr;
            if (const auto* m = r.TryMethod(kUnityGameObject, "GetComponent", kUnityComponent, {"System.Type"})) {
                if (auto* b = r.Invoke(m, go, {bioType}); IsAlive(r, b)) return b;
            }
            if (const auto* m = r.TryMethod(kUnityGameObject, "GetComponentInChildren", kUnityComponent,
                                            {"System.Type", "System.Boolean"})) {
                bool inc = true;
                if (auto* b = r.Invoke(m, go, {bioType, &inc}); IsAlive(r, b)) return b;
            }
        } catch (...) {}
        return nullptr;
    }

    static bool ReadVec3(rt::Runtime& r, rt::Object* boxed, rt::Vec3& out) noexcept {
        if (!boxed) return false;
        try {
            std::memcpy(&out, r.Payload(boxed, sizeof(rt::Vec3)), sizeof(rt::Vec3));
            return true;
        } catch (...) {
            return false;
        }
    }

    static bool ReadQuat(rt::Runtime& r, rt::Object* boxed, Quat& out) noexcept {
        if (!boxed) return false;
        try {
            std::memcpy(&out, r.Payload(boxed, sizeof(Quat)), sizeof(Quat));
            return true;
        } catch (...) {
            return false;
        }
    }

    static Quat EulerToQuatZXY(const rt::Vec3& deg) noexcept {
        constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;
        const double hx = deg.x * kDeg2Rad * 0.5;
        const double hy = deg.y * kDeg2Rad * 0.5;
        const double hz = deg.z * kDeg2Rad * 0.5;
        const double cx = std::cos(hx), sx = std::sin(hx);
        const double cy = std::cos(hy), sy = std::sin(hy);
        const double cz = std::cos(hz), sz = std::sin(hz);
        Quat q{};
        q.w = static_cast<float>(cy * cx * cz + sy * sx * sz);
        q.x = static_cast<float>(cy * sx * cz + sy * cx * sz);
        q.y = static_cast<float>(sy * cx * cz - cy * sx * sz);
        q.z = static_cast<float>(cy * cx * sz - sy * sx * cz);
        return q;
    }

    static bool MatchesAnySkinStem(std::string_view goName, const std::vector<std::string>& stems) noexcept {
        if (goName.empty() || stems.empty()) return false;
        const auto cand = ToLowerAscii(HeroSkinRegistry::ExtractStem(goName));
        if (cand.empty()) return false;
        for (const auto& s : stems) {
            if (!s.empty() && cand == ToLowerAscii(s)) return true;
        }
        return false;
    }

    static bool IsSystemNonBoneNode(std::string_view low) noexcept {
        return low.starts_with("mesh_") || low.starts_with("vfx_") || low.starts_with("pre_") ||
               low.starts_with("magica") || low == "rootrecord" || low == "iktargets";
    }

    static bool IsProtectedDenylistedBone(std::string_view low) noexcept {
        if (IsSystemNonBoneNode(low)) return true;
        static constexpr std::string_view kExactBody[] = {
            "global",       "hips",         "hipsweapon",   "lowerback",   "spine",        "spine1",
            "spine2",       "spine3",       "neck",         "head",        "leftshoulder", "rightshoulder",
            "leftarm",      "rightarm",     "leftforearm",  "rightforearm","lefthand",     "righthand",
            "leftupleg",    "rightupleg",   "leftleg",      "rightleg",    "leftfoot",     "rightfoot",
            "lefttoebase",  "righttoebase", "lefttoe",      "righttoe",
        };
        for (const auto ex : kExactBody) {
            if (low == ex) return true;
        }
        static constexpr std::string_view kDenyTokens[] = {
            "finger",   "assist",   "adjust",   "twist",    "weapon",   "collider", "chest",
            "breast",   "headeye",  "eyebrow",  "mouth",    "teeth",    "tongue",   "pupil",
            "eyelash",  "cheek",    "jaw",      "nose",     "hairear",
        };
        for (const auto tok : kDenyTokens) {
            if (low.find(tok) != std::string_view::npos) return true;
        }
        return false;
    }

    static bool IsDynamicHairOrClothBone(std::string_view low, bool parentProtected) noexcept {
        if (IsProtectedDenylistedBone(low)) return false;
        if (parentProtected) return true;
        return low.find("hair") != std::string_view::npos || low.find("cloth") != std::string_view::npos;
    }

    static std::vector<rt::Object*> HashListEntries(rt::Runtime& r, rt::Object* hashList,
                                                    std::size_t maxItems = 512u) noexcept {
        std::vector<rt::Object*> out;
        if (!hashList) return out;
        try {
            if (auto* fEntries = r.TryField(r.ClassOf(hashList), "m_entries", "@ref")) {
                if (auto* list = r.Read<rt::Object*>(hashList, fEntries)) {
                    for (auto* item : r.Items(list, maxItems)) {
                        if (item) out.push_back(item);
                    }
                }
            }
        } catch (...) {}
        return out;
    }

    static void CaptureHierarchy(rt::Runtime& r, rt::Object* entityRootTr, TrackedCompanionRig& rig) noexcept {
        try {
            const auto* mCnt = r.TryMethod(kUnityTransform, "get_childCount", "System.Int32");
            const auto* mGet = r.TryMethod(kUnityTransform, "GetChild", kUnityTransform, {"System.Int32"});
            const auto* mPos = r.TryMethod(kUnityTransform, "get_localPosition", "UnityEngine.Vector3");
            const auto* mRot = r.TryMethod(kUnityTransform, "get_localRotation", "UnityEngine.Quaternion");
            const auto* mScl = r.TryMethod(kUnityTransform, "get_localScale", "UnityEngine.Vector3");
            if (!mCnt || !mGet || !mPos || !mRot || !mScl) return;

            constexpr std::size_t kMaxBones = 512u;
            constexpr int kMaxDepth = 24;

            auto dfs = [&](auto& self, rt::Object* tr, const std::string& relPath, bool parentProt, int depth) -> void {
                if (!IsAlive(r, tr) || depth > kMaxDepth || rig.bones.size() >= kMaxBones) return;
                const auto cnt = r.Value<std::int32_t>(r.Invoke(mCnt, tr));
                const int cap = cnt < 64 ? cnt : 64;
                for (int i = 0; i < cap && rig.bones.size() < kMaxBones; ++i) {
                    auto idx = i;
                    auto* ch = r.Invoke(mGet, tr, {&idx});
                    if (!IsAlive(r, ch)) continue;
                    const auto name = ObjName(r, ch);
                    if (name.empty()) continue;
                    const auto low = ToLowerAscii(name);
                    if (IsSystemNonBoneNode(low)) continue;
                    if (depth == 0 && low != "global") continue;

                    const std::string chPath = relPath.empty() ? name : (relPath + "/" + name);
                    const bool prot = IsDynamicHairOrClothBone(low, parentProt);

                    SnapshotBone sb{};
                    sb.relPath = chPath;
                    sb.boneName = name;
                    sb.isProtected = prot;
                    const bool gotPos = ReadVec3(r, r.Invoke(mPos, ch), sb.localPos);
                    const bool gotRot = ReadQuat(r, r.Invoke(mRot, ch), sb.localRot);
                    const bool gotScl = ReadVec3(r, r.Invoke(mScl, ch), sb.localScale);
                    if (gotPos && gotRot && gotScl) {
                        const std::size_t boneIdx = rig.bones.size();
                        rig.bones.push_back(std::move(sb));
                        if (prot) rig.protectedIndices.push_back(boneIdx);
                    }
                    self(self, ch, chPath, prot, depth + 1);
                }
            };

            dfs(dfs, entityRootTr, {}, false, 0);
        } catch (...) {}
    }

    static rt::Object* FindMatchingWorldSkinGo(rt::Runtime& r, std::string_view targetGoName,
                                               const std::unordered_set<std::int32_t>& excludeBioIds) noexcept {
        try {
            const auto targetStem = ToLowerAscii(HeroSkinRegistry::ExtractStem(targetGoName));
            if (targetStem.empty()) return nullptr;
            const auto* findAll = r.TryMethod(kUnityObject, "FindObjectsOfType", "UnityEngine.Object[]",
                                              {"System.Type", "System.Boolean"}, true);
            auto* bioCls = r.TryClass(kBiologyAvatar);
            if (!findAll || !bioCls) return nullptr;
            bool incInactive = true;
            auto* arr = r.Invoke(findAll, nullptr, {r.SystemType(bioCls), &incInactive});
            for (auto* b : r.Items(arr, 256u)) {
                const auto bid = InstId(r, b);
                if (bid == 0 || excludeBioIds.find(bid) != excludeBioIds.end()) continue;
                auto* go = CompGo(r, b);
                if (!IsAlive(r, go)) continue;
                const auto stem = ToLowerAscii(HeroSkinRegistry::ExtractStem(ObjName(r, go)));
                if (stem == targetStem) return go;
            }
        } catch (...) {}
        return nullptr;
    }

    static void CaptureFromAvatarParts(rt::Runtime& r, rt::Object* bio, TrackedCompanionRig& rig) noexcept {
        try {
            const auto* getParts = r.TryMethod(kBiologyAvatar, "GetListPart", "@ref");
            const auto* getMeshDatas = r.TryMethod(kAvatarPart, "get_meshDatas", "@ref");
            auto* fPartType = r.TryField(kAvatarPart, "partType", "@enum32");
            auto* fBones = r.TryField(kMeshData, "bones", "@ref");
            auto* fName = r.TryField(kBoneData, "boneName", "System.String");
            auto* fHash = r.TryField(kBoneData, "boneHash", "System.Int32");
            auto* fPos = r.TryField(kBoneData, "localPosition", "UnityEngine.Vector3");
            auto* fRot = r.TryField(kBoneData, "localEulerAngles", "UnityEngine.Vector3");
            auto* fScl = r.TryField(kBoneData, "localScale", "UnityEngine.Vector3");
            if (!getParts || !getMeshDatas || !fPartType || !fBones || !fName || !fHash || !fPos || !fRot || !fScl) {
                return;
            }
            auto* list = r.Invoke(getParts, bio);
            if (!list) return;
            std::unordered_set<std::int32_t> seen;
            for (auto* ap : r.Items(list, 32u)) {
                if (!ap) continue;
                const auto pt = r.Read<std::int32_t>(ap, fPartType);
                if (pt != 4 && pt != 2) continue;
                auto* mds = r.Invoke(getMeshDatas, ap);
                if (!mds) continue;
                for (auto* md : r.Items(mds, 16u)) {
                    if (!md) continue;
                    auto* bArr = r.Read<rt::Object*>(md, fBones);
                    if (!bArr) continue;
                    for (auto* bd : r.Items(bArr, 256u)) {
                        if (!bd) continue;
                        const auto bh = r.Read<std::int32_t>(bd, fHash);
                        if (bh == 0 || !seen.insert(bh).second) continue;
                        std::string bName;
                        if (auto* sObj = r.Read<rt::Object*>(bd, fName)) {
                            if (auto s = r.View().ReadString(sObj)) bName = *s;
                        }
                        if (bName.empty()) continue;
                        const auto low = ToLowerAscii(bName);
                        if (!IsDynamicHairOrClothBone(low, false)) continue;

                        SnapshotBone sb{};
                        sb.boneName = bName;
                        sb.boneHash = bh;
                        sb.localPos = r.Read<rt::Vec3>(bd, fPos);
                        sb.localRot = EulerToQuatZXY(r.Read<rt::Vec3>(bd, fRot));
                        sb.localScale = r.Read<rt::Vec3>(bd, fScl);
                        sb.isProtected = true;
                        rig.protectedIndices.push_back(rig.bones.size());
                        rig.bones.push_back(std::move(sb));
                    }
                }
            }
            if (!rig.protectedIndices.empty()) rig.hashesResolved = true;
        } catch (...) {}
    }

    static bool CollectLiveStoryTargets(rt::Runtime& r, bool scanDorm, std::vector<LiveTarget>& out) noexcept {
        bool anyActive = false;
        std::unordered_set<std::int32_t> seenGoIds;
        auto addTarget = [&](rt::Object* go, rt::Object* bio, std::int32_t actorId, bool loadDone, bool isDorm) {
            if (!IsAlive(r, go)) return;
            const auto goId = InstId(r, go);
            if (goId == 0 || !seenGoIds.insert(goId).second) return;
            if (!IsAlive(r, bio)) bio = FindBioOnGo(r, go);
            const auto bioId = IsAlive(r, bio) ? InstId(r, bio) : 0;
            out.push_back(LiveTarget{goId, actorId, bioId, go, bio, loadDone, isDorm});
        };

        // 1. Active StorySection: fast direct lists (layout.characterActors, m_BPlusAvatars, ResStream)
        try {
            rt::Object* storyMgr{};
            if (const auto* m = r.TryMethod(kWorld, "get_StoryMgr", kStoryMgr, {}, true)) storyMgr = r.Invoke(m);
            if (storyMgr) {
                rt::Object* sec{};
                if (const auto* mSec = r.TryMethod(kStoryMgr, "get_Section", kStorySection)) {
                    sec = r.Invoke(mSec, storyMgr);
                }
                if (IsAlive(r, sec)) {
                    anyActive = true;
                    auto* fMain = r.TryField(kCharActor, "isMainPlayer", "System.Boolean");
                    auto* fEnt = r.TryField(kStoryActor, "m_entityGo", kUnityGameObject);
                    const auto* mLoadDone = r.TryMethod(kStoryActor, "get_IsLoadCompleted", "System.Boolean");
                    const auto* mGetAv = r.TryMethod(kCharActor, "get_avatar", kStoryAvatar);
                    const auto* mGetBio = r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar);
                    const auto* mAvLoaded = r.TryMethod(kStoryAvatar, "get_isLoaded", "System.Boolean");

                    if (auto* fLay = r.TryField(kStorySection, "layout", kStoryLayout)) {
                        if (auto* lay = r.Read<rt::Object*>(sec, fLay); IsAlive(r, lay)) {
                            if (auto* fActors = r.TryField(kStoryLayout, "characterActors", "@ref")) {
                                if (auto* list = r.Read<rt::Object*>(lay, fActors)) {
                                    for (auto* actor : r.Items(list, 64u)) {
                                        if (!IsAlive(r, actor)) continue;
                                        if (fMain && r.Read<bool>(actor, fMain)) continue;
                                        auto* go = fEnt ? r.Read<rt::Object*>(actor, fEnt) : nullptr;
                                        if (!IsAlive(r, go)) continue;
                                        rt::Object* bio{};
                                        if (mGetAv && mGetBio) {
                                            if (auto* stAv = r.Invoke(mGetAv, actor)) bio = r.Invoke(mGetBio, stAv);
                                        }
                                        const bool done = !mLoadDone || r.Value<bool>(r.Invoke(mLoadDone, actor));
                                        addTarget(go, bio, InstId(r, actor), done, false);
                                    }
                                }
                            }
                        }
                    }

                    if (auto* fBp = r.TryField(kStorySection, "m_BPlusAvatars", "@ref")) {
                        if (auto* list = r.Read<rt::Object*>(sec, fBp)) {
                            for (auto* stAv : r.Items(list, 64u)) {
                                if (!stAv || !mGetBio) continue;
                                auto* bio = r.Invoke(mGetBio, stAv);
                                if (!IsAlive(r, bio)) continue;
                                auto* go = CompGo(r, bio);
                                const bool done = !mAvLoaded || r.Value<bool>(r.Invoke(mAvLoaded, stAv));
                                addTarget(go, bio, 0, done, false);
                            }
                        }
                    }

                    if (auto* fRs = r.TryField(kStorySection, "ResStream", kStoryResCtrl)) {
                        if (auto* rs = r.Read<rt::Object*>(sec, fRs)) {
                            if (const auto* getUnits = r.TryMethod(kStoryResCtrl, "get_Units", "@ref")) {
                                if (auto* uList = r.Invoke(getUnits, rs)) {
                                    auto* fInst = r.TryField(kStoryResUnit, "m_Instance", kUnityGameObject);
                                    for (auto* u : r.Items(uList, 64u)) {
                                        if (!u || !fInst) continue;
                                        if (auto* go = r.Read<rt::Object*>(u, fInst); IsAlive(r, go)) {
                                            addTarget(go, nullptr, 0, true, false);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        // 2. Active DormProcess (only scanned when a Dorm companion rig was actually captured)
        if (scanDorm) {
            try {
                rt::Object* dormMgr{};
                if (const auto* m = r.TryMethod(kWorld, "get_DormProcessMgr", kDormMgr, {}, true)) {
                    dormMgr = r.Invoke(m);
                }
                if (dormMgr) {
                    rt::Object* dormRoot{};
                    if (const auto* mRoot = r.TryMethod(kDormMgr, "get_DormProcessRoot", kUnityGameObject)) {
                        dormRoot = r.Invoke(mRoot, dormMgr);
                    }
                    if (IsAlive(r, dormRoot)) {
                        anyActive = true;
                        const auto* getComps = r.TryMethod(kUnityGameObject, "GetComponentsInChildren",
                                                           "UnityEngine.Component[]", {"System.Type", "System.Boolean"});
                        auto* actorType = r.SystemType(kDormCharActor);
                        if (getComps && actorType) {
                            bool inc = true;
                            auto* arr = r.Invoke(getComps, dormRoot, {actorType, &inc});
                            auto* fEnt = r.TryField(kDormActor, "m_entityGo", kUnityGameObject);
                            auto* fBio = r.TryField(kDormCharActor, "m_BiologyData", kBiologyAvatar);
                            for (auto* actor : r.Items(arr, 64u)) {
                                if (!IsAlive(r, actor)) continue;
                                auto* go = fEnt ? r.Read<rt::Object*>(actor, fEnt) : nullptr;
                                auto* bio = fBio ? r.Read<rt::Object*>(actor, fBio) : nullptr;
                                addTarget(go, bio, InstId(r, actor), true, true);
                            }
                        }
                    }
                }
            } catch (...) {}
        }

        return anyActive;
    }

    static void ResolveBoneHashes(rt::Runtime& r, rt::Object* bio, rt::Object* entityTr,
                                  const rt::MethodInfo* mFind, TrackedCompanionRig& rig) noexcept {
        try {
            if (!mFind) return;
            const auto* mGetBoneData = r.TryMethod(kBiologyAvatar, "get_bone", "@ref");
            if (!mGetBoneData) return;
            auto* boneData = r.Invoke(mGetBoneData, bio);
            if (!boneData) return;
            auto* fMap = r.TryField(r.ClassOf(boneData), "boneMap", "@ref");
            if (!fMap) return;
            auto* entriesObj = r.Read<rt::Object*>(boneData, fMap);
            const auto entries = HashListEntries(r, entriesObj, 512u);
            if (entries.empty()) return;

            auto* fTr = r.TryField(kBoneTransform, "transform", kUnityTransform);
            auto* fHash = r.TryField(kBoneTransform, "nameHash", "System.Int32");
            if (!fTr || !fHash) return;

            std::unordered_map<std::int32_t, std::int32_t> trIdToHash;
            trIdToHash.reserve(entries.size());
            for (auto* bt : entries) {
                if (!bt) continue;
                auto* tr = r.Read<rt::Object*>(bt, fTr);
                const auto tid = InstId(r, tr);
                const auto nh = r.Read<std::int32_t>(bt, fHash);
                if (tid != 0 && nh != 0) trIdToHash[tid] = nh;
            }
            if (trIdToHash.empty()) return;

            int resolvedCount = 0;
            for (auto& sb : rig.bones) {
                if (sb.boneHash != 0 || sb.relPath.empty()) continue;
                if (auto* tr = r.Invoke(mFind, entityTr, {r.String(sb.relPath)}); IsAlive(r, tr)) {
                    const auto tid = InstId(r, tr);
                    if (const auto it = trIdToHash.find(tid); it != trIdToHash.end()) {
                        sb.boneHash = it->second;
                        ++resolvedCount;
                    }
                }
            }
            if (resolvedCount > 0) rig.hashesResolved = true;
        } catch (...) {}
    }

    static std::string BuildRelativePath(rt::Runtime& r, rt::Object* tr, std::int32_t rootTrId) noexcept {
        if (!IsAlive(r, tr) || rootTrId == 0) return {};
        try {
            const auto* mParent = r.TryMethod(kUnityTransform, "get_parent", kUnityTransform);
            if (!mParent) return {};
            std::vector<std::string> segs;
            rt::Object* cur = tr;
            for (int depth = 0; depth < 32 && IsAlive(r, cur); ++depth) {
                if (InstId(r, cur) == rootTrId) {
                    std::string out;
                    for (auto it = segs.rbegin(); it != segs.rend(); ++it) {
                        if (!out.empty()) out.push_back('/');
                        out.append(*it);
                    }
                    return out;
                }
                segs.push_back(ObjName(r, cur));
                cur = r.Invoke(mParent, cur);
            }
        } catch (...) {}
        return {};
    }

    static void TryMergeBoneClothRoots(rt::Runtime& r, rt::Object* bio, rt::Object* entityTr,
                                       TrackedCompanionRig& rig) noexcept {
        try {
            auto* fData = r.TryField(kBiologyAvatar, "data", "@ref");
            if (!fData) return;
            auto* dataObj = r.Read<rt::Object*>(bio, fData);
            if (!dataObj) return;
            auto* fMc2 = r.TryField(r.ClassOf(dataObj), "magicaCloth2", "@ref");
            if (!fMc2) return;
            auto* mc2 = r.Read<rt::Object*>(dataObj, fMc2);
            if (!mc2) return;
            auto* mCls = r.ClassOf(mc2);
            auto* fAct = r.TryField(mCls, "isActive", "System.Boolean");
            if (!fAct || !r.Read<bool>(mc2, fAct)) return;
            if (const auto* mAsm = r.TryMethod(mCls, "get_IsAssembling", "System.Boolean")) {
                if (r.Value<bool>(r.Invoke(mAsm, mc2))) return;
            }
            auto* fCm = r.TryField(mCls, "clothMap", "@ref");
            if (!fCm) return;
            const auto items = HashListEntries(r, r.Read<rt::Object*>(mc2, fCm), 64u);
            if (items.empty()) return;

            const auto rootTrId = InstId(r, entityTr);
            auto* fComp = r.TryField(kMc2Data, "component", kMagicaCloth2);
            const auto* mSer = r.TryMethod(kMagicaCloth2, "get_SerializeData", "@ref");
            if (!fComp || !mSer) return;

            std::vector<std::string> boneClothRootPaths;
            for (auto* md : items) {
                if (!md) continue;
                auto* comp = r.Read<rt::Object*>(md, fComp);
                if (!IsAlive(r, comp)) continue;
                auto* sd = r.Invoke(mSer, comp);
                if (!sd) continue;
                auto* sdCls = r.ClassOf(sd);
                auto* fType = r.TryField(sdCls, "clothType", "@enum32");
                if (!fType || r.Read<std::int32_t>(sd, fType) != kClothTypeBoneCloth) continue;
                auto* fRoots = r.TryField(sdCls, "rootBones", "@ref");
                if (!fRoots) continue;
                if (auto* rootsList = r.Read<rt::Object*>(sd, fRoots)) {
                    for (auto* rtTr : r.Items(rootsList, 64u)) {
                        if (!IsAlive(r, rtTr)) continue;
                        const auto rp = BuildRelativePath(r, rtTr, rootTrId);
                        if (!rp.empty()) boneClothRootPaths.push_back(rp);
                    }
                }
            }

            if (!boneClothRootPaths.empty()) {
                for (std::size_t i = 0; i < rig.bones.size(); ++i) {
                    auto& sb = rig.bones[i];
                    if (sb.isProtected || sb.relPath.empty()) continue;
                    if (IsProtectedDenylistedBone(ToLowerAscii(sb.boneName))) continue;
                    for (const auto& rootP : boneClothRootPaths) {
                        if (sb.relPath == rootP ||
                            (sb.relPath.size() > rootP.size() && sb.relPath.starts_with(rootP) &&
                             sb.relPath[rootP.size()] == '/')) {
                            sb.isProtected = true;
                            rig.protectedIndices.push_back(i);
                            break;
                        }
                    }
                }
            }
            rig.mc2RootsMerged = true;
        } catch (...) {}
    }

    static void RestoreProtectedBones(rt::Runtime& r, rt::Object* bio, rt::Object* entityTr,
                                      const rt::MethodInfo* mGetBone, const rt::MethodInfo* mFind,
                                      const rt::MethodInfo* mSetPosRot, const rt::MethodInfo* mSetPos,
                                      const rt::MethodInfo* mSetRot, const rt::MethodInfo* mSetScl,
                                      const TrackedCompanionRig& rig) noexcept {
        for (const std::size_t idx : rig.protectedIndices) {
            if (idx >= rig.bones.size()) continue;
            const auto& b = rig.bones[idx];
            try {
                rt::Object* tr{};
                if (b.boneHash != 0 && mGetBone && IsAlive(r, bio)) {
                    auto h = b.boneHash;
                    tr = r.Invoke(mGetBone, bio, {&h});
                }
                if (!IsAlive(r, tr) && !b.relPath.empty() && mFind) {
                    tr = r.Invoke(mFind, entityTr, {r.String(b.relPath)});
                }
                if (!IsAlive(r, tr)) continue;

                rt::Vec3 pos = b.localPos;
                Quat rot = b.localRot;
                if (mSetPosRot) {
                    r.Invoke(mSetPosRot, tr, {&pos, &rot});
                } else {
                    if (mSetPos) r.Invoke(mSetPos, tr, {&pos});
                    if (mSetRot) r.Invoke(mSetRot, tr, {&rot});
                }
                if (mSetScl) {
                    rt::Vec3 scl = b.localScale;
                    r.Invoke(mSetScl, tr, {&scl});
                }
            } catch (...) {}
        }
    }

    static void ApplyClothWeightState(rt::Runtime& r, rt::Object* bio, bool wantFullWeight,
                                      TrackedCompanionRig& rig) noexcept {
        if (wantFullWeight == rig.clothWeightsBoosted) return;
        try {
            auto* fData = r.TryField(kBiologyAvatar, "data", "@ref");
            if (!fData) return;
            auto* dataObj = r.Read<rt::Object*>(bio, fData);
            if (!dataObj) return;
            auto* fMc2 = r.TryField(r.ClassOf(dataObj), "magicaCloth2", "@ref");
            if (!fMc2) return;
            auto* mc2 = r.Read<rt::Object*>(dataObj, fMc2);
            if (!mc2) return;
            auto* mCls = r.ClassOf(mc2);
            auto* fAct = r.TryField(mCls, "isActive", "System.Boolean");
            if (!fAct || !r.Read<bool>(mc2, fAct)) return;
            if (const auto* mAsm = r.TryMethod(mCls, "get_IsAssembling", "System.Boolean")) {
                if (r.Value<bool>(r.Invoke(mAsm, mc2))) return;
            }
            auto* fCm = r.TryField(mCls, "clothMap", "@ref");
            if (!fCm) return;
            const auto items = HashListEntries(r, r.Read<rt::Object*>(mc2, fCm), 64u);
            if (items.empty()) return;

            auto* fHash = r.TryField(kMc2Data, "nameHash", "System.Int32");
            auto* fDw = r.TryField(kMc2Data, "defBlendWeight", "System.Single");
            auto* fComp = r.TryField(kMc2Data, "component", kMagicaCloth2);
            const auto* mSer = r.TryMethod(kMagicaCloth2, "get_SerializeData", "@ref");
            const auto* mParamChg = r.TryMethod(kMagicaCloth2, "SetParameterChange", "System.Void");

            bool anyChanged = false;
            for (auto* md : items) {
                if (!md) continue;
                const auto hash = fHash ? r.Read<std::int32_t>(md, fHash) : 0;
                if (fDw) {
                    const float curDw = r.Read<float>(md, fDw);
                    if (hash != 0 && rig.origDefWeights.find(hash) == rig.origDefWeights.end()) {
                        rig.origDefWeights[hash] = curDw;
                    }
                    const float origW = (hash != 0 && rig.origDefWeights.count(hash)) ? rig.origDefWeights[hash] : 0.2f;
                    const float targetW = wantFullWeight ? 1.0f : origW;
                    if (std::fabs(curDw - targetW) > 0.01f) {
                        r.Set<float>(md, fDw, targetW);
                        anyChanged = true;
                    }
                    if (fComp && mSer) {
                        if (auto* comp = r.Read<rt::Object*>(md, fComp); IsAlive(r, comp)) {
                            if (auto* sd = r.Invoke(mSer, comp)) {
                                if (auto* fBw = r.TryField(r.ClassOf(sd), "blendWeight", "System.Single")) {
                                    if (std::fabs(r.Read<float>(sd, fBw) - targetW) > 0.01f) {
                                        r.Set<float>(sd, fBw, targetW);
                                        anyChanged = true;
                                        if (mParamChg) {
                                            try { r.Invoke(mParamChg, comp); } catch (...) {}
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            if (anyChanged) {
                if (const auto* mSetBw = r.TryMethod(mCls, "set_blendWeight", "System.Void", {"System.Single"})) {
                    float w1 = 1.0f;
                    r.Invoke(mSetBw, mc2, {&w1});
                }
                if (const auto* mApp = r.TryMethod(mCls, "ApplyWeights", "System.Void")) {
                    r.Invoke(mApp, mc2);
                }
            }
            rig.clothWeightsBoosted = wantFullWeight;
        } catch (...) {}
    }

    mutable std::mutex mutex_;
    std::unordered_map<std::int32_t, TrackedCompanionRig> rigs_;
    bool hasDormRigs_{};
    std::atomic<bool> hasActiveRigs_{false};
    std::atomic<std::uint64_t> clothUpdateHits_{0u};
    std::uint32_t frameSeq_{};
};

} // namespace skin_unified
