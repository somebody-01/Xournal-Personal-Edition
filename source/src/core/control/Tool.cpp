#include "Tool.h"

#include <optional>
#include <utility>

Tool::Tool(std::string name, ToolType type, Color color, std::optional<std::array<double, toolSizes>> thickness):
        name{std::move(name)},
        type{type},
        presets{thickness ? std::make_shared<WidthPresets>(WidthPresets{*thickness}) : nullptr},
        capabilities{xoj::tool::typeToCapabilities(type)} {
    setColor(color);
}

Tool::Tool(const Tool& t): name{t.name}, type{t.type}, presets{t.presets}, capabilities{t.capabilities} {
    setColor(t.getColor());
    copySizeFrom(t);
}

Tool::~Tool() {}

auto Tool::getName() const -> std::string { return this->name; }

auto Tool::getToolType() const -> ToolType { return this->type; }

void Tool::setCapability(ToolCapabilities capability, bool enabled) {
    if (enabled) {
        this->capabilities = static_cast<ToolCapabilities>(this->capabilities | capability);
    } else {
        this->capabilities = static_cast<ToolCapabilities>(this->capabilities & ~capability);
    }
}

auto Tool::hasCapability(ToolCapabilities cap) const -> bool { return (this->capabilities & cap) != 0; }

auto Tool::getThickness(ToolSize size) const -> double { return presets->points[size - TOOL_SIZE_VERY_FINE]; }

auto Tool::getThickness() const -> double {
    if (auto width = getCustomWidthMm()) {
        return *width * pointsPerMm;
    }
    return presets ? getThickness(getPresetSize()) : 0.0;
}

auto Tool::getPhysicalWidthInPoints() const -> double {
    if (auto width = getCustomWidthMm()) {
        return *width * pointsPerMm;
    }
    return presets ? getPresetPhysicalWidthInPoints(getPresetSize()) : 0.0;
}

auto Tool::getPresetPhysicalWidthInPoints(ToolSize size) const -> double {
    // Unedited legacy eraser presets store a radius, except for whiteout. An edited slot always stores its full width.
    const bool legacyEraserRadius = type == TOOL_ERASER && !presets->edited[size] &&
                                   getEraserType() != ERASER_TYPE_WHITEOUT;
    return getThickness(size) * (legacyEraserRadius ? 2.0 : 1.0);
}

auto Tool::getPresetWidthMm(ToolSize size) const -> double {
    if (!hasWidthPresets() || size < TOOL_SIZE_VERY_FINE || size > TOOL_SIZE_VERY_THICK) {
        return 0.0;
    }
    return getPresetPhysicalWidthInPoints(size) / pointsPerMm;
}

bool Tool::setPresetWidthMm(ToolSize size, double widthMm) {
    if (!hasWidthPresets() || size < TOOL_SIZE_VERY_FINE || size > TOOL_SIZE_VERY_THICK || !isValidWidthMm(widthMm)) {
        return false;
    }
    presets->points[size] = widthMm * pointsPerMm;
    presets->edited[size] = true;
    return true;
}

auto Tool::isDrawingTool() const -> bool {
    return this->type == TOOL_PEN || this->type == TOOL_HIGHLIGHTER || this->type == TOOL_ERASER;
}
