#include "CameraCalibrationDialog.h"
#include "CameraImageView.h"
#include "CameraSelectionDialog.h"
#include "MessageLog.h"
#include "StereoCameraPoseEstimator.h"
#include "ui_CameraCalibrationDialog.h"

#include <QDate>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace
{
	double readFiniteDouble(const QString& text, const std::string& fieldName)
	{
		bool ok = false;
		const double value = text.trimmed().toDouble(&ok);
		if (!ok || !std::isfinite(value))
		{
			throw std::invalid_argument("Enter a valid value for " + fieldName + ".");
		}
		return value;
	}

	geometry::CameraIntrinsics readIntrinsics(
		const QString& fx, const QString& fy, const QString& cx, const QString& cy,
		const QString& k1, const QString& k2, const QString& k3,
		const QString& p1, const QString& p2, const char* prefix)
	{
		const auto field = [prefix](const char* name)
		{
			return prefix == nullptr || prefix[0] == '\0'
				? std::string(name)
				: std::string(prefix) + " " + name;
		};
		return geometry::CameraIntrinsics(
			readFiniteDouble(fx, field("Fx")),
			readFiniteDouble(fy, field("Fy")),
			readFiniteDouble(cx, field("Cx")),
			readFiniteDouble(cy, field("Cy")),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(k1, field("K1")),
				readFiniteDouble(k2, field("K2")),
				readFiniteDouble(k3, field("K3"))),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(p1, field("P1")),
				readFiniteDouble(p2, field("P2"))));
	}
}

CameraCalibrationDialog::CameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::CameraCalibrationDialog>())
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
	ui->baseDateTimeEdit->setDateTime(QDateTime::currentDateTime());
	ui->estimateDateTimeEdit->setDateTime(QDateTime::currentDateTime());

	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	for (std::size_t cameraIndex = 0; cameraIndex < imageLabels.size(); ++cameraIndex)
	{
		const auto spinBoxes = pointSpinBoxes(cameraIndex);
		m_imageViews[cameraIndex] = new CameraImageView(imageLabels[cameraIndex],
			{{spinBoxes[0], spinBoxes[1]}, {spinBoxes[2], spinBoxes[3]},
				{spinBoxes[4], spinBoxes[5]}, {spinBoxes[6], spinBoxes[7]}},
			{}, this);
	}

	connect(ui->poseEstimateButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::estimateCameraPose);
	connect(ui->baseLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraCalibration);
	connect(ui->loadBaseIntrinsicsButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);
	connect(ui->baseSaveButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveBaseCameraCalibration);
	connect(ui->estimateLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraCalibration);
	connect(ui->estimateSaveButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveEstimateCameraCalibration);
	connect(ui->loadEstimateIntrinsicsButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraIntrinsics);
	connect(ui->browseBaseImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageBaseCamera);
	connect(ui->browseEstimateImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageEstimateCamera);

	adjustSize();
}

CameraCalibrationDialog::~CameraCalibrationDialog() = default;

std::array<QDoubleSpinBox*, 8> CameraCalibrationDialog::pointSpinBoxes(std::size_t cameraIndex) const
{
	if (cameraIndex == 0)
	{
		return {{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->whiteBaseXSpinBox, ui->whiteBaseYSpinBox}};
	}
	return {{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
		ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
		ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
		ui->whiteEstimateXSpinBox, ui->whiteEstimateYSpinBox}};
}

geometry::CameraCalibration::TargetPoints CameraCalibrationDialog::readTargetPoints(std::size_t cameraIndex) const
{
	const auto spinBoxes = pointSpinBoxes(cameraIndex);
	geometry::CameraCalibration::TargetPoints points{};
	for (std::size_t pointIndex = 0; pointIndex < points.size(); ++pointIndex)
	{
		points[pointIndex] = Eigen::Vector2d(
			spinBoxes[pointIndex * 2]->value(),
			spinBoxes[pointIndex * 2 + 1]->value());
	}
	return points;
}

