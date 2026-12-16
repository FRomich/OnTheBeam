#pragma once

#include "LogSink.h"

#include <QString>

// Future database log storage. MessageLog can own this sink once a backend is available.
class DatabaseLogSink final : public ILogSink
{
public:
	explicit DatabaseLogSink(QString connectionString);

	void write(const LogRecord& record) override;
	void flush() override;
	void setMaxLines(int maxLines) override;

	const QString& connectionString() const noexcept;
	bool isAvailable() const noexcept;

private:
	QString m_connectionString;
	int m_maxLines = 1000;
};
