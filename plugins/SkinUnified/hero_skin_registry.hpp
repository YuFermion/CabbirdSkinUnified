#pragma once

#include "il2cpp_runtime.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace skin_unified {

struct HeroSkinOverride {
    std::int32_t heroId{};
    std::int32_t clothingId{};
    std::int32_t defaultUnitId{};
    std::int32_t skinUnitId{};
    std::string primarySkinPath;
    std::string primarySkinStem;
    bool skinAssetVerified{};
    // Raw paths collected from GameUtil / TDUnit for diagnostics.
    std::vector<std::string> defaultPaths;
    std::vector<std::string> skinPaths;
    // Paired default -> skin paths from TDUnit.model[] / GetModelPath / GetAvatarModelPathByUnitId.
    std::vector<std::pair<std::string, std::string>> pathPairs;
    std::vector<std::string> defaultStemsLower;
};

struct HookTraceEntry {
    std::uint32_t seq{};
    std::string hook;
    std::int32_t heroId{};
    std::int32_t defaultUnitId{};
    std::int32_t skinUnitId{};
    std::string origPath;
    std::string newPath;
    std::string note;
};

struct HeroSkinMatch {
    std::int32_t heroId{};
    std::int32_t clothingId{};
    std::int32_t defaultUnitId{};
    std::int32_t skinUnitId{};
    std::string rewrittenPath;
    std::string canonicalSkinPath;
    std::string skinStem;
    bool skinAssetVerified{};
};

class HeroSkinRegistry final {
public:
    static constexpr const char* kWorld = "Lens.Gameplay.Modules.Azur.AzurWorld";
    static constexpr const char* kHeroMgr = "Azur.Gameplay.PlayerModule.HeroManager";
    static constexpr const char* kHeroData = "Azur.Gameplay.PlayerModule.HeroData";
    static constexpr const char* kHeroSkinHelper = "Lens.Gameplay.Modules.BigWorld.HeroSkinHelper";
    static constexpr const char* kGameUtil = "Lens.Gameplay.UI.Util.GameUtil";
    static constexpr const char* kTDHeroTable = "Azur.Gameplay.Table.TDHeroTable";
    static constexpr const char* kTDHero = "Azur.Gameplay.Table.TDHero";
    static constexpr const char* kTDHeroClothingTable = "Azur.Gameplay.Table.TDHeroClothingTable";
    static constexpr const char* kTDHeroClothing = "Azur.Gameplay.Table.TDHeroClothing";
    static constexpr const char* kTDUnitTable = "Azur.Gameplay.Table.TDUnitTable";
    static constexpr const char* kTDUnit = "Azur.Gameplay.Table.TDUnit";
    static constexpr const char* kAssetMgr = "Azur.Gameplay.Core.Asset.AssetManager";

    static constexpr std::int32_t kHeroIdMale = 199001;
    static constexpr std::int32_t kHeroIdFemale = 199002;

    [[nodiscard]] bool HasActiveSkins() const noexcept {
        return activeSkinCount_.load(std::memory_order_acquire) != 0u;
    }