geometry::CameraCalibration::TargetDistances CameraCalibrationDialog::readTargetDistances() const
{
	return {
		static_cast<double>(ui->baseRedGreenDistanceSpinBox->value()),
		static_cast<double>(ui->baseRedBlueDistanceSpinBox->value()),
		static_cast<double>(ui->baseRedWhiteDistanceSpinBox->value()),
		static_cast<double>(ui->baseGreenBlueDistanceSpinBox->value()),
		static_cast<double>(ui->baseWhiteGreenDistanceSpinBox->value()),
		static_cast<double>(ui->baseWhiteBlueDistanceSpinBox->value())};
}

void CameraCalibrationDialog::applyTargetPoints(std::size_t cameraIndex,
	const geometry::CameraCalibration::TargetPoints& points)
{
	const auto spinBoxes = pointSpinBoxes(cameraIndex);
	for (std::size_t pointIndex = 0; pointIndex < points.size(); ++pointIndex)
	{
		spinBoxes[pointIndex * 2]->setValue(points[pointIndex].x());
		spinBoxes[pointIndex * 2 + 1]->setValue(points[pointIndex].y());
	}
	m_imageViews[cameraIndex]->updateMarkers();
}

void CameraCalibrationDialog::applyTargetDistances(const geometry::CameraCalibration::TargetDistances& distances)
{
	const auto setDistance = [](QSpinBox* spinBox, double distance)
	{
		spinBox->setValue(static_cast<int>(std::lround(distance)));
	};
	setDistance(ui->baseRedGreenDistanceSpinBox, distances.redGreen);
	setDistance(ui->baseRedBlueDistanceSpinBox, distances.redBlue);
	setDistance(ui->baseRedWhiteDistanceSpinBox, distances.redWhite);
	setDistance(ui->baseGreenBlueDistanceSpinBox, distances.greenBlue);
	setDistance(ui->baseWhiteGreenDistanceSpinBox, distances.greenWhite);
	setDistance(ui->baseWhiteBlueDistanceSpinBox, distances.blueWhite);
}

std::array<QLabel*, 12> CameraCalibrationDialog::poseLabels(bool estimateCamera) const
{
	if (estimateCamera)
	{
		return {ui->estimatePose00Label, ui->estimatePose01Label, ui->estimatePose02Label, ui->estimatePose03Label,
			ui->estimatePose10Label, ui->estimatePose11Label, ui->estimatePose12Label, ui->estimatePose13Label,
			ui->estimatePose20Label, ui->estimatePose21Label, ui->estimatePose22Label, ui->estimatePose23Label};
	}
	return {ui->basePose00Label, ui->basePose01Label, ui->basePose02Label, ui->basePose03Label,
		ui->basePose10Label, ui->basePose11Label, ui->basePose12Label, ui->basePose13Label,
		ui->basePose20Label, ui->basePose21Label, ui->basePose22Label, ui->basePose23Label};
}

void CameraCalibrationDialog::loadBaseCameraCalibration()
{
	const std::optional<std::size_t> selectedIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select a camera calibration from the list."));
	if (!selectedIndex)
	{
		return;
	}

	m_baseCameraCalibrationIndex = *selectedIndex;
	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	LOG_MESSAGE(tr("Loaded base camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	ui->baseUidLineEdit->setText(QString::fromStdString(calibration.id()));
	ui->baseNameLineEdit->setText(QString::fromStdString(calibration.name()));
	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	ui->baseDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

	const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
	ui->fxBaseLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
	ui->fyBaseLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
	ui->cxBaseLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
	ui->cyBaseLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
	ui->k1BaseLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
	ui->k2BaseLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
	ui->k3BaseLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
	ui->p1BaseLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
	ui->p2BaseLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));

	const geometry::CameraResolution& resolution = calibration.resolution();
	ui->widthMaxBaseLineEdit->setText(QString::number(resolution.widthMax()));
	ui->heightMaxBaseLineEdit->setText(QString::number(resolution.heightMax()));
	ui->widthBaseSpinBox->setMaximum(resolution.widthMax());
	ui->heightBaseSpinBox->setMaximum(resolution.heightMax());
	ui->offsetXBaseSpinBox->setMaximum(resolution.widthMax() - 1);
	ui->offsetYBaseSpinBox->setMaximum(resolution.heightMax() - 1);
	ui->widthBaseSpinBox->setValue(resolution.width());
	ui->heightBaseSpinBox->setValue(resolution.height());
	ui->offsetXBaseSpinBox->setValue(resolution.offsetX());
	ui->offsetYBaseSpinBox->setValue(resolution.offsetY());

	m_baseCameraPose = calibration.pose();
	const auto& pose = m_baseCameraPose->cameraToWorld().matrix();
	const auto labels = poseLabels(false);
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			labels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'f', 4));
		}
	}

	if (calibration.targetPoints())
	{
		applyTargetPoints(0, *calibration.targetPoints());
	}
	if (calibration.targetDistances())
	{
		applyTargetDistances(*calibration.targetDistances());
	}
}

