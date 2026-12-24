#pragma once

#include "LogSink.h"

#include <QDate>
#include <QString>

class FileLogSink final : public ILogSink
{
public:
	explicit FileLogSink(QString logDirectory);

	void write(const LogRecord& record) override;
	void flush() override;
	void setMaxLines(int maxLines) override;

private:
	QString filePathForDate(const QDate& date) const;
	QDate messageDate(const LogRecord& record) const;
	void ensureDirectory() const;

	QString m_directory;
};
