#include "MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QMessageBox>
#include <QStyleFactory>
#include <QSurfaceFormat>

#include <NvInfer.h>
#include <cuda_runtime_api.h>

#include <memory>
#include <vector>

namespace
{
	class TrtLogger final : public nvinfer1::ILogger
	{
	public:
		void log(Severity severity, char const* msg) noexcept override
		{
			if (severity <= Severity::kWARNING)
			{
				qWarning("[TensorRT] %s", msg);
			}
		}
	};

	QString dimsToString(nvinfer1::Dims const& dims)
	{
		QStringList parts;
		for (int i = 0; i < dims.nbDims; ++i)
		{
			parts << QString::number(dims.d[i]);
		}
		return QStringLiteral("[%1]").arg(parts.join(QLatin1Char('x')));
	}

	QString testRomaEngine()
	{
		QStringList lines;
		lines << QStringLiteral("TensorRT %1.%2.%3")
			.arg(NV_TENSORRT_MAJOR)
			.arg(NV_TENSORRT_MINOR)
			.arg(NV_TENSORRT_PATCH);

		int deviceCount = 0;
		cudaError_t cudaStatus = cudaGetDeviceCount(&deviceCount);
		if (cudaStatus != cudaSuccess || deviceCount <= 0)
		{
			return QStringLiteral("CUDA недоступна: %1")
				.arg(QString::fromLatin1(cudaGetErrorString(cudaStatus)));
		}

		cudaDeviceProp props{};
		cudaGetDeviceProperties(&props, 0);
		lines << QStringLiteral("CUDA: %1, GPU: %2")
			.arg(CUDART_VERSION)
			.arg(QString::fromLatin1(props.name));

		QString const enginePath =
			QStringLiteral("D:/geom/CameraGeometryWidgets/onnx/romav2_fast_ref.engine");

		QFile file(enginePath);
		if (!file.open(QIODevice::ReadOnly))
		{
			return lines.join(QLatin1Char('\n'))
				+ QStringLiteral("\nНе открыть engine:\n") + enginePath;
		}

		QByteArray blob = file.readAll();
		file.close();
		if (blob.isEmpty())
		{
			return lines.join(QLatin1Char('\n'))
				+ QStringLiteral("\nEngine пустой:\n") + enginePath;
		}

		lines << QStringLiteral("Engine: %1 (%2 MB)")
			.arg(enginePath)
			.arg(blob.size() / (1024.0 * 1024.0), 0, 'f', 1);

		TrtLogger logger;
		std::unique_ptr<nvinfer1::IRuntime> runtime{ nvinfer1::createInferRuntime(logger) };
		if (!runtime)
		{
			return lines.join(QLatin1Char('\n'))
				+ QStringLiteral("\ncreateInferRuntime failed");
		}

		std::unique_ptr<nvinfer1::ICudaEngine> engine{
			runtime->deserializeCudaEngine(blob.constData(), static_cast<std::size_t>(blob.size())) };
		if (!engine)
		{
			return lines.join(QLatin1Char('\n'))
				+ QStringLiteral("\ndeserializeCudaEngine failed");
		}

		std::unique_ptr<nvinfer1::IExecutionContext> context{ engine->createExecutionContext() };
		if (!context)
		{
			return lines.join(QLatin1Char('\n'))
				+ QStringLiteral("\ncreateExecutionContext failed");
		}

		lines << QStringLiteral("Engine подключен, IO tensors: %1")
			.arg(engine->getNbIOTensors());

		for (int i = 0; i < engine->getNbIOTensors(); ++i)
		{
			char const* name = engine->getIOTensorName(i);
			auto const mode = engine->getTensorIOMode(name);
			char const* io = (mode == nvinfer1::TensorIOMode::kINPUT) ? "in "
				: (mode == nvinfer1::TensorIOMode::kOUTPUT) ? "out"
				: "   ";
			lines << QStringLiteral("  %1 %2 %3")
				.arg(QString::fromLatin1(io),
					QString::fromLatin1(name),
					dimsToString(engine->getTensorShape(name)));
		}

		return lines.join(QLatin1Char('\n'));
	}
}

int main(int argc, char* argv[])
{
	QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

#ifdef Q_OS_LINUX
	qputenv("QT_SCALE_FACTOR", "0.9");
#endif

	QSurfaceFormat format;
	format.setRenderableType(QSurfaceFormat::OpenGL);
	format.setVersion(3, 3);
	format.setProfile(QSurfaceFormat::CoreProfile);
	format.setDepthBufferSize(24);
	format.setSamples(4);
	QSurfaceFormat::setDefaultFormat(format);

	QApplication application(argc, argv);
	QCoreApplication::setOrganizationName("Sitech");
	QCoreApplication::setApplicationName("CameraCalibration");
	application.setStyle(QStyleFactory::create("Fusion"));

	QMessageBox::information(nullptr, QStringLiteral("RoMa TensorRT"), testRomaEngine());

	MainWindow window;
	window.showMaximized();
	return application.exec();
}