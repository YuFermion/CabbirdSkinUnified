#pragma once

#include "hero_skin_registry.hpp"
#include "il2cpp_runtime.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace skin_unified {

namespace diag_detail {

constexpr const char* kWorld = "Lens.Gameplay.Modules.Azur.AzurWorld";
constexpr const char* kStoryMgr = "Lens.Gameplay.Story.StoryManager";
constexpr const char* kStoryCtrl = "Lens.Gameplay.Story.StoryController";
constexpr const char* kStorySection = "Lens.Gameplay.Story.StorySection";
constexpr const char* kStoryAvatar = "Lens.Gameplay.Story.StoryAvatar";
constexpr const char* kStoryActor = "Lens.Gameplay.Story.StoryActor";
constexpr const char* kCharActor = "Lens.Gameplay.Story.CharacterActor";
constexpr const char* kStoryAnimCtrl = "Lens.Gameplay.Story.StoryCharacterAnimationControl";
constexpr const char* kStoryResCtrl = "Lens.Gameplay.Story.ResStream.StoryResController";
constexpr const char* kStoryResUnit = "Lens.Gameplay.Story.ResStream.StoryResUnit";
constexpr const char* kCharResUnit = "Lens.Gameplay.Story.ResStream.CharacterResUnit";
constexpr const char* kStoryResEntry = "Lens.Gameplay.Story.ResStream.StoryResEntry";
constexpr const char* kCharResEntry = "Lens.Gameplay.Story.ResStream.CharacterResEntry";
constexpr const char* kPathResolver = "Lens.Gameplay.Story.Identity.PathResolver";
constexpr const char* kDormMgr = "Lens.Gameplay.DormProcess.DormProcessManager";
constexpr const char* kBiologyAvatar = "Lens.Gameplay.Managers.CostumeChangeManager.BiologyAvatar";
constexpr const char* kAvatarPart = "Lens.Gameplay.Managers.CostumeChangeManager.AvatarPart";
constexpr const char* kMeshData = "Lens.Gameplay.Managers.CostumeChangeManager.MeshData";
constexpr const char* kBoneData = "Lens.Gameplay.Managers.CostumeChangeManager.BoneData";
constexpr const char* kLodLv = "Lens.Gameplay.Managers.CostumeChangeManager.PartAsset.LodLv";
constexpr const char* kRendererData = "Lens.Gameplay.Managers.CostumeChangeManager.RendererData";
constexpr const char* kMc2Part = "Lens.Gameplay.Managers.CostumeChangeManager.MagicaCloth2AvatarPart";
constexpr const char* kMc2Data = "Lens.Gameplay.Managers.CostumeChangeManager.MagicaCloth2Data";
constexpr const char* kMc2Asset = "Lens.Gameplay.Managers.CostumeChangeManager.MagicaCloth2Asset";
constexpr const char* kAnimancerComp = "Lens.Framework.Animancer.AnimancerComponent";
constexpr const char* kAnimancerLayer = "Lens.Framework.Animancer.AnimancerLayer";
constexpr const char* kAnimancerState = "Lens.Framework.Animancer.AnimancerState";
constexpr const char* kPlayableAnimator = "Lens.Gameplay.Modules.BigWorld.PlayableAnimator.PlayableAnimator";
constexpr const char* kModelMgr = "Lens.Gameplay.Modules.BigWorld.ModelManager";
constexpr const char* kMagicaCloth2 = "MagicaCloth2.MagicaCloth";
constexpr const char* kMc2ResultCode = "MagicaCloth2.ResultCode";
constexpr const char* kLegacyBaseCloth = "Lens.Gameplay.Tools.MagicaCloth.BaseCloth";
constexpr const char* kUnityObject = "UnityEngine.Object";
constexpr const char* kUnityComponent = "UnityEngine.Component";
constexpr const char* kUnityBehaviour = "UnityEngine.Behaviour";
constexpr const char* kUnityGameObject = "UnityEngine.GameObject";
constexpr const char* kUnityTransform = "UnityEngine.Transform";
constexpr const char* kUnityRenderer = "UnityEngine.Renderer";
constexpr const char* kUnitySmr = "UnityEngine.SkinnedMeshRenderer";
constexpr const char* kUnityMr = "UnityEngine.MeshRenderer";
constexpr const char* kUnityMesh = "UnityEngine.Mesh";
constexpr const char* kUnityMaterial = "UnityEngine.Material";
constexpr const char* kUnityAnimator = "UnityEngine.Animator";

inline bool IsAlive(rt::Runtime& r, rt::Object* obj) noexcept {
    if (!obj) return false;
    try {
        const auto* opImp = r.TryMethod(kUnityObject, "op_Implicit", "System.Boolean", {kUnityObject}, true);
        if (!opImp) return true;
        return r.Value<bool>(r.Invoke(opImp, nullptr, {obj}));
    } catch (...) {
        return false;
    }
}

inline std::int32_t InstId(rt::Runtime& r, rt::Object* obj) noexcept {
    if (!IsAlive(r, obj)) return 0;
    try {
        const auto* m = r.TryMethod(kUnityObject, "GetInstanceID", "System.Int32");
        return m ? r.Value<std::int32_t>(r.Invoke(m, obj)) : 0;
    } catch (...) {
        return 0;
    }
}

inline std::string ObjName(rt::Runtime& r, rt::Object* obj) noexcept {
    if (!IsAlive(r, obj)) return "<null>";
    try {
        const auto* m = r.TryMethod(kUnityObject, "get_name", "System.String");
        if (!m) return "?";
        if (auto* s = r.Invoke(m, obj)) {
            if (auto str = r.View().ReadString(s)) return *str;
        }
    } catch (...) {}
    return "?";
}

inline std::string ReadStr(rt::Runtime& r, rt::Object* strObj) noexcept {
    if (!strObj) return {};
    try {
        if (auto s = r.View().ReadString(strObj)) return *s;
    } catch (...) {}
    return {};
}

inline std::string ReadStrField(rt::Runtime& r, rt::Object* owner, std::string_view name) noexcept {
    if (!owner) return {};
    try {
        if (auto* f = r.TryField(r.ClassOf(owner), name, "System.String")) {
            return ReadStr(r, r.Read<rt::Object*>(owner, f));
        }
    } catch (...) {}
    return {};
}

inline rt::Object* CompGo(rt::Runtime& r, rt::Object* comp) noexcept {
    if (!IsAlive(r, comp)) return nullptr;
    try {
        const auto* m = r.TryMethod(kUnityComponent, "get_gameObject", kUnityGameObject);
        auto* go = m ? r.Invoke(m, comp) : nullptr;
        return IsAlive(r, go) ? go : nullptr;
    } catch (...) {
        return nullptr;
    }
}

inline rt::Object* GoTransform(rt::Runtime& r, rt::Object* go) noexcept {
    if (!IsAlive(r, go)) return nullptr;
    try {
        const auto* m = r.TryMethod(kUnityGameObject, "get_transform", kUnityTransform);
        auto* tr = m ? r.Invoke(m, go) : nullptr;
        return IsAlive(r, tr) ? tr : nullptr;
    } catch (...) {
        return nullptr;
    }
}

inline rt::Object* CompTransform(rt::Runtime& r, rt::Object* comp) noexcept {
    if (!IsAlive(r, comp)) return nullptr;
    try {
        const auto* m = r.TryMethod(kUnityComponent, "get_transform", kUnityTransform);
        auto* tr = m ? r.Invoke(m, comp) : nullptr;
        return IsAlive(r, tr) ? tr : nullptr;
    } catch (...) {
        return nullptr;
    }
}

inline std::string GoActiveStr(rt::Runtime& r, rt::Object* go) noexcept {
    if (!IsAlive(r, go)) return "null";
    try {
        int s = -1, h = -1;
        if (const auto* ms = r.TryMethod(kUnityGameObject, "get_activeSelf", "System.Boolean")) {
            s = r.Value<bool>(r.Invoke(ms, go)) ? 1 : 0;
        }
        if (const auto* mh = r.TryMethod(kUnityGameObject, "get_activeInHierarchy", "System.Boolean")) {
            h = r.Value<bool>(r.Invoke(mh, go)) ? 1 : 0;
        }
        return std::to_string(s) + "/" + std::to_string(h);
    } catch (...) {
        return "?";
    }
}

inline int BehaviourEnabled(rt::Runtime& r, rt::Object* beh) noexcept {
    if (!IsAlive(r, beh)) return -1;
    try {
        const auto* m = r.TryMethod(kUnityBehaviour, "get_enabled", "System.Boolean");
        return m ? (r.Value<bool>(r.Invoke(m, beh)) ? 1 : 0) : -1;
    } catch (...) {
        return -1;
    }
}

inline int RendererEnabled(rt::Runtime& r, rt::Object* ren) noexcept {
    if (!IsAlive(r, ren)) return -1;
    try {
        const auto* m = r.TryMethod(kUnityRenderer, "get_enabled", "System.Boolean");
        return m ? (r.Value<bool>(r.Invoke(m, ren)) ? 1 : 0) : -1;
    } catch (...) {
        return -1;
    }
}

inline std::string RelPath(rt::Runtime& r, rt::Object* tr, std::int32_t stopTrId) noexcept {
    if (!IsAlive(r, tr)) return "<null>";
    std::vector<std::string> parts;
    try {
        const auto* getParent = r.TryMethod(kUnityTransform, "get_parent", kUnityTransform);
        rt::Object* cur = tr;
        for (int depth = 0; depth < 12 && IsAlive(r, cur); ++depth) {
            if (stopTrId != 0 && InstId(r, cur) == stopTrId) break;
            parts.push_back(ObjName(r, cur));
            if (!getParent) break;
            cur = r.Invoke(getParent, cur);
        }
    } catch (...) {}
    if (parts.empty()) return ".";
    std::string out;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        if (!out.empty()) out.push_back('/');
        out.append(*it);
    }
    return out;
}

inline std::vector<rt::Object*> GetCompsInChildren(rt::Runtime& r, rt::Object* go, const char* typeName,
                                                   std::size_t maxItems = 256u) noexcept {
    std::vector<rt::Object*> out;
    if (!IsAlive(r, go)) return out;
    try {
        const auto* m = r.TryMethod(kUnityGameObject, "GetComponentsInChildren", "UnityEngine.Component[]",
                                    {"System.Type", "System.Boolean"});
        auto* cls = r.TryClass(typeName);
        if (!m || !cls) return out;
        auto* sysType = r.SystemType(cls);
        bool incInactive = true;
        if (auto* arr = r.Invoke(m, go, {sysType, &incInactive})) {
            for (auto* item : r.Items(arr, maxItems)) {
                if (IsAlive(r, item)) out.push_back(item);
            }
        }
    } catch (...) {}
    return out;
}

inline std::vector<rt::Object*> HashListItems(rt::Runtime& r, rt::Object* hashList,
                                              std::size_t maxItems = 128u) noexcept {
    std::vector<rt::Object*> out;
    if (!hashList) return out;
    try {
        if (const auto* getList = r.TryMethod(r.ClassOf(hashList), "get_luaList", "@ref")) {
            if (auto* list = r.Invoke(getList, hashList)) {
                return r.Items(list, maxItems);
            }
        }
    } catch (...) {}
    return out;
}

inline std::int32_t CollectionCount(rt::Runtime& r, rt::Object* col) noexcept {
    if (!col) return -1;
    try {
        const auto name = r.TypeName(col);
        if (name.ends_with("[]") && r.Api().v1.il2cpp_array_length) {
            return static_cast<std::int32_t>(r.Api().v1.il2cpp_array_length(col));
        }
        if (const auto* m = r.TryMethod(r.ClassOf(col), "get_Count", "System.Int32")) {
            return r.Value<std::int32_t>(r.Invoke(m, col));
        }
    } catch (...) {}
    return -1;
}

