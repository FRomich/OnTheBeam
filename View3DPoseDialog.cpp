#include "View3DPoseDialog.h"
#include "BoundingCylinder.h"
#include "ui_View3DPoseDialog.h"

#include <QColor>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QOpenGLFunctions>
#include <QOpenGLWindow>
#include <QPainter>
#include <QWidget>
#include <QPen>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

class CameraPoseView final : public QOpenGLWindow, protected QOpenGLFunctions
{
public:
	CameraPoseView()
		: QOpenGLWindow(QOpenGLWindow::NoPartialUpdate)
	{
		setMinimumSize(QSize(420, 360));
	}

	void setCalibrations(std::vector<geometry::CameraCalibration> calibrations)
	{
		m_calibrations = std::move(calibrations);
		m_cameraVisible.assign(m_calibrations.size(), true);
		m_firstVisibleCamera = 0;
		update();
	}

	void setBoundingCylinder(const geometry::BoundingCylinder& boundingCylinder)
	{
		m_boundingCylinder = boundingCylinder;
		update();
	}

protected:
	void initializeGL() override
	{
		initializeOpenGLFunctions();
		glClearColor(0.12f, 0.12f, 0.12f, 1.0f);
	}

	void paintGL() override
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		std::vector<const geometry::CameraCalibration*> visibleCameras;
		for (std::size_t index = 0; index < m_calibrations.size(); ++index)
		{
			if (m_cameraVisible[index])
			{
				visibleCameras.push_back(&m_calibrations[index]);
			}
		}

		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		QLinearGradient background(0, 0, 0, height());
		background.setColorAt(0.0, QColor(0, 80, 190));
		background.setColorAt(1.0, QColor(0, 0, 0));
		painter.fillRect(QRect(0, 0, width(), height()), background);
		painter.setPen(Qt::white);
		painter.drawText(QRect(0, 0, width(), height()), Qt::AlignHCenter, tr("3D camera poses — drag to rotate, wheel to zoom"));

		if (visibleCameras.empty())
		{
			painter.drawText(QRect(0, 0, width(), height()), Qt::AlignCenter,
				tr("Select cameras to display their positions"));
		}

		Eigen::Vector3d center = Eigen::Vector3d::Zero();
		for (const auto* calibration : visibleCameras)
		{
			center += calibration->pose().cameraToWorld().translation();
		}
		if (!visibleCameras.empty())
		{
			center /= static_cast<double>(visibleCameras.size());
		}

		double sceneRadius = 0.0;
		for (const auto* calibration : visibleCameras)
		{
			sceneRadius = std::max(sceneRadius,
				(calibration->pose().cameraToWorld().translation() - center).norm());
		}
		Eigen::Vector3d cameraCenter = Eigen::Vector3d::Zero();
		double cylinderLength = 0.0;
		for (const geometry::CameraCalibration& calibration : m_calibrations)
		{
			cameraCenter += calibration.pose().cameraToWorld().translation();
		}
		if (!m_calibrations.empty())
		{
			cameraCenter /= static_cast<double>(m_calibrations.size());
		}
		for (std::size_t first = 0; first < m_calibrations.size(); ++first)
		{
			const Eigen::Vector3d firstPosition =
				m_calibrations[first].pose().cameraToWorld().translation();
			for (std::size_t second = first + 1; second < m_calibrations.size(); ++second)
			{
				cylinderLength = std::max(cylinderLength,
					(firstPosition - m_calibrations[second].pose().cameraToWorld().translation()).norm());
			}
		}

		const bool drawCylinder = m_boundingCylinder.isValid() && cylinderLength > 0.0;
		if (drawCylinder)
		{
			const Eigen::Vector3d axis = m_boundingCylinder.axisDirection();
			const double halfLength = cylinderLength * 0.5;
			const Eigen::Vector3d start = cameraCenter - axis * halfLength;
			const Eigen::Vector3d end = cameraCenter + axis * halfLength;
			sceneRadius = std::max(sceneRadius, (start - center).norm() + m_boundingCylinder.radius());
			sceneRadius = std::max(sceneRadius, (end - center).norm() + m_boundingCylinder.radius());
		}

