#pragma once

#include <string>
#include <string_view>

#include <pl/Config.hpp>

namespace byv_native {

struct ModConfig {
    int version = 2;
    bool enabled = true;
    bool glueMode = true;
    bool floodFillGlue = true;
    bool inspectorMode = false;
    bool replaceWorldBlocks = false;
    bool actionbarFeedback = true;
    bool drawSolidFaces = true;
    int maxBlocks = 128;
    std::string glueItemId = "";
    std::string seatBlockId = "";
    std::string wheelBlockId = "";
    float gravity = 11.0f;
    float driveForce = 14.0f;
    float turnSpeed = 1.8f;
    float jumpImpulse = 6.5f;
};

nlohmann::json makeDefaultConfigJson();
nlohmann::json makeConfigSchemaJson();

} // namespace byv_native

template <> struct pl::config::Schema<byv_native::ModConfig> {
    static constexpr std::string_view title = "BYV Native Config";
    static constexpr std::string_view description =
        "Moving glued block contraptions for Minecraft Bedrock 26.71 (LeviLauncher Android).";

    static constexpr FieldSchema field(std::string_view name) {
        if (name == "version")
            return {.title = "Version", .readOnly = true};
        if (name == "enabled")
            return {.title = "Enabled", .description = "Enables or disables BYV Native hooks and rendering."};
        if (name == "glueMode")
            return {.title = "Glue Mode", .description = "Tap blocks in-world to add or flood-fill glue selection."};
        if (name == "floodFillGlue")
            return {.title = "Flood-Fill Glue", .description = "Automatically collect connected non-air blocks when tapping."};
        if (name == "inspectorMode")
            return {.title = "ID Inspector", .description = "Log held item, block, and entity IDs when tapping (useful for Build your Vehicle)."};
        if (name == "replaceWorldBlocks")
            return {.title = "Replace World Blocks", .description = "Send /setblock air on launch and restore blocks on park (requires cheats)."};
        if (name == "actionbarFeedback")
            return {.title = "Actionbar Feedback", .description = "Send short status messages via /title @s actionbar."};
        if (name == "drawSolidFaces")
            return {.title = "Rich Block Cage", .description = "Draw interior diagonals on moving blocks for stronger 3D readability."};
        if (name == "maxBlocks")
            return {.title = "Max Glued Blocks", .description = "Maximum number of blocks collected in one vehicle contraption."};
        if (name == "glueItemId")
            return {.title = "Glue Item ID", .description = "Optional item ID that triggers glue (empty = any item while Glue Mode is ON)."};
        if (name == "seatBlockId")
            return {.title = "Control Seat Block ID", .description = "Optional Build your Vehicle seat block ID."};
        if (name == "wheelBlockId")
            return {.title = "Wheel Block ID", .description = "Optional Build your Vehicle wheel block ID."};
        if (name == "gravity")
            return {.title = "Gravity", .description = "Downward acceleration applied to launched contraptions."};
        if (name == "driveForce")
            return {.title = "Drive Acceleration", .description = "Forward/backward acceleration when pressing drive buttons."};
        if (name == "turnSpeed")
            return {.title = "Turn Speed", .description = "Yaw angular steering speed in rad/s^2."};
        if (name == "jumpImpulse")
            return {.title = "Lift Impulse", .description = "Upward boost when holding LIFT."};
        return {};
    }
};
