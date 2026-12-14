#include "ConsoleWidget.h"

#include "MainWindow.h"

#include <QMutexLocker>
#include <QScrollBar>
#include <QTime>

namespace
{
constexpr int refreshCycleMs = 250;
}

QMutex ConsoleWidget::m_mutex;
QVector<QPair<QString, int>> ConsoleWidget::m_queue;
QtMessageHandler ConsoleWidget::m_previousMessageHandler = nullptr;
int ConsoleWidget::s_verbosityLevel = LOG_VERBOSE;

ConsoleWidget::ConsoleWidget(QListWidget* textDisplay, MainWindow* parentWindow)
	: QObject(parentWindow)
	, m_textDisplay(textDisplay)
	, m_parentWindow(parentWindow)
{
	m_previousMessageHandler = qInstallMessageHandler(&ConsoleWidget::handleQtMessage);
}

ConsoleWidget::~ConsoleWidget()
{
	qInstallMessageHandler(m_previousMessageHandler);
}

void ConsoleWidget::LogMessage(const QString& message, int level)
{
	LogMessage(message, level, "");
}

void ConsoleWidget::LogMessage(const QString& message, int level, const char* function)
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
	const QString formattedMessage = QStringLiteral("[%1] %2%3%4")
		.arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")),
			severityLabel, location, message);

	QMutexLocker locker(&m_mutex);
	m_queue.push_back(qMakePair(formattedMessage, level));
}

int ConsoleWidget::VerbosityLevel()
{
	return s_verbosityLevel;
}

void ConsoleWidget::SetVerbosityLevel(int level)
{
	if (level >= LOG_VERBOSE && level <= LOG_ERROR)
	{
		s_verbosityLevel = level;
	}
}

void ConsoleWidget::setAutoRefresh(bool state)
{
	if (state)
	{
		connect(&m_timer, &QTimer::timeout, this, &ConsoleWidget::refresh, Qt::UniqueConnection);
		m_timer.start(refreshCycleMs);
	}
	else
	{
		m_timer.stop();
		disconnect(&m_timer, &QTimer::timeout, this, &ConsoleWidget::refresh);
	}
}

void ConsoleWidget::refresh()
{
	if (!m_textDisplay)
	{
		return;
	}

	QVector<QPair<QString, int>> messages;
	{
		QMutexLocker locker(&m_mutex);
		messages.swap(m_queue);
	}

	QScrollBar* scrollBar = m_textDisplay->verticalScrollBar();
	const bool wasAtBottom = scrollBar->value() >= scrollBar->maximum();

	for (const auto& messagePair : messages)
	{
		auto* item = new QListWidgetItem(messagePair.first);
		const int level = messagePair.second & 7;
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
		else if (messagePair.second & DEBUG_FLAG)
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

void ConsoleWidget::handleQtMessage(QtMsgType type, const QMessageLogContext& context,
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

	if (m_previousMessageHandler && m_previousMessageHandler != &ConsoleWidget::handleQtMessage)
	{
		m_previousMessageHandler(type, context, message);
	}
}