    [[nodiscard]] std::uint32_t ActiveSkinCount() const noexcept {
        return activeSkinCount_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::uint32_t TotalSwaps() const noexcept {
        return totalSwaps_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::string LastSwapSummary() const {
        std::scoped_lock lock(diagMutex_);
        return lastSwapSummary_;
    }

    [[nodiscard]] std::vector<std::string> ActiveSkinStems() const {
        std::vector<std::string> stems;
        try {
            std::scoped_lock lock(tableMutex_);
            stems.reserve(overrides_.size());
            for (const auto& ov : overrides_) {
                if (!ov.primarySkinStem.empty()) stems.push_back(ov.primarySkinStem);
            }
        } catch (...) {}
        return stems;
    }

    void RecordSwap(std::int32_t heroId, std::int32_t skinUnitId, std::string_view stem,
                    std::string_view hook = {}, std::int32_t defaultUnitId = 0, std::string_view origPath = {},
                    std::string_view newPath = {}, std::string_view note = {}) noexcept {
        const auto seq = totalSwaps_.fetch_add(1u, std::memory_order_relaxed) + 1u;
        try {
            std::scoped_lock lock(diagMutex_);
            if (!stem.empty()) {
                lastSwapSummary_ = std::string(stem);
            } else {
                lastSwapSummary_ = "hero " + std::to_string(heroId) + " -> unit " + std::to_string(skinUnitId);
            }
            if (!hook.empty()) {
                if (hookTrace_.size() >= 48u) hookTrace_.pop_front();
                hookTrace_.push_back(HookTraceEntry{seq, std::string(hook), heroId, defaultUnitId, skinUnitId,
                                                    std::string(origPath), std::string(newPath), std::string(note)});
            }
        } catch (...) {}
    }

    [[nodiscard]] std::string FormatRegistryDiagnostics() const {
        std::ostringstream out;
        {
            std::scoped_lock lock(tableMutex_);
            out << "[HeroSkinRegistry] overrides=" << overrides_.size() << " totalSwaps=" << TotalSwaps() << "\n";
            for (const auto& ov : overrides_) {
                out << "  hero=" << ov.heroId << " cloth=" << ov.clothingId << " unit=" << ov.defaultUnitId << "->"
                    << ov.skinUnitId << " verified=" << (ov.skinAssetVerified ? 1 : 0) << " primary=\""
                    << ov.primarySkinPath << "\"\n";
                out << "    defaultPaths(" << ov.defaultPaths.size() << "):";
                for (const auto& p : ov.defaultPaths) out << " \"" << p << "\"";
                out << "\n";
                out << "    skinPaths(" << ov.skinPaths.size() << "):";
                for (const auto& p : ov.skinPaths) out << " \"" << p << "\"";
                out << "\n";
            }
        }
        {
            std::scoped_lock lock(diagMutex_);
            out << "[HookTrace] count=" << hookTrace_.size() << "\n";
            for (const auto& e : hookTrace_) {
                out << "  #" << e.seq << " hook=" << e.hook << " hero=" << e.heroId << " unit=" << e.defaultUnitId
                    << "->" << e.skinUnitId << " orig=\"" << e.origPath << "\" -> new=\"" << e.newPath << "\"";
                if (!e.note.empty()) out << " note=\"" << e.note << "\"";
                out << "\n";
            }
        }
        return out.str();
    }

    void Clear() noexcept {
        {
            std::scoped_lock lock(tableMutex_);
            overrides_.clear();
            byDefaultUnitId_.clear();
            byDefaultPathLower_.clear();
            byDefaultStemLower_.clear();
        }
        activeSkinCount_.store(0u, std::memory_order_release);
        lastSignature_ = 0u;
        hasSignature_ = false;
        {
            std::scoped_lock lock(diagMutex_);
            lastSwapSummary_.clear();
            hookTrace_.clear();
        }
    }

    // Must run on the Game thread inside a valid with_runtime_v2 scope.
    void Refresh(rt::Runtime& r, bool force) noexcept {
        try {
            auto* heroMgr = TryGetHeroMgr(r);
            if (!heroMgr) return;

            rt::Object* heroDict{};
            if (const auto* getNormal = r.TryMethod(kHeroMgr, "GetNormalHero", "@ref")) {
                heroDict = r.Invoke(getNormal, heroMgr);
            }
            if (!heroDict) {
                if (const auto* getAll = r.TryMethod(kHeroMgr, "GetHero", "@ref")) {
                    heroDict = r.Invoke(getAll, heroMgr);
                }
            }
            if (!heroDict) return;

            struct HeroClothingSample {
                std::uint64_t guid{};
                std::int32_t configId{};
                std::int32_t usingClothingId{};
            };

            const auto* getUsing = r.TryMethod(kHeroMgr, "GetUsingClothingId", "System.Int32",
                                               {"System.UInt64", "System.Int32"});
            const auto* getSkinHelper = r.TryMethod(kHeroSkinHelper, "GetHeroSkinId", "System.Int32",
                                                    {"System.UInt64", "System.Int32"}, true);
            const auto* isMainHero = r.TryMethod(kGameUtil, "IsMainHero", "System.Boolean", {"System.Int32"}, true);
            auto* fGuid = r.TryField(kHeroData, "guid", "System.UInt64");
            auto* fCfg = r.TryField(kHeroData, "configId", "System.Int32");
            auto* fCloth = r.TryField(kHeroData, "clothingId", "System.Int32");
            if (!fGuid || !fCfg || !fCloth) return;

            std::vector<HeroClothingSample> samples;
            for (auto* hero : r.Items(heroDict, 256u)) {
                if (!hero) continue;
                try {
                    const auto configId = r.Read<std::int32_t>(hero, fCfg);
                    if (configId <= 0 || configId == kHeroIdMale || configId == kHeroIdFemale) continue;
                    if (isMainHero) {
                        auto cidArg = configId;
                        if (r.Value<bool>(r.Invoke(isMainHero, nullptr, {&cidArg}))) continue;
                    }
                    const auto guid = r.Read<std::uint64_t>(hero, fGuid);
                    auto clothId = r.Read<std::int32_t>(hero, fCloth);
                    if (getUsing && guid != 0u) {
                        auto guidArg = guid;
                        auto cidArg = configId;
                        try {
                            const auto resolved = r.Value<std::int32_t>(r.Invoke(getUsing, heroMgr, {&guidArg, &cidArg}));
                            if (resolved > 0) clothId = resolved;
                        } catch (...) {}
                    }
                    if (clothId <= 0 && getSkinHelper && guid != 0u) {
                        auto guidArg = guid;
                        auto cidArg = configId;
                        try {
                            const auto resolved =
                                r.Value<std::int32_t>(r.Invoke(getSkinHelper, nullptr, {&guidArg, &cidArg}));
                            if (resolved > 0) clothId = resolved;
                        } catch (...) {}
                    }
                    samples.push_back({guid, configId, clothId});
                } catch (...) {}
            }

            std::sort(samples.begin(), samples.end(),
                      [](const HeroClothingSample& a, const HeroClothingSample& b) { return a.configId < b.configId; });

            std::uint64_t sig = 0xcbf29ce484222325ULL;
            for (const auto& s : samples) {
                HashMix(sig, static_cast<std::uint64_t>(s.configId));
                HashMix(sig, static_cast<std::uint64_t>(s.usingClothingId));
            }
            if (!force && hasSignature_ && sig == lastSignature_) {
                return;
            }
            lastSignature_ = sig;
            hasSignature_ = true;

            std::vector<HeroSkinOverride> nextOverrides;
            std::unordered_map<std::int32_t, std::size_t> nextByUnit;
            std::unordered_map<std::string, std::pair<std::size_t, std::string>> nextByPath;
            std::unordered_map<std::string, std::size_t> nextByStem;

            auto* assetMgr = TryGetAssetMgr(r);
            const auto* hasAssetMethod =
                assetMgr ? r.TryMethod(kAssetMgr, "HasAsset", "System.Boolean", {"System.String"}) : nullptr;

            const auto checkHasAsset = [&](std::string_view p) -> bool {
                if (p.empty() || !assetMgr || !hasAssetMethod) return false;
                try {
                    return r.Value<bool>(r.Invoke(hasAssetMethod, assetMgr, {r.String(p)}));
                } catch (...) {
                    return false;
                }
            };

            for (const auto& s : samples) {
                if (s.usingClothingId <= 0) continue;
                try {
                    const auto defaultUnitId = ReadHeroDefaultUnitId(r, s.configId);
                    if (defaultUnitId <= 0 || defaultUnitId == kHeroIdMale || defaultUnitId == kHeroIdFemale) continue;

                    const auto skinUnitId = ReadEquippedSkinUnitId(r, s.guid, s.configId, s.usingClothingId);
                    if (skinUnitId <= 0 || skinUnitId == defaultUnitId || skinUnitId == kHeroIdMale ||
                        skinUnitId == kHeroIdFemale) {
                        continue;
                    }

                    auto defaultPaths = ReadUnitModelPaths(r, defaultUnitId);
                    auto skinPaths = ReadUnitModelPaths(r, skinUnitId);
                    if (defaultPaths.empty() || skinPaths.empty()) continue;

                    std::string primarySkinPath;
                    bool skinVerified = false;
                    const auto probeAssetVariants = [&](const std::vector<std::string>& candidates,
                                                        std::string* outFound) -> bool {
                        for (const auto& p : candidates) {
                            if (checkHasAsset(p)) {
                                if (outFound) *outFound = p;
                                return true;
                            }
                            const auto lowerP = ToLowerAscii(p);
                            if (lowerP.ends_with(".prefab")) {
                                const std::string stripped = p.substr(0u, p.size() - 7u);
                                if (checkHasAsset(stripped)) {
                                    if (outFound) *outFound = stripped;
                                    return true;
                                }
                            } else if (!p.empty() && p.find('/') != std::string::npos) {
                                const std::string withExt = p + ".prefab";
                                if (checkHasAsset(withExt)) {
                                    if (outFound) *outFound = withExt;
                                    return true;
                                }
                            }
                            const auto stem = ExtractStem(p);
                            if (!stem.empty()) {
                                const std::string prefabCand = "Character/Prefab/" + stem + ".prefab";
                                if (checkHasAsset(prefabCand)) {
                                    if (outFound) *outFound = prefabCand;
                                    return true;
                                }
                                const std::string bareCand = "Character/Prefab/" + stem;
                                if (checkHasAsset(bareCand)) {
                                    if (outFound) *outFound = bareCand;
                                    return true;
                                }
                            }
                        }
                        return false;
                    };

                    if (assetMgr && hasAssetMethod) {
                        skinVerified = probeAssetVariants(skinPaths, &primarySkinPath);
                        if (!skinVerified) {
                            // Calibration check: if HasAsset doesn't recognize even this hero's own default model
                            // paths, HasAsset uses a different key convention than TDUnit; trust the game table path.
                            const bool defaultKnown = probeAssetVariants(defaultPaths, nullptr);
                            if (!defaultKnown) {
                                primarySkinPath = skinPaths.front();
                                skinVerified = true;
                            }
                        }
                    }
                    if (primarySkinPath.empty()) {
                        primarySkinPath = skinPaths.front();
                        if (assetMgr == nullptr || hasAssetMethod == nullptr) {
                            skinVerified = true;
                        }
                    }

                    const std::string primarySkinStem = ExtractStem(primarySkinPath);
                    if (primarySkinStem.empty()) continue;

                    HeroSkinOverride ov{};
                    ov.heroId = s.configId;
                    ov.clothingId = s.usingClothingId;
                    ov.defaultUnitId = defaultUnitId;
                    ov.skinUnitId = skinUnitId;
                    ov.primarySkinPath = primarySkinPath;
                    ov.primarySkinStem = primarySkinStem;
                    ov.skinAssetVerified = skinVerified;
                    ov.defaultPaths = defaultPaths;
                    ov.skinPaths = skinPaths;

                    for (std::size_t i = 0; i < defaultPaths.size(); ++i) {
                        const auto& dp = defaultPaths[i];
                        const auto& pairedSkin = (i < skinPaths.size()) ? skinPaths[i] : primarySkinPath;
                        const auto dpLower = NormalizeLower(dp);
                        const auto spLower = NormalizeLower(pairedSkin);
                        if (dpLower.empty() || spLower.empty() || dpLower == spLower) continue;

                        std::string chosenSkin = pairedSkin;
                        if (assetMgr && hasAssetMethod && !checkHasAsset(chosenSkin) && skinVerified) {
                            chosenSkin = primarySkinPath;
                        }
                        ov.pathPairs.emplace_back(dpLower, chosenSkin);

                        const auto defStemLower = ToLowerAscii(ExtractStem(dp));
                        const auto skinStemLower = ToLowerAscii(ExtractStem(chosenSkin));
                        if (!defStemLower.empty() && defStemLower != skinStemLower &&
                            !IsProtagonistToken(defStemLower)) {
                            if (std::find(ov.defaultStemsLower.begin(), ov.defaultStemsLower.end(), defStemLower) ==
                                ov.defaultStemsLower.end()) {
                                ov.defaultStemsLower.push_back(defStemLower);
                            }
                        }
                    }

                    if (ov.pathPairs.empty() && ov.defaultStemsLower.empty()) continue;

                    const std::size_t idx = nextOverrides.size();
                    nextByUnit[ov.defaultUnitId] = idx;
                    for (const auto& [dpLower, sp] : ov.pathPairs) {
                        nextByPath.emplace(dpLower, std::make_pair(idx, sp));
                    }
                    for (const auto& stemLower : ov.defaultStemsLower) {
                        nextByStem.emplace(stemLower, idx);
                    }
                    nextOverrides.push_back(std::move(ov));
                } catch (...) {}
            }

            const auto count = static_cast<std::uint32_t>(nextOverrides.size());
            {
                std::scoped_lock lock(tableMutex_);
                overrides_ = std::move(nextOverrides);
                byDefaultUnitId_ = std::move(nextByUnit);
                byDefaultPathLower_ = std::move(nextByPath);
                byDefaultStemLower_ = std::move(nextByStem);
            }
            activeSkinCount_.store(count, std::memory_order_release);
        } catch (...) {}
    }

    // Pure C++ thread-safe lookup by default unitId (never touches managed objects).
    [[nodiscard]] std::optional<HeroSkinMatch> MatchUnitId(std::int32_t unitId) const noexcept {
        if (unitId <= 0 || unitId == kHeroIdMale || unitId == kHeroIdFemale || !HasActiveSkins()) {
            return std::nullopt;
        }
        try {
            std::scoped_lock lock(tableMutex_);
            const auto it = byDefaultUnitId_.find(unitId);
            if (it == byDefaultUnitId_.end() || it->second >= overrides_.size()) return std::nullopt;
            const auto& ov = overrides_[it->second];
            return HeroSkinMatch{ov.heroId,           ov.clothingId,      ov.defaultUnitId,
                                 ov.skinUnitId,       ov.primarySkinPath, ov.primarySkinPath,
                                 ov.primarySkinStem,  ov.skinAssetVerified};
        } catch (...) {
            return std::nullopt;
        }
    }

    // Pure C++ thread-safe lookup & format-preserving path rewrite (never touches managed objects).
    [[nodiscard]] std::optional<HeroSkinMatch> MatchPath(std::string_view rawPath) const noexcept {
        if (rawPath.empty() || !HasActiveSkins()) return std::nullopt;
        try {
            const std::string norm = NormalizeSlashes(rawPath);
            const std::string lower = ToLowerAscii(norm);
            if (IsProtagonistToken(lower)) return std::nullopt;

            std::scoped_lock lock(tableMutex_);

            // 1. Exact normalized path match.
            if (const auto it = byDefaultPathLower_.find(lower); it != byDefaultPathLower_.end()) {
                const auto idx = it->second.first;
                const auto& skinPath = it->second.second;
                if (idx < overrides_.size()) {
                    const auto& ov = overrides_[idx];
                    return HeroSkinMatch{ov.heroId,    ov.clothingId, ov.defaultUnitId,
                                         ov.skinUnitId, skinPath,     ov.primarySkinPath,
                                         ov.primarySkinStem, ov.skinAssetVerified};
                }
            }

            // 2. Suffix match preserving leading prefix (e.g. "Assets/ResourcesAssets/" + "Character/Prefab/...").
            for (const auto& [dpLower, entry] : byDefaultPathLower_) {
                if (lower.size() > dpLower.size() && lower.ends_with(dpLower) &&
                    lower[lower.size() - dpLower.size() - 1u] == '/') {
                    const auto idx = entry.first;
                    if (idx < overrides_.size()) {
                        const auto& ov = overrides_[idx];
                        const std::string prefix = norm.substr(0u, norm.size() - dpLower.size());
                        const std::string rewritten = prefix + entry.second;
                        return HeroSkinMatch{ov.heroId,    ov.clothingId, ov.defaultUnitId,
                                             ov.skinUnitId, rewritten,    ov.primarySkinPath,
                                             ov.primarySkinStem, ov.skinAssetVerified};
                    }
                }
            }

            // 3. Filename stem match for character prefab paths / bare prefab names.
            const std::string stem = ExtractStem(norm);
            const std::string stemLower = ToLowerAscii(stem);
            if (!stemLower.empty() && IsCharacterAssetPathLike(lower, stemLower)) {
                if (const auto it = byDefaultStemLower_.find(stemLower); it != byDefaultStemLower_.end()) {
                    const auto idx = it->second;
                    if (idx < overrides_.size()) {
                        const auto& ov = overrides_[idx];
                        std::string rewritten = ReplaceStemPreservingFormat(norm, stem, ov.primarySkinStem);
                        const std::string oldSeg = "/" + std::to_string(ov.defaultUnitId) + "/";
                        const std::string newSeg = "/" + std::to_string(ov.skinUnitId) + "/";
                        if (const auto segPos = rewritten.find(oldSeg); segPos != std::string::npos) {
                            rewritten.replace(segPos, oldSeg.size(), newSeg);
                        }
                        return HeroSkinMatch{ov.heroId,    ov.clothingId, ov.defaultUnitId,
                                             ov.skinUnitId, rewritten,    ov.primarySkinPath,
                                             ov.primarySkinStem, ov.skinAssetVerified};
                    }
                }
            }
        } catch (...) {}
        return std::nullopt;
    }

    // Verify candidate replacement path against AssetManager.Instance.HasAsset inside a Game-thread with_runtime scope.
    static std::optional<std::string> VerifyReplacementPath(rt::Runtime& r, std::string_view originalPath,
                                                            const HeroSkinMatch& match) noexcept {
        try {
            auto* assetMgr = TryGetAssetMgr(r);
            const auto* hasAsset =
                assetMgr ? r.TryMethod(kAssetMgr, "HasAsset", "System.Boolean", {"System.String"}) : nullptr;

            const auto has = [&](std::string_view p) -> bool {
                if (p.empty() || !assetMgr || !hasAsset) return false;
                try {
                    return r.Value<bool>(r.Invoke(hasAsset, assetMgr, {r.String(p)}));
                } catch (...) {
                    return false;
                }
            };

            if (!assetMgr || !hasAsset) {
                return match.rewrittenPath.empty() ? match.canonicalSkinPath : match.rewrittenPath;
            }
            if (!match.rewrittenPath.empty() && has(match.rewrittenPath)) {
                return match.rewrittenPath;
            }
            const bool origExists = !originalPath.empty() && has(originalPath);
            if (origExists) {
                if (!match.canonicalSkinPath.empty() && has(match.canonicalSkinPath)) {
                    return match.canonicalSkinPath;
                }
                // Original exists in AssetManager, but neither rewritten nor canonical skin path exists: abort safely.
                return std::nullopt;
            }
            // Original path uses an un-stripped editor/prefix format (e.g. Assets/ResourcesAssets/...):
            // allow format-preserving rewrite only when the canonical skin asset is verified present.
            if (match.skinAssetVerified && !match.rewrittenPath.empty()) {
                return match.rewrittenPath;
            }
            if (!match.canonicalSkinPath.empty() && has(match.canonicalSkinPath)) {
                return match.canonicalSkinPath;
            }
        } catch (...) {}
        return std::nullopt;
    }

    static bool VerifySkinAssetAvailable(rt::Runtime& r, const HeroSkinMatch& match) noexcept {
        if (match.skinAssetVerified) return true;
        try {
            auto* assetMgr = TryGetAssetMgr(r);
            const auto* hasAsset =
                assetMgr ? r.TryMethod(kAssetMgr, "HasAsset", "System.Boolean", {"System.String"}) : nullptr;
            if (!assetMgr || !hasAsset) return !match.canonicalSkinPath.empty();
            if (!match.canonicalSkinPath.empty()) {
                return r.Value<bool>(r.Invoke(hasAsset, assetMgr, {r.String(match.canonicalSkinPath)}));
            }
        } catch (...) {}
        return false;
    }

    static std::string ExtractStem(std::string_view path) {
        std::string norm = NormalizeSlashes(path);
        const auto slash = norm.rfind('/');
        std::string name = (slash == std::string::npos) ? norm : norm.substr(slash + 1u);
        // Strip Unity "(Clone)" suffix if matching an instantiated/prefab GameObject name.
        constexpr std::string_view kClone = "(Clone)";
        if (name.size() > kClone.size() && name.ends_with(kClone)) {
            name.resize(name.size() - kClone.size());
        }
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) {
            name.resize(dot);
        }
        return name;
    }

private:
    static void HashMix(std::uint64_t& h, std::uint64_t v) noexcept {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6u) + (h >> 2u);
    }

