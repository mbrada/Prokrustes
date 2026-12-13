// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render/pdf_cmyk.h"

#ifdef PK_WITH_QPDF
#include "render/pdf_pages.h"

#include <QCryptographicHash>

#include <qpdf/Buffer.hh>
#include <qpdf/Constants.h>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjGen.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#endif

namespace pk::render {

bool spotColoursAgree(const std::map<QByteArray, QByteArray> &a,
                      const std::map<QByteArray, QByteArray> &b)
{
    for (const auto &[name, definition] : a) {
        const auto found = b.find(name);
        if (found != b.end() && found->second != definition)
            return false;
    }
    return true;
}

#ifdef PK_WITH_QPDF

namespace {

using Obstacle = PdfCmykObstacle;

// Ends the check at the first obstacle found.
struct Found
{
    Obstacle obstacle;
};

[[noreturn]] void stop(Obstacle obstacle)
{
    throw Found{obstacle};
}

// The limits of PDF 1.6 (PDF Reference 1.6, appendix C), on which PDF/X-4 is built.
constexpr size_t kMaxNameBytes = 127;
constexpr size_t kMaxStringBytes = 32767;
constexpr long long kMaxInteger = 2147483647;
constexpr size_t kMaxColourants = 32; // of DeviceN
// The nesting of q in a content stream; placing the page as a form takes one more.
constexpr int kMaxSaves = 28 - 1;
// Objects nested deeper than this, such as forms in forms, are not followed.
constexpr int kMaxNesting = 64;

// Which families of colour spaces may stand in a place, besides DeviceGray, DeviceCMYK,
// CalGray, CalRGB and ICCBased, which may stand anywhere.
enum Families : unsigned {
    kPattern = 1,
    kIndexed = 2,
    kSpot = 4, // Separation and DeviceN
    kLab = 8,
};
constexpr unsigned kPaintFamilies = kPattern | kIndexed | kSpot | kLab;
constexpr unsigned kImageFamilies = kIndexed | kSpot | kLab;
// The alternate of a spot colour, an ICC profile or DeviceN's process colours: no special
// colour space (Pattern, Indexed, Separation, DeviceN).
constexpr unsigned kAlternateFamilies = kLab;
// A transparency group's blending space: device, CalGray, CalRGB or ICC-based only.
constexpr unsigned kBlendingFamilies = 0;

bool isKnownOperator(const std::string &op)
{
    // PDF 1.6, appendix A, without the deprecated PS.
    static const std::set<std::string> known = {
        "b",  "B",  "b*", "B*", "BDC", "BI", "BMC", "BT", "BX", "c",  "cm", "CS", "cs",
        "d",  "d0", "d1", "Do", "DP",  "EI", "EMC", "ET", "EX", "f",  "F",  "f*", "G",
        "g",  "gs", "h",  "i",  "ID",  "j",  "J",   "K",  "k",  "l",  "m",  "M",  "MP",
        "n",  "q",  "Q",  "re", "RG",  "rg", "ri",  "s",  "S",  "SC", "sc", "SCN", "scn",
        "sh", "T*", "Tc", "Td", "TD",  "Tf", "Tj",  "TJ", "TL", "Tm", "Tr", "Ts", "Tw",
        "Tz", "v",  "w",  "W",  "W*",  "y",  "'",   "\"",
    };
    return known.count(op) > 0;
}

bool isRenderingIntent(const std::string &name)
{
    return name == "/AbsoluteColorimetric" || name == "/RelativeColorimetric"
           || name == "/Saturation" || name == "/Perceptual";
}

bool isBlendMode(const std::string &name)
{
    static const std::set<std::string> modes = {
        "/Normal",    "/Compatible", "/Multiply",   "/Screen",     "/Overlay",
        "/Darken",    "/Lighten",    "/ColorDodge", "/ColorBurn",  "/HardLight",
        "/SoftLight", "/Difference", "/Exclusion",  "/Hue",        "/Saturation",
        "/Color",     "/Luminosity",
    };
    return modes.count(name) > 0;
}

// The filters a stream may have: those of PDF that qpdf and every reader decode, without
// LZW, which PDF/X has been wary of, and Crypt, which belongs to encryption.
bool isStreamFilter(const std::string &name)
{
    return name == "/FlateDecode" || name == "/ASCIIHexDecode" || name == "/ASCII85Decode"
           || name == "/RunLengthDecode" || name == "/CCITTFaxDecode" || name == "/DCTDecode"
           || name == "/JBIG2Decode" || name == "/JPXDecode";
}

// Those of an inline image, which may be abbreviated, and has neither JBIG2 nor JPEG 2000.
bool isInlineFilter(const std::string &name)
{
    return name == "/FlateDecode" || name == "/Fl" || name == "/ASCIIHexDecode"
           || name == "/AHx" || name == "/ASCII85Decode" || name == "/A85"
           || name == "/RunLengthDecode" || name == "/RL" || name == "/CCITTFaxDecode"
           || name == "/CCF" || name == "/DCTDecode" || name == "/DCT";
}

bool isUtf8(std::string_view text)
{
    size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<std::uint32_t>(static_cast<unsigned char>(text[i]));
        size_t more = 0;
        std::uint32_t code = lead;
        std::uint32_t least = 0;
        if (lead < 0x80) {
            ++i;
            continue;
        }
        if ((lead & 0xe0) == 0xc0) {
            more = 1;
            code = lead & 0x1f;
            least = 0x80;
        } else if ((lead & 0xf0) == 0xe0) {
            more = 2;
            code = lead & 0x0f;
            least = 0x800;
        } else if ((lead & 0xf8) == 0xf0) {
            more = 3;
            code = lead & 0x07;
            least = 0x10000;
        } else {
            return false;
        }
        if (i + more >= text.size())
            return false;
        for (size_t k = 1; k <= more; ++k) {
            const auto next = static_cast<std::uint32_t>(static_cast<unsigned char>(text[i + k]));
            if ((next & 0xc0) != 0x80)
                return false;
            code = (code << 6) | (next & 0x3f);
        }
        if (code < least || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            return false;
        i += more + 1;
    }
    return true;
}

bool isTrue(QPDFObjectHandle value)
{
    return value.isBool() && value.getBoolValue();
}

// Walks everything a page could paint with, and stops at the first obstacle.
class Scan
{
public:
    // The spot colours found, as PdfCmykCheck::spots holds them.
    std::map<QByteArray, QByteArray> spots;

