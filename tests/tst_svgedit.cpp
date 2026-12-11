#include "SvgEdit.h"
#include "SvgOptimize.h"
#include "SvgPath.h"

#include <QFile>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

QString read(const char *file)
{
    QFile source{QString::fromUtf8(file)};
    return source.open(QIODevice::ReadOnly) ? QString::fromUtf8(source.readAll()) : QString{};
}

// tests/edit.svg.
const QString document{read(EDIT_SVG)};

// `body` with "{ns}" as SVG's namespace declaration.
QString ns(QString body)
{
    return body.replace(u"{ns}"_s, QStringLiteral("xmlns=\"http:/") + QStringLiteral("/www.w3.org/2000/svg\""));
}

svg::Source parsed(const QString &text)
{
    auto source{svg::parse(text)};
    return source ? std::move(*source) : svg::Source{};
}

qint32 indexOf(const svg::Source &source, const QString &id)
{
    return svg::referenced(source, u"#"_s + id);
}

QString made(const QString &text, const svg::Change &change)
{
    return svg::applied(text, change.edits);
}

// The element names the change chose, from its positions in the text after it.
QStringList chosenNames(const QString &after, const svg::Change &change)
{
    const svg::Source source{parsed(after)};
    QStringList names;
    for (const qint64 position : change.chosen) {
        const qint32 index{svg::elementStartingAt(source, position)};
        names.emplace_back(index >= 0 ? source.elements.at(index).name : u"?"_s);
    }
    return names;
}

bool near(QPointF a, QPointF b)
{
    return QLineF{a, b}.length() < 1e-3;
}

} // namespace

class TestSvgEdit : public QObject
{
    Q_OBJECT
private slots:
    void readsPaths();
    void readsArcs();
    void editsPathPoints();
    void drawsShapesAsPaths();
    void parsesTransforms();
    void mergesTransforms();
    void copiesWithWhatTheyUse();
    void pastesWithUniqueIds();
    void duplicates();
    void reorders();
    void groupsAndUngroups();
    void inserts();
    void renamesIdsAndReferences();
    void editsTextContent();
    void editsTextLines();
    void findsWhereValuesComeFrom();
    void findsGradientStops();
    void setsAndClearsAttributes();
    void mapsPositions();
    void optimizes();
};

void TestSvgEdit::readsPaths()
{
    const svg::Path path{svg::parsePath(u"m10 10 h5 v5 l-5 0 z M0 0 c1 1 2 2 3 3 s4 4 5 5 q1 0 2 2 t2 2"_s)};
    QCOMPARE(path.size(), 10);
    QCOMPARE(path.at(1).points.at(0), QPointF(15, 10));
    QCOMPARE(path.at(2).points.at(0), QPointF(15, 15));
    QCOMPARE(path.at(4).type, u'Z');
    QCOMPARE(path.at(6).type, u'C');
    // S: the last control reflected.
    QCOMPARE(path.at(7).points.at(0), QPointF(4, 4));
    QCOMPARE(path.at(7).points.at(2), QPointF(8, 8));
    QCOMPARE(path.at(8).type, u'Q');
    QCOMPARE(path.at(8).points.at(0), QPointF(9, 8));
    // T: the quadratic's control reflected.
    QCOMPARE(path.at(9).points.at(0), QPointF(11, 12));
    QCOMPARE(path.at(9).points.at(1), QPointF(12, 12));
    QCOMPARE(svg::pathText(svg::parsePath(u"M0 0L1.5 2Z"_s)), u"M0 0 L1.5 2 Z"_s);
    // Implicit lines after a moveto.
    QCOMPARE(svg::parsePath(u"M0 0 10 10 20 0"_s).size(), 3);
}

void TestSvgEdit::readsArcs()
{
    // Flags written without spaces.
    const svg::Path path{svg::parsePath(u"M0 0 a10 10 0 0110 10"_s)};
    QVERIFY(path.size() >= 2);
    QCOMPARE(path.constLast().type, u'C');
    QVERIFY(near(path.constLast().points.constLast(), {10, 10}));
    // A half circle: two quarter turns, its middle a radius away from the center.
    const svg::Path half{svg::parsePath(u"M0 0 A5 5 0 0 1 10 0"_s)};
    QCOMPARE(half.size(), 3);
    QVERIFY(near(half.at(1).points.constLast(), {5, -5}));
}

