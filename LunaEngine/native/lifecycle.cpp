#include "lifecycle.h"

#include <QtCore/QDateTime>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QSettings>
#include <QtCore/QUuid>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QRegularExpression>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace Luna {
namespace {

#ifdef Q_OS_WIN
QByteArray WindowsSecret(QByteArray input, QByteArray scope, bool encrypt) {
	auto blob = DATA_BLOB{ DWORD(input.size()), reinterpret_cast<BYTE*>(input.data()) };
	auto entropy = DATA_BLOB{ DWORD(scope.size()), reinterpret_cast<BYTE*>(scope.data()) };
	auto output = DATA_BLOB{};
	const auto ok = encrypt
		? CryptProtectData(&blob, L"Lunagram plugin setting", &entropy, nullptr, nullptr,
			CRYPTPROTECT_UI_FORBIDDEN, &output)
		: CryptUnprotectData(&blob, nullptr, &entropy, nullptr, nullptr,
			CRYPTPROTECT_UI_FORBIDDEN, &output);
	if (!ok) {
		return {};
	}
	const auto result = QByteArray(reinterpret_cast<const char*>(output.pbData), int(output.cbData));
	SecureZeroMemory(output.pbData, output.cbData);
	LocalFree(output.pbData);
	return result;
}
#endif

} // namespace

Lifecycle::Lifecycle(int timeoutMs) {
	_commandDeadline.setSingleShot(true);
	connect(&_commandDeadline, &QTimer::timeout, this, [=] {
		fail(QStringLiteral("Plugin command timed out."));
	});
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
			clearView();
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
		const QString &logDirectory,
		quint64 approvedViewAccount, const QStringList &commands) {
	static const auto digest = QRegularExpression(QStringLiteral("\\A[a-f0-9]{64}\\z"));
	if (_state != State::Idle
		|| !QFileInfo(python).isAbsolute()
		|| !digest.match(approvedDigest).hasMatch()) {
		return false;
	}
	static const auto commandPattern = QRegularExpression(QStringLiteral("\\A\\.[a-z][a-z0-9_]{0,23}\\z"));
	if ((!commands.isEmpty() && !approvedViewAccount) || commands.size() > 32) {
		return false;
	}
	for (const auto &name : commands) {
		if (!commandPattern.match(name).hasMatch()) {
			return false;
		}
	}
	_commands = commands;
	_settingsGroup = QString::number(approvedViewAccount) + "/" + approvedDigest;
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
	_viewAccount = approvedViewAccount;
	auto arguments = QStringList{
		"-I", "-m", "lunaengine.lifecycle", QFileInfo(plugin).absoluteFilePath(),
		approvedDigest, QFileInfo(logDirectory).absoluteFilePath(),
	};
	if (!_commands.isEmpty()) {
		arguments.push_back(QStringLiteral("--allow-chat-commands"));
	} else if (_viewAccount) {
		arguments.push_back(QStringLiteral("--allow-deleted-view"));
	}
	_worker.start(python, arguments);
	Q_EMIT changed();
	return true;
}

bool Lifecycle::viewingDeletedText(quint64 account) const {
	return account && _viewAccount == account && _viewRequested && _state == State::Active;
}

void Lifecycle::recordDeletedText(quint64 account, const QString &chat, const QString &text) {
	if (!viewingDeletedText(account) || text.isEmpty()) {
		return;
	}
	constexpr auto limit = 50;
	if (_entries.size() >= limit) {
		_entries.removeLast();
	}
	_entries.prepend(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"))
		+ QStringLiteral("  ") + chat.left(128) + QStringLiteral("\n") + text.left(4096));
}

QStringList Lifecycle::deletedText(quint64 account) const {
	return viewingDeletedText(account) ? _entries : QStringList();
}

bool Lifecycle::commandsActive(quint64 account) const {
	return account && account == _viewAccount && !_commands.isEmpty() && _state == State::Active;
}

void Lifecycle::configure(QJsonObject settings) {
	if (!commandsActive(_viewAccount)) {
		return;
	}
	QSettings store(QSettings::IniFormat, QSettings::UserScope, "Lunagram", "PluginSettings");
	store.beginGroup(_settingsGroup);
	_settings = {};
	for (const auto &row : _schema) {
		const auto field = row.toObject();
		const auto key = field.value("key").toString();
		if (key.isEmpty() || !settings.contains(key)) {
			continue;
		}
		const auto value = settings.value(key);
		_settings.insert(key, value);
		if (!field.value("secret").toBool()) {
			store.setValue(key, value.toVariant());
#ifdef Q_OS_WIN
		} else {
			const auto bytes = WindowsSecret(value.toString().toUtf8(), (_settingsGroup + "/" + key).toUtf8(), true);
			if (bytes.isEmpty() || value.toString().isEmpty()) {
				store.remove(key);
			} else {
				store.setValue(key, bytes);
			}
#endif
		}
	}
}

