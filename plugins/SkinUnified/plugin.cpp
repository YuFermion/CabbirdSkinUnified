#include "outfit_engine.hpp"
#include "plugin_metadata.hpp"
#include "settings.hpp"

#include <cabbird/sdk/cpp.hpp>
#include <cabbird/sdk/localization.hpp>
#include <cabbird/sdk/services/game_lifecycle.h>
#include <cabbird/sdk/services/unity_method_hook.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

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
    MethodHookSlot tryCreateHook{};
    MethodHookSlot setMainPlayerHook{};

    OutfitEngine engine;

    std::atomic<bool> running{};
    std::atomic<DWORD> gameThreadId{};
    std::atomic<bool> storySignalPending{};
    std::atomic<bool> forceReapplyPending{};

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

    const bool matchesMethod =
        (c->tryCreateHook.info.flags & CABBIRD_UNITY_METHOD_HOOK_V1_INTERPRETED) == 0u ||
        (method != nullptr && method == c->tryCreateHook.method);

    original(self, method);

    if (matchesMethod && c->running.load(std::memory_order_acquire) &&
        GetCurrentThreadId() == c->gameThreadId.load(std::memory_order_acquire)) {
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

    const bool matchesMethod =
        (c->setMainPlayerHook.info.flags & CABBIRD_UNITY_METHOD_HOOK_V1_INTERPRETED) == 0u ||
        (method != nullptr && method == c->setMainPlayerHook.method);

    original(self, playGo, method);

    if (matchesMethod && c->running.load(std::memory_order_acquire) &&
        GetCurrentThreadId() == c->gameThreadId.load(std::memory_order_acquire)) {
        c->storySignalPending.store(true, std::memory_order_release);
    }
}

void ReleaseHookSlot(const CabbirdUnityMethodHookServiceV1* hooks, MethodHookSlot& slot) noexcept {
    if (hooks && hooks->release && slot.info.handle.id != 0u) {
        static_cast<void>(hooks->release(hooks->user, slot.info.handle));
    }
    slot.info = {sizeof(slot.info)};
    slot.passthrough = 0u;
    slot.method = nullptr;
}

void ReleaseMethodHooks(Context& c) noexcept {
    ReleaseHookSlot(c.methodHooks, c.tryCreateHook);
    ReleaseHookSlot(c.methodHooks, c.setMainPlayerHook);
}

void SyncOneHook(Context& c, const CabbirdIl2CppApiV2& api, MethodHookSlot& slot, bool wantHook,
                 std::string_view typeName, std::string_view methodName, std::string_view paramType, void* detour,
                 std::string_view label) noexcept {
    if (!c.methodHooks || !c.methodHooks->create || !c.methodHooks->release || !c.methodHooks->begin_callback ||
        !c.methodHooks->end_callback) {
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
            LogWarningOnce(c, "StoryController hook dispatch ownership changed; continuing with frame polling");
        }
        return;
    }
    if (slot.attempted) return;
    slot.attempted = true;

    try {
        rt::Runtime r(api);
        const rt::MethodInfo* method{};
        if (paramType.empty()) {
            method = r.TryMethod(typeName, methodName, "System.Void", {}, false);
        } else {
            method = r.TryMethod(typeName, methodName, "System.Void", {paramType}, false);
        }
        if (!method) return;

        const CabbirdStringViewV1 paramView = StringView(paramType);
        CabbirdUnityMethodHookRequestV1 req{sizeof(req)};
        req.method = {sizeof(req.method),
                      CABBIRD_UNITY_METHOD_V1_INSTANCE,
                      StringView("GameAssembly.dll"),
                      StringView(typeName),
                      StringView(methodName),
                      StringView("System.Void"),
                      paramType.empty() ? nullptr : &paramView,
                      paramType.empty() ? 0u : 1u};
        req.detour = detour;
        req.passthrough = &slot.passthrough;
        req.label = StringView(label);
        slot.method = method;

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

void SyncMethodHooks(Context& c, const CabbirdIl2CppApiV2& api, const Settings& settings) noexcept {
    const bool wantHook = settings.enabled != 0 && settings.useMethodHook != 0;
    SyncOneHook(c, api, c.tryCreateHook, wantHook, OutfitEngine::kStoryCtrl, "TryCreateMainPlayer", {},
                reinterpret_cast<void*>(&TryCreateMainPlayerDetour),
                "io.github.yufermion.skin-unified.try-create-main-player");
    SyncOneHook(c, api, c.setMainPlayerHook, wantHook, OutfitEngine::kStoryCtrl, "SetMainPlayer",
                OutfitEngine::kUnityGameObject, reinterpret_cast<void*>(&SetMainPlayerDetour),
                "io.github.yufermion.skin-unified.set-main-player");
}

struct TickPayload {
    Context* context{};
    Settings settings{};
    bool signalPending{};
    bool forceReapply{};
};

CabbirdStatusV1 CABBIRD_CALL RunGameTick(void* raw, const CabbirdIl2CppApiV2* api) noexcept {
    auto& payload = *static_cast<TickPayload*>(raw);
    auto& c = *payload.context;
    try {
        if (!api || api->struct_size < sizeof(*api) || api->api_version != 2u) {
            return MakeStatus(CABBIRD_STATUS_V1_UNAVAILABLE);
        }
        SyncMethodHooks(c, *api, payload.settings);

        const bool hooksAttached =
            (c.tryCreateHook.info.handle.id != 0u) || (c.setMainPlayerHook.info.handle.id != 0u);

        RuntimeSnapshot snapshot{};
        std::string warning;
        c.engine.Tick(*api, payload.settings, payload.signalPending, payload.forceReapply, hooksAttached, snapshot,
                      warning);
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
        spec.initial_width = 390.0f;
        spec.initial_height = 360.0f;
        spec.minimum_width = 320.0f;
        spec.minimum_height = 280.0f;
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

        TickPayload payload{};
        payload.context = &c;
        payload.settings = settings;
        payload.signalPending = c.storySignalPending.exchange(false, std::memory_order_acq_rel);
        payload.forceReapply = c.forceReapplyPending.exchange(false, std::memory_order_acq_rel);

        static_cast<void>(c.il2cpp->with_runtime_v2(c.il2cpp->user, RunGameTick, &payload));
    } catch (...) {}
}

void CABBIRD_CALL Draw(void* raw, const CabbirdUiServiceV1* ui) noexcept {
    try {
        auto& c = *static_cast<Context*>(raw);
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
                                                 "Sync equipped outfit to story protagonist", "su.enabled")),
                         &c.settings.enabled);

            ui->separator(ui->user);
            ui->text(ui->user, StringView(c.text.Text("settings.section_parts", "Synced outfit parts")));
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

            if (ui->button(ui->user, StringView(c.text.Label("actions.reapply", "Re-apply outfit now", "su.reapply")),
                           0.0f, 0.0f) != 0) {
                c.forceReapplyPending.store(true, std::memory_order_release);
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
                 StringView(c.text.Format("status.equipped_cloth", "Equipped outfit ID: {0}", clothArgs)));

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
        ui->text(ui->user, StringView(c.text.Format("status.sync_count", "Total synced: {0}", syncArgs)));

        if (snap.hooksAttached) {
            ui->text(ui->user, StringView(c.text.Text("status.hook_attached",
                                                      "Trigger mode: Instant Hook + frame guard")));
        } else {
            ui->text(ui->user, StringView(c.text.Text("status.hook_polling", "Trigger mode: Frame polling")));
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
