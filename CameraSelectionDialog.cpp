#include "CameraSelectionDialog.h"
#include "MessageLog.h"
#include "ui_CameraSelectionDialog.h"

#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QAbstractItemView>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <iterator>
#include <memory>
#include <utility>

CameraSelectionDialog::CameraSelectionDialog(
	std::vector<geometry::CameraCalibration> cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::CameraSelectionDialog>())
	, m_cameraCalibrations(std::move(cameraCalibrations))
{
	ui->setupUi(this);
	setWindowTitle(tr("Select base camera calibration"));

	auto* table = ui->cameraTableWidget;
	table->setColumnCount(3);
	table->setHorizontalHeaderLabels({tr("UID"), tr("Name"), tr("Date/time")});
	table->setRowCount(static_cast<int>(m_cameraCalibrations.size()));
	table->setSelectionBehavior(QAbstractItemView::SelectRows);
	table->setSelectionMode(QAbstractItemView::SingleSelection);
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table->horizontalHeader()->setStretchLastSection(true);
	table->verticalHeader()->setVisible(false);
	ui->okButton->setEnabled(!m_cameraCalibrations.empty());
	ui->exportButton->setEnabled(!m_cameraCalibrations.empty());
	ui->deleteButton->setEnabled(!m_cameraCalibrations.empty());

	for (std::size_t index = 0; index < m_cameraCalibrations.size(); ++index)
	{
		addCalibrationToTable(index);
	}

	connect(ui->okButton, &QPushButton::clicked, this, &QDialog::accept);
	connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
	connect(ui->importButton, &QPushButton::clicked,
		this, &CameraSelectionDialog::importCalibration);
	connect(ui->deleteButton, &QPushButton::clicked,
		this, &CameraSelectionDialog::deleteSelectedCalibration);
	connect(ui->exportButton, &QPushButton::clicked,
		this, &CameraSelectionDialog::exportSelectedCalibration);
	connect(table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { accept(); });
	connect(table, &QTableWidget::currentCellChanged, this,
		[this](int row, int, int, int)
		{
			updateSelectedCameraDetails(row);
			const bool hasSelection = selectedCameraIndex().has_value();
			ui->exportButton->setEnabled(hasSelection);
			ui->deleteButton->setEnabled(hasSelection);
		});
	if (m_cameraCalibrations.empty())
	{
		updateSelectedCameraDetails(-1);
	}
	else
	{
		table->setCurrentCell(0, 0);
		updateSelectedCameraDetails(0);
	}
}

CameraSelectionDialog::~CameraSelectionDialog() = default;

std::optional<std::size_t> CameraSelectionDialog::choose(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent,
	const QString& emptySelectionMessage)
{
	const std::vector<geometry::CameraCalibration> originalCalibrations = cameraCalibrations;
	CameraSelectionDialog selectionDialog(cameraCalibrations, parent);
	const int dialogResult = selectionDialog.exec();
	if (selectionDialog.calibrations() != originalCalibrations)
	{
		cameraCalibrations = selectionDialog.calibrations();
	}
	if (dialogResult != QDialog::Accepted)
	{
		return std::nullopt;
	}

	const std::optional<std::size_t> selectedIndex = selectionDialog.selectedCameraIndex();
	if (!selectedIndex || *selectedIndex >= cameraCalibrations.size())
	{
		QMessageBox::warning(parent, QObject::tr("Select camera calibration"), emptySelectionMessage);
		return std::nullopt;
	}
	return selectedIndex;
}

const std::vector<geometry::CameraCalibration>& CameraSelectionDialog::calibrations() const noexcept
{
	return m_cameraCalibrations;
}

std::optional<std::size_t> CameraSelectionDialog::selectedCameraIndex() const
{
	const int row = ui->cameraTableWidget->currentRow();
	if (row < 0)
	{
		return std::nullopt;
	}

	const QTableWidgetItem* item = ui->cameraTableWidget->item(row, 0);
	if (item == nullptr)
	{
		return std::nullopt;
	}

	const QString selectedId = item->data(Qt::UserRole).toString();
	if (selectedId.isEmpty())
	{
		return std::nullopt;
	}

	const auto calibration = std::find_if(m_cameraCalibrations.begin(), m_cameraCalibrations.end(),
		[&selectedId](const geometry::CameraCalibration& candidate)
		{
			return QString::fromStdString(candidate.id()) == selectedId;
		});
	if (calibration == m_cameraCalibrations.end())
	{
		return std::nullopt;
	}
	return static_cast<std::size_t>(std::distance(m_cameraCalibrations.begin(), calibration));
}

void CameraSelectionDialog::addCalibrationToTable(std::size_t index)
{
	const geometry::CameraCalibration& calibration = m_cameraCalibrations.at(index);
	const int row = static_cast<int>(index);
	auto* idItem = new QTableWidgetItem(QString::fromStdString(calibration.id()));
	idItem->setData(Qt::UserRole, QString::fromStdString(calibration.id()));
	ui->cameraTableWidget->setItem(row, 0, idItem);
	ui->cameraTableWidget->setItem(row, 1,
		new QTableWidgetItem(QString::fromStdString(calibration.name())));

	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	const QDateTime formattedDateTime = QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime);
	auto* dateItem = new QTableWidgetItem(
		formattedDateTime.toString(QStringLiteral("dd-MM-yyyy HH:mm:ss")));
	ui->cameraTableWidget->setItem(row, 2, dateItem);
}

