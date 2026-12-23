#include "NeuroEngineConfigurationDialog.h"
#include "ui_NeuroEngineConfigurationDialog.h"

#include "EngineLayout.h"
#include "MessageLog.h"
#include "TensorRTModel.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

#include <cmath>
#include <exception>

NeuroEngineConfigurationDialog::NeuroEngineConfigurationDialog(TensorRTModel& model,
	RoMaSettings& romaSettings,
	bool allowModelReload,
	QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::neuroEngineConfigurationDialog>())
	, m_model(model)
	, m_romaSettings(romaSettings)
	, m_allowModelReload(allowModelReload)
	, m_process(new QProcess(this))
{
	ui->setupUi(this);

	restoreSavedSettings();
	ui->comboBox->setEnabled(m_allowModelReload);
	ui->progressBar->setRange(0, 0);
	ui->progressBar->setVisible(false);
	updateActionButtons();

	connect(ui->comboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, &NeuroEngineConfigurationDialog::onModelChanged);
	connect(ui->pushButton_3, &QPushButton::clicked,
		this, &NeuroEngineConfigurationDialog::buildEngine);
	connect(ui->pushButton_2, &QPushButton::clicked,
		this, &NeuroEngineConfigurationDialog::acceptSettings);
	connect(ui->pushButton, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_process, &QProcess::finished, this,
		[this](int exitCode, QProcess::ExitStatus exitStatus)
		{
			onProcessFinished(exitCode, static_cast<int>(exitStatus));
		});
	connect(m_process, &QProcess::readyReadStandardOutput, this, [this]()
		{
			m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardOutput());
		});
	connect(m_process, &QProcess::readyReadStandardError, this, [this]()
		{
			m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardError());
		});
}

NeuroEngineConfigurationDialog::~NeuroEngineConfigurationDialog()
{
	if (m_process->state() != QProcess::NotRunning)
	{
		m_process->kill();
		m_process->waitForFinished(3000);
	}
}

void NeuroEngineConfigurationDialog::closeEvent(QCloseEvent* event)
{
	if (m_process->state() != QProcess::NotRunning)
	{
		event->ignore();
		return;
	}
	QDialog::closeEvent(event);
}

void NeuroEngineConfigurationDialog::restoreSavedSettings()
{
	int index = 0;
	for (int itemIndex = 0; itemIndex < ui->comboBox->count(); ++itemIndex)
	{
		const QString itemMode = ui->comboBox->itemText(itemIndex).trimmed().toLower();
		if (itemMode == m_romaSettings.mode ||
			(m_romaSettings.mode == QLatin1String("precise") &&
				itemMode == QLatin1String("precase")))
		{
			index = itemIndex;
			break;
		}
	}

	const QSignalBlocker comboBlocker(ui->comboBox);
	ui->comboBox->setCurrentIndex(index);
	ui->spinBox->setValue(m_romaSettings.maxMatches);
	ui->doubleSpinBox->setValue(m_romaSettings.minOverlap);
}

QString NeuroEngineConfigurationDialog::selectedMode() const
{
	const QString mode = ui->comboBox->currentText().trimmed().toLower();
	if (mode == QLatin1String("precase"))
	{
		return QStringLiteral("precise");
	}
	return mode;
}

bool NeuroEngineConfigurationDialog::isSelectedModelAvailable() const
{
	const QString enginePath = EngineLayout::enginePath(selectedMode());
	return QFileInfo::exists(enginePath) && QFileInfo(enginePath).size() > 0;
}

RoMaSettings NeuroEngineConfigurationDialog::currentFormSettings() const
{
	RoMaSettings romaSettings;
	romaSettings.mode = selectedMode();
	romaSettings.maxMatches = ui->spinBox->value();
	romaSettings.minOverlap = static_cast<float>(
		std::round(ui->doubleSpinBox->value() * 100.0) / 100.0);
	return romaSettings;
}

void NeuroEngineConfigurationDialog::updateActionButtons()
{
	const bool building = m_process->state() != QProcess::NotRunning;
	const bool modelAvailable = isSelectedModelAvailable();
	ui->pushButton_3->setEnabled(!building && m_allowModelReload && !modelAvailable);
	ui->pushButton_2->setEnabled(!building && modelAvailable);
	ui->pushButton->setEnabled(!building);
}

