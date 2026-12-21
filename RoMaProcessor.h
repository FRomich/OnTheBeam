#pragma once

#include <QImage>

#include <vector>

class RoMaProcessor
{
public:
	static constexpr int InputSize = 512;

	struct ImageTensor
	{
		std::vector<float> data;
		int width = 0;
		int height = 0;
	};

	static bool prepare(const QImage& image, ImageTensor& output);
};
