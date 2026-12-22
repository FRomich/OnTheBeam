#pragma once

#include <QDialog>

#include <memory>

class QCloseEvent;
class QProcess;

namespace Ui
{
	class EngineBuildDialog;
}

class EngineBuildDialog final : public QDialog
{
	Q_OBJECT

public:
	explicit EngineBuildDialog(QWidget* parent = nullptr);
	~EngineBuildDialog() override;

protected:
	void closeEvent(QCloseEvent* event) override;

private slots:
	void buildEngine();
	void onProcessFinished(int exitCode, int exitStatus);

private:
	void setBuilding(bool building);
	void setStatus(const QString& text);
	QString failureReason(int exitCode) const;

	std::unique_ptr<Ui::EngineBuildDialog> ui;
	QProcess* m_process = nullptr;
	QString m_enginePath;
	QString m_processOutput;
};