inline std::string PathSegsToStr(rt::Runtime& r, rt::Object* pathSegsArr) noexcept {
    if (!pathSegsArr) return "<null>";
    try {
        if (const auto* m = r.TryMethod(kPathResolver, "PathToString", "System.String",
                                        {"Lens.Gameplay.Story.Identity.PathSeg[]"}, true)) {
            if (auto* s = r.Invoke(m, nullptr, {pathSegsArr})) {
                auto str = ReadStr(r, s);
                if (!str.empty()) return str;
            }
        }
    } catch (...) {}
    try {
        std::string out;
        for (auto* segBox : r.Items(pathSegsArr, 32u)) {
            if (!segBox) continue;
            const auto segName = ReadStrField(r, segBox, "name");
            std::int32_t nth = 0;
            if (auto* fNth = r.TryField(r.ClassOf(segBox), "nthOfName", "System.Int32")) {
                nth = r.Read<std::int32_t>(segBox, fNth);
            }
            if (!out.empty()) out.push_back('/');
            out.append(segName);
            if (nth > 0) out.append("[" + std::to_string(nth) + "]");
        }
        return out.empty() ? "<root>" : out;
    } catch (...) {
        return "?";
    }
}

struct Quat {
    float x{};
    float y{};
    float z{};
    float w{1.0f};
};
static_assert(sizeof(Quat) == 16);

inline std::string FmtFloat(float v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2) << v;
    return os.str();
}

inline std::string FmtVec3(const rt::Vec3& v) {
    return "(" + FmtFloat(v.x) + "," + FmtFloat(v.y) + "," + FmtFloat(v.z) + ")";
}

inline bool ReadVec3(rt::Runtime& r, rt::Object* boxedVec3, rt::Vec3& out) noexcept {
    if (!boxedVec3) return false;
    try {
        std::memcpy(&out, r.Payload(boxedVec3, sizeof(rt::Vec3)), sizeof(rt::Vec3));
        return true;
    } catch (...) {
        return false;
    }
}

inline bool ReadQuat(rt::Runtime& r, rt::Object* boxedQuat, Quat& out) noexcept {
    if (!boxedQuat) return false;
    try {
        std::memcpy(&out, r.Payload(boxedQuat, sizeof(Quat)), sizeof(Quat));
        return true;
    } catch (...) {
        return false;
    }
}

inline std::string ReadVec3Str(rt::Runtime& r, rt::Object* boxedVec3) noexcept {
    rt::Vec3 v{};
    return ReadVec3(r, boxedVec3, v) ? FmtVec3(v) : "(?)";
}

// Unity Quaternion.Euler applies Z, then X, then Y (q = qy * qx * qz).
inline Quat EulerToQuatZXY(const rt::Vec3& deg) noexcept {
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

inline float QuatAngleDeg(const Quat& a, const Quat& b) noexcept {
    double dot = std::fabs(static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y +
                           static_cast<double>(a.z) * b.z + static_cast<double>(a.w) * b.w);
    if (dot > 1.0) dot = 1.0;
    constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
    return static_cast<float>(2.0 * std::acos(dot) * kRad2Deg);
}

inline float Vec3Dist(const rt::Vec3& a, const rt::Vec3& b) noexcept {
    const double dx = static_cast<double>(a.x) - b.x;
    const double dy = static_cast<double>(a.y) - b.y;
    const double dz = static_cast<double>(a.z) - b.z;
    return static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));
}

inline bool MatchesAnySkinStem(std::string_view goName, const std::vector<std::string>& stems) noexcept {
    if (goName.empty() || stems.empty()) return false;
    auto toLow = [](std::string_view sv) {
        std::string out;
        out.reserve(sv.size());
        for (unsigned char ch : sv) out.push_back(static_cast<char>(std::tolower(ch)));
        return out;
    };
    const auto cand = toLow(HeroSkinRegistry::ExtractStem(goName));
    if (cand.empty()) return false;
    for (const auto& s : stems) {
        if (!s.empty() && cand == toLow(s)) return true;
    }
    return false;
}

inline void DumpAnimancerStates(rt::Runtime& r, rt::Object* animancer, std::ostringstream& out,
                                const char* indent) noexcept {
    if (!IsAlive(r, animancer)) return;
    try {
        const auto* mInit = r.TryMethod(kAnimancerComp, "get_IsPlayableInitialized", "System.Boolean");
        if (mInit && !r.Value<bool>(r.Invoke(mInit, animancer))) {
            out << indent << "animancerStates: not initialized\n";
            return;
        }
        const auto* mLayers = r.TryMethod(kAnimancerComp, "get_Layers", "@ref");
        if (!mLayers) return;
        auto* layers = r.Invoke(mLayers, animancer);
        if (!layers) return;
        auto* lCls = r.ClassOf(layers);
        const auto* mCount = r.TryMethod(lCls, "get_Count", "System.Int32");
        const auto* mGetLayer = r.TryMethod(lCls, "get_Item", kAnimancerLayer, {"System.Int32"});
        if (!mCount || !mGetLayer) return;
        const auto layerCount = r.Value<std::int32_t>(r.Invoke(mCount, layers));

        const auto* mLAdd = r.TryMethod(kAnimancerLayer, "get_IsAdditive", "System.Boolean");
        const auto* mLW = r.TryMethod(kAnimancerLayer, "get_Weight", "System.Single");
        const auto* mLCnt = r.TryMethod(kAnimancerLayer, "get_ChildCount", "System.Int32");
        const auto* mLGet = r.TryMethod(kAnimancerLayer, "get_Item", kAnimancerState, {"System.Int32"});
        const auto* mSClip = r.TryMethod(kAnimancerState, "get_Clip", "@ref");
        const auto* mSW = r.TryMethod(kAnimancerState, "get_Weight", "System.Single");
        const auto* mSPlay = r.TryMethod(kAnimancerState, "get_IsPlaying", "System.Boolean");
        const auto* mSTime = r.TryMethod(kAnimancerState, "get_Time", "System.Single");

        out << indent << "animancerLayers=" << layerCount << "\n";
        const int maxLayers = layerCount < 8 ? layerCount : 8;
        for (int i = 0; i < maxLayers; ++i) {
            auto idx = i;
            auto* layer = r.Invoke(mGetLayer, layers, {&idx});
            if (!layer) continue;
            const int isAdd = mLAdd ? (r.Value<bool>(r.Invoke(mLAdd, layer)) ? 1 : 0) : -1;
            const float lw = mLW ? r.Value<float>(r.Invoke(mLW, layer)) : -1.0f;
            const int cCnt = mLCnt ? r.Value<std::int32_t>(r.Invoke(mLCnt, layer)) : 0;
            out << indent << "  L" << i << "(add=" << isAdd << ",w=" << FmtFloat(lw) << ",states=" << cCnt << "):";
            const int maxStates = cCnt < 12 ? cCnt : 12;
            int printed = 0;
            for (int j = 0; j < maxStates; ++j) {
                auto sIdx = j;
                auto* st = mLGet ? r.Invoke(mLGet, layer, {&sIdx}) : nullptr;
                if (!st) continue;
                const float sw = mSW ? r.Value<float>(r.Invoke(mSW, st)) : 0.0f;
                const int playing = mSPlay ? (r.Value<bool>(r.Invoke(mSPlay, st)) ? 1 : 0) : -1;
                if (sw <= 0.001f && playing != 1) continue;
                const float t = mSTime ? r.Value<float>(r.Invoke(mSTime, st)) : 0.0f;
                auto* clip = mSClip ? r.Invoke(mSClip, st) : nullptr;
                out << " \"" << ObjName(r, clip) << "\"(w=" << FmtFloat(sw) << ",t=" << FmtFloat(t)
                    << ",p=" << playing << ")";
                ++printed;
            }
            if (printed == 0) out << " <none active>";
            out << "\n";
        }
    } catch (...) {}
}

inline void DumpBoneDiffs(rt::Runtime& r, rt::Object* bio, std::ostringstream& out, const char* indent) noexcept {
    if (!IsAlive(r, bio)) return;
    try {
        const auto* getParts = r.TryMethod(kBiologyAvatar, "GetListPart", "@ref");
        const auto* getBone = r.TryMethod(kBiologyAvatar, "GetBone", kUnityTransform, {"System.Int32"});
        const auto* getMeshDatas = r.TryMethod(kAvatarPart, "get_meshDatas", "@ref");
        auto* fPartType = r.TryField(kAvatarPart, "partType", "@enum32");
        auto* fBones = r.TryField(kMeshData, "bones", "@ref");
        auto* fHash = r.TryField(kBoneData, "boneHash", "System.Int32");
        auto* fPos = r.TryField(kBoneData, "localPosition", "UnityEngine.Vector3");
        auto* fRot = r.TryField(kBoneData, "localEulerAngles", "UnityEngine.Vector3");
        auto* fScl = r.TryField(kBoneData, "localScale", "UnityEngine.Vector3");
        const auto* mPos = r.TryMethod(kUnityTransform, "get_localPosition", "UnityEngine.Vector3");
        const auto* mRotQ = r.TryMethod(kUnityTransform, "get_localRotation", "UnityEngine.Quaternion");
        const auto* mRotE = r.TryMethod(kUnityTransform, "get_localEulerAngles", "UnityEngine.Vector3");
        const auto* mScl = r.TryMethod(kUnityTransform, "get_localScale", "UnityEngine.Vector3");
        if (!getParts || !getBone || !getMeshDatas || !fPartType || !fBones || !fHash || !fPos || !fRot || !fScl ||
            !mPos || !mRotQ || !mRotE || !mScl) {
            return;
        }
        auto* list = r.Invoke(getParts, bio);
        if (!list) return;

        for (auto* ap : r.Items(list, 32u)) {
            if (!ap) continue;
            const auto pType = r.Read<std::int32_t>(ap, fPartType);
            // Inspect Hair (4) and Cloth (2) parts for bone-pose corruption vs bind pose.
            if (pType != 4 && pType != 2) continue;
            const auto pName = ReadStrField(r, ap, "partName");
            auto* mds = r.Invoke(getMeshDatas, ap);
            if (!mds) continue;

            std::unordered_set<std::int32_t> checkedHashes;
            int checked = 0, missing = 0, posDiffCnt = 0, rotDiffCnt = 0, sclDiffCnt = 0;
            std::vector<std::string> diffLines;

            for (auto* md : r.Items(mds, 16u)) {
                if (!md) continue;
                auto* bArr = r.Read<rt::Object*>(md, fBones);
                if (!bArr) continue;
                for (auto* bd : r.Items(bArr, 256u)) {
                    if (!bd) continue;
                    const auto bHash = r.Read<std::int32_t>(bd, fHash);
                    if (!checkedHashes.insert(bHash).second) continue;
                    ++checked;
                    auto hArg = bHash;
                    auto* tr = r.Invoke(getBone, bio, {&hArg});
                    if (!IsAlive(r, tr)) {
                        ++missing;
                        if (diffLines.size() < 24u) {
                            diffLines.push_back("MISSING \"" + ReadStrField(r, bd, "boneName") + "\"");
                        }
                        continue;
                    }
                    const auto bindPos = r.Read<rt::Vec3>(bd, fPos);
                    const auto bindEuler = r.Read<rt::Vec3>(bd, fRot);
                    const auto bindScl = r.Read<rt::Vec3>(bd, fScl);
                    rt::Vec3 livePos{}, liveEuler{}, liveScl{};
                    Quat liveQ{};
                    if (!ReadVec3(r, r.Invoke(mPos, tr), livePos) || !ReadQuat(r, r.Invoke(mRotQ, tr), liveQ) ||
                        !ReadVec3(r, r.Invoke(mRotE, tr), liveEuler) || !ReadVec3(r, r.Invoke(mScl, tr), liveScl)) {
                        continue;
                    }
                    const float dPos = Vec3Dist(bindPos, livePos);
                    const float dRot = QuatAngleDeg(EulerToQuatZXY(bindEuler), liveQ);
                    const float dScl = Vec3Dist(bindScl, liveScl);
                    const bool badPos = dPos > 0.002f;
                    const bool badRot = dRot > 3.0f;
                    const bool badScl = dScl > 0.02f;
                    if (badPos) ++posDiffCnt;
                    if (badRot) ++rotDiffCnt;
                    if (badScl) ++sclDiffCnt;
                    if ((badPos || badRot || badScl) && diffLines.size() < 24u) {
                        std::ostringstream dl;
                        dl << "\"" << ReadStrField(r, bd, "boneName") << "\" dP=" << FmtFloat(dPos)
                           << " dR=" << FmtFloat(dRot) << "deg";
                        if (badPos) dl << " pos:" << FmtVec3(bindPos) << "->" << FmtVec3(livePos);
                        if (badRot) dl << " rot:" << FmtVec3(bindEuler) << "->" << FmtVec3(liveEuler);
                        if (badScl) dl << " scl:" << FmtVec3(bindScl) << "->" << FmtVec3(liveScl);
                        diffLines.push_back(dl.str());
                    }
                }
            }
            out << indent << "  boneDiff(type=" << pType << ",\"" << pName << "\"): checked=" << checked
                << " missing=" << missing << " dPos=" << posDiffCnt << " dRot=" << rotDiffCnt
                << " dScl=" << sclDiffCnt << "\n";
            for (const auto& dl : diffLines) {
                out << indent << "    " << dl << "\n";
            }
        }
    } catch (...) {}
}

