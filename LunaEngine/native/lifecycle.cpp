#include "lifecycle.h"

#include <QtCore/QFileInfo>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QRegularExpression>

namespace Luna {

Lifecycle::Lifecycle(int timeoutMs) {
	_deadline.setSingleShot(true);
	_deadline.setInterval(timeoutMs);
	_worker.setStandardErrorFile(QProcess::nullDevice());
	connect(&_deadline, &QTimer::timeout, this, [=] {
		fail((_state == State::Loading)
			? QStringLiteral("Plugin load timed out.")
			: QStringLiteral("Plugin shutdown timed out."));
	});
	connect(&_worker, &QProcess::readyReadStandardOutput, this, &Lifecycle::readReplies);
	connect(&_worker, &QProcess::finished, this, &Lifecycle::finish);
	connect(&_worker, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			_deadline.stop();
			_state = State::Idle;
			_path.clear();
			Q_EMIT changed();
			Q_EMIT stopped(QStringLiteral("Could not start the Python worker."));
		}
	});
}

Lifecycle::~Lifecycle() {
	disconnect(&_worker, nullptr, this, nullptr);
	if (_worker.state() != QProcess::NotRunning) {
		_worker.kill();
	}
}

bool Lifecycle::enable(
		const QString &python,
		const QString &plugin,
		const QString &approvedDigest,
		const QString &logDirectory) {
	static const auto digest = QRegularExpression(QStringLiteral("\\A[a-f0-9]{64}\\z"));
	if (_state != State::Idle
		|| !QFileInfo(python).isAbsolute()
		|| !digest.match(approvedDigest).hasMatch()) {
		return false;
	}
	auto environment = QProcessEnvironment();
	const auto parent = QProcessEnvironment::systemEnvironment();
	for (const auto key : { "SystemRoot", "WINDIR", "TEMP", "TMP", "TMPDIR", "LANG" }) {
		if (parent.contains(key)) {
			environment.insert(key, parent.value(key));
		}
	}
	if (!environment.contains(QStringLiteral("LANG"))) {
		environment.insert(QStringLiteral("LANG"), QStringLiteral("C"));
	}
	_worker.setProcessEnvironment(environment);
	_state = State::Loading;
	_path = QFileInfo(plugin).absoluteFilePath();
	_acknowledged = false;
	_failure.clear();
	_pending.clear();
	_deadline.start();
	_worker.start(python, {
		"-I", "-m", "lunaengine.lifecycle", QFileInfo(plugin).absoluteFilePath(),
		approvedDigest, QFileInfo(logDirectory).absoluteFilePath(),
	});
	Q_EMIT changed();
	return true;
}

void Lifecycle::disable() {
	if (_state == State::Loading) {
		fail(QStringLiteral("Plugin load cancelled."));
	} else if (_state == State::Active) {
		_state = State::Unloading;
		_deadline.start();
		_worker.closeWriteChannel();
	}
}

void Lifecycle::readReplies() {
	if (!_failure.isEmpty() || _state == State::Idle) {
		return;
	}
	_pending += _worker.read(129);
	if (_pending.size() > 128 || _worker.bytesAvailable() > 0) {
		fail(QStringLiteral("Oversized lifecycle reply."));
		return;
	}
	while (true) {
		const auto end = _pending.indexOf('\n');
		if (end < 0) {
			return;
		}
		const auto line = _pending.left(end);
		_pending.remove(0, end + 1);
		if (_state == State::Loading && line == "LUNA/1 LOADED") {
			_deadline.stop();
			_state = State::Active;
			Q_EMIT enabled();
		} else if (_state == State::Unloading && !_acknowledged && line == "LUNA/1 UNLOADED") {
			_acknowledged = true;
		} else {
			const auto known = (line == "LUNA/1 LOAD_FAILED") || (line == "LUNA/1 UNLOAD_FAILED")
				|| (line == "LUNA/1 REJECTED") || (line == "LUNA/1 LOG_FAILED")
				|| (line == "LUNA/1 UNSUPPORTED_FORMAT") || (line == "LUNA/1 DIGEST_MISMATCH")
				|| (line == "LUNA/1 INCOMPATIBLE_TARGET") || (line == "LUNA/1 UNAVAILABLE_REQUIREMENTS");
			fail(known ? QString::fromLatin1(line) : QStringLiteral("Unexpected lifecycle reply."));
			return;
		}
	}
}

void Lifecycle::fail(const QString &error) {
	if (_failure.isEmpty()) {
		_failure = error;
	}
	_deadline.stop();
	_worker.kill();
}

void Lifecycle::finish(int exitCode, QProcess::ExitStatus status) {
	readReplies();
	_deadline.stop();
	auto error = _failure;
	if (error.isEmpty()
		&& (_state != State::Unloading || !_acknowledged || !_pending.isEmpty()
			|| status != QProcess::NormalExit || exitCode != 0)) {
		error = QStringLiteral("Worker exited without completing the lifecycle.");
	}
	_state = State::Idle;
	_path.clear();
	Q_EMIT changed();
	Q_EMIT stopped(error);
}

} // namespace Luna
