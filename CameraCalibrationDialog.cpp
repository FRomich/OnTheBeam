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

	connect(ui->loadTopCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);

	connect(ui->loadBotCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraIntrinsics);

	connect(ui->browseTopImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageBaseCamera);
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

	ui->topImagePathLineEdit->setText(fileName);
	ui->topImageLabel->setPixmap(QPixmap::fromImage(image));
	ui->topImageLabel->setAlignment(Qt::AlignCenter);
	ui->topImageLabel->adjustSize();
	ui->widthMaxTopLineEdit->setText(QString::number(image.width()));
	ui->heightMaxTopLineEdit->setText(QString::number(image.height()));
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
		ui->fxBotLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyBotLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxBotLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyBotLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1BotLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2BotLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3BotLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1BotLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2BotLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load estimate camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::estimateCameraPose()
{
}