inline std::string DirectChildrenSummary(rt::Runtime& r, rt::Object* go, int limit = 20) noexcept {
    auto* tr = GoTransform(r, go);
    if (!tr) return "[]";
    try {
        const auto* mCount = r.TryMethod(kUnityTransform, "get_childCount", "System.Int32");
        const auto* mGet = r.TryMethod(kUnityTransform, "GetChild", kUnityTransform, {"System.Int32"});
        if (!mCount || !mGet) return "[]";
        const auto n = r.Value<std::int32_t>(r.Invoke(mCount, tr));
        std::ostringstream os;
        os << "[" << n << ":";
        const int cap = n < limit ? n : limit;
        for (int i = 0; i < cap; ++i) {
            auto idx = i;
            if (auto* ch = r.Invoke(mGet, tr, {&idx}); IsAlive(r, ch)) {
                auto* chGo = CompGo(r, ch);
                if (i > 0) os << ",";
                os << ObjName(r, ch) << "(" << GoActiveStr(r, chGo) << ")";
            }
        }
        if (n > cap) os << ",+" << (n - cap);
        os << "]";
        return os.str();
    } catch (...) {
        return "[?]";
    }
}

inline void DumpOverrideRestoreData(rt::Runtime& r, rt::Object* entry, std::ostringstream& out) noexcept {
    try {
        auto* fOv = r.TryField(kStoryResEntry, "overrides", "@value");
        if (!fOv) return;
        auto* ovBox = r.FieldBox(entry, fOv);
        if (!ovBox) return;
        auto* ovCls = r.ClassOf(ovBox);

        auto* remArr = r.TryField(ovCls, "removedComponents", "@ref")
                           ? r.Read<rt::Object*>(ovBox, r.TryField(ovCls, "removedComponents", "@ref"))
                           : nullptr;
        auto* enArr = r.TryField(ovCls, "enabledStates", "@ref")
                          ? r.Read<rt::Object*>(ovBox, r.TryField(ovCls, "enabledStates", "@ref"))
                          : nullptr;
        auto* chArr = r.TryField(ovCls, "childStates", "@ref")
                          ? r.Read<rt::Object*>(ovBox, r.TryField(ovCls, "childStates", "@ref"))
                          : nullptr;
        auto* addArr = r.TryField(ovCls, "addedComponents", "@ref")
                           ? r.Read<rt::Object*>(ovBox, r.TryField(ovCls, "addedComponents", "@ref"))
                           : nullptr;

        const auto nRem = CollectionCount(r, remArr);
        const auto nEn = CollectionCount(r, enArr);
        const auto nCh = CollectionCount(r, chArr);
        const auto nAdd = CollectionCount(r, addArr);
        out << "    overrides: rem=" << nRem << " en=" << nEn << " child=" << nCh << " add=" << nAdd << "\n";

        if (remArr && nRem > 0) {
            int shown = 0;
            for (auto* rec : r.Items(remArr, 64u)) {
                if (!rec) continue;
                auto* rc = r.ClassOf(rec);
                auto* pArr = r.TryField(rc, "nodePath", "@ref")
                                 ? r.Read<rt::Object*>(rec, r.TryField(rc, "nodePath", "@ref"))
                                 : nullptr;
                const auto cType = ReadStrField(r, rec, "componentType");
                std::int32_t nth = 0;
                if (auto* fNth = r.TryField(rc, "nthComp", "System.Int32")) nth = r.Read<std::int32_t>(rec, fNth);
                out << "      rem[" << shown++ << "] path=\"" << PathSegsToStr(r, pArr) << "\" type=\"" << cType
                    << "\" nth=" << nth << "\n";
                if (shown >= 32) break;
            }
        }
        if (enArr && nEn > 0) {
            int shown = 0;
            for (auto* rec : r.Items(enArr, 64u)) {
                if (!rec) continue;
                auto* rc = r.ClassOf(rec);
                auto* pArr = r.TryField(rc, "componentPath", "@ref")
                                 ? r.Read<rt::Object*>(rec, r.TryField(rc, "componentPath", "@ref"))
                                 : nullptr;
                const auto cType = ReadStrField(r, rec, "componentType");
                std::int32_t nth = 0;
                bool isEn = false;
                if (auto* fNth = r.TryField(rc, "nthComp", "System.Int32")) nth = r.Read<std::int32_t>(rec, fNth);
                if (auto* fEn = r.TryField(rc, "isEnabled", "System.Boolean")) isEn = r.Read<bool>(rec, fEn);
                out << "      en[" << shown++ << "] path=\"" << PathSegsToStr(r, pArr) << "\" type=\"" << cType
                    << "\" nth=" << nth << " enabled=" << (isEn ? 1 : 0) << "\n";
                if (shown >= 32) break;
            }
        }
        if (chArr && nCh > 0) {
            int shown = 0;
            for (auto* rec : r.Items(chArr, 64u)) {
                if (!rec) continue;
                auto* rc = r.ClassOf(rec);
                auto* pArr = r.TryField(rc, "childPath", "@ref")
                                 ? r.Read<rt::Object*>(rec, r.TryField(rc, "childPath", "@ref"))
                                 : nullptr;
                bool isDest = false, isAct = false;
                if (auto* fD = r.TryField(rc, "isDestroy", "System.Boolean")) isDest = r.Read<bool>(rec, fD);
                if (auto* fA = r.TryField(rc, "isActive", "System.Boolean")) isAct = r.Read<bool>(rec, fA);
                out << "      child[" << shown++ << "] path=\"" << PathSegsToStr(r, pArr) << "\" destroy="
                    << (isDest ? 1 : 0) << " active=" << (isAct ? 1 : 0) << "\n";
                if (shown >= 32) break;
            }
        }
        if (addArr && nAdd > 0) {
            int shown = 0;
            for (auto* rec : r.Items(addArr, 64u)) {
                if (!rec) continue;
                auto* rc = r.ClassOf(rec);
                auto* pArr = r.TryField(rc, "nodePath", "@ref")
                                 ? r.Read<rt::Object*>(rec, r.TryField(rc, "nodePath", "@ref"))
                                 : nullptr;
                bool hA = false, hS = false, hC = false;
                if (auto* f = r.TryField(rc, "hasAnimator", "System.Boolean")) hA = r.Read<bool>(rec, f);
                if (auto* f = r.TryField(rc, "hasStoryAnimancerControl", "System.Boolean")) hS = r.Read<bool>(rec, f);
                if (auto* f = r.TryField(rc, "hasConfigAnimancerComponent", "System.Boolean")) {
                    hC = r.Read<bool>(rec, f);
                }
                out << "      add[" << shown++ << "] path=\"" << PathSegsToStr(r, pArr) << "\" anim=" << (hA ? 1 : 0)
                    << " storyCtrl=" << (hS ? 1 : 0) << " cfgAnim=" << (hC ? 1 : 0) << "\n";
                if (shown >= 32) break;
            }
        }
    } catch (...) {}
}

