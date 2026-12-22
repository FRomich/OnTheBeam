#include "RoMaDialog.h"
#include "ui_RoMaDialog.h"

#include "CameraImageLoader.h"
#include "EngineLayout.h"
#include "MessageLog.h"
#include "RoMaCloud.h"
#include "RoMaMatcher.h"
#include "RoMaProcessor.h"
#include "Settings.h"
#include "TensorRTModel.h"

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

#include <cmath>
#include <exception>
#include <vector>

RoMaDialog::RoMaDialog(TensorRTModel& model,
	RoMaSettings& romaSettings,
	const std::vector<geometry::CameraCalibration>& calibrations,
	const geometry::BoundingCylinder& cylinder,
	bool allowModelReload,
	QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::RoMaDialog>())
	, m_model(model)
	, m_romaSettings(romaSettings)
	, m_calibrations(calibrations)
	, m_cylinder(cylinder)
	, m_allowModelReload(allowModelReload)
{
	ui->setupUi(this);

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		const QString name = QString::fromStdString(calibration.name());
		ui->calibrationAComboBox->addItem(name);
		ui->calibrationBComboBox->addItem(name);
	}
	if (ui->calibrationBComboBox->count() > 1)
	{
		ui->calibrationBComboBox->setCurrentIndex(1);
	}

	restoreSavedSettings();
	ui->comboBox->setEnabled(m_allowModelReload);

	connect(ui->browseAButton, &QPushButton::clicked, this, &RoMaDialog::choosePhotoA);
	connect(ui->browseBButton, &QPushButton::clicked, this, &RoMaDialog::choosePhotoB);
	connect(ui->calibrationAComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateExportButton(); });
	connect(ui->calibrationBComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateExportButton(); });
	connect(ui->comboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, &RoMaDialog::applyMode);
	connect(ui->exportButton, &QPushButton::clicked, this, &RoMaDialog::exportXyz);
	connect(ui->saveButton, &QPushButton::clicked, this, &RoMaDialog::saveSettings);

	updateExportButton();
}

RoMaDialog::~RoMaDialog() = default;

void RoMaDialog::restoreSavedSettings()
{
	const int index = ui->comboBox->findText(m_romaSettings.mode);
	m_modeIndex = index >= 0 ? index : 0;
	const QSignalBlocker comboBlocker(ui->comboBox);
	ui->comboBox->setCurrentIndex(m_modeIndex);
	ui->spinBox->setValue(m_romaSettings.maxMatches);
	ui->minOverlapSpinBox->setValue(m_romaSettings.minOverlap);
}

RoMaSettings RoMaDialog::currentFormSettings() const
{
	RoMaSettings romaSettings;
	romaSettings.mode = ui->comboBox->currentText();
	romaSettings.maxMatches = ui->spinBox->value();
	romaSettings.minOverlap = static_cast<float>(
		std::round(ui->minOverlapSpinBox->value() * 100.0) / 100.0);
	return romaSettings;
}

bool RoMaDialog::formMatchesSavedSettings() const
{
	return currentFormSettings() == m_romaSettings;
}

int RoMaDialog::currentInputSize() const
{
	if (m_model.isLoaded() && m_model.inputSize() > 0)
	{
		return m_model.inputSize();
	}
	return EngineLayout::inputSize(m_romaSettings.mode);
}

bool RoMaDialog::loadModeEngine(const QString& mode)
{
	const QString enginePath = EngineLayout::enginePath(mode);
	if (!QFileInfo::exists(enginePath))
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("Engine for mode %1 is not built yet.").arg(mode));
		return false;
	}

	if (m_model.isLoaded() && m_model.inputSize() == EngineLayout::inputSize(mode))
	{
		return true;
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const bool loaded = m_model.load(enginePath.toStdString());
	QApplication::restoreOverrideCursor();
	if (!loaded)
	{
		QMessageBox::critical(this, tr("RoMa"),
			tr("Cannot load engine for mode %1.").arg(mode));
		return false;
	}

	LOG_MESSAGE(tr("RoMa mode set to %1").arg(mode), LOG_STANDARD);
	return true;
}

void RoMaDialog::applyMode(int index)
{
	if (!m_allowModelReload)
	{
		const QSignalBlocker blocker(ui->comboBox);
		ui->comboBox->setCurrentIndex(m_modeIndex);
		return;
	}

	const QString mode = ui->comboBox->itemText(index);
	const QString enginePath = EngineLayout::enginePath(mode);
	if (!QFileInfo::exists(enginePath))
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("Engine for mode %1 is not built yet.").arg(mode));
		const QSignalBlocker blocker(ui->comboBox);
		ui->comboBox->setCurrentIndex(m_modeIndex);
		return;
	}

	m_modeIndex = index;
}

