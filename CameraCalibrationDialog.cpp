#include "CameraCalibrationDialog.h"
#include "ui_CameraCalibrationDialog.h"
#include "PlanarPoseEstimator.h"

#include <QDate>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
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

	connect(ui->loadBaseCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);

	connect(ui->loadEstimateCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraIntrinsics);

	connect(ui->browseBaseImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageBaseCamera);
	connect(ui->browseEstimateImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageEstimateCamera);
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

void CameraCalibrationDialog::loadImageBaseCamera()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load base camera image"), QString(),
		tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)"));
	if (fileName.isEmpty())
	{
		return;
	}

	QImageReader imageReader(fileName);
	imageReader.setAutoTransform(true);
	const QImage image = imageReader.read();
	if (image.isNull())
	{
		QMessageBox::warning(this, tr("Load base camera image"), imageReader.errorString());
		return;
	}

	ui->baseImagePathLineEdit->setText(fileName);
	ui->baseImageLabel->setPixmap(QPixmap::fromImage(image));
	ui->baseImageLabel->setAlignment(Qt::AlignCenter);
	ui->baseImageLabel->adjustSize();
	ui->widthMaxBaseLineEdit->setText(QString::number(image.width()));
	ui->heightMaxBaseLineEdit->setText(QString::number(image.height()));
}

void CameraCalibrationDialog::loadImageEstimateCamera()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load estimate camera image"), QString(),
		tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)"));
	if (fileName.isEmpty())
	{
		return;
	}

	QImageReader imageReader(fileName);
	imageReader.setAutoTransform(true);
	const QImage image = imageReader.read();
	if (image.isNull())
	{
		QMessageBox::warning(this, tr("Load estimate camera image"), imageReader.errorString());
		return;
	}

	ui->estimateImagePathLineEdit->setText(fileName);
	ui->estimateImageLabel->setPixmap(QPixmap::fromImage(image));
	ui->estimateImageLabel->setAlignment(Qt::AlignCenter);
	ui->estimateImageLabel->adjustSize();
	ui->widthMaxEstimateLineEdit->setText(QString::number(image.width()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(image.height()));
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
		ui->fxBaseLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyBaseLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxBaseLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyBaseLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1BaseLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2BaseLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3BaseLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1BaseLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2BaseLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load base camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::loadEstimateCameraIntrinsics()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load estimate camera intrinsics"), QString(), tr("Camera intrinsics XML (*.xml)"));
	if (fileName.isEmpty())
	{
		return;
	}

	try
	{
		const geometry::CameraIntrinsics intrinsics = geometry::CameraIntrinsics::loadXml(fileName);
		ui->fxEstimateLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyEstimateLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxEstimateLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyEstimateLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1EstimateLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2EstimateLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3EstimateLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1EstimateLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2EstimateLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load estimate camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::estimateCameraPose()
{
}