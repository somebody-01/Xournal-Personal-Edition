// SPDX-License-Identifier: GPL-2.0-or-later
#include "GoodnotesText.h"

#include "config-features.h"

#ifdef ENABLE_QPDF
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glib.h>
#include <qpdf/DLL.h>
#if QPDF_MAJOR_VERSION == 11
#define POINTERHOLDER_TRANSITION 4
#endif
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFMatrix.hh>

#include "model/Text.h"

namespace {
using Object = QPDFObjectHandle;

Object key(Object object, const std::string& name) {
    return object.isDictionary() ? object.getKey(name) : Object::newNull();
}

// PDF text strings and PDF font-encoded drawing strings are different. Goodnotes' /Contents
// carries the original Unicode, including Chinese characters represented by one-byte subset
// glyphs in its appearance. Only use the glyph strings to discover visual line breaks.
std::string boxText(Object value) {
    if (!value.isString()) {
        return {};
    }
    const auto utf8 = value.getUTF8Value();
    if (utf8.empty() || utf8.size() > G_MAXINT || !g_utf8_validate(utf8.data(), utf8.size(), nullptr)) {
        return {};
    }
    std::string text;
    for (auto p = utf8.data(); p != utf8.data() + utf8.size();) {
        auto ch = g_utf8_get_char(p);
        auto end = g_utf8_next_char(p);
        if (ch == '\r' || ch == 0x2028 || ch == 0x2029) {
            text.push_back('\n');
            if (ch == '\r' && end != utf8.data() + utf8.size() && *end == '\n') {
                ++end;
            }
        } else if ((ch < 0x20 && ch != '\n' && ch != '\t') || ch == 0xfffe || ch == 0xffff) {
            return {};
        } else {
            text.append(p, static_cast<size_t>(end - p));
        }
        p = end;
    }
    return text;
}

std::string fontFamily(std::string name) {
    if (!name.empty() && name.front() == '/') {
        name.erase(0, 1);
    }
    if (name.size() > 7 && name[6] == '+' &&
        std::all_of(name.begin(), name.begin() + 6, [](char c) { return c >= 'A' && c <= 'Z'; })) {
        name.erase(0, 7);
    }
    const bool bold = name.find("Bold") != std::string::npos;
    const bool italic = name.find("Italic") != std::string::npos || name.find("Oblique") != std::string::npos;
    std::string family = name.substr(0, name.find('-'));
    if (family == "PingFangSC") {
        family = "PingFang SC,Microsoft YaHei,Noto Sans CJK SC";
    } else if (family.starts_with("Times")) {
        family = "Times New Roman,Serif";
    } else if (family.starts_with("Helvetica") || family.starts_with("Arial")) {
        family = "Helvetica Neue,Arial,Sans";
    } else if (family.starts_with("Courier")) {
        family = "Courier New,Monospace";
    } else if (family.empty() || !g_utf8_validate(family.c_str(), -1, nullptr)) {
        family = "Sans";
    }
    if (bold) {
        family += " Bold";
    }
    if (italic) {
        family += " Italic";
    }
    return family;
}

// Map the transformed form BBox into the annotation rectangle, then into the displayed page.
// The page may rotate a sideways PDF text matrix back upright.
std::optional<QPDFMatrix> displayMatrix(Object form, int rotation, double x, double y, double w, double h) {
    auto bbox = form.getKey("/BBox");
    auto matrix = form.getKey("/Matrix");
    if (!bbox.isRectangle() || !(matrix.isNull() || matrix.isMatrix())) {
        return {};
    }
    QPDFMatrix local;
    if (matrix.isMatrix()) {
        local = QPDFMatrix(matrix.getArrayAsMatrix());
    }
    const auto b = local.transformRectangle(bbox.getArrayAsRectangle());
    const double bw = b.urx - b.llx;
    const double bh = b.ury - b.lly;
    if (!(std::isfinite(bw) && bw > 0 && std::isfinite(bh) && bh > 0)) {
        return {};
    }
    QPDFMatrix out;
    switch (rotation) {
        case 0:
            out = QPDFMatrix(w / bw, 0, 0, -h / bh, x, y + h);
            break;
        case 90:
            out = QPDFMatrix(0, h / bw, w / bh, 0, x, y);
            break;
        case 180:
            out = QPDFMatrix(-w / bw, 0, 0, h / bh, x + w, y);
            break;
        case 270:
            out = QPDFMatrix(0, -h / bw, -w / bh, 0, x + w, y + h);
            break;
        default:
            return {};
    }
    out.translate(-b.llx, -b.lly);
    out.concat(local);
    return out;
}

struct Line {
    double left;
    double baseline;
    size_t glyphs;
};

struct Style {
    Color color = Color(0, 0, 0);
    std::string font = "Sans";
    double size = 0;
};

struct State {
    QPDFMatrix matrix;
    Style style;
    size_t glyphBytes = 0;
    size_t components = 1;
    double leading = 0;
};

// Interpret the small text/graphics subset used by Goodnotes. A path fill, a nested drawing
// or vertical text cannot be represented by one native Text.
class TextAppearance final: public Object::ParserCallbacks {
public:
    TextAppearance(Object resources, const QPDFMatrix& matrix, Object::Rectangle bounds = {}):
            resources(resources), bounds(bounds) {
        state.matrix = matrix;
    }

