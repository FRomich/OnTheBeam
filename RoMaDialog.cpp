#include "RoMaDialog.h"
#include "ui_RoMaDialog.h"

#include "CameraImageLoader.h"
#include "EngineLayout.h"
#include "MessageLog.h"
#include "RoMaCloud.h"
#include "RoMaMatcher.h"
#include "RoMaProcessor.h"
#include "TensorRTModel.h"

#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>

#include <exception>
#include <vector>

RoMaDialog::RoMaDialog(TensorRTModel& model,
	const std::vector<geometry::CameraCalibration>& calibrations,
	const geometry::BoundingCylinder& cylinder,
	bool allowModelReload,
	QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::RoMaDialog>())
	, m_model(model)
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

	selectModeForLoadedModel();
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
	connect(ui->closeButton, &QPushButton::clicked, this, &QDialog::reject);

	updateExportButton();
}

RoMaDialog::~RoMaDialog() = default;

void RoMaDialog::selectModeForLoadedModel()
{
	const QString loadedMode = EngineLayout::modeForSize(m_model.inputSize());
	const int index = loadedMode.isEmpty() ? 0 : ui->comboBox->findText(loadedMode);
	m_modeIndex = index >= 0 ? index : 0;
	const QSignalBlocker blocker(ui->comboBox);
	ui->comboBox->setCurrentIndex(m_modeIndex);
}

int RoMaDialog::currentInputSize() const
{
	if (m_model.isLoaded() && m_model.inputSize() > 0)
	{
		return m_model.inputSize();
	}
	return EngineLayout::inputSize(ui->comboBox->currentText());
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

	if (m_model.isLoaded() && m_model.inputSize() == EngineLayout::inputSize(mode))
	{
		m_modeIndex = index;
		return;
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const bool loaded = m_model.load(enginePath.toStdString());
	QApplication::restoreOverrideCursor();
	if (!loaded)
	{
		QMessageBox::critical(this, tr("RoMa"),
			tr("Cannot load engine for mode %1.").arg(mode));
		const QSignalBlocker blocker(ui->comboBox);
		ui->comboBox->setCurrentIndex(m_modeIndex);
		selectModeForLoadedModel();
		return;
	}

	m_modeIndex = index;
	LOG_MESSAGE(tr("RoMa mode set to %1").arg(mode), LOG_STANDARD);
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