void CameraSelectionDialog::deleteSelectedCalibration()
{
	const std::optional<std::size_t> selectedIndex = selectedCameraIndex();
	if (!selectedIndex)
	{
		return;
	}

	const QString calibrationName = QString::fromStdString(m_cameraCalibrations[*selectedIndex].name());
	if (QMessageBox::question(this, tr("Delete camera calibration"),
		tr("Delete camera calibration '%1'?").arg(calibrationName),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
	{
		return;
	}

	const int selectedRow = ui->cameraTableWidget->currentRow();
	{
		QSignalBlocker signalBlocker(ui->cameraTableWidget);
		m_cameraCalibrations.erase(m_cameraCalibrations.begin() + *selectedIndex);
		ui->cameraTableWidget->removeRow(selectedRow);
	}
	LOG_MESSAGE(tr("Removed camera calibration '%1' from the list").arg(calibrationName), LOG_STANDARD);

	if (m_cameraCalibrations.empty())
	{
		ui->cameraTableWidget->setCurrentCell(-1, -1);
		updateSelectedCameraDetails(-1);
		ui->okButton->setEnabled(false);
		ui->exportButton->setEnabled(false);
		ui->deleteButton->setEnabled(false);
		return;
	}

	const int nextRow = std::min(selectedRow, ui->cameraTableWidget->rowCount() - 1);
	ui->cameraTableWidget->setCurrentCell(nextRow, 0);
	updateSelectedCameraDetails(nextRow);
	ui->okButton->setEnabled(true);
	ui->exportButton->setEnabled(true);
	ui->deleteButton->setEnabled(true);
}

void CameraSelectionDialog::importCalibration()
{
	const QString fileName = QFileDialog::getOpenFileName(this, tr("Import camera calibration"),
		QString(), tr("Camera calibration XML (*.xml);;All files (*)"));
	if (fileName.isEmpty())
	{
		return;
	}

	try
	{
		geometry::CameraCalibration calibration = geometry::CameraCalibration::loadXml(fileName);
		const auto existingCalibration = std::find_if(m_cameraCalibrations.begin(), m_cameraCalibrations.end(),
			[&calibration](const geometry::CameraCalibration& candidate)
			{
				return candidate.hasSameId(calibration);
			});

		std::size_t index = 0;
		if (existingCalibration != m_cameraCalibrations.end())
		{
			const QString id = QString::fromStdString(calibration.id());
			if (QMessageBox::question(this, tr("Import camera calibration"),
				tr("A camera calibration with UID '%1' already exists. Replace it?").arg(id),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
			{
				return;
			}
			index = static_cast<std::size_t>(std::distance(m_cameraCalibrations.begin(), existingCalibration));
			m_cameraCalibrations[index] = std::move(calibration);
		}
		else
		{
			index = m_cameraCalibrations.size();
			m_cameraCalibrations.push_back(std::move(calibration));
			ui->cameraTableWidget->insertRow(static_cast<int>(index));
		}

		addCalibrationToTable(index);
		LOG_MESSAGE(tr("Imported camera calibration '%1'")
			.arg(QString::fromStdString(m_cameraCalibrations[index].name())), LOG_STANDARD);
		ui->cameraTableWidget->setCurrentCell(static_cast<int>(index), 0);
		updateSelectedCameraDetails(static_cast<int>(index));
		ui->okButton->setEnabled(true);
		ui->exportButton->setEnabled(true);
		ui->deleteButton->setEnabled(true);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("Import camera calibration"), QString::fromUtf8(exception.what()));
	}
}

void CameraSelectionDialog::exportSelectedCalibration()
{
	const std::optional<std::size_t> selectedIndex = selectedCameraIndex();
	if (!selectedIndex)
	{
		QMessageBox::warning(this, tr("Export camera calibration"),
			tr("Select a camera calibration to export."));
		return;
	}

	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	QString safeName = QString::fromStdString(calibration.name());
	for (qsizetype index = 0; index < safeName.size(); ++index)
	{
		const QChar character = safeName.at(index);
		if (QStringLiteral("<>:\"/\\|?*").contains(character) ||
			character.category() == QChar::Other_Control)
		{
			safeName[index] = QLatin1Char('_');
		}
	}
	while (safeName.endsWith(QLatin1Char('.')) || safeName.endsWith(QLatin1Char(' ')))
	{
		safeName.chop(1);
	}
	if (safeName.isEmpty())
	{
		safeName = QStringLiteral("camera");
	}

	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime);
	QString safeId = QString::fromStdString(calibration.id());
	for (qsizetype index = 0; index < safeId.size(); ++index)
	{
		const QChar character = safeId.at(index);
		if (QStringLiteral("<>:\"/\\|?*").contains(character) ||
			character.category() == QChar::Other_Control)
		{
			safeId[index] = QLatin1Char('_');
		}
	}
	while (safeId.endsWith(QLatin1Char('.')) || safeId.endsWith(QLatin1Char(' ')))
	{
		safeId.chop(1);
	}
	if (safeId.isEmpty())
	{
		safeId = QStringLiteral("unknown-id");
	}

	const QString defaultFileName = safeName + QLatin1Char('_') + safeId + QLatin1Char('_') +
		dateTime.toString(QStringLiteral("yyyyMMdd_HHmmss")) + QStringLiteral(".xml");
	QString fileName = QFileDialog::getSaveFileName(this, tr("Export camera calibration"),
		defaultFileName, tr("Camera calibration XML (*.xml)"));
	if (fileName.isEmpty())
	{
		return;
	}
	if (QFileInfo(fileName).suffix().isEmpty())
	{
		fileName += QStringLiteral(".xml");
	}

	try
	{
		calibration.saveXml(fileName);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("Export camera calibration"), QString::fromUtf8(exception.what()));
		return;
	}
	LOG_MESSAGE(tr("Exported camera calibration '%1' to %2")
		.arg(QString::fromStdString(calibration.name()), fileName), LOG_STANDARD);
	QMessageBox::information(this, tr("Export camera calibration"),
		tr("Camera calibration exported to:\n%1").arg(fileName));
}

void CameraSelectionDialog::updateSelectedCameraDetails(int row)
{
	const std::array<QLabel*, 4> intrinsicsLabels{
		ui->fxLabel, ui->fyLabel, ui->cxLabel, ui->cyLabel};
	const std::array<QLabel*, 5> distortionLabels{
		ui->k1Label, ui->k2Label, ui->k3Label, ui->p1Label, ui->p2Label};
	const std::array<QLabel*, 6> resolutionLabels{
		ui->widthMaxLabel, ui->heightMaxLabel, ui->offsetXLabel,
		ui->offsetYLabel, ui->widthLabel, ui->heightLabel};
	const std::array<QLabel*, 12> poseLabels{
		ui->pose00Label, ui->pose01Label, ui->pose02Label, ui->pose03Label,
		ui->pose10Label, ui->pose11Label, ui->pose12Label, ui->pose13Label,
		ui->pose20Label, ui->pose21Label, ui->pose22Label, ui->pose23Label};

	const QTableWidgetItem* item = row >= 0 ? ui->cameraTableWidget->item(row, 0) : nullptr;
	const QString selectedId = item ? item->data(Qt::UserRole).toString() : QString();
	const auto selectedCalibration = std::find_if(m_cameraCalibrations.begin(), m_cameraCalibrations.end(),
		[&selectedId](const geometry::CameraCalibration& candidate)
		{
			return !selectedId.isEmpty() && QString::fromStdString(candidate.id()) == selectedId;
		});
	if (selectedCalibration == m_cameraCalibrations.end())
	{
		for (QLabel* label : intrinsicsLabels)
		{
			label->setText(QStringLiteral("-"));
		}
		for (QLabel* label : distortionLabels)
		{
			label->setText(QStringLiteral("-"));
		}
		for (QLabel* label : resolutionLabels)
		{
			label->setText(QStringLiteral("-"));
		}
		for (QLabel* label : poseLabels)
		{
			label->setText(QStringLiteral("-"));
		}
		return;
	}

	const geometry::CameraCalibration& calibration = *selectedCalibration;
	const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
	const std::array<double, 4> intrinsicsValues{
		intrinsics.fx(), intrinsics.fy(), intrinsics.cx(), intrinsics.cy()};
	for (std::size_t index = 0; index < intrinsicsValues.size(); ++index)
	{
		intrinsicsLabels[index]->setText(QString::number(intrinsicsValues[index], 'f', 6));
	}

	const std::array<double, 5> distortionValues{
		intrinsics.k1(), intrinsics.k2(), intrinsics.k3(), intrinsics.p1(), intrinsics.p2()};
	for (std::size_t index = 0; index < distortionValues.size(); ++index)
	{
		distortionLabels[index]->setText(QString::number(distortionValues[index], 'f', 6));
	}

	const geometry::CameraResolution& resolution = calibration.resolution();
	const std::array<int, 6> resolutionValues{
		resolution.widthMax(), resolution.heightMax(), resolution.offsetX(),
		resolution.offsetY(), resolution.width(), resolution.height()};
	for (std::size_t index = 0; index < resolutionValues.size(); ++index)
	{
		resolutionLabels[index]->setText(QString::number(resolutionValues[index], 'g', 10));
	}

	const auto& pose = calibration.pose().cameraToWorld().matrix();
	for (int rowIndex = 0; rowIndex < 3; ++rowIndex)
	{
		for (int columnIndex = 0; columnIndex < 4; ++columnIndex)
		{
			poseLabels[static_cast<std::size_t>(rowIndex * 4 + columnIndex)]->setText(
				QString::number(pose(rowIndex, columnIndex), 'f', 4));
		}
	}
}
