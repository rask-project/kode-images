#include "SvgSource.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

// tests/sample.svg.
QString sampleText()
{
    QFile file{QStringLiteral(SAMPLE_SVG)};
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}

const QString sample{sampleText()};

using svg::applied;

} // namespace

class TestSvg : public QObject
{
    Q_OBJECT
private slots:
    void readsElementsWhereTheyAre();
    void refusesBrokenXml();
    void drawsACopyWithIds();
    void clipsAsAMask();
    void readsAndSetsColors();
    void replacesAColorEverywhere();
    void findsTheShapeClicked();
    void removesAnElement();
    void movesAnElement();
};

void TestSvg::readsElementsWhereTheyAre()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source.has_value());
    QStringList names;
    for (const svg::Element &element : source->elements) {
        names << element.name;
    }
    QCOMPARE(
        names,
        (QStringList{
            u"svg"_s,
            u"style"_s,
            u"defs"_s,
            u"linearGradient"_s,
            u"stop"_s,
            u"g"_s,
            u"rect"_s,
            u"circle"_s,
            u"path"_s
        })
    );
    const svg::Element &rect{source->elements.at(6)};
    QCOMPARE(sample.sliced(rect.start, rect.end - rect.start), uR"(<rect width="100" height="100" fill="#f00"/>)"_s);
    QCOMPARE(rect.parent, 5);
    QVERIFY(rect.selectable());
    QVERIFY(!source->elements.at(4).selectable());
    QCOMPARE(source->elements.at(5).label, u"Background"_s);
    QCOMPARE(source->elements.at(8).parent, 0);
    QCOMPARE(source->sheets.size(), 1);
    const auto [start, end]{source->sheets.at(0)};
    QCOMPARE(sample.sliced(start, end - start), u".a { fill: #ff0000; }"_s);
}

void TestSvg::refusesBrokenXml()
{
    QVERIFY(!svg::parse(u"<svg><g></svg>"_s).has_value());
}

void TestSvg::drawsACopyWithIds()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source.has_value());
    QSvgRenderer renderer{svg::drawn(sample, *source, {6})};
    QVERIFY(renderer.isValid());
    QVERIFY(renderer.elementExists(source->elements.at(7).id));
    QVERIFY(renderer.elementExists(u"layer"_s));
    // The circle's bounds in its parent's space.
    QCOMPARE(renderer.boundsOnElement(source->elements.at(7).id).center(), QPointF(50, 50));
    QVERIFY(
        QString::fromUtf8(svg::drawn(sample, *source, {6})).contains(uR"(<rect id="kode-6" display="none" width)"_s)
    );
}

void TestSvg::readsAndSetsColors()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source.has_value());
    const svg::Element &rect{source->elements.at(6)};
    const svg::Element &circle{source->elements.at(7)};
    QCOMPARE(svg::declared(sample, rect, u"fill"_s), u"#f00"_s);
    QCOMPARE(svg::declared(sample, circle, u"fill"_s), u"#00ff00"_s);
    QCOMPARE(svg::declared(sample, circle, u"stroke"_s), u"blue"_s);
    QVERIFY(svg::declared(sample, rect, u"stroke"_s).isEmpty());

    QString text{applied(sample, {svg::setProperty(sample, circle, u"fill"_s, u"#123456"_s)})};
    QVERIFY(text.contains(uR"(style="stroke: blue; fill:#123456")"_s));
    text = applied(sample, {svg::setProperty(sample, rect, u"stroke"_s, u"#000000"_s)});
    QVERIFY(text.contains(uR"(<rect stroke="#000000" width)"_s));
    QVERIFY(svg::parse(text).has_value());
}

void TestSvg::replacesAColorEverywhere()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source.has_value());
    const QList<QColor> used{svg::colors(sample, *source)};
    QCOMPARE(used.first(), QColor{Qt::red});
    QVERIFY(used.contains(QColor{Qt::blue}) && used.contains(QColor{Qt::black}));
    const QString text{applied(sample, svg::replaceColor(sample, *source, Qt::red, u"#0000aa"_s))};
    QCOMPARE(text.count(u"#0000aa"_s), 3);
    QVERIFY(!text.contains(u"#f00\""_s));
    QVERIFY(text.contains(u"fill:#00ff00"_s));
}

void TestSvg::findsTheShapeClicked()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source.has_value());
    QSvgRenderer renderer{svg::drawn(sample, *source, {})};
    // The circle over the rect; beside the circle, within its bounds, the rect.
    QCOMPARE(svg::elementAt(renderer, *source, {50, 50}, 4), 7);
    QCOMPARE(svg::elementAt(renderer, *source, {41.5, 41.5}, 4), 6);
    // The line, a pixel off; nothing past the image.
    QCOMPARE(svg::elementAt(renderer, *source, {5.2, 5}, 4), 8);
    QCOMPARE(svg::elementAt(renderer, *source, {150, 150}, 4), -1);
    // Hidden: what is under it.
    QSvgRenderer hidden{svg::drawn(sample, *source, {7})};
    QCOMPARE(svg::elementAt(hidden, *source, {50, 50}, 4), 6);
}