		sceneRadius = std::max(sceneRadius, 0.5);
		const double cameraDistance = sceneRadius * 3.5 / m_zoom;
		const double focalLength = std::min(width(), height()) * 0.9;

		const auto project = [this, &center, cameraDistance, focalLength](const Eigen::Vector3d& world)
		{
			const Eigen::Vector3d rotated = m_rotation * (world - center);
			const double depth = cameraDistance - rotated.z();
			const double safeDepth = std::max(depth, cameraDistance * 0.1);
			const double perspective = focalLength / safeDepth;
			return QPointF(width() * 0.5 + rotated.x() * perspective,
				height() * 0.5 - rotated.y() * perspective);
		};

		const Eigen::Vector3d worldOrigin = Eigen::Vector3d::Zero();
		const double axisLength = sceneRadius * 1.25;
		const std::array<QColor, 3> axisColors = {
			QColor(240, 80, 80), QColor(90, 210, 110), QColor(90, 150, 255)
		};

		const std::array<QString, 3> axisLabels = { QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z") };
		const std::array<Eigen::Vector3d, 3> axisDirections = {
			Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()
		};
		for (std::size_t axis = 0; axis < axisDirections.size(); ++axis)
		{
			painter.setPen(QPen(axisColors[axis], 2));
			const QPointF start = project(worldOrigin);
			const QPointF end = project(worldOrigin + axisDirections[axis] * axisLength);
			painter.drawLine(start, end);;
			painter.drawText(end + QPointF(4, -4), axisLabels[axis]);
		}

		const std::array<QColor, 8> colors = {
			QColor(255, 99, 71), QColor(70, 180, 255), QColor(100, 220, 130),
			QColor(255, 205, 70), QColor(190, 130, 255), QColor(255, 140, 200),
			QColor(80, 220, 210), QColor(230, 230, 230)
		};
		for (std::size_t i = 0; i < visibleCameras.size(); ++i)
		{
			const auto& calibration = *visibleCameras[i];
			const auto& pose = calibration.pose().cameraToWorld();
			const Eigen::Vector3d position = pose.translation();
			const QColor color = colors[i % colors.size()];

			const double frustumDepth = sceneRadius * 0.22;
			const auto& intrinsics = calibration.intrinsics();
			const auto& resolution = calibration.resolution();
			const double halfWidth = frustumDepth * resolution.width() / (2.0 * intrinsics.fx());
			const double halfHeight = frustumDepth * resolution.height() / (2.0 * intrinsics.fy());
			const std::array<Eigen::Vector3d, 4> corners = {
				Eigen::Vector3d(-halfWidth, -halfHeight, frustumDepth),
				Eigen::Vector3d(halfWidth, -halfHeight, frustumDepth),
				Eigen::Vector3d(halfWidth, halfHeight, frustumDepth),
				Eigen::Vector3d(-halfWidth, halfHeight, frustumDepth)
			};
			painter.setPen(QPen(color, 1.5));
			for (std::size_t corner = 0; corner < corners.size(); ++corner)
			{
				const Eigen::Vector3d worldCorner = pose * corners[corner];
				painter.drawLine(project(position), project(worldCorner));
				painter.drawLine(project(worldCorner),
					project(pose * corners[(corner + 1) % corners.size()]));
			}

			const QPointF point = project(position);
			painter.setPen(QPen(color.darker(150), 1));
			painter.setBrush(color);
			painter.drawEllipse(point, 6, 6);
			painter.setPen(Qt::white);
			painter.drawText(point + QPointF(9, -8), QString::fromStdString(calibration.name()));
		}

		if (drawCylinder)
		{
			drawBoundingCylinder(painter, project, cameraCenter, cylinderLength);
		}

		drawCameraList(painter);
	}

