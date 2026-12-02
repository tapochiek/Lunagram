#include "workbench.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtGui/QCloseEvent>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

namespace Luna {

Workbench::Workbench(QString python, QString logs)
: _python(std::move(python))
, _logs(std::move(logs)) {
	setWindowTitle(tr("Lunagram Plugin Workbench"));
	resize(580, 350);
	auto layout = new QVBoxLayout(this);
	auto actions = new QHBoxLayout();
	layout->addLayout(actions);
	_create = new QPushButton(tr("New plugin…"), this);
	_open = new QPushButton(tr("Open plugin…"), this);
	_stop = new QPushButton(tr("Disable"), this);
	auto refresh = new QPushButton(tr("Refresh log"), this);
	for (auto button : { _create, _open, _stop, refresh }) {
		actions->addWidget(button);
	}
	_stop->setEnabled(false);
	_status = new QLabel(tr("Choose a local plugin or create one from the template."), this);
	_status->setTextFormat(Qt::PlainText);
	_status->setWordWrap(true);
	layout->addWidget(_status);
	_log = new QPlainTextEdit(this);
	_log->setReadOnly(true);
	layout->addWidget(_log);
	connect(_create, &QPushButton::clicked, this, [this] {
		const auto path = QFileDialog::getSaveFileName(this, tr("Create plugin"),
			"hello_world.plugin", tr("Python plugins (*.plugin *.py)"));
		if (!path.isEmpty() && createPlugin(path)) {
			inspect(path);
		}
	});
	connect(_open, &QPushButton::clicked, this, [this] {
		const auto path = QFileDialog::getOpenFileName(this, tr("Select plugin"),
			QString(), tr("Python plugins (*.plugin *.py)"));
		if (!path.isEmpty()) {
			inspect(path);
		}
	});
	connect(refresh, &QPushButton::clicked, this, &Workbench::refreshLog);
	connect(&_preview, &Preview::finished, this, &Workbench::review);
	connect(_stop, &QPushButton::clicked, this, [this] {
		_stop->setEnabled(false);
		_status->setText(tr("Stopping plugin…"));
		_runtime.disable();
	});
	connect(&_runtime, &Lifecycle::enabled, this, [this] {
		_status->setText(tr("Running %1").arg(_path));
		_stop->setEnabled(true);
		refreshLog();
	});
	connect(&_runtime, &Lifecycle::stopped, this, [this](const QString &error) {
		setSelecting(true);
		_stop->setEnabled(false);
		_status->setText(error.isEmpty() ? tr("Plugin disabled.") : error);
		refreshLog();
		if (_closing) {
			close();
		}
	});
}

void Workbench::setSelecting(bool allowed) {
	_create->setEnabled(allowed);
	_open->setEnabled(allowed);
}

bool Workbench::createPlugin(const QString &path) {
	if (!QFile::copy(":/examples/hello_world.plugin", path)) {
		_status->setText(tr("Could not create the file. Choose a new, writable filename."));
		return false;
	}
	// Resource files are read-only. The user's copy is an editable source file.
	if (!QFile::setPermissions(path, QFile::permissions(path) | QFile::WriteOwner)) {
		_status->setText(tr("The template was copied but could not be made writable."));
		return false;
	}
	return true;
}

void Workbench::inspect(const QString &path) {
	if (!_open->isEnabled() || _runtime.busy()) {
		return;
	}
	_logPath.clear();
	_log->clear();
	_path = QFileInfo(path).absoluteFilePath();
	if (!_preview.start(_python, _path)) {
		_status->setText(tr("Could not start plugin inspection."));
		return;
	}
	_status->setText(tr("Inspecting %1").arg(_path));
	setSelecting(false);
}

void Workbench::review(const QJsonObject &manifest) {
	setSelecting(true);
	if (manifest.isEmpty()) {
		_status->setText(tr("Inspection failed. Check the runtime and plugin source."));
		return;
	}
	const auto rejection = manifest.value("rejection").toString();
	if (!rejection.isEmpty()) {
		_status->setText(tr("Plugin cannot run: %1").arg(rejection));
		return;
	}
	QMessageBox box(QMessageBox::Question, tr("Run this plugin?"), QString(),
		QMessageBox::Yes | QMessageBox::Cancel, this);
	box.setTextFormat(Qt::PlainText);
	box.setDefaultButton(QMessageBox::Cancel);
	const auto digest = manifest.value("digest").toString();
	const auto id = manifest.value("id").toString();
	box.setText(tr("%1 (%2), version %3\n%4\nSHA-256: %5\n\n"
		"This Python code can access your files and network and launch programs "
		"with your OS privileges. Only run source you trust.")
		.arg(manifest.value("name").toString(), id, manifest.value("version").toString(),
			_path, digest));
	if (box.exec() != QMessageBox::Yes) {
		_status->setText(tr("Plugin was not started."));
		return;
	}
	if (_logs.isEmpty() || !_runtime.enable(_python, _path, digest, _logs)) {
		_status->setText(tr("Could not start the plugin runtime."));
		return;
	}
	_logPath = QDir(_logs).filePath("plugin-" + id + ".log");
	setSelecting(false);
	_status->setText(tr("Loading %1").arg(_path));
}

void Workbench::refreshLog() {
	QFile log(_logPath);
	if (_logPath.isEmpty() || !log.open(QIODevice::ReadOnly)) {
		return;
	}
	constexpr qint64 limit = 65536;
	log.seek(qMax(qint64(0), log.size() - limit));
	_log->setPlainText(QString::fromUtf8(log.read(limit)));
	_log->moveCursor(QTextCursor::End);
}

void Workbench::closeEvent(QCloseEvent *event) {
	if (_runtime.busy()) {
		event->ignore();
		_closing = true;
		_runtime.disable();
	} else {
		event->accept();
	}
}

} // namespace Luna