inline void DumpBiologyAvatar(rt::Runtime& r, rt::Object* bio, std::int32_t rootTrId, std::ostringstream& out,
                              const char* indent) noexcept {
    if (!IsAlive(r, bio)) return;
    try {
        auto* bioGo = CompGo(r, bio);
        const auto bioId = InstId(r, bio);
        const int bioEn = BehaviourEnabled(r, bio);
        std::string race;
        int isSync = -1, mcActive = -1;
        if (const auto* m = r.TryMethod(kBiologyAvatar, "get_raceType", "System.String")) {
            race = ReadStr(r, r.Invoke(m, bio));
        }
        if (const auto* m = r.TryMethod(kBiologyAvatar, "get_isSync", "System.Boolean")) {
            isSync = r.Value<bool>(r.Invoke(m, bio)) ? 1 : 0;
        }
        if (const auto* m = r.TryMethod(kBiologyAvatar, "get_magicaClothActive", "System.Boolean")) {
            mcActive = r.Value<bool>(r.Invoke(m, bio)) ? 1 : 0;
        }

        auto readModelFlags = [&](const char* getter) -> std::string {
            try {
                if (const auto* m = r.TryMethod(kBiologyAvatar, getter, "@ref")) {
                    if (auto* mdl = r.Invoke(m, bio)) {
                        int init = -1, en = -1;
                        if (auto* f = r.TryField(r.ClassOf(mdl), "<isInit>k__BackingField", "System.Boolean")) {
                            init = r.Read<bool>(mdl, f) ? 1 : 0;
                        }
                        if (auto* f = r.TryField(r.ClassOf(mdl), "<isEnable>k__BackingField", "System.Boolean")) {
                            en = r.Read<bool>(mdl, f) ? 1 : 0;
                        }
                        return std::to_string(init) + "/" + std::to_string(en);
                    }
                }
            } catch (...) {}
            return "null";
        };

        out << indent << "BioAvatar id=" << bioId << " path=\"" << RelPath(r, CompTransform(r, bio), rootTrId)
            << "\" goAct=" << GoActiveStr(r, bioGo) << " en=" << bioEn << " race=\"" << race << "\" sync=" << isSync
            << " mcActive=" << mcActive << " partMdl=" << readModelFlags("get_partModel")
            << " mc2Mdl=" << readModelFlags("get_magicaCloth2Model") << "\n";

        rt::Object* dataObj{};
        if (auto* fData = r.TryField(kBiologyAvatar, "data", "@ref")) {
            dataObj = r.Read<rt::Object*>(bio, fData);
        }
        if (dataObj) {
            auto* dCls = r.ClassOf(dataObj);
            // LOD
            try {
                if (auto* fLod = r.TryField(dCls, "lod", "@ref")) {
                    if (auto* lod = r.Read<rt::Object*>(dataObj, fLod)) {
                        std::int32_t th = -1;
                        int lk = -1;
                        if (auto* f = r.TryField(r.ClassOf(lod), "theoryLodLv", "@enum32")) {
                            th = r.Read<std::int32_t>(lod, f);
                        }
                        if (auto* f = r.TryField(r.ClassOf(lod), "lockLod", "System.Boolean")) {
                            lk = r.Read<bool>(lod, f) ? 1 : 0;
                        }
                        out << indent << "  lod: theory=" << th << " lock=" << lk << "\n";
                    }
                }
            } catch (...) {}

            // Parts summary
            try {
                if (auto* fPart = r.TryField(dCls, "part", "@ref")) {
                    if (auto* partData = r.Read<rt::Object*>(dataObj, fPart)) {
                        int allLoaded = -1, allExists = -1;
                        if (const auto* m = r.TryMethod(r.ClassOf(partData), "IsAllLoaded", "System.Boolean")) {
                            allLoaded = r.Value<bool>(r.Invoke(m, partData)) ? 1 : 0;
                        }
                        if (const auto* m = r.TryMethod(r.ClassOf(partData), "IsAllExistsLod", "System.Boolean")) {
                            allExists = r.Value<bool>(r.Invoke(m, partData)) ? 1 : 0;
                        }
                        out << indent << "  partData: allLoaded=" << allLoaded << " allExistsLod=" << allExists << "\n";
                    }
                }
            } catch (...) {}

            // MagicaCloth2SerializeData
            try {
                if (auto* fMc2 = r.TryField(dCls, "magicaCloth2", "@ref")) {
                    if (auto* mc2 = r.Read<rt::Object*>(dataObj, fMc2)) {
                        auto* mCls = r.ClassOf(mc2);
                        int isAct = -1, isAsm = -1;
                        float bw = -1.0f;
                        std::int32_t pendingAsm = -1;
                        if (auto* f = r.TryField(mCls, "isActive", "System.Boolean")) {
                            isAct = r.Read<bool>(mc2, f) ? 1 : 0;
                        }
                        if (const auto* m = r.TryMethod(mCls, "get_IsAssembling", "System.Boolean")) {
                            isAsm = r.Value<bool>(r.Invoke(m, mc2)) ? 1 : 0;
                        }
                        if (const auto* m = r.TryMethod(mCls, "get_blendWeight", "System.Single")) {
                            bw = r.Value<float>(r.Invoke(m, mc2));
                        }
                        if (auto* f = r.TryField(mCls, "m_pendingAssembleCount", "System.Int32")) {
                            pendingAsm = r.Read<std::int32_t>(mc2, f);
                        }
                        auto* colMap = r.TryField(mCls, "colliderMap", "@ref")
                                           ? r.Read<rt::Object*>(mc2, r.TryField(mCls, "colliderMap", "@ref"))
                                           : nullptr;
                        auto* clothMap = r.TryField(mCls, "clothMap", "@ref")
                                             ? r.Read<rt::Object*>(mc2, r.TryField(mCls, "clothMap", "@ref"))
                                             : nullptr;
                        auto* partMap = r.TryField(mCls, "clothPartMap", "@ref")
                                            ? r.Read<rt::Object*>(mc2, r.TryField(mCls, "clothPartMap", "@ref"))
                                            : nullptr;
                        const auto colItems = HashListItems(r, colMap, 128u);
                        const auto clothItems = HashListItems(r, clothMap, 128u);
                        const auto partItems = HashListItems(r, partMap, 64u);
                        out << indent << "  mc2Data: isActive=" << isAct << " assembling=" << isAsm
                            << " pending=" << pendingAsm << " bw=" << FmtFloat(bw)
                            << " parts=" << partItems.size() << " cloths=" << clothItems.size()
                            << " colliders=" << colItems.size() << "\n";

                        for (auto* mp : partItems) {
                            if (!mp) continue;
                            try {
                                const auto pName = ReadStrField(r, mp, "partName");
                                int valid = -1;
                                if (const auto* m = r.TryMethod(kMc2Part, "get_isValid", "System.Boolean")) {
                                    valid = r.Value<bool>(r.Invoke(m, mp)) ? 1 : 0;
                                }
                                std::int32_t appLod = -1;
                                if (auto* f = r.TryField(kMc2Part, "m_appliedLodLv", "@enum32")) {
                                    appLod = r.Read<std::int32_t>(mp, f);
                                }
                                std::string assetName = "<null>";
                                std::int32_t compCnt = -1;
                                if (auto* fA = r.TryField(kMc2Part, "magicaCloth2Asset", kMc2Asset)) {
                                    if (auto* asset = r.Read<rt::Object*>(mp, fA); IsAlive(r, asset)) {
                                        assetName = ObjName(r, asset);
                                        if (auto* fC = r.TryField(kMc2Asset, "magicaCloth2ComponentDatas", "@ref")) {
                                            compCnt = CollectionCount(r, r.Read<rt::Object*>(asset, fC));
                                        }
                                    }
                                }
                                out << indent << "    mc2Part: name=\"" << pName << "\" valid=" << valid
                                    << " appliedLod=" << appLod << " asset=\"" << assetName
                                    << "\" compDatas=" << compCnt << "\n";
                            } catch (...) {}
                        }
                        for (auto* md : clothItems) {
                            if (!md) continue;
                            try {
                                std::int32_t hash = 0;
                                float defW = -1.0f;
                                rt::Object* comp{};
                                if (auto* f = r.TryField(kMc2Data, "nameHash", "System.Int32")) {
                                    hash = r.Read<std::int32_t>(md, f);
                                }
                                if (auto* f = r.TryField(kMc2Data, "defBlendWeight", "System.Single")) {
                                    defW = r.Read<float>(md, f);
                                }
                                if (auto* f = r.TryField(kMc2Data, "component", kMagicaCloth2)) {
                                    comp = r.Read<rt::Object*>(md, f);
                                }
                                out << indent << "    mc2Item: hash=" << hash << " defW=" << FmtFloat(defW)
                                    << " comp=\"" << ObjName(r, comp) << "\" en=" << BehaviourEnabled(r, comp) << "\n";
                            } catch (...) {}
                        }
                    }
                }
            } catch (...) {}

            // Legacy MagicaClothSerializeData
            try {
                if (auto* fMc1 = r.TryField(dCls, "magicaCloth", "@ref")) {
                    if (auto* mc1 = r.Read<rt::Object*>(dataObj, fMc1)) {
                        auto* mCls = r.ClassOf(mc1);
                        int isAct = -1;
                        float bw = -1.0f;
                        if (auto* f = r.TryField(mCls, "isActive", "System.Boolean")) {
                            isAct = r.Read<bool>(mc1, f) ? 1 : 0;
                        }
                        if (const auto* m = r.TryMethod(mCls, "get_blendWeight", "System.Single")) {
                            bw = r.Value<float>(r.Invoke(m, mc1));
                        }
                        auto* cm = r.TryField(mCls, "clothMap", "@ref")
                                       ? r.Read<rt::Object*>(mc1, r.TryField(mCls, "clothMap", "@ref"))
                                       : nullptr;
                        const auto cnt = HashListItems(r, cm, 64u).size();
                        if (cnt > 0 || isAct == 1) {
                            out << indent << "  mc1Data: isActive=" << isAct << " bw=" << FmtFloat(bw)
                                << " cloths=" << cnt << "\n";
                        }
                    }
                }
            } catch (...) {}
        }

        // AvatarParts via GetListPart()
        try {
            if (const auto* getParts = r.TryMethod(kBiologyAvatar, "GetListPart", "@ref")) {
                if (auto* list = r.Invoke(getParts, bio)) {
                    for (auto* ap : r.Items(list, 64u)) {
                        if (!ap) continue;
                        try {
                            std::int32_t pType = -1, thLod = -1, prLod = -1, usedR = -1;
                            int loaded = -1, loading = -1;
                            const auto pName = ReadStrField(r, ap, "partName");
                            if (auto* f = r.TryField(kAvatarPart, "partType", "@enum32")) {
                                pType = r.Read<std::int32_t>(ap, f);
                            }
                            if (const auto* m = r.TryMethod(kAvatarPart, "get_theoryLodLv", "@enum32")) {
                                thLod = r.Value<std::int32_t>(r.Invoke(m, ap));
                            }
                            if (const auto* m = r.TryMethod(kAvatarPart, "get_practicalLodLv", "@enum32")) {
                                prLod = r.Value<std::int32_t>(r.Invoke(m, ap));
                            }
                            if (const auto* m = r.TryMethod(kAvatarPart, "get_isLoaded", "System.Boolean")) {
                                loaded = r.Value<bool>(r.Invoke(m, ap)) ? 1 : 0;
                            }
                            if (const auto* m = r.TryMethod(kAvatarPart, "get_isLoading", "System.Boolean")) {
                                loading = r.Value<bool>(r.Invoke(m, ap)) ? 1 : 0;
                            }
                            if (const auto* m = r.TryMethod(kAvatarPart, "get_rendererUsedCount", "System.Int32")) {
                                usedR = r.Value<std::int32_t>(r.Invoke(m, ap));
                            }
                            out << indent << "  part: type=" << pType << " name=\"" << pName << "\" lod=" << thLod
                                << "/" << prLod << " loaded=" << loaded << " loading=" << loading
                                << " usedR=" << usedR;
                            if (auto* fR = r.TryField(kAvatarPart, "renderers", "@ref")) {
                                if (auto* rList = r.Read<rt::Object*>(ap, fR)) {
                                    out << " [";
                                    bool first = true;
                                    for (auto* rd : r.Items(rList, 16u)) {
                                        if (!rd) continue;
                                        if (!first) out << ", ";
                                        first = false;
                                        const auto rName = ReadStrField(r, rd, "name");
                                        int rdEn = -1;
                                        if (const auto* m = r.TryMethod(kRendererData, "get_enabled", "System.Boolean")) {
                                            rdEn = r.Value<bool>(r.Invoke(m, rd)) ? 1 : 0;
                                        }
                                        rt::Object* smr{};
                                        if (auto* fSmr = r.TryField(kRendererData, "renderer", kUnitySmr)) {
                                            smr = r.Read<rt::Object*>(rd, fSmr);
                                        }
                                        std::string meshName = "<null>";
                                        if (IsAlive(r, smr)) {
                                            if (const auto* mM = r.TryMethod(kUnitySmr, "get_sharedMesh", kUnityMesh)) {
                                                meshName = ObjName(r, r.Invoke(mM, smr));
                                            }
                                        }
                                        out << rName << "(en=" << rdEn << ",smr=" << ObjName(r, smr)
                                            << ",rEn=" << RendererEnabled(r, smr) << ",mesh=" << meshName << ")";
                                    }
                                    out << "]";
                                }
                            }
                            out << "\n";
                        } catch (...) {}
                    }
                }
            }
        } catch (...) {}

        // BoneData vs live Transform diff for Hair & Cloth parts
        DumpBoneDiffs(r, bio, out, indent);

        // headRoot direct children (to detect hair bone duplication / displacement)
        try {
            if (const auto* getHead = r.TryMethod(kBiologyAvatar, "get_headRoot", kUnityTransform)) {
                if (auto* headTr = r.Invoke(getHead, bio); IsAlive(r, headTr)) {
                    const auto* mCount = r.TryMethod(kUnityTransform, "get_childCount", "System.Int32");
                    const auto* mGet = r.TryMethod(kUnityTransform, "GetChild", kUnityTransform, {"System.Int32"});
                    const auto* mPos = r.TryMethod(kUnityTransform, "get_localPosition", "UnityEngine.Vector3");
                    const auto* mRot = r.TryMethod(kUnityTransform, "get_localEulerAngles", "UnityEngine.Vector3");
                    if (mCount && mGet) {
                        const auto n = r.Value<std::int32_t>(r.Invoke(mCount, headTr));
                        out << indent << "  headRoot=\"" << ObjName(r, headTr) << "\" children=" << n << "\n";
                        const int cap = n < 32 ? n : 32;
                        for (int i = 0; i < cap; ++i) {
                            auto idx = i;
                            if (auto* ch = r.Invoke(mGet, headTr, {&idx}); IsAlive(r, ch)) {
                                const auto chCnt = r.Value<std::int32_t>(r.Invoke(mCount, ch));
                                const auto posStr = mPos ? ReadVec3Str(r, r.Invoke(mPos, ch)) : "(?)";
                                const auto rotStr = mRot ? ReadVec3Str(r, r.Invoke(mRot, ch)) : "(?)";
                                out << indent << "    hb[" << i << "] \"" << ObjName(r, ch)
                                    << "\" act=" << GoActiveStr(r, CompGo(r, ch)) << " pos=" << posStr
                                    << " rot=" << rotStr << " ch=" << chCnt << "\n";
                            }
                        }
                    }
                }
            }
        } catch (...) {}
    } catch (...) {}
}

