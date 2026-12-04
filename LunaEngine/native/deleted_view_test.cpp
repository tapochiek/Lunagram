#include "lifecycle.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

class DeletedViewTest final : public QObject {
	Q_OBJECT

private Q_SLOTS:
	void eligibleTextOnly() {
		using Source = Luna::DeletedTextSource;
		QVERIFY((Source{ true, false, false, false, true }.eligible()));
		for (const auto source : {
			Source{ false, false, false, false, true },
			Source{ true, true, false, false, true },
			Source{ true, false, true, false, true },
			Source{ true, false, false, true, true },
			Source{ true, false, false, false, false },
		}) {
			QVERIFY(!source.eligible());
		}
	}

	void approvedAccountOnly() {
		QTemporaryDir directory;
		QVERIFY(directory.isValid());
		const auto path = qEnvironmentVariable("LUNA_VIEW_PLUGIN");
		const auto python = qEnvironmentVariable("LUNA_TEST_PYTHON");
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		auto source = file.readAll();
		const auto hash = QCryptographicHash::hash(source, QCryptographicHash::Sha256).toHex();
		Luna::Lifecycle host;
		QSignalSpy enabled(&host, &Luna::Lifecycle::enabled);
		QSignalSpy stopped(&host, &Luna::Lifecycle::stopped);
		QVERIFY(host.enable(python, path, hash, directory.path()));
		QVERIFY(stopped.wait());
		QVERIFY(!stopped.takeFirst()[0].toString().isEmpty());
		QVERIFY(enabled.isEmpty());
		QVERIFY(host.enable(python, path, hash, directory.path(), 10));
		QVERIFY(!host.viewingDeletedText(10));
		QVERIFY(enabled.wait());
		for (int i = 0; i < 51; ++i) {
			host.recordDeletedText(10, "Chat", QString::number(i));
		}
		host.recordDeletedText(20, "Wrong account", "Do not retain");
		const auto entries = host.deletedText(10);
		QCOMPARE(entries.size(), 50);
		QVERIFY(entries.first().endsWith("Chat\n50"));
		QVERIFY(entries.last().endsWith("Chat\n1"));
		QVERIFY(host.deletedText(20).isEmpty());
		host.recordDeletedText(10, "Chat", QString(5000, QChar('x')));
		QVERIFY(host.deletedText(10).first().endsWith(QString(4096, QChar('x'))));
		QVERIFY(!host.deletedText(10).first().endsWith(QString(4097, QChar('x'))));
		host.accountClosed(20);
		QVERIFY(host.viewingDeletedText(10));
		host.accountClosed(10);
		QVERIFY(host.deletedText(10).isEmpty());
		QVERIFY(stopped.wait());
		QVERIFY(stopped.takeFirst()[0].toString().isEmpty());
		QVERIFY(host.enable(python, path, hash, directory.path(), 10));
		QVERIFY(enabled.wait());
		QVERIFY(host.deletedText(10).isEmpty());
		host.recordDeletedText(10, "Chat", "new session");
		host.disable();
		QVERIFY(host.deletedText(10).isEmpty());
		QVERIFY(stopped.wait());
		QFile passive(directory.filePath("passive.plugin"));
		QVERIFY(passive.open(QIODevice::WriteOnly));
		source.replace("self.enable_deleted_message_view()", "pass");
		QCOMPARE(passive.write(source), source.size());
		passive.close();
		const auto passiveHash = QCryptographicHash::hash(source, QCryptographicHash::Sha256).toHex();
		QVERIFY(host.enable(python, passive.fileName(), passiveHash, directory.path(), 10));
		QVERIFY(enabled.wait());
		QVERIFY(!host.viewingDeletedText(10));
		host.disable();
		QVERIFY(stopped.wait());
	}
};

QTEST_GUILESS_MAIN(DeletedViewTest)
#include "deleted_view_test.moc"
