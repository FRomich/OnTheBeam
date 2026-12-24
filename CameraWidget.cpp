#include "CameraWidget.h"
#include "ui_CameraWidget.h"

#include <QEvent>
#include <QString>

#include <utility>

CameraWidget::CameraWidget(std::string cameraId, std::string userDefinedName,
	std::string ipAddress, std::string calibrationName, std::string matchName, bool available,
	bool capturing, std::uint64_t frameCount, QWidget* parent)
	: QWidget(parent)
	, ui(std::make_unique<Ui::CameraWidgetForm>())
	, m_cameraId(std::move(cameraId))
	, m_available(available)
	, m_capturing(capturing)
{
	ui->setupUi(this);
	setFixedSize(size());
	ui->nameLabel->setText(userDefinedName.empty()
		? tr("(unnamed)") : QString::fromStdString(userDefinedName));
	ui->ipAddressLineEdit->setText(ipAddress.empty()
		? tr("(not available)") : QString::fromStdString(ipAddress));
	ui->calibrationNameLineEdit->setText(QString::fromStdString(calibrationName));
	setMatchName(matchName);
	setFrameCount(frameCount);
	updateStatus();

	installEventFilter(this);
	for (QWidget* child : findChildren<QWidget*>())
	{
		child->installEventFilter(this);
	}
}

CameraWidget::~CameraWidget() = default;

const std::string& CameraWidget::cameraId() const noexcept
{
	return m_cameraId;
}

void CameraWidget::setCapturing(bool capturing)
{
	m_capturing = capturing;
	updateStatus();
}

void CameraWidget::setMatchName(const std::string& matchName)
{
	ui->matchLineEdit->setText(QString::fromStdString(matchName));
}

void CameraWidget::setFrameCount(std::uint64_t frameCount)
{
	ui->countLineEdit->setText(QString::number(frameCount));
}

void CameraWidget::updateStatus()
{
	ui->statusLineEdit->setText(m_capturing ? tr("Capturing")
		: m_available ? tr("Available") : tr("Offline"));
}

bool CameraWidget::eventFilter(QObject* watched, QEvent* event)
{
	if (event->type() == QEvent::MouseButtonDblClick)
	{
		emit editRequested(QString::fromStdString(m_cameraId));
		return true;
	}
	return QWidget::eventFilter(watched, event);
}