inline void DumpHierarchyComponents(rt::Runtime& r, const std::vector<rt::Object*>& roots, std::int32_t rootTrId,
                                    std::ostringstream& out, const char* indent) noexcept {
    // 1. SkinnedMeshRenderers
    try {
        std::unordered_set<std::int32_t> seen;
        std::vector<rt::Object*> smrs;
        for (auto* go : roots) {
            for (auto* c : GetCompsInChildren(r, go, kUnitySmr, 128u)) {
                const auto id = InstId(r, c);
                if (id != 0 && seen.insert(id).second) smrs.push_back(c);
            }
        }
        out << indent << "SkinnedMeshRenderers (" << smrs.size() << "):\n";
        const auto* mMesh = r.TryMethod(kUnitySmr, "get_sharedMesh", kUnityMesh);
        const auto* mVerts = r.TryMethod(kUnityMesh, "get_vertexCount", "System.Int32");
        const auto* mBones = r.TryMethod(kUnitySmr, "get_bones", "UnityEngine.Transform[]");
        const auto* mRootB = r.TryMethod(kUnitySmr, "get_rootBone", kUnityTransform);
        const auto* mMats = r.TryMethod(kUnityRenderer, "get_sharedMaterials", "UnityEngine.Material[]");
        const auto* mShader = r.TryMethod(kUnityMaterial, "get_shader", "UnityEngine.Shader");

        int shown = 0;
        for (auto* smr : smrs) {
            if (shown >= 48) {
                out << indent << "  ... +" << (smrs.size() - static_cast<std::size_t>(shown)) << " more\n";
                break;
            }
            ++shown;
            try {
                auto* go = CompGo(r, smr);
                auto* mesh = mMesh ? r.Invoke(mMesh, smr) : nullptr;
                int verts = (IsAlive(r, mesh) && mVerts) ? r.Value<std::int32_t>(r.Invoke(mVerts, mesh)) : -1;
                int boneCnt = -1;
                int nullBones = 0;
                if (mBones) {
                    if (auto* bArr = r.Invoke(mBones, smr)) {
                        boneCnt = CollectionCount(r, bArr);
                        if (boneCnt > 0 && boneCnt <= 512) {
                            for (auto* bObj : r.Items(bArr, 512u)) {
                                if (!IsAlive(r, bObj)) ++nullBones;
                            }
                        }
                    }
                }
                auto* rootB = mRootB ? r.Invoke(mRootB, smr) : nullptr;
                int matCnt = -1;
                std::string shader0 = "<none>";
                if (mMats) {
                    if (auto* mats = r.Invoke(mMats, smr)) {
                        matCnt = CollectionCount(r, mats);
                        if (matCnt > 0) {
                            auto* mat0 = r.ArrayGet(mats, 0u);
                            if (IsAlive(r, mat0) && mShader) {
                                shader0 = ObjName(r, r.Invoke(mShader, mat0));
                            }
                        }
                    }
                }
                out << indent << "  SMR path=\"" << RelPath(r, CompTransform(r, smr), rootTrId)
                    << "\" act=" << GoActiveStr(r, go) << " en=" << RendererEnabled(r, smr) << " mesh=\""
                    << ObjName(r, mesh) << "\"(v=" << verts << ") bones=" << boneCnt;
                if (nullBones > 0) out << "(null=" << nullBones << ")";
                out << " rootB=\"" << ObjName(r, rootB) << "\" mats=" << matCnt << " sh0=\"" << shader0 << "\"\n";
            } catch (...) {}
        }
    } catch (...) {}

    // 2. MeshRenderers summary (active only)
    try {
        std::unordered_set<std::int32_t> seen;
        std::vector<rt::Object*> mrs;
        for (auto* go : roots) {
            for (auto* c : GetCompsInChildren(r, go, kUnityMr, 64u)) {
                const auto id = InstId(r, c);
                if (id != 0 && seen.insert(id).second) mrs.push_back(c);
            }
        }
        if (!mrs.empty()) {
            out << indent << "MeshRenderers (" << mrs.size() << "):";
            int shown = 0;
            for (auto* mr : mrs) {
                if (shown >= 12) break;
                out << " \"" << RelPath(r, CompTransform(r, mr), rootTrId) << "\"(act="
                    << GoActiveStr(r, CompGo(r, mr)) << ",en=" << RendererEnabled(r, mr) << ")";
                ++shown;
            }
            out << "\n";
        }
    } catch (...) {}

    // 3. MagicaCloth2.MagicaCloth components
    try {
        std::unordered_set<std::int32_t> seen;
        std::vector<rt::Object*> mcs;
        for (auto* go : roots) {
            for (auto* c : GetCompsInChildren(r, go, kMagicaCloth2, 64u)) {
                const auto id = InstId(r, c);
                if (id != 0 && seen.insert(id).second) mcs.push_back(c);
            }
        }
        std::unordered_set<std::int32_t> seenLegacy;
        for (auto* go : roots) {
            for (auto* c : GetCompsInChildren(r, go, kLegacyBaseCloth, 64u)) {
                const auto id = InstId(r, c);
                if (id != 0) seenLegacy.insert(id);
            }
        }
        out << indent << "MagicaCloth2 (" << mcs.size() << ", legacyBaseCloth=" << seenLegacy.size() << "):\n";

        const auto* mIsValid = r.TryMethod(kMagicaCloth2, "IsValid", "System.Boolean");
        const auto* mGetSer = r.TryMethod(kMagicaCloth2, "get_SerializeData", "@ref");
        const auto* mGetProc = r.TryMethod(kMagicaCloth2, "get_Process", "@ref");
        const auto* mResStr = r.TryMethod(kMc2ResultCode, "GetResultString", "System.String");
        const auto* mWarnStr = r.TryMethod(kMc2ResultCode, "GetWarningString", "System.String");

        int shown = 0;
        for (auto* mc : mcs) {
            if (shown >= 32) {
                out << indent << "  ... +" << (mcs.size() - static_cast<std::size_t>(shown)) << " more\n";
                break;
            }
            ++shown;
            try {
                auto* go = CompGo(r, mc);
                std::int32_t mcType = -1;
                float bwProp = -1.0f, poseProp = -1.0f, gravProp = -1.0f;
                int valid = mIsValid ? (r.Value<bool>(r.Invoke(mIsValid, mc)) ? 1 : 0) : -1;
                if (auto* f = r.TryField(kMagicaCloth2, "magicClothType", "@enum32")) {
                    mcType = r.Read<std::int32_t>(mc, f);
                }
                if (auto* f = r.TryField(kMagicaCloth2, "blendWeightProperty", "System.Single")) {
                    bwProp = r.Read<float>(mc, f);
                }
                if (auto* f = r.TryField(kMagicaCloth2, "animationPoseRatioProperty", "System.Single")) {
                    poseProp = r.Read<float>(mc, f);
                }
                if (auto* f = r.TryField(kMagicaCloth2, "gravityProperty", "System.Single")) {
                    gravProp = r.Read<float>(mc, f);
                }

                out << indent << "  MC2 path=\"" << RelPath(r, CompTransform(r, mc), rootTrId)
                    << "\" act=" << GoActiveStr(r, go) << " en=" << BehaviourEnabled(r, mc)
                    << " type=" << mcType << " valid=" << valid << " bwP=" << FmtFloat(bwProp)
                    << " poseP=" << FmtFloat(poseProp) << " gravP=" << FmtFloat(gravProp);

                if (mGetSer) {
                    if (auto* sd = r.Invoke(mGetSer, mc)) {
                        auto* sc = r.ClassOf(sd);
                        std::int32_t cType = -1, sCull = -1, nSrcR = -1, nRootB = -1;
                        float sBw = -1.0f;
                        if (auto* f = r.TryField(sc, "clothType", "@enum32")) cType = r.Read<std::int32_t>(sd, f);
                        if (auto* f = r.TryField(sc, "blendWeight", "System.Single")) sBw = r.Read<float>(sd, f);
                        if (auto* f = r.TryField(sc, "sourceRenderers", "@ref")) {
                            nSrcR = CollectionCount(r, r.Read<rt::Object*>(sd, f));
                        }
                        if (auto* f = r.TryField(sc, "rootBones", "@ref")) {
                            nRootB = CollectionCount(r, r.Read<rt::Object*>(sd, f));
                        }
                        if (auto* f = r.TryField(sc, "cullingSettings", "@ref")) {
                            if (auto* cs = r.Read<rt::Object*>(sd, f)) {
                                if (auto* fc = r.TryField(r.ClassOf(cs), "cameraCullingMode", "@enum32")) {
                                    sCull = r.Read<std::int32_t>(cs, fc);
                                }
                            }
                        }
                        out << " | ser(cType=" << cType << ",bw=" << FmtFloat(sBw) << ",srcR=" << nSrcR
                            << ",rootB=" << nRootB << ",cull=" << sCull << ")";
                    }
                }

                if (mGetProc) {
                    if (auto* proc = r.Invoke(mGetProc, mc)) {
                        auto* pc = r.ClassOf(proc);
                        std::uint32_t sfVal = 0u;
                        bool hasSf = false;
                        if (const auto* mSf = r.TryMethod(pc, "GetStateFlag", "Unity.Collections.BitField32")) {
                            if (auto* sfBox = r.Invoke(mSf, proc)) {
                                std::memcpy(&sfVal, r.Payload(sfBox, sizeof(std::uint32_t)), sizeof(std::uint32_t));
                                hasSf = true;
                            }
                        }
                        int isBuild = -1, teamId = -99, oldInvis = -1, pCull = -1, rHandles = -1;
                        std::string resStr = "?", warnStr = "?", initResStr = "?";
                        std::string interAnim = "<null>", cullAnim = "<null>";
                        if (auto* f = r.TryField(pc, "isBuild", "System.Boolean")) {
                            isBuild = r.Read<bool>(proc, f) ? 1 : 0;
                        }
                        if (const auto* mT = r.TryMethod(pc, "get_TeamId", "System.Int32")) {
                            teamId = r.Value<std::int32_t>(r.Invoke(mT, proc));
                        }
                        if (const auto* mR = r.TryMethod(pc, "get_Result", kMc2ResultCode)) {
                            if (auto* rcBox = r.Invoke(mR, proc)) {
                                if (mResStr) resStr = ReadStr(r, r.Invoke(mResStr, rcBox));
                                if (mWarnStr) warnStr = ReadStr(r, r.Invoke(mWarnStr, rcBox));
                            }
                        }
                        if (const auto* mIR = r.TryMethod(pc, "get_InitDataResult", kMc2ResultCode)) {
                            if (auto* rcBox = r.Invoke(mIR, proc)) {
                                if (mResStr) initResStr = ReadStr(r, r.Invoke(mResStr, rcBox));
                            }
                        }
                        if (auto* f = r.TryField(pc, "interlockingAnimator", kUnityAnimator)) {
                            interAnim = ObjName(r, r.Read<rt::Object*>(proc, f));
                        }
                        if (auto* f = r.TryField(pc, "cameraCullingAnimator", kUnityAnimator)) {
                            cullAnim = ObjName(r, r.Read<rt::Object*>(proc, f));
                        }
                        if (auto* f = r.TryField(pc, "cameraCullingMode", "@enum32")) {
                            pCull = r.Read<std::int32_t>(proc, f);
                        }
                        if (auto* f = r.TryField(pc, "cameraCullingOldInvisible", "System.Boolean")) {
                            oldInvis = r.Read<bool>(proc, f) ? 1 : 0;
                        }
                        if (auto* f = r.TryField(pc, "renderHandleList", "@ref")) {
                            rHandles = CollectionCount(r, r.Read<rt::Object*>(proc, f));
                        }
                        out << " | proc(sf=";
                        if (hasSf) {
                            out << "0x" << std::hex << sfVal << std::dec;
                        } else {
                            out << "?";
                        }
                        out << ",build=" << isBuild << ",team=" << teamId << ",res=\"" << resStr << "\",warn=\""
                            << warnStr << "\",init=\"" << initResStr << "\",interA=\"" << interAnim
                            << "\",cullA=\"" << cullAnim << "\",cullM=" << pCull << ",invis=" << oldInvis
                            << ",rh=" << rHandles << ")";
                    }
                }
                out << "\n";
            } catch (...) {
                out << "\n";
            }
        }
    } catch (...) {}

    // 4. Animators & PlayableAnimators
    try {
        std::unordered_set<std::int32_t> seenA;
        const auto* mCull = r.TryMethod(kUnityAnimator, "get_cullingMode", "@enum32");
        const auto* mAv = r.TryMethod(kUnityAnimator, "get_avatar", "@ref");
        const auto* mCtrl = r.TryMethod(kUnityAnimator, "get_runtimeAnimatorController", "@ref");
        for (auto* go : roots) {
            for (auto* a : GetCompsInChildren(r, go, kUnityAnimator, 32u)) {
                const auto id = InstId(r, a);
                if (id == 0 || !seenA.insert(id).second) continue;
                const auto cull = mCull ? r.Value<std::int32_t>(r.Invoke(mCull, a)) : -1;
                const auto avName = mAv ? ObjName(r, r.Invoke(mAv, a)) : "?";
                const auto ctrlName = mCtrl ? ObjName(r, r.Invoke(mCtrl, a)) : "?";
                out << indent << "Animator path=\"" << RelPath(r, CompTransform(r, a), rootTrId)
                    << "\" act=" << GoActiveStr(r, CompGo(r, a)) << " en=" << BehaviourEnabled(r, a)
                    << " cull=" << cull << " av=\"" << avName << "\" ctrl=\"" << ctrlName << "\"\n";
            }
        }
    } catch (...) {}

    try {
        std::unordered_set<std::int32_t> seenP;
        const auto* mCull = r.TryMethod(kPlayableAnimator, "get_cullingMode", "@enum32");
        auto* fInit = r.TryField(kPlayableAnimator, "isInitAnimator", "System.Boolean");
        for (auto* go : roots) {
            for (auto* pa : GetCompsInChildren(r, go, kPlayableAnimator, 32u)) {
                const auto id = InstId(r, pa);
                if (id == 0 || !seenP.insert(id).second) continue;
                const auto cull = mCull ? r.Value<std::int32_t>(r.Invoke(mCull, pa)) : -1;
                const int init = fInit ? (r.Read<bool>(pa, fInit) ? 1 : 0) : -1;
                out << indent << "PlayableAnimator path=\"" << RelPath(r, CompTransform(r, pa), rootTrId)
                    << "\" act=" << GoActiveStr(r, CompGo(r, pa)) << " en=" << BehaviourEnabled(r, pa)
                    << " init=" << init << " cull=" << cull << "\n";
            }
        }
    } catch (...) {}
}

} // namespace diag_detail

