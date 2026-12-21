#include "RoMaDialog.h"

#include "CameraImageLoader.h"
#include "MessageLog.h"
#include "Point3D.h"
#include "RoMaMatcher.h"
#include "RoMaProcessor.h"
#include "StereoTriangulator.h"
#include "TensorRTModel.h"

#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <exception>
#include <vector>

namespace
{
	struct ColoredPoint
	{
		geometry::Point3D point;
		int red = 0;
		int green = 0;
		int blue = 0;
	};

	QColor sampleColor(const QImage& image, const Eigen::Vector2d& pixel)
	{
		const int x = std::clamp(
			static_cast<int>(std::lround(pixel.x())), 0, image.width() - 1);
		const int y = std::clamp(
			static_cast<int>(std::lround(pixel.y())), 0, image.height() - 1);
		return image.pixelColor(x, y);
	}

	bool isBlack(const ColoredPoint& point)
	{
		return (point.red + point.green + point.blue) <= 6;
	}

	void exportXyzFile(const QString& path, const std::vector<ColoredPoint>& points)
	{
		if (points.empty())
		{
			throw std::runtime_error("No triangulated points to export.");
		}

		QSaveFile file(path);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
		{
			throw std::runtime_error(("Cannot create XYZ file: " + path).toStdString());
		}

		QByteArray content;
		content.reserve(static_cast<int>(points.size() * 64));
		for (const ColoredPoint& point : points)
		{
			content += QByteArray::number(point.point.x(), 'f', 6);
			content += ' ';
			content += QByteArray::number(point.point.y(), 'f', 6);
			content += ' ';
			content += QByteArray::number(point.point.z(), 'f', 6);
			content += ' ';
			content += QByteArray::number(point.red);
			content += ' ';
			content += QByteArray::number(point.green);
			content += ' ';
			content += QByteArray::number(point.blue);
			content += '\n';
		}

		if (file.write(content) != content.size() || !file.commit())
		{
			throw std::runtime_error(("Failed to write XYZ file: " + path).toStdString());
		}
	}
}

RoMaDialog::RoMaDialog(TensorRTModel& model,
	const std::vector<geometry::CameraCalibration>& calibrations,
	const geometry::BoundingCylinder& cylinder,
	QWidget* parent)
	: QDialog(parent)
	, m_model(model)
	, m_calibrations(calibrations)
	, m_cylinder(cylinder)
{
	setWindowTitle(tr("RoMa"));
	resize(640, 240);

	auto* layout = new QVBoxLayout(this);
	auto* formLayout = new QFormLayout;

	m_photoAPath = new QLineEdit(this);
	m_photoAPath->setReadOnly(true);
	auto* browseAButton = new QPushButton(tr("Browse..."), this);
	auto* photoALayout = new QHBoxLayout;
	photoALayout->addWidget(m_photoAPath);
	photoALayout->addWidget(browseAButton);

	m_photoBPath = new QLineEdit(this);
	m_photoBPath->setReadOnly(true);
	auto* browseBButton = new QPushButton(tr("Browse..."), this);
	auto* photoBLayout = new QHBoxLayout;
	photoBLayout->addWidget(m_photoBPath);
	photoBLayout->addWidget(browseBButton);

	m_calibrationAComboBox = new QComboBox(this);
	m_calibrationBComboBox = new QComboBox(this);
	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		const QString name = QString::fromStdString(calibration.name());
		m_calibrationAComboBox->addItem(name);
		m_calibrationBComboBox->addItem(name);
	}
	if (m_calibrationBComboBox->count() > 1)
	{
		m_calibrationBComboBox->setCurrentIndex(1);
	}

	m_timeLabel = new QLabel(tr("Processing time: -"), this);
	m_statusLabel = new QLabel(this);
	m_statusLabel->setWordWrap(true);

	formLayout->addRow(tr("Photo A:"), photoALayout);
	formLayout->addRow(tr("Photo B:"), photoBLayout);
	formLayout->addRow(tr("Calibration A:"), m_calibrationAComboBox);
	formLayout->addRow(tr("Calibration B:"), m_calibrationBComboBox);
	formLayout->addRow(tr("Time:"), m_timeLabel);
	layout->addLayout(formLayout);
	layout->addWidget(m_statusLabel);

	auto* buttonsLayout = new QHBoxLayout;
	m_exportButton = new QPushButton(tr("Export XYZ"), this);
	auto* closeButton = new QPushButton(tr("Close"), this);
	buttonsLayout->addStretch();
	buttonsLayout->addWidget(m_exportButton);
	buttonsLayout->addWidget(closeButton);
	layout->addLayout(buttonsLayout);

	connect(browseAButton, &QPushButton::clicked, this, &RoMaDialog::choosePhotoA);
	connect(browseBButton, &QPushButton::clicked, this, &RoMaDialog::choosePhotoB);
	connect(m_calibrationAComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateExportButton(); });
	connect(m_calibrationBComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateExportButton(); });
	connect(m_exportButton, &QPushButton::clicked, this, &RoMaDialog::exportXyz);
	connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);

	updateExportButton();
}

void RoMaDialog::choosePhotoA()
{
	choosePhoto(m_photoAPath, m_imageA, tr("Select photo A"));
}

void RoMaDialog::choosePhotoB()
{
	choosePhoto(m_photoBPath, m_imageB, tr("Select photo B"));
}

bool RoMaDialog::choosePhoto(QLineEdit* pathEdit, QImage& image, const QString& title)
{
	const auto loaded = CameraImageLoader::chooseAndLoad(this, title);
	if (!loaded)
	{
		return false;
	}

	image = loaded->image;
	pathEdit->setText(loaded->fileName);
	updateExportButton();
	return true;
}

