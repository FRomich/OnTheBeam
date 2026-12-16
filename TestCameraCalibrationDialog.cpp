#include "TestCameraCalibrationDialog.h"

#include "CameraImageView.h"
#include "CameraSelectionDialog.h"
#include "MessageLog.h"
#include "Point3D.h"
#include "StereoTriangulator.h"
#include "ui_TestCameraCalibrationDialog.h"

#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

#include <exception>
#include <stdexcept>
#include <string>

TestCameraCalibrationDialog::TestCameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::TestCameraCalibrationDialog>())
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);

	m_imageViews[0] = new CameraImageView(ui->baseImageLabel,
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox},
			{ui->greenBaseXSpinBox, ui->greenBaseYSpinBox}},
		[this] { updateCoordinates(); }, this);
	m_imageViews[1] = new CameraImageView(ui->estimateImageLabel,
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox},
			{ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox}},
		[this] { updateCoordinates(); }, this);

	connect(ui->baseLoadButton, &QPushButton::clicked,
		this, &TestCameraCalibrationDialog::loadBaseCameraCalibration);
	connect(ui->estimateLoadButton, &QPushButton::clicked,
		this, &TestCameraCalibrationDialog::loadEstimateCameraCalibration);
	connect(ui->browseBaseImageButton, &QPushButton::clicked,
		this, &TestCameraCalibrationDialog::loadImageBaseCamera);
	connect(ui->browseEstimateImageButton, &QPushButton::clicked,
		this, &TestCameraCalibrationDialog::loadImageEstimateCamera);

	prepareCoordinateSpinBox(ui->basePurpleXDoubleSpinBox);
	prepareCoordinateSpinBox(ui->basePurpleYDoubleSpinBox);
	prepareCoordinateSpinBox(ui->basePurpleZDoubleSpinBox);
	prepareCoordinateSpinBox(ui->baseGreenXDoubleSpinBox);
	prepareCoordinateSpinBox(ui->baseGreenYDoubleSpinBox);
	prepareCoordinateSpinBox(ui->baseGreenZDoubleSpinBox);

	clearCoordinates();
	adjustSize();
}

TestCameraCalibrationDialog::~TestCameraCalibrationDialog() = default;

