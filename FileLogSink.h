#pragma once

#include "LogSink.h"

#include <QDate>
#include <QFile>
#include <QString>
#include <QTextStream>

#include <memory>

class FileLogSink final : public ILogSink
{
public:
	explicit FileLogSink(QString logDirectory);
	~FileLogSink() override;

	void write(const LogRecord& record) override;
	void flush() override;
	void setMaxLines(int maxLines) override;

private:
	QString filePathForDate(const QDate& date) const;
	QDate messageDate(const LogRecord& record) const;
	void ensureDirectory() const;
	bool openLogFile(const QDate& date);
	void rotateIfNeeded();
	void closeLogFile();

	QString m_directory;
	QDate m_openDate;
	std::unique_ptr<QFile> m_file;
	std::unique_ptr<QTextStream> m_stream;
	qint64 m_maxFileBytes = 10 * 1024 * 1024;
};