    void checkPage(QPDFPageObjectHelper &page)
    {
        QPDFObjectHandle object = page.getObjectHandle();
        checkGroup(object.getKey("/Group"));
        QPDFObjectHandle resources = page.getAttribute("/Resources", false);
        checkResources(resources);
        QPDFObjectHandle contents = object.getKey("/Contents");
        if (!contents.isNull())
            checkContent(contents, resources);
    }

    // A content stream, or an array of them, drawn with `resources`.
    void checkContent(QPDFObjectHandle streams, QPDFObjectHandle resources);

    void checkResources(QPDFObjectHandle resources)
    {
        if (resources.isNull())
            return;
        if (!resources.isDictionary())
            stop(Obstacle::Unreadable);
        // Shared resources are looked at once; they hold no content of their own.
        if (resources.isIndirect() && !m_resources.insert(resources.getObjGen()).second)
            return;
        const Depth depth(*this);
        for (auto category : resources.ditems()) {
            const std::string &kind = category.first;
            QPDFObjectHandle entries = category.second;
            if (!entries.isDictionary())
                continue;
            for (auto entry : entries.ditems()) {
                checkName(entry.first);
                QPDFObjectHandle value = entry.second;
                // What is being looked at may well be among the resources it uses; only
                // using itself is a loop.
                if (isOpen(value))
                    continue;
                if (kind == "/ColorSpace")
                    checkColourSpace(value, kPaintFamilies);
                else if (kind == "/Pattern")
                    checkPattern(value, resources);
                else if (kind == "/Shading")
                    checkShading(value);
                else if (kind == "/XObject")
                    checkXObject(value, resources);
                else if (kind == "/Font")
                    checkFont(value, resources);
                else if (kind == "/ExtGState")
                    checkGraphicsState(value, resources);
                else if (kind == "/Properties")
                    checkProperties(value);
            }
        }
    }

    void checkColourSpace(QPDFObjectHandle space, unsigned families)
    {
        const Depth depth(*this);
        if (space.isIndirect() && !m_spaces.insert({space.getObjGen(), families}).second)
            return;
        if (space.isName()) {
            checkDeviceSpace(space.getName(), families);
            return;
        }
        if (!space.isArray() || space.getArrayNItems() < 1 || !space.getArrayItem(0).isName())
            stop(Obstacle::Unreadable);
        const std::string family = space.getArrayItem(0).getName();
        const int items = space.getArrayNItems();
        if (items == 1) {
            checkDeviceSpace(family, families);
        } else if (family == "/CalGray" || family == "/CalRGB" || family == "/Lab") {
            if (family == "/Lab" && !(families & kLab))
                stop(Obstacle::ColourSpace);
            if (!space.getArrayItem(1).isDictionary())
                stop(Obstacle::Unreadable);
        } else if (family == "/ICCBased") {
            checkIccProfile(space.getArrayItem(1));
        } else if (family == "/Indexed") {
            if (!(families & kIndexed))
                stop(Obstacle::ColourSpace);
            if (items != 4)
                stop(Obstacle::Unreadable);
            checkColourSpace(space.getArrayItem(1), kSpot | kLab);
            checkLookup(space.getArrayItem(3));
        } else if (family == "/Separation") {
            if (!(families & kSpot))
                stop(Obstacle::ColourSpace);
            checkSeparation(space);
        } else if (family == "/DeviceN") {
            if (!(families & kSpot))
                stop(Obstacle::ColourSpace);
            checkDeviceN(space);
        } else if (family == "/Pattern") {
            if (!(families & kPattern))
                stop(Obstacle::ColourSpace);
            checkColourSpace(space.getArrayItem(1), kIndexed | kSpot | kLab);
        } else {
            checkDeviceSpace(family, families);
        }
    }

    // A colour space named in content (cs, CS): a device space, or one of `resources`.
    void checkNamedColourSpace(const std::string &name, QPDFObjectHandle resources)
    {
        if (name == "/DeviceGray" || name == "/DeviceCMYK" || name == "/DeviceRGB"
            || name == "/Pattern")
            checkDeviceSpace(name, kPaintFamilies);
        else
            checkColourSpace(resource(resources, "/ColorSpace", name), kPaintFamilies);
    }