	void mousePressEvent(QMouseEvent* event) override
	{
		if (event->button() == Qt::LeftButton && cameraListRect().contains(event->position()))
		{
			const int row = cameraListRowAt(event->position());
			if (row >= 0)
			{
				const std::size_t index = m_firstVisibleCamera + static_cast<std::size_t>(row);
				if (index < m_cameraVisible.size())
				{
					m_cameraVisible[index] = !m_cameraVisible[index];
					update();
				}
			}
			event->accept();
			return;
		}
		if (event->button() == Qt::LeftButton)
		{
			m_lastArcballPosition = arcballVector(event->position());
			event->accept();
			return;
		}
		QOpenGLWindow::mousePressEvent(event);
	}

	void mouseMoveEvent(QMouseEvent* event) override
	{
		if (event->buttons() & Qt::LeftButton)
		{
			const Eigen::Vector3d currentPosition = arcballVector(event->position());
			const Eigen::Quaterniond delta = Eigen::Quaterniond::FromTwoVectors(
				m_lastArcballPosition, currentPosition);
			m_rotation = (delta * m_rotation).normalized();
			m_lastArcballPosition = currentPosition;
			update();
			event->accept();
			return;
		}
		QOpenGLWindow::mouseMoveEvent(event);
	}

	void wheelEvent(QWheelEvent* event) override
	{
		if (cameraListRect().contains(event->position()))
		{
			const int step = event->angleDelta().y() > 0 ? -1 : 1;
			const int maximumFirst = std::max(0,
				static_cast<int>(m_calibrations.size()) - visibleCameraRows());
			m_firstVisibleCamera = static_cast<std::size_t>(std::clamp(
				static_cast<int>(m_firstVisibleCamera) + step, 0, maximumFirst));
		}
		else
		{
			m_zoom = std::clamp(m_zoom * std::pow(1.0015, event->angleDelta().y()), 0.1, 10.0);
		}
		update();
		event->accept();
	}

private:
	struct CameraListHotZone
	{
		explicit CameraListHotZone(CameraPoseView* win)
			: textHeight(0)
			, yTextBottomLineShift(0)
			, color(133, 193, 39)
			, label(QCoreApplication::translate("CameraPoseView", "Cameras"))
			, margin(6)
			, iconSize(16)
			, topCorner(0, 0)
			, pixelDeviceRatio(1.0)
			, window(win)
		{
			updateInternalVariables();
		}

		void updateInternalVariables()
		{
			const QFontMetrics metrics(QGuiApplication::font());
			textHeight = metrics.height();
			yTextBottomLineShift = metrics.descent();
			pixelDeviceRatio = window->devicePixelRatio();
		}

		int textHeight;
		int yTextBottomLineShift;
		QColor color;
		QString label;
		int margin;
		int iconSize;
		QPoint topCorner;
		qreal pixelDeviceRatio;
		CameraPoseView* window;
	};

	int visibleCameraRows() const
	{
		const int rowHeight = std::max(m_hotZone.iconSize + 8, m_hotZone.textHeight + 8);
		const int availableHeight = std::max(0, height() - 2 * m_hotZone.margin -
			m_hotZone.textHeight - 2 * m_hotZone.margin);
		return std::max(1, availableHeight / rowHeight);
	}

	QRectF cameraListRect() const
	{
		const int rowHeight = std::max(m_hotZone.iconSize + 8, m_hotZone.textHeight + 8);
		const int rows = std::min(static_cast<int>(m_calibrations.size()), visibleCameraRows());
		const int listHeight = 2 * m_hotZone.margin + m_hotZone.textHeight +
			rows * rowHeight + 2 * m_hotZone.margin;
		return QRectF(m_hotZone.topCorner.x() + m_hotZone.margin,
			m_hotZone.topCorner.y() + m_hotZone.margin,
			std::min(260, std::max(180, width() / 3)), std::min(height() - 2 * m_hotZone.margin, listHeight));
	}