    void handleObject(Object token) override {
        if (!token.isOperator()) {
            args.push_back(token);
            if (args.size() > 6) {
                reject();
            }
            return;
        }
        if (!apply(token.getOperatorValue())) {
            reject();
        }
        args.clear();
    }
    void handleEOF() override {}

    bool valid = true;
    std::optional<Style> style;
    std::vector<Line> lines;
    bool countsKnown = true;
    const Style& defaultStyle() const { return state.style; }

private:
    bool numbers(size_t count) {
        if (args.size() != count) {
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            if (!args[i].isNumber() || !std::isfinite(v[i] = args[i].getNumericValue())) {
                return false;
            }
        }
        return true;
    }

    bool fillColor(size_t components) {
        if (!numbers(components) || !(components == 1 || components == 3 || components == 4)) {
            return false;
        }
        auto channel = [&](size_t n) {
            double c = v[components == 1 ? 0 : n];
            if (components == 4) {
                c = (1 - c) * (1 - v[3]);
            }
            return static_cast<uint8_t>(std::lround(255 * std::clamp(c, 0., 1.)));
        };
        state.style.color = Color(channel(0), channel(1), channel(2), state.style.color.alpha);
        state.components = components;
        return true;
    }

    bool colorSpace() {
        if (args.size() != 1 || !args[0].isName()) {
            return false;
        }
        const auto name = args[0].getName();
        auto space = key(key(resources, "/ColorSpace"), name);
        if (space.isArray() && space.getArrayNItems() >= 2 && space.getArrayItem(0).isNameAndEquals("/ICCBased") &&
            space.getArrayItem(1).isStream()) {
            auto n = space.getArrayItem(1).getDict().getKey("/N");
            state.components = n.isInteger() ? n.getIntValue() : 0;
        } else {
            const auto cs = space.isName() ? space.getName() : name;
            if (cs == "/DeviceGray")
                state.components = 1;
            else if (cs == "/DeviceRGB")
                state.components = 3;
            else if (cs == "/DeviceCMYK")
                state.components = 4;
            else
                return false;
        }
        return true;
    }

    bool selectFont() {
        if (args.size() != 2 || !args[0].isName() || !args[1].isNumber()) {
            return false;
        }
        auto name = args[0].getName();
        auto font = key(key(resources, "/Font"), name);
        auto base = key(font, "/BaseFont");
        state.style.font = fontFamily(base.isName() ? base.getName() : name);
        state.style.size = args[1].getNumericValue();
        state.glyphBytes = 1;
        if (key(font, "/Subtype").isNameAndEquals("/Type0")) {
            auto encoding = key(font, "/Encoding");
            if (encoding.isNameAndEquals("/Identity-V"))
                return false;
            state.glyphBytes = encoding.isNameAndEquals("/Identity-H") ? 2 : 0;
        }
        return std::isfinite(state.style.size);
    }