    // The colour space of an inline image, which may be abbreviated.
    void checkInlineColourSpace(QPDFObjectHandle space, QPDFObjectHandle resources)
    {
        if (space.isName()) {
            const std::string name = space.getName();
            if (name == "/G" || name == "/DeviceGray" || name == "/CMYK" || name == "/DeviceCMYK"
                || name == "/RGB" || name == "/DeviceRGB")
                checkDeviceSpace(expandedSpace(name), kImageFamilies);
            else if (name == "/I" || name == "/Indexed")
                stop(Obstacle::Unreadable);
            else
                checkColourSpace(resource(resources, "/ColorSpace", name), kImageFamilies);
            return;
        }
        if (space.isArray() && space.getArrayNItems() == 4
            && (space.getArrayItem(0).isNameAndEquals("/I")
                || space.getArrayItem(0).isNameAndEquals("/Indexed"))) {
            QPDFObjectHandle base = space.getArrayItem(1);
            if (base.isName())
                checkDeviceSpace(expandedSpace(base.getName()), kSpot | kLab);
            else
                checkColourSpace(base, kSpot | kLab);
            checkLookup(space.getArrayItem(3));
            return;
        }
        checkColourSpace(space, kImageFamilies);
    }

    void checkXObject(QPDFObjectHandle xobject, QPDFObjectHandle context)
    {
        if (!xobject.isStream())
            stop(Obstacle::Unreadable);
        const Visit visit(*this, xobject);
        if (!visit)
            return;
        checkStream(xobject);
        QPDFObjectHandle dictionary = xobject.getDict();
        if (dictionary.hasKey("/OC"))
            stop(Obstacle::OptionalContent);
        if (dictionary.hasKey("/OPI"))
            stop(Obstacle::Unsupported);
        QPDFObjectHandle subtype = dictionary.getKey("/Subtype");
        if (subtype.isNameAndEquals("/Image"))
            checkImage(xobject);
        else if (subtype.isNameAndEquals("/Form"))
            checkForm(xobject, context);
        else
            stop(Obstacle::Unsupported); // PostScript XObjects and the like
    }

    void checkPattern(QPDFObjectHandle pattern, QPDFObjectHandle context)
    {
        const Visit visit(*this, pattern);
        if (!visit)
            return;
        QPDFObjectHandle dictionary = pattern.isStream() ? pattern.getDict() : pattern;
        if (!dictionary.isDictionary())
            stop(Obstacle::Unreadable);
        QPDFObjectHandle type = dictionary.getKey("/PatternType");
        if (!type.isInteger())
            stop(Obstacle::Unreadable);
        if (type.getIntValue() == 1) {
            // Tiling: a content stream of its own.
            if (!pattern.isStream())
                stop(Obstacle::Unreadable);
            checkStream(pattern);
            QPDFObjectHandle own = dictionary.getKey("/Resources");
            checkResources(own);
            checkContent(pattern, own.isDictionary() ? own : context);
        } else if (type.getIntValue() == 2) {
            checkShading(dictionary.getKey("/Shading"));
            QPDFObjectHandle state = dictionary.getKey("/ExtGState");
            if (!state.isNull())
                checkGraphicsState(state, context);
        } else {
            stop(Obstacle::Unsupported);
        }
    }

    void checkShading(QPDFObjectHandle shading)
    {
        const Visit visit(*this, shading);
        if (!visit)
            return;
        QPDFObjectHandle dictionary = shading.isStream() ? shading.getDict() : shading;
        if (!dictionary.isDictionary())
            stop(Obstacle::Unreadable);
        if (shading.isStream())
            checkStream(shading);
        QPDFObjectHandle type = dictionary.getKey("/ShadingType");
        if (!type.isInteger() || type.getIntValue() < 1 || type.getIntValue() > 7)
            stop(Obstacle::Unsupported);
        QPDFObjectHandle space = dictionary.getKey("/ColorSpace");
        if (space.isNull())
            stop(Obstacle::Unreadable);
        checkColourSpace(space, kImageFamilies);
        QPDFObjectHandle function = dictionary.getKey("/Function");
        if (!function.isNull())
            checkFunction(function);
    }

    void checkFont(QPDFObjectHandle font, QPDFObjectHandle context)
    {
        if (!font.isDictionary())
            stop(Obstacle::Unreadable);
        const Visit visit(*this, font);
        if (!visit)
            return;
        QPDFObjectHandle subtype = font.getKey("/Subtype");
        checkOptionalStream(font.getKey("/ToUnicode"));
        if (subtype.isNameAndEquals("/Type0")) {
            QPDFObjectHandle descendants = font.getKey("/DescendantFonts");
            if (!descendants.isArray() || descendants.getArrayNItems() != 1)
                stop(Obstacle::Unreadable);
            QPDFObjectHandle descendant = descendants.getArrayItem(0);
            if (!descendant.isDictionary())
                stop(Obstacle::Unreadable);
            checkFontProgram(descendant.getKey("/FontDescriptor"));
            checkOptionalStream(descendant.getKey("/CIDToGIDMap"));
            checkOptionalStream(font.getKey("/Encoding"));
        } else if (subtype.isNameAndEquals("/Type1") || subtype.isNameAndEquals("/MMType1")
                   || subtype.isNameAndEquals("/TrueType")) {
            checkFontProgram(font.getKey("/FontDescriptor"));
        } else if (subtype.isNameAndEquals("/Type3")) {
            // Glyphs drawn by content streams, with the font's resources or else those of
            // where it is used.
            QPDFObjectHandle own = font.getKey("/Resources");
            checkResources(own);
            QPDFObjectHandle glyphs = font.getKey("/CharProcs");
            if (!glyphs.isDictionary())
                stop(Obstacle::Unreadable);
            for (auto glyph : glyphs.ditems()) {
                if (!glyph.second.isStream())
                    stop(Obstacle::Unreadable);
                checkContent(glyph.second, own.isDictionary() ? own : context);
            }
        } else {
            stop(Obstacle::Font);
        }
    }