void TestSvgEdit::editsPathPoints()
{
    const svg::Path path{svg::parsePath(u"M0 0 C0 10 10 10 10 0 C10 -10 20 -10 20 0"_s)};
    const QList<svg::PathNode> nodes{svg::nodes(path)};
    QCOMPARE(nodes.size(), 7);
    QCOMPARE(std::ranges::count_if(nodes, &svg::PathNode::anchor), 3);
    // An anchor takes its controls along.
    const svg::Path moved{svg::moveNode(path, 1, 2, {10, 5})};
    QCOMPARE(moved.at(1).points.at(1), QPointF(10, 15));
    QCOMPARE(moved.at(2).points.at(0), QPointF(10, -5));
    // Removed: the curves joined.
    const svg::Path joined{svg::removeNode(path, 1)};
    QCOMPARE(joined.size(), 2);
    QCOMPARE(joined.at(1).points.at(0), QPointF(0, 10));
    // Split: the curve kept, a new anchor on it.
    const svg::Path split{svg::splitSegment(path, 1, 0.5)};
    QCOMPARE(split.size(), 4);
    QVERIFY(near(split.at(1).points.at(2), {5, 7.5}));
    const svg::SegmentHit hit{svg::nearestSegment(path, {5, 7.5})};
    QCOMPARE(hit.command, 1);
    QVERIFY(hit.distance < 0.5);
    QCOMPARE(svg::startOf(path, 2), QPointF(10, 0));
}

void TestSvgEdit::drawsShapesAsPaths()
{
    const svg::Source source{parsed(document)};
    const auto box{svg::shapePath(document, source.elements.at(indexOf(source, u"box"_s)))};
    QVERIFY(box);
    QCOMPARE(box->boundingRect(), QRectF(0, 0, 10, 10));
    const auto circle{svg::shapePath(document, source.elements.at(indexOf(source, u"box"_s) + 1))};
    QVERIFY(circle);
    QCOMPARE(circle->boundingRect(), QRectF(3, 3, 4, 4));
    QVERIFY(!svg::shapePath(document, source.elements.at(indexOf(source, u"group"_s))));
    // Through a QPainterPath and back.
    const svg::Path back{svg::pathOf(*box)};
    QCOMPARE(svg::painterPath(back).boundingRect(), QRectF(0, 0, 10, 10));
    QCOMPARE(back.constLast().type, u'Z');
    QCOMPARE(svg::lengthOf(u"12.5px"), 12.5);
}

void TestSvgEdit::parsesTransforms()
{
    QCOMPARE(svg::transformOf(u"translate(10 5)").map(QPointF(1, 1)), QPointF(11, 6));
    // The last one listed first: scaled, then moved.
    QCOMPARE(svg::transformOf(u"translate(10,0) scale(2)").map(QPointF(1, 1)), QPointF(12, 2));
    QVERIFY(near(svg::transformOf(u"rotate(90 5 5)").map(QPointF(10, 5)), {5, 10}));
    QCOMPARE(svg::transformOf(u"matrix(1 0 0 1 3 4)").map(QPointF(0, 0)), QPointF(3, 4));
    QCOMPARE(svg::transformText(QTransform::fromTranslate(1, 2)), u"translate(1 2)"_s);
    QCOMPARE(svg::transformText(QTransform::fromScale(2, 3)), u"scale(2 3)"_s);
    QCOMPARE(svg::number(-0.0001), u"0"_s);
    QCOMPARE(svg::number(1.23456), u"1.235"_s);
}

void TestSvgEdit::mergesTransforms()
{
    const QString text{ns(QStringLiteral(R"x(<svg {ns}><rect transform="matrix(1 0 0 1 5 5) rotate(10)"/></svg>)x"))};
    const svg::Source source{parsed(text)};
    const QString scaled{
        svg::applied(text, {svg::transform(text, source.elements.at(1), QTransform::fromScale(2, 2))})
    };
    QVERIFY(scaled.contains(u"matrix(2 0 0 2 10 10) rotate(10)"_s));
}