    bool recordRun(Object shown) {
        size_t bytes = 0;
        if (shown.isString()) {
            bytes = shown.getStringValue().size();
        } else if (shown.isArray()) {
            for (auto part: shown.getArrayAsVector()) {
                if (part.isString())
                    bytes += part.getStringValue().size();
                else if (!part.isNumber())
                    return false;
            }
        } else {
            return false;
        }
        if (bytes == 0)
            return true;
        QPDFMatrix m = state.matrix;
        m.concat(textMatrix);
        const double scale = m.a;
        if (!(scale > 0 && std::isfinite(m.e) && std::isfinite(m.f)) || std::abs(m.b) > scale * .01 ||
            std::abs(m.c) > scale * .01 || std::abs(m.d + scale) > scale * .04) {
            return false;  // Text::rotate is currently unimplemented.
        }
        Style run = state.style;
        run.size *= scale;
        if (!(std::isfinite(run.size) && run.size > 0 && run.size < G_MAXINT / PANGO_SCALE))
            return false;
        if (style && style->color != run.color) {
            return false;
        }
        // Native Text has one font size for the entire box. Some Goodnotes documents contain
        // links and pasted passages in a second size. Use the size of the most text while
        // keeping it all in one editable box. Font subsets for different scripts share a size.
        auto glyphs = state.glyphBytes ? bytes / state.glyphBytes : bytes;
        auto sizeKey = std::llround(run.size * 100.);
        auto& weight = weights[sizeKey];
        weight += glyphs;
        if (!style || weight > largestWeight) {
            if (!style || std::llround(style->size * 100.) != sizeKey) {
                style = run;
            }
            largestWeight = weight;
        }
        // Core Text splits the same line into separate drawing commands for CJK and Latin
        // fallback fonts. They belong in the same editable box and share their baseline.
        if (lines.empty() || std::abs(lines.back().baseline - m.f) > run.size * .2) {
            if (!lines.empty() && m.f < lines.back().baseline)
                return false;
            lines.push_back({m.e, m.f, 0});
        }
        lines.back().left = std::min(lines.back().left, m.e);
        if (!state.glyphBytes || bytes % state.glyphBytes) {
            countsKnown = false;
        } else {
            lines.back().glyphs += bytes / state.glyphBytes;
        }
        return true;
    }

    bool apply(const std::string& op) {
        if (op == "q") {
            stack.push_back(state);
            return true;
        }
        if (op == "Q") {
            if (stack.empty())
                return false;
            state = stack.back();
            stack.pop_back();
            return true;
        }
        if (op == "BT") {
            textMatrix = QPDFMatrix();
            return true;
        }
        if (op == "ET")
            return true;
        if (op == "n") {
            clip.reset();
            return true;
        }
        if (op == "re") {
            if (clip || !numbers(4))
                return false;
            clip = state.matrix.transformRectangle({v[0], v[1], v[0] + v[2], v[1] + v[3]});
            return true;
        }
        if (op == "W" || op == "W*") {
            // Goodnotes clips its form to the annotation bounds. A smaller arbitrary clip
            // could deliberately hide parts of the text; leave that appearance on the PDF.
            return clip && clip->llx <= bounds.llx + .02 && clip->lly <= bounds.lly + .02 &&
                   clip->urx >= bounds.urx - .02 && clip->ury >= bounds.ury - .02;
        }
        if (op == "cs")
            return colorSpace();
        if (op == "sc" || op == "scn")
            return fillColor(state.components);
        if (op == "g")
            return fillColor(1);
        if (op == "rg")
            return fillColor(3);
        if (op == "k")
            return fillColor(4);
        if (op == "Tf")
            return selectFont();
        if (op == "Tm" || op == "cm") {
            if (!numbers(6))
                return false;
            QPDFMatrix m(v[0], v[1], v[2], v[3], v[4], v[5]);
            if (op == "Tm")
                textMatrix = m;
            else
                state.matrix.concat(m);
            return true;
        }
        if (op == "TD" || op == "Td") {
            if (!numbers(2))
                return false;
            if (op == "TD")
                state.leading = -v[1];
            textMatrix.translate(v[0], v[1]);
            return true;
        }
        if (op == "TL") {
            if (!numbers(1))
                return false;
            state.leading = v[0];
            return true;
        }
        if (op == "T*" || op == "'") {
            textMatrix.translate(0, -state.leading);
            return op == "T*" || (args.size() == 1 && recordRun(args[0]));
        }
        if (op == "Tj" || op == "TJ")
            return args.size() == 1 && recordRun(args[0]);
        if (op == "Tc" || op == "Tw")
            return numbers(1);
        if (op == "Tr" || op == "Ts")
            return numbers(1) && v[0] == 0;
        if (op == "Tz")
            return numbers(1) && v[0] == 100;
        return false;
    }

