#include "IconFile.h"

#include <QFile>
#include <QJsonDocument>
#include <QTest>

using namespace Qt::StringLiterals;

class TestIcons : public QObject
{
    Q_OBJECT
private slots:
    void readsColors();
    void editsValues();
    void editsTheFill();
    void writesAsIconComposer();
    void composesTheLayers();
};

void TestIcons::readsColors()
{
    const std::optional<QColor> srgb{icons::color(u"extended-srgb:0.75000,0.79000,0.82000,1.00000"_s)};
    QVERIFY(srgb);
    // QColor keeps 16 bits a component: the fifth decimal may move.
    QVERIFY(qAbs(srgb->greenF() - 0.79F) < 1e-4F);
    QVERIFY(icons::colorText(*srgb).startsWith(u"extended-srgb:0.75000,0.790"_s));
    const std::optional<QColor> gray{icons::color(u"extended-gray:0.50000,1.00000"_s)};
    QVERIFY(gray);
    QCOMPARE(qRound(gray->redF() * 100), 50);
    QCOMPARE(qRound(gray->blueF() * 100), 50);
    const std::optional<QColor> p3{icons::color(u"display-p3:0.00000,0.00000,1.00000,1.00000"_s)};
    QVERIFY(p3);
    QVERIFY(p3->blueF() > 0.9F);
    QVERIFY(!icons::color(u"system-blue"_s));
    QVERIFY(!icons::color(u"extended-srgb:1,2"_s));
}

void TestIcons::editsValues()
{
    QFile file{QStringLiteral(SAMPLE_ICON) + u"/icon.json"_s};
    QVERIFY(file.open(QIODevice::ReadOnly));
    QJsonObject icon{QJsonDocument::fromJson(file.readAll()).object()};
    QCOMPARE(icons::value(icon, 1, 0, u"image-name"_s).toString(), u"area.svg"_s);
    QCOMPARE(icons::value(icon, 0, -1, u"shadow.opacity"_s).toDouble(), 0.4);
    QVERIFY(icons::setValue(icon, 0, -1, u"shadow.opacity"_s, 0.8));
    QCOMPARE(icons::value(icon, 0, -1, u"shadow.opacity"_s).toDouble(), 0.8);
    QCOMPARE(icons::value(icon, 0, -1, u"shadow.kind"_s).toString(), u"neutral"_s);
    QVERIFY(icons::setValue(icon, 1, 1, u"hidden"_s, true));
    QVERIFY(icons::value(icon, 1, 1, u"hidden"_s).toBool());
    QCOMPARE(icons::value(icon, 1, 0, u"name"_s).toString(), u"area"_s);
    QVERIFY(icons::setValue(icon, 1, 1, u"hidden"_s, QJsonValue{QJsonValue::Undefined}));
    QVERIFY(icons::value(icon, 1, 1, u"hidden"_s).isUndefined());
    QVERIFY(!icons::setValue(icon, 3, -1, u"hidden"_s, true));
    QVERIFY(!icons::setValue(icon, 0, 5, u"hidden"_s, true));
}

void TestIcons::editsTheFill()
{
    QJsonObject icon;
    QCOMPARE(icons::fill(icon).kind, QString{});
    icons::setFill(icon, icons::solid, QColor{Qt::red});
    QCOMPARE(icons::fill(icon).kind, icons::solid);
    QCOMPARE(icons::fill(icon).color, QColor{Qt::red});
    icons::setFill(icon, {}, {});
    QVERIFY(!icon.contains(u"fill"_s));
}

void TestIcons::writesAsIconComposer()
{
    QFile file{QStringLiteral(SAMPLE_ICON) + u"/icon.json"_s};
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes{file.readAll()};
    QCOMPARE(icons::written(QJsonDocument::fromJson(bytes).object()), bytes);
}

void TestIcons::composesTheLayers()
{
    const QJsonObject icon{QJsonDocument::fromJson(R"({
        "fill": {"solid": "extended-srgb:0.00000,0.00000,1.00000,1.00000"},
        "groups": [{"layers": [{"image-name": "dot.svg", "position": {"scale": 1, "translation-in-points": [200, 200]}}]}]
    })")
                               .object()};
    const QHash<QString, QByteArray> assets{
        {u"dot.svg"_s,
         R"(<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024"><rect x="412" y="412" width="200" height="200" fill="#ff0000"/></svg>)"},
    };
    const QImage image{icons::composed(icon, assets, 256)};
    QCOMPARE(image.size(), QSize(256, 256));
    // The dot, 200 points right and down of the middle (50 pixels at 256).
    QCOMPARE(image.pixelColor(178, 178), QColor{Qt::red});
    QCOMPARE(image.pixelColor(128, 128), QColor{Qt::blue});
    // Outside the rounded square.
    QCOMPARE(image.pixelColor(1, 1).alpha(), 0);
    const QImage round{icons::composed(icon, assets, 256, icons::Shape::Circle)};
    QCOMPARE(round.pixelColor(30, 30).alpha(), 0);
}

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
