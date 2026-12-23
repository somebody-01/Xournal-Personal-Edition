// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <cairo.h>
#include <glib.h>
#include <gtest/gtest.h>

#include "control/tools/TextStyle.h"
#include "control/xojfile/LoadHandler.h"
#include "control/xojfile/SaveHandler.h"
#include "model/Document.h"
#include "model/DocumentHandler.h"
#include "model/Stroke.h"
#include "model/Text.h"
#include "model/XojPage.h"
#include "undo/UndoAction.h"
#include "util/PathUtil.h"
#include "util/raii/CairoWrappers.h"
#include "view/TextView.h"

namespace {
constexpr Color ink(38, 86, 178);
constexpr Color accent(192, 54, 29);

TEST(TextStyle, UpdatesOnlyChosenPropertiesAndOnlyOnText) {
    auto page = std::make_shared<XojPage>(400, 400);
    auto* layer = page->getSelectedLayer();
    Text heading, body;
    heading.setFont(XojFont("Imported Family", 24));
    body.setFont(XojFont("Serif", 12));
    heading.setColor(ink);
    body.setColor(Color(accent.red, accent.green, accent.blue, 0));  // As read from a saved notebook.
    Stroke stroke;
    stroke.setColor(ink);
    EXPECT_FALSE(xoj::applyTextStyle({&body}, nullptr, accent, page, layer));

    // Changing a color must not substitute the dialog's fallback font for missing imported fonts.
    const std::vector<Element*> mixed{&heading, &stroke, &body};
    auto colorChange = xoj::applyTextStyle(mixed, nullptr, accent, page, layer);
    ASSERT_TRUE(colorChange);
    EXPECT_EQ(heading.getFontName(), "Imported Family");
    EXPECT_EQ(heading.getFontSize(), 24);
    EXPECT_EQ(heading.getColor(), accent);
    EXPECT_EQ(body.getFontName(), "Serif");
    EXPECT_EQ(stroke.getColor(), ink);

    body.setColor(ink);
    const XojFont chosen("Sans Bold", 16);
    auto fontChange = xoj::applyTextStyle(mixed, &chosen, std::nullopt, page, layer);
    ASSERT_TRUE(fontChange);
    EXPECT_EQ(heading.getFontName(), chosen.getName());
    EXPECT_EQ(heading.getColor(), accent);
    EXPECT_EQ(body.getFontSize(), chosen.getSize());
    EXPECT_EQ(body.getColor(), ink);
    EXPECT_FALSE(xoj::applyTextStyle({&stroke}, &chosen, accent, page, layer));
    EXPECT_EQ(stroke.getColor(), ink);
    EXPECT_FALSE(xoj::applyTextStyle(mixed, nullptr, std::nullopt, page, layer));
}

TEST(TextStyle, CombinedChangePersistsInSavedJournal) {
    DocumentHandler events;
    Document doc(&events);
    auto page = std::make_shared<XojPage>(400, 400);
    doc.addPage(page);
    auto* layer = page->getSelectedLayer();
    auto text = std::make_unique<Text>();
    text->setText("中文 Aa 123");
    text->setColor(ink);
    auto* selected = text.get();
    layer->addElement(std::move(text));

    const XojFont chosen("Microsoft YaHei Bold", 17.5);
    auto change = xoj::applyTextStyle({selected}, &chosen, accent, page, layer);
    ASSERT_TRUE(change);
    EXPECT_EQ(change->getClassName(), "GroupUndoAction");
    EXPECT_EQ(change->getPages(), std::vector<PageRef>{page});

    std::unique_ptr<gchar, decltype(&g_free)> dir(g_dir_make_tmp("xournal-style-XXXXXX", nullptr), g_free);
    ASSERT_TRUE(dir);
    const auto path = Util::fromGFilename(dir.get()) / "style.xopp";
    SaveHandler writer;
    writer.prepareSave(&doc, path);
    writer.saveTo(path);
    LoadHandler reader;
    auto saved = reader.loadDocument(path);
    fs::remove(path);
    fs::remove(path.parent_path());
    ASSERT_TRUE(writer.getErrorMessage().empty()) << writer.getErrorMessage();
    ASSERT_TRUE(saved) << reader.getLastError();
    ASSERT_EQ(saved->getPageCount(), 1u);
    const auto elements = saved->getPage(0)->getSelectedLayer()->getElementsView();
    ASSERT_EQ(elements.size(), 1u);
    const auto* reopened = dynamic_cast<const Text*>(elements.front());
    ASSERT_NE(reopened, nullptr);
    EXPECT_EQ(reopened->getText(), selected->getText());
    EXPECT_EQ(reopened->getFontName(), chosen.getName());
    EXPECT_EQ(reopened->getFontSize(), chosen.getSize());
    // LoadHandlerHelper drops the file's alpha byte. TextView renders the three RGB channels.
    EXPECT_EQ(reopened->getColor().red, accent.red);
    EXPECT_EQ(reopened->getColor().green, accent.green);
    EXPECT_EQ(reopened->getColor().blue, accent.blue);

    // Check the visible ink, independently of the installed font's glyph shapes and antialiasing.
    constexpr int width = 512, height = 128;
    std::vector<uint32_t> pixels(width * height);
    xoj::util::CairoSurfaceSPtr surface(cairo_image_surface_create_for_data(
                                               reinterpret_cast<unsigned char*>(pixels.data()), CAIRO_FORMAT_ARGB32,
                                               width, height, width * 4),
                                       xoj::util::adopt);
    xoj::util::CairoSPtr cr(cairo_create(surface.get()), xoj::util::adopt);
    cairo_scale(cr.get(), 3, 3);
    xoj::view::TextView(reopened).draw(xoj::view::Context::createDefault(cr.get()));
    ASSERT_EQ(cairo_status(cr.get()), CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(surface.get());
    EXPECT_NE(std::find(pixels.begin(), pixels.end(), static_cast<uint32_t>(accent)), pixels.end());
}
}  // namespace
