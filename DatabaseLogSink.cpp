#include "DatabaseLogSink.h"

DatabaseLogSink::DatabaseLogSink(QString connectionString)
	: m_connectionString(std::move(connectionString))
{
}

void DatabaseLogSink::write(const LogRecord&)
{
}

void DatabaseLogSink::flush()
{
}

void DatabaseLogSink::setMaxLines(int maxLines)
{
	if (maxLines > 0)
	{
		m_maxLines = maxLines;
	}
}

const QString& DatabaseLogSink::connectionString() const noexcept
{
	return m_connectionString;
}

bool DatabaseLogSink::isAvailable() const noexcept
{
	return false;
}
