#pragma once

#include "LogSink.h"

#include <QString>
#include <QStringList>

class FileLogSink final : public ILogSink
{
public:
	explicit FileLogSink(QString filePath);

	void write(const LogRecord& record) override;
	void flush() override;
	void setMaxLines(int maxLines) override;

	const QString& filePath() const noexcept;

private:
	void ensureOpen();
	void rewriteFile();
	void trimToMaxLines();

	QString m_filePath;
	QStringList m_lines;
	int m_maxLines = 1000;
	bool m_loaded = false;
};