    void checkGraphicsState(QPDFObjectHandle state, QPDFObjectHandle context)
    {
        if (!state.isDictionary())
            stop(Obstacle::Unreadable);
        const Visit visit(*this, state);
        if (!visit)
            return;
        // Transfer functions, halftones, black generation and undercolour removal belong
        // to the press, not to the file.
        for (const char *key : {"/TR", "/BG", "/UCR", "/HTP"}) {
            if (!state.getKey(key).isNull())
                stop(Obstacle::GraphicsState);
        }
        for (const char *key : {"/TR2", "/BG2", "/UCR2", "/HT"}) {
            QPDFObjectHandle value = state.getKey(key);
            if (!value.isNull() && !value.isNameAndEquals("/Default"))
                stop(Obstacle::GraphicsState);
        }
        QPDFObjectHandle blend = state.getKey("/BM");
        if (blend.isName()) {
            checkBlendMode(blend);
        } else if (blend.isArray()) {
            for (QPDFObjectHandle mode : blend.getArrayAsVector())
                checkBlendMode(mode);
        } else if (!blend.isNull()) {
            stop(Obstacle::Unreadable);
        }
        QPDFObjectHandle mask = state.getKey("/SMask");
        if (mask.isDictionary())
            checkSoftMask(mask, context);
        else if (!mask.isNull() && !mask.isNameAndEquals("/None"))
            stop(Obstacle::Unreadable);
        QPDFObjectHandle font = state.getKey("/Font");
        if (font.isArray() && font.getArrayNItems() == 2)
            checkFont(font.getArrayItem(0), context);
        else if (!font.isNull())
            stop(Obstacle::Unreadable);
        QPDFObjectHandle intent = state.getKey("/RI");
        if (!intent.isNull())
            checkIntent(intent);
    }

    void checkInlineImage(const std::vector<QPDFObjectHandle> &entries,
                          QPDFObjectHandle resources)
    {
        if (entries.size() % 2 != 0)
            stop(Obstacle::Unreadable);
        QPDFObjectHandle space;
        bool mask = false;
        for (size_t i = 0; i < entries.size(); i += 2) {
            QPDFObjectHandle key = entries[i];
            QPDFObjectHandle value = entries[i + 1];
            if (!key.isName())
                stop(Obstacle::Unreadable);
            const std::string name = key.getName();
            if (name == "/CS" || name == "/ColorSpace")
                space = value;
            else if (name == "/IM" || name == "/ImageMask")
                mask = isTrue(value);
            else if ((name == "/I" || name == "/Interpolate") && isTrue(value))
                stop(Obstacle::Unsupported);
            else if (name == "/Intent")
                checkIntent(value);
            else if (name == "/F" || name == "/Filter")
                checkFilters(value, isInlineFilter);
        }
        if (mask)
            return;
        if (space.isNull())
            stop(Obstacle::Unreadable);
        checkInlineColourSpace(space, resources);
    }

    void checkIntent(QPDFObjectHandle intent)
    {
        if (!intent.isName() || !isRenderingIntent(intent.getName()))
            stop(Obstacle::GraphicsState);
    }

    // A name's length and encoding: UTF-8, as PDF/X-4 reads names.
    void checkName(const std::string &name)
    {
        // With its slash.
        if (name.size() > kMaxNameBytes + 1 || !isUtf8(name))
            stop(Obstacle::Unsupported);
    }

    // The limits of PDF 1.6 for an operand of content.
    void checkLimits(QPDFObjectHandle object)
    {
        if (object.isName()) {
            checkName(object.getName());
        } else if (object.isString()) {
            if (object.getStringValue().size() > kMaxStringBytes)
                stop(Obstacle::Unsupported);
        } else if (object.isInteger()) {
            const long long value = object.getIntValue();
            if (value > kMaxInteger || value < -kMaxInteger - 1)
                stop(Obstacle::Unsupported);
        } else if (object.isArray()) {
            const Depth depth(*this);
            for (QPDFObjectHandle item : object.getArrayAsVector())
                checkLimits(item);
        } else if (object.isDictionary()) {
            const Depth depth(*this);
            for (auto item : object.ditems()) {
                checkName(item.first);
                checkLimits(item.second);
            }
        }
    }

    // Whether `object` is a form, pattern, font or graphics state looked at just now:
    // using it again from within is a loop.
    bool isOpen(QPDFObjectHandle object) const
    {
        return object.isIndirect() && m_open.count(object.getObjGen()) > 0;
    }