void TestSvgEdit::copiesWithWhatTheyUse()
{
    const svg::Source source{parsed(document)};
    const QString copied{svg::fragment(document, source, {indexOf(source, u"line"_s)}, u"0 0 100 100"_s)};
    // The gradient it uses, and the one that one refers to.
    QVERIFY(copied.contains(u"id=\"lit\""_s));
    QVERIFY(copied.contains(u"id=\"base\""_s));
    QVERIFY(copied.contains(u"viewBox=\"0 0 100 100\""_s));
    QVERIFY(svg::parse(copied));
    QVERIFY(!copied.contains(u"<rect"_s));
}

void TestSvgEdit::pastesWithUniqueIds()
{
    const svg::Source source{parsed(document)};
    const auto change{svg::paste(
        document,
        source,
        indexOf(source, u"line"_s),
        ns(QStringLiteral(R"x(<svg {ns}><metadata/><rect id="box" fill="url(#box)"/><circle/></svg>)x"))
    )};
    QVERIFY(change);
    const QString after{made(document, *change)};
    QVERIFY(svg::parse(after));
    QVERIFY(after.contains(QStringLiteral(R"x(<rect id="box-2" fill="url(#box-2)"/>)x")));
    QVERIFY(!after.contains(u"<metadata"_s));
    QCOMPARE(chosenNames(after, *change), (QStringList{u"rect"_s, u"circle"_s}));
    // Elements alone, at the root's end.
    const auto loose{svg::paste(document, source, -1, u"<ellipse rx=\"1\" ry=\"2\"/>"_s)};
    QVERIFY(loose);
    const QString appended{made(document, *loose)};
    QVERIFY(appended.contains(u"  <ellipse rx=\"1\" ry=\"2\"/>\n</svg>"_s));
    QCOMPARE(chosenNames(appended, *loose), QStringList{u"ellipse"_s});
    QVERIFY(!svg::paste(document, source, -1, u"not svg <"_s));
}

void TestSvgEdit::duplicates()
{
    const svg::Source source{parsed(document)};
    const qint32 box{indexOf(source, u"box"_s)};
    const qint32 line{indexOf(source, u"line"_s)};
    const svg::Change change{svg::duplicate(document, source, {box, line}, {QPointF{5, 5}, QPointF{}})};
    const QString after{made(document, change)};
    QVERIFY(svg::parse(after));
    QVERIFY(after.contains(QStringLiteral(R"svg(<rect id="box" width="10" height="10"/>
    <rect transform="translate(5 5)" id="box-2" width="10" height="10"/>)svg")));
    QVERIFY(after.contains(QStringLiteral(R"x(<path id="line-2" d="M0 0 L10 10")x")));
    QCOMPARE(chosenNames(after, change), (QStringList{u"rect"_s, u"path"_s}));
}

void TestSvgEdit::reorders()
{
    const svg::Source source{parsed(document)};
    const qint32 box{indexOf(source, u"box"_s)};
    const svg::Change forward{svg::reorder(document, source, box, 1)};
    const QString after{made(document, forward)};
    QVERIFY(after.indexOf(u"<circle"_s) < after.indexOf(u"<rect"_s));
    QCOMPARE(chosenNames(after, forward), QStringList{u"rect"_s});
    // Already first among its siblings.
    QVERIFY(svg::reorder(document, source, box, -1).edits.isEmpty());
    // To the front: past every drawn sibling (the root's: defs is not drawn).
    const qint32 group{indexOf(source, u"group"_s)};
    const QString front{made(document, svg::reorder(document, source, group, 100))};
    QVERIFY(front.indexOf(u"<g"_s) > front.indexOf(u"<text"_s));
    QVERIFY(svg::parse(front));
}

void TestSvgEdit::groupsAndUngroups()
{
    const svg::Source source{parsed(document)};
    const qint32 line{indexOf(source, u"line"_s)};
    const svg::Change grouped{svg::group(document, source, {line, line + 1})};
    const QString after{made(document, grouped)};
    QVERIFY(svg::parse(after));
    QVERIFY(after.contains(QStringLiteral(R"svg(  <g>
    <path id="line")svg")));
    QVERIFY(after.contains(QStringLiteral(R"svg(    <text x="1" y="9">A &amp; B</text>
  </g>)svg")));
    QCOMPARE(chosenNames(after, grouped), QStringList{u"g"_s});

    const svg::Change ungrouped{svg::ungroup(document, source, indexOf(source, u"group"_s))};
    const QString flat{made(document, ungrouped)};
    QVERIFY(svg::parse(flat));
    QVERIFY(!flat.contains(u"id=\"group\""_s));
    // The group's transform before theirs, its fill where they have none.
    QVERIFY(flat.contains(
        QStringLiteral(R"x(<rect transform="translate(10 0)" fill="#0f0" id="box" width="10" height="10"/>)x")
    ));
    QVERIFY(flat.contains(QStringLiteral(R"x(fill="#000")x")));
    QCOMPARE(chosenNames(flat, ungrouped), (QStringList{u"rect"_s, u"circle"_s}));
}

void TestSvgEdit::inserts()
{
    const svg::Source source{parsed(document)};
    const svg::Change change{svg::insert(document, source, indexOf(source, u"group"_s), u"<rect width=\"1\"/>"_s)};
    const QString after{made(document, change)};
    QVERIFY(after.contains(QStringLiteral(R"svg(fill="#000"/>
    <rect width="1"/>
  </g>)svg")));
    QCOMPARE(chosenNames(after, change), QStringList{u"rect"_s});
}

void TestSvgEdit::renamesIdsAndReferences()
{
    const svg::Source source{parsed(document)};
    const QString after{svg::applied(document, svg::renameId(document, source, indexOf(source, u"lit"_s), u"shine"_s))};
    QVERIFY(after.contains(u"id=\"shine\""_s));
    QVERIFY(after.contains(u"url(#shine)"_s));
    QVERIFY(!after.contains(u"lit"_s));
    const QString base{svg::applied(document, svg::renameId(document, source, indexOf(source, u"base"_s), u"b"_s))};
    QVERIFY(base.contains(QStringLiteral(R"x(href="#b")x")));
}

void TestSvgEdit::editsTextContent()
{
    const svg::Source source{parsed(document)};
    const qint32 text{static_cast<qint32>(source.elements.size()) - 1};
    QCOMPARE(svg::contentOf(document, source, text), u"A & B"_s);
    QVERIFY(!svg::contentOf(document, source, indexOf(source, u"group"_s)));
    const QString after{svg::applied(document, svg::setContent(document, source.elements.at(text), u"x < y"_s))};
    QVERIFY(after.contains(u">x &lt; y</text>"_s));
    const QString empty{ns(QStringLiteral(R"x(<svg {ns}><text/></svg>)x"))};
    const svg::Source emptySource{parsed(empty)};
    const QString filled{ns(QStringLiteral(R"x(<svg {ns}><text>Hi</text></svg>)x"))};
    QCOMPARE(svg::applied(empty, svg::setContent(empty, emptySource.elements.at(1), u"Hi"_s)), filled);
}

void TestSvgEdit::editsTextLines()
{
    const QString one{ns(QStringLiteral(R"x(<svg {ns}><text x="5">Hi</text></svg>)x"))};
    const svg::Source oneSource{parsed(one)};
    const QString two{svg::applied(one, svg::setLines(one, oneSource.elements.at(1), u"Hi\nthere"_s))};
    QVERIFY(two.contains(u"<tspan x=\"5\">Hi</tspan><tspan x=\"5\" dy=\"1.2em\">there</tspan>"_s));
    const svg::Source twoSource{parsed(two)};
    QCOMPARE(svg::linesOf(two, twoSource, 1), u"Hi\nthere"_s);
    const QString back{svg::applied(two, svg::setLines(two, twoSource.elements.at(1), u"Bye"_s))};
    QCOMPARE(back, ns(QStringLiteral(R"x(<svg {ns}><text x="5">Bye</text></svg>)x")));
}

void TestSvgEdit::findsWhereValuesComeFrom()
{
    const svg::Source source{parsed(document)};
    const qint32 box{indexOf(source, u"box"_s)};
    QCOMPARE(svg::inheritedFrom(document, source, box, u"fill"_s), indexOf(source, u"group"_s));
    QCOMPARE(svg::inheritedFrom(document, source, box, u"stroke"_s), svg::Origin::None);
    const QString sheet{ns(QStringLiteral(R"x(<svg {ns}><style>rect { stroke: red }</style><rect/></svg>)x"))};
    const svg::Source sheetSource{parsed(sheet)};
    QCOMPARE(svg::inheritedFrom(sheet, sheetSource, 2, u"stroke"_s), svg::Origin::Sheet);
}

void TestSvgEdit::findsGradientStops()
{
    const svg::Source source{parsed(document)};
    QCOMPARE(svg::stopsOf(document, source, indexOf(source, u"base"_s)).size(), 2);
    // Through href.
    QCOMPARE(svg::stopsOf(document, source, indexOf(source, u"lit"_s)).size(), 2);
    QCOMPARE(svg::referenced(source, u"url(#lit)"), indexOf(source, u"lit"_s));
    QCOMPARE(svg::referenced(source, u"none"), -1);
}

void TestSvgEdit::setsAndClearsAttributes()
{
    const svg::Source source{parsed(document)};
    const svg::Element &box{source.elements.at(indexOf(source, u"box"_s))};
    QCOMPARE(svg::applied(document, svg::setAttribute(document, box, u"width"_s, u"20"_s)).count(u"width=\"20\""_s), 1);
    QVERIFY(
        !svg::applied(document, svg::setAttribute(document, box, u"width"_s, {})).contains(u"<rect id=\"box\" width"_s)
    );
    QVERIFY(
        svg::applied(document, svg::setAttribute(document, box, u"rx"_s, u"a\"b"_s)).contains(u"rx=\"a&quot;b\""_s)
    );
    const QString styled{ns(QStringLiteral(R"x(<svg {ns}><rect style="fill:red;stroke:blue" fill="red"/></svg>)x"))};
    const svg::Source styledSource{parsed(styled)};
    const QString cleared{ns(QStringLiteral(R"x(<svg {ns}><rect style="stroke:blue"/></svg>)x"))};
    QCOMPARE(svg::applied(styled, svg::clearProperty(styled, styledSource.elements.at(1), u"fill"_s)), cleared);
}

void TestSvgEdit::mapsPositions()
{
    const QList<svg::TextEdit> edits{
        {.position = 2, .count = 1, .text = u"xyz"_s},
        {.position = 8, .count = 0, .text = u"ab"_s}
    };
    QCOMPARE(svg::mapped(edits, 5), 7);
    QCOMPARE(svg::mapped(edits, 9), 13);
    // An insertion at a position: after it.
    QCOMPARE(svg::mapped(edits, 8), 12);
    const svg::TextEdit diff{svg::difference(u"abcdef"_s, u"abXYef"_s)};
    QCOMPARE(diff.position, 2);
    QCOMPARE(diff.count, 2);
    QCOMPARE(diff.text, u"XY"_s);
    QCOMPARE(
        svg::applied(
            u"abc"_s,
            {{.position = 1, .count = 0, .text = u"1"_s}, {.position = 1, .count = 0, .text = u"2"_s}}
        ),
        u"a12bc"_s
    );
}

void TestSvgEdit::optimizes()
{
    const QString text{
        ns(QStringLiteral(R"x(<svg {ns} xmlns:inkscape="http:/x/inkscape" inkscape:version="1" viewBox="0 0 10.0000 10">
  <!-- made by hand -->
  <metadata><x/></metadata>
  <defs><linearGradient id="unused"/><linearGradient id="used"/></defs>
  <g><g/></g>
  <path d="M0.12345 0.5a1 1 0 011 1" fill="#AABBCC" stroke="url(#used)" inkscape:label="p"/>
</svg>)x"))
    };
    const QString small{svg::optimized(text, {})};
    QVERIFY(svg::parse(small));
    QVERIFY(!small.contains(u"inkscape"_s));
    QVERIFY(!small.contains(u"made by hand"_s));
    QVERIFY(!small.contains(u"metadata"_s));
    QVERIFY(!small.contains(u"unused"_s));
    QVERIFY(small.contains(u"id=\"used\""_s));
    QVERIFY(!small.contains(u"<g"_s));
    // Arc flags untouched, decimals rounded, the leading zero dropped.
    QVERIFY(small.contains(u"d=\"M.123 .5a1 1 0 011 1\""_s));
    QVERIFY(small.contains(u"viewBox=\"0 0 10 10\""_s));
    QVERIFY(small.contains(u"#ABC"_s));
    QVERIFY(small.size() < text.size());
    // Nothing asked: nothing changed.
    QCOMPARE(
        svg::optimized(
            text,
            {.decimals = -1,
             .comments = false,
             .editorData = false,
             .emptyGroups = false,
             .unusedDefinitions = false,
             .colors = false}
        ),
        text
    );
}

QTEST_GUILESS_MAIN(TestSvgEdit)
#include "tst_svgedit.moc"