bool Lifecycle::matches(quint64 account, const QString &text) const {
	static const auto space = QRegularExpression(QStringLiteral("\\s"));
	return commandsActive(account) && text.startsWith('.')
		&& _commands.contains(text.section(space, 0, 0).toLower());
}

bool Lifecycle::dispatch(quint64 account, const QString &text, Reply reply, Notice notify) {
	if (!matches(account, text)) {
		return false;
	}
	if (_reply || text.size() > 4096) {
		notify(tr("Plugin busy or command too long."));
		return true;
	}
	_request = QUuid::createUuid().toString(QUuid::WithoutBraces);
	const auto frame = QJsonDocument(QJsonObject{
		{"command", text}, {"id", _request}, {"settings", _settings}
	}).toJson(QJsonDocument::Compact) + '\n';
	if (frame.size() > 65536) {
		notify(tr("Plugin settings or command too long."));
		return true;
	}
	_reply = std::move(reply);
	_notify = std::move(notify);
	_commandDeadline.start(45000);
	if (_worker.write(frame) != frame.size()) {
		fail(tr("Could not deliver plugin command."));
	}
	return true;
}

void Lifecycle::clearView() {
	_commandDeadline.stop();
	_commands.clear();
	_settings = {};
	_schema = {};
	_reply = {};
	_notify = {};
	_request.clear();
	_viewRequested = false;
	_viewAccount = 0;
	_entries.clear();
}

void Lifecycle::accountClosed(quint64 account) {
	if (account && account == _viewAccount) {
		disable();
	}
}

void Lifecycle::disable() {
	if (_reply) {
		fail(tr("Plugin command cancelled."));
		return;
	}
	clearView();
	if (_state == State::Loading) {
		fail(QStringLiteral("Plugin load cancelled."));
	} else if (_state == State::Active) {
		_state = State::Unloading;
		_deadline.start();
		_worker.closeWriteChannel();
		Q_EMIT changed();
	}
}

void Lifecycle::readReplies() {
	if (!_failure.isEmpty() || _state == State::Idle) {
		return;
	}
	const auto limit = _commands.isEmpty() ? 128 : (_state == State::Loading ? 33000 : 3000000);
	_pending += _worker.read(limit + 1 - _pending.size());
	if (_pending.size() > limit || _worker.bytesAvailable() > 0) {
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
		if (_state == State::Loading && !_commands.isEmpty() && line.startsWith("LUNA/1 READY ")) {
			const auto doc = QJsonDocument::fromJson(line.mid(13));
			if (!doc.isArray() || doc.array().size() > 64) {
				fail(tr("Invalid plugin settings."));
				return;
			}
			_schema = doc.array();
			QSettings store(QSettings::IniFormat, QSettings::UserScope, "Lunagram", "PluginSettings");
			store.beginGroup(_settingsGroup);
			static const auto validKey = QRegularExpression(QStringLiteral("\\A[a-zA-Z0-9_]{1,64}\\z"));
			for (const auto &row : _schema) {
				const auto field = row.toObject();
				if (!field.contains("key")) {
					continue;
				}
				const auto key = field.value("key").toString();
				if (!validKey.match(key).hasMatch() || _settings.contains(key)) {
					fail(tr("Invalid plugin setting key."));
					return;
				}
				auto value = field.value("default");
				if (!field.value("secret").toBool() && store.contains(key)) {
					value = QJsonValue::fromVariant(store.value(key));
#ifdef Q_OS_WIN
				} else if (field.value("secret").toBool() && store.contains(key)) {
					value = QString::fromUtf8(WindowsSecret(store.value(key).toByteArray(),
						(_settingsGroup + "/" + key).toUtf8(), false));
#endif
				}
				_settings.insert(key, value);
			}
			_deadline.stop();
			_state = State::Active;
			Q_EMIT changed();
			Q_EMIT enabled();
		} else if (_state == State::Active && _reply && line.startsWith("LUNA/1 NOTICE ")) {
			_notify(QString::fromUtf8(line.mid(14, 400)));
		} else if (_state == State::Active && _reply && line.startsWith("LUNA/1 RESULT ")) {
			const auto object = QJsonDocument::fromJson(line.mid(14)).object();
			if (object.value("id").toString() != _request) {
				fail(tr("Unexpected plugin command response."));
				return;
			}
			_commandDeadline.stop();
			_notify = {};
			auto done = std::exchange(_reply, {});
			done(object);
		} else if (_state == State::Loading && _commands.isEmpty() && (line == "LUNA/1 LOADED"
			|| (_viewAccount && line == "LUNA/1 LOADED_VIEW"))) {
			_viewRequested = line == "LUNA/1 LOADED_VIEW";
			_deadline.stop();
			_state = State::Active;
			Q_EMIT changed();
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
	if (_reply) {
		_notify(error);
	}
	clearView();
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
		if (_reply) {
			_notify(error);
		}
	}
	clearView();
	_state = State::Idle;
	_path.clear();
	Q_EMIT changed();
	Q_EMIT stopped(error);
}

} // namespace Luna
