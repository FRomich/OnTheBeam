#include "CameraCalibrationDialog.h"
#include "CameraSelectionDialog.h"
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
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QRect>
#include <QSpinBox>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

CameraCalibrationDialog::CameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::CameraCalibrationDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
	ui->baseDateTimeEdit->setDateTime(QDateTime::currentDateTime());
	ui->estimateDateTimeEdit->setDateTime(QDateTime::currentDateTime());

	const std::array<QString, 4> markerColors{
		QStringLiteral("red"), QStringLiteral("green"),
		QStringLiteral("blue"), QStringLiteral("orange")};
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	const std::array<std::array<QSpinBox*, 8>, 2> pointSpinBoxes{{
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
			ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
			ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
			ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
	}};
	for (std::size_t cameraIndex = 0; cameraIndex < imageLabels.size(); ++cameraIndex)
	{
		QLabel* imageLabel = imageLabels[cameraIndex];
		imageLabel->installEventFilter(this);
		for (std::size_t pointIndex = 0; pointIndex < m_pointMarkers[cameraIndex].size(); ++pointIndex)
		{
			auto* marker = new QLabel(imageLabel);
			marker->setFixedSize(18, 18);
			marker->setStyleSheet(QStringLiteral("background-color: %1; border: 2px solid white; border-radius: 9px;")
				.arg(markerColors[pointIndex]));
			marker->setCursor(Qt::OpenHandCursor);
			marker->setMouseTracking(true);
			marker->installEventFilter(this);
			marker->hide();
			m_pointMarkers[cameraIndex][pointIndex] = marker;
		}
		for (QSpinBox* spinBox : pointSpinBoxes[cameraIndex])
		{
			connect(spinBox, qOverload<int>(&QSpinBox::valueChanged), this,
				[this, cameraIndex](int) { updatePointMarkers(cameraIndex); });
		}
	}

	connect(ui->poseEstimateButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::estimateCameraPose);

	connect(ui->baseLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraCalibration);

	connect(ui->loadBaseCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);


	connect(ui->baseSaveButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveBaseCameraCalibration);
	connect(ui->estimateLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraCalibration);
	connect(ui->estimateSaveButton_2, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveEstimateCameraCalibration);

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
	CameraSelectionDialog selectionDialog(m_cameraCalibrations, this);
	if (selectionDialog.exec() != QDialog::Accepted)
	{
		return;
	}

	const std::optional<std::size_t> selectedIndex = selectionDialog.selectedCameraIndex();
	if (!selectedIndex || *selectedIndex >= m_cameraCalibrations.size())
	{
		QMessageBox::warning(this, tr("Select base camera calibration"), tr("Select a camera calibration from the list."));
		return;
	}

	m_baseCameraCalibrationIndex = *selectedIndex;
	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	ui->lineEdit->setText(QString::fromStdString(calibration.id()));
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

	const auto& pose = calibration.pose().cameraToWorld().matrix();
	const std::array<QLabel*, 12> poseLabels{
		ui->basePose00Lable, ui->basePose01Lable, ui->basePose02Lable, ui->basePose03Lable,
		ui->basePose10Lable, ui->basePose11Lable, ui->basePose12Lable, ui->basePose13Lable,
		ui->basePose20Lable, ui->basePose21Lable, ui->basePose22Lable, ui->basePose23Lable};
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			poseLabels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'g', 15));
		}
	}
}