void RoMaDialog::saveSettings()
{
	const RoMaSettings requestedSettings = currentFormSettings();
	if (requestedSettings.mode != m_romaSettings.mode && !m_allowModelReload)
	{
		QMessageBox::information(this, tr("RoMa"),
			tr("Stop camera capture before changing the RoMa mode."));
		restoreSavedSettings();
		return;
	}

	const QString previousMode = m_romaSettings.mode;
	if (requestedSettings.mode != previousMode && !loadModeEngine(requestedSettings.mode))
	{
		if (!m_model.isLoaded())
		{
			loadModeEngine(previousMode);
		}
		restoreSavedSettings();
		return;
	}

	try
	{
		const settings::Settings settings;
		settings.saveRoMaSettings(requestedSettings);
	}
	catch (const std::exception& exception)
	{
		if (requestedSettings.mode != previousMode)
		{
			loadModeEngine(previousMode);
		}
		restoreSavedSettings();
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	m_romaSettings = requestedSettings;
	restoreSavedSettings();
	LOG_MESSAGE(tr("Saved RoMa settings: mode %1, matches %2, minOverlap %3")
		.arg(m_romaSettings.mode)
		.arg(m_romaSettings.maxMatches)
		.arg(m_romaSettings.minOverlap, 0, 'f', 2), LOG_STANDARD);
}

void RoMaDialog::choosePhotoA()
{
	choosePhoto(ui->photoAPathLineEdit, m_imageA, tr("Select photo A"));
}

void RoMaDialog::choosePhotoB()
{
	choosePhoto(ui->photoBPathLineEdit, m_imageB, tr("Select photo B"));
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
		ui->calibrationAComboBox->currentIndex() >= 0 &&
		ui->calibrationBComboBox->currentIndex() >= 0;
	ui->exportButton->setEnabled(ready);
}

void RoMaDialog::exportXyz()
{
	if (!formMatchesSavedSettings())
	{
		QMessageBox::information(this, tr("RoMa"),
			tr("Save RoMa settings before exporting XYZ."));
		return;
	}

	if (!m_model.isLoaded())
	{
		QMessageBox::critical(this, tr("RoMa"), tr("RoMa model is not loaded."));
		return;
	}

	const int inputSize = currentInputSize();
	if (inputSize <= 0)
	{
		QMessageBox::critical(this, tr("RoMa"), tr("RoMa model input size is unknown."));
		return;
	}

	const int calibrationAIndex = ui->calibrationAComboBox->currentIndex();
	const int calibrationBIndex = ui->calibrationBComboBox->currentIndex();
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
	ui->exportButton->setEnabled(false);

	QElapsedTimer timer;
	timer.start();

	RoMaProcessor::ImageTensor tensorA;
	RoMaProcessor::ImageTensor tensorB;
	std::vector<std::vector<float>> outputs;
	std::vector<roma::Match2D> matches;

	try
	{
		if (!RoMaProcessor::prepare(m_imageA, tensorA, inputSize) ||
			!RoMaProcessor::prepare(m_imageB, tensorB, inputSize))
		{
			throw std::runtime_error("Cannot prepare photos for RoMa.");
		}

		if (!m_model.infer({tensorA.data, tensorB.data}, outputs) || outputs.size() < 2)
		{
			throw std::runtime_error("RoMa inference failed.");
		}

		RoMaMatcher::Options matchOptions;
		matchOptions.modelSize = inputSize;
		matchOptions.maxMatches = m_romaSettings.maxMatches;
		matchOptions.minOverlap = m_romaSettings.minOverlap;
		matches = RoMaMatcher::extract(
			outputs[0], outputs[1],
			tensorA.width, tensorA.height,
			tensorB.width, tensorB.height,
			matchOptions);
	}
	catch (const std::exception& exception)
	{
		QApplication::restoreOverrideCursor();
		updateExportButton();
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	const qint64 processingMs = timer.elapsed();
	ui->label->setText(tr("Processing time: %1 ms").arg(processingMs));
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
		ui->label->setText(tr("Processed %1 matches in %2 ms. XYZ export cancelled.")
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

	ui->label->setText(tr("Exported %1 points to %2. Processing time: %3 ms.")
		.arg(points.size()).arg(xyzPath).arg(processingMs));
	LOG_MESSAGE(tr("Exported %1 XYZ points to '%2'").arg(points.size()).arg(xyzPath), LOG_STANDARD);
	QMessageBox::information(this, tr("RoMa"),
		tr("Exported %1 points to:\n%2\nProcessing time: %3 ms\nSkipped matches: %4\nOutside cylinder: %5")
			.arg(points.size()).arg(xyzPath).arg(processingMs).arg(failedCount).arg(outsideCylinderCount));
}
