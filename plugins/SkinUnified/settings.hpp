#pragma once

#include <cabbird/sdk/config_save_queue.hpp>
#include <cabbird/sdk/cpp.hpp>

#include <cmath>
#include <cstdint>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace skin_unified {

inline constexpr char kConfigSchemaId[] = "skin-unified-settings";
inline constexpr std::uint32_t kConfigSchemaVersion = 3u;

struct Settings {
    int enabled{1};
    int syncHeroSkins{1};
    int syncWorldHeroNpcs{1};
    int fixCompanionHairPose{1};
    int enableCompanionClothPhysics{1};
    int fullCompanionClothPhysics{1};
    int includeAccessories{1};
    int includeStockings{1};
    int includeWeapon{0};
    int includeDormStory{1};
    int useMethodHook{1};

    bool operator==(const Settings&) const = default;
};

inline void Sanitize(Settings& s) noexcept {
    s.enabled = s.enabled ? 1 : 0;
    s.syncHeroSkins = s.syncHeroSkins ? 1 : 0;
    s.syncWorldHeroNpcs = s.syncWorldHeroNpcs ? 1 : 0;
    s.fixCompanionHairPose = s.fixCompanionHairPose ? 1 : 0;
    s.enableCompanionClothPhysics = s.enableCompanionClothPhysics ? 1 : 0;
    s.fullCompanionClothPhysics = s.fullCompanionClothPhysics ? 1 : 0;
    s.includeAccessories = s.includeAccessories ? 1 : 0;
    s.includeStockings = s.includeStockings ? 1 : 0;
    s.includeWeapon = s.includeWeapon ? 1 : 0;
    s.includeDormStory = s.includeDormStory ? 1 : 0;
    s.useMethodHook = s.useMethodHook ? 1 : 0;
}

inline std::string_view ConfigSchemaJson() noexcept {
    return R"({
  "type": "object",
  "additionalProperties": false,
  "properties": {
    "enabled": { "type": "integer", "minimum": 0, "maximum": 1 },
    "syncHeroSkins": { "type": "integer", "minimum": 0, "maximum": 1 },
    "syncWorldHeroNpcs": { "type": "integer", "minimum": 0, "maximum": 1 },
    "fixCompanionHairPose": { "type": "integer", "minimum": 0, "maximum": 1 },
    "enableCompanionClothPhysics": { "type": "integer", "minimum": 0, "maximum": 1 },
    "fullCompanionClothPhysics": { "type": "integer", "minimum": 0, "maximum": 1 },
    "includeAccessories": { "type": "integer", "minimum": 0, "maximum": 1 },
    "includeStockings": { "type": "integer", "minimum": 0, "maximum": 1 },
    "includeWeapon": { "type": "integer", "minimum": 0, "maximum": 1 },
    "includeDormStory": { "type": "integer", "minimum": 0, "maximum": 1 },
    "useMethodHook": { "type": "integer", "minimum": 0, "maximum": 1 }
  },
  "required": [
    "enabled",
    "syncHeroSkins",
    "syncWorldHeroNpcs",
    "fixCompanionHairPose",
    "enableCompanionClothPhysics",
    "fullCompanionClothPhysics",
    "includeAccessories",
    "includeStockings",
    "includeWeapon",
    "includeDormStory",
    "useMethodHook"
  ]
})";
}

