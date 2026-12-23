// SPDX-License-Identifier: GPL-2.0-or-later

#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include "control/tools/Selector.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/Image.h"
#include "model/Layer.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "model/XojPage.h"

TEST(RectangularSelector, CrossingSelectsWholeStrokeForMoving) {
    DocumentHandler handler;
    Document doc(&handler);
    auto page = std::make_shared<XojPage>(200, 200);
    doc.addPage(page);
    auto* layer = page->getSelectedLayer();
    auto line = std::make_unique<Stroke>();
    line->setWidth(2);
    line->setPointVector({{10, 50}, {90, 50}});
    auto* original = line.get();
    layer->addElement(std::move(line));

    // Reverse drag. Neither endpoint lies inside the rectangle.
    RectangularSelector selector(60, 60);
    selector.currentPos(40, 40);
    ASSERT_EQ(selector.finalize(page, false, &doc, 1.0), page->getSelectedLayerId());
    auto selected = layer->removeElementsAt(selector.releaseElements());
    ASSERT_EQ(selected.size(), 1u);
    ASSERT_EQ(selected.front().e.get(), original);
    selected.front().e->move(5, 10);
    ASSERT_EQ(original->getPointCount(), 2u);
    EXPECT_TRUE(original->getPoint(0).equalsPos({15, 60}));
    EXPECT_TRUE(original->getPoint(1).equalsPos({95, 60}));
}

TEST(RectangularSelector, IgnoresEmptySpaceWithinStrokeBounds) {
    RectangularSelector selector(40, 40);
    selector.currentPos(60, 60);
    Stroke stroke;
    stroke.setWidth(2);
    EXPECT_FALSE(stroke.isInSelection(&selector));
    stroke.setPointVector({{10, 10}, {90, 10}, {90, 90}, {10, 90}, {10, 10}});
    EXPECT_FALSE(stroke.isInSelection(&selector));
    stroke.setFill(255);
    EXPECT_TRUE(stroke.isInSelection(&selector));
}

TEST(RectangularSelector, TapJitterAtCrossingLeavesSelectionToSingleObjectPicker) {
    DocumentHandler handler;
    Document doc(&handler);
    auto page = std::make_shared<XojPage>(200, 200);
    doc.addPage(page);
    auto addLine = [&](Point p, Point q) {
        auto stroke = std::make_unique<Stroke>();
        stroke->setWidth(2);
        stroke->setPointVector({p, q});
        page->getSelectedLayer()->addElement(std::move(stroke));
    };
    addLine({10, 50}, {90, 50});
    addLine({50, 10}, {50, 90});

    auto selectedCount = [&](double movement, double zoom, bool multiLayer) {
        RectangularSelector selector(50, 50, multiLayer);
        selector.currentPos(50, 50 + movement);
        const auto layerId = selector.finalize(page, false, &doc, zoom);
        auto selected = selector.releaseElements();
        EXPECT_EQ(layerId, selected.empty() ? 0u : page->getSelectedLayerId());
        return selected.size();
    };
    EXPECT_EQ(selectedCount(0, 1, false), 0u);
    EXPECT_EQ(selectedCount(1, 1, false), 0u);  // One pixel of jitter over the crossing.
    EXPECT_EQ(selectedCount(1, 1, true), 0u);
    EXPECT_EQ(selectedCount(5, 1, false), 0u);
    EXPECT_EQ(selectedCount(5, 2, false), 2u);  // At 2x zoom the same motion reaches 10 pixels.
    EXPECT_EQ(selectedCount(20, 1, true), 2u);
}

TEST(RectangularSelector, UsesLocalInkWidthForDotsAndPressureSegments) {
    RectangularSelector selector(40, 40);
    selector.currentPos(60, 60);
    Stroke stroke;
    stroke.setWidth(8);
    stroke.addPoint({37, 50});
    EXPECT_TRUE(stroke.isInSelection(&selector));
    stroke.move(-2, 0);
    EXPECT_FALSE(stroke.isInSelection(&selector));

    // Only the first segment's ink reaches the selection's top edge.
    stroke.setPointVector({{10, 37, 8}, {90, 37, 2}, {170, 37}});
    EXPECT_TRUE(stroke.isInSelection(&selector));
    RectangularSelector thinPart(120, 40);
    thinPart.currentPos(140, 60);
    EXPECT_FALSE(stroke.isInSelection(&thinPart));

    // Highlighters are drawn with their fixed tool width even if pressure data was imported.
    stroke.setToolType(StrokeTool::HIGHLIGHTER);
    stroke.setPointVector({{10, 37, 2}, {90, 37}});
    EXPECT_TRUE(stroke.isInSelection(&selector));
}

TEST(RectangularSelector, RespectsStrokeEndCaps) {
    RectangularSelector selector(40, 40);
    selector.currentPos(60, 60);
    Stroke stroke;
    stroke.setWidth(8);
    stroke.setPointVector({{10, 50}, {37, 50}});
    stroke.setStrokeCapStyle(StrokeCapStyle::BUTT);
    EXPECT_FALSE(stroke.isInSelection(&selector));
    stroke.setStrokeCapStyle(StrokeCapStyle::ROUND);
    EXPECT_TRUE(stroke.isInSelection(&selector));

    // The corner of a square cap protrudes beyond the round one.
    stroke.move(0, -13);
    EXPECT_FALSE(stroke.isInSelection(&selector));
    stroke.setStrokeCapStyle(StrokeCapStyle::SQUARE);
    EXPECT_TRUE(stroke.isInSelection(&selector));
}

TEST(RectangularSelector, OverlapsTextOrImageWithoutEnclosingIt) {
    RectangularSelector selector(40, 40);
    selector.currentPos(60, 60);
    Text text;
    text.setText("Notebook");
    text.setX(59);
    text.setY(59);
    EXPECT_TRUE(text.isInSelection(&selector));
    text.move(2, 0);
    EXPECT_FALSE(text.isInSelection(&selector));

    Image image;
    image.setWidth(100);
    image.setHeight(100);
    EXPECT_TRUE(image.isInSelection(&selector));  // The selection is entirely inside the image.
    image.move(59, 59);
    EXPECT_TRUE(image.isInSelection(&selector));
    image.move(0, 2);
    EXPECT_FALSE(image.isInSelection(&selector));
}

TEST(LassoSelector, StillRequiresFullContainment) {
    LassoSelector lasso(40, 40);
    lasso.currentPos(40, 60);
    lasso.currentPos(60, 60);
    lasso.currentPos(60, 40);
    Stroke stroke;
    stroke.setWidth(2);
    stroke.setPointVector({{45, 50}, {55, 50}});
    EXPECT_TRUE(stroke.isInSelection(&lasso));
    stroke.addPoint({90, 50});
    EXPECT_FALSE(stroke.isInSelection(&lasso));
}