    // A resource of `resources` that content names; a missing one stops the check.
    static QPDFObjectHandle resource(QPDFObjectHandle resources, const char *category,
                                     const std::string &name)
    {
        if (resources.isDictionary()) {
            QPDFObjectHandle entries = resources.getKey(category);
            if (entries.isDictionary()) {
                QPDFObjectHandle found = entries.getKey(name);
                if (!found.isNull())
                    return found;
            }
        }
        stop(Obstacle::Unreadable);
    }

private:
    // Counts how deep the walk is, and stops it beyond kMaxNesting.
    class Depth
    {
    public:
        explicit Depth(Scan &scan)
            : m_scan(scan)
        {
            if (++m_scan.m_depth > kMaxNesting)
                stop(Obstacle::Unsupported);
        }
        ~Depth() { --m_scan.m_depth; }
        Depth(const Depth &) = delete;
        Depth &operator=(const Depth &) = delete;

    private:
        Scan &m_scan;
    };

    // Looks at an object once: false when it was looked at before. Reaching it again
    // while looking at it, such as a form that draws itself, is a loop, which stops the
    // check.
    class Visit
    {
    public:
        Visit(Scan &scan, QPDFObjectHandle object)
            : m_scan(scan)
            , m_depth(scan)
        {
            if (!object.isIndirect()) {
                m_fresh = true;
                return;
            }
            m_id = object.getObjGen();
            if (m_scan.m_done.count(m_id) > 0)
                return;
            if (!m_scan.m_open.insert(m_id).second)
                stop(Obstacle::Unsupported);
            m_fresh = true;
            m_tracked = true;
        }
        ~Visit()
        {
            if (m_tracked) {
                m_scan.m_open.erase(m_id);
                m_scan.m_done.insert(m_id);
            }
        }
        Visit(const Visit &) = delete;
        Visit &operator=(const Visit &) = delete;

        explicit operator bool() const { return m_fresh; }

    private:
        Scan &m_scan;
        Depth m_depth;
        QPDFObjGen m_id;
        bool m_fresh = false;
        bool m_tracked = false;
    };

    static std::string expandedSpace(const std::string &name)
    {
        if (name == "/G")
            return "/DeviceGray";
        if (name == "/RGB")
            return "/DeviceRGB";
        if (name == "/CMYK")
            return "/DeviceCMYK";
        return name;
    }

    static void checkDeviceSpace(const std::string &name, unsigned families)
    {
        if (name == "/DeviceRGB")
            stop(Obstacle::DeviceRgb);
        if (name == "/DeviceGray" || name == "/DeviceCMYK")
            return;
        if (name == "/Pattern" && (families & kPattern))
            return;
        stop(Obstacle::ColourSpace);
    }

    void checkIccProfile(QPDFObjectHandle profile)
    {
        if (!profile.isStream())
            stop(Obstacle::Unreadable);
        const Visit visit(*this, profile);
        if (!visit)
            return;
        checkStream(profile);
        QPDFObjectHandle dictionary = profile.getDict();
        QPDFObjectHandle components = dictionary.getKey("/N");
        if (!components.isInteger())
            stop(Obstacle::Unreadable);
        const long long n = components.getIntValue();
        if (n != 1 && n != 3 && n != 4)
            stop(Obstacle::ColourSpace);
        // DeviceRGB stands in for an RGB profile where profiles are not read, named or not.
        QPDFObjectHandle alternate = dictionary.getKey("/Alternate");
        if (!alternate.isNull() && !(n == 3 && alternate.isNameAndEquals("/DeviceRGB")))
            checkColourSpace(alternate, kAlternateFamilies);

        // The header (ICC.1): a profile of a device or colour space, of the colours its N
        // says, in a version PDF 1.6 reads: 2 or 4 up to 4.1 (ICC.1:2003-09).
        const auto data = profile.getStreamData(qpdf_dl_generalized);
        if (data->getSize() < 128)
            stop(Obstacle::ColourSpace);
        const unsigned char *header = data->getBuffer();
        const auto is = [header](size_t at, const char *text) {
            return std::memcmp(header + at, text, 4) == 0;
        };
        if (!is(36, "acsp"))
            stop(Obstacle::ColourSpace);
        const int major = header[8];
        const int minor = header[9] >> 4;
        if (major != 2 && !(major == 4 && minor <= 1))
            stop(Obstacle::ColourSpace);
        if (!is(12, "scnr") && !is(12, "mntr") && !is(12, "prtr") && !is(12, "spac"))
            stop(Obstacle::ColourSpace);
        const bool matches = (n == 1 && is(16, "GRAY")) || (n == 3 && is(16, "RGB "))
                             || (n == 3 && is(16, "Lab ")) || (n == 4 && is(16, "CMYK"));
        if (!matches)
            stop(Obstacle::ColourSpace);
    }

    void checkLookup(QPDFObjectHandle lookup)
    {
        if (lookup.isStream())
            checkStream(lookup);
        else if (!lookup.isString())
            stop(Obstacle::Unreadable);
    }

    void checkSeparation(QPDFObjectHandle space)
    {
        if (space.getArrayNItems() != 4 || !space.getArrayItem(1).isName())
            stop(Obstacle::Unreadable);
        const std::string name = space.getArrayItem(1).getName();
        checkName(name);
        QPDFObjectHandle alternate = space.getArrayItem(2);
        QPDFObjectHandle tint = space.getArrayItem(3);
        checkColourSpace(alternate, kAlternateFamilies);
        checkFunction(tint);
        // All paints on every plate, None on none: neither is a colour of its own.
        if (name == "/All" || name == "/None")
            return;
        const QByteArray definition = describe(alternate) + ' ' + describe(tint);
        const auto [known, added] = spots.emplace(QByteArray::fromStdString(name.substr(1)),
                                                  definition);
        if (!added && known->second != definition)
            stop(Obstacle::ColourSpace);
    }

