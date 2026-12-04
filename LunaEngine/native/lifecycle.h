#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <functional>
#include <QtCore/QProcess>
#include <QtCore/QTimer>

namespace Luna {

struct DeletedTextSource {
	bool regular;
	bool hasMedia;
	bool messageExpires;
	bool chatExpires;
	bool allowsForward;

	bool eligible() const {
		return regular && !hasMedia && !messageExpires && !chatExpires && allowsForward;
	}
};

class Lifecycle final : public QObject {
	Q_OBJECT

public:
	explicit Lifecycle(int timeoutMs = 5000);
	~Lifecycle() override;

	bool enable(
		const QString &python,
		const QString &plugin,
		const QString &approvedDigest,
		const QString &logDirectory,
		quint64 approvedViewAccount = 0,
		const QStringList &commands = {});
	using Notice = std::function<void(QString)>;
	using Reply = std::function<void(QJsonObject)>;
	bool dispatch(quint64 account, const QString &text, Reply reply, Notice notify);
	bool commandsActive(quint64 account) const;
	QJsonArray settingsSchema() const { return _schema; }
	QJsonObject commandSettings() const { return _settings; }
	void configure(QJsonObject settings);
	bool matches(quint64 account, const QString &text) const;

	bool viewingDeletedText(quint64 account) const;
	void recordDeletedText(quint64 account, const QString &chat, const QString &text);
	QStringList deletedText(quint64 account) const;
	void accountClosed(quint64 account);
	void disable();
	bool busy() const { return _state != State::Idle; }
	QString pluginPath() const { return _path; }

Q_SIGNALS:
	void changed();
	void enabled();

	void stopped(QString error);

private:
	enum class State { Idle, Loading, Active, Unloading };
	void clearView();
	void readReplies();
	void fail(const QString &error);
	void finish(int exitCode, QProcess::ExitStatus status);

	QProcess _worker;
	QTimer _deadline;
	State _state = State::Idle;
	QByteArray _pending;
	QString _failure;
	QString _path;
	bool _acknowledged = false;
	quint64 _viewAccount = 0;
	bool _viewRequested = false;
	QStringList _entries;
	QStringList _commands;
	QJsonArray _schema;
	QJsonObject _settings;
	QString _settingsGroup;
	QString _request;
	Reply _reply;
	Notice _notify;
	QTimer _commandDeadline;
};

} // namespace Luna
