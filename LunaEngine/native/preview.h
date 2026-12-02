#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QTimer>

namespace Luna {

class Preview final : public QObject {
	Q_OBJECT

public:
	Preview();
	~Preview() override;
	bool start(const QString &python, const QString &path);

Q_SIGNALS:
	void finished(QJsonObject manifest);

private:
	QProcess _process;
	QTimer _timer;
	QByteArray _output;
	bool _invalid = false;
};

} // namespace Luna