    void checkDeviceN(QPDFObjectHandle space)
    {
        const int items = space.getArrayNItems();
        if (items != 4 && items != 5)
            stop(Obstacle::Unreadable);
        QPDFObjectHandle names = space.getArrayItem(1);
        if (!names.isArray() || names.getArrayNItems() < 1)
            stop(Obstacle::Unreadable);
        if (static_cast<size_t>(names.getArrayNItems()) > kMaxColourants)
            stop(Obstacle::Unsupported);
        for (QPDFObjectHandle name : names.getArrayAsVector()) {
            if (!name.isName())
                stop(Obstacle::Unreadable);
            checkName(name.getName());
        }
        checkColourSpace(space.getArrayItem(2), kAlternateFamilies);
        checkFunction(space.getArrayItem(3));
        if (items < 5)
            return;
        QPDFObjectHandle attributes = space.getArrayItem(4);
        if (!attributes.isDictionary())
            stop(Obstacle::Unreadable);
        QPDFObjectHandle colourants = attributes.getKey("/Colorants");
        if (colourants.isDictionary()) {
            for (auto colourant : colourants.ditems()) {
                checkName(colourant.first);
                QPDFObjectHandle separation = colourant.second;
                if (!separation.isArray() || separation.getArrayNItems() < 1
                    || !separation.getArrayItem(0).isNameAndEquals("/Separation"))
                    stop(Obstacle::Unreadable);
                checkColourSpace(separation, kSpot);
            }
        } else if (!colourants.isNull()) {
            stop(Obstacle::Unreadable);
        }
        QPDFObjectHandle process = attributes.getKey("/Process");
        if (process.isDictionary())
            checkColourSpace(process.getKey("/ColorSpace"), kAlternateFamilies);
        else if (!process.isNull())
            stop(Obstacle::Unreadable);
    }

    void checkFunction(QPDFObjectHandle function)
    {
        const Visit visit(*this, function);
        if (!visit)
            return;
        if (function.isArray()) {
            for (QPDFObjectHandle one : function.getArrayAsVector())
                checkFunction(one);
            return;
        }
        QPDFObjectHandle dictionary = function.isStream() ? function.getDict() : function;
        if (!dictionary.isDictionary())
            stop(Obstacle::Unreadable);
        QPDFObjectHandle type = dictionary.getKey("/FunctionType");
        if (!type.isInteger())
            stop(Obstacle::Unreadable);
        switch (type.getIntValue()) {
        case 0: // sampled
        case 4: // PostScript calculator
            if (!function.isStream())
                stop(Obstacle::Unreadable);
            checkStream(function);
            break;
        case 2: // exponential
            break;
        case 3: { // stitching
            QPDFObjectHandle parts = dictionary.getKey("/Functions");
            if (!parts.isArray())
                stop(Obstacle::Unreadable);
            checkFunction(parts);
            break;
        }
        default:
            stop(Obstacle::Unsupported);
        }
    }

    void checkImage(QPDFObjectHandle image)
    {
        QPDFObjectHandle dictionary = image.getDict();
        if (dictionary.hasKey("/Alternates"))
            stop(Obstacle::Unsupported);
        if (isTrue(dictionary.getKey("/Interpolate")))
            stop(Obstacle::Unsupported);
        QPDFObjectHandle intent = dictionary.getKey("/Intent");
        if (!intent.isNull())
            checkIntent(intent);
        // A stencil paints with the colour of the fill.
        if (isTrue(dictionary.getKey("/ImageMask")))
            return;
        QPDFObjectHandle filter = dictionary.getKey("/Filter");
        const bool jpx = filter.isNameAndEquals("/JPXDecode")
                         || (filter.isArray() && filter.getArrayNItems() > 0
                             && filter.getArrayItem(filter.getArrayNItems() - 1)
                                    .isNameAndEquals("/JPXDecode"));
        QPDFObjectHandle space = dictionary.getKey("/ColorSpace");
        // JPEG 2000 without one has its colours in its own data, which may be RGB.
        if (space.isNull())
            stop(jpx ? Obstacle::Unsupported : Obstacle::Unreadable);
        checkColourSpace(space, kImageFamilies);
        if (jpx) {
            QPDFObjectHandle maskInData = dictionary.getKey("/SMaskInData");
            if (maskInData.isInteger() && maskInData.getIntValue() != 0)
                stop(Obstacle::Unsupported);
        }
        QPDFObjectHandle softMask = dictionary.getKey("/SMask");
        if (softMask.isStream()) {
            checkXObject(softMask, QPDFObjectHandle());
            QPDFObjectHandle maskSpace = softMask.getDict().getKey("/ColorSpace");
            if (!maskSpace.isNameAndEquals("/DeviceGray"))
                stop(Obstacle::ColourSpace);
        }
        QPDFObjectHandle mask = dictionary.getKey("/Mask");
        if (mask.isStream())
            checkXObject(mask, QPDFObjectHandle());
    }

