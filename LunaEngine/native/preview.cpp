#include "preview.h"

#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>

namespace Luna {

Preview::Preview() {
	_timer.setSingleShot(true);
	_process.setStandardErrorFile(QProcess::nullDevice());
	connect(&_timer, &QTimer::timeout, this, [=] {
		_invalid = true;
		_process.kill();
	});
	connect(&_process, &QProcess::readyReadStandardOutput, this, [=] {
		constexpr auto limit = 128 * 1024;
		if (_invalid || _output.size() + _process.bytesAvailable() > limit) {
			_invalid = true;
			_process.kill();
		} else {
			_output += _process.readAllStandardOutput();
		}
	});
	connect(&_process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			_timer.stop();
			Q_EMIT finished({});
		}
	});
	connect(&_process, &QProcess::finished, this, [=](int code, QProcess::ExitStatus status) {
		_timer.stop();
		auto result = QJsonObject();
		if (!_invalid && code == 0 && status == QProcess::NormalExit) {
			const auto object = QJsonDocument::fromJson(_output).object();
			static const auto digest = QRegularExpression(QStringLiteral("\\A[a-f0-9]{64}\\z"));
			if (digest.match(object.value("digest").toString()).hasMatch()
				&& object.value("name").isString() && object.value("id").isString()
				&& object.value("version").isString() && object.value("rejection").isString()
				&& object.value("permissions").isArray() && object.value("requirements").isArray()) {
				result = object;
			}
		}
		Q_EMIT finished(result);
	});
}

Preview::~Preview() {
	disconnect(&_process, nullptr, this, nullptr);
	if (_process.state() != QProcess::NotRunning) {
		_process.kill();
	}
}

bool Preview::start(const QString &python, const QString &path) {
	if (_process.state() != QProcess::NotRunning || !QFileInfo(python).isAbsolute()) {
		return false;
	}
	_invalid = false;
	_output.clear();
	_timer.start(5000);
	_process.start(python, { "-I", "-m", "lunaengine.preview", QFileInfo(path).absoluteFilePath() });
	return true;
}

} // namespace Luna
