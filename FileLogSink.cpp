#include "FileLogSink.h"

#include <QDir>
#include <QFile>
#include <QStringConverter>
#include <QTextStream>

FileLogSink::FileLogSink(QString logDirectory)
	: m_directory(std::move(logDirectory))
{
	ensureDirectory();
}

void FileLogSink::write(const LogRecord& record)
{
	ensureDirectory();

	QFile file(filePathForDate(messageDate(record)));
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append))
	{
		return;
	}

	QTextStream stream(&file);
	stream.setEncoding(QStringConverter::Utf8);
	stream << record.text << Qt::endl;
}

void FileLogSink::flush()
{
}

void FileLogSink::setMaxLines(int)
{
}

const QString& FileLogSink::directory() const noexcept
{
	return m_directory;
}

QString FileLogSink::filePathForDate(const QDate& date) const
{
	return QDir(m_directory).filePath(date.toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".log"));
}

QDate FileLogSink::messageDate(const LogRecord& record) const
{
	if (record.timestampUtc.isValid())
	{
		return record.timestampUtc.toLocalTime().date();
	}
	return QDate::currentDate();
}

void FileLogSink::ensureDirectory() const
{
	if (!m_directory.isEmpty())
	{
		QDir().mkpath(m_directory);
	}
}
