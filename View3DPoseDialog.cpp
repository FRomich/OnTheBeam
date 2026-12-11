#include "View3DPoseDialog.h"
#include "ui_View3DPoseDialog.h"

#include <QColor>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPen>
#include <QSizePolicy>
#include <QWheelEvent>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>

class CameraPoseView final : public QOpenGLWidget, protected QOpenGLFunctions
{
public:
	explicit CameraPoseView(QWidget* parent = nullptr)
		: QOpenGLWidget(parent)
	{
	}

	void setCameras(std::vector<geometry::CameraCalibration> cameras)
	{
		m_cameras = std::move(cameras);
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

		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.fillRect(rect(), palette().window());
		painter.setPen(palette().text().color());
		painter.drawText(12, 22, tr("3D camera poses — drag to rotate, wheel to zoom"));

		if (m_cameras.empty())
		{
			painter.drawText(rect(), Qt::AlignCenter, tr("Select cameras to display their positions"));
			return;
		}

		Eigen::Vector3d center = Eigen::Vector3d::Zero();
		for (const auto& calibration : m_cameras)
		{
			center += calibration.pose().cameraToWorld().translation();
		}
		center /= static_cast<double>(m_cameras.size());

		double sceneRadius = 0.0;
		for (const auto& calibration : m_cameras)
		{
			sceneRadius = std::max(sceneRadius,
				(calibration.pose().cameraToWorld().translation() - center).norm());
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
		for (std::size_t i = 0; i < m_cameras.size(); ++i)
		{
			const auto& calibration = m_cameras[i];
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
			painter.setPen(palette().text().color());
			painter.drawText(point + QPointF(9, -8), QString::fromStdString(calibration.name()));
		}
	}

	void mousePressEvent(QMouseEvent* event) override
	{
		if (event->button() == Qt::LeftButton)
		{
			m_lastArcballPosition = arcballVector(event->position());
			event->accept();
			return;
		}
		QOpenGLWidget::mousePressEvent(event);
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
		QOpenGLWidget::mouseMoveEvent(event);
	}

	void wheelEvent(QWheelEvent* event) override
	{
		m_zoom = std::clamp(m_zoom * std::pow(1.0015, event->angleDelta().y()), 0.1, 10.0);
		update();
		event->accept();
	}

private:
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

	std::vector<geometry::CameraCalibration> m_cameras;
	Eigen::Vector3d m_lastArcballPosition = Eigen::Vector3d::UnitZ();
	Eigen::Quaterniond m_rotation = Eigen::Quaterniond(
		Eigen::AngleAxisd(0.55, Eigen::Vector3d::UnitX()) *
		Eigen::AngleAxisd(0.75, Eigen::Vector3d::UnitZ()));
	double m_zoom = 1.0;
};

View3DPoseDialog::View3DPoseDialog(
	const std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::view3DPoseDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);

	ui->poseListWidget->setMinimumWidth(210);
	ui->gridLayout->setColumnStretch(0, 0);
	ui->gridLayout->setColumnStretch(1, 1);
	ui->gridLayout->setRowStretch(0, 1);

	m_poseView = new CameraPoseView(this);
	m_poseView->setObjectName(ui->openGLWidget->objectName());
	ui->gridLayout->removeWidget(ui->openGLWidget);
	delete ui->openGLWidget;
	ui->gridLayout->addWidget(m_poseView, 0, 1);
	m_poseView->show();
	for (const geometry::CameraCalibration& calibration : m_cameraCalibrations)
	{
		auto* item = new QListWidgetItem(QString::fromStdString(calibration.name()), ui->poseListWidget);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Unchecked);

		const QString id = QString::fromStdString(calibration.id());
		item->setData(Qt::UserRole, id);
		item->setToolTip(tr("UID: %1").arg(id));
	}

	connect(ui->poseListWidget, &QListWidget::itemChanged,
		this, &View3DPoseDialog::updateVisibleCameras);
}

View3DPoseDialog::~View3DPoseDialog()
{
	delete ui;
}

void View3DPoseDialog::updateVisibleCameras(QListWidgetItem*)
{
	std::vector<geometry::CameraCalibration> visibleCameras;
	for (int row = 0; row < ui->poseListWidget->count(); ++row)
	{
		const QListWidgetItem* item = ui->poseListWidget->item(row);
		if (item->checkState() != Qt::Checked)
		{
			continue;
		}

		const QString id = item->data(Qt::UserRole).toString();
		const auto calibration = std::find_if(m_cameraCalibrations.begin(), m_cameraCalibrations.end(),
			[&id](const geometry::CameraCalibration& candidate)
			{
				return QString::fromStdString(candidate.id()) == id;
			});
		if (calibration != m_cameraCalibrations.end())
		{
			visibleCameras.push_back(*calibration);
		}
	}

	m_poseView->setCameras(std::move(visibleCameras));
}
