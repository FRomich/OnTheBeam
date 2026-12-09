#include "CameraCalibrationDialog.h"
#include "ui_CameraCalibrationDialog.h"
#include "PlanarPoseEstimator.h"

#include <QDate>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTime>
#include <QVBoxLayout>

#include <array>

CameraCalibrationDialog::CameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::CameraCalibrationDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
	
	connect(ui->poseEstimateButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::estimateCameraPose);

	connect(ui->baseLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraCalibration);

	connect(ui->loadTopCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);
}

CameraCalibrationDialog::~CameraCalibrationDialog()
{
	delete ui;
}

void CameraCalibrationDialog::loadBaseCameraCalibration()
{
	QDialog selectionDialog(this);
	selectionDialog.setWindowTitle(tr("Select base camera calibration"));
	auto* layout = new QVBoxLayout(&selectionDialog);
	auto* cameraList = new QListWidget(&selectionDialog);
}

void CameraCalibrationDialog::saveBaseCameraCalibration()
{

}

void CameraCalibrationDialog::loadBaseCameraIntrinsics()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load base camera intrinsics"), QString(), tr("Camera intrinsics XML (*.xml)"));
	if (fileName.isEmpty())
	{
		return;
	}

	try
	{
		const geometry::CameraIntrinsics intrinsics = geometry::CameraIntrinsics::loadXml(fileName);
		ui->fxTopLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyTopLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxTopLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyTopLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1TopLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2TopLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3TopLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1TopLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2TopLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load base camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::estimateCameraPose()
{
}