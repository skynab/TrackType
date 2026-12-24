#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>

#include "updatechecker.h"

class UpdateCheckerTest : public QObject
{
    Q_OBJECT

private slots:
    void newerRelease_data();
    void newerRelease();
    void checksOnceEnabled();
};

namespace {
QByteArray release(const char* tag, const char* extra = "")
{
    return QByteArray("{\"tag_name\":\"") + tag
        + "\",\"html_url\":\"https://github.com/skynab/TrackType/releases/tag/x\"" + extra + "}";
}
} // namespace

void UpdateCheckerTest::newerRelease_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("version");   // empty: none

    QTest::newRow("newer")       << release("v1.10.0") << "1.10.0";
    QTest::newRow("without v")   << release("1.10")    << "1.10";
    QTest::newRow("same")        << release("v1.9.0")  << "";
    QTest::newRow("same, short") << release("v1.9")    << "";
    QTest::newRow("older")       << release("v1.8.9")  << "";
    QTest::newRow("beta tag")    << release("v2.0.0-beta") << "";
    QTest::newRow("prerelease")  << release("v2.0.0", ",\"prerelease\":true") << "";
    QTest::newRow("draft")       << release("v2.0.0", ",\"draft\":true") << "";
    QTest::newRow("not a tag")   << release("nightly") << "";
    QTest::newRow("not JSON")    << QByteArray("<html>") << "";
    QTest::newRow("elsewhere")
        << QByteArray("{\"tag_name\":\"v2.0.0\",\"html_url\":\"https://example.com/\"}") << "";
    QTest::newRow("not a web page")
        << QByteArray("{\"tag_name\":\"v2.0.0\",\"html_url\":\"file:///bin/sh\"}") << "";
}

void UpdateCheckerTest::newerRelease()
{
    QFETCH(QByteArray, json);
    QFETCH(QString, version);
    const auto found = UpdateChecker::newerRelease(json, QStringLiteral("1.9.0"));
    QCOMPARE(found.has_value(), !version.isEmpty());
    if (found)
        QCOMPARE(found->version, version);
}

void UpdateCheckerTest::checksOnceEnabled()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    int requests = 0;
    connect(&server, &QTcpServer::newConnection, &server, [&]{
        QTcpSocket* s = server.nextPendingConnection();
        connect(s, &QTcpSocket::readyRead, s, [&, s]{
            if (!s->readAll().contains("\r\n\r\n"))
                return;
            ++requests;
            const QByteArray body = release("v9.0.0");
            s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: "
                     + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });

    UpdateChecker checker(QStringLiteral("1.0.0"),
                          QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort())));
    QSignalSpy available(&checker, &UpdateChecker::updateAvailable);
    checker.setEnabled(false);
    checker.setEnabled(true);
    checker.setEnabled(true);
    QTRY_COMPARE(available.count(), 1);
    QCOMPARE(available.at(0).at(0).toString(), QStringLiteral("9.0.0"));
    QCOMPARE(requests, 1);
}

QTEST_GUILESS_MAIN(UpdateCheckerTest)
#include "tst_updatechecker.moc"
