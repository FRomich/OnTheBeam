#pragma once

#include "LogSink.h"

#include <QListWidget>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QCoreApplication>

#include <functional>
#include <memory>
#include <vector>

#define LOG_MESSAGE(message, level) \
	MessageLog::LogMessage(message, level, __func__)

enum MessageLevelFlags
{
	LOG_VERBOSE = 0,
	LOG_STANDARD = 1,
	LOG_IMPORTANT = 2,
	LOG_WARNING = 3,
	LOG_ERROR = 4,
	DEBUG_FLAG = 8
};

class MessageLog final : public QObject
{
	Q_OBJECT

public:
	explicit MessageLog(QListWidget* textDisplay, QObject* parent = nullptr);
	~MessageLog() override;

	void setAutoRefresh(bool state);
	void refresh();
	void detachDisplay();
	void setMaxLines(int maxLines);
	void addSink(std::unique_ptr<ILogSink> sink);
	void setConsoleRevealHandler(std::function<void()> handler);

	static int VerbosityLevel();
	static void SetVerbosityLevel(int level);
	static void LogMessage(const QString& message, int level, const char* function);
	const QString getLogFolder(); 

private:
	static void handleQtMessage(QtMsgType type, const QMessageLogContext& context,
		const QString& message);
	void trimDisplay();
	void writeToSinks(const LogRecord& record);

	static QMutex m_mutex;
	static QVector<LogRecord> m_queue;
	static QtMessageHandler m_previousMessageHandler;
	static int s_verbosityLevel;

	QTimer m_timer;
	QPointer<QListWidget> m_textDisplay;
	std::function<void()> m_consoleRevealHandler;
	int m_maxLines = 1000;
	std::vector<std::unique_ptr<ILogSink>> m_sinks;
	QString m_logFolder;
};
