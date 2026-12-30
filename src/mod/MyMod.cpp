#include "mod/MyMod.h"

#include "mod/GameBridge.hpp"
#include "mod/byv_physics.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

#include <pl/ModMenu.hpp>

namespace byv_native {

namespace {
constexpr std::string_view kModuleId = "byv_native.vehicle";

bool parseBool(std::string_view v) {
    return v == "true" || v == "1" || v == "on" || v == "yes";
}
} // namespace

ByvNativeMod &ByvNativeMod::instance() {
    static ByvNativeMod instance;
    return instance;
}

ByvNativeMod::ByvNativeMod() : mSelf(*ll::mod::NativeMod::current()) {}

void ByvNativeMod::saveConfig() {
    if (mConfigFile) {
        mConfigFile->value() = mConfig;
        mConfigFile->save();
    }
    GameBridge::instance().updateConfig(mConfig);
}

void ByvNativeMod::registerModMenu() {
    if (mMenuRegistered)
        return;

    auto &self = getSelf();

    // Do NOT hardcode .modId() — let Preloader bind it to the owning mod ID
    // (CurrentOwnerModId) so registration works regardless of folder name.
    const bool ok =
        pl::modmenu::ModuleBuilder(std::string(kModuleId), "BYV Moving Blocks")
            .description("Glue blocks into real 3D moving physics contraptions (26.71).")
            .defaultEnabled(mConfig.enabled)
            .config("glue_mode", "Glue Mode (tap blocks)", pl::modmenu::ConfigType::Toggle,
                    mConfig.glueMode ? "true" : "false")
            .config("flood_fill", "Flood-Fill Connected Blocks", pl::modmenu::ConfigType::Toggle,
                    mConfig.floodFillGlue ? "true" : "false")
            .config("inspector", "ID Inspector (Build your Vehicle)",
                    pl::modmenu::ConfigType::Toggle, mConfig.inspectorMode ? "true" : "false")
            .config("replace_blocks", "Replace World Blocks (/setblock)",
                    pl::modmenu::ConfigType::Toggle, mConfig.replaceWorldBlocks ? "true" : "false")
            .config("actionbar", "Actionbar Status", pl::modmenu::ConfigType::Toggle,
                    mConfig.actionbarFeedback ? "true" : "false")
            .config("solid_cage", "Rich 3D Block Diagonals", pl::modmenu::ConfigType::Toggle,
                    mConfig.drawSolidFaces ? "true" : "false")
            .config("max_blocks", "Max Glued Blocks", pl::modmenu::ConfigType::SliderInt,
                    std::to_string(mConfig.maxBlocks), "4", "256")
            .config("drive_force", "Drive Force", pl::modmenu::ConfigType::SliderFloat,
                    std::to_string(static_cast<int>(mConfig.driveForce)), "4", "40")
            .config("turn_speed", "Turn Speed", pl::modmenu::ConfigType::SliderFloat,
                    std::to_string(static_cast<int>(mConfig.turnSpeed * 10)), "5", "40")
            .onToggle([this](std::string_view, bool enabled) {
                mConfig.enabled = enabled;
                saveConfig();
            })
            .onConfigChanged([this](std::string_view, std::string_view key, std::string_view val) {
                if (key == "glue_mode")
                    mConfig.glueMode = parseBool(val);
                else if (key == "flood_fill")
                    mConfig.floodFillGlue = parseBool(val);
                else if (key == "inspector")
                    mConfig.inspectorMode = parseBool(val);
                else if (key == "replace_blocks")
                    mConfig.replaceWorldBlocks = parseBool(val);
                else if (key == "actionbar")
                    mConfig.actionbarFeedback = parseBool(val);
                else if (key == "solid_cage")
                    mConfig.drawSolidFaces = parseBool(val);
                else if (key == "max_blocks") {
                    try {
                        mConfig.maxBlocks = std::stoi(std::string(val));
                    } catch (...) {
                    }
                } else if (key == "drive_force") {
                    try {
                        mConfig.driveForce = std::stof(std::string(val));
                    } catch (...) {
                    }
                } else if (key == "turn_speed") {
                    try {
                        mConfig.turnSpeed = std::stof(std::string(val)) * 0.1f;
                    } catch (...) {
                    }
                }
                saveConfig();
            })
            .registerModule();

    int buttonsOk = 0;
    constexpr int kTotalButtons = 9;

    if (!ok) {
        self.getLogger().warn("ModMenu module registration returned false (ownerId={})",
                              self.getId());
    } else {
        auto makeActionBtn = [this, &buttonsOk](const char *id, const char *display,
                                                const char *label, std::uint32_t bg,
                                                auto callback) {
            const bool btnOk =
                pl::modmenu::ButtonBuilder(id, display)
                    .moduleId(std::string(kModuleId))
                    .label(label)
                    .defaultVisible(true)
                    .sizeScale(1.15f, 1.0f)
                    .behavior(pl::modmenu::ButtonBehavior::Click)
                    .stylePreset(pl::modmenu::ButtonStylePreset::Accent)
                    .styleColors(bg, 0xCCFFFFFFu, 0x88FFFFFFu)
                    .onEvent([cb = std::move(callback)](std::string_view,
                                                        pl::modmenu::ButtonEvent ev, float) {
                        if (ev == pl::modmenu::ButtonEvent::Click)
                            cb();
                    })
                    .registerButton();
            if (btnOk)
                ++buttonsOk;
            else
                getSelf().getLogger().warn("Failed to register button {}", id);
        };

        auto makeDriveBtn = [this, &buttonsOk](const char *id, const char *display,
                                               const char *label, DriveKey key) {
            const bool btnOk =
                pl::modmenu::ButtonBuilder(id, display)
                    .moduleId(std::string(kModuleId))
                    .label(label)
                    .defaultVisible(true)
                    .sizeScale(1.0f, 1.0f)
                    .behavior(pl::modmenu::ButtonBehavior::Hold)
                    .stylePreset(pl::modmenu::ButtonStylePreset::Keycap)
                    .onEvent([key](std::string_view, pl::modmenu::ButtonEvent ev, float) {
                        if (ev == pl::modmenu::ButtonEvent::Down)
                            GameBridge::instance().setDriveKey(key, true);
                        else if (ev == pl::modmenu::ButtonEvent::Up)
                            GameBridge::instance().setDriveKey(key, false);
                    })
                    .registerButton();
            if (btnOk)
                ++buttonsOk;
            else
                getSelf().getLogger().warn("Failed to register button {}", id);
        };

        makeActionBtn("byv_native.btn_glue", "BYV Glue", "GLUE", 0xAA16A34Au,
                      [] { GameBridge::instance().toggleGlueMode(); });
        makeActionBtn("byv_native.btn_launch", "BYV Launch/Park", "GO/STOP", 0xAA2563EBu,
                      [] { GameBridge::instance().launchOrPark(); });
        makeActionBtn("byv_native.btn_inspect", "BYV Inspector", "ID", 0xAAD97706u,
                      [] { GameBridge::instance().toggleInspectorMode(); });
        makeActionBtn("byv_native.btn_clear", "BYV Clear", "CLR", 0xAADC2626u,
                      [] { GameBridge::instance().clearAll(); });

        makeDriveBtn("byv_native.btn_fwd", "BYV Forward", "FWD", DriveKey::Forward);
        makeDriveBtn("byv_native.btn_back", "BYV Back", "BACK", DriveKey::Backward);
        makeDriveBtn("byv_native.btn_left", "BYV Left", "LEFT", DriveKey::Left);
        makeDriveBtn("byv_native.btn_right", "BYV Right", "RIGHT", DriveKey::Right);
        makeDriveBtn("byv_native.btn_lift", "BYV Lift", "LIFT", DriveKey::Lift);

        pl::modmenu::setModuleEnabled(kModuleId, mConfig.enabled);
        mMenuRegistered = true;
    }

    // Write diagnostic status so issues on device are immediately visible.
    std::ofstream status(self.getDataDir() / "status.txt", std::ios::trunc);
    if (status) {
        status << "version=0.2.1\n";
        status << "mod_id=" << self.getId() << "\n";
        status << "mod_name=" << self.getName() << "\n";
        status << "module_registered=" << (ok ? "true" : "false") << "\n";
        status << "buttons_registered=" << buttonsOk << "/" << kTotalButtons << "\n";
        status << "enabled=" << (mConfig.enabled ? "true" : "false") << "\n";
    }
}

void ByvNativeMod::unregisterModMenu() {
    if (!mMenuRegistered)
        return;
    const char *buttons[] = {
        "byv_native.btn_glue",  "byv_native.btn_launch", "byv_native.btn_inspect",
        "byv_native.btn_clear", "byv_native.btn_fwd",    "byv_native.btn_back",
        "byv_native.btn_left",  "byv_native.btn_right",  "byv_native.btn_lift",
    };
    for (const char *id : buttons)
        pl::modmenu::unregisterButton(id);
    pl::modmenu::unregisterModule(kModuleId);
    mMenuRegistered = false;
}

bool ByvNativeMod::load() {
    auto &self = getSelf();
    self.getLogger().debug("Loading BYV Native 0.2.1...");

    std::error_code ec;
    std::filesystem::create_directories(self.getDataDir(), ec);
    if (ec) {
        self.getLogger().error("Failed to create data directory {}: {}", self.getDataDir().string(),
                               ec.message());
        return false;
    }

    std::filesystem::create_directories(self.getConfigDir(), ec);
    if (ec) {
        self.getLogger().error("Failed to create config directory {}: {}",
                               self.getConfigDir().string(), ec.message());
        return false;
    }

    mConfigFile.emplace();
    if (!mConfigFile->load()) {
        self.getLogger().warn("Failed to load typed config, using defaults");
        mConfig = ModConfig{};
    } else {
        mConfig = mConfigFile->value();
    }

    // Register Mod Menu module and buttons during load() to match official
    // LeviLauncher Android lifecycle timing.
    registerModMenu();

    self.getLogger().info("Loaded {} (id={}) from {}", self.getName(), self.getId(),
                          self.getModDir().string());
    return true;
}

bool ByvNativeMod::enable() {
    auto &self = getSelf();
    self.getLogger().info("Enabling BYV Native 0.2.1 (26.71)...");

    {
        std::ofstream out(self.getDataDir() / "alive.txt", std::ios::app);
        out << "BYV Native 0.2.1 running\n";
    }
    byv::runSelfTest(self.getDataDir());

    GameBridge::instance().configure(mConfig, self.getDataDir(), &self.getLogger());
    registerModMenu();
    GameBridge::instance().install();
    return true;
}

bool ByvNativeMod::disable() {
    getSelf().getLogger().info("Disabling BYV Native...");
    unregisterModMenu();
    GameBridge::instance().uninstall();
    return true;
}

bool ByvNativeMod::unload() {
    getSelf().getLogger().info("Unloading BYV Native...");
    mConfigFile.reset();
    return true;
}

} // namespace byv_native
