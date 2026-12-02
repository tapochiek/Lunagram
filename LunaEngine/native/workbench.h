#pragma once

#include "lifecycle.h"
#include "preview.h"

#include <QtWidgets/QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace Luna {

class Workbench final : public QWidget {
public:
	Workbench(QString python, QString logs);
	bool createPlugin(const QString &path);
	void inspect(const QString &path);

protected:
	void closeEvent(QCloseEvent *event) override;

private:
	void refreshLog();
	void review(const QJsonObject &manifest);
	void setSelecting(bool allowed);

	QString _python;
	QString _logs;
	QString _path;
	QString _logPath;
	Preview _preview;
	Lifecycle _runtime;
	QLabel *_status;
	QPlainTextEdit *_log;
	QPushButton *_create;
	QPushButton *_open;
	QPushButton *_stop;
	bool _closing = false;
};

} // namespace Luna
