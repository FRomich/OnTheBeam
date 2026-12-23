#include "MessageLog.h"

#include "MainWindow.h"

#include <QDateTime>
#include <QDir>
#include <QMutexLocker>
#include <QScrollBar>
#include <QTime>

namespace
{
constexpr int refreshCycleMs = 250;
}

QMutex MessageLog::m_mutex;
QVector<LogRecord> MessageLog::m_queue;
QtMessageHandler MessageLog::m_previousMessageHandler = nullptr;
int MessageLog::s_verbosityLevel = LOG_VERBOSE;

MessageLog::MessageLog(QListWidget* textDisplay, MainWindow* parentWindow)
	: QObject(parentWindow)
	, m_textDisplay(textDisplay)
	, m_parentWindow(parentWindow)
{
	m_previousMessageHandler = qInstallMessageHandler(&MessageLog::handleQtMessage);
	m_logFolder = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("log"));
}

MessageLog::~MessageLog()
{
	detachDisplay();
	qInstallMessageHandler(m_previousMessageHandler);
	for (const std::unique_ptr<ILogSink>& sink : m_sinks)
	{
		sink->flush();
	}
}

void MessageLog::LogMessage(const QString& message, int level)
{
	LogMessage(message, level, "");
}

const QString MessageLog::getLogFolder()
{
	return m_logFolder;
}

void MessageLog::LogMessage(const QString& message, int level, const char* function)
{
	const int severity = level & 7;

	QString severityLabel;
	if (severity == LOG_VERBOSE)
	{
		severityLabel = QStringLiteral("[DEBUG] ");
	}
	else if (severity == LOG_STANDARD)
	{
		severityLabel = QStringLiteral("[INFO] ");
	}
	else if (severity == LOG_IMPORTANT)
	{
		severityLabel = QStringLiteral("[IMPORTANT] ");
	}
	else if (severity == LOG_WARNING)
	{
		severityLabel = QStringLiteral("[WARNING] ");
	}
	else if (severity == LOG_ERROR)
	{
		severityLabel = QStringLiteral("[ERROR] ");
	}

	const QString location = function && *function
		? QStringLiteral("[%1] ").arg(QString::fromLatin1(function))
		: QString();
	const QDateTime timestampUtc = QDateTime::currentDateTimeUtc();
	LogRecord record;
	record.timestampUtc = timestampUtc;
	record.level = level;
	record.function = function ? QString::fromLatin1(function) : QString();
	record.text = QStringLiteral("[%1] %2%3%4")
		.arg(timestampUtc.toLocalTime().toString(QStringLiteral("HH:mm:ss.zzz")),
			severityLabel, location, message);

	QMutexLocker locker(&m_mutex);
	m_queue.push_back(record);
}

int MessageLog::VerbosityLevel()
{
	return s_verbosityLevel;
}

void MessageLog::SetVerbosityLevel(int level)
{
	if (level >= LOG_VERBOSE && level <= LOG_ERROR)
	{
		s_verbosityLevel = level;
	}
}

void MessageLog::setAutoRefresh(bool state)
{
	if (state)
	{
		connect(&m_timer, &QTimer::timeout, this, &MessageLog::refresh, Qt::UniqueConnection);
		m_timer.start(refreshCycleMs);
	}
	else
	{
		m_timer.stop();
		disconnect(&m_timer, &QTimer::timeout, this, &MessageLog::refresh);
	}
}

void MessageLog::detachDisplay()
{
	setAutoRefresh(false);
	m_textDisplay.clear();
	m_parentWindow = nullptr;
}

void MessageLog::setMaxLines(int maxLines)
{
	if (maxLines <= 0)
	{
		return;
	}
	m_maxLines = maxLines;
	for (const std::unique_ptr<ILogSink>& sink : m_sinks)
	{
		sink->setMaxLines(maxLines);
	}
	trimDisplay();
}

int MessageLog::maxLines() const noexcept
{
	return m_maxLines;
}

void MessageLog::addSink(std::unique_ptr<ILogSink> sink)
{
	if (!sink)
	{
		return;
	}
	sink->setMaxLines(m_maxLines);
	m_sinks.push_back(std::move(sink));
}

void MessageLog::refresh()
{
	QVector<LogRecord> messages;
	{
		QMutexLocker locker(&m_mutex);
		messages.swap(m_queue);
	}

	for (const LogRecord& record : messages)
	{
		writeToSinks(record);
	}

	if (!m_textDisplay)
	{
		return;
	}

	QScrollBar* scrollBar = m_textDisplay->verticalScrollBar();
	const bool wasAtBottom = scrollBar->value() >= scrollBar->maximum();

	for (const LogRecord& record : messages)
	{
		auto* item = new QListWidgetItem(record.text);
		const int level = record.level & 7;
		item->setData(Qt::UserRole, level);

		if (level == LOG_ERROR)
		{
			item->setForeground(Qt::red);
		}
		else if (level == LOG_WARNING)
		{
			item->setForeground(Qt::darkRed);
		}
#ifdef QT_DEBUG
		else if (record.level & DEBUG_FLAG)
		{
			item->setForeground(Qt::blue);
		}
#endif

		m_textDisplay->addItem(item);

		if ((level == LOG_WARNING || level == LOG_ERROR) && m_parentWindow)
		{
			m_parentWindow->forceConsoleDisplay();
		}
	}

	trimDisplay();

	const int minimumLevel = VerbosityLevel();
	for (int index = 0; index < m_textDisplay->count(); ++index)
	{
		QListWidgetItem* item = m_textDisplay->item(index);
		item->setHidden(item->data(Qt::UserRole).toInt() < minimumLevel);
	}

	if (wasAtBottom)
	{
		m_textDisplay->scrollToBottom();
	}
}

void MessageLog::trimDisplay()
{
	if (!m_textDisplay)
	{
		return;
	}
	while (m_textDisplay->count() > m_maxLines)
	{
		delete m_textDisplay->takeItem(0);
	}
}

void MessageLog::writeToSinks(const LogRecord& record)
{
	for (const std::unique_ptr<ILogSink>& sink : m_sinks)
	{
		sink->write(record);
	}
}

void MessageLog::handleQtMessage(QtMsgType type, const QMessageLogContext& context,
	const QString& message)
{
	int level = LOG_VERBOSE | DEBUG_FLAG;
	switch (type)
	{
	case QtInfoMsg:
		level = LOG_STANDARD;
		break;
	case QtWarningMsg:
		level = LOG_WARNING;
		break;
	case QtCriticalMsg:
	case QtFatalMsg:
		level = LOG_ERROR;
		break;
	case QtDebugMsg:
	default:
		break;
	}

	LogMessage(message, level, context.function);

	if (m_previousMessageHandler && m_previousMessageHandler != &MessageLog::handleQtMessage)
	{
		m_previousMessageHandler(type, context, message);
	}
}
