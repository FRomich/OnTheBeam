#pragma once

#include <QObject>
#include <QPointF>
#include <QSize>

#include <Eigen/Core>

#include <functional>
#include <vector>

class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QWidget;
class CameraImageCanvas;

class CameraImageView final : public QObject
{
	Q_OBJECT

public:
	using PointsChangedCallback = std::function<void()>;

	CameraImageView(QLabel* imageLabel,
		std::vector<std::pair<QDoubleSpinBox*, QDoubleSpinBox*>> pointSpinBoxes,
		PointsChangedCallback pointsChanged, QObject* parent = nullptr);

	bool loadImage(QWidget* dialogParent, QLineEdit* pathLineEdit, const QString& title);
	void updateMarkers();
	bool hasImage() const noexcept;
	QSize imageSize() const noexcept;
	std::vector<Eigen::Vector2d> imagePoints() const;

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	QLabel* m_imageLabel = nullptr;
	std::vector<std::pair<QDoubleSpinBox*, QDoubleSpinBox*>> m_pointSpinBoxes;
	PointsChangedCallback m_pointsChanged;
	CameraImageCanvas* m_canvas = nullptr;
	QSize m_imageSize;
};
