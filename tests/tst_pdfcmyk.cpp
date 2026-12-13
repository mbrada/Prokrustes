// SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
// SPDX-License-Identifier: GPL-3.0-or-later

// Which pages of PDF files pass into a CMYK PDF/X-4 as they are (render/pdf_cmyk.h), on
// small PDFs written by hand.

#include "render/colour.h"
#include "render/pdf_boxes.h"
#include "render/pdf_cmyk.h"

#include <QColorSpace>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace pk;
using render::PdfCmykObstacle;

Q_DECLARE_METATYPE(PdfCmykObstacle)

namespace {

const char *obstacleName(PdfCmykObstacle obstacle)
{
    switch (obstacle) {
    case PdfCmykObstacle::None:
        return "None";
    case PdfCmykObstacle::Unreadable:
        return "Unreadable";
    case PdfCmykObstacle::DeviceRgb:
        return "DeviceRgb";
    case PdfCmykObstacle::ColourSpace:
        return "ColourSpace";
    case PdfCmykObstacle::Font:
        return "Font";
    case PdfCmykObstacle::GraphicsState:
        return "GraphicsState";
    case PdfCmykObstacle::OptionalContent:
        return "OptionalContent";
    case PdfCmykObstacle::Unsupported:
        return "Unsupported";
    }
    return "?";
}

// A stream object: `keys` and the /Length of `data`.
QByteArray stream(const QByteArray &keys, const QByteArray &data)
{
    return "<< " + keys + " /Length " + QByteArray::number(data.size()) + " >>\nstream\n" + data
           + "\nendstream";
}

// A form XObject of 10 x 10 pt drawing `content`, with `keys` beside its own.
QByteArray form(const QByteArray &content, const QByteArray &keys = "/Resources << >>")
{
    return stream("/Type /XObject /Subtype /Form /BBox [0 0 10 10] " + keys, content);
}

// An image XObject of 2 x 1 pixels in `space` with 8 bits each, `keys` beside.
QByteArray image(const QByteArray &space, int components, const QByteArray &keys = {})
{
    return stream("/Type /XObject /Subtype /Image /Width 2 /Height 1 /BitsPerComponent 8 "
                  "/ColorSpace "
                      + space + ' ' + keys,
                  QByteArray(2 * components, '\x80'));
}

// A PDF of one page of 100 x 100 pt written by hand: `keys` go into its page dictionary
// beside /Type, /Parent, /MediaBox and /Contents (its /Resources among them), `content` is
// its content stream, and `more` are further objects, numbered from 5.
QByteArray handMadePdf(const QByteArray &keys, const QByteArray &content,
                       const QList<QByteArray> &more = {})
{
    QList<QByteArray> objects = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] /Contents 4 0 R " + keys + " >>",
        stream({}, content),
    };
    objects += more;
    QByteArray pdf = "%PDF-1.6\n";
    QList<qsizetype> offsets;
    for (qsizetype i = 0; i < objects.size(); ++i) {
        offsets << pdf.size();
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const qsizetype xref = pdf.size();
    pdf += "xref\n0 " + QByteArray::number(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (const qsizetype offset : offsets)
        pdf += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
    pdf += "trailer\n<< /Size " + QByteArray::number(objects.size() + 1)
           + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
    return pdf;
}

// An ICC profile with its version set to `major`.`minor`.
QByteArray withVersion(QByteArray profile, int major, int minor)
{
    profile[8] = char(major);
    profile[9] = char(minor << 4);
    return profile;
}

QByteArray cmykProfile()
{
    return render::defaultOutputProfile().icc;
}

QByteArray rgbProfile(int major = 2, int minor = 1)
{
    return withVersion(QColorSpace(QColorSpace::SRgb).iccProfile(), major, minor);
}

QByteArray greyProfile()
{
    return withVersion(
        QColorSpace(QPointF(0.3127, 0.3290), QColorSpace::TransferFunction::SRgb).iccProfile(),
        2, 1);
}

// A Separation colour space of `name` turning into `cmyk` (four numbers) at full tint.
QByteArray separation(const QByteArray &name, const QByteArray &cmyk,
                      const QByteArray &alternate = "/DeviceCMYK")
{
    return "[/Separation /" + name + ' ' + alternate
           + " << /FunctionType 2 /Domain [0 1] /C0 [0 0 0 0] /C1 [" + cmyk + "] /N 1 >>]";
}

const QByteArray kAxial = "<< /ShadingType 2 /ColorSpace %1 /Coords [0 0 10 0] /Function "
                          "<< /FunctionType 2 /Domain [0 1] /C0 [%2] /C1 [%3] /N 1 >> >>";

QByteArray axial(const QByteArray &space, const QByteArray &from, const QByteArray &to)
{
    return QByteArray(kAxial).replace("%1", space).replace("%2", from).replace("%3", to);
}

// A Type 3 font whose glyph "A" draws `glyph`.
QByteArray typeThree(int glyphObject)
{
    return "<< /Type /Font /Subtype /Type3 /FontBBox [0 0 1 1] /FontMatrix [1 0 0 1 0 0] "
           "/CharProcs << /square "
           + QByteArray::number(glyphObject)
           + " 0 R >> /Encoding << /Type /Encoding /Differences [65 /square] >> /FirstChar 65 "
             "/LastChar 65 /Widths [1] >>";
}

const QByteArray kDescriptor = "<< /Type /FontDescriptor /FontName /Fake /Flags 32 /FontBBox "
                               "[0 0 1000 1000] /ItalicAngle 0 /Ascent 800 /Descent -200 "
                               "/CapHeight 700 /StemV 80";

const QByteArray kText = "BT /F0 10 Tf 10 10 Td (A) Tj ET";

} // namespace

