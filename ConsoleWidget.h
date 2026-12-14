#pragma once

#include <QListWidget>
#include <QMutex>
#include <QObject>
#include <QPair>
#include <QTimer>
#include <QVector>
#include <QtGlobal>

#define LOG_MESSAGE(message, level) \
	ConsoleWidget::LogMessage(message, level, __func__)

class MainWindow;

enum MessageLevelFlags
{
	LOG_VERBOSE = 0,
	LOG_STANDARD = 1,
	LOG_IMPORTANT = 2,
	LOG_WARNING = 3,
	LOG_ERROR = 4,
	DEBUG_FLAG = 8
};

class ConsoleWidget final : public QObject
{
	Q_OBJECT

public:
	explicit ConsoleWidget(QListWidget* textDisplay, MainWindow* parentWindow = nullptr);
	~ConsoleWidget() override;

	void setAutoRefresh(bool state);
	void refresh();

	static int VerbosityLevel();
	static void SetVerbosityLevel(int level);
	static void LogMessage(const QString& message, int level);
	static void LogMessage(const QString& message, int level, const char* function);

private:
	static void handleQtMessage(QtMsgType type, const QMessageLogContext& context,
		const QString& message);

	static QMutex m_mutex;
	static QVector<QPair<QString, int>> m_queue;
	static QtMessageHandler m_previousMessageHandler;
	static int s_verbosityLevel;

	QTimer m_timer;
	QListWidget* m_textDisplay = nullptr;
	MainWindow* m_parentWindow = nullptr;
};