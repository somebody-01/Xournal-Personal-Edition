/*
 * Xournal++
 *
 * A tool
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>     // for array
#include <memory>
#include <optional>  // for optional
#include <string>    // for string

#include "control/ToolEnums.h"  // for ToolType, ToolCapabilities, ToolSize
#include "util/Color.h"         // for Color

#include "ToolBase.h"  // for ToolBase


class Tool: public ToolBase {
public:
    /**
     * @brief number of different sizes defined for tools with Size capability
     *
     */
    static constexpr int toolSizes = 5;

    Tool(std::string name, ToolType type, Color color, std::optional<std::array<double, Tool::toolSizes>> thickness);
    /**
     * @brief Construct a new Tool object based on another tool.
     * @param t tool to use as basis for new copy.
     */
    Tool(const Tool& t);
    ~Tool() override;

public:
    std::string getName() const;

    ToolType getToolType() const;

    bool hasCapability(ToolCapabilities cap) const;

    double getThickness(ToolSize size) const;
    double getThickness() const;
    double getPhysicalWidthInPoints() const;
    bool hasWidthPresets() const { return bool(presets); }
    double getPresetWidthMm(ToolSize size) const;
    bool setPresetWidthMm(ToolSize size, double widthMm);
    static constexpr double pointsPerMm = 72.0 / 25.4;

    /**
     * @brief Check whether the tool is a Drawing tool.
     * Drawing tools are considered all tools that directly change the canvas.
     * Right now these are:
     *  - Highlighter
     *  - Pen
     *  - Eraser
     *
     * @return true if tool is a drawing tool
     * @return false if tool is no drawing tool
     */
    bool isDrawingTool() const;

protected:
    void setCapability(ToolCapabilities capability, bool enabled);

private:
    void operator=(const Tool& t);
    double getPresetPhysicalWidthInPoints(ToolSize size) const;

private:
    std::string name;
    ToolType type;

    struct WidthPresets {
        std::array<double, toolSizes> points;
        std::array<bool, toolSizes> edited{};
    };
    // A stylus-button copy can use another preset or eraser mode while sharing the current slot definitions.
    std::shared_ptr<WidthPresets> presets;

    ToolCapabilities capabilities;

    friend class ToolHandler;
};