    void reject() {
        valid = false;
        terminateParsing();
    }

    Object resources;
    Object::Rectangle bounds;
    std::optional<Object::Rectangle> clip;
    std::map<long long, size_t> weights;
    size_t largestWeight = 0;
    State state;
    std::vector<State> stack;
    QPDFMatrix textMatrix;
    std::vector<Object> args;
    std::array<double, 6> v{};
};

// XOPP text has explicit newlines but no wrap width. Insert missing soft line breaks without
// changing any Unicode character, space or explicit blank line from the author's text.
std::string visualLines(const std::string& text, const TextAppearance& appearance) {
    if (!appearance.countsKnown || appearance.lines.size() < 2)
        return text;

    std::vector<std::string_view> paragraphs;
    size_t nonempty = 0;
    size_t start = 0;
    while (true) {
        auto end = text.find('\n', start);
        auto paragraph = std::string_view(text).substr(start, end - start);
        paragraphs.push_back(paragraph);
        if (!paragraph.empty())
            ++nonempty;
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    if (nonempty > appearance.lines.size())
        return text;

    std::string formatted;
    size_t line = 0;
    for (size_t i = 0; i < paragraphs.size(); ++i) {
        if (i)
            formatted.push_back('\n');
        auto paragraph = paragraphs[i];
        if (paragraph.empty())
            continue;
        --nonempty;
        const size_t limit = appearance.lines.size() - nonempty;
        if (line >= limit)
            return text;
        const size_t length = g_utf8_strlen(paragraph.data(), paragraph.size());
        const size_t first = line;
        size_t glyphs = appearance.lines[line++].glyphs;
        const auto distance = [length](size_t n) { return n > length ? n - length : length - n; };
        while (line < limit && distance(glyphs + appearance.lines[line].glyphs) < distance(glyphs)) {
            glyphs += appearance.lines[line++].glyphs;
        }
        // A font ligature or an unpainted trailing space can mean one fewer glyph in a
        // paragraph. Its logical newline anchors the *following* paragraphs exactly.
        if (distance(glyphs) > 1)
            return text;
        if (glyphs != length || line == first + 1) {
            formatted.append(paragraph);
            continue;
        }
        const char* p = paragraph.data();
        for (size_t j = first; j < line; ++j) {
            const char* end = g_utf8_offset_to_pointer(p, static_cast<glong>(appearance.lines[j].glyphs));
            if (j != first)
                formatted.push_back('\n');
            formatted.append(p, static_cast<size_t>(end - p));
            p = end;
        }
    }
    return line == appearance.lines.size() ? formatted : text;
}
}  // namespace

auto goodnotes::importTextBox(Object annotation, int rotation, double x, double y, double width, double height)
        -> std::unique_ptr<Text> {
    auto content = boxText(key(annotation, "/Contents"));
    if (content.empty() || !key(annotation, "/Subtype").isNameAndEquals("/FreeText"))
        return {};
    double left = x, top = y;
    double availableWidth = width;
    int alignment = 0;
    Style style;
    auto appearanceDictionary = key(annotation, "/AP");
    auto appearance = key(appearanceDictionary, "/N");
    if (appearance.isStream()) {
        auto form = appearance.getDict();
        auto matrix = displayMatrix(form, rotation, x, y, width, height);
        if (!matrix || !form.getKey("/Group").isNull())
            return {};
        TextAppearance draw(form.getKey("/Resources"), *matrix, {x, y, x + width, y + height});
        appearance.parseAsContents(&draw);
        if (!draw.valid || !draw.style || draw.lines.empty())
            return {};
        style = *draw.style;
        content = visualLines(content, draw);
        left = draw.lines.front().left;
        top = draw.lines.front().baseline;
    } else {
        // Viewers synthesize a default appearance for plain FreeText missing its /AP.
        auto da = key(annotation, "/DA");
        auto border = key(annotation, "/Border");
        auto boxRotation = key(annotation, "/Rotate");
        if (!appearanceDictionary.isNull() || !da.isString() || rotation ||
            (!boxRotation.isNull() && (!boxRotation.isInteger() || boxRotation.getIntValue() % 360 != 0)) ||
            !key(annotation, "/RC").isNull() || !key(annotation, "/C").isNull() || !key(annotation, "/CL").isNull() ||
            !key(annotation, "/BS").isNull() ||
            (border.isArray() && border.getArrayNItems() >= 3 && border.getArrayItem(2).isNumber() &&
             border.getArrayItem(2).getNumericValue() != 0))
            return {};
        QPDF scratch;
        scratch.emptyPDF();
        TextAppearance defaults(Object::newNull(), QPDFMatrix());
        scratch.newStream(da.getStringValue()).parseAsContents(&defaults);
        style = defaults.defaultStyle();
        if (!defaults.valid || !(style.size > 0 && style.size < G_MAXINT / PANGO_SCALE))
            return {};
        auto inset = key(annotation, "/RD");
        if (inset.isArray() && inset.getArrayNItems() == 4) {
            auto l = inset.getArrayItem(0), t = inset.getArrayItem(3), r = inset.getArrayItem(2);
            if (!l.isNumber() || !t.isNumber() || !r.isNumber())
                return {};
            left += l.getNumericValue();
            top += t.getNumericValue();
            availableWidth -= l.getNumericValue() + r.getNumericValue();
        }
        auto q = key(annotation, "/Q");
        if (!q.isNull()) {
            if (!q.isInteger() || q.getIntValue() < 0 || q.getIntValue() > 2)
                return {};
            alignment = static_cast<int>(q.getIntValue());
        }
    }
    auto alpha = key(annotation, "/CA");
    if (!alpha.isNull()) {
        if (!alpha.isNumber() || !(alpha.getNumericValue() > 0 && alpha.getNumericValue() <= 1))
            return {};
        style.color.alpha = static_cast<uint8_t>(std::lround(alpha.getNumericValue() * 255));
    }
    auto native = std::make_unique<Text>();
    native->setFont(XojFont(style.font, style.size));
    native->setColor(style.color);
    native->setText(std::move(content));
    if (appearance.isStream()) {
        auto layout = native->createPangoLayout();
        pango_layout_set_text(layout.get(), native->getText().c_str(), -1);
        auto* iter = pango_layout_get_iter(layout.get());
        // The PDF baseline is for the first painted line; /Contents may start with blank lines.
        for (char ch: native->getText()) {
            if (ch != '\n' || !pango_layout_iter_next_line(iter))
                break;
        }
        top -= static_cast<double>(pango_layout_iter_get_baseline(iter)) / PANGO_SCALE;
        pango_layout_iter_free(iter);
    } else if (alignment) {
        if (native->getText().find('\n') != std::string::npos)
            return {};
        left += (availableWidth - native->getElementWidth()) * (alignment == 1 ? .5 : 1.);
    }
    native->setX(left);
    native->setY(top);
    return native;
}
#endif