// Runs strictly on the Game thread inside a valid with_runtime_v2 scope.
inline std::string BuildStoryDiagnosticsReport(rt::Runtime& r, const HeroSkinRegistry& registry,
                                               std::string_view version) noexcept {
    using namespace diag_detail;
    std::ostringstream out;
    try {
        out << "=== StoryOutfitSync Diagnostics v" << version << " ===\n";

        rt::Object* storyMgr{};
        rt::Object* storyCtrl{};
        rt::Object* storySection{};
        rt::Object* storyRoot{};
        rt::Object* bplusTimeline{};
        rt::Object* dormMgr{};
        rt::Object* dormRoot{};

        // [Meta]
        try {
            if (const auto* m = r.TryMethod(kWorld, "get_StoryMgr", kStoryMgr, {}, true)) storyMgr = r.Invoke(m);
            if (const auto* m = r.TryMethod(kWorld, "get_DormProcessMgr", kDormMgr, {}, true)) dormMgr = r.Invoke(m);

            int storyPlaying = -1, isNpcDialog = -1, storyId = 0, storyType = -1, curState = -1;
            int dormPlaying = -1, globalMc = -1;
            if (storyMgr) {
                if (const auto* m = r.TryMethod(kStoryMgr, "get_IsPlaying", "System.Boolean")) {
                    storyPlaying = r.Value<bool>(r.Invoke(m, storyMgr)) ? 1 : 0;
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_storyId", "System.Int32")) {
                    storyId = r.Value<std::int32_t>(r.Invoke(m, storyMgr));
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_storyType", "@enum32")) {
                    storyType = r.Value<std::int32_t>(r.Invoke(m, storyMgr));
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_IsNpcDialog", "System.Boolean")) {
                    isNpcDialog = r.Value<bool>(r.Invoke(m, storyMgr)) ? 1 : 0;
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_CurrentState", "@enum32")) {
                    curState = r.Value<std::int32_t>(r.Invoke(m, storyMgr));
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_controller", kStoryCtrl)) {
                    storyCtrl = r.Invoke(m, storyMgr);
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_Section", kStorySection)) {
                    storySection = r.Invoke(m, storyMgr);
                }
                if (const auto* m = r.TryMethod(kStoryMgr, "get_StoryRoot", kUnityGameObject)) {
                    storyRoot = r.Invoke(m, storyMgr);
                }
            }
            if (dormMgr) {
                if (const auto* m = r.TryMethod(kDormMgr, "get_IsPlaying", "System.Boolean")) {
                    dormPlaying = r.Value<bool>(r.Invoke(m, dormMgr)) ? 1 : 0;
                }
                if (const auto* m = r.TryMethod(kDormMgr, "get_DormProcessRoot", kUnityGameObject)) {
                    dormRoot = r.Invoke(m, dormMgr);
                }
            }
            if (const auto* m = r.TryMethod(kModelMgr, "get_EnableMagicCloth", "System.Boolean", {}, true)) {
                globalMc = r.Value<bool>(r.Invoke(m)) ? 1 : 0;
            }
            out << "[Meta] storyPlaying=" << storyPlaying << " storyId=" << storyId << " storyType=" << storyType
                << " npcDialog=" << isNpcDialog << " state=" << curState << " hasCtrl=" << (storyCtrl ? 1 : 0)
                << " hasSec=" << (IsAlive(r, storySection) ? 1 : 0)
                << " hasRoot=" << (IsAlive(r, storyRoot) ? 1 : 0) << " dormPlaying=" << dormPlaying
                << " modelMgrMC=" << globalMc << "\n";
        } catch (...) {}

        // [HeroSkinRegistry] & [HookTrace]
        out << registry.FormatRegistryDiagnostics();

        // [ResStream]
        if (IsAlive(r, storySection)) {
            try {
                std::int32_t secType = -1;
                int isPreset = -1, isAuto = -1;
                if (auto* f = r.TryField(kStorySection, "StoryType", "@enum32")) {
                    secType = r.Read<std::int32_t>(storySection, f);
                }
                if (const auto* m = r.TryMethod(kStorySection, "get_isPresetStory", "System.Boolean")) {
                    isPreset = r.Value<bool>(r.Invoke(m, storySection)) ? 1 : 0;
                }
                if (const auto* m = r.TryMethod(kStorySection, "get_isAutoGenerateStory", "System.Boolean")) {
                    isAuto = r.Value<bool>(r.Invoke(m, storySection)) ? 1 : 0;
                }
                if (auto* f = r.TryField(kStorySection, "m_BPlusTimeline", kUnityGameObject)) {
                    bplusTimeline = r.Read<rt::Object*>(storySection, f);
                }
                rt::Object* resStream{};
                if (auto* f = r.TryField(kStorySection, "ResStream", kStoryResCtrl)) {
                    resStream = r.Read<rt::Object*>(storySection, f);
                }
                out << "[StorySection] name=\"" << ObjName(r, storySection) << "\" type=" << secType
                    << " preset=" << isPreset << " autoGen=" << isAuto
                    << " bplus=\"" << ObjName(r, bplusTimeline) << "\" hasResStream=" << (resStream ? 1 : 0) << "\n";

                try {
                    if (auto* fRep = r.TryField(kStorySection, "storyReplacedObjs", "@ref")) {
                        if (auto* dict = r.Read<rt::Object*>(storySection, fRep)) {
                            const auto repCnt = CollectionCount(r, dict);
                            if (repCnt > 0) {
                                out << "[StoryReplacedObjs] count=" << repCnt << "\n";
                                if (const auto* getVals = r.TryMethod(r.ClassOf(dict), "get_Values", "@ref")) {
                                    if (auto* vals = r.Invoke(getVals, dict)) {
                                        int ri = 0;
                                        for (auto* rec : r.Items(vals, 32u)) {
                                            if (!rec) continue;
                                            auto* rc = r.ClassOf(rec);
                                            std::int32_t rType = -1, rLod = -1;
                                            int bioChg = -1, bioDone = -1;
                                            rt::Object* go{};
                                            if (auto* f = r.TryField(rc, "replaceType", "@enum32")) {
                                                rType = r.Read<std::int32_t>(rec, f);
                                            }
                                            if (auto* f = r.TryField(rc, "gameObject", kUnityGameObject)) {
                                                go = r.Read<rt::Object*>(rec, f);
                                            }
                                            if (auto* f = r.TryField(rc, "biologyDataChanged", "System.Boolean")) {
                                                bioChg = r.Read<bool>(rec, f) ? 1 : 0;
                                            }
                                            if (auto* f = r.TryField(rc, "biologySetupDone", "System.Boolean")) {
                                                bioDone = r.Read<bool>(rec, f) ? 1 : 0;
                                            }
                                            if (auto* f = r.TryField(rc, "biologyDataTheoryLodLv", "@enum32")) {
                                                rLod = r.Read<std::int32_t>(rec, f);
                                            }
                                            out << "  Rep[" << ri++ << "] type=" << rType << " go=\"" << ObjName(r, go)
                                                << "\" alive=\"" << ReadStrField(r, rec, "aliveEntityName")
                                                << "\" bindBio=\"" << ReadStrField(r, rec, "bindBiologyName")
                                                << "\" bioChg=" << bioChg << " bioDone=" << bioDone
                                                << " lod=" << rLod << "\n";
                                        }
                                    }
                                }
                            }
                        }
                    }
                } catch (...) {}

                if (resStream) {
                    if (const auto* getUnits = r.TryMethod(kStoryResCtrl, "get_Units", "@ref")) {
                        if (auto* units = r.Invoke(getUnits, resStream)) {
                            const auto items = r.Items(units, 256u);
                            auto* charUnitCls = r.TryClass(kCharResUnit);
                            auto* charEntryCls = r.TryClass(kCharResEntry);
                            out << "[ResStream] totalUnits=" << items.size() << "\n";
                            int charIdx = 0;
                            for (auto* u : items) {
                                if (!u) continue;
                                try {
                                    const bool isCharUnit = charUnitCls && r.Is(u, charUnitCls);
                                    auto* fEntry = r.TryField(kStoryResUnit, "entry", kStoryResEntry);
                                    auto* entry = fEntry ? r.Read<rt::Object*>(u, fEntry) : nullptr;
                                    const auto src = entry ? ReadStrField(r, entry, "sourcePath") : std::string{};
                                    const auto real = ReadStrField(r, u, "realPath");
                                    const bool looksChar = isCharUnit || src.find("Character") != std::string::npos ||
                                                           real.find("Character") != std::string::npos;
                                    if (!looksChar) continue;

                                    std::int32_t uState = -1, bindTot = -1, bindApp = -1;
                                    int mounted = -1, underBP = -1, isMain = -1;
                                    std::int64_t uid = 0;
                                    if (auto* f = r.TryField(kStoryResUnit, "state", "@enum32")) {
                                        uState = r.Read<std::int32_t>(u, f);
                                    }
                                    if (auto* f = r.TryField(kStoryResUnit, "isMountedEver", "System.Boolean")) {
                                        mounted = r.Read<bool>(u, f) ? 1 : 0;
                                    }
                                    if (const auto* m = r.TryMethod(kStoryResUnit, "get_BindingTotal", "System.Int32")) {
                                        bindTot = r.Value<std::int32_t>(r.Invoke(m, u));
                                    }
                                    if (const auto* m = r.TryMethod(kStoryResUnit, "get_BindingApplied", "System.Int32")) {
                                        bindApp = r.Value<std::int32_t>(r.Invoke(m, u));
                                    }
                                    rt::Object* inst{};
                                    if (auto* f = r.TryField(kStoryResUnit, "m_Instance", kUnityGameObject)) {
                                        inst = r.Read<rt::Object*>(u, f);
                                    }
                                    if (entry) {
                                        if (auto* f = r.TryField(kStoryResEntry, "uid", "System.Int64")) {
                                            uid = r.Read<std::int64_t>(entry, f);
                                        }
                                        if (auto* f = r.TryField(kStoryResEntry, "isUnderBPlus", "System.Boolean")) {
                                            underBP = r.Read<bool>(entry, f) ? 1 : 0;
                                        }
                                        if (charEntryCls && r.Is(entry, charEntryCls)) {
                                            if (auto* f = r.TryField(charEntryCls, "isMainPlayer", "System.Boolean")) {
                                                isMain = r.Read<bool>(entry, f) ? 1 : 0;
                                            }
                                        }
                                    }
                                    std::string avInfo = "none";
                                    if (isCharUnit) {
                                        if (auto* fAv = r.TryField(charUnitCls, "m_Avatar", kStoryAvatar)) {
                                            if (auto* av = r.Read<rt::Object*>(u, fAv)) {
                                                int avLoaded = -1;
                                                std::int32_t bioId = 0;
                                                if (const auto* m = r.TryMethod(kStoryAvatar, "get_isLoaded", "System.Boolean")) {
                                                    avLoaded = r.Value<bool>(r.Invoke(m, av)) ? 1 : 0;
                                                }
                                                if (const auto* m = r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                                                    bioId = InstId(r, r.Invoke(m, av));
                                                }
                                                avInfo = "loaded=" + std::to_string(avLoaded) + ",bioId=" + std::to_string(bioId);
                                            }
                                        }
                                    }
                                    out << "  Unit[" << charIdx++ << "] cls=" << r.TypeName(u) << " state=" << uState
                                        << " mnt=" << mounted << " uid=" << uid << " main=" << isMain
                                        << " bp=" << underBP << " bind=" << bindApp << "/" << bindTot
                                        << " inst=\"" << ObjName(r, inst) << "\"(" << GoActiveStr(r, inst) << ")"
                                        << " av={" << avInfo << "}\n";
                                    out << "    src=\"" << src << "\" real=\"" << real << "\"\n";
                                    if (entry) DumpOverrideRestoreData(r, entry, out);
                                } catch (...) {}
                            }
                        }
                    }
                }
            } catch (...) {}
        }

        // [CharacterActors]
        std::unordered_set<std::int32_t> seenActorIds;
        std::vector<rt::Object*> actors;
        auto collectActorsFrom = [&](rt::Object* rootGo) {
            for (auto* a : GetCompsInChildren(r, rootGo, kCharActor, 128u)) {
                const auto id = InstId(r, a);
                if (id != 0 && seenActorIds.insert(id).second) actors.push_back(a);
            }
        };
        collectActorsFrom(storyRoot);
        collectActorsFrom(bplusTimeline);

        std::unordered_set<std::int32_t> seenBioIds;
        out << "[CharacterActors] count=" << actors.size() << "\n";

        int actorIdx = 0;
        for (auto* actor : actors) {
            try {
                auto* actorGo = CompGo(r, actor);
                auto* actorTr = CompTransform(r, actor);
                const auto actorTrId = InstId(r, actorTr);

                std::int32_t unitId = 0;
                std::int64_t modelUid = 0;
                int isMain = -1, loadDone = -1, hideFace = -1, hideHair = -1;
                if (auto* f = r.TryField(kCharActor, "unitId", "System.Int32")) unitId = r.Read<std::int32_t>(actor, f);
                if (auto* f = r.TryField(kCharActor, "modelUid", "System.Int64")) {
                    modelUid = r.Read<std::int64_t>(actor, f);
                }
                if (auto* f = r.TryField(kCharActor, "isMainPlayer", "System.Boolean")) {
                    isMain = r.Read<bool>(actor, f) ? 1 : 0;
                }
                if (const auto* m = r.TryMethod(kStoryActor, "get_IsLoadCompleted", "System.Boolean")) {
                    loadDone = r.Value<bool>(r.Invoke(m, actor)) ? 1 : 0;
                }
                if (auto* f = r.TryField(kCharActor, "_isHideFace", "System.Boolean")) {
                    hideFace = r.Read<bool>(actor, f) ? 1 : 0;
                }
                if (auto* f = r.TryField(kCharActor, "_isHideHair", "System.Boolean")) {
                    hideHair = r.Read<bool>(actor, f) ? 1 : 0;
                }
                const auto resPath = ReadStrField(r, actor, "resPath");

                rt::Object* entityGo{};
                if (auto* f = r.TryField(kStoryActor, "m_entityGo", kUnityGameObject)) {
                    entityGo = r.Read<rt::Object*>(actor, f);
                }

                out << "  --- Actor[" << actorIdx++ << "] go=\"" << ObjName(r, actorGo) << "\" act="
                    << GoActiveStr(r, actorGo) << " unitId=" << unitId << " modelUid=" << modelUid
                    << " isMain=" << isMain << " loadDone=" << loadDone << " hideF/H=" << hideFace << "/" << hideHair
                    << "\n";
                out << "    resPath=\"" << resPath << "\"\n";
                out << "    actorChildren=" << DirectChildrenSummary(r, actorGo, 16) << "\n";
                out << "    entityGo=\"" << ObjName(r, entityGo) << "\" act=" << GoActiveStr(r, entityGo)
                    << " children=" << DirectChildrenSummary(r, entityGo, 24) << "\n";

                // avatarData & magicaClothData
                try {
                    if (auto* fAvD = r.TryField(kCharActor, "avatarData", "@ref")) {
                        if (auto* avD = r.Read<rt::Object*>(actor, fAvD)) {
                            int en = -1;
                            std::int32_t lod = -1;
                            if (auto* f = r.TryField(r.ClassOf(avD), "enabled", "System.Boolean")) {
                                en = r.Read<bool>(avD, f) ? 1 : 0;
                            }
                            if (auto* f = r.TryField(r.ClassOf(avD), "lodLevel", "@enum32")) {
                                lod = r.Read<std::int32_t>(avD, f);
                            }
                            out << "    avatarData: en=" << en << " lod=" << lod;
                        }
                    }
                    if (auto* fMcD = r.TryField(kCharActor, "magicaClothData", "@ref")) {
                        if (auto* mcD = r.Read<rt::Object*>(actor, fMcD)) {
                            int en = -1;
                            if (auto* f = r.TryField(r.ClassOf(mcD), "enabled", "System.Boolean")) {
                                en = r.Read<bool>(mcD, f) ? 1 : 0;
                            }
                            out << " | mcData: en=" << en << " items=[";
                            if (auto* fIt = r.TryField(r.ClassOf(mcD), "items", "@ref")) {
                                if (auto* arr = r.Read<rt::Object*>(mcD, fIt)) {
                                    bool first = true;
                                    for (auto* it : r.Items(arr, 16u)) {
                                        if (!it) continue;
                                        std::int32_t ct = -1;
                                        float w = -1.0f;
                                        if (auto* f = r.TryField(r.ClassOf(it), "clothType", "@enum32")) {
                                            ct = r.Read<std::int32_t>(it, f);
                                        }
                                        if (auto* f = r.TryField(r.ClassOf(it), "weight", "System.Single")) {
                                            w = r.Read<float>(it, f);
                                        }
                                        if (!first) out << ",";
                                        first = false;
                                        out << ct << ":" << FmtFloat(w);
                                    }
                                }
                            }
                            out << "]";
                        }
                    }
                    out << "\n";
                } catch (...) {}

                // StoryCharacterAnimationControl
                try {
                    if (const auto* mCtrl = r.TryMethod(kCharActor, "get_control", kStoryAnimCtrl)) {
                        if (auto* ctrl = r.Invoke(mCtrl, actor); IsAlive(r, ctrl)) {
                            int init = -1;
                            if (auto* f = r.TryField(kStoryAnimCtrl, "m_isInit", "System.Boolean")) {
                                init = r.Read<bool>(ctrl, f) ? 1 : 0;
                            }
                            rt::Object* mAnim{};
                            rt::Object* pAnim{};
                            if (auto* f = r.TryField(kStoryAnimCtrl, "m_Animator", kUnityAnimator)) {
                                mAnim = r.Read<rt::Object*>(ctrl, f);
                            }
                            if (auto* f = r.TryField(kStoryAnimCtrl, "PlayableAnimancer", "@ref")) {
                                pAnim = r.Read<rt::Object*>(ctrl, f);
                            }
                            out << "    animCtrl: en=" << BehaviourEnabled(r, ctrl) << " init=" << init
                                << " m_Anim=\"" << ObjName(r, mAnim) << "\"(en=" << BehaviourEnabled(r, mAnim)
                                << ") animancer=\"" << ObjName(r, pAnim) << "\"(en=" << BehaviourEnabled(r, pAnim)
                                << ")\n";
                            DumpAnimancerStates(r, pAnim, out, "    ");
                        }
                    }
                } catch (...) {}

                std::vector<rt::Object*> roots;
                if (IsAlive(r, actorGo)) roots.push_back(actorGo);
                if (IsAlive(r, entityGo) && InstId(r, entityGo) != InstId(r, actorGo)) roots.push_back(entityGo);

                // BiologyAvatars (from get_avatar() + hierarchy)
                std::vector<rt::Object*> actorBios;
                std::unordered_set<std::int32_t> localBioIds;
                auto addBio = [&](rt::Object* b) {
                    const auto id = InstId(r, b);
                    if (id != 0 && localBioIds.insert(id).second) {
                        seenBioIds.insert(id);
                        actorBios.push_back(b);
                    }
                };
                try {
                    if (const auto* getAv = r.TryMethod(kCharActor, "get_avatar", kStoryAvatar)) {
                        if (auto* stAv = r.Invoke(getAv, actor)) {
                            int avLoaded = -1;
                            if (const auto* m = r.TryMethod(kStoryAvatar, "get_isLoaded", "System.Boolean")) {
                                avLoaded = r.Value<bool>(r.Invoke(m, stAv)) ? 1 : 0;
                            }
                            rt::Object* avBio{};
                            if (const auto* m = r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                                avBio = r.Invoke(m, stAv);
                            }
                            out << "    storyAvatar: loaded=" << avLoaded << " bioId=" << InstId(r, avBio) << "\n";
                            addBio(avBio);
                        }
                    }
                } catch (...) {}
                for (auto* rootGo : roots) {
                    for (auto* b : GetCompsInChildren(r, rootGo, kBiologyAvatar, 16u)) {
                        addBio(b);
                    }
                }
                for (auto* b : actorBios) {
                    DumpBiologyAvatar(r, b, actorTrId, out, "    ");
                }
                DumpHierarchyComponents(r, roots, actorTrId, out, "    ");
            } catch (...) {}
        }

        // [ExtraBiologyAvatars] not covered by any CharacterActor (e.g., BPlus raw characters, Dorm, or MainPlayer)
        std::vector<rt::Object*> extraBios;
        auto collectExtraBios = [&](rt::Object* rootGo) {
            for (auto* b : GetCompsInChildren(r, rootGo, kBiologyAvatar, 64u)) {
                const auto id = InstId(r, b);
                if (id != 0 && seenBioIds.insert(id).second) extraBios.push_back(b);
            }
        };
        collectExtraBios(storyRoot);
        collectExtraBios(bplusTimeline);
        collectExtraBios(dormRoot);

        if (!extraBios.empty()) {
            out << "[ExtraBiologyAvatars] count=" << extraBios.size() << "\n";
            int exIdx = 0;
            for (auto* b : extraBios) {
                try {
                    auto* bGo = CompGo(r, b);
                    auto* bTr = CompTransform(r, b);
                    const auto bTrId = InstId(r, bTr);
                    out << "  --- ExtraBio[" << exIdx++ << "] go=\"" << ObjName(r, bGo) << "\" act="
                        << GoActiveStr(r, bGo) << " children=" << DirectChildrenSummary(r, bGo, 20) << "\n";
                    DumpBiologyAvatar(r, b, bTrId, out, "    ");
                    std::vector<rt::Object*> roots;
                    if (IsAlive(r, bGo)) roots.push_back(bGo);
                    DumpHierarchyComponents(r, roots, bTrId, out, "    ");
                } catch (...) {}
            }
        }

        // [WorldSkinMatches] compare matching BigWorld/UI BiologyAvatars for active skin stems
        try {
            const auto stems = registry.ActiveSkinStems();
            if (!stems.empty()) {
                const auto* findAll = r.TryMethod(kUnityObject, "FindObjectsOfType", "UnityEngine.Object[]",
                                                  {"System.Type", "System.Boolean"}, true);
                auto* bioCls = r.TryClass(kBiologyAvatar);
                if (findAll && bioCls) {
                    bool incInactive = true;
                    if (auto* arr = r.Invoke(findAll, nullptr, {r.SystemType(bioCls), &incInactive})) {
                        std::vector<rt::Object*> worldMatches;
                        for (auto* b : r.Items(arr, 256u)) {
                            const auto id = InstId(r, b);
                            if (id == 0 || seenBioIds.find(id) != seenBioIds.end()) continue;
                            auto* bGo = CompGo(r, b);
                            if (MatchesAnySkinStem(ObjName(r, bGo), stems)) {
                                seenBioIds.insert(id);
                                worldMatches.push_back(b);
                            }
                        }
                        if (!worldMatches.empty()) {
                            out << "[WorldSkinMatches] count=" << worldMatches.size() << "\n";
                            int wi = 0;
                            for (auto* b : worldMatches) {
                                try {
                                    auto* bGo = CompGo(r, b);
                                    auto* bTr = CompTransform(r, b);
                                    const auto bTrId = InstId(r, bTr);
                                    out << "  --- WorldSkin[" << wi++ << "] go=\"" << ObjName(r, bGo) << "\" act="
                                        << GoActiveStr(r, bGo) << " children=" << DirectChildrenSummary(r, bGo, 20)
                                        << "\n";
                                    DumpBiologyAvatar(r, b, bTrId, out, "    ");
                                    std::vector<rt::Object*> roots;
                                    if (IsAlive(r, bGo)) roots.push_back(bGo);
                                    DumpHierarchyComponents(r, roots, bTrId, out, "    ");
                                } catch (...) {}
                            }
                        }
                    }
                }
            }
        } catch (...) {}

        out << "=== End Diagnostics ===\n";
    } catch (...) {
        out << "\n[Diagnostics interrupted by exception]\n";
    }
    return out.str();
}

