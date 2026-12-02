#include "ImageOps.h"

#include <QTest>

using namespace Qt::StringLiterals;

namespace
{

// 3 × 2: each pixel its own color, the last transparent.
QImage sample()
{
    QImage image{3, 2, QImage::Format_ARGB32};
    image.setPixelColor(0, 0, Qt::red);
    image.setPixelColor(1, 0, Qt::green);
    image.setPixelColor(2, 0, Qt::blue);
    image.setPixelColor(0, 1, Qt::white);
    image.setPixelColor(1, 1, Qt::black);
    image.setPixelColor(2, 1, Qt::transparent);
    return image;
}

} // namespace

class TestImages : public QObject
{
    Q_OBJECT
private slots:
    void readsAndWritesFormats();
    void refusesWhatIsNotAnImage();
    void namesFormatsByExtension();
    void rotatesAndFlips();
    void cropsInsideTheImage();
    void resizes();
    void reducesByBlocks();
    void undoesAndRedoes();
    void dropsTheOldestPastItsBudget();
};

void TestImages::readsAndWritesFormats()
{
    const auto png{images::encode(sample(), "png")};
    QVERIFY(png.has_value());
    const auto decoded{images::decode(*png)};
    QVERIFY2(decoded.has_value(), qPrintable(decoded ? QString{} : decoded.error()));
    QCOMPARE(decoded->format, "png"_ba);
    QCOMPARE(decoded->frames, 1);
    QCOMPARE(decoded->image.pixelColor(1, 0), QColor{Qt::green});
    QCOMPARE(decoded->image.pixelColor(2, 1).alpha(), 0);

    // JPEG has no transparency: over white.
    const auto jpeg{images::encode(sample(), "jpeg")};
    QVERIFY(jpeg.has_value());
    const auto flattened{images::decode(*jpeg)};
    QVERIFY(flattened.has_value());
    QCOMPARE(flattened->format, "jpeg"_ba);
    QVERIFY(flattened->image.pixelColor(2, 1).lightness() > 200);

    QVERIFY(images::canWrite("png"));
    QVERIFY(images::canWrite("jpeg"));
    QVERIFY(!images::canWrite("svg"));
    QVERIFY(!images::encode(sample(), "nothing").has_value());
}

void TestImages::refusesWhatIsNotAnImage()
{
    QVERIFY(!images::decode("not an image"_ba).has_value());
    QVERIFY(!images::decode({}).has_value());
}

void TestImages::namesFormatsByExtension()
{
    QCOMPARE(images::formatFor(u"a/photo.JPG"_s), "jpeg"_ba);
    QCOMPARE(images::formatFor(u"scan.tif"_s), "tiff"_ba);
    QCOMPARE(images::formatFor(u"shot.HEIF"_s), "heic"_ba);
    QCOMPARE(images::formatFor(u"icon.png"_s), "png"_ba);
}

void TestImages::rotatesAndFlips()
{
    const QImage right{images::rotated(sample(), 1)};
    QCOMPARE(right.size(), QSize(2, 3));
    // Clockwise: the bottom-left (white) comes to the top-left.
    QCOMPARE(right.pixelColor(0, 0), QColor{Qt::white});
    QCOMPARE(images::rotated(sample(), -1).pixelColor(0, 0), QColor{Qt::blue});
    QCOMPARE(images::rotated(sample(), 4), sample());
    QCOMPARE(images::rotated(images::rotated(sample(), 2), 2), sample());

    QCOMPARE(images::flipped(sample(), true).pixelColor(0, 0), QColor{Qt::blue});
    QCOMPARE(images::flipped(sample(), false).pixelColor(0, 0), QColor{Qt::white});
}

void TestImages::cropsInsideTheImage()
{
    const QImage part{images::cropped(sample(), QRect{1, 0, 5, 1})};
    QCOMPARE(part.size(), QSize(2, 1));
    QCOMPARE(part.pixelColor(0, 0), QColor{Qt::green});
    QCOMPARE(images::cropped(sample(), QRect{10, 10, 2, 2}), sample());
}

void TestImages::resizes()
{
    QCOMPARE(images::resized(sample(), QSize{6, 4}).size(), QSize(6, 4));
    QCOMPARE(images::resized(sample(), QSize{}), sample());
}

void TestImages::reducesByBlocks()
{
    // Opaque red and transparent: the average is premultiplied, half red at half alpha.
    QImage image{5, 3, QImage::Format_ARGB32};
    image.fill(Qt::transparent);
    for (qint32 y{0}; y < 3; ++y) {
        image.setPixel(0, y, qRgba(255, 0, 0, 255));
    }
    const QImage half{images::reduced(image, 2)};
    QCOMPARE(half.size(), QSize(3, 2));
    QCOMPARE(half.format(), QImage::Format_ARGB32_Premultiplied);
    QCOMPARE(half.pixelColor(0, 0).alpha(), 127);
    QCOMPARE(half.pixelColor(0, 0).red(), 255);
    // The last row, one pixel tall: averaged over it alone.
    QCOMPARE(half.pixelColor(0, 1).red(), 255);
    QCOMPARE(half.pixelColor(0, 1).alpha(), 127);
    QCOMPARE(half.pixelColor(2, 1).alpha(), 0);
    QCOMPARE(images::reduced(image, 1), image);
}

void TestImages::undoesAndRedoes()
{
    images::History history{1'000'000};
    history.reset(sample());
    QVERIFY(!history.modified() && !history.canUndo());
    history.push(images::rotated(sample(), 1));
    history.push(images::rotated(sample(), 2));
    QVERIFY(history.modified());
    history.undo();
    QCOMPARE(history.current().size(), QSize(2, 3));
    QVERIFY(history.canRedo());
    history.undo();
    QVERIFY(!history.modified());
    history.redo();
    history.markSaved();
    QVERIFY(!history.modified());

    // A new edit drops what could be redone; reverting is one more step.
    history.push(images::flipped(sample(), true));
    QVERIFY(!history.canRedo());
    history.revert();
    QVERIFY(!history.modified());
    QCOMPARE(history.current().size(), QSize(2, 3));
    history.undo();
    QVERIFY(history.modified());
}

void TestImages::dropsTheOldestPastItsBudget()
{
    const QImage image{sample()};
    images::History history{image.sizeInBytes() * 3};
    history.reset(image);
    for (qint32 i{0}; i < 5; ++i) {
        history.push(images::rotated(image, 2));
    }
    qint32 undone{0};
    while (history.canUndo()) {
        history.undo();
        ++undone;
    }
    QCOMPARE(undone, 2);
    // What was saved is gone: modified whatever is shown.
    QVERIFY(history.modified());

    // Larger than the budget alone, the last step still undoes.
    images::History small{image.sizeInBytes() / 2};
    small.reset(image);
    small.push(images::rotated(image, 1));
    small.push(images::rotated(image, 2));
    QVERIFY(small.canUndo());
    small.undo();
    QVERIFY(!small.canUndo());
    QCOMPARE(small.current().size(), images::rotated(image, 1).size());
}

QTEST_GUILESS_MAIN(TestImages)
#include "tst_images.moc"
