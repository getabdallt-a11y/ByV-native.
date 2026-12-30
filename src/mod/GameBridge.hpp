#pragma once

#include <filesystem>
#include <string>

#include "mod/Config.h"

namespace pl::log {
class Logger;
}

namespace byv_native {

enum class DriveKey {
    Forward,
    Backward,
    Left,
    Right,
    Lift,
    Brake,
};

class GameBridge {
  public:
    static GameBridge &instance();

    void configure(const ModConfig &config, const std::filesystem::path &dataDir,
                   pl::log::Logger *logger);
    void updateConfig(const ModConfig &config);

    bool install();
    void uninstall();

    // Actions triggered by LeviLauncher Mod Menu buttons.
    void toggleGlueMode();
    void toggleInspectorMode();
    void launchOrPark();
    void clearAll();
    void setDriveKey(DriveKey key, bool pressed);

    [[nodiscard]] bool isActive() const noexcept;
    [[nodiscard]] bool isLaunched() const noexcept;
    [[nodiscard]] std::size_t gluedCount() const noexcept;
    [[nodiscard]] std::string lastInspectedSummary() const;

  private:
    GameBridge() = default;
};

} // namespace byv_native
