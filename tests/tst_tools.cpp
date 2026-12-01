#include "ImageOps.h"
#include "ImageTools.h"

#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

// 40 × 30, white, a red 10 × 6 block at (12, 8).
QImage framed(const QColor &around)
{
    QImage image{40, 30, QImage::Format_ARGB32};
    image.fill(around);
    QPainter painter{&image};
    painter.fillRect(QRect{12, 8, 10, 6}, Qt::red);
    return image;
}

} // namespace

class TestTools : public QObject
{
    Q_OBJECT
private slots:
    void trimsTheBorder();
    void padsAround();
    void redactsAPart();
    void invertsAndSharpens();
    void straightensWithoutEmptyCorners();
    void drawsMarks();
    void makesIcons();
    void tellsMetadata();
    void keepsWhatWasSaved();
};

void TestTools::trimsTheBorder()
{
    QCOMPARE(images::trimmed(framed(Qt::white)).size(), QSize(10, 6));
    QCOMPARE(images::trimmed(framed(Qt::transparent)).size(), QSize(10, 6));
    // Nothing but border: as it was.
    QImage plain{8, 8, QImage::Format_ARGB32};
    plain.fill(Qt::white);
    QCOMPARE(images::trimmed(plain).size(), QSize(8, 8));
}

void TestTools::padsAround()
{
    const QImage made{images::padded(framed(Qt::white), QMargins{5, 1, 5, 1}, Qt::transparent)};
    QCOMPARE(made.size(), QSize(50, 32));
    QCOMPARE(made.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(made.pixelColor(17, 9), QColor{Qt::red});
}

void TestTools::redactsAPart()
{
    QImage text{64, 32, QImage::Format_ARGB32};
    text.fill(Qt::white);
    for (qint32 x{0}; x < 64; x += 2) {
        text.setPixelColor(x, 10, Qt::black);
    }
    // Pixelated: the stripes no longer alternate.
    const QImage blocks{images::redacted(text, QRect{0, 0, 64, 32}, true)};
    QCOMPARE(blocks.pixelColor(0, 10), blocks.pixelColor(1, 10));
    const QImage filled{images::redacted(text, QRect{60, 30, 20, 20}, false)};
    QCOMPARE(filled.pixelColor(63, 31), QColor{Qt::black});
    QCOMPARE(filled.pixelColor(59, 31), QColor{Qt::white});
}

void TestTools::invertsAndSharpens()
{
    QCOMPARE(images::inverted(framed(Qt::white)).pixelColor(0, 0), QColor{Qt::black});
    QImage soft{9, 9, QImage::Format_ARGB32};
    soft.fill(QColor{100, 100, 100});
    soft.setPixelColor(4, 4, QColor{140, 140, 140});
    const QImage sharp{images::sharpened(soft, 1)};
    QVERIFY(sharp.pixelColor(4, 4).red() > 140);
    QVERIFY(sharp.pixelColor(3, 4).red() < 100);
    QCOMPARE(sharp.pixelColor(0, 0).red(), 100);
}

void TestTools::straightensWithoutEmptyCorners()
{
    QImage image{200, 100, QImage::Format_ARGB32};
    image.fill(Qt::blue);
    const QImage made{images::straightened(image, 10)};
    QVERIFY(made.width() < 200 && made.height() < 100 && made.width() > 120);
    for (const QPoint corner : {QPoint{0, 0}, QPoint{made.width() - 1, 0}, QPoint{0, made.height() - 1}, QPoint{made.width() - 1, made.height() - 1}}) {
        QCOMPARE(made.pixelColor(corner).alpha(), 255);
    }
    QCOMPARE(images::straightened(image, 0).size(), image.size());
}

void TestTools::drawsMarks()
{
    QImage image{100, 100, QImage::Format_ARGB32};
    image.fill(Qt::white);
    const QList<images::Mark> marks{
        {.text = {}, .from = {10, 10}, .to = {90, 10}, .color = Qt::red, .size = 4, .kind = images::Mark::Kind::Arrow},
        {.text = {}, .from = {10, 40}, .to = {50, 80}, .color = Qt::blue, .size = 3, .kind = images::Mark::Kind::Box},
        {.text = {}, .from = {60, 40}, .to = {90, 60}, .color = Qt::yellow, .size = 1, .kind = images::Mark::Kind::Highlight},
    };
    const QImage made{images::annotated(image, marks)};
    QCOMPARE(made.pixelColor(50, 10), QColor{Qt::red});
    QCOMPARE(made.pixelColor(10, 60), QColor{Qt::blue});
    QCOMPARE(made.pixelColor(30, 60), QColor{Qt::white});
    // Over white, the marker's color multiplied in.
    QVERIFY(made.pixelColor(75, 50).blue() < 200 && made.pixelColor(75, 50).red() > 200);
}

void TestTools::makesIcons()
{
    const QImage source{framed(Qt::transparent)};
    QByteArray icns{images::icns(source)};
    QVERIFY(icns.startsWith("icns"));
    QBuffer buffer{&icns};
    QImageReader reader{&buffer, "icns"};
    QVERIFY(reader.imageCount() >= 8);
    QByteArray ico{images::ico(source)};
    QBuffer icoBuffer{&ico};
    QImageReader icoReader{&icoBuffer, "ico"};
    QCOMPARE(icoReader.imageCount(), 7);
    QImage largest;
    for (qint32 index{0}; index < icoReader.imageCount(); ++index) {
        icoReader.jumpToImage(index);
        largest = icoReader.read();
    }
    QCOMPARE(largest.size(), QSize(256, 256));
}

void TestTools::tellsMetadata()
{
    QVERIFY(!images::hasMetadata(*images::encode(framed(Qt::white), "png")));
    QVERIFY(images::hasMetadata(QByteArray{"\xff\xd8\xff\xe1\x00\x10" "Exif\0\0rest", 16}));
}

void TestTools::keepsWhatWasSaved()
{
    images::History history{1'000'000};
    QVERIFY(history.saved() == nullptr);
    history.reset(framed(Qt::white));
    history.push(images::inverted(framed(Qt::white)));
    QVERIFY(history.saved() != nullptr);
    QCOMPARE(history.saved()->pixelColor(0, 0), QColor{Qt::white});
}

QTEST_MAIN(TestTools)
#include "tst_tools.moc"