	qreal cameraListRowsTop() const
	{
		return cameraListRect().top() + 3 * m_hotZone.margin + m_hotZone.textHeight;
	}

	int cameraListRowAt(const QPointF& position) const
	{
		const QRectF panel = cameraListRect();
		const int rowHeight = std::max(m_hotZone.iconSize + 8, m_hotZone.textHeight + 8);
		const qreal rowTop = cameraListRowsTop();
		if (position.y() < rowTop)
		{
			return -1;
		}

		const int row = static_cast<int>((position.y() - rowTop) / rowHeight);
		return row >= 0 && row < visibleCameraRows() &&
			m_firstVisibleCamera + static_cast<std::size_t>(row) < m_calibrations.size() ? row : -1;
	}

	template <typename Project>
	void drawBoundingCylinder(QPainter& painter, const Project& project,
		const Eigen::Vector3d& cameraCenter, double cylinderLength)
	{
		const Eigen::Vector3d axis = m_boundingCylinder.axisDirection();
		const Eigen::Vector3d helper = std::abs(axis.x()) < 0.9 ?
			Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
		const Eigen::Vector3d radialU = axis.cross(helper).normalized();
		const Eigen::Vector3d radialV = axis.cross(radialU).normalized();
		const double radius = m_boundingCylinder.radius();
		const double halfLength = cylinderLength * 0.5;
		constexpr int segmentCount = 32;
		constexpr int ringCount = 5;

		const auto ringPoint = [&](double axialOffset, int segment)
		{
			const double angle = 2.0 * std::acos(-1.0) * segment / segmentCount;
			return cameraCenter + axis * axialOffset +
				radius * (std::cos(angle) * radialU + std::sin(angle) * radialV);
		};

		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(QColor(255, 210, 70), 1.6));
		for (int ring = 0; ring < ringCount; ++ring)
		{
			const double axialOffset = -halfLength + cylinderLength * ring / (ringCount - 1);
			for (int segment = 0; segment < segmentCount; ++segment)
			{
				painter.drawLine(project(ringPoint(axialOffset, segment)),
					project(ringPoint(axialOffset, segment + 1)));
			}
		}
		for (int segment = 0; segment < segmentCount; segment += 2)
		{
			painter.drawLine(project(ringPoint(-halfLength, segment)),
				project(ringPoint(halfLength, segment)));
		}

