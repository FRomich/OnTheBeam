#pragma once

#include <QWidget>

#include <memory>
#include <string>

namespace Ui
{
	class CameraWidgetForm;
}

class CameraWidget final : public QWidget
{
	Q_OBJECT

public:
	CameraWidget(std::string cameraId, std::string userDefinedName, std::string ipAddress,
		std::string calibrationName, bool available, bool capturing = false, QWidget* parent = nullptr);
	~CameraWidget() override;

	const std::string& cameraId() const noexcept;
	void setCapturing(bool capturing);

signals:
	void editRequested(const QString& cameraId);

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void updateStatus();

	std::unique_ptr<Ui::CameraWidgetForm> ui;
	std::string m_cameraId;
	bool m_available;
	bool m_capturing;
};
