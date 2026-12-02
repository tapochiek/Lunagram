#include "lifecycle.h"
#include "preview.h"

#include <QtCore/QJsonDocument>

#include <QtCore/QCommandLineParser>
#include <QtCore/QCoreApplication>
#include <QtCore/QTextStream>

int main(int argc, char **argv) {
	QCoreApplication app(argc, argv);
	QCommandLineParser parser;
	parser.setApplicationDescription("Load and disable a trusted plugin with your OS user privileges.");
	parser.addHelpOption();
	parser.addOption({ "preview", "Inspect one file without executing it. Takes python and plugin arguments." });
	parser.addOption({ "approve-sha256", "Approve execution of these exact plugin bytes.", "digest" });
	parser.addOption({ "timeout-ms", "Deadline for each lifecycle transition.", "ms", "5000" });
	parser.addOption({ "reload", "Repeat the lifecycle in a fresh worker." });
	parser.addPositionalArgument("python", "Absolute path to the installed Python 3.11 interpreter.");
	parser.addPositionalArgument("plugin", "Trusted single-file plugin.");
	parser.addPositionalArgument("logs", "Private log directory.");
	parser.process(app);
	const auto args = parser.positionalArguments();
	if (parser.isSet("preview")) {
		if (args.size() != 2 || parser.isSet("approve-sha256") || parser.isSet("reload")) {
			parser.showHelp(2);
		}
		Luna::Preview preview;
		QObject::connect(&preview, &Luna::Preview::finished, &app, [&](const QJsonObject &value) {
			QTextStream(stdout) << QJsonDocument(value).toJson(QJsonDocument::Compact) << '\n';
			app.exit(value.isEmpty() ? 1 : 0);
		});
		QTimer::singleShot(0, &app, [&] {
			if (!preview.start(args[0], args[1])) {
				app.exit(2);
			}
		});
		return app.exec();
	}
	const auto timeout = parser.value("timeout-ms").toInt();
	if (args.size() != 3 || timeout < 1 || timeout > 60000 || !parser.isSet("approve-sha256")) {
		parser.showHelp(2);
	}

	Luna::Lifecycle runtime(timeout);
	auto remaining = parser.isSet("reload") ? 2 : 1;
	const auto enable = [&] {
		if (!runtime.enable(args[0], args[1], parser.value("approve-sha256"), args[2])) {
			QTextStream(stderr) << "Invalid interpreter, digest or runtime state.\n";
			app.exit(2);
		}
	};
	QObject::connect(&runtime, &Luna::Lifecycle::enabled, &app, [&] {
		QTextStream(stdout) << "Plugin loaded.\n";
		runtime.disable();
	});
	QObject::connect(&runtime, &Luna::Lifecycle::stopped, &app, [&](const QString &error) {
		if (!error.isEmpty()) {
			QTextStream(stderr) << error << '\n';
			app.exit(1);
		} else if (--remaining) {
			QTimer::singleShot(0, &app, enable);
		} else {
			QTextStream(stdout) << "Plugin disabled.\n";
			app.quit();
		}
	});
	QTimer::singleShot(0, &app, enable);
	return app.exec();
}
