#pragma once

#include <QWidget>

#include <string>

namespace Ui
{
	class cameraForm;
}

class CameraWidget final : public QWidget
{
	Q_OBJECT

public:
	CameraWidget(std::string cameraId, std::string userDefinedName, std::string ipAddress,
		std::string calibrationName, bool available, QWidget* parent = nullptr);
	~CameraWidget() override;

signals:
	void editRequested(const QString& cameraId);

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	Ui::cameraForm* ui;
	std::string m_cameraId;
};
