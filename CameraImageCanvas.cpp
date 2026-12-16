#include "CameraImageCanvas.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

CameraImageCanvas::CameraImageCanvas(PointMovedCallback pointMoved, QWidget* parent)
	: QWidget(parent)
	, m_pointMoved(std::move(pointMoved))
	, m_markerPixmap(QStringLiteral(":/res/aim.svg"))
	, m_pointMarkerPixmaps{{QPixmap(QStringLiteral(":/res/purple.svg")),
		QPixmap(QStringLiteral(":/res/green.svg")), QPixmap(QStringLiteral(":/res/blue.svg")),
		QPixmap(QStringLiteral(":/res/white.svg"))}}
{
	if (m_markerPixmap.isNull())
	{
		throw std::runtime_error("Failed to load point marker resource :/res/aim.svg.");
	}
	for (const QPixmap& pointMarkerPixmap : m_pointMarkerPixmaps)
	{
		if (pointMarkerPixmap.isNull())
		{
			throw std::runtime_error("Failed to load a calibration point marker resource.");
		}
	}
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setToolTip(tr("Drag points with the left mouse button; pan with the right button; zoom with the wheel."));
	hide();
}

void CameraImageCanvas::setImage(const QPixmap& image)
{
	m_image = image;
	m_pan = {};
	if (m_image.isNull())
	{
		hide();
		update();
		return;
	}
	resetView();
	show();
}

void CameraImageCanvas::setPointCount(std::size_t pointCount)
{
	if (pointCount == 0 || pointCount > m_pointMarkerPixmaps.size())
	{
		throw std::invalid_argument("CameraImageCanvas point count must be between 1 and 4.");
	}
	m_pointCount = pointCount;
	m_points.resize(m_pointCount);
	update();
}

void CameraImageCanvas::setPoints(const std::vector<QPointF>& points)
{
	if (points.size() != m_pointCount)
	{
		throw std::invalid_argument("CameraImageCanvas received an unexpected number of points.");
	}
	m_points = points;
	update();
}

void CameraImageCanvas::setPoints(const std::array<QPointF, 4>& points)
{
	setPoints(std::vector<QPointF>(points.begin(), points.begin() + static_cast<std::ptrdiff_t>(m_pointCount)));
}

void CameraImageCanvas::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (!m_viewModified && !m_image.isNull())
	{
		m_zoom = fitZoom();
		update();
	}
}

void CameraImageCanvas::mouseDoubleClickEvent(QMouseEvent* event)
{
	if (!m_image.isNull() && imageRect().contains(event->position()))
	{
		resetView();
		updateHoverCursor(event->position());
		event->accept();
		return;
	}
	QWidget::mouseDoubleClickEvent(event);
}

void CameraImageCanvas::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	painter.fillRect(rect(), QColor(32, 32, 32));
	if (m_image.isNull())
	{
		return;
	}

	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	const QRectF target = imageRect();
	painter.drawPixmap(target, m_image, QRectF(m_image.rect()));

	for (std::size_t index = 0; index < m_pointCount; ++index)
	{
		const QPointF center = imageToWidget(m_points[index]);
		if (m_draggedPoint == static_cast<int>(index) && m_controlPressed)
		{
			const double aimSize = std::min(width(), height()) * aimSizeControlRatio;
			const QRectF markerRect(center.x() - aimSize / 2.0, center.y() - aimSize / 2.0,
				aimSize, aimSize);
			painter.drawPixmap(markerRect, m_markerPixmap, QRectF(m_markerPixmap.rect()));
		}
		else
		{
			constexpr double markerSize = 16.0;
			const QRectF markerRect(center.x() - markerSize / 2.0, center.y() - markerSize / 2.0,
				markerSize, markerSize);
			painter.drawPixmap(markerRect, m_pointMarkerPixmaps[index],
				QRectF(m_pointMarkerPixmaps[index].rect()));
		}
	}
}

void CameraImageCanvas::mousePressEvent(QMouseEvent* event)
{
	if (event->button() == Qt::RightButton && !m_image.isNull())
	{
		m_panning = true;
		m_lastPanPosition = event->position();
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton && !m_image.isNull() && imageRect().contains(event->position()))
	{
		const int pointIndex = pointAt(event->position());
		if (pointIndex >= 0)
		{
			const QPointF imagePoint = widgetToImage(event->position());
			m_draggedPoint = pointIndex;
			m_controlPressed = event->modifiers().testFlag(Qt::ControlModifier);
			m_dragOffset = QPointF(m_points[static_cast<std::size_t>(m_draggedPoint)]) - imagePoint;
			setFocus(Qt::MouseFocusReason);
			update();
			event->accept();
			return;
		}
	}
	QWidget::mousePressEvent(event);
}