inline std::string SerializeSettings(const Settings& raw) {
    Settings s = raw;
    Sanitize(s);
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{"
        << "\"enabled\":" << s.enabled << ","
        << "\"syncHeroSkins\":" << s.syncHeroSkins << ","
        << "\"syncWorldHeroNpcs\":" << s.syncWorldHeroNpcs << ","
        << "\"fixCompanionHairPose\":" << s.fixCompanionHairPose << ","
        << "\"enableCompanionClothPhysics\":" << s.enableCompanionClothPhysics << ","
        << "\"fullCompanionClothPhysics\":" << s.fullCompanionClothPhysics << ","
        << "\"includeAccessories\":" << s.includeAccessories << ","
        << "\"includeStockings\":" << s.includeStockings << ","
        << "\"includeWeapon\":" << s.includeWeapon << ","
        << "\"includeDormStory\":" << s.includeDormStory << ","
        << "\"useMethodHook\":" << s.useMethodHook
        << "}";
    return out.str();
}

class JsonHandle final {
public:
    JsonHandle(const CabbirdJsonServiceV1* json, CabbirdGenerationHandleV1 handle = {}) noexcept
        : json_(json), handle_(handle) {}
    JsonHandle(const JsonHandle&) = delete;
    JsonHandle& operator=(const JsonHandle&) = delete;
    ~JsonHandle() {
        if (json_ && json_->release && handle_.id != 0u) {
            static_cast<void>(json_->release(json_->user, handle_));
        }
    }
    [[nodiscard]] CabbirdGenerationHandleV1 Get() const noexcept { return handle_; }
    [[nodiscard]] explicit operator bool() const noexcept { return handle_.id != 0u; }

private:
    const CabbirdJsonServiceV1* json_{};
    CabbirdGenerationHandleV1 handle_{};
};

inline bool ParseSettings(const CabbirdJsonServiceV1* json, std::string_view document, Settings& out) noexcept {
    if (!json || json->struct_size < sizeof(CabbirdJsonServiceV1) || !json->parse || !json->release ||
        !json->kind || !json->object_find || !json->number_value) {
        return false;
    }
    CabbirdGenerationHandleV1 root_raw{};
    if (!cabbird::sdk::Succeeded(json->parse(json->user, cabbird::sdk::StringView(document), &root_raw))) {
        return false;
    }
    JsonHandle root(json, root_raw);
    std::uint32_t root_kind{};
    if (!cabbird::sdk::Succeeded(json->kind(json->user, root.Get(), &root_kind)) ||
        root_kind != CABBIRD_JSON_V1_OBJECT) {
        return false;
    }

    Settings loaded = out;
    const auto read_toggle = [&](std::string_view key, int& dest) {
        CabbirdGenerationHandleV1 child_raw{};
        if (!cabbird::sdk::Succeeded(
                json->object_find(json->user, root.Get(), cabbird::sdk::StringView(key), &child_raw))) {
            return;
        }
        JsonHandle child(json, child_raw);
        std::uint32_t child_kind{};
        if (!cabbird::sdk::Succeeded(json->kind(json->user, child.Get(), &child_kind)) ||
            child_kind != CABBIRD_JSON_V1_NUMBER) {
            return;
        }
        double value{};
        if (!cabbird::sdk::Succeeded(json->number_value(json->user, child.Get(), &value)) ||
            !std::isfinite(value)) {
            return;
        }
        dest = (value >= 0.5) ? 1 : 0;
    };

    read_toggle("enabled", loaded.enabled);
    read_toggle("syncHeroSkins", loaded.syncHeroSkins);
    read_toggle("syncWorldHeroNpcs", loaded.syncWorldHeroNpcs);
    read_toggle("fixCompanionHairPose", loaded.fixCompanionHairPose);
    read_toggle("enableCompanionClothPhysics", loaded.enableCompanionClothPhysics);
    read_toggle("fullCompanionClothPhysics", loaded.fullCompanionClothPhysics);
    read_toggle("includeAccessories", loaded.includeAccessories);
    read_toggle("includeStockings", loaded.includeStockings);
    read_toggle("includeWeapon", loaded.includeWeapon);
    read_toggle("includeDormStory", loaded.includeDormStory);
    read_toggle("useMethodHook", loaded.useMethodHook);

    Sanitize(loaded);
    out = loaded;
    return true;
}

class SettingsStore final {
public:
    void Bind(const CabbirdHostApiV1* host, Settings& settings) noexcept {
        Reset();
        const cabbird::sdk::Host services(host);
        const auto cfg = services.Query<CabbirdConfigServiceV1>(
            CABBIRD_CONFIG_SERVICE_V1_ID, CABBIRD_CONFIG_SERVICE_V1_VERSION);
        const auto json = services.Query<CabbirdJsonServiceV1>(
            CABBIRD_JSON_SERVICE_V1_ID, CABBIRD_JSON_SERVICE_V1_VERSION);
        if (!cfg || cfg->struct_size < sizeof(CabbirdConfigServiceV1) || !cfg->register_schema ||
            !cfg->unregister_schema || !cfg->read || !cfg->write_atomic) {
            return;
        }
        config_ = cfg.get();
        json_ = json.get();

        const auto schema = ConfigSchemaJson();
        const CabbirdByteSpanV1 schema_bytes{
            reinterpret_cast<const std::uint8_t*>(schema.data()), schema.size()};
        if (!cabbird::sdk::Succeeded(config_->register_schema(
                config_->user, cabbird::sdk::StringView(kConfigSchemaId), kConfigSchemaVersion,
                schema_bytes, &schema_handle_))) {
            config_ = nullptr;
            json_ = nullptr;
            schema_handle_ = {};
            return;
        }
        queue_.Bind(host, config_, kConfigSchemaId, kConfigSchemaVersion);

        // Two-call read protocol for persisted JSON settings.
        std::vector<std::uint8_t> buffer(1024u);
        std::uint32_t stored_version{};
        std::size_t size = buffer.size();
        auto status = config_->read(config_->user, cabbird::sdk::StringView(kConfigSchemaId),
                                    &stored_version, {buffer.data(), buffer.size()}, &size);
        if (status.code == CABBIRD_STATUS_V1_BUFFER_TOO_SMALL && size > 0u && size <= 65536u) {
            buffer.resize(size);
            status = config_->read(config_->user, cabbird::sdk::StringView(kConfigSchemaId),
                                   &stored_version, {buffer.data(), buffer.size()}, &size);
        }
        if (cabbird::sdk::Succeeded(status) && size > 0u && size <= buffer.size()) {
            const std::string_view text(reinterpret_cast<const char*>(buffer.data()), size);
            static_cast<void>(ParseSettings(json_, text, settings));
        }
    }

    bool QueueSave(const Settings& settings) noexcept {
        if (!config_) return true;
        try {
            return queue_.Queue(SerializeSettings(settings));
        } catch (...) {
            return false;
        }
    }

    bool Stop() noexcept {
        bool ok = true;
        if (config_) {
            ok = queue_.Flush();
            if (schema_handle_.id != 0u && config_->unregister_schema) {
                const auto released = config_->unregister_schema(config_->user, schema_handle_);
                if (!cabbird::sdk::Succeeded(released) && released.code != CABBIRD_STATUS_V1_NOT_FOUND) {
                    ok = false;
                }
            }
        }
        Reset();
        return ok;
    }

private:
    void Reset() noexcept {
        queue_.Reset();
        config_ = nullptr;
        json_ = nullptr;
        schema_handle_ = {};
    }

    const CabbirdConfigServiceV1* config_{};
    const CabbirdJsonServiceV1* json_{};
    CabbirdGenerationHandleV1 schema_handle_{};
    cabbird::sdk::ConfigSaveQueue queue_;
};

} // namespace skin_unified
