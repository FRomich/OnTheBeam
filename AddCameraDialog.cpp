#include "AddCameraDialog.h"
#include "ui_AddCameraDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSignalBlocker>

#include <algorithm>

AddCameraDialog::AddCameraDialog(
	const std::vector<camera_sdk::CameraDescriptor>& cameras,
	const std::vector<geometry::CameraCalibration>& calibrations,
	std::string selectedCameraId, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::AddCameraDialog>())
	, m_cameras(cameras)
	, m_calibrations(calibrations)
{
	ui->setupUi(this);
	fillCameraComboBoxes();

	connect(ui->leftCameraComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(ui->rightCameraComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(ui->leftCalibrationComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(ui->rightCalibrationComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	if (!selectedCameraId.empty())
	{
		m_editMode = true;
		setWindowTitle(tr("Edit camera assignment"));
		ui->leftGroupBox->setTitle(tr("Camera"));
		ui->rightGroupBox->hide();
		QPushButton* deleteButton = ui->buttonBox->addButton(
			tr("Delete"), QDialogButtonBox::DestructiveRole);
		connect(deleteButton, &QPushButton::clicked,
			this, [this]() { done(DeleteRequestedResult); });

		const int selectedIndex = ui->leftCameraComboBox->findData(
			QString::fromStdString(selectedCameraId));
		if (selectedIndex >= 0)
		{
			ui->leftCameraComboBox->setCurrentIndex(selectedIndex);
		}
	}
	else if (ui->rightCameraComboBox->count() > 1)
	{
		ui->rightCameraComboBox->setCurrentIndex(1);
	}

	updateAvailableCalibrations();
	adjustSize();
}

AddCameraDialog::~AddCameraDialog() = default;

std::string AddCameraDialog::selectedCameraId() const
{
	return ui->leftCameraComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedCalibrationId() const
{
	return ui->leftCalibrationComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedRightCameraId() const
{
	return ui->rightCameraComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedRightCalibrationId() const
{
	return ui->rightCalibrationComboBox->currentData().toString().toStdString();
}

QString AddCameraDialog::cameraDisplayName(const camera_sdk::CameraDescriptor& camera) const
{
	QString displayName = QString::fromStdString(camera.userDefinedName);
	if (!camera.ipAddress.empty())
	{
		if (!displayName.isEmpty())
		{
			displayName += QStringLiteral(" - ");
		}
		displayName += QString::fromStdString(camera.ipAddress);
	}
	if (displayName.isEmpty())
	{
		displayName = tr("(unnamed camera)");
	}
	return displayName;
}

void AddCameraDialog::fillCameraComboBoxes()
{
	ui->leftCameraComboBox->clear();
	ui->rightCameraComboBox->clear();
	for (const camera_sdk::CameraDescriptor& camera : m_cameras)
	{
		const QString displayName = cameraDisplayName(camera);
		const QString cameraId = QString::fromStdString(camera.id);
		ui->leftCameraComboBox->addItem(displayName, cameraId);
		ui->rightCameraComboBox->addItem(displayName, cameraId);
	}
}

void AddCameraDialog::fillCalibrationComboBox(QComboBox* comboBox, const QString& cameraId,
	const QString& excludedCalibrationId)
{
	const QString previousCalibrationId = comboBox->currentData().toString();
	const QSignalBlocker blocker(comboBox);
	comboBox->clear();

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		const QString calibrationId = QString::fromStdString(calibration.id());
		if (!excludedCalibrationId.isEmpty() && calibrationId == excludedCalibrationId)
		{
			continue;
		}

		const QString assignedCameraId = QString::fromStdString(calibration.cameraId());
		if (m_editMode || assignedCameraId.isEmpty() || assignedCameraId == cameraId)
		{
			const QString displayName = QStringLiteral("%1 (%2)")
				.arg(QString::fromStdString(calibration.name()), calibrationId);
			comboBox->addItem(displayName, calibrationId);
		}
	}

	int selectedIndex = comboBox->findData(previousCalibrationId);
	if (selectedIndex < 0)
	{
		const auto existingBinding = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&cameraId](const geometry::CameraCalibration& calibration)
			{
				return QString::fromStdString(calibration.cameraId()) == cameraId;
			});
		if (existingBinding != m_calibrations.end())
		{
			selectedIndex = comboBox->findData(QString::fromStdString(existingBinding->id()));
		}
	}
	if (selectedIndex < 0 && comboBox->count() > 0)
	{
		selectedIndex = 0;
	}
	comboBox->setCurrentIndex(selectedIndex);
}

void AddCameraDialog::updateAvailableCalibrations()
{
	const QString leftCameraId = ui->leftCameraComboBox->currentData().toString();
	const QString rightCameraId = ui->rightCameraComboBox->currentData().toString();
	const QString rightCalibrationId = ui->rightCalibrationComboBox->currentData().toString();

	fillCalibrationComboBox(ui->leftCalibrationComboBox, leftCameraId, rightCalibrationId);
	if (!m_editMode)
	{
		fillCalibrationComboBox(ui->rightCalibrationComboBox, rightCameraId,
			ui->leftCalibrationComboBox->currentData().toString());
		fillCalibrationComboBox(ui->leftCalibrationComboBox, leftCameraId,
			ui->rightCalibrationComboBox->currentData().toString());
	}

	if (ui->leftCameraComboBox->count() == 0)
	{
		ui->statusLabel->setText(tr("No cameras were found."));
	}
	else if (!m_editMode && (ui->leftCameraComboBox->count() < 2 || ui->rightCameraComboBox->count() < 2))
	{
		ui->statusLabel->setText(tr("Two cameras are required."));
	}
	else if (ui->leftCalibrationComboBox->count() == 0 ||
		(!m_editMode && ui->rightCalibrationComboBox->count() == 0))
	{
		ui->statusLabel->setText(tr("No camera calibrations are available. Calibrate a camera first."));
	}
	else if (!m_editMode && leftCameraId == rightCameraId)
	{
		ui->statusLabel->setText(tr("Left and right cameras must be different."));
	}
	else if (!m_editMode &&
		ui->leftCalibrationComboBox->currentData() == ui->rightCalibrationComboBox->currentData())
	{
		ui->statusLabel->setText(tr("Left and right calibrations must be different."));
	}
	else
	{
		ui->statusLabel->clear();
	}
	updateAcceptButton();
}

void AddCameraDialog::updateAcceptButton()
{
	QPushButton* acceptButton = ui->buttonBox->button(QDialogButtonBox::Ok);
	const bool leftReady = ui->leftCameraComboBox->currentIndex() >= 0 &&
		ui->leftCalibrationComboBox->currentIndex() >= 0;
	if (m_editMode)
	{
		acceptButton->setEnabled(leftReady);
		return;
	}

	const bool rightReady = ui->rightCameraComboBox->currentIndex() >= 0 &&
		ui->rightCalibrationComboBox->currentIndex() >= 0;
	const bool distinct = ui->leftCameraComboBox->currentData() != ui->rightCameraComboBox->currentData() &&
		ui->leftCalibrationComboBox->currentData() != ui->rightCalibrationComboBox->currentData();
	acceptButton->setEnabled(leftReady && rightReady && distinct &&
		ui->leftCameraComboBox->count() >= 2);
}
