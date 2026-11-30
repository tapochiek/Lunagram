#pragma once

#include <QtCore/QProcess>
#include <QtCore/QTimer>

namespace Luna {

class Lifecycle final : public QObject {
	Q_OBJECT

public:
	explicit Lifecycle(int timeoutMs = 5000);
	~Lifecycle() override;

	bool enable(
		const QString &python,
		const QString &plugin,
		const QString &approvedDigest,
		const QString &logDirectory);
	void disable();

Q_SIGNALS:
	void enabled();
	void stopped(QString error);

private:
	enum class State { Idle, Loading, Active, Unloading };
	void readReplies();
	void fail(const QString &error);
	void finish(int exitCode, QProcess::ExitStatus status);

	QProcess _worker;
	QTimer _deadline;
	State _state = State::Idle;
	QByteArray _pending;
	QString _failure;
	bool _acknowledged = false;
};

} // namespace Luna