		painter.setPen(QPen(QColor(255, 235, 150), 2.0));
		painter.drawLine(project(cameraCenter - axis * halfLength),
			project(cameraCenter + axis * halfLength));
		const QPointF centerPoint = project(cameraCenter);
		painter.setBrush(QColor(255, 235, 150));
		painter.drawEllipse(centerPoint, 4, 4);
		painter.setPen(Qt::white);
		painter.drawText(centerPoint + QPointF(8, -8), tr("Cylinder"));
	}

	void drawCameraList(QPainter& painter)
	{
		m_hotZone.updateInternalVariables();
		const QRectF panel = cameraListRect();
		const int rowHeight = std::max(m_hotZone.iconSize + 8, m_hotZone.textHeight + 8);
		const qreal left = panel.left() + m_hotZone.margin;
		qreal top = panel.top() + m_hotZone.margin;

		painter.setPen(Qt::NoPen);
		painter.setBrush(QColor(20, 20, 20, 210));
		painter.drawRoundedRect(panel, 5, 5);
		painter.setPen(m_hotZone.color);
		painter.drawText(QPointF(left, top + m_hotZone.textHeight - m_hotZone.yTextBottomLineShift),
			m_hotZone.label);
		top = cameraListRowsTop();

		painter.save();
		painter.setClipRect(QRectF(panel.left(), top, panel.width(), panel.bottom() - top - m_hotZone.margin));
		for (int row = 0; row < visibleCameraRows(); ++row)
		{
			const std::size_t index = m_firstVisibleCamera + static_cast<std::size_t>(row);
			if (index >= m_calibrations.size())
			{
				break;
			}

			const QRectF rowRect(left, top + row * rowHeight, panel.width() - 2 * m_hotZone.margin, rowHeight);
			const QRectF checkRect(rowRect.left(), rowRect.center().y() - m_hotZone.iconSize / 2.0,
				m_hotZone.iconSize, m_hotZone.iconSize);
			painter.setPen(QPen(m_cameraVisible[index] ? m_hotZone.color : QColor(180, 180, 180), 1.5));
			painter.setBrush(m_cameraVisible[index] ? m_hotZone.color : Qt::NoBrush);
			painter.drawRoundedRect(checkRect, 2, 2);
			if (m_cameraVisible[index])
			{
				painter.setPen(QPen(QColor(25, 25, 25), 2));
				painter.drawLine(checkRect.left() + 3, checkRect.center().y(),
					checkRect.center().x() - 1, checkRect.bottom() - 3);
				painter.drawLine(checkRect.center().x() - 1, checkRect.bottom() - 3,
					checkRect.right() - 2, checkRect.top() + 3);
			}
			painter.setPen(Qt::white);
			const QString name = QString::fromStdString(m_calibrations[index].name());
			painter.drawText(QRectF(checkRect.right() + 8, rowRect.top(),
				rowRect.right() - checkRect.right() - 8, rowRect.height()),
				Qt::AlignVCenter | Qt::TextSingleLine, name);
		}
		painter.restore();
	}

	Eigen::Vector3d arcballVector(const QPointF& position) const
	{
		const double diameter = static_cast<double>(std::min(width(), height()));
		if (diameter <= 0.0)
		{
			return Eigen::Vector3d::UnitZ();
		}

		double x = (2.0 * position.x() - width()) / diameter;
		double y = (height() - 2.0 * position.y()) / diameter;
		const double radiusSquared = x * x + y * y;
		double z = 0.0;
		if (radiusSquared <= 1.0)
		{
			z = std::sqrt(1.0 - radiusSquared);
		}
		else
		{
			const double inverseRadius = 1.0 / std::sqrt(radiusSquared);
			x *= inverseRadius;
			y *= inverseRadius;
		}
		return Eigen::Vector3d(x, y, z);
	}

	std::vector<geometry::CameraCalibration> m_calibrations;
	geometry::BoundingCylinder m_boundingCylinder;
	std::vector<bool> m_cameraVisible;
	std::size_t m_firstVisibleCamera = 0;
	CameraListHotZone m_hotZone{ this };
	Eigen::Vector3d m_lastArcballPosition = Eigen::Vector3d::UnitZ();
	Eigen::Quaterniond m_rotation = Eigen::Quaterniond(
		Eigen::AngleAxisd(0.55, Eigen::Vector3d::UnitX()) *
		Eigen::AngleAxisd(0.75, Eigen::Vector3d::UnitZ()));
	double m_zoom = 1.0;
};

View3DPoseDialog::View3DPoseDialog(
	const std::vector<geometry::CameraCalibration>& cameraCalibrations,
	const geometry::BoundingCylinder& boundingCylinder, QWidget* parent)
	: QDialog(parent)
	, ui(std::make_unique<Ui::View3DPoseDialog>())
{
	ui->setupUi(this);

	ui->poseGridLayout->setColumnStretch(0, 1);
	ui->poseGridLayout->setRowStretch(0, 1);

	m_poseView = new CameraPoseView();
	QWidget* openGLContainer = QWidget::createWindowContainer(m_poseView, ui->poseContainer);
	openGLContainer->setMinimumSize(420, 360);
	openGLContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	ui->poseContainerLayout->addWidget(openGLContainer);
	m_poseView->setCalibrations(cameraCalibrations);
	m_poseView->setBoundingCylinder(boundingCylinder);
}

View3DPoseDialog::~View3DPoseDialog() = default;
