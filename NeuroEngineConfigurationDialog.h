#pragma once

#include "Settings.h"

#include <QDialog>

#include <memory>

class QCloseEvent;
class QProcess;
class TensorRTModel;

namespace Ui
{
	class neuroEngineConfigurationDialog;
}

class NeuroEngineConfigurationDialog final : public QDialog
{
	Q_OBJECT

public:
	NeuroEngineConfigurationDialog(TensorRTModel& model,
		RoMaSettings& romaSettings,
		bool allowModelReload,
		QWidget* parent = nullptr);
	~NeuroEngineConfigurationDialog() override;

protected:
	void closeEvent(QCloseEvent* event) override;

private slots:
	void onModelChanged(int index);
	void buildEngine();
	void acceptSettings();
	void onProcessFinished(int exitCode, int exitStatus);

private:
	void restoreSavedSettings();
	void updateActionButtons();
	void setBuilding(bool building);
	bool isSelectedModelAvailable() const;
	QString selectedMode() const;
	RoMaSettings currentFormSettings() const;
	bool loadModeEngine(const QString& mode);
	QString failureReason(int exitCode) const;

	std::unique_ptr<Ui::neuroEngineConfigurationDialog> ui;
	TensorRTModel& m_model;
	RoMaSettings& m_romaSettings;
	bool m_allowModelReload = true;
	QProcess* m_process = nullptr;
	QString m_enginePath;
	QString m_processOutput;
};
