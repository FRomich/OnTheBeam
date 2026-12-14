#include "AddCameraDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

AddCameraDialog::AddCameraDialog(
	const std::vector<camera_sdk::CameraDescriptor>& cameras,
	const std::vector<geometry::CameraCalibration>& calibrations,
	std::string selectedCameraId, QWidget* parent)
	: QDialog(parent)
	, m_cameras(cameras)
	, m_calibrations(calibrations)
{
	setWindowTitle(tr("Add camera"));

	auto* layout = new QVBoxLayout(this);
	auto* formLayout = new QFormLayout;
	m_cameraComboBox = new QComboBox(this);
	m_calibrationComboBox = new QComboBox(this);
	m_statusLabel = new QLabel(this);
	m_statusLabel->setWordWrap(true);

	for (const camera_sdk::CameraDescriptor& camera : m_cameras)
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
		m_cameraComboBox->addItem(displayName, QString::fromStdString(camera.id));
	}

	formLayout->addRow(tr("Camera:"), m_cameraComboBox);
	formLayout->addRow(tr("Calibration:"), m_calibrationComboBox);
	layout->addLayout(formLayout);
	layout->addWidget(m_statusLabel);

	m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	layout->addWidget(m_buttonBox);
	connect(m_cameraComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAvailableCalibrations(); });
	connect(m_calibrationComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int) { updateAcceptButton(); });
	connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	if (!selectedCameraId.empty())
	{
		m_editMode = true;
		setWindowTitle(tr("Edit camera assignment"));
		QPushButton* deleteButton = m_buttonBox->addButton(
			tr("Delete"), QDialogButtonBox::DestructiveRole);
		connect(deleteButton, &QPushButton::clicked,
			this, [this]() { done(DeleteRequestedResult); });

		const int selectedIndex = m_cameraComboBox->findData(QString::fromStdString(selectedCameraId));
		if (selectedIndex >= 0)
		{
			m_cameraComboBox->setCurrentIndex(selectedIndex);
		}
	}
	updateAvailableCalibrations();
	adjustSize();
}

std::string AddCameraDialog::selectedCameraId() const
{
	return m_cameraComboBox->currentData().toString().toStdString();
}

std::string AddCameraDialog::selectedCalibrationId() const
{
	return m_calibrationComboBox->currentData().toString().toStdString();
}

void AddCameraDialog::updateAvailableCalibrations()
{
	const QString cameraId = m_cameraComboBox->currentData().toString();
	const QString previousCalibrationId = m_calibrationComboBox->currentData().toString();
	m_calibrationComboBox->clear();

	for (const geometry::CameraCalibration& calibration : m_calibrations)
	{
		const QString assignedCameraId = QString::fromStdString(calibration.cameraId());
		if (m_editMode || assignedCameraId.isEmpty() || assignedCameraId == cameraId)
		{
			const QString displayName = QStringLiteral("%1 (%2)")
				.arg(QString::fromStdString(calibration.name()),
					QString::fromStdString(calibration.id()));
			m_calibrationComboBox->addItem(displayName, QString::fromStdString(calibration.id()));
		}
	}

	int selectedIndex = m_calibrationComboBox->findData(previousCalibrationId);
	if (selectedIndex < 0)
	{
		const auto existingBinding = std::find_if(m_calibrations.begin(), m_calibrations.end(),
			[&cameraId](const geometry::CameraCalibration& calibration)
			{
				return QString::fromStdString(calibration.cameraId()) == cameraId;
			});
		if (existingBinding != m_calibrations.end())
		{
			selectedIndex = m_calibrationComboBox->findData(QString::fromStdString(existingBinding->id()));
		}
	}
	if (selectedIndex < 0 && m_calibrationComboBox->count() > 0)
	{
		selectedIndex = 0;
	}
	m_calibrationComboBox->setCurrentIndex(selectedIndex);

	if (m_cameraComboBox->count() == 0)
	{
		m_statusLabel->setText(tr("No cameras were found."));
	}
	else if (m_calibrationComboBox->count() == 0)
	{
		m_statusLabel->setText(tr("No camera calibrations are available. Calibrate a camera first."));
	}
	else
	{
		m_statusLabel->clear();
	}
	updateAcceptButton();
}

void AddCameraDialog::updateAcceptButton()
{
	QPushButton* acceptButton = m_buttonBox->button(QDialogButtonBox::Ok);
	acceptButton->setEnabled(m_cameraComboBox->currentIndex() >= 0 &&
		m_calibrationComboBox->currentIndex() >= 0);
}