void NeuroEngineConfigurationDialog::setBuilding(bool building)
{
	ui->comboBox->setEnabled(!building && m_allowModelReload);
	ui->spinBox->setEnabled(!building);
	ui->doubleSpinBox->setEnabled(!building);
	ui->progressBar->setVisible(building);
	updateActionButtons();
}

void NeuroEngineConfigurationDialog::onModelChanged(int)
{
	updateActionButtons();
}

bool NeuroEngineConfigurationDialog::loadModeEngine(const QString& mode)
{
	const QString enginePath = EngineLayout::enginePath(mode);
	if (!QFileInfo::exists(enginePath) || QFileInfo(enginePath).size() <= 0)
	{
		QMessageBox::warning(this, tr("Neuro engine configuration"),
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
		QMessageBox::critical(this, tr("Neuro engine configuration"),
			tr("Cannot load engine for mode %1.").arg(mode));
		return false;
	}

	LOG_MESSAGE(tr("Neuro engine mode set to %1").arg(mode), LOG_STANDARD);
	return true;
}

void NeuroEngineConfigurationDialog::acceptSettings()
{
	if (!isSelectedModelAvailable())
	{
		updateActionButtons();
		return;
	}

	const RoMaSettings requestedSettings = currentFormSettings();
	if (requestedSettings.mode != m_romaSettings.mode && !m_allowModelReload)
	{
		QMessageBox::information(this, tr("Neuro engine configuration"),
			tr("Stop camera capture before changing the model."));
		restoreSavedSettings();
		updateActionButtons();
		return;
	}

	const QString previousMode = m_romaSettings.mode;
	if (requestedSettings.mode != previousMode || !m_model.isLoaded())
	{
		if (!loadModeEngine(requestedSettings.mode))
		{
			if (!m_model.isLoaded())
			{
				loadModeEngine(previousMode);
			}
			restoreSavedSettings();
			updateActionButtons();
			return;
		}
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
		updateActionButtons();
		QMessageBox::critical(this, tr("Neuro engine configuration"),
			QString::fromUtf8(exception.what()));
		return;
	}

	m_romaSettings = requestedSettings;
	LOG_MESSAGE(tr("Saved neuro engine settings: mode %1, matches %2, minOverlap %3")
		.arg(m_romaSettings.mode)
		.arg(m_romaSettings.maxMatches)
		.arg(m_romaSettings.minOverlap, 0, 'f', 2), LOG_STANDARD);
	accept();
}

void NeuroEngineConfigurationDialog::buildEngine()
{
	if (m_process->state() != QProcess::NotRunning)
	{
		return;
	}
	if (!m_allowModelReload)
	{
		QMessageBox::information(this, tr("Neuro engine configuration"),
			tr("Stop camera capture before building an engine."));
		return;
	}

	const QString mode = selectedMode();
	const int size = EngineLayout::inputSize(mode);
	const QString onnxPath = EngineLayout::onnxPath(mode);
	const QString enginePath = EngineLayout::enginePath(mode);
	const QString trtexecPath = EngineLayout::trtexecPath();

	if (size <= 0)
	{
		QMessageBox::warning(this, tr("Neuro engine configuration"),
			tr("Failed: unknown mode."));
		return;
	}
	if (trtexecPath.isEmpty())
	{
		QMessageBox::warning(this, tr("Neuro engine configuration"),
			tr("Failed: trtexec.exe was not found."));
		return;
	}
	if (!QFileInfo::exists(onnxPath))
	{
		QMessageBox::warning(this, tr("Neuro engine configuration"),
			tr("Failed: ONNX file is missing for mode %1.").arg(mode));
		return;
	}
	if (isSelectedModelAvailable())
	{
		updateActionButtons();
		return;
	}

	const QFileInfo engineInfo(enginePath);
	if (!QDir().mkpath(engineInfo.absolutePath()))
	{
		QMessageBox::warning(this, tr("Neuro engine configuration"),
			tr("Failed: cannot create the engine output folder."));
		return;
	}

	m_enginePath = enginePath;
	m_processOutput.clear();

	const QString shape = QStringLiteral("1x3x%1x%1").arg(size);
	const QString workspace = (mode == QLatin1String("precise"))
		? QStringLiteral("workspace:8192M")
		: QStringLiteral("workspace:4096M");

	QStringList arguments;
	arguments << QStringLiteral("--onnx=%1").arg(QDir::toNativeSeparators(onnxPath));
	arguments << QStringLiteral("--saveEngine=%1").arg(QDir::toNativeSeparators(enginePath));
	arguments << QStringLiteral("--memPoolSize=%1").arg(workspace);
	arguments << QStringLiteral("--minShapes=img_A:%1,img_B:%1").arg(shape);
	arguments << QStringLiteral("--optShapes=img_A:%1,img_B:%1").arg(shape);
	arguments << QStringLiteral("--maxShapes=img_A:%1,img_B:%1").arg(shape);
	arguments << QStringLiteral("--shapes=img_A:%1,img_B:%1").arg(shape);

	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	QString pathValue = environment.value(QStringLiteral("PATH"));
	const QString trtexecDir = QFileInfo(trtexecPath).absolutePath();
	pathValue = QDir::toNativeSeparators(trtexecDir) + QLatin1Char(';') + pathValue;
	const QString cudaBin = EngineLayout::cudaBinDir();
	if (!cudaBin.isEmpty())
	{
		pathValue = QDir::toNativeSeparators(cudaBin) + QLatin1Char(';') + pathValue;
	}
	environment.insert(QStringLiteral("PATH"), pathValue);

	m_process->setProcessEnvironment(environment);
	m_process->setWorkingDirectory(trtexecDir);
	m_process->setProgram(trtexecPath);
	m_process->setArguments(arguments);
	m_process->setProcessChannelMode(QProcess::SeparateChannels);

	setBuilding(true);
	LOG_MESSAGE(tr("Building neuro engine for mode %1").arg(mode), LOG_STANDARD);

	m_process->start();
	if (!m_process->waitForStarted(5000))
	{
		setBuilding(false);
		QMessageBox::critical(this, tr("Neuro engine configuration"),
			tr("Failed: cannot start trtexec.exe."));
		LOG_MESSAGE(tr("Cannot start trtexec.exe"), LOG_ERROR);
	}
}

void NeuroEngineConfigurationDialog::onProcessFinished(int exitCode, int exitStatus)
{
	m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardOutput());
	m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardError());
	setBuilding(false);

	const bool crashed = exitStatus != static_cast<int>(QProcess::NormalExit);
	const bool engineReady = QFileInfo::exists(m_enginePath) && QFileInfo(m_enginePath).size() > 0;
	if (!crashed && exitCode == 0 && engineReady)
	{
		LOG_MESSAGE(tr("Neuro engine built: %1").arg(m_enginePath), LOG_STANDARD);
		return;
	}

	const QString reason = failureReason(exitCode);
	QMessageBox::critical(this, tr("Neuro engine configuration"),
		tr("Failed: %1").arg(reason));
	LOG_MESSAGE(tr("Neuro engine build failed: %1").arg(reason), LOG_ERROR);
}

QString NeuroEngineConfigurationDialog::failureReason(int exitCode) const
{
	if (m_process->error() == QProcess::FailedToStart)
	{
		return tr("cannot start trtexec.exe.");
	}
	if (m_process->exitStatus() != QProcess::NormalExit)
	{
		return tr("trtexec.exe crashed.");
	}

	const QString output = m_processOutput;
	if (output.contains(QStringLiteral("CUDA"), Qt::CaseInsensitive) &&
		(output.contains(QStringLiteral("not found"), Qt::CaseInsensitive) ||
			output.contains(QStringLiteral("error"), Qt::CaseInsensitive)))
	{
		return tr("CUDA/TensorRT error.");
	}
	if (output.contains(QStringLiteral("out of memory"), Qt::CaseInsensitive) ||
		output.contains(QStringLiteral("OutOfMemory"), Qt::CaseInsensitive))
	{
		return tr("GPU out of memory.");
	}
	if (!QFileInfo::exists(m_enginePath))
	{
		return tr("TensorRT did not write the engine file (exit code %1).").arg(exitCode);
	}
	return tr("TensorRT error (exit code %1).").arg(exitCode);
}