void CameraCalibrationDialog::loadEstimateCameraCalibration()
{
	const std::optional<std::size_t> selectedIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select a camera calibration from the list."));
	if (!selectedIndex)
	{
		return;
	}

	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	LOG_MESSAGE(tr("Loaded estimate camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	ui->estimateUidLineEdit->setText(QString::fromStdString(calibration.id()));
	ui->estimateNameLineEdit->setText(QString::fromStdString(calibration.name()));
	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	ui->estimateDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

	const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
	ui->fxEstimateLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
	ui->fyEstimateLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
	ui->cxEstimateLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
	ui->cyEstimateLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
	ui->k1EstimateLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
	ui->k2EstimateLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
	ui->k3EstimateLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
	ui->p1EstimateLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
	ui->p2EstimateLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));

	const geometry::CameraResolution& resolution = calibration.resolution();
	ui->widthMaxEstimateLineEdit->setText(QString::number(resolution.widthMax()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(resolution.heightMax()));
	ui->widthEstimateSpinBox->setMaximum(resolution.widthMax());
	ui->heightEstimateSpinBox->setMaximum(resolution.heightMax());
	ui->offsetXEstimateSpinBox->setMaximum(resolution.widthMax() - 1);
	ui->offsetYEstimateSpinBox->setMaximum(resolution.heightMax() - 1);
	ui->widthEstimateSpinBox->setValue(resolution.width());
	ui->heightEstimateSpinBox->setValue(resolution.height());
	ui->offsetXEstimateSpinBox->setValue(resolution.offsetX());
	ui->offsetYEstimateSpinBox->setValue(resolution.offsetY());

	m_estimateCameraPose = calibration.pose();
	const auto& pose = m_estimateCameraPose->cameraToWorld().matrix();
	const auto labels = poseLabels(true);
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			labels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'f', 4));
		}
	}

	if (calibration.targetPoints())
	{
		applyTargetPoints(1, *calibration.targetPoints());
	}
	if (calibration.targetDistances())
	{
		applyTargetDistances(*calibration.targetDistances());
	}
}

