#pragma once

#include <QImage>

#include <vector>

class RoMaProcessor
{
public:
	struct ImageTensor
	{
		std::vector<float> data;
		int width = 0;
		int height = 0;
	};

	static bool prepare(const QImage& image, ImageTensor& output, int inputSize);
};
