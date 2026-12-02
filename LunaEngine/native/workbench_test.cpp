#include "workbench.h"

#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>

class WorkbenchTest final : public QObject {
	Q_OBJECT

private Q_SLOTS:
	void createReviewAndRun() {
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const auto path = dir.filePath("my plugin.plugin");
		Luna::Workbench window(qEnvironmentVariable("LUNA_TEST_PYTHON"), dir.path());
		window.show();
		QVERIFY(!window.createPlugin(dir.filePath("sample.txt")));
		QVERIFY(!QFileInfo::exists(dir.filePath("sample.txt")));
		QVERIFY(window.createPlugin(path));
		QFile source(path);
		QVERIFY(source.open(QIODevice::ReadWrite));
		auto body = source.readAll();
		QVERIFY(body.contains("Hello from Lunagram"));
		body.replace("Hello from Lunagram", "My edited greeting");
		QVERIFY(source.resize(0) && source.seek(0));
		QCOMPARE(source.write(body), body.size());
		source.close();
		QVERIFY(!window.createPlugin(path));
		QTimer answer;
		auto choice = QMessageBox::Cancel;
		bool reviewed = false;
		connect(&answer, &QTimer::timeout, &window, [&] {
			if (auto box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				reviewed = box->text().contains(path)
					&& box->text().contains("SHA-256")
					&& box->defaultButton() == box->button(QMessageBox::Cancel);
				box->button(choice)->click();
			}
		});
		answer.start(20);
		auto status = window.findChild<QLabel*>();
		auto log = window.findChild<QPlainTextEdit*>();
		QVERIFY(status && log);
		window.inspect(path);
		QTRY_VERIFY(status->text().contains("not started"));
		QVERIFY(reviewed);
		QVERIFY(!QFileInfo::exists(dir.filePath("plugin-hello_world.log")));
		choice = QMessageBox::Yes;
		window.inspect(path);
		QTRY_VERIFY(log->toPlainText().contains("My edited greeting"));
		for (auto button : window.findChildren<QPushButton*>()) {
			if (button->text() == "Disable") {
				button->click();
				break;
			}
		}
		QTRY_VERIFY(log->toPlainText().contains("Goodbye from Lunagram"));
		QCOMPARE(status->text(), "Plugin disabled.");
		window.inspect(path);
		QTRY_VERIFY(status->text().startsWith("Running "));
		window.close();
		QTRY_VERIFY(!window.isVisible());
	}
};

QTEST_MAIN(WorkbenchTest)
#include "workbench_test.moc"