void TestSvg::removesAnElement()
{
    const auto source{svg::parse(sample)};
    QVERIFY(source);
    const svg::Element &group{source->elements.at(5)};
    QVERIFY(sample.sliced(group.start, group.close - group.start).endsWith(u"</g>"_s));
    QCOMPARE(
        sample.sliced(source->elements.at(6).start, source->elements.at(6).close - source->elements.at(6).start),
        uR"(<rect width="100" height="100" fill="#f00"/>)"_s
    );

    // Alone on its lines: they go too.
    const QString withoutGroup{applied(sample, {svg::remove(sample, group)})};
    QVERIFY(!withoutGroup.contains(u"<g"_s));
    QVERIFY(!withoutGroup.contains(u"<rect"_s));
    QVERIFY(withoutGroup.contains(u"</defs>\n  <path"_s));
    QVERIFY(svg::parse(withoutGroup));

    // Beside others on its line: only itself.
    const QString inline_{uR"(<svg xmlns="http://www.w3.org/2000/svg"><rect/><circle r="1"></circle></svg>)"_s};
    const auto shapes{svg::parse(inline_)};
    QVERIFY(shapes);
    const QList<svg::TextEdit> removal{svg::remove(inline_, shapes->elements.at(2))};
    const QString kept{uR"(<svg xmlns="http://www.w3.org/2000/svg"><rect/></svg>)"_s};
    QCOMPARE(applied(inline_, removal), kept);
}

void TestSvg::movesAnElement()
{
    const QString text{
        uR"svg(<svg xmlns="http://www.w3.org/2000/svg"><rect/><circle transform="translate(1, 2) scale(2)"/><path transform="rotate(45)"/></svg>)svg"_s
    };
    const auto source{svg::parse(text)};
    QVERIFY(source);
    const QList<svg::TextEdit> moves{
        svg::translate(text, source->elements.at(1), {3, -4.5}),
        svg::translate(text, source->elements.at(2), {0.5, 0}),
        svg::translate(text, source->elements.at(3), {10, 10}),
    };
    const QString moved{applied(text, moves)};
    const QString expected{
        uR"svg(<svg xmlns="http://www.w3.org/2000/svg"><rect transform="translate(3 -4.5)"/><circle transform="translate(1.5 2) scale(2)"/><path transform="translate(10 10) rotate(45)"/></svg>)svg"_s
    };
    QCOMPARE(moved, expected);

    // Drawn moved: the copy's changes.
    const auto sampled{svg::parse(sample)};
    QVERIFY(sampled);
    const QList<svg::TextEdit> shift{svg::translate(sample, sampled->elements.at(7), {5, 0})};
    QSvgRenderer shifted{svg::drawn(sample, *sampled, {}, shift)};
    const QString &circle{sampled->elements.at(7).id};
    const QRectF placed{shifted.transformForElement(circle).mapRect(shifted.boundsOnElement(circle))};
    QCOMPARE(placed.center(), QPointF(55, 50));
}

void TestSvg::clipsAsAMask()
{
    const QString text{QStringLiteral(
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">)svg"
        R"svg(<defs><clipPath id="round"><rect width="100" height="100" rx="40" fill="red"/></clipPath></defs>)svg"
        R"svg(<g clip-path="url(#round)"><rect width="100" height="100" fill="#00f"/></g></svg>)svg"
    )};
    const QString masked{svg::masked(text)};
    QVERIFY(!masked.contains(QStringLiteral("clipPath")));
    QVERIFY(masked.contains(QStringLiteral(R"svg(mask="url(#round)")svg")));
    QSvgRenderer renderer{masked.toUtf8()};
    QVERIFY(renderer.isValid());
    QImage image{100, 100, QImage::Format_ARGB32_Premultiplied};
    image.fill(Qt::transparent);
    QPainter painter{&image};
    renderer.render(&painter);
    painter.end();
    // The corner cut away, the middle drawn in its own color (the clip's red is not painted).
    QCOMPARE(qAlpha(image.pixel(2, 2)), 0);
    QCOMPARE(image.pixelColor(50, 50), QColor{Qt::blue});
    QCOMPARE(svg::masked(QStringLiteral("<svg/>")), QStringLiteral("<svg/>"));
}

QTEST_GUILESS_MAIN(TestSvg)
#include "tst_svg.moc"
