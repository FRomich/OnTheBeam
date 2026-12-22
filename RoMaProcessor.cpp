#include "RoMaProcessor.h"

bool RoMaProcessor::prepare(const QImage& image, ImageTensor& output, int inputSize)
{
	output = {};

	if (image.isNull() || image.width() <= 0 || image.height() <= 0 || inputSize <= 0)
	{
		return false;
	}

	const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
	if (rgb.isNull())
	{
		return false;
	}

	const QImage resized = rgb.scaled(
		inputSize,
		inputSize,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
	if (resized.isNull())
	{
		return false;
	}

	const int plane = inputSize * inputSize;
	output.data.resize(static_cast<size_t>(3 * plane));
	output.width = image.width();
	output.height = image.height();

	for (int y = 0; y < inputSize; ++y)
	{
		const uchar* row = resized.constScanLine(y);
		for (int x = 0; x < inputSize; ++x)
		{
			const int pixel = y * inputSize + x;
			output.data[static_cast<size_t>(pixel)] =
				static_cast<float>(row[3 * x + 0]) / 255.0f;
			output.data[static_cast<size_t>(plane + pixel)] =
				static_cast<float>(row[3 * x + 1]) / 255.0f;
			output.data[static_cast<size_t>(2 * plane + pixel)] =
				static_cast<float>(row[3 * x + 2]) / 255.0f;
		}
	}

	return true;
}