struct LiveExperimentState {
    bool prevEnableMc2{};
    bool prevBoostWeight{};
    bool prevForceLod0{};
};

// Live runtime experiments for swapped companion skins during story cutscenes (Game thread only).
inline void ApplyLiveDiagExperiments(rt::Runtime& r, const HeroSkinRegistry& registry, bool enableMc2,
                                     bool boostWeight, bool forceLod0, LiveExperimentState& st) noexcept {
    using namespace diag_detail;
    try {
        const bool anyActive = enableMc2 || boostWeight || forceLod0;
        const bool anyTurningOff =
            (!enableMc2 && st.prevEnableMc2) || (!boostWeight && st.prevBoostWeight) || (!forceLod0 && st.prevForceLod0);
        if (!anyActive && !anyTurningOff) return;

        const auto stems = registry.ActiveSkinStems();
        if (stems.empty()) {
            st = {enableMc2, boostWeight, forceLod0};
            return;
        }

        rt::Object* storyMgr{};
        if (const auto* m = r.TryMethod(kWorld, "get_StoryMgr", kStoryMgr, {}, true)) storyMgr = r.Invoke(m);
        if (!storyMgr) {
            st = {enableMc2, boostWeight, forceLod0};
            return;
        }
        rt::Object* storyRoot{};
        if (const auto* m = r.TryMethod(kStoryMgr, "get_StoryRoot", kUnityGameObject)) {
            storyRoot = r.Invoke(m, storyMgr);
        }
        rt::Object* bplusTimeline{};
        if (const auto* m = r.TryMethod(kStoryMgr, "get_Section", kStorySection)) {
            if (auto* sec = r.Invoke(m, storyMgr); IsAlive(r, sec)) {
                if (auto* f = r.TryField(kStorySection, "m_BPlusTimeline", kUnityGameObject)) {
                    bplusTimeline = r.Read<rt::Object*>(sec, f);
                }
            }
        }

        std::unordered_set<std::int32_t> seenActors;
        std::vector<rt::Object*> actors;
        auto gather = [&](rt::Object* rootGo) {
            for (auto* a : GetCompsInChildren(r, rootGo, kCharActor, 128u)) {
                const auto id = InstId(r, a);
                if (id != 0 && seenActors.insert(id).second) actors.push_back(a);
            }
        };
        gather(storyRoot);
        gather(bplusTimeline);

        const auto lod0Val = r.TryEnum(kLodLv, "lod0");
        const auto lodExtraVal = r.TryEnum(kLodLv, "extra");

        for (auto* actor : actors) {
            try {
                if (auto* fMain = r.TryField(kCharActor, "isMainPlayer", "System.Boolean")) {
                    if (r.Read<bool>(actor, fMain)) continue;
                }
                rt::Object* entityGo{};
                if (auto* fEnt = r.TryField(kStoryActor, "m_entityGo", kUnityGameObject)) {
                    entityGo = r.Read<rt::Object*>(actor, fEnt);
                }
                if (!IsAlive(r, entityGo) || !MatchesAnySkinStem(ObjName(r, entityGo), stems)) continue;

                rt::Object* bio{};
                if (const auto* getAv = r.TryMethod(kCharActor, "get_avatar", kStoryAvatar)) {
                    if (auto* stAv = r.Invoke(getAv, actor)) {
                        if (const auto* mBio = r.TryMethod(kStoryAvatar, "get_biologyAvatar", kBiologyAvatar)) {
                            bio = r.Invoke(mBio, stAv);
                        }
                    }
                }
                if (!IsAlive(r, bio)) {
                    auto bios = GetCompsInChildren(r, entityGo, kBiologyAvatar, 4u);
                    if (!bios.empty()) bio = bios.front();
                }
                if (!IsAlive(r, bio)) continue;

                // Experiment 1: Enable/Disable MagicaCloth2
                const auto* mGetMc = r.TryMethod(kBiologyAvatar, "get_magicaClothActive", "System.Boolean");
                const auto* mSetMc = r.TryMethod(kBiologyAvatar, "set_magicaClothActive", "System.Void", {"System.Boolean"});
                if (mGetMc && mSetMc) {
                    const bool curMc = r.Value<bool>(r.Invoke(mGetMc, bio));
                    if (enableMc2 && !curMc) {
                        bool on = true;
                        r.Invoke(mSetMc, bio, {&on});
                    } else if (!enableMc2 && st.prevEnableMc2 && curMc) {
                        bool off = false;
                        r.Invoke(mSetMc, bio, {&off});
                    }
                }

                // Experiment 2: Boost MagicaCloth2 blendWeight to 1.0 (override 0.2)
                if (enableMc2 && (boostWeight || (!boostWeight && st.prevBoostWeight))) {
                    const float targetW = boostWeight ? 1.0f : 0.2f;
                    if (auto* fData = r.TryField(kBiologyAvatar, "data", "@ref")) {
                        if (auto* dataObj = r.Read<rt::Object*>(bio, fData)) {
                            if (auto* fMc2 = r.TryField(r.ClassOf(dataObj), "magicaCloth2", "@ref")) {
                                if (auto* mc2 = r.Read<rt::Object*>(dataObj, fMc2)) {
                                    auto* mCls = r.ClassOf(mc2);
                                    bool changedAny = false;
                                    if (auto* fCm = r.TryField(mCls, "clothMap", "@ref")) {
                                        for (auto* md : HashListItems(r, r.Read<rt::Object*>(mc2, fCm), 64u)) {
                                            if (!md) continue;
                                            if (auto* fDw = r.TryField(kMc2Data, "defBlendWeight", "System.Single")) {
                                                const float curDw = r.Read<float>(md, fDw);
                                                if (std::fabs(curDw - targetW) > 0.01f) {
                                                    r.Set<float>(md, fDw, targetW);
                                                    changedAny = true;
                                                }
                                            }
                                            if (auto* fComp = r.TryField(kMc2Data, "component", kMagicaCloth2)) {
                                                if (auto* comp = r.Read<rt::Object*>(md, fComp); IsAlive(r, comp)) {
                                                    if (const auto* mSer = r.TryMethod(kMagicaCloth2, "get_SerializeData", "@ref")) {
                                                        if (auto* sd = r.Invoke(mSer, comp)) {
                                                            if (auto* fBw = r.TryField(r.ClassOf(sd), "blendWeight", "System.Single")) {
                                                                if (std::fabs(r.Read<float>(sd, fBw) - targetW) > 0.01f) {
                                                                    r.Set<float>(sd, fBw, targetW);
                                                                    changedAny = true;
                                                                    if (const auto* mUpd = r.TryMethod(kMagicaCloth2, "SetParameterChange", "System.Void")) {
                                                                        try { r.Invoke(mUpd, comp); } catch (...) {}
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    if (changedAny) {
                                        if (const auto* mSetBw = r.TryMethod(mCls, "set_blendWeight", "System.Void", {"System.Single"})) {
                                            float w1 = 1.0f;
                                            r.Invoke(mSetBw, mc2, {&w1});
                                        }
                                        if (const auto* mApp = r.TryMethod(mCls, "ApplyWeights", "System.Void")) {
                                            r.Invoke(mApp, mc2);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Experiment 3: Force LOD0 instead of Extra LOD
                if (lod0Val && lodExtraVal && (forceLod0 || (!forceLod0 && st.prevForceLod0))) {
                    const std::int32_t wantLod = forceLod0 ? *lod0Val : *lodExtraVal;
                    std::int32_t curLod = -999;
                    if (auto* fData = r.TryField(kBiologyAvatar, "data", "@ref")) {
                        if (auto* dataObj = r.Read<rt::Object*>(bio, fData)) {
                            if (auto* fLod = r.TryField(r.ClassOf(dataObj), "lod", "@ref")) {
                                if (auto* lodObj = r.Read<rt::Object*>(dataObj, fLod)) {
                                    if (auto* fTh = r.TryField(r.ClassOf(lodObj), "theoryLodLv", "@enum32")) {
                                        curLod = r.Read<std::int32_t>(lodObj, fTh);
                                    }
                                }
                            }
                        }
                    }
                    if (curLod != wantLod) {
                        if (const auto* mChg = r.TryMethod(kCharActor, "ChangeBiologyAvatarLod", "System.Void",
                                                           {kLodLv, "System.Boolean"})) {
                            std::int32_t lodArg = wantLod;
                            bool lockArg = true;
                            r.Invoke(mChg, actor, {&lodArg, &lockArg});
                        }
                    }
                }
            } catch (...) {}
        }
        st = {enableMc2, boostWeight, forceLod0};
    } catch (...) {}
}

} // namespace skin_unified
