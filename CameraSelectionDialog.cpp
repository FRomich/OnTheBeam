#include "CameraSelectionDialog.h"
#include "ui_CameraSelectionDialog.h"

#include <QDate>
#include <QDateTime>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>

#include <chrono>

CameraSelectionDialog::CameraSelectionDialog(
	const std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::CameraSelectionDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
	setWindowTitle(tr("Select base camera calibration"));

	auto* table = ui->cameraTableWidget;
	table->setColumnCount(2);
	table->setHorizontalHeaderLabels({tr("Name"), tr("Date/time")});
	table->setRowCount(static_cast<int>(m_cameraCalibrations.size()));
	table->setSelectionBehavior(QAbstractItemView::SelectRows);
	table->setSelectionMode(QAbstractItemView::SingleSelection);
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table->horizontalHeader()->setStretchLastSection(true);
	table->verticalHeader()->setVisible(false);
	ui->okButton->setEnabled(!m_cameraCalibrations.empty());
	ui->exportButton->setEnabled(!m_cameraCalibrations.empty());
	ui->deleteButton->setEnabled(!m_cameraCalibrations.empty());
	if (!m_cameraCalibrations.empty())
	{
		table->selectRow(0);
	}

	for (std::size_t index = 0; index < m_cameraCalibrations.size(); ++index)
	{
		const auto& calibration = m_cameraCalibrations[index];
		auto* nameItem = new QTableWidgetItem(QString::fromStdString(calibration.name()));
		nameItem->setData(Qt::UserRole, static_cast<qulonglong>(index));
		table->setItem(static_cast<int>(index), 0, nameItem);
		const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
			calibration.calibrationDateTime().time_since_epoch()).count();
		const QDateTime formattedDateTime = QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime);
		auto* dateItem = new QTableWidgetItem(
			formattedDateTime.toString(QStringLiteral("dd-MM-yyyy HH:mm:ss")));
		table->setItem(static_cast<int>(index), 1, dateItem);
	}

	connect(ui->okButton, &QPushButton::clicked, this, &QDialog::accept);
	connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
	connect(table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { accept(); });
}

CameraSelectionDialog::~CameraSelectionDialog()
{
	delete ui;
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

	bool indexOk = false;
	const qulonglong index = item->data(Qt::UserRole).toULongLong(&indexOk);
	if (!indexOk || index >= m_cameraCalibrations.size())
	{
		return std::nullopt;
	}
	return static_cast<std::size_t>(index);
}
