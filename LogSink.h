#pragma once

#include <QDateTime>
#include <QString>

struct LogRecord
{
	QDateTime timestampUtc;
	QString text;
	int level = 0;
	QString function;
};

class ILogSink
{
public:
	virtual ~ILogSink() = default;

	virtual void write(const LogRecord& record) = 0;
	virtual void flush() = 0;
	virtual void setMaxLines(int maxLines) = 0;
};