void CameraCalibrationDialog::saveBaseCameraCalibration()
{
	try
	{
		const QString name = ui->baseNameLineEdit->text().trimmed();
		if (name.isEmpty())
		{
			throw std::invalid_argument("Enter the base camera name.");
		}

		const geometry::CameraIntrinsics intrinsics = readIntrinsics(
			ui->fxBaseLineEdit->text(), ui->fyBaseLineEdit->text(),
			ui->cxBaseLineEdit->text(), ui->cyBaseLineEdit->text(),
			ui->k1BaseLineEdit->text(), ui->k2BaseLineEdit->text(), ui->k3BaseLineEdit->text(),
			ui->p1BaseLineEdit->text(), ui->p2BaseLineEdit->text(), "");

		bool widthMaxOk = false;
		bool heightMaxOk = false;
		const int widthMax = ui->widthMaxBaseLineEdit->text().trimmed().toInt(&widthMaxOk);
		const int heightMax = ui->heightMaxBaseLineEdit->text().trimmed().toInt(&heightMaxOk);
		if (!widthMaxOk || !heightMaxOk || widthMax <= 0 || heightMax <= 0)
		{
			throw std::invalid_argument("Load an image or enter valid maximum image dimensions.");
		}

		const int width = ui->widthBaseSpinBox->value();
		const int height = ui->heightBaseSpinBox->value();
		const int offsetX = ui->offsetXBaseSpinBox->value();
		const int offsetY = ui->offsetYBaseSpinBox->value();
		if (width <= 0 || height <= 0 || offsetX + static_cast<std::int64_t>(width) > widthMax ||
			offsetY + static_cast<std::int64_t>(height) > heightMax)
		{
			throw std::invalid_argument("The ROI must be positive and fit within the maximum image dimensions.");
		}
		const geometry::CameraResolution resolution(widthMax, heightMax, offsetX, offsetY, width, height);

		geometry::CameraPose cameraPose;
		if (m_baseCameraPose)
		{
			cameraPose = *m_baseCameraPose;
		}
		else
		{
			const auto labels = poseLabels(false);
			geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					cameraToWorld.matrix()(row, column) = readFiniteDouble(labels[poseIndex]->text(), "pose");
				}
			}
			cameraPose = geometry::CameraPose(cameraToWorld);
		}

		const QDate date = ui->baseDateTimeEdit->date();
		if (!date.isValid())
		{
			throw std::invalid_argument("Enter a valid calibration date.");
		}
		const std::chrono::year_month_day calendarDate{
			std::chrono::year{date.year()},
			std::chrono::month{static_cast<unsigned>(date.month())},
			std::chrono::day{static_cast<unsigned>(date.day())}};
		if (!calendarDate.ok())
		{
			throw std::invalid_argument("Enter a valid calibration date.");
		}

		const auto calibrationDateTime = geometry::CameraCalibration::currentDateTime();
		const auto timestamp = calibrationDateTime.time_since_epoch().count();
		ui->baseDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

		geometry::CameraCalibration calibration(
			name.toStdString(), intrinsics, cameraPose, resolution, calibrationDateTime);
		calibration.setTargetPoints(readTargetPoints(0));
		calibration.setTargetDistances(readTargetDistances());
		ui->baseUidLineEdit->setText(QString::fromStdString(calibration.id()));
		m_baseCameraPose = calibration.pose();
		m_cameraCalibrations.push_back(std::move(calibration));
		m_baseCameraCalibrationIndex = m_cameraCalibrations.size() - 1;
		LOG_MESSAGE(tr("Added base camera calibration '%1' to the list").arg(name), LOG_STANDARD);

		QMessageBox::information(this, tr("Camera calibration saved"),
			tr("The base camera calibration was saved to the calibration list."));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Cannot save camera calibration"), QString::fromUtf8(exception.what()));
	}
}

void CameraCalibrationDialog::saveEstimateCameraCalibration()
{
	try
	{
		const QString name = ui->estimateNameLineEdit->text().trimmed();
		if (name.isEmpty())
		{
			throw std::invalid_argument("Enter the estimate camera name.");
		}

		const geometry::CameraIntrinsics intrinsics = readIntrinsics(
			ui->fxEstimateLineEdit->text(), ui->fyEstimateLineEdit->text(),
			ui->cxEstimateLineEdit->text(), ui->cyEstimateLineEdit->text(),
			ui->k1EstimateLineEdit->text(), ui->k2EstimateLineEdit->text(), ui->k3EstimateLineEdit->text(),
			ui->p1EstimateLineEdit->text(), ui->p2EstimateLineEdit->text(), "");

		bool widthMaxOk = false;
		bool heightMaxOk = false;
		const int widthMax = ui->widthMaxEstimateLineEdit->text().trimmed().toInt(&widthMaxOk);
		const int heightMax = ui->heightMaxEstimateLineEdit->text().trimmed().toInt(&heightMaxOk);
		if (!widthMaxOk || !heightMaxOk || widthMax <= 0 || heightMax <= 0)
		{
			throw std::invalid_argument("Load an image or enter valid maximum image dimensions.");
		}

		const int width = ui->widthEstimateSpinBox->value();
		const int height = ui->heightEstimateSpinBox->value();
		const int offsetX = ui->offsetXEstimateSpinBox->value();
		const int offsetY = ui->offsetYEstimateSpinBox->value();
		if (width <= 0 || height <= 0 || offsetX + static_cast<std::int64_t>(width) > widthMax ||
			offsetY + static_cast<std::int64_t>(height) > heightMax)
		{
			throw std::invalid_argument("The ROI must be positive and fit within the maximum image dimensions.");
		}
		const geometry::CameraResolution resolution(widthMax, heightMax, offsetX, offsetY, width, height);

		geometry::CameraPose cameraPose;
		if (m_estimateCameraPose)
		{
			cameraPose = *m_estimateCameraPose;
		}
		else
		{
			const auto labels = poseLabels(true);
			geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					cameraToWorld.matrix()(row, column) = readFiniteDouble(labels[poseIndex]->text(), "pose");
				}
			}
			cameraPose = geometry::CameraPose(cameraToWorld);
		}

		const QDateTime dateTime = ui->estimateDateTimeEdit->dateTime();
		if (!dateTime.isValid())
		{
			throw std::invalid_argument("Enter a valid calibration date/time.");
		}
		const geometry::CameraCalibration::DateTime calibrationDateTime{
			std::chrono::seconds{dateTime.toSecsSinceEpoch()}};

		geometry::CameraCalibration calibration(
			name.toStdString(), intrinsics, cameraPose, resolution, calibrationDateTime);
		calibration.setTargetPoints(readTargetPoints(1));
		calibration.setTargetDistances(readTargetDistances());
		ui->estimateUidLineEdit->setText(QString::fromStdString(calibration.id()));
		m_estimateCameraPose = calibration.pose();
		m_cameraCalibrations.push_back(std::move(calibration));
		LOG_MESSAGE(tr("Added estimate camera calibration '%1' to the list").arg(name), LOG_STANDARD);

		QMessageBox::information(this, tr("Camera calibration saved"),
			tr("The estimate camera calibration was saved to the calibration list."));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Cannot save camera calibration"), QString::fromUtf8(exception.what()));
	}
}