    void checkForm(QPDFObjectHandle form, QPDFObjectHandle context)
    {
        QPDFObjectHandle dictionary = form.getDict();
        // Reference XObjects (PDF/X-5) and PostScript passed through.
        if (dictionary.hasKey("/Ref") || dictionary.hasKey("/PS")
            || dictionary.getKey("/Subtype2").isNameAndEquals("/PS"))
            stop(Obstacle::Unsupported);
        checkGroup(dictionary.getKey("/Group"));
        QPDFObjectHandle own = dictionary.getKey("/Resources");
        checkResources(own);
        checkContent(form, own.isDictionary() ? own : context);
    }

    void checkGroup(QPDFObjectHandle group)
    {
        if (group.isNull())
            return;
        if (!group.isDictionary())
            stop(Obstacle::Unreadable);
        if (!group.getKey("/S").isNameAndEquals("/Transparency"))
            return;
        QPDFObjectHandle space = group.getKey("/CS");
        if (!space.isNull())
            checkColourSpace(space, kBlendingFamilies);
    }

    void checkSoftMask(QPDFObjectHandle mask, QPDFObjectHandle context)
    {
        QPDFObjectHandle type = mask.getKey("/S");
        if (!type.isNameAndEquals("/Alpha") && !type.isNameAndEquals("/Luminosity"))
            stop(Obstacle::Unsupported);
        QPDFObjectHandle group = mask.getKey("/G");
        if (!group.isStream())
            stop(Obstacle::Unreadable);
        checkXObject(group, context);
        QPDFObjectHandle transfer = mask.getKey("/TR");
        if (!transfer.isNull() && !transfer.isNameAndEquals("/Identity"))
            stop(Obstacle::GraphicsState);
    }

    void checkProperties(QPDFObjectHandle properties)
    {
        // Optional content groups and membership dictionaries are layers.
        if (properties.isDictionary()
            && (properties.getKey("/Type").isNameAndEquals("/OCG")
                || properties.getKey("/Type").isNameAndEquals("/OCMD")))
            stop(Obstacle::OptionalContent);
    }

    static void checkBlendMode(QPDFObjectHandle mode)
    {
        if (!mode.isName() || !isBlendMode(mode.getName()))
            stop(Obstacle::GraphicsState);
    }

    // Data in the file, with filters PDF defines.
    static void checkStream(QPDFObjectHandle stream)
    {
        QPDFObjectHandle dictionary = stream.getDict();
        if (dictionary.hasKey("/F") || dictionary.hasKey("/FFilter")
            || dictionary.hasKey("/FDecodeParms"))
            stop(Obstacle::Unsupported);
        checkFilters(dictionary.getKey("/Filter"), isStreamFilter);
    }

    static void checkOptionalStream(QPDFObjectHandle stream)
    {
        if (stream.isStream())
            checkStream(stream);
    }

    static void checkFilters(QPDFObjectHandle filters, bool (*allowed)(const std::string &))
    {
        if (filters.isNull())
            return;
        if (filters.isName()) {
            if (!allowed(filters.getName()))
                stop(Obstacle::Unsupported);
            return;
        }
        if (!filters.isArray())
            stop(Obstacle::Unreadable);
        for (QPDFObjectHandle filter : filters.getArrayAsVector()) {
            if (!filter.isName())
                stop(Obstacle::Unreadable);
            if (!allowed(filter.getName()))
                stop(Obstacle::Unsupported);
        }
    }

    void checkFontProgram(QPDFObjectHandle descriptor)
    {
        if (!descriptor.isDictionary())
            stop(Obstacle::Font);
        for (const char *key : {"/FontFile", "/FontFile2", "/FontFile3"}) {
            QPDFObjectHandle program = descriptor.getKey(key);
            if (program.isStream()) {
                checkStream(program);
                return;
            }
        }
        stop(Obstacle::Font);
    }

    // A spot colour's alternate or tint transform written out, so that equal definitions
    // read the same: numbers by value, streams by their dictionaries and a hash of their
    // data.
    QByteArray describe(QPDFObjectHandle object)
    {
        const Depth depth(*this);
        if (object.isStream()) {
            QPDFObjectHandle dictionary = object.getDict();
            QByteArray text = "<<";
            for (auto item : dictionary.ditems()) {
                if (item.first == "/Length" || item.first == "/Filter"
                    || item.first == "/DecodeParms")
                    continue;
                text += QByteArray::fromStdString(item.first) + ' ' + describe(item.second)
                        + ' ';
            }
            const auto data = object.getStreamData(qpdf_dl_generalized);
            const QByteArray bytes =
                QByteArray::fromRawData(reinterpret_cast<const char *>(data->getBuffer()),
                                        static_cast<qsizetype>(data->getSize()));
            return text + ">>stream "
                   + QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
        }
        if (object.isDictionary()) {
            QByteArray text = "<<";
            for (auto item : object.ditems())
                text += QByteArray::fromStdString(item.first) + ' ' + describe(item.second)
                        + ' ';
            return text + ">>";
        }
        if (object.isArray()) {
            QByteArray text = "[";
            for (QPDFObjectHandle item : object.getArrayAsVector())
                text += describe(item) + ' ';
            return text + ']';
        }
        if (object.isNumber())
            return QByteArray::number(object.getNumericValue(), 'g', 10);
        if (object.isString())
            return '<' + QByteArray::fromStdString(object.getStringValue()).toHex() + '>';
        return QByteArray::fromStdString(object.unparse());
    }

