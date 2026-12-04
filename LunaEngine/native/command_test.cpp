#include "lifecycle.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QSettings>
#include <QtTest/QtTest>

class CommandTest final : public QObject {
	Q_OBJECT

private Q_SLOTS:
	void originBoundReply() {
		QTemporaryDir logs;
		QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, logs.path());
		const auto path = qEnvironmentVariable("LUNA_GAME_PLUGIN");
		const auto python = qEnvironmentVariable("LUNA_TEST_PYTHON");
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const auto digest = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex();
		Luna::Lifecycle host;
		QSignalSpy enabled(&host, &Luna::Lifecycle::enabled);
		QSignalSpy stopped(&host, &Luna::Lifecycle::stopped);
		const QStringList names{ ".mc", ".osu", ".osumap" };
		QVERIFY(!host.enable(python, path, digest, logs.path(), 0, names));
		QVERIFY(host.enable(python, path, digest, logs.path(), 21, names));
		QVERIFY(enabled.wait());
		QVERIFY(!host.settingsSchema().isEmpty());
		QJsonObject card;
		QStringList notices;
		const auto done = [&](QJsonObject result) { card = result; };
		const auto notify = [&](QString text) { notices.push_back(text); };
		QVERIFY(!host.dispatch(22, ".osumap", done, notify));
		QVERIFY(!host.dispatch(21, ".osumapx", done, notify));
		QVERIFY(!host.dispatch(21, "ordinary message", done, notify));
		QVERIFY(host.dispatch(21, ".OSUMAP", done, notify));
		QVERIFY(host.dispatch(21, ".mc other-server", done, notify));
		QCOMPARE(notices.size(), 1);
		QTRY_VERIFY(card.value("text").toString().contains(".osumap random"));
		card = {};
		QVERIFY(host.dispatch(21, ".osu Cookiezi", done, notify));
		QTRY_VERIFY(card.value("text").toString().contains("Client", Qt::CaseInsensitive));
		auto values = host.commandSettings();
		values.insert("osu_client_secret", "private-fixture");
		values.insert("default_osu_player", "fixture-player");
		host.configure(values);
		host.accountClosed(21);
		QVERIFY(stopped.wait());
		QVERIFY(!host.commandsActive(21));
		QVERIFY(!host.dispatch(21, ".osu", done, notify));
		QVERIFY(host.enable(python, path, digest, logs.path(), 21, names));
		QVERIFY(enabled.wait());
		QCOMPARE(host.commandSettings().value("default_osu_player").toString(), QString("fixture-player"));
#ifdef Q_OS_WIN
		QCOMPARE(host.commandSettings().value("osu_client_secret").toString(), QString("private-fixture"));
		QSettings store(QSettings::IniFormat, QSettings::UserScope, "Lunagram", "PluginSettings");
		const auto stored = store.value("21/" + digest + "/osu_client_secret").toByteArray();
		QVERIFY(!stored.isEmpty());
		QVERIFY(!stored.contains("private-fixture"));
#else
		QVERIFY(host.commandSettings().value("osu_client_secret").toString().isEmpty());
#endif
		host.disable();
		QVERIFY(stopped.wait());
	}
};

QTEST_GUILESS_MAIN(CommandTest)
#include "command_test.moc"