void CameraCalibrationDialog::loadEstimateCameraCalibration()
{
	CameraSelectionDialog selectionDialog(m_cameraCalibrations, this);
	if (selectionDialog.exec() != QDialog::Accepted)
	{
		return;
	}

	const std::optional<std::size_t> selectedIndex = selectionDialog.selectedCameraIndex();
	if (!selectedIndex || *selectedIndex >= m_cameraCalibrations.size())
	{
		QMessageBox::warning(this, tr("Select estimate camera calibration"),
			tr("Select a camera calibration from the list."));
		return;
	}

	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	ui->lineEdit_2->setText(QString::fromStdString(calibration.id()));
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

	const auto& pose = calibration.pose().cameraToWorld().matrix();
	const std::array<QLabel*, 12> poseLabels{
		ui->estimatePose00Lable, ui->estimatePose01Lable, ui->estimatePose02Lable, ui->estimatePose03Lable,
		ui->estimatePose10Lable, ui->estimatePose11Lable, ui->estimatePose12Lable, ui->estimatePose13Lable,
		ui->estimatePose20Lable, ui->estimatePose21Lable, ui->estimatePose22Lable, ui->estimatePose23Lable};
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			poseLabels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'g', 15));
		}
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

		const auto readFiniteDouble = [](const QString& text, const char* fieldName)
		{
			bool ok = false;
			const double value = text.trimmed().toDouble(&ok);
			if (!ok || !std::isfinite(value))
			{
				throw std::invalid_argument(std::string("Enter a valid value for ") + fieldName + ".");
			}
			return value;
		};

		const geometry::CameraIntrinsics intrinsics(
			readFiniteDouble(ui->fxBaseLineEdit->text(), "Fx"),
			readFiniteDouble(ui->fyBaseLineEdit->text(), "Fy"),
			readFiniteDouble(ui->cxBaseLineEdit->text(), "Cx"),
			readFiniteDouble(ui->cyBaseLineEdit->text(), "Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1BaseLineEdit->text(), "K1"),
				readFiniteDouble(ui->k2BaseLineEdit->text(), "K2"),
				readFiniteDouble(ui->k3BaseLineEdit->text(), "K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1BaseLineEdit->text(), "P1"),
				readFiniteDouble(ui->p2BaseLineEdit->text(), "P2")));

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

		const std::array<QLabel*, 12> poseLabels{
			ui->basePose00Lable, ui->basePose01Lable, ui->basePose02Lable, ui->basePose03Lable,
			ui->basePose10Lable, ui->basePose11Lable, ui->basePose12Lable, ui->basePose13Lable,
			ui->basePose20Lable, ui->basePose21Lable, ui->basePose22Lable, ui->basePose23Lable};
		geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
				cameraToWorld.matrix()(row, column) = readFiniteDouble(poseLabels[poseIndex]->text(), "pose");
			}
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
			name.toStdString(), intrinsics, geometry::CameraPose(cameraToWorld), resolution,
			calibrationDateTime);
		ui->lineEdit->setText(QString::fromStdString(calibration.id()));
		m_cameraCalibrations.push_back(std::move(calibration));
		m_baseCameraCalibrationIndex = m_cameraCalibrations.size() - 1;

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

		const auto readFiniteDouble = [](const QString& text, const char* fieldName)
		{
			bool ok = false;
			const double value = text.trimmed().toDouble(&ok);
			if (!ok || !std::isfinite(value))
			{
				throw std::invalid_argument(std::string("Enter a valid value for ") + fieldName + ".");
			}
			return value;
		};

		const geometry::CameraIntrinsics intrinsics(
			readFiniteDouble(ui->fxEstimateLineEdit->text(), "Fx"),
			readFiniteDouble(ui->fyEstimateLineEdit->text(), "Fy"),
			readFiniteDouble(ui->cxEstimateLineEdit->text(), "Cx"),
			readFiniteDouble(ui->cyEstimateLineEdit->text(), "Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1EstimateLineEdit->text(), "K1"),
				readFiniteDouble(ui->k2EstimateLineEdit->text(), "K2"),
				readFiniteDouble(ui->k3EstimateLineEdit->text(), "K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1EstimateLineEdit->text(), "P1"),
				readFiniteDouble(ui->p2EstimateLineEdit->text(), "P2")));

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

		const std::array<QLabel*, 12> poseLabels{
			ui->estimatePose00Lable, ui->estimatePose01Lable, ui->estimatePose02Lable, ui->estimatePose03Lable,
			ui->estimatePose10Lable, ui->estimatePose11Lable, ui->estimatePose12Lable, ui->estimatePose13Lable,
			ui->estimatePose20Lable, ui->estimatePose21Lable, ui->estimatePose22Lable, ui->estimatePose23Lable};
		geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
				cameraToWorld.matrix()(row, column) = readFiniteDouble(poseLabels[poseIndex]->text(), "pose");
			}
		}

		const QDateTime dateTime = ui->estimateDateTimeEdit->dateTime();
		if (!dateTime.isValid())
		{
			throw std::invalid_argument("Enter a valid calibration date/time.");
		}
		const geometry::CameraCalibration::DateTime calibrationDateTime{
			std::chrono::seconds{dateTime.toSecsSinceEpoch()}};

		geometry::CameraCalibration calibration(
			name.toStdString(), intrinsics, geometry::CameraPose(cameraToWorld), resolution,
			calibrationDateTime);
		ui->lineEdit_2->setText(QString::fromStdString(calibration.id()));
		m_cameraCalibrations.push_back(std::move(calibration));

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
	m_cameraImageSizes[0] = image.size();
	ui->widthMaxBaseLineEdit->setText(QString::number(image.width()));
	ui->heightMaxBaseLineEdit->setText(QString::number(image.height()));
	ui->widthBaseSpinBox->setMaximum(image.width());
	ui->heightBaseSpinBox->setMaximum(image.height());
	ui->offsetXBaseSpinBox->setMaximum(image.width() - 1);
	ui->offsetYBaseSpinBox->setMaximum(image.height() - 1);
	ui->widthBaseSpinBox->setValue(image.width());
	ui->heightBaseSpinBox->setValue(image.height());
	ui->offsetXBaseSpinBox->setValue(0);
	ui->offsetYBaseSpinBox->setValue(0);
	updatePointMarkers(0);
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
	m_cameraImageSizes[1] = image.size();
	ui->widthMaxEstimateLineEdit->setText(QString::number(image.width()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(image.height()));
	ui->widthEstimateSpinBox->setMaximum(image.width());
	ui->heightEstimateSpinBox->setMaximum(image.height());
	ui->offsetXEstimateSpinBox->setMaximum(image.width() - 1);
	ui->offsetYEstimateSpinBox->setMaximum(image.height() - 1);
	ui->widthEstimateSpinBox->setValue(image.width());
	ui->heightEstimateSpinBox->setValue(image.height());
	ui->offsetXEstimateSpinBox->setValue(0);
	ui->offsetYEstimateSpinBox->setValue(0);
	updatePointMarkers(1);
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

void CameraCalibrationDialog::updatePointMarkers(std::size_t cameraIndex)
{
	if (cameraIndex >= m_cameraImageSizes.size() || m_cameraImageSizes[cameraIndex].isEmpty())
	{
		return;
	}

	const std::array<std::array<QSpinBox*, 8>, 2> pointSpinBoxes{{
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
			ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
			ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
			ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
	}};
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	const QSize imageSize = m_cameraImageSizes[cameraIndex];
	const QRect contents = imageLabels[cameraIndex]->contentsRect();
	const QPoint imageOrigin(
		contents.x() + (contents.width() - imageSize.width()) / 2,
		contents.y() + (contents.height() - imageSize.height()) / 2);

	for (std::size_t pointIndex = 0; pointIndex < m_pointMarkers[cameraIndex].size(); ++pointIndex)
	{
		QLabel* marker = m_pointMarkers[cameraIndex][pointIndex];
		const int x = pointSpinBoxes[cameraIndex][pointIndex * 2]->value();
		const int y = pointSpinBoxes[cameraIndex][pointIndex * 2 + 1]->value();
		marker->move(imageOrigin + QPoint(x, y) - QPoint(marker->width() / 2, marker->height() / 2));
		marker->show();
	}
}

void CameraCalibrationDialog::movePointMarker(
	std::size_t cameraIndex, std::size_t pointIndex, const QPoint& imagePoint)
{
	if (cameraIndex >= m_cameraImageSizes.size() || pointIndex >= m_pointMarkers[cameraIndex].size() ||
		m_cameraImageSizes[cameraIndex].isEmpty())
	{
		return;
	}

	const std::array<std::array<QSpinBox*, 8>, 2> pointSpinBoxes{{
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
			ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
			ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
			ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
	}};
	const QSize imageSize = m_cameraImageSizes[cameraIndex];
	pointSpinBoxes[cameraIndex][pointIndex * 2]->setValue(std::clamp(imagePoint.x(), 0, imageSize.width() - 1));
	pointSpinBoxes[cameraIndex][pointIndex * 2 + 1]->setValue(std::clamp(imagePoint.y(), 0, imageSize.height() - 1));
}

QPoint CameraCalibrationDialog::imagePosition(std::size_t cameraIndex, const QPoint& labelPosition) const
{
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	if (cameraIndex >= m_cameraImageSizes.size() || m_cameraImageSizes[cameraIndex].isEmpty())
	{
		return {};
	}
	const QSize imageSize = m_cameraImageSizes[cameraIndex];
	const QRect contents = imageLabels[cameraIndex]->contentsRect();
	const QPoint imageOrigin(
		contents.x() + (contents.width() - imageSize.width()) / 2,
		contents.y() + (contents.height() - imageSize.height()) / 2);
	return labelPosition - imageOrigin;
}

QPoint CameraCalibrationDialog::imagePosition(QObject* watched, const QPoint& eventPosition) const
{
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	for (std::size_t cameraIndex = 0; cameraIndex < imageLabels.size(); ++cameraIndex)
	{
		if (watched == imageLabels[cameraIndex])
		{
			return imagePosition(cameraIndex, eventPosition);
		}
		for (QLabel* marker : m_pointMarkers[cameraIndex])
		{
			if (watched == marker)
			{
				return imagePosition(cameraIndex,
					marker->mapTo(imageLabels[cameraIndex], eventPosition));
			}
		}
	}
	return {};
}

bool CameraCalibrationDialog::eventFilter(QObject* watched, QEvent* event)
{
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	int cameraIndex = -1;
	int markerIndex = -1;
	for (std::size_t index = 0; index < imageLabels.size(); ++index)
	{
		if (watched == imageLabels[index])
		{
			cameraIndex = static_cast<int>(index);
			break;
		}
		for (std::size_t pointIndex = 0; pointIndex < m_pointMarkers[index].size(); ++pointIndex)
		{
			if (watched == m_pointMarkers[index][pointIndex])
			{
				cameraIndex = static_cast<int>(index);
				markerIndex = static_cast<int>(pointIndex);
				break;
			}
		}
		if (cameraIndex >= 0)
		{
			break;
		}
	}
	if (cameraIndex < 0)
	{
		return QDialog::eventFilter(watched, event);
	}

	const std::size_t camera = static_cast<std::size_t>(cameraIndex);
	if (event->type() == QEvent::Resize && markerIndex < 0)
	{
		updatePointMarkers(camera);
	}
	if (m_cameraImageSizes[camera].isEmpty())
	{
		return QDialog::eventFilter(watched, event);
	}

	if (event->type() == QEvent::MouseButtonPress)
	{
		auto* mouseEvent = static_cast<QMouseEvent*>(event);
		if (mouseEvent->button() != Qt::LeftButton)
		{
			return QDialog::eventFilter(watched, event);
		}
		const QPoint pointerPosition = imagePosition(watched, mouseEvent->position().toPoint());
		const QSize imageSize = m_cameraImageSizes[camera];
		if (pointerPosition.x() < 0 || pointerPosition.y() < 0 ||
			pointerPosition.x() >= imageSize.width() || pointerPosition.y() >= imageSize.height())
		{
			return QDialog::eventFilter(watched, event);
		}

		if (markerIndex >= 0)
		{
			const std::array<std::array<QSpinBox*, 8>, 2> pointSpinBoxes{{
				{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
					ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
					ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
					ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
				{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
					ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
					ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
					ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
			}};
			m_draggedCamera = cameraIndex;
			m_draggedPoint = markerIndex;
			m_dragOffset = QPoint(
				pointSpinBoxes[camera][static_cast<std::size_t>(markerIndex) * 2]->value(),
				pointSpinBoxes[camera][static_cast<std::size_t>(markerIndex) * 2 + 1]->value()) - pointerPosition;
			m_pointMarkers[camera][static_cast<std::size_t>(markerIndex)]->setCursor(Qt::ClosedHandCursor);
		}
		else
		{
			const std::array<std::array<QSpinBox*, 8>, 2> pointSpinBoxes{{
				{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
					ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
					ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
					ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
				{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
					ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
					ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
					ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
			}};
			long long closestDistance = std::numeric_limits<long long>::max();
			for (std::size_t point = 0; point < m_pointMarkers[camera].size(); ++point)
			{
				const long long dx = static_cast<long long>(pointerPosition.x()) - pointSpinBoxes[camera][point * 2]->value();
				const long long dy = static_cast<long long>(pointerPosition.y()) - pointSpinBoxes[camera][point * 2 + 1]->value();
				const long long distance = dx * dx + dy * dy;
				if (distance < closestDistance)
				{
					closestDistance = distance;
					markerIndex = static_cast<int>(point);
				}
			}
			movePointMarker(camera, static_cast<std::size_t>(markerIndex), pointerPosition);
		}
		mouseEvent->accept();
		return true;
	}

	if (event->type() == QEvent::MouseMove && m_draggedCamera == cameraIndex && m_draggedPoint >= 0)
	{
		auto* mouseEvent = static_cast<QMouseEvent*>(event);
		movePointMarker(camera, static_cast<std::size_t>(m_draggedPoint),
			imagePosition(watched, mouseEvent->position().toPoint()) + m_dragOffset);
		mouseEvent->accept();
		return true;
	}

	if (event->type() == QEvent::MouseButtonRelease && m_draggedCamera == cameraIndex && m_draggedPoint >= 0)
	{
		m_pointMarkers[camera][static_cast<std::size_t>(m_draggedPoint)]->setCursor(Qt::OpenHandCursor);
		m_draggedCamera = -1;
		m_draggedPoint = -1;
		event->accept();
		return true;
	}

	return QDialog::eventFilter(watched, event);
}

void CameraCalibrationDialog::estimateCameraPose()
{
}
