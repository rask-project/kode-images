#include "SvgModel.h"

#include <Kode/Sdk/DocumentRef.h>
#include <Kode/Sdk/Host.h>

#include <QFile>
#include <QPointer>
#include <QTest>

using namespace Qt::StringLiterals;
using kode::sdk::Host;

namespace
{

// One document's text, edited as Kode would.
class FakeHost final : public Host
{
public:
    QString content;
    QList<kode::sdk::LineBand> bands;
    QPointer<kode::sdk::DocumentRef> document;

    QList<quint64> documents() const override { return {1}; }
    quint64 activeDocument() const override { return 1; }
    kode::sdk::ViewRef *activeView() const override { return nullptr; }
    QUrl activeFolder() const override { return {}; }
    DocumentState documentState(quint64) const override
    {
        return {.url = QUrl{u"file:///test.svg"_s}, .name = u"test.svg"_s, .syntax = u"SVG"_s, .flags = 0};
    }
    qint64 length(quint64) const override { return content.size(); }
    qint64 lineCount(quint64) const override { return content.count(u'\n') + 1; }
    QString text(quint64, qint64 position, qint64 count) const override { return content.mid(position, count); }
    QString line(quint64, qint64 line) const override { return content.split(u'\n').value(line); }
    qint64 lineAt(quint64, qint64 position) const override { return content.first(position).count(u'\n'); }
    qint64 lineStart(quint64, qint64 line) const override
    {
        qint64 start{0};
        for (qint64 i{0}; i < line; ++i) {
            start = content.indexOf(u'\n', start) + 1;
        }
        return start;
    }
    bool applyEdits(quint64, const QList<kode::sdk::Edit> &edits) override
    {
        for (const kode::sdk::Edit &edit : edits | std::views::reverse) {
            content.replace(edit.position, edit.count, edit.text);
        }
        document->noteEdited();
        return true;
    }
    bool save(quint64) override { return true; }
    void setMarks(quint64, const QList<kode::sdk::LineMark> &, QObject *) override {}
    void setLabels(
        quint64,
        const QList<kode::sdk::LineLabel> &,
        const QList<kode::sdk::LabelRun> &,
        qint64,
        QObject *
    ) override
    {}
    void setBands(quint64, const QList<kode::sdk::LineBand> &made) override { bands = made; }
    void setActions(quint64, const QList<kode::sdk::LineAction> &) override {}
    bool labelColumn(quint64) const override { return false; }
    void setLabelColumn(quint64, bool) override {}
    void open(const QUrl &, qint32, qint32) override {}
    void compare(const QUrl &, const QString &, const QString &, const QStringList &) override {}
    void openText(const QUrl &, const QString &, const QString &) override {}
    void merge(const QUrl &, const QString &) override {}
    void openFolder(const QUrl &, bool) override {}
    void closeFolder(const QUrl &) override {}
    void followMove(const QUrl &, const QUrl &) override {}
    void setBuildFolder(const QUrl &, const QUrl &) override {}
    QUrl buildFolder(const QUrl &) const override { return {}; }
    void readFile(const QUrl &, const QObject *, BytesRead) override {}
    void writeFile(const QUrl &, const QByteArray &, const QObject *, Written) override {}
    void stat(const QUrl &, const QObject *, Stated) override {}
    void list(const QUrl &, const QObject *, Listed) override {}
    void trash(const QUrl &, const QObject *, Written) override {}
    void watch(const QUrl &) override {}
    void unwatch(const QUrl &) override {}
    void decorateFiles(const QUrl &, const QList<kode::sdk::FileDecoration> &) override {}
    void setProblems(const QString &, const QUrl &, const QList<kode::sdk::Problem> &) override {}
    void clearProblems(const QString &) override {}
    void diffLines(
        const QString &,
        const QString &,
        const QObject *,
        std::function<void(QList<kode::sdk::LineChange>)>
    ) override
    {}
    std::unique_ptr<kode::sdk::ProcessRun> startProcess(kode::sdk::Process &) override { return nullptr; }
    PluginInfo pluginFor(const QUrl &) const override { return {}; }
    QObject *service(const QString &) const override { return nullptr; }
    QVariant setting(const QString &, const QString &) const override { return {}; }
    void setSetting(const QString &, const QString &, const QVariant &) override {}
    void setBadge(const QString &, const QUrl &, const QString &) override {}
    void setContext(const QString &, const QString &) override {}
    void showPage(const QString &) override {}
    void registerCommand(kode::sdk::Command &) override {}
};

QString drawing()
{
    QFile file{QStringLiteral(MODEL_SVG)};
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}

} // namespace

class TestSvgModel : public QObject
{
    Q_OBJECT

    std::unique_ptr<FakeHost> m_host;
    std::unique_ptr<kode::sdk::DocumentRef> m_document;
    std::unique_ptr<SvgModel> m_model;

    qint32 indexOf(const QString &id) const
    {
        for (const QVariant &layer : m_model->layers()) {
            const QVariantMap map{layer.toMap()};
            if (map.value(u"label"_s).toString() == id) {
                return map.value(u"index"_s).toInt();
            }
        }
        return -1;
    }

    void choose(const QString &id) { m_model->setSelected(indexOf(id)); }

    static void near(QRectF actual, QRectF expected)
    {
        QVERIFY2(
            std::abs(actual.x() - expected.x()) < 0.01 && std::abs(actual.y() - expected.y()) < 0.01 &&
                std::abs(actual.width() - expected.width()) < 0.01 &&
                std::abs(actual.height() - expected.height()) < 0.01,
            qPrintable(u"(%1 %2 %3 %4)"_s.arg(actual.x()).arg(actual.y()).arg(actual.width()).arg(actual.height()))
        );
    }

private slots:
    void init()
    {
        m_host = std::make_unique<FakeHost>();
        m_host->content = drawing();
        m_document = std::make_unique<kode::sdk::DocumentRef>(*m_host, 1, nullptr);
        m_host->document = m_document.get();
        m_model = std::make_unique<SvgModel>();
        m_model->setDocument(m_document.get());
        QVERIFY(m_model->ready());
    }

    void cleanup()
    {
        m_model.reset();
        m_document.reset();
        m_host.reset();
    }

    void choosesAndBandsTheSource()
    {
        choose(u"dot"_s);
        QCOMPARE(m_model->selectedTag(), u"circle"_s);
        near(m_model->selectedArea(), {50, 40, 20, 20});
        QCOMPARE(m_host->bands.size(), 1);
        QCOMPARE(m_host->bands.constFirst().line, 3);
        QCOMPARE(m_model->elementAt({60, 50}), indexOf(u"dot"_s));
    }

    void movesInsideATransformedGroup()
    {
        choose(u"dot"_s);
        m_model->moveSelected({5, -5});
        QVERIFY(m_host->content.contains(u"translate(5 -5)"_s) || m_host->content.contains(u"translate(5,-5)"_s));
        QCOMPARE(m_model->selectedTag(), u"circle"_s);
        near(m_model->selectedArea(), {55, 35, 20, 20});
    }

    void resizesAndTurnsLive()
    {
        choose(u"wide"_s);
        m_model->setLive({}, {2, 2}, {0, 80}, 0);
        near(m_model->selectionBounds(), {0, 80, 80, 20});
        m_model->commitLive();
        near(m_model->selectedArea(), {0, 80, 80, 20});
        m_model->applyTransform();
        QVERIFY(m_host->content.contains(u"width=\"80\""_s));
        QVERIFY(!m_host->content.contains(u"matrix"_s));
    }

    void setsBounds()
    {
        choose(u"box"_s);
        m_model->setBoundsInUnits({30, 30, 10, 40});
        near(m_model->selectedArea(), {30, 30, 10, 40});
    }

    void groupsDuplicatesAndOrders()
    {
        m_model->setSelection({indexOf(u"group"_s), indexOf(u"wide"_s)});
        m_model->group();
        QCOMPARE(m_model->selectedTag(), u"g"_s);
        m_model->ungroup();
        QVERIFY(m_host->content.contains(u"id=\"group\""_s));
        choose(u"wide"_s);
        m_model->duplicate();
        QCOMPARE(m_host->content.count(u"<rect"_s), 3);
        m_model->reorder(-1000);
        QVERIFY(m_host->content.indexOf(u"fill=\"#0000ff\""_s) < m_host->content.indexOf(u"id=\"group\""_s));
    }

    void alignsToTheCanvas()
    {
        choose(u"wide"_s);
        m_model->align(u"center"_s);
        near(m_model->selectedArea(), {30, 80, 40, 10});
    }

    void drawsAndCombines()
    {
        m_model->setSelected(-1);
        m_model->addShape(u"rect"_s, {10, 10}, {30, 20});
        QCOMPARE(m_model->selectedTag(), u"rect"_s);
        near(m_model->selectedArea(), {10, 10, 20, 10});
        m_model->setSelection({indexOf(u"wide"_s), m_model->selected()});
        QVERIFY(m_model->canCombine());
        m_model->combine(u"union"_s);
        QCOMPARE(m_model->selectedTag(), u"path"_s);
        near(m_model->selectedArea(), {0, 10, 40, 80});
    }

    void editsPathPoints()
    {
        choose(u"wide"_s);
        m_model->convertToPath();
        QVERIFY(m_model->isPath());
        m_model->setEditingPath(true);
        const QVariantList nodes(m_model->pathNodes());
        QVERIFY(nodes.size() >= 4);
        m_model->movePathNode(0, {0, 70}, true);
        QCOMPARE(m_model->selectionBounds().top(), 70);
    }

    void editsValuesAndText()
    {
        choose(u"box"_s);
        m_model->setColor(u"fill"_s, QColor{u"#123456"_s});
        QCOMPARE(m_model->fill(), u"#123456"_s);
        m_model->setValue(u"opacity"_s, u"0.5"_s);
        QCOMPARE(m_model->value(u"opacity"_s), u"0.5"_s);
        m_model->renameId(u"square"_s);
        QCOMPARE(m_model->selectedId(), u"square"_s);
        m_model->setTitle(u"Icon"_s);
        QCOMPARE(m_model->title(), u"Icon"_s);
    }

    void choosesMany()
    {
        choose(u"box"_s);
        m_model->choose(indexOf(u"wide"_s), true);
        QCOMPARE(m_model->selection().size(), 2);
        m_model->choose(indexOf(u"box"_s), true);
        QCOMPARE(m_model->selection().size(), 1);
        m_model->chooseIn({0, 75, 100, 25}, true);
        QCOMPARE(m_model->selection().size(), 1);
        m_model->chooseIn({0, 0, 100, 100}, false);
        QCOMPARE(m_model->selection().size(), 3);
        m_model->chooseSame(u"fill"_s);
    }

    void optimizesAndMakesMonochrome()
    {
        m_model->makeMonochrome();
        QVERIFY(!m_host->content.contains(u"#ff0000"_s));
        QCOMPARE(m_host->content.count(u"currentColor"_s), 3);
        QVERIFY(m_model->optimizedSize(3) <= m_model->size());
    }
};

QTEST_MAIN(TestSvgModel)
#include "tst_svgmodel.moc"
