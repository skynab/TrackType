#include <QtTest>

#include "gpuchoice.h"

using GpuChoice::Gpu;

// GpuChoice: a GPU with its own memory before an integrated one, and the Large
// model only on such a one with room for it.
class GpuChoiceTest : public QObject
{
    Q_OBJECT

private slots:
    void choice_data();
    void choice();
};

void GpuChoiceTest::choice_data()
{
    constexpr quint64 GB = quint64(1024) * 1024 * 1024;
    const Gpu integrated{true, 16 * GB};
    const Gpu small{false, 2 * GB};
    const Gpu card{false, 4 * GB - 200 * 1024 * 1024};   // as a "4 GB" card reports

    QTest::addColumn<QList<Gpu>>("gpus");
    QTest::addColumn<int>("preferred");
    QTest::addColumn<bool>("large");
    QTest::newRow("none")             << QList<Gpu>{} << -1 << false;
    QTest::newRow("integrated")       << QList<Gpu>{integrated} << 0 << false;
    QTest::newRow("card")             << QList<Gpu>{card} << 0 << true;
    QTest::newRow("little memory")    << QList<Gpu>{small} << 0 << false;
    QTest::newRow("integrated first") << QList<Gpu>{integrated, card} << 1 << true;
    QTest::newRow("card first")       << QList<Gpu>{card, integrated} << 0 << true;
}

void GpuChoiceTest::choice()
{
    QFETCH(QList<Gpu>, gpus);
    QTEST(GpuChoice::preferred(gpus), "preferred");
    QTEST(GpuChoice::runsLargeModel(gpus), "large");
}

QTEST_GUILESS_MAIN(GpuChoiceTest)
#include "tst_gpuchoice.moc"
