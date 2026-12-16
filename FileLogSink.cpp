#include "FileLogSink.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringConverter>
#include <QTextStream>

FileLogSink::FileLogSink(QString filePath)
	: m_filePath(std::move(filePath))
{
}

void FileLogSink::write(const LogRecord& record)
{
	ensureOpen();
	m_lines.append(record.text);
	const bool trimmed = m_lines.size() > m_maxLines;
	trimToMaxLines();
	if (trimmed)
	{
		rewriteFile();
		return;
	}

	QFile file(m_filePath);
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
	ensureOpen();
	rewriteFile();
}

void FileLogSink::setMaxLines(int maxLines)
{
	if (maxLines <= 0)
	{
		return;
	}
	m_maxLines = maxLines;
	ensureOpen();
	trimToMaxLines();
	rewriteFile();
}

const QString& FileLogSink::filePath() const noexcept
{
	return m_filePath;
}

void FileLogSink::ensureOpen()
{
	if (m_loaded)
	{
		return;
	}

	const QFileInfo fileInfo(m_filePath);
	QDir().mkpath(fileInfo.absolutePath());

	QFile file(m_filePath);
	if (file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		QTextStream stream(&file);
		stream.setEncoding(QStringConverter::Utf8);
		while (!stream.atEnd())
		{
			m_lines.append(stream.readLine());
		}
	}
	m_loaded = true;
	trimToMaxLines();
	rewriteFile();
}

void FileLogSink::trimToMaxLines()
{
	while (m_lines.size() > m_maxLines)
	{
		m_lines.removeFirst();
	}
}

void FileLogSink::rewriteFile()
{
	QFile file(m_filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
	{
		return;
	}

	QTextStream stream(&file);
	stream.setEncoding(QStringConverter::Utf8);
	for (const QString& line : m_lines)
	{
		stream << line << Qt::endl;
	}
}