void TestCameraCalibrationDialog::loadBaseCameraCalibration()
{
	const std::optional<std::size_t> selectedIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select a camera calibration from the list."));
	if (!selectedIndex)
	{
		return;
	}

	m_baseCameraCalibrationIndex = *selectedIndex;
	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	ui->baseUidLineEdit->setText(QString::fromStdString(calibration.id()));
	ui->baseNameLineEdit->setText(QString::fromStdString(calibration.name()));
	LOG_MESSAGE(tr("Loaded base camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	updateCoordinates();
}

void TestCameraCalibrationDialog::loadEstimateCameraCalibration()
{
	const std::optional<std::size_t> selectedIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select a camera calibration from the list."));
	if (!selectedIndex)
	{
		return;
	}

	m_estimateCameraCalibrationIndex = *selectedIndex;
	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	ui->estimateUidLineEdit->setText(QString::fromStdString(calibration.id()));
	ui->estimateNameLineEdit->setText(QString::fromStdString(calibration.name()));
	LOG_MESSAGE(tr("Loaded estimate camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	updateCoordinates();
}

void TestCameraCalibrationDialog::loadImageBaseCamera()
{
	if (!m_imageViews[0]->loadImage(this, ui->baseImagePathLineEdit, tr("Load base camera image")))
	{
		return;
	}
	LOG_MESSAGE(tr("Loaded base camera image '%1'").arg(ui->baseImagePathLineEdit->text()), LOG_STANDARD);
	updateCoordinates();
}

void TestCameraCalibrationDialog::loadImageEstimateCamera()
{
	if (!m_imageViews[1]->loadImage(this, ui->estimateImagePathLineEdit, tr("Load estimate camera image")))
	{
		return;
	}
	LOG_MESSAGE(tr("Loaded estimate camera image '%1'").arg(ui->estimateImagePathLineEdit->text()),
		LOG_STANDARD);
	updateCoordinates();
}

void TestCameraCalibrationDialog::updateCoordinates()
{
	if (!m_baseCameraCalibrationIndex || !m_estimateCameraCalibrationIndex ||
		!m_imageViews[0]->hasImage() || !m_imageViews[1]->hasImage())
	{
		clearCoordinates();
		return;
	}

	try
	{
		const geometry::CameraCalibration& baseCalibration =
			m_cameraCalibrations[*m_baseCameraCalibrationIndex];
		const geometry::CameraCalibration& estimateCalibration =
			m_cameraCalibrations[*m_estimateCameraCalibrationIndex];
		const auto pointsInRoiCoordinates = [](const CameraImageView* imageView,
			const geometry::CameraCalibration& calibration, const char* cameraName)
		{
			const QSize imageSize = imageView->imageSize();
			const geometry::CameraResolution& resolution = calibration.resolution();
			std::vector<Eigen::Vector2d> points = imageView->imagePoints();
			const Eigen::Vector2d roiOrigin(resolution.offsetX(), resolution.offsetY());
			const bool isRoiImage = imageSize.width() == resolution.width() &&
				imageSize.height() == resolution.height();
			const bool isFullSensorImage = imageSize.width() == resolution.widthMax() &&
				imageSize.height() == resolution.heightMax();
			if (!isRoiImage && !isFullSensorImage)
			{
				throw std::invalid_argument(std::string(cameraName) +
					" image dimensions must match the calibration ROI or full sensor size.");
			}

			for (Eigen::Vector2d& point : points)
			{
				if (isFullSensorImage)
				{
					if (point.x() < roiOrigin.x() || point.y() < roiOrigin.y() ||
						point.x() >= roiOrigin.x() + resolution.width() ||
						point.y() >= roiOrigin.y() + resolution.height())
					{
						throw std::invalid_argument(std::string(cameraName) +
							" image point lies outside the selected calibration ROI.");
					}
					point -= roiOrigin;
				}
				else if (point.x() < 0.0 || point.y() < 0.0 ||
					point.x() >= resolution.width() || point.y() >= resolution.height())
				{
					throw std::invalid_argument(std::string(cameraName) +
						" image point lies outside the selected calibration ROI.");
				}
			}
			return points;
		};
		const auto basePoints = pointsInRoiCoordinates(m_imageViews[0], baseCalibration, "Base camera");
		const auto estimatePoints = pointsInRoiCoordinates(
			m_imageViews[1], estimateCalibration, "Estimate camera");
		if (basePoints.size() < 2 || estimatePoints.size() < 2)
		{
			throw std::runtime_error("Both cameras must provide purple and green image points.");
		}

		const geometry::Point3D purplePoint = geometry::StereoTriangulator::triangulate(
			baseCalibration, basePoints[0], estimateCalibration, estimatePoints[0]);
		const geometry::Point3D greenPoint = geometry::StereoTriangulator::triangulate(
			baseCalibration, basePoints[1], estimateCalibration, estimatePoints[1]);
		const geometry::Point3D delta(
			greenPoint.x() - purplePoint.x(),
			greenPoint.y() - purplePoint.y(),
			greenPoint.z() - purplePoint.z());

		setPointCoordinates(ui->basePurpleXDoubleSpinBox, ui->basePurpleYDoubleSpinBox,
			ui->basePurpleZDoubleSpinBox, purplePoint);
		setPointCoordinates(ui->baseGreenXDoubleSpinBox, ui->baseGreenYDoubleSpinBox,
			ui->baseGreenZDoubleSpinBox, greenPoint);
		ui->distanceXLineEdit->setText(QString::number(delta.x(), 'f', 3));
		ui->distanceYLineEdit->setText(QString::number(delta.y(), 'f', 3));
		ui->distanceZLineEdit->setText(QString::number(delta.z(), 'f', 3));
		ui->distanceLineEdit->setText(QString::number(purplePoint.distanceTo(greenPoint), 'f', 3));
		m_lastCalculationError.clear();
	}
	catch (const std::exception& exception)
	{
		clearCoordinates();
		const QString errorMessage = QString::fromUtf8(exception.what());
		if (errorMessage != m_lastCalculationError)
		{
			m_lastCalculationError = errorMessage;
			LOG_MESSAGE(tr("Cannot calculate 3D coordinates: %1").arg(errorMessage), LOG_WARNING);
		}
	}
}

void TestCameraCalibrationDialog::clearCoordinates()
{
	const auto clearSpinBox = [](QDoubleSpinBox* spinBox)
	{
		spinBox->setValue(0.0);
	};
	clearSpinBox(ui->basePurpleXDoubleSpinBox);
	clearSpinBox(ui->basePurpleYDoubleSpinBox);
	clearSpinBox(ui->basePurpleZDoubleSpinBox);
	clearSpinBox(ui->baseGreenXDoubleSpinBox);
	clearSpinBox(ui->baseGreenYDoubleSpinBox);
	clearSpinBox(ui->baseGreenZDoubleSpinBox);
	ui->distanceXLineEdit->clear();
	ui->distanceYLineEdit->clear();
	ui->distanceZLineEdit->clear();
	ui->distanceLineEdit->clear();
}

void TestCameraCalibrationDialog::setPointCoordinates(QDoubleSpinBox* xSpinBox, QDoubleSpinBox* ySpinBox,
	QDoubleSpinBox* zSpinBox, const geometry::Point3D& point)
{
	xSpinBox->setValue(point.x());
	ySpinBox->setValue(point.y());
	zSpinBox->setValue(point.z());
}

void TestCameraCalibrationDialog::prepareCoordinateSpinBox(QDoubleSpinBox* spinBox)
{
	spinBox->setDecimals(3);
	spinBox->setRange(-100000.0, 100000.0);
	spinBox->setValue(0.0);
}