    int m_depth = 0;
    std::set<QPDFObjGen> m_done;      // forms, patterns, fonts and the like, looked at
    std::set<QPDFObjGen> m_open;      // those being looked at
    std::set<QPDFObjGen> m_resources; // resource dictionaries looked at
    std::set<std::pair<QPDFObjGen, unsigned>> m_spaces; // colour spaces, by their places
};

// Reads one content stream: every operator and what it names.
class ContentScan final : public QPDFObjectHandle::ParserCallbacks
{
public:
    ContentScan(Scan &scan, QPDFObjectHandle resources)
        : m_scan(scan)
        , m_resources(resources)
    {
    }

    using QPDFObjectHandle::ParserCallbacks::handleObject;

    void handleObject(QPDFObjectHandle object) override
    {
        if (!object.isOperator()) {
            if (!object.isInlineImage())
                m_scan.checkLimits(object);
            m_operands.push_back(object);
            return;
        }
        const std::string op = object.getOperatorValue();
        if (!isKnownOperator(op) || op == "BX" || op == "EX")
            stop(Obstacle::Unsupported);
        if (op == "rg" || op == "RG") {
            stop(Obstacle::DeviceRgb);
        } else if (op == "cs" || op == "CS") {
            m_scan.checkNamedColourSpace(name(0), m_resources);
        } else if (op == "scn" || op == "SCN") {
            // A pattern's name comes last.
            if (!m_operands.empty() && m_operands.back().isName())
                m_scan.checkPattern(used("/Pattern", m_operands.back().getName()), m_resources);
        } else if (op == "Do") {
            m_scan.checkXObject(used("/XObject", name(0)), m_resources);
        } else if (op == "gs") {
            m_scan.checkGraphicsState(used("/ExtGState", name(0)), m_resources);
        } else if (op == "sh") {
            m_scan.checkShading(used("/Shading", name(0)));
        } else if (op == "Tf") {
            m_scan.checkFont(used("/Font", name(0)), m_resources);
        } else if (op == "ri") {
            m_scan.checkIntent(operand(0));
        } else if (op == "BDC") {
            if (operand(0).isNameAndEquals("/OC"))
                stop(Obstacle::OptionalContent);
        } else if (op == "ID") {
            // The image's dictionary came as its keys and values since BI.
            m_scan.checkInlineImage(m_operands, m_resources);
        } else if (op == "q") {
            if (++m_saves > kMaxSaves)
                stop(Obstacle::Unsupported);
        } else if (op == "Q") {
            m_saves = std::max(0, m_saves - 1);
        }
        m_operands.clear();
    }

    void handleEOF() override {}

private:
    // The operand at `index` of those before the operator; a missing one stops the check.
    QPDFObjectHandle operand(size_t index) const
    {
        if (index >= m_operands.size())
            stop(Obstacle::Unreadable);
        return m_operands[index];
    }

    std::string name(size_t index) const
    {
        QPDFObjectHandle value = operand(index);
        if (!value.isName())
            stop(Obstacle::Unreadable);
        return value.getName();
    }

    // A resource the content uses; using one from within itself is a loop.
    QPDFObjectHandle used(const char *category, const std::string &key) const
    {
        QPDFObjectHandle found = Scan::resource(m_resources, category, key);
        if (m_scan.isOpen(found))
            stop(Obstacle::Unsupported);
        return found;
    }

    Scan &m_scan;
    QPDFObjectHandle m_resources;
    std::vector<QPDFObjectHandle> m_operands;
    int m_saves = 0;
};

void Scan::checkContent(QPDFObjectHandle streams, QPDFObjectHandle resources)
{
    if (streams.isArray()) {
        for (QPDFObjectHandle stream : streams.getArrayAsVector()) {
            if (!stream.isStream())
                stop(Obstacle::Unreadable);
            checkStream(stream);
        }
    } else if (streams.isStream()) {
        checkStream(streams);
    } else {
        stop(Obstacle::Unreadable);
    }
    ContentScan scan(*this, resources);
    QPDFObjectHandle::parseContentStream(streams, &scan);
}

} // namespace

PdfCmykCheck checkPdfPageForCmyk(const QString &path, int page)
{
    PdfCmykCheck check;
    if (page < 1)
        return check;
    // qpdf keeps the name as it is given, to the end.
    const QByteArray name = qpdfFileName(path);
    try {
        QPDF pdf;
        readPdfForPlacing(pdf, name.constData());
        std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(pdf).getAllPages();
        if (static_cast<size_t>(page) > pages.size())
            return check;
        Scan scan;
        scan.checkPage(pages[static_cast<size_t>(page - 1)]);
        // Content or annotations qpdf had to guess at or skip may read differently in Qt PDF.
        if (pdf.anyWarnings())
            return check;
        check.obstacle = Obstacle::None;
        check.spots = std::move(scan.spots);
    } catch (const Found &found) {
        check.obstacle = found.obstacle;
    } catch (const std::exception &) {
        check.obstacle = Obstacle::Unreadable;
    }
    return check;
}

#else // PK_WITH_QPDF

PdfCmykCheck checkPdfPageForCmyk(const QString &, int)
{
    return {};
}

#endif // PK_WITH_QPDF

} // namespace pk::render
