#include "AddCameraDialog.h"
#include "ui_AddCameraDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSignalBlocker>

#include <algorithm>
#include <utility>

AddCameraDialog::AddCameraDialog(
	const std::vector<camera_sdk::CameraDescriptor>& cameras,
	const std::vector<geometry::CameraCalibration>& calibrations,
	std::string selectedCameraId, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::AddCameraDialog>())
	, m_cameras(cameras)
	, m_calibrations(calibrations)
	, m_selectedCameraId(std::move(selectedCameraId))
{
	ui->setupUi(this);
	fillCameraComboBox();

	connect(ui->cameraComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int)
		{
			updateAvailableCalibrations();
			fillMatchComboBox();
		});
	connect(ui->calibrationComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	if (!m_selectedCameraId.empty())
	{
		m_editMode = true;
		setWindowTitle(tr("Edit camera assignment"));
		QPushButton* deleteButton = ui->buttonBox->addButton(
			tr("Delete"), QDialogButtonBox::DestructiveRole);
		connect(deleteButton, &QPushButton::clicked,
			this, [this]() { done(DeleteRequestedResult); });

		const int selectedIndex = ui->cameraComboBox->findData(
			QString::fromStdString(m_selectedCameraId));
		if (selectedIndex >= 0)
		{
			ui->cameraComboBox->setCurrentIndex(selectedIndex);
		}
	}

	updateAvailableCalibrations();
	fillMatchComboBox();
	adjustSize();
}

AddCameraDialog::~AddCameraDialog() = default;

std::string AddCameraDialog::selectedCameraId() const
{
	return ui->cameraComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedCalibrationId() const
{
	return ui->calibrationComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedMatchCameraId() const
{
	return ui->matchComboBox->currentData().toString().toStdString();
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

QString AddCameraDialog::assignedCameraDisplayName(const geometry::CameraCalibration& calibration) const
{
	QString displayName = QString::fromStdString(calibration.cameraUserDefinedName());
	if (!calibration.cameraIpAddress().empty())
	{
		if (!displayName.isEmpty())
		{
			displayName += QStringLiteral(" - ");
		}
		displayName += QString::fromStdString(calibration.cameraIpAddress());
	}
	if (displayName.isEmpty())
	{
		displayName = QString::fromStdString(calibration.cameraId());
	}
	return displayName;
}

void AddCameraDialog::fillCameraComboBox()
{
	ui->cameraComboBox->clear();
	for (const camera_sdk::CameraDescriptor& camera : m_cameras)
	{
		ui->cameraComboBox->addItem(cameraDisplayName(camera), QString::fromStdString(camera.id));
	}
}

void AddCameraDialog::fillMatchComboBox()
{
	const bool firstFill = ui->matchComboBox->count() == 0;
	const QString previousMatchCameraId = ui->matchComboBox->currentData().toString();
	const QString currentCameraId = ui->cameraComboBox->currentData().toString();
	const QSignalBlocker blocker(ui->matchComboBox);
	ui->matchComboBox->clear();
	ui->matchComboBox->addItem(tr("(none)"), QString());

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		if (calibration.cameraId().empty())
		{
			continue;
		}

		const QString cameraId = QString::fromStdString(calibration.cameraId());
		if (cameraId == currentCameraId)
		{
			continue;
		}

		ui->matchComboBox->addItem(assignedCameraDisplayName(calibration), cameraId);
	}

	int selectedIndex = ui->matchComboBox->findData(previousMatchCameraId);
	if ((selectedIndex < 0 || firstFill) && m_editMode)
	{
		const auto existingBinding = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[this](const geometry::CameraCalibration& calibration)
			{
				return calibration.cameraId() == m_selectedCameraId;
			});
		if (existingBinding != m_calibrations.end())
		{
			selectedIndex = ui->matchComboBox->findData(
				QString::fromStdString(existingBinding->matchCameraId()));
		}
	}
	if (selectedIndex < 0)
	{
		selectedIndex = 0;
	}
	ui->matchComboBox->setCurrentIndex(selectedIndex);
}

void AddCameraDialog::fillCalibrationComboBox(QComboBox* comboBox, const QString& cameraId)
{
	const QString previousCalibrationId = comboBox->currentData().toString();
	const QSignalBlocker blocker(comboBox);
	comboBox->clear();

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		const QString assignedCameraId = QString::fromStdString(calibration.cameraId());
		if (m_editMode || assignedCameraId.isEmpty() || assignedCameraId == cameraId)
		{
			const QString calibrationId = QString::fromStdString(calibration.id());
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
	const QString cameraId = ui->cameraComboBox->currentData().toString();
	fillCalibrationComboBox(ui->calibrationComboBox, cameraId);

	if (ui->cameraComboBox->count() == 0)
	{
		ui->statusLabel->setText(tr("No cameras were found."));
	}
	else if (ui->calibrationComboBox->count() == 0)
	{
		ui->statusLabel->setText(tr("No camera calibrations are available. Calibrate a camera first."));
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
	const bool ready = ui->cameraComboBox->currentIndex() >= 0 &&
		ui->calibrationComboBox->currentIndex() >= 0;
	acceptButton->setEnabled(ready);
}
