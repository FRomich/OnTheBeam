#include "View3DPoseDialog.h"
#include "ui_View3DPoseDialog.h"

#include <QListWidgetItem>

View3DPoseDialog::View3DPoseDialog(
	const std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::view3DPoseDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);

	for (const geometry::CameraCalibration& calibration : m_cameraCalibrations)
	{
		auto* item = new QListWidgetItem(QString::fromStdString(calibration.name()), ui->poseListWidget);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Unchecked);

		const QString id = QString::fromStdString(calibration.id());
		item->setData(Qt::UserRole, id);
		item->setToolTip(tr("UID: %1").arg(id));
	}
}

View3DPoseDialog::~View3DPoseDialog()
{
	delete ui;
}