class TestPdfCmyk : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void pages_data();
    void pages();
    void spotColoursAreNamed();
    void spotColoursAgreeByName();
    void unreadableFilesDoNotPass();

private:
    QTemporaryDir m_dir;
};

void TestPdfCmyk::initTestCase()
{
    QVERIFY(m_dir.isValid());
    if (!render::canWritePageBoxes())
        QSKIP("built without qpdf, which reads the pages");
}

void TestPdfCmyk::pages_data()
{
    QTest::addColumn<QByteArray>("keys");
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<QList<QByteArray>>("more");
    QTest::addColumn<PdfCmykObstacle>("obstacle");

    const auto row = [](const char *name, const QByteArray &keys, const QByteArray &content,
                        const QList<QByteArray> &more, PdfCmykObstacle obstacle) {
        QTest::newRow(name) << keys << content << more << obstacle;
    };
    const auto withSpace = [](const QByteArray &space) {
        return "/Resources << /ColorSpace << /CS0 " + space + " >> >>";
    };
    const auto withXObject = [](const QByteArray &reference = "5 0 R") {
        return "/Resources << /XObject << /X0 " + reference + " >> >>";
    };
    const auto withState = [](const QByteArray &state) {
        return "/Resources << /ExtGState << /G0 " + state + " >> >>";
    };
    const auto withFont = [](const QByteArray &font) {
        return "/Resources << /Font << /F0 " + font + " >> >>";
    };
    const QByteArray draw = "q 10 0 0 10 0 0 cm /X0 Do Q";
    const QByteArray noRgb = "0 0 0 1 k 0 0 10 10 re f";
    constexpr auto Passes = PdfCmykObstacle::None;
    constexpr auto Rgb = PdfCmykObstacle::DeviceRgb;
    constexpr auto Space = PdfCmykObstacle::ColourSpace;
    constexpr auto Font = PdfCmykObstacle::Font;
    constexpr auto State = PdfCmykObstacle::GraphicsState;
    constexpr auto Layers = PdfCmykObstacle::OptionalContent;
    constexpr auto Unsupported = PdfCmykObstacle::Unsupported;
    constexpr auto Unreadable = PdfCmykObstacle::Unreadable;

    // What passes: CMYK, grey, ICC-based, CIE-based and spot colours, wherever they are.
    row("empty page", {}, {}, {}, Passes);
    row("cmyk and grey", "/Resources << >>",
        "0.1 0.2 0.3 0.4 k 0 0 10 10 re f 0.5 g 0 0 5 5 re f 0 0 0 1 K 0.2 G 0 0 m 9 9 l S "
        "/DeviceCMYK cs 1 0 0 0 sc /DeviceGray CS 0.5 SC",
        {}, Passes);
    row("icc cmyk", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 0.1 0.2 0.3 0.4 scn 0 0 9 9 re f",
        {stream("/N 4 /Alternate /DeviceCMYK", cmykProfile())}, Passes);
    row("icc rgb", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 1 0 0 scn 0 0 9 9 re f",
        {stream("/N 3 /Alternate /DeviceRGB", rgbProfile())}, Passes);
    row("icc rgb 4.1", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 1 0 0 scn",
        {stream("/N 3", rgbProfile(4, 1))}, Passes);
    row("icc grey", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 0.5 scn",
        {stream("/N 1", greyProfile())}, Passes);
    row("lab", withSpace("[/Lab << /WhitePoint [0.9505 1 1.089] /Range [-100 100 -100 100] >>]"),
        "/CS0 cs 50 10 -10 sc 0 0 9 9 re f", {}, Passes);
    row("calibrated", withSpace("[/CalRGB << /WhitePoint [0.9505 1 1.089] >>]"),
        "/CS0 cs 1 0 0 sc", {}, Passes);
    row("separation", withSpace(separation("PANTONE#20185#20C", "0 0.91 0.76 0")),
        "/CS0 cs 1 sc 0 0 9 9 re f", {}, Passes);
    row("devicen", withSpace("[/DeviceN [/Cyan /Gold] /DeviceCMYK 5 0 R << /Subtype /NChannel "
                             "/Colorants << /Gold " + separation("Gold", "0 0.2 0.9 0")
                             + " >> /Process << /ColorSpace /DeviceCMYK /Components [/Cyan "
                               "/Magenta /Yellow /Black] >> >>]"),
        "/CS0 cs 0.5 1 scn 0 0 9 9 re f",
        {stream("/FunctionType 4 /Domain [0 1 0 1] /Range [0 1 0 1 0 1 0 1]",
                "{ 0.3 mul 0 0 }")},
        Passes);
    row("indexed cmyk", withSpace("[/Indexed /DeviceCMYK 1 <00000000FF000000>]"),
        "/CS0 cs 1 sc 0 0 9 9 re f", {}, Passes);
    row("cmyk image", withXObject(), draw, {image("/DeviceCMYK", 4, "/Intent /Perceptual")}, Passes);
    row("icc image", withXObject(), draw,
        {image("[/ICCBased 6 0 R]", 4), stream("/N 4", cmykProfile())}, Passes);
    row("image mask", withXObject(), "0 0 0 1 k " + draw,
        {stream("/Type /XObject /Subtype /Image /Width 8 /Height 1 /ImageMask true", "\x0f")},
        Passes);
    row("image with soft mask", withXObject(), draw,
        {image("/DeviceCMYK", 4, "/SMask 6 0 R"), image("/DeviceGray", 1)}, Passes);
    row("inline grey image", {}, "q 10 0 0 10 0 0 cm BI /W 2 /H 1 /CS /G /BPC 8 ID \x10\xf0 EI Q",
        {}, Passes);
    row("inline cmyk image", {},
        "BI /Width 1 /Height 1 /ColorSpace /DeviceCMYK /BitsPerComponent 8 /Filter /AHx ID "
        "00ff00ff> EI",
        {}, Passes);
    row("inline indexed image", {},
        "BI /W 2 /H 1 /CS [/I /CMYK 1 <00000000FFFFFFFF>] /BPC 8 ID \x01\x01 EI", {}, Passes);
    row("inline stencil", {}, "0 0 0 1 k BI /W 8 /H 1 /IM true ID \xf0 EI", {}, Passes);
    row("form", withXObject(), draw,
        {form("/CS0 cs 1 scn 0 0 9 9 re f",
              "/Resources << /ColorSpace << /CS0 " + separation("Gold", "0 0.2 0.9 0")
                  + " >> >>")},
        Passes);
    row("form within a form", withXObject(), draw,
        {form("/X1 Do", "/Resources << /XObject << /X1 6 0 R >> >>"), form(noRgb)}, Passes);
    row("form with the page's resources", withXObject(), draw,
        {form(noRgb, "/Resources 6 0 R"), "<< /XObject << /X0 5 0 R >> >>"}, Passes);
    row("transparency group", withXObject(), "/X0 Do",
        {form(noRgb, "/Resources << >> /Group << /S /Transparency /CS /DeviceCMYK /K true >>")},
        Passes);
    row("page group", "/Group << /S /Transparency /CS [/ICCBased 5 0 R] /I true >>", noRgb,
        {stream("/N 4", cmykProfile())}, Passes);
    row("tiling pattern", "/Resources << /Pattern << /P0 5 0 R >> >>",
        "/Pattern cs /P0 scn 0 0 10 10 re f",
        {stream("/PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 4 4] /XStep 4 /YStep 4 "
                "/Resources << >>",
                "0 0 0 1 k 0 0 2 2 re f")},
        Passes);
    row("uncoloured pattern", "/Resources << /Pattern << /P0 5 0 R >> /ColorSpace << /CS0 "
                              "[/Pattern /DeviceCMYK] >> >>",
        "/CS0 cs 0 0 0 1 /P0 scn 0 0 10 10 re f",
        {stream("/PatternType 1 /PaintType 2 /TilingType 1 /BBox [0 0 4 4] /XStep 4 /YStep 4 "
                "/Resources << >>",
                "0 0 2 2 re f")},
        Passes);
    row("shading", "/Resources << /Shading << /S0 " + axial("/DeviceCMYK", "0 0 0 0", "1 0 0 0")
                       + " >> >>",
        "/S0 sh", {}, Passes);
    row("shading pattern", "/Resources << /Pattern << /P0 << /PatternType 2 /Shading "
                               + axial("/DeviceGray", "0", "1") + " >> >> >>",
        "/Pattern cs /P0 scn 0 0 10 10 re f", {}, Passes);
    row("type 3 font", withFont("5 0 R"), kText,
        {typeThree(6), stream({}, "1 0 d0 0 0 0 1 k 0 0 1 1 re f")}, Passes);
    row("embedded font", withFont("5 0 R"), kText,
        {"<< /Type /Font /Subtype /TrueType /BaseFont /Fake /FirstChar 65 /LastChar 65 /Widths "
         "[500] /FontDescriptor 6 0 R >>",
         kDescriptor + " /FontFile2 7 0 R >>", stream({}, "font program")},
        Passes);
    row("embedded cid font", withFont("5 0 R"), kText,
        {"<< /Type /Font /Subtype /Type0 /BaseFont /Fake /Encoding /Identity-H /DescendantFonts "
         "[<< /Type /Font /Subtype /CIDFontType2 /BaseFont /Fake /CIDSystemInfo << /Registry "
         "(Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor 6 0 R /CIDToGIDMap "
         "/Identity >>] >>",
         kDescriptor + " /FontFile2 7 0 R >>", stream({}, "font program")},
        Passes);
    row("soft mask and blending", withState("5 0 R"), "/G0 gs " + noRgb,
        {"<< /Type /ExtGState /SMask << /S /Luminosity /G 6 0 R /BC [0] >> /ca 0.5 /BM "
         "[/Multiply /Normal] /OP true /op true /OPM 1 /RI /Saturation /TR2 /Default >>",
         form("0.5 g 0 0 10 10 re f", "/Group << /S /Transparency /CS /DeviceGray >>")},
        Passes);
    row("rendering intent", {}, "/Perceptual ri " + noRgb, {}, Passes);
    row("marked content", "/Resources << /Properties << /M0 << /MCID 0 >> >> >>",
        "/Artifact BMC " + noRgb + " EMC /Span << /ActualText (x) >> BDC EMC /P /M0 BDC EMC", {},
        Passes);
    row("annotation", "/Annots [<< /Type /Annot /Subtype /Square /Rect [0 0 10 10] /F 4 /AP "
                      "<< /N 5 0 R >> >>]",
        {}, {form(noRgb)}, Passes);
    // Hidden annotations stay out, as Qt PDF leaves them out.
    row("hidden annotation", "/Annots [<< /Type /Annot /Subtype /Square /Rect [0 0 10 10] /F 2 "
                             "/AP << /N 5 0 R >> >>]",
        {}, {form("1 0 0 rg 0 0 10 10 re f")}, Passes);

    // DeviceRGB, wherever it is.
    row("rg", {}, "1 0 0 rg 0 0 10 10 re f", {}, Rgb);
    row("RG", {}, "0 0 1 RG 0 0 m 9 9 l S", {}, Rgb);
    row("rgb by name", {}, "/DeviceRGB cs 1 0 0 sc", {}, Rgb);
    row("rgb resource", withSpace("/DeviceRGB"), "/CS0 cs 1 0 0 scn 0 0 9 9 re f", {}, Rgb);
    row("unused rgb resource", withSpace("/DeviceRGB"), noRgb, {}, Rgb);
    row("rgb image", withXObject(), draw, {image("/DeviceRGB", 3)}, Rgb);
    row("unused rgb image", withXObject(), noRgb, {image("/DeviceRGB", 3)}, Rgb);
    row("inline rgb image", {}, "BI /W 2 /H 1 /CS /RGB /BPC 8 ID \x10\x20\x30\x40\x50\x60 EI", {},
        Rgb);
    row("inline image in DeviceRGB", {},
        "BI /W 1 /H 1 /ColorSpace /DeviceRGB /BPC 8 /F /AHx ID 102030> EI", {}, Rgb);
    row("inline indexed rgb image", {},
        "BI /W 2 /H 1 /CS [/I /RGB 1 <000000FFFFFF>] /BPC 8 ID \x01\x01 EI", {}, Rgb);
    row("inline image of a named space", "/Resources << /ColorSpace << /CS0 [/Indexed /DeviceRGB "
                                         "1 <000000FFFFFF>] >> >>",
        "BI /W 2 /H 1 /CS /CS0 /BPC 8 ID \x01\x01 EI", {}, Rgb);
    row("indexed rgb", withSpace("[/Indexed /DeviceRGB 1 <000000FFFFFF>]"), "/CS0 cs 1 sc", {},
        Rgb);
    row("separation on rgb", withSpace(separation("Gold", "1 0.8 0", "/DeviceRGB")),
        "/CS0 cs 1 sc", {}, Rgb);
    row("devicen on rgb", withSpace("[/DeviceN [/Gold] /DeviceRGB 5 0 R]"), "/CS0 cs 1 sc",
        {stream("/FunctionType 4 /Domain [0 1] /Range [0 1 0 1 0 1]", "{ dup dup }")}, Rgb);
    row("devicen with rgb process",
        withSpace("[/DeviceN [/Red /Gold] /DeviceCMYK 5 0 R << /Subtype /NChannel /Process << "
                  "/ColorSpace /DeviceRGB /Components [/Red /Green /Blue] >> >>]"),
        "/CS0 cs 1 1 sc",
        {stream("/FunctionType 4 /Domain [0 1 0 1] /Range [0 1 0 1 0 1 0 1]", "{ 0 0 }")}, Rgb);
    row("devicen colourant on rgb",
        withSpace("[/DeviceN [/Gold] /DeviceCMYK 5 0 R << /Colorants << /Gold "
                  + separation("Gold", "1 0.8 0", "/DeviceRGB") + " >> >>]"),
        "/CS0 cs 1 sc",
        {stream("/FunctionType 4 /Domain [0 1] /Range [0 1 0 1 0 1 0 1]", "{ 0 0 0 }")}, Rgb);
    row("icc cmyk on rgb", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 0 0 0 1 scn",
        {stream("/N 4 /Alternate /DeviceRGB", cmykProfile())}, Rgb);
    row("uncoloured pattern on rgb", withSpace("[/Pattern /DeviceRGB]"), noRgb, {}, Rgb);
    row("rgb shading", "/Resources << /Shading << /S0 " + axial("/DeviceRGB", "0 0 0", "1 0 0")
                           + " >> >>",
        "/S0 sh", {}, Rgb);
    row("rgb shading pattern", "/Resources << /Pattern << /P0 << /PatternType 2 /Shading "
                                   + axial("/DeviceRGB", "0 0 0", "1 0 0") + " >> >> >>",
        "/Pattern cs /P0 scn 0 0 10 10 re f", {}, Rgb);
    row("rgb in a form", withXObject(), draw, {form("1 0 0 rg 0 0 9 9 re f")}, Rgb);
    row("rgb in a form within a form", withXObject(), draw,
        {form("/X1 Do", "/Resources << /XObject << /X1 6 0 R >> >>"),
         form("0 0 0 1 k /DeviceRGB cs")},
        Rgb);
    // A form without resources of its own uses those of where it is drawn.
    row("rgb in a form without resources", "/Resources << /XObject << /X0 5 0 R /X1 6 0 R >> >>",
        "/X0 Do", {form("/X1 Do", {}), form("0 1 0 RG")}, Rgb);
    row("rgb in a tiling pattern", "/Resources << /Pattern << /P0 5 0 R >> >>",
        "/Pattern cs /P0 scn 0 0 10 10 re f",
        {stream("/PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 4 4] /XStep 4 /YStep 4 "
                "/Resources << >>",
                "1 0 0 rg 0 0 2 2 re f")},
        Rgb);
    row("rgb in a glyph", withFont("5 0 R"), kText,
        {typeThree(6), stream({}, "1 0 d0 1 0 0 rg 0 0 1 1 re f")}, Rgb);
    row("rgb blending space", withXObject(), "/X0 Do",
        {form(noRgb, "/Resources << >> /Group << /S /Transparency /CS /DeviceRGB >>")}, Rgb);
    row("rgb page group", "/Group << /S /Transparency /CS /DeviceRGB >>", noRgb, {}, Rgb);
    row("rgb soft mask", withState("<< /SMask << /S /Luminosity /G 5 0 R >> >>"),
        "/G0 gs " + noRgb,
        {form("0.5 g 0 0 10 10 re f", "/Group << /S /Transparency /CS /DeviceRGB >>")}, Rgb);
    row("rgb in an annotation", "/Annots [<< /Type /Annot /Subtype /Square /Rect [0 0 10 10] /F 4 "
                                "/AP << /N 5 0 R >> >>]",
        noRgb, {form("1 0 0 rg 0 0 10 10 re f")}, Rgb);
    row("rgb soft mask image", withXObject(), draw,
        {image("/DeviceCMYK", 4, "/SMask 6 0 R"), image("/DeviceRGB", 3)}, Rgb);

    // Fonts without their programs.
    row("standard font", withFont("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"),
        kText, {}, Font);
    row("font without its program", withFont("5 0 R"), kText,
        {"<< /Type /Font /Subtype /TrueType /BaseFont /Fake /FirstChar 65 /LastChar 65 /Widths "
         "[500] /FontDescriptor 6 0 R >>",
         kDescriptor + " >>"},
        Font);
    row("cid font without its program", withFont("5 0 R"), kText,
        {"<< /Type /Font /Subtype /Type0 /BaseFont /Fake /Encoding /Identity-H /DescendantFonts "
         "[<< /Type /Font /Subtype /CIDFontType0 /BaseFont /Fake /CIDSystemInfo << /Registry "
         "(Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor 6 0 R >>] >>",
         kDescriptor + " >>"},
        Font);
    row("unused font", withFont("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"), noRgb,
        {}, Font);
    row("font of a graphics state",
        withState("<< /Font [<< /Type /Font /Subtype /Type1 /BaseFont /Courier >> 10] >>"),
        "/G0 gs", {}, Font);

    // Colour spaces PDF/X-4 does not take.
    row("icc profile too new", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 1 0 0 scn",
        {stream("/N 3", rgbProfile(4, 3))}, Space);
    row("icc profile of other colours", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 1 0 0 scn",
        {stream("/N 3", cmykProfile())}, Space);
    row("not an icc profile", withSpace("[/ICCBased 5 0 R]"), "/CS0 cs 1 0 0 0 scn",
        {stream("/N 4", QByteArray(200, 'x'))}, Space);
    row("spot colour defined twice",
        "/Resources << /ColorSpace << /CS0 " + separation("Gold", "0 0.2 0.9 0") + " /CS1 "
            + separation("Gold", "0 0.3 0.9 0") + " >> >>",
        noRgb, {}, Space);
    row("lab blending space", withXObject(), "/X0 Do",
        {form(noRgb, "/Resources << >> /Group << /S /Transparency /CS [/Lab << /WhitePoint "
                     "[0.9505 1 1.089] >>] >>")},
        Space);
    row("unknown colour space", withSpace("[/Funky 1]"), "/CS0 cs 1 sc", {}, Space);
    row("pattern as an image's space", withXObject(), draw, {image("/Pattern", 1)}, Space);

    // What the press does: transfer functions, halftones, black generation.
    row("transfer function", withState("<< /TR /Identity >>"), "/G0 gs", {}, State);
    row("transfer function 2",
        withState("<< /TR2 << /FunctionType 2 /Domain [0 1] /C0 [0] /C1 [1] /N 2 >> >>"),
        "/G0 gs", {}, State);
    row("halftone", withState("<< /HT << /Type /Halftone /HalftoneType 1 /Frequency 60 /Angle 45 "
                              "/SpotFunction /Round >> >>"),
        "/G0 gs", {}, State);
    row("black generation", withState("<< /BG2 << /FunctionType 2 /Domain [0 1] /C0 [0] /C1 [1] "
                                      "/N 1 >> >>"),
        "/G0 gs", {}, State);
    row("unknown blend mode", withState("<< /BM /Glow >>"), "/G0 gs", {}, State);
    row("unknown rendering intent", {}, "/Vivid ri", {}, State);
    row("soft mask transfer", withState("<< /SMask << /S /Alpha /G 5 0 R /TR 6 0 R >> >>"),
        "/G0 gs", {form(noRgb), stream("/FunctionType 4 /Domain [0 1] /Range [0 1]", "{ }")},
        State);

    // Layers.
    row("layer in content", "/Resources << /Properties << /oc1 5 0 R >> >>",
        "/OC /oc1 BDC " + noRgb + " EMC", {"<< /Type /OCG /Name (Layer) >>"}, Layers);
    row("layer of an inline dictionary", {},
        "/OC << /Type /OCMD /OCGs [] >> BDC " + noRgb + " EMC", {}, Layers);
    row("layer of an xobject", withXObject(), draw,
        {form(noRgb, "/Resources << >> /OC 6 0 R"), "<< /Type /OCG /Name (Layer) >>"}, Layers);

    // What PDF/X-4 refuses otherwise, or this check does not know.
    row("PostScript", {}, "(statusdict begin) PS", {}, Unsupported);
    row("PostScript xobject", withXObject(), "/X0 Do",
        {stream("/Type /XObject /Subtype /PS", "showpage")}, Unsupported);
    row("compatibility section", {}, "BX /Foo foo EX " + noRgb, {}, Unsupported);
    row("unknown operator", {}, "0 0 10 10 re fill", {}, Unsupported);
    row("alternate images", withXObject(), draw, {image("/DeviceCMYK", 4, "/Alternates []")},
        Unsupported);
    row("opi", withXObject(), draw, {form(noRgb, "/Resources << >> /OPI << >>")}, Unsupported);
    row("interpolated image", withXObject(), draw,
        {image("/DeviceCMYK", 4, "/Interpolate true")}, Unsupported);
    row("interpolated inline image", {}, "BI /W 1 /H 1 /CS /G /BPC 8 /I true ID \x10 EI", {},
        Unsupported);
    row("external stream", withXObject(), draw,
        {image("/DeviceCMYK", 4, "/F (pixels.bin)")}, Unsupported);
    row("lzw", withXObject(), draw, {image("/DeviceCMYK", 4, "/Filter /LZWDecode")},
        Unsupported);
    row("jpeg 2000 without colour space", withXObject(), draw,
        {stream("/Type /XObject /Subtype /Image /Width 1 /Height 1 /Filter /JPXDecode", "jp2")},
        Unsupported);
    row("reference xobject", withXObject(), draw,
        {form(noRgb, "/Resources << >> /Ref << /F (other.pdf) /Page 0 >>")}, Unsupported);
    row("long name", {}, "/" + QByteArray(128, 'a') + " MP", {}, Unsupported);
    row("name not in utf-8", {}, "/Gold#E9 MP", {}, Unsupported);
    row("long string", {}, "BT (" + QByteArray(32768, 'x') + ") Tj ET", {}, Unsupported);
    row("deep nesting", {}, QByteArray("q ").repeated(28) + QByteArray("Q ").repeated(28), {},
        Unsupported);
    row("form drawing itself", withXObject(), "/X0 Do",
        {form("/X0 Do", "/Resources << /XObject << /X0 5 0 R >> >>")}, Unsupported);
    row("forms drawing each other", withXObject(), "/X0 Do",
        {form("/X1 Do", "/Resources 7 0 R"), form("/X0 Do", "/Resources 7 0 R"),
         "<< /XObject << /X0 5 0 R /X1 6 0 R >> >>"},
        Unsupported);

    // What cannot be read.
    row("missing resource", {}, "/X0 Do", {}, Unreadable);
    row("missing colour space", {}, "/CS0 cs 1 sc", {}, Unreadable);
    row("operand missing", {}, "cs", {}, Unreadable);
}