void RoMaDialog::updateExportButton()
{
	const bool ready = !m_imageA.isNull() && !m_imageB.isNull() &&
		m_calibrationAComboBox->currentIndex() >= 0 &&
		m_calibrationBComboBox->currentIndex() >= 0;
	m_exportButton->setEnabled(ready);
}

void RoMaDialog::exportXyz()
{
	if (!m_model.isLoaded())
	{
		QMessageBox::critical(this, tr("RoMa"), tr("RoMa model is not loaded."));
		return;
	}

	const int calibrationAIndex = m_calibrationAComboBox->currentIndex();
	const int calibrationBIndex = m_calibrationBComboBox->currentIndex();
	if (calibrationAIndex < 0 || calibrationBIndex < 0 ||
		calibrationAIndex >= static_cast<int>(m_calibrations.size()) ||
		calibrationBIndex >= static_cast<int>(m_calibrations.size()))
	{
		QMessageBox::warning(this, tr("RoMa"), tr("Select two camera calibrations."));
		return;
	}
	if (calibrationAIndex == calibrationBIndex)
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("Camera A and camera B calibrations must be different."));
		return;
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	m_exportButton->setEnabled(false);

	QElapsedTimer timer;
	timer.start();

	RoMaProcessor::ImageTensor tensorA;
	RoMaProcessor::ImageTensor tensorB;
	std::vector<std::vector<float>> outputs;
	std::vector<roma::Match2D> matches;

	try
	{
		if (!RoMaProcessor::prepare(m_imageA, tensorA) ||
			!RoMaProcessor::prepare(m_imageB, tensorB))
		{
			throw std::runtime_error("Cannot prepare photos for RoMa.");
		}

		if (!m_model.infer({tensorA.data, tensorB.data}, outputs) || outputs.size() < 2)
		{
			throw std::runtime_error("RoMa inference failed.");
		}

		matches = RoMaMatcher::extract(
			outputs[0], outputs[1],
			tensorA.width, tensorA.height,
			tensorB.width, tensorB.height);
	}
	catch (const std::exception& exception)
	{
		QApplication::restoreOverrideCursor();
		updateExportButton();
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	const qint64 processingMs = timer.elapsed();
	m_timeLabel->setText(tr("Processing time: %1 ms").arg(processingMs));
	LOG_MESSAGE(tr("RoMa photo processing finished in %1 ms, matches: %2")
		.arg(processingMs).arg(matches.size()), LOG_STANDARD);

	if (matches.empty())
	{
		QApplication::restoreOverrideCursor();
		updateExportButton();
		QMessageBox::warning(this, tr("RoMa"), tr("No correspondences were found."));
		return;
	}

	const geometry::CameraCalibration& calibrationA = m_calibrations[static_cast<size_t>(calibrationAIndex)];
	const geometry::CameraCalibration& calibrationB = m_calibrations[static_cast<size_t>(calibrationBIndex)];

	const QImage colorImageA = m_imageA.convertToFormat(QImage::Format_RGB888);
	std::vector<ColoredPoint> points;
	points.reserve(matches.size());
	std::size_t failedCount = 0;
	for (const roma::Match2D& match : matches)
	{
		try
		{
			ColoredPoint colored;
			colored.point = geometry::StereoTriangulator::triangulate(
				calibrationA, match.pointA, calibrationB, match.pointB);
			const QColor color = sampleColor(colorImageA, match.pointA);
			colored.red = color.red();
			colored.green = color.green();
			colored.blue = color.blue();
			if (isBlack(colored))
			{
				continue;
			}
			points.push_back(colored);
		}
		catch (const std::exception&)
		{
			++failedCount;
		}
	}

	LOG_MESSAGE(tr("Triangulated %1 points, skipped %2 matches")
		.arg(points.size()).arg(failedCount), LOG_STANDARD);

	std::size_t outsideCylinderCount = 0;
	if (m_cylinder.isValid())
	{
		std::vector<ColoredPoint> filtered;
		filtered.reserve(points.size());
		for (const ColoredPoint& point : points)
		{
			if (m_cylinder.contains(point.point))
			{
				filtered.push_back(point);
			}
			else
			{
				++outsideCylinderCount;
			}
		}
		points.swap(filtered);
		LOG_MESSAGE(tr("Kept %1 points inside bounding cylinder, rejected %2")
			.arg(points.size()).arg(outsideCylinderCount), LOG_STANDARD);
	}

	QApplication::restoreOverrideCursor();
	updateExportButton();

	if (points.empty())
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("No points were triangulated from the matched photos."));
		return;
	}

	const QString xyzPath = QFileDialog::getSaveFileName(
		this, tr("Export XYZ"), QString(), tr("XYZ point cloud (*.xyz);;All files (*.*)"));
	if (xyzPath.isEmpty())
	{
		m_statusLabel->setText(tr("Processed %1 matches in %2 ms. XYZ export cancelled.")
			.arg(matches.size()).arg(processingMs));
		return;
	}

	try
	{
		exportXyzFile(xyzPath, points);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	m_statusLabel->setText(tr("Exported %1 points to %2. Processing time: %3 ms.")
		.arg(points.size()).arg(xyzPath).arg(processingMs));
	LOG_MESSAGE(tr("Exported %1 XYZ points to '%2'").arg(points.size()).arg(xyzPath), LOG_STANDARD);
	QMessageBox::information(this, tr("RoMa"),
		tr("Exported %1 points to:\n%2\nProcessing time: %3 ms\nSkipped matches: %4\nOutside cylinder: %5")
			.arg(points.size()).arg(xyzPath).arg(processingMs).arg(failedCount).arg(outsideCylinderCount));
}
