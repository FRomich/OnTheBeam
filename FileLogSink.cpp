#include "FileLogSink.h"

#include <QDir>
#include <QFileInfo>
#include <QStringConverter>

FileLogSink::FileLogSink(QString logDirectory)
	: m_directory(std::move(logDirectory))
{
	ensureDirectory();
}

FileLogSink::~FileLogSink()
{
	closeLogFile();
}

void FileLogSink::write(const LogRecord& record)
{
	ensureDirectory();

	const QDate date = messageDate(record);
	if (!m_file || m_openDate != date)
	{
		if (!openLogFile(date))
		{
			return;
		}
	}

	rotateIfNeeded();
	if (!m_stream)
	{
		return;
	}

	*m_stream << record.text << Qt::endl;
}

void FileLogSink::flush()
{
	if (m_stream)
	{
		m_stream->flush();
	}
	if (m_file)
	{
		m_file->flush();
	}
}

void FileLogSink::setMaxLines(int)
{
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

bool FileLogSink::openLogFile(const QDate& date)
{
	closeLogFile();

	m_file = std::make_unique<QFile>(filePathForDate(date));
	if (!m_file->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append))
	{
		m_file.reset();
		return false;
	}

	m_stream = std::make_unique<QTextStream>(m_file.get());
	m_stream->setEncoding(QStringConverter::Utf8);
	m_openDate = date;
	return true;
}

void FileLogSink::rotateIfNeeded()
{
	if (!m_file || m_file->size() < m_maxFileBytes)
	{
		return;
	}

	const QDate date = m_openDate;
	closeLogFile();

	const QString currentPath = filePathForDate(date);
	int suffix = 1;
	QString rotatedPath;
	do
	{
		rotatedPath = currentPath + QStringLiteral(".") + QString::number(suffix);
		++suffix;
	}
	while (QFileInfo::exists(rotatedPath));

	QFile::rename(currentPath, rotatedPath);
	openLogFile(date);
}

void FileLogSink::closeLogFile()
{
	if (m_stream)
	{
		m_stream->flush();
		m_stream.reset();
	}
	if (m_file)
	{
		m_file->close();
		m_file.reset();
	}
	m_openDate = {};
}
