#include "EngineBuildDialog.h"
#include "ui_EngineBuildDialog.h"

#include "EngineLayout.h"
#include "MessageLog.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>

EngineBuildDialog::EngineBuildDialog(QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::EngineBuildDialog>())
	, m_process(new QProcess(this))
{
	ui->setupUi(this);

	connect(ui->buildButton, &QPushButton::clicked, this, &EngineBuildDialog::buildEngine);
	connect(ui->closeButton, &QPushButton::clicked, this, &QDialog::reject);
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

EngineBuildDialog::~EngineBuildDialog()
{
	if (m_process->state() != QProcess::NotRunning)
	{
		m_process->kill();
		m_process->waitForFinished(3000);
	}
}

void EngineBuildDialog::closeEvent(QCloseEvent* event)
{
	if (m_process->state() != QProcess::NotRunning)
	{
		event->ignore();
		return;
	}
	QDialog::closeEvent(event);
}

void EngineBuildDialog::setBuilding(bool building)
{
	ui->modeComboBox->setEnabled(!building);
	ui->buildButton->setEnabled(!building);
	ui->closeButton->setEnabled(!building);
}

void EngineBuildDialog::setStatus(const QString& text)
{
	ui->statusLabel->setText(text);
}

void EngineBuildDialog::buildEngine()
{
	if (m_process->state() != QProcess::NotRunning)
	{
		return;
	}

	const QString mode = ui->modeComboBox->currentText();
	const int size = EngineLayout::inputSize(mode);
	const QString onnxPath = EngineLayout::onnxPath(mode);
	const QString enginePath = EngineLayout::enginePath(mode);
	const QString trtexecPath = EngineLayout::trtexecPath();

	if (size <= 0)
	{
		setStatus(tr("Failed: unknown mode."));
		return;
	}
	if (trtexecPath.isEmpty())
	{
		setStatus(tr("Failed: trtexec.exe was not found."));
		return;
	}
	if (!QFileInfo::exists(onnxPath))
	{
		setStatus(tr("Failed: ONNX file is missing for mode %1.").arg(mode));
		return;
	}
	if (QFileInfo::exists(enginePath) && QFileInfo(enginePath).size() > 0)
	{
		setStatus(tr("Engine for mode %1 already exists.").arg(mode));
		return;
	}

	const QFileInfo engineInfo(enginePath);
	if (!QDir().mkpath(engineInfo.absolutePath()))
	{
		setStatus(tr("Failed: cannot create the engine output folder."));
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
	setStatus(tr("Building %1 engine...").arg(mode));
	LOG_MESSAGE(tr("Building RoMa engine for mode %1").arg(mode), LOG_STANDARD);

	m_process->start();
	if (!m_process->waitForStarted(5000))
	{
		setBuilding(false);
		setStatus(tr("Failed: cannot start trtexec.exe."));
		LOG_MESSAGE(tr("Cannot start trtexec.exe"), LOG_ERROR);
	}
}

void EngineBuildDialog::onProcessFinished(int exitCode, int exitStatus)
{
	m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardOutput());
	m_processOutput += QString::fromLocal8Bit(m_process->readAllStandardError());
	setBuilding(false);

	const bool crashed = exitStatus != static_cast<int>(QProcess::NormalExit);
	const bool engineReady = QFileInfo::exists(m_enginePath) && QFileInfo(m_enginePath).size() > 0;
	if (!crashed && exitCode == 0 && engineReady)
	{
		setStatus(tr("Success: engine saved."));
		LOG_MESSAGE(tr("RoMa engine built: %1").arg(m_enginePath), LOG_STANDARD);
		return;
	}

	const QString reason = failureReason(exitCode);
	setStatus(tr("Failed: %1").arg(reason));
	LOG_MESSAGE(tr("RoMa engine build failed: %1").arg(reason), LOG_ERROR);
}

QString EngineBuildDialog::failureReason(int exitCode) const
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
