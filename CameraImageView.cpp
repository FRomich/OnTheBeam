#include "CameraImageView.h"

#include "CameraImageCanvas.h"
#include "CameraImageLoader.h"

#include <QDoubleSpinBox>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QWidget>

#include <stdexcept>
#include <utility>

CameraImageView::CameraImageView(QLabel* imageLabel,
	std::vector<std::pair<QDoubleSpinBox*, QDoubleSpinBox*>> pointSpinBoxes,
	PointsChangedCallback pointsChanged, QObject* parent)
	: QObject(parent)
	, m_imageLabel(imageLabel)
	, m_pointSpinBoxes(std::move(pointSpinBoxes))
	, m_pointsChanged(std::move(pointsChanged))
{
	if (m_imageLabel == nullptr || m_pointSpinBoxes.empty() || m_pointSpinBoxes.size() > 4)
	{
		throw std::invalid_argument("CameraImageView requires an image label and 1 to 4 point spin boxes.");
	}

	m_imageLabel->setText(QString());
	m_imageLabel->installEventFilter(this);
	m_canvas = new CameraImageCanvas(
		[this](std::size_t pointIndex, const QPointF& point)
		{
			if (pointIndex >= m_pointSpinBoxes.size())
			{
				return;
			}
			m_pointSpinBoxes[pointIndex].first->setValue(point.x());
			m_pointSpinBoxes[pointIndex].second->setValue(point.y());
		}, m_imageLabel);
	m_canvas->setPointCount(m_pointSpinBoxes.size());
	m_canvas->setGeometry(m_imageLabel->contentsRect());

	for (const auto& spinBoxPair : m_pointSpinBoxes)
	{
		connect(spinBoxPair.first, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
			[this](double)
			{
				updateMarkers();
				if (m_pointsChanged)
				{
					m_pointsChanged();
				}
			});
		connect(spinBoxPair.second, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
			[this](double)
			{
				updateMarkers();
				if (m_pointsChanged)
				{
					m_pointsChanged();
				}
			});
	}
	updateMarkers();
}

bool CameraImageView::loadImage(QWidget* dialogParent, QLineEdit* pathLineEdit, const QString& title)
{
	const auto loadedImage = CameraImageLoader::chooseAndLoad(dialogParent, title);
	if (!loadedImage)
	{
		return false;
	}

	if (pathLineEdit != nullptr)
	{
		pathLineEdit->setText(loadedImage->fileName);
	}
	m_imageSize = loadedImage->image.size();
	m_canvas->setImage(QPixmap::fromImage(loadedImage->image));
	updateMarkers();
	return true;
}

void CameraImageView::updateMarkers()
{
	std::vector<QPointF> points;
	points.reserve(m_pointSpinBoxes.size());
	for (const auto& spinBoxPair : m_pointSpinBoxes)
	{
		points.emplace_back(spinBoxPair.first->value(), spinBoxPair.second->value());
	}
	m_canvas->setPoints(points);
}

bool CameraImageView::hasImage() const noexcept
{
	return m_imageSize.isValid() && m_imageSize.width() > 0 && m_imageSize.height() > 0;
}

QSize CameraImageView::imageSize() const noexcept
{
	return m_imageSize;
}

std::vector<Eigen::Vector2d> CameraImageView::imagePoints() const
{
	std::vector<Eigen::Vector2d> points;
	points.reserve(m_pointSpinBoxes.size());
	for (const auto& spinBoxPair : m_pointSpinBoxes)
	{
		points.emplace_back(spinBoxPair.first->value(), spinBoxPair.second->value());
	}
	return points;
}

bool CameraImageView::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_imageLabel && event->type() == QEvent::Resize && m_canvas != nullptr)
	{
		m_canvas->setGeometry(m_imageLabel->contentsRect());
		m_canvas->update();
	}
	return QObject::eventFilter(watched, event);
}