void TestPdfCmyk::pages()
{
    QFETCH(QByteArray, keys);
    QFETCH(QByteArray, content);
    QFETCH(QList<QByteArray>, more);
    QFETCH(PdfCmykObstacle, obstacle);
    const QString path = m_dir.filePath(QStringLiteral("page.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(handMadePdf(keys, content, more));
    file.close();
    const render::PdfCmykCheck check = render::checkPdfPageForCmyk(path, 1);
    QVERIFY2(check.obstacle == obstacle,
             qPrintable(QStringLiteral("%1 instead of %2")
                            .arg(QLatin1StringView(obstacleName(check.obstacle)),
                                 QLatin1StringView(obstacleName(obstacle)))));
    QCOMPARE(check.passes(), obstacle == PdfCmykObstacle::None);
}

void TestPdfCmyk::spotColoursAreNamed()
{
    const QString path = m_dir.filePath(QStringLiteral("spots.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    // The same spot colour twice, defined the same way but written otherwise, a DeviceN
    // colourant, and All, which is no colour of its own.
    file.write(handMadePdf(
        "/Resources << /ColorSpace << /CS0 " + separation("PANTONE#20185#20C", "0 0.91 0.76 0")
            + " /CS1 [/Separation /PANTONE#20185#20C /DeviceCMYK << /N 1.0 /C1 [0 .91 .76 0.0] "
              "/C0 [0 0 0 0] /FunctionType 2 /Domain [0 1] >>] /CS2 [/DeviceN [/Gold] "
              "/DeviceCMYK 5 0 R << /Colorants << /Gold "
            + separation("Gold", "0 0.2 0.9 0") + " >> >>] /CS3 "
            + separation("All", "1 1 1 1") + " >> >>",
        "/CS0 cs 1 scn /CS1 CS 0.5 SCN 0 0 9 9 re B",
        {stream("/FunctionType 4 /Domain [0 1] /Range [0 1 0 1 0 1 0 1]", "{ 0 0 0 }")}));
    file.close();
    const render::PdfCmykCheck check = render::checkPdfPageForCmyk(path, 1);
    QCOMPARE(obstacleName(check.obstacle), "None");
    QCOMPARE(check.spots.size(), size_t(2));
    QVERIFY(check.spots.count("PANTONE 185 C"));
    QVERIFY(check.spots.count("Gold"));
    QVERIFY(check.spots.at("Gold").contains("/DeviceCMYK"));
}

void TestPdfCmyk::spotColoursAgreeByName()
{
    const std::map<QByteArray, QByteArray> gold = {{"Gold", "a"}, {"Silver", "b"}};
    QVERIFY(render::spotColoursAgree(gold, gold));
    QVERIFY(render::spotColoursAgree(gold, {}));
    QVERIFY(render::spotColoursAgree({}, gold));
    QVERIFY(render::spotColoursAgree(gold, {{"Gold", "a"}, {"Copper", "c"}}));
    QVERIFY(!render::spotColoursAgree(gold, {{"Silver", "c"}}));
    QVERIFY(!render::spotColoursAgree({{"Silver", "c"}}, gold));
}

void TestPdfCmyk::unreadableFilesDoNotPass()
{
    const QString path = m_dir.filePath(QStringLiteral("one.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(handMadePdf({}, "0 0 0 1 k 0 0 10 10 re f"));
    file.close();
    QVERIFY(render::checkPdfPageForCmyk(path, 1).passes());
    QCOMPARE(render::checkPdfPageForCmyk(path, 2).obstacle, PdfCmykObstacle::Unreadable);
    QCOMPARE(render::checkPdfPageForCmyk(path, 0).obstacle, PdfCmykObstacle::Unreadable);
    QCOMPARE(render::checkPdfPageForCmyk(m_dir.filePath(QStringLiteral("missing.pdf")), 1)
                 .obstacle,
             PdfCmykObstacle::Unreadable);
    // Content qpdf has to guess at: an inline image that never ends.
    const QString damaged = m_dir.filePath(QStringLiteral("damaged.pdf"));
    QFile broken(damaged);
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write(handMadePdf({}, "0 0 0 1 k BI /W 1 /H 1 /CS /G /BPC 8 ID \x10"));
    broken.close();
    QCOMPARE(obstacleName(render::checkPdfPageForCmyk(damaged, 1).obstacle), "Unreadable");
}

QTEST_MAIN(TestPdfCmyk)
#include "tst_pdfcmyk.moc"
