#pragma once

#include <optional>

#include "mod/Config.h"

#include <pl/Mod.hpp>

namespace byv_native {

class ByvNativeMod {
  public:
    static ByvNativeMod &instance();

    ByvNativeMod();

    [[nodiscard]] ll::mod::NativeMod &getSelf() const { return mSelf; }

    bool load();
    bool enable();
    bool disable();
    bool unload();

  private:
    void registerModMenu();
    void unregisterModMenu();
    void saveConfig();

    ll::mod::NativeMod &mSelf;
    ModConfig mConfig;
    std::optional<pl::config::ConfigFile<ModConfig>> mConfigFile;
    bool mMenuRegistered = false;
};

} // namespace byv_native
