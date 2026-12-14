#include "CameraWidget.h"
#include "ui_CameraWidget.h"

#include <QEvent>
#include <QString>

#include <utility>

CameraWidget::CameraWidget(std::string cameraId, std::string userDefinedName,
	std::string ipAddress, std::string calibrationName, bool available, QWidget* parent)
	: QWidget(parent)
	, ui(new Ui::cameraForm)
	, m_cameraId(std::move(cameraId))
{
	ui->setupUi(this);
	setFixedSize(size());
	ui->nameLabel->setText(userDefinedName.empty()
		? tr("(unnamed)") : QString::fromStdString(userDefinedName));
	ui->lineEdit_2->setText(ipAddress.empty()
		? tr("(not available)") : QString::fromStdString(ipAddress));
	ui->lineEdit_3->setText(QString::fromStdString(calibrationName));
	ui->lineEdit_4->setText(available ? tr("Available") : tr("Offline"));

	installEventFilter(this);
	for (QWidget* child : findChildren<QWidget*>())
	{
		child->installEventFilter(this);
	}
}

CameraWidget::~CameraWidget()
{
	delete ui;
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
