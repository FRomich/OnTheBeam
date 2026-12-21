#include "RoMaDialog.h"

#include "CameraImageLoader.h"
#include "MessageLog.h"
#include "RoMaCloud.h"
#include "RoMaMatcher.h"
#include "RoMaProcessor.h"
#include "TensorRTModel.h"

#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <exception>
#include <vector>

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

	std::size_t failedCount = 0;
	std::size_t outsideCylinderCount = 0;
	const std::vector<roma::ColoredPoint> points = roma::buildCloud(
		calibrationA, calibrationB, matches, m_imageA, m_cylinder,
		&failedCount, &outsideCylinderCount);

	LOG_MESSAGE(tr("Triangulated %1 points, skipped %2 matches")
		.arg(points.size()).arg(failedCount), LOG_STANDARD);
	if (m_cylinder.isValid())
	{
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
		roma::saveXyz(xyzPath, points);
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