void CameraImageCanvas::mouseMoveEvent(QMouseEvent* event)
{
	if (m_panning)
	{
		m_viewModified = true;
		m_pan += event->position() - m_lastPanPosition;
		m_lastPanPosition = event->position();
		update();
		updateHoverCursor(event->position());
		event->accept();
		return;
	}
	if (m_draggedPoint >= 0 && (event->buttons() & Qt::LeftButton))
	{
		m_controlPressed = event->modifiers().testFlag(Qt::ControlModifier);
		moveDraggedPoint(widgetToImage(event->position()));
		updateHoverCursor(event->position());
		event->accept();
		return;
	}
	updateHoverCursor(event->position());
	QWidget::mouseMoveEvent(event);
}

void CameraImageCanvas::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_Control && m_draggedPoint >= 0 && !m_controlPressed)
	{
		m_controlPressed = true;
		update();
	}
	QWidget::keyPressEvent(event);
}

void CameraImageCanvas::keyReleaseEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_Control && m_draggedPoint >= 0 && m_controlPressed)
	{
		m_controlPressed = false;
		update();
	}
	QWidget::keyReleaseEvent(event);
}

void CameraImageCanvas::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::RightButton && m_panning)
	{
		m_panning = false;
		updateHoverCursor(event->position());
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton && m_draggedPoint >= 0)
	{
		m_draggedPoint = -1;
		m_controlPressed = false;
		update();
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void CameraImageCanvas::wheelEvent(QWheelEvent* event)
{
	if (m_image.isNull())
	{
		QWidget::wheelEvent(event);
		return;
	}

	const double factor = std::pow(1.15, event->angleDelta().y() / 120.0);
	const double newZoom = std::clamp(m_zoom * factor, 0.05, 32.0);
	if (newZoom != m_zoom)
	{
		m_viewModified = true;
		const QPointF anchorImage = widgetToImage(event->position());
		m_zoom = newZoom;
		const QPointF imageCenter(m_image.width() / 2.0, m_image.height() / 2.0);
		m_pan = event->position() - QPointF(width() / 2.0, height() / 2.0) -
			(anchorImage - imageCenter) * m_zoom;
		update();
	}
	event->accept();
}

double CameraImageCanvas::fitZoom() const
{
	if (m_image.isNull() || width() <= 0 || height() <= 0)
	{
		return 1.0;
	}
	return std::clamp(std::min(
		static_cast<double>(width()) / m_image.width(),
		static_cast<double>(height()) / m_image.height()), 0.01, 32.0);
}

void CameraImageCanvas::resetView()
{
	m_zoom = fitZoom();
	m_pan = {};
	m_viewModified = false;
	update();
}

QRectF CameraImageCanvas::imageRect() const
{
	const QSizeF scaledSize = QSizeF(m_image.size()) * m_zoom;
	return QRectF(QPointF(width() / 2.0, height() / 2.0) + m_pan -
		QPointF(scaledSize.width() / 2.0, scaledSize.height() / 2.0), scaledSize);
}

QPointF CameraImageCanvas::imageToWidget(const QPointF& point) const
{
	const QRectF target = imageRect();
	return target.topLeft() + point * m_zoom;
}

QPointF CameraImageCanvas::widgetToImage(const QPointF& point) const
{
	const QRectF target = imageRect();
	return (point - target.topLeft()) / m_zoom;
}

void CameraImageCanvas::updateHoverCursor(const QPointF& position)
{
	if (pointAt(position) >= 0)
	{
		setCursor(Qt::OpenHandCursor);
	}
	else
	{
		unsetCursor();
	}
}

int CameraImageCanvas::pointAt(const QPointF& widgetPosition) const
{
	constexpr double markerRadius = 9.0;
	const double hitRadiusSquared = markerRadius * markerRadius;
	for (std::size_t index = 0; index < m_pointCount; ++index)
	{
		const QPointF delta = imageToWidget(m_points[index]) - widgetPosition;
		if (QPointF::dotProduct(delta, delta) <= hitRadiusSquared)
		{
			return static_cast<int>(index);
		}
	}
	return -1;
}

void CameraImageCanvas::moveDraggedPoint(const QPointF& imagePosition)
{
	const int maxX = std::max(0, m_image.width() - 1);
	const int maxY = std::max(0, m_image.height() - 1);
	const QPointF point(
		std::clamp(imagePosition.x() + m_dragOffset.x(), 0.0, static_cast<double>(maxX)),
		std::clamp(imagePosition.y() + m_dragOffset.y(), 0.0, static_cast<double>(maxY)));
	m_points[static_cast<std::size_t>(m_draggedPoint)] = point;
	update();
	m_pointMoved(static_cast<std::size_t>(m_draggedPoint), point);
}
