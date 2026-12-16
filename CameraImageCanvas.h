#pragma once

#include <QPixmap>
#include <QPointF>
#include <QWidget>

#include <array>
#include <functional>
#include <vector>

class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

class CameraImageCanvas final : public QWidget
{
public:
	using PointMovedCallback = std::function<void(std::size_t, const QPointF&)>;

	explicit CameraImageCanvas(PointMovedCallback pointMoved, QWidget* parent = nullptr);

	void setImage(const QPixmap& image);
	void setPointCount(std::size_t pointCount);
	void setPoints(const std::vector<QPointF>& points);
	void setPoints(const std::array<QPointF, 4>& points);

protected:
	void resizeEvent(QResizeEvent* event) override;
	void mouseDoubleClickEvent(QMouseEvent* event) override;
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void keyReleaseEvent(QKeyEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;

private:
	double fitZoom() const;
	void resetView();
	QRectF imageRect() const;
	QPointF imageToWidget(const QPointF& point) const;
	QPointF widgetToImage(const QPointF& point) const;
	void updateHoverCursor(const QPointF& position);
	int pointAt(const QPointF& widgetPosition) const;
	void moveDraggedPoint(const QPointF& imagePosition);

	static constexpr double aimSizeControlRatio = 0.5;

	PointMovedCallback m_pointMoved;
	QPixmap m_image;
	QPixmap m_markerPixmap;
	std::array<QPixmap, 4> m_pointMarkerPixmaps;
	std::vector<QPointF> m_points = std::vector<QPointF>(4);
	std::size_t m_pointCount = 4;
	QPointF m_pan;
	QPointF m_lastPanPosition;
	QPointF m_dragOffset;
	double m_zoom = 1.0;
	int m_draggedPoint = -1;
	bool m_controlPressed = false;
	bool m_viewModified = false;
	bool m_panning = false;
};
