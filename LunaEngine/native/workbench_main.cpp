#include "workbench.h"

#include <QtCore/QStandardPaths>
#include <QtWidgets/QApplication>

int main(int argc, char **argv) {
	QApplication app(argc, argv);
	app.setApplicationName("Lunagram Plugin Workbench");
	const auto directory = app.applicationDirPath();
#ifdef Q_OS_WIN
	const auto python = directory + "/lunagram-runtime/python.exe";
#else
	const auto python = directory + "/lunagram-runtime/bin/python3";
#endif
	const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	Luna::Workbench window(python, data.isEmpty() ? QString() : data + "/Lunagram/plugins/logs");
	window.show();
	return app.exec();
}