void CameraCalibrationDialog::loadImageBaseCamera()
{
	if (!m_imageViews[0]->loadImage(this, ui->baseImagePathLineEdit, tr("Load base camera image")))
	{
		return;
	}

	const QSize imageSize = m_imageViews[0]->imageSize();
	ui->widthMaxBaseLineEdit->setText(QString::number(imageSize.width()));
	ui->heightMaxBaseLineEdit->setText(QString::number(imageSize.height()));
	ui->widthBaseSpinBox->setMaximum(imageSize.width());
	ui->heightBaseSpinBox->setMaximum(imageSize.height());
	ui->offsetXBaseSpinBox->setMaximum(imageSize.width() - 1);
	ui->offsetYBaseSpinBox->setMaximum(imageSize.height() - 1);
	ui->widthBaseSpinBox->setValue(imageSize.width());
	ui->heightBaseSpinBox->setValue(imageSize.height());
	ui->offsetXBaseSpinBox->setValue(0);
	ui->offsetYBaseSpinBox->setValue(0);
	LOG_MESSAGE(tr("Loaded base camera image '%1'").arg(ui->baseImagePathLineEdit->text()), LOG_STANDARD);
}

void CameraCalibrationDialog::loadImageEstimateCamera()
{
	if (!m_imageViews[1]->loadImage(this, ui->estimateImagePathLineEdit, tr("Load estimate camera image")))
	{
		return;
	}

	const QSize imageSize = m_imageViews[1]->imageSize();
	ui->widthMaxEstimateLineEdit->setText(QString::number(imageSize.width()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(imageSize.height()));
	ui->widthEstimateSpinBox->setMaximum(imageSize.width());
	ui->heightEstimateSpinBox->setMaximum(imageSize.height());
	ui->offsetXEstimateSpinBox->setMaximum(imageSize.width() - 1);
	ui->offsetYEstimateSpinBox->setMaximum(imageSize.height() - 1);
	ui->widthEstimateSpinBox->setValue(imageSize.width());
	ui->heightEstimateSpinBox->setValue(imageSize.height());
	ui->offsetXEstimateSpinBox->setValue(0);
	ui->offsetYEstimateSpinBox->setValue(0);
	LOG_MESSAGE(tr("Loaded estimate camera image '%1'").arg(ui->estimateImagePathLineEdit->text()),
		LOG_STANDARD);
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
		LOG_MESSAGE(tr("Loaded base camera intrinsics from '%1'").arg(fileName), LOG_STANDARD);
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
		LOG_MESSAGE(tr("Loaded estimate camera intrinsics from '%1'").arg(fileName), LOG_STANDARD);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load estimate camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::estimateCameraPose()
{
	try
	{
		const geometry::CameraIntrinsics baseIntrinsics = readIntrinsics(
			ui->fxBaseLineEdit->text(), ui->fyBaseLineEdit->text(),
			ui->cxBaseLineEdit->text(), ui->cyBaseLineEdit->text(),
			ui->k1BaseLineEdit->text(), ui->k2BaseLineEdit->text(), ui->k3BaseLineEdit->text(),
			ui->p1BaseLineEdit->text(), ui->p2BaseLineEdit->text(), "base");
		const geometry::CameraIntrinsics estimateIntrinsics = readIntrinsics(
			ui->fxEstimateLineEdit->text(), ui->fyEstimateLineEdit->text(),
			ui->cxEstimateLineEdit->text(), ui->cyEstimateLineEdit->text(),
			ui->k1EstimateLineEdit->text(), ui->k2EstimateLineEdit->text(), ui->k3EstimateLineEdit->text(),
			ui->p1EstimateLineEdit->text(), ui->p2EstimateLineEdit->text(), "estimate");

		std::array<geometry::StereoCameraPoseEstimator::ImagePoints, 2> imagePoints;
		for (std::size_t cameraIndex = 0; cameraIndex < imagePoints.size(); ++cameraIndex)
		{
			const auto spinBoxes = pointSpinBoxes(cameraIndex);
			for (std::size_t pointIndex = 0; pointIndex < imagePoints[cameraIndex].size(); ++pointIndex)
			{
				imagePoints[cameraIndex][pointIndex] = Eigen::Vector2d(
					spinBoxes[pointIndex * 2]->value(),
					spinBoxes[pointIndex * 2 + 1]->value());
			}
		}

		const geometry::StereoCameraPoseEstimator::Distances distances{
			static_cast<double>(ui->baseRedGreenDistanceSpinBox->value()),
			static_cast<double>(ui->baseRedBlueDistanceSpinBox->value()),
			static_cast<double>(ui->baseRedWhiteDistanceSpinBox->value()),
			static_cast<double>(ui->baseGreenBlueDistanceSpinBox->value()),
			static_cast<double>(ui->baseWhiteGreenDistanceSpinBox->value()),
			static_cast<double>(ui->baseWhiteBlueDistanceSpinBox->value())};

		geometry::CameraPose baseCameraPose;
		if (m_baseCameraPose)
		{
			baseCameraPose = *m_baseCameraPose;
		}
		else
		{
			const auto labels = poseLabels(false);
			geometry::CameraPose::Transform baseCameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					baseCameraToWorld.matrix()(row, column) =
						readFiniteDouble(labels[poseIndex]->text(), "base camera pose");
				}
			}
			baseCameraPose = geometry::CameraPose(baseCameraToWorld);
		}

		const geometry::StereoCameraPoseEstimator::Result result = geometry::StereoCameraPoseEstimator::estimate(
			baseIntrinsics, imagePoints[0], estimateIntrinsics, imagePoints[1], distances, baseCameraPose);
		m_estimateCameraPose = result.camera2ToWorld;
		const auto& estimateCameraToWorld = m_estimateCameraPose->cameraToWorld().matrix();
		const auto labels = poseLabels(true);
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
				labels[poseIndex]->setText(QString::number(estimateCameraToWorld(row, column), 'f', 4));
			}
		}

		ui->repErrorLabel->setText(tr("Base RMS: %1 px | Estimate RMS: %2 px | Combined RMS: %3 px")
			.arg(result.camera1ReprojectionRmsPixels, 0, 'f', 3)
			.arg(result.camera2ReprojectionRmsPixels, 0, 'f', 3)
			.arg(result.combinedReprojectionRmsPixels, 0, 'f', 3));
		LOG_MESSAGE(tr("Estimated camera pose; combined RMS: %1 px")
			.arg(result.combinedReprojectionRmsPixels, 0, 'f', 3), LOG_STANDARD);
	}
	catch (const std::exception& exception)
	{
		ui->repErrorLabel->setText(tr("Calculation failed: %1").arg(QString::fromUtf8(exception.what())));
		QMessageBox::warning(this, tr("Cannot estimate camera pose"), QString::fromUtf8(exception.what()));
	}
}