    static std::string NormalizeSlashes(std::string_view s) {
        std::string out(s);
        for (char& ch : out) {
            if (ch == '\\') ch = '/';
        }
        return out;
    }

    static std::string ToLowerAscii(std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char ch : s) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        }
        return out;
    }

    static std::string NormalizeLower(std::string_view s) {
        return ToLowerAscii(NormalizeSlashes(s));
    }

    static bool IsProtagonistToken(std::string_view lower) noexcept {
        return lower.find("199001") != std::string_view::npos ||
               lower.find("199002") != std::string_view::npos ||
               lower.find("playgirl") != std::string_view::npos ||
               lower.find("boy_player") != std::string_view::npos;
    }

    static bool IsCharacterAssetPathLike(std::string_view lowerPath, std::string_view stemLower) noexcept {
        if (lowerPath.find(".prefab") != std::string_view::npos) return true;
        if (lowerPath.find("character/") != std::string_view::npos) return true;
        if (lowerPath.find("actor/") != std::string_view::npos) return true;
        if (lowerPath.find('/') == std::string_view::npos && stemLower.starts_with("pre_")) return true;
        return false;
    }

    static std::string ReplaceStemPreservingFormat(std::string_view normPath, std::string_view oldStem,
                                                   std::string_view newStem) {
        const auto slash = normPath.rfind('/');
        const std::size_t nameStart = (slash == std::string_view::npos) ? 0u : (slash + 1u);
        const std::string_view fileName = normPath.substr(nameStart);
        const auto dot = fileName.rfind('.');
        const std::string_view ext = (dot == std::string_view::npos) ? std::string_view{} : fileName.substr(dot);
        if (oldStem.empty() || newStem.empty()) return std::string(normPath);
        std::string out;
        out.reserve(nameStart + newStem.size() + ext.size());
        out.append(normPath.substr(0u, nameStart));
        out.append(newStem);
        out.append(ext);
        return out;
    }

    static rt::Object* TryGetHeroMgr(rt::Runtime& r) noexcept {
        try {
            const auto* m = r.TryMethod(kWorld, "get_heroMgr", kHeroMgr, {}, true);
            return m ? r.Invoke(m) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static rt::Object* TryGetAssetMgr(rt::Runtime& r) noexcept {
        try {
            const auto* m = r.TryMethod(kAssetMgr, "get_Instance", kAssetMgr, {}, true);
            return m ? r.Invoke(m) : nullptr;
        } catch (...) {
            return nullptr;
        }
    }

    static std::int32_t ReadHeroDefaultUnitId(rt::Runtime& r, std::int32_t heroConfigId) noexcept {
        // Primary: TDHeroTable.GetData(heroConfigId)
        try {
            if (const auto* getData = r.TryMethod(kTDHeroTable, "GetData", kTDHero, {"System.Int32"}, true)) {
                auto idArg = heroConfigId;
                if (auto* row = r.Invoke(getData, nullptr, {&idArg})) {
                    bool validRow = true;
                    if (const auto* getId = r.TryMethod(kTDHero, "get_id", "System.Int32")) {
                        if (r.Value<std::int32_t>(r.Invoke(getId, row)) != heroConfigId) validRow = false;
                    }
                    if (validRow) {
                        if (const auto* getUnit = r.TryMethod(kTDHero, "get_unitId", "System.Int32")) {
                            const auto uid = r.Value<std::int32_t>(r.Invoke(getUnit, row));
                            if (uid > 0) return uid;
                        }
                    }
                }
            }
        } catch (...) {}

        // Fallback: reverse-lookup TDHeroTable.UnitIdToHeroIdDic if unambiguous.
        try {
            if (const auto* getDic = r.TryMethod(kTDHeroTable, "get_UnitIdToHeroIdDic", "@ref", {}, true)) {
                if (auto* dic = r.Invoke(getDic)) {
                    auto* dCls = r.ClassOf(dic);
                    if (const auto* getItem = r.TryMethod(dCls, "get_Item", "System.Int32", {"System.Int32"})) {
                        std::int32_t matchedUnit = 0;
                        std::int32_t matchCount = 0;
                        for (auto* kObj : r.Keys(dic, 2048u)) {
                            if (!kObj) continue;
                            auto uid = r.Value<std::int32_t>(kObj);
                            if (uid <= 0) continue;
                            const auto hid = r.Value<std::int32_t>(r.Invoke(getItem, dic, {&uid}));
                            if (hid == heroConfigId) {
                                matchedUnit = uid;
                                ++matchCount;
                                if (matchCount > 1) break;
                            }
                        }
                        if (matchCount == 1 && matchedUnit > 0) return matchedUnit;
                    }
                }
            }
        } catch (...) {}

        return 0;
    }

    static std::int32_t ReadEquippedSkinUnitId(rt::Runtime& r, std::uint64_t heroGuid, std::int32_t heroConfigId,
                                               std::int32_t clothingId) noexcept {
        const auto extractUnitFromClothingRow = [&](rt::Object* row) -> std::int32_t {
            if (!row) return 0;
            if (const auto* getClothId = r.TryMethod(kTDHeroClothing, "get_clothingid", "System.Int32")) {
                if (r.Value<std::int32_t>(r.Invoke(getClothId, row)) != clothingId) return 0;
            }
            if (const auto* getHero = r.TryMethod(kTDHeroClothing, "get_hero", "System.Int32")) {
                const auto rowHero = r.Value<std::int32_t>(r.Invoke(getHero, row));
                if (rowHero > 0 && rowHero != heroConfigId) return 0;
            }
            if (const auto* getUnit = r.TryMethod(kTDHeroClothing, "get_unitId", "System.Int32")) {
                const auto unitId = r.Value<std::int32_t>(r.Invoke(getUnit, row));
                if (unitId > 0) return unitId;
            }
            return 0;
        };

        // Primary: TDHeroClothingTable.GetData(clothingId)
        try {
            if (const auto* getData =
                    r.TryMethod(kTDHeroClothingTable, "GetData", kTDHeroClothing, {"System.Int32"}, true)) {
                auto cidArg = clothingId;
                if (const auto uid = extractUnitFromClothingRow(r.Invoke(getData, nullptr, {&cidArg})); uid > 0) {
                    return uid;
                }
            }
        } catch (...) {}

        // Secondary: TDHeroClothingTable.GetHeroClothingData(clothingId) (concrete non-generic static)
        try {
            if (const auto* getCloth =
                    r.TryMethod(kTDHeroClothingTable, "GetHeroClothingData", kTDHeroClothing, {"System.Int32"}, true)) {
                auto cidArg = clothingId;
                if (const auto uid = extractUnitFromClothingRow(r.Invoke(getCloth, nullptr, {&cidArg})); uid > 0) {
                    return uid;
                }
            }
        } catch (...) {}

        // Tertiary: GameUtil.GetClothingData(heroGuid, heroConfigId)
        try {
            if (heroGuid != 0u) {
                if (const auto* getCloth = r.TryMethod(kGameUtil, "GetClothingData", kTDHeroClothing,
                                                       {"System.UInt64", "System.Int32"}, true)) {
                    auto guidArg = heroGuid;
                    auto hidArg = heroConfigId;
                    if (auto* row = r.Invoke(getCloth, nullptr, {&guidArg, &hidArg})) {
                        if (const auto* getUnit = r.TryMethod(kTDHeroClothing, "get_unitId", "System.Int32")) {
                            const auto unitId = r.Value<std::int32_t>(r.Invoke(getUnit, row));
                            if (unitId > 0) return unitId;
                        }
                    }
                }
            }
        } catch (...) {}

        return 0;
    }

    static std::vector<std::string> ReadUnitModelPaths(rt::Runtime& r, std::int32_t unitId) noexcept {
        std::vector<std::string> paths;
        const auto addPath = [&](const std::optional<std::string>& maybe) {
            if (!maybe || maybe->empty()) return;
            const auto norm = NormalizeSlashes(*maybe);
            const auto normLower = ToLowerAscii(norm);
            for (const auto& existing : paths) {
                if (ToLowerAscii(existing) == normLower) return;
            }
            paths.push_back(norm);
        };

        // 1. GameUtil.GetAvatarModelPathByUnitId(unitId, 0)
        try {
            if (const auto* m = r.TryMethod(kGameUtil, "GetAvatarModelPathByUnitId", "System.String",
                                            {"System.Int32", "System.Int32"}, true)) {
                auto uArg = unitId;
                std::int32_t idxArg = 0;
                if (auto* s = r.Invoke(m, nullptr, {&uArg, &idxArg})) {
                    addPath(r.View().ReadString(s));
                }
            }
        } catch (...) {}

        // 2. TDUnitTable.GetData(unitId) -> TDUnit.getModel(0, 0) and TDUnit.get_model()
        try {
            if (const auto* getData = r.TryMethod(kTDUnitTable, "GetData", kTDUnit, {"System.Int32"}, true)) {
                auto uArg = unitId;
                if (auto* row = r.Invoke(getData, nullptr, {&uArg})) {
                    bool validRow = true;
                    if (const auto* getId = r.TryMethod(kTDUnit, "get_id", "System.Int32")) {
                        if (r.Value<std::int32_t>(r.Invoke(getId, row)) != unitId) validRow = false;
                    }
                    if (validRow) {
                        if (const auto* getModel =
                                r.TryMethod(kTDUnit, "getModel", "System.String", {"System.Int32", "System.Int32"})) {
                            std::int32_t idxArg = 0;
                            std::int32_t specArg = 0;
                            try {
                                if (auto* s = r.Invoke(getModel, row, {&idxArg, &specArg})) {
                                    addPath(r.View().ReadString(s));
                                }
                            } catch (...) {}
                        }
                        if (const auto* getArr = r.TryMethod(kTDUnit, "get_model", "System.String[]")) {
                            try {
                                if (auto* arr = r.Invoke(getArr, row)) {
                                    for (auto* item : r.Items(arr, 16u)) {
                                        if (item) addPath(r.View().ReadString(item));
                                    }
                                }
                            } catch (...) {}
                        }
                    }
                }
            }
        } catch (...) {}

        // 3. Fallback: TDUnitTable.GetModelPath(unitId, 0, 0)
        try {
            if (const auto* m = r.TryMethod(kTDUnitTable, "GetModelPath", "System.String",
                                            {"System.Int32", "System.Int32", "System.Int32"}, true)) {
                auto uArg = unitId;
                std::int32_t colorArg = 0;
                std::int32_t skinArg = 0;
                if (auto* s = r.Invoke(m, nullptr, {&uArg, &colorArg, &skinArg})) {
                    addPath(r.View().ReadString(s));
                }
            }
        } catch (...) {}

        return paths;
    }

    mutable std::mutex tableMutex_;
    std::vector<HeroSkinOverride> overrides_;
    std::unordered_map<std::int32_t, std::size_t> byDefaultUnitId_;
    std::unordered_map<std::string, std::pair<std::size_t, std::string>> byDefaultPathLower_;
    std::unordered_map<std::string, std::size_t> byDefaultStemLower_;

    std::atomic<std::uint32_t> activeSkinCount_{0u};
    std::atomic<std::uint32_t> totalSwaps_{0u};

    std::uint64_t lastSignature_{0u};
    bool hasSignature_{false};

    mutable std::mutex diagMutex_;
    std::string lastSwapSummary_;
    std::deque<HookTraceEntry> hookTrace_;
};

} // namespace skin_unified
