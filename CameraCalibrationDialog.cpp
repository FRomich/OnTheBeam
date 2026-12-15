#include "CameraCalibrationDialog.h"
#include "CameraSelectionDialog.h"
#include "ConsoleWidget.h"
#include "StereoCameraPoseEstimator.h"
#include "ui_CameraCalibrationDialog.h"

#include <QDate>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QSpinBox>
#include <QWheelEvent>
#include <QWidget>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>

class CameraImageCanvas final : public QWidget
{
public:
	using PointMovedCallback = std::function<void(std::size_t, const QPointF&)>;

	explicit CameraImageCanvas(PointMovedCallback pointMoved, QWidget* parent = nullptr)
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

	void setImage(const QPixmap& image)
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

	void setPoints(const std::array<QPointF, 4>& points)
	{
		m_points = points;
		update();
	}

protected:
	void resizeEvent(QResizeEvent* event) override
	{
		QWidget::resizeEvent(event);
		if (!m_viewModified && !m_image.isNull())
		{
			m_zoom = fitZoom();
			update();
		}
	}

	void mouseDoubleClickEvent(QMouseEvent* event) override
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

	void paintEvent(QPaintEvent*) override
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

		for (std::size_t index = 0; index < m_points.size(); ++index)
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

	void mousePressEvent(QMouseEvent* event) override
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

	void mouseMoveEvent(QMouseEvent* event) override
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

	void keyPressEvent(QKeyEvent* event) override
	{
		if (event->key() == Qt::Key_Control && m_draggedPoint >= 0 && !m_controlPressed)
		{
			m_controlPressed = true;
			update();
		}
		QWidget::keyPressEvent(event);
	}

	void keyReleaseEvent(QKeyEvent* event) override
	{
		if (event->key() == Qt::Key_Control && m_draggedPoint >= 0 && m_controlPressed)
		{
			m_controlPressed = false;
			update();
		}
		QWidget::keyReleaseEvent(event);
	}

	void mouseReleaseEvent(QMouseEvent* event) override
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

	void wheelEvent(QWheelEvent* event) override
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

private:
	double fitZoom() const
	{
		if (m_image.isNull() || width() <= 0 || height() <= 0)
		{
			return 1.0;
		}
		return std::clamp(std::min(
			static_cast<double>(width()) / m_image.width(),
			static_cast<double>(height()) / m_image.height()), 0.01, 32.0);
	}

	void resetView()
	{
		m_zoom = fitZoom();
		m_pan = {};
		m_viewModified = false;
		update();
	}

	QRectF imageRect() const
	{
		const QSizeF scaledSize = QSizeF(m_image.size()) * m_zoom;
		return QRectF(QPointF(width() / 2.0, height() / 2.0) + m_pan -
			QPointF(scaledSize.width() / 2.0, scaledSize.height() / 2.0), scaledSize);
	}

	QPointF imageToWidget(const QPointF& point) const
	{
		const QRectF target = imageRect();
		return target.topLeft() + point * m_zoom;
	}

	QPointF widgetToImage(const QPointF& point) const
	{
		const QRectF target = imageRect();
		return (point - target.topLeft()) / m_zoom;
	}

	void updateHoverCursor(const QPointF& position)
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

	int pointAt(const QPointF& widgetPosition) const
	{
		constexpr double markerRadius = 9.0;
		const double hitRadiusSquared = markerRadius * markerRadius;
		for (std::size_t index = 0; index < m_points.size(); ++index)
		{
			const QPointF delta = imageToWidget(m_points[index]) - widgetPosition;
			if (QPointF::dotProduct(delta, delta) <= hitRadiusSquared)
			{
				return static_cast<int>(index);
			}
		}
		return -1;
	}

	void moveDraggedPoint(const QPointF& imagePosition)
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

	static constexpr double aimSizeControlRatio = 0.5;

	PointMovedCallback m_pointMoved;
	QPixmap m_image;
	QPixmap m_markerPixmap;
	std::array<QPixmap, 4> m_pointMarkerPixmaps;
	std::array<QPointF, 4> m_points{};
	QPointF m_pan;
	QPointF m_lastPanPosition;
	QPointF m_dragOffset;
	double m_zoom = 1.0;
	int m_draggedPoint = -1;
	bool m_controlPressed = false;
	bool m_viewModified = false;
	bool m_panning = false;
};

CameraCalibrationDialog::CameraCalibrationDialog(
	std::vector<geometry::CameraCalibration>& cameraCalibrations, QWidget* parent)
	: QDialog(parent)
	, ui(new Ui::CameraCalibrationDialog)
	, m_cameraCalibrations(cameraCalibrations)
{
	ui->setupUi(this);
	ui->baseDateTimeEdit->setDateTime(QDateTime::currentDateTime());
	ui->estimateDateTimeEdit->setDateTime(QDateTime::currentDateTime());

	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	const std::array<std::array<QDoubleSpinBox*, 8>, 2> pointSpinBoxes{{
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
			ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
			ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
			ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
	}};
	for (std::size_t cameraIndex = 0; cameraIndex < imageLabels.size(); ++cameraIndex)
	{
		QLabel* imageLabel = imageLabels[cameraIndex];
		imageLabel->setText(QString());
		imageLabel->installEventFilter(this);
		m_imageCanvases[cameraIndex] = new CameraImageCanvas(
			[this, cameraIndex](std::size_t pointIndex, const QPointF& point)
			{
				const std::array<std::array<QDoubleSpinBox*, 8>, 2> spinBoxes{{
					{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
						ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
						ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
						ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
					{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
						ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
						ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
						ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
				}};
				spinBoxes[cameraIndex][pointIndex * 2]->setValue(point.x());
				spinBoxes[cameraIndex][pointIndex * 2 + 1]->setValue(point.y());
			}, imageLabel);
		m_imageCanvases[cameraIndex]->setGeometry(imageLabel->contentsRect());
		for (QDoubleSpinBox* spinBox : pointSpinBoxes[cameraIndex])
		{
			connect(spinBox, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
				[this, cameraIndex](double) { updatePointMarkers(cameraIndex); });
		}
	}

	connect(ui->poseEstimateButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::estimateCameraPose);

	connect(ui->baseLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraCalibration);

	connect(ui->loadBaseCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadBaseCameraIntrinsics);


	connect(ui->baseSaveButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveBaseCameraCalibration);
	connect(ui->estimateLoadButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraCalibration);
	connect(ui->estimateSaveButton_2, &QPushButton::clicked,
		this, &CameraCalibrationDialog::saveEstimateCameraCalibration);

	connect(ui->loadEstimateCalibrationButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadEstimateCameraIntrinsics);

	connect(ui->browseBaseImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageBaseCamera);
	connect(ui->browseEstimateImageButton, &QPushButton::clicked,
		this, &CameraCalibrationDialog::loadImageEstimateCamera);

	adjustSize();
}

CameraCalibrationDialog::~CameraCalibrationDialog()
{
	delete ui;
}

void CameraCalibrationDialog::loadBaseCameraCalibration()
{
	CameraSelectionDialog selectionDialog(m_cameraCalibrations, this);
	if (selectionDialog.exec() != QDialog::Accepted)
	{
		return;
	}

	const std::optional<std::size_t> selectedIndex = selectionDialog.selectedCameraIndex();
	if (!selectedIndex || *selectedIndex >= m_cameraCalibrations.size())
	{
		QMessageBox::warning(this, tr("Select base camera calibration"), tr("Select a camera calibration from the list."));
		return;
	}

	m_baseCameraCalibrationIndex = *selectedIndex;
	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	LOG_MESSAGE(tr("Loaded base camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	ui->lineEdit->setText(QString::fromStdString(calibration.id()));
	ui->baseNameLineEdit->setText(QString::fromStdString(calibration.name()));
	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	ui->baseDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

	const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
	ui->fxBaseLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
	ui->fyBaseLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
	ui->cxBaseLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
	ui->cyBaseLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
	ui->k1BaseLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
	ui->k2BaseLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
	ui->k3BaseLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
	ui->p1BaseLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
	ui->p2BaseLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));

	const geometry::CameraResolution& resolution = calibration.resolution();
	ui->widthMaxBaseLineEdit->setText(QString::number(resolution.widthMax()));
	ui->heightMaxBaseLineEdit->setText(QString::number(resolution.heightMax()));
	ui->widthBaseSpinBox->setMaximum(resolution.widthMax());
	ui->heightBaseSpinBox->setMaximum(resolution.heightMax());
	ui->offsetXBaseSpinBox->setMaximum(resolution.widthMax() - 1);
	ui->offsetYBaseSpinBox->setMaximum(resolution.heightMax() - 1);
	ui->widthBaseSpinBox->setValue(resolution.width());
	ui->heightBaseSpinBox->setValue(resolution.height());
	ui->offsetXBaseSpinBox->setValue(resolution.offsetX());
	ui->offsetYBaseSpinBox->setValue(resolution.offsetY());

	m_baseCameraPose = calibration.pose();
	const auto& pose = m_baseCameraPose->cameraToWorld().matrix();
	const std::array<QLabel*, 12> poseLabels{
		ui->basePose00Label, ui->basePose01Label, ui->basePose02Label, ui->basePose03Label,
		ui->basePose10Label, ui->basePose11Label, ui->basePose12Label, ui->basePose13Label,
		ui->basePose20Label, ui->basePose21Label, ui->basePose22Label, ui->basePose23Label};
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			poseLabels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'f', 4));
		}
	}
}

void CameraCalibrationDialog::loadEstimateCameraCalibration()
{
	CameraSelectionDialog selectionDialog(m_cameraCalibrations, this);
	if (selectionDialog.exec() != QDialog::Accepted)
	{
		return;
	}

	const std::optional<std::size_t> selectedIndex = selectionDialog.selectedCameraIndex();
	if (!selectedIndex || *selectedIndex >= m_cameraCalibrations.size())
	{
		QMessageBox::warning(this, tr("Select estimate camera calibration"),
			tr("Select a camera calibration from the list."));
		return;
	}

	const geometry::CameraCalibration& calibration = m_cameraCalibrations[*selectedIndex];
	LOG_MESSAGE(tr("Loaded estimate camera calibration '%1'").arg(QString::fromStdString(calibration.name())),
		LOG_STANDARD);
	ui->lineEdit_2->setText(QString::fromStdString(calibration.id()));
	ui->estimateNameLineEdit->setText(QString::fromStdString(calibration.name()));
	const auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
		calibration.calibrationDateTime().time_since_epoch()).count();
	ui->estimateDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

	const geometry::CameraIntrinsics& intrinsics = calibration.intrinsics();
	ui->fxEstimateLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
	ui->fyEstimateLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
	ui->cxEstimateLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
	ui->cyEstimateLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
	ui->k1EstimateLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
	ui->k2EstimateLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
	ui->k3EstimateLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
	ui->p1EstimateLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
	ui->p2EstimateLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));

	const geometry::CameraResolution& resolution = calibration.resolution();
	ui->widthMaxEstimateLineEdit->setText(QString::number(resolution.widthMax()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(resolution.heightMax()));
	ui->widthEstimateSpinBox->setMaximum(resolution.widthMax());
	ui->heightEstimateSpinBox->setMaximum(resolution.heightMax());
	ui->offsetXEstimateSpinBox->setMaximum(resolution.widthMax() - 1);
	ui->offsetYEstimateSpinBox->setMaximum(resolution.heightMax() - 1);
	ui->widthEstimateSpinBox->setValue(resolution.width());
	ui->heightEstimateSpinBox->setValue(resolution.height());
	ui->offsetXEstimateSpinBox->setValue(resolution.offsetX());
	ui->offsetYEstimateSpinBox->setValue(resolution.offsetY());

	m_estimateCameraPose = calibration.pose();
	const auto& pose = m_estimateCameraPose->cameraToWorld().matrix();
	const std::array<QLabel*, 12> poseLabels{
		ui->estimatePose00Label, ui->estimatePose01Label, ui->estimatePose02Label, ui->estimatePose03Label,
		ui->estimatePose10Label, ui->estimatePose11Label, ui->estimatePose12Label, ui->estimatePose13Label,
		ui->estimatePose20Label, ui->estimatePose21Label, ui->estimatePose22Label, ui->estimatePose23Label};
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			poseLabels[static_cast<std::size_t>(row * 4 + column)]->setText(
				QString::number(pose(row, column), 'f', 4));
		}
	}
}

void CameraCalibrationDialog::saveBaseCameraCalibration()
{
	try
	{
		const QString name = ui->baseNameLineEdit->text().trimmed();
		if (name.isEmpty())
		{
			throw std::invalid_argument("Enter the base camera name.");
		}

		const auto readFiniteDouble = [](const QString& text, const char* fieldName)
		{
			bool ok = false;
			const double value = text.trimmed().toDouble(&ok);
			if (!ok || !std::isfinite(value))
			{
				throw std::invalid_argument(std::string("Enter a valid value for ") + fieldName + ".");
			}
			return value;
		};

		const geometry::CameraIntrinsics intrinsics(
			readFiniteDouble(ui->fxBaseLineEdit->text(), "Fx"),
			readFiniteDouble(ui->fyBaseLineEdit->text(), "Fy"),
			readFiniteDouble(ui->cxBaseLineEdit->text(), "Cx"),
			readFiniteDouble(ui->cyBaseLineEdit->text(), "Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1BaseLineEdit->text(), "K1"),
				readFiniteDouble(ui->k2BaseLineEdit->text(), "K2"),
				readFiniteDouble(ui->k3BaseLineEdit->text(), "K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1BaseLineEdit->text(), "P1"),
				readFiniteDouble(ui->p2BaseLineEdit->text(), "P2")));

		bool widthMaxOk = false;
		bool heightMaxOk = false;
		const int widthMax = ui->widthMaxBaseLineEdit->text().trimmed().toInt(&widthMaxOk);
		const int heightMax = ui->heightMaxBaseLineEdit->text().trimmed().toInt(&heightMaxOk);
		if (!widthMaxOk || !heightMaxOk || widthMax <= 0 || heightMax <= 0)
		{
			throw std::invalid_argument("Load an image or enter valid maximum image dimensions.");
		}

		const int width = ui->widthBaseSpinBox->value();
		const int height = ui->heightBaseSpinBox->value();
		const int offsetX = ui->offsetXBaseSpinBox->value();
		const int offsetY = ui->offsetYBaseSpinBox->value();
		if (width <= 0 || height <= 0 || offsetX + static_cast<std::int64_t>(width) > widthMax ||
			offsetY + static_cast<std::int64_t>(height) > heightMax)
		{
			throw std::invalid_argument("The ROI must be positive and fit within the maximum image dimensions.");
		}
		const geometry::CameraResolution resolution(widthMax, heightMax, offsetX, offsetY, width, height);

		geometry::CameraPose cameraPose;
		if (m_baseCameraPose)
		{
			cameraPose = *m_baseCameraPose;
		}
		else
		{
			const std::array<QLabel*, 12> poseLabels{
				ui->basePose00Label, ui->basePose01Label, ui->basePose02Label, ui->basePose03Label,
				ui->basePose10Label, ui->basePose11Label, ui->basePose12Label, ui->basePose13Label,
				ui->basePose20Label, ui->basePose21Label, ui->basePose22Label, ui->basePose23Label};
			geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					cameraToWorld.matrix()(row, column) = readFiniteDouble(poseLabels[poseIndex]->text(), "pose");
				}
			}
			cameraPose = geometry::CameraPose(cameraToWorld);
		}

		const QDate date = ui->baseDateTimeEdit->date();
		if (!date.isValid())
		{
			throw std::invalid_argument("Enter a valid calibration date.");
		}
		const std::chrono::year_month_day calendarDate{
			std::chrono::year{date.year()},
			std::chrono::month{static_cast<unsigned>(date.month())},
			std::chrono::day{static_cast<unsigned>(date.day())}};
		if (!calendarDate.ok())
		{
			throw std::invalid_argument("Enter a valid calibration date.");
		}

		const auto calibrationDateTime = geometry::CameraCalibration::currentDateTime();
		const auto timestamp = calibrationDateTime.time_since_epoch().count();
		ui->baseDateTimeEdit->setDateTime(QDateTime::fromSecsSinceEpoch(timestamp, Qt::LocalTime));

		geometry::CameraCalibration calibration(
			name.toStdString(), intrinsics, cameraPose, resolution, calibrationDateTime);
		ui->lineEdit->setText(QString::fromStdString(calibration.id()));
		m_baseCameraPose = calibration.pose();
		m_cameraCalibrations.push_back(std::move(calibration));
		m_baseCameraCalibrationIndex = m_cameraCalibrations.size() - 1;
		LOG_MESSAGE(tr("Added base camera calibration '%1' to the list").arg(name), LOG_STANDARD);

		QMessageBox::information(this, tr("Camera calibration saved"),
			tr("The base camera calibration was saved to the calibration list."));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Cannot save camera calibration"), QString::fromUtf8(exception.what()));
	}
}

void CameraCalibrationDialog::saveEstimateCameraCalibration()
{
	try
	{
		const QString name = ui->estimateNameLineEdit->text().trimmed();
		if (name.isEmpty())
		{
			throw std::invalid_argument("Enter the estimate camera name.");
		}

		const auto readFiniteDouble = [](const QString& text, const char* fieldName)
		{
			bool ok = false;
			const double value = text.trimmed().toDouble(&ok);
			if (!ok || !std::isfinite(value))
			{
				throw std::invalid_argument(std::string("Enter a valid value for ") + fieldName + ".");
			}
			return value;
		};

		const geometry::CameraIntrinsics intrinsics(
			readFiniteDouble(ui->fxEstimateLineEdit->text(), "Fx"),
			readFiniteDouble(ui->fyEstimateLineEdit->text(), "Fy"),
			readFiniteDouble(ui->cxEstimateLineEdit->text(), "Cx"),
			readFiniteDouble(ui->cyEstimateLineEdit->text(), "Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1EstimateLineEdit->text(), "K1"),
				readFiniteDouble(ui->k2EstimateLineEdit->text(), "K2"),
				readFiniteDouble(ui->k3EstimateLineEdit->text(), "K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1EstimateLineEdit->text(), "P1"),
				readFiniteDouble(ui->p2EstimateLineEdit->text(), "P2")));

		bool widthMaxOk = false;
		bool heightMaxOk = false;
		const int widthMax = ui->widthMaxEstimateLineEdit->text().trimmed().toInt(&widthMaxOk);
		const int heightMax = ui->heightMaxEstimateLineEdit->text().trimmed().toInt(&heightMaxOk);
		if (!widthMaxOk || !heightMaxOk || widthMax <= 0 || heightMax <= 0)
		{
			throw std::invalid_argument("Load an image or enter valid maximum image dimensions.");
		}

		const int width = ui->widthEstimateSpinBox->value();
		const int height = ui->heightEstimateSpinBox->value();
		const int offsetX = ui->offsetXEstimateSpinBox->value();
		const int offsetY = ui->offsetYEstimateSpinBox->value();
		if (width <= 0 || height <= 0 || offsetX + static_cast<std::int64_t>(width) > widthMax ||
			offsetY + static_cast<std::int64_t>(height) > heightMax)
		{
			throw std::invalid_argument("The ROI must be positive and fit within the maximum image dimensions.");
		}
		const geometry::CameraResolution resolution(widthMax, heightMax, offsetX, offsetY, width, height);

		geometry::CameraPose cameraPose;
		if (m_estimateCameraPose)
		{
			cameraPose = *m_estimateCameraPose;
		}
		else
		{
			const std::array<QLabel*, 12> poseLabels{
				ui->estimatePose00Label, ui->estimatePose01Label, ui->estimatePose02Label, ui->estimatePose03Label,
				ui->estimatePose10Label, ui->estimatePose11Label, ui->estimatePose12Label, ui->estimatePose13Label,
				ui->estimatePose20Label, ui->estimatePose21Label, ui->estimatePose22Label, ui->estimatePose23Label};
			geometry::CameraPose::Transform cameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					cameraToWorld.matrix()(row, column) = readFiniteDouble(poseLabels[poseIndex]->text(), "pose");
				}
			}
			cameraPose = geometry::CameraPose(cameraToWorld);
		}

		const QDateTime dateTime = ui->estimateDateTimeEdit->dateTime();
		if (!dateTime.isValid())
		{
			throw std::invalid_argument("Enter a valid calibration date/time.");
		}
		const geometry::CameraCalibration::DateTime calibrationDateTime{
			std::chrono::seconds{dateTime.toSecsSinceEpoch()}};

		geometry::CameraCalibration calibration(
			name.toStdString(), intrinsics, cameraPose, resolution, calibrationDateTime);
		ui->lineEdit_2->setText(QString::fromStdString(calibration.id()));
		m_estimateCameraPose = calibration.pose();
		m_cameraCalibrations.push_back(std::move(calibration));
		LOG_MESSAGE(tr("Added estimate camera calibration '%1' to the list").arg(name), LOG_STANDARD);

		QMessageBox::information(this, tr("Camera calibration saved"),
			tr("The estimate camera calibration was saved to the calibration list."));
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Cannot save camera calibration"), QString::fromUtf8(exception.what()));
	}
}

void CameraCalibrationDialog::loadImageBaseCamera()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load base camera image"), QString(),
		tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)"));
	if (fileName.isEmpty())
	{
		return;
	}

	QImageReader imageReader(fileName);
	imageReader.setAutoTransform(true);
	const QImage image = imageReader.read();
	if (image.isNull())
	{
		QMessageBox::warning(this, tr("Load base camera image"), imageReader.errorString());
		return;
	}

	ui->baseImagePathLineEdit->setText(fileName);
	m_imageCanvases[0]->setImage(QPixmap::fromImage(image));
	ui->widthMaxBaseLineEdit->setText(QString::number(image.width()));
	ui->heightMaxBaseLineEdit->setText(QString::number(image.height()));
	ui->widthBaseSpinBox->setMaximum(image.width());
	ui->heightBaseSpinBox->setMaximum(image.height());
	ui->offsetXBaseSpinBox->setMaximum(image.width() - 1);
	ui->offsetYBaseSpinBox->setMaximum(image.height() - 1);
	ui->widthBaseSpinBox->setValue(image.width());
	ui->heightBaseSpinBox->setValue(image.height());
	ui->offsetXBaseSpinBox->setValue(0);
	ui->offsetYBaseSpinBox->setValue(0);
	updatePointMarkers(0);
	LOG_MESSAGE(tr("Loaded base camera image '%1'").arg(fileName), LOG_STANDARD);
}

void CameraCalibrationDialog::loadImageEstimateCamera()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load estimate camera image"), QString(),
		tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)"));
	if (fileName.isEmpty())
	{
		return;
	}

	QImageReader imageReader(fileName);
	imageReader.setAutoTransform(true);
	const QImage image = imageReader.read();
	if (image.isNull())
	{
		QMessageBox::warning(this, tr("Load estimate camera image"), imageReader.errorString());
		return;
	}

	ui->estimateImagePathLineEdit->setText(fileName);
	m_imageCanvases[1]->setImage(QPixmap::fromImage(image));
	ui->widthMaxEstimateLineEdit->setText(QString::number(image.width()));
	ui->heightMaxEstimateLineEdit->setText(QString::number(image.height()));
	ui->widthEstimateSpinBox->setMaximum(image.width());
	ui->heightEstimateSpinBox->setMaximum(image.height());
	ui->offsetXEstimateSpinBox->setMaximum(image.width() - 1);
	ui->offsetYEstimateSpinBox->setMaximum(image.height() - 1);
	ui->widthEstimateSpinBox->setValue(image.width());
	ui->heightEstimateSpinBox->setValue(image.height());
	ui->offsetXEstimateSpinBox->setValue(0);
	ui->offsetYEstimateSpinBox->setValue(0);
	updatePointMarkers(1);
	LOG_MESSAGE(tr("Loaded estimate camera image '%1'").arg(fileName), LOG_STANDARD);
}

void CameraCalibrationDialog::loadBaseCameraIntrinsics()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load base camera intrinsics"), QString(), tr("Camera intrinsics XML (*.xml)"));
	if (fileName.isEmpty())
	{
		return;
	}

	try
	{
		const geometry::CameraIntrinsics intrinsics = geometry::CameraIntrinsics::loadXml(fileName);
		ui->fxBaseLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyBaseLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxBaseLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyBaseLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1BaseLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2BaseLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3BaseLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1BaseLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2BaseLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
		LOG_MESSAGE(tr("Loaded base camera intrinsics from '%1'").arg(fileName), LOG_STANDARD);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load base camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::loadEstimateCameraIntrinsics()
{
	const QString fileName = QFileDialog::getOpenFileName(
		this, tr("Load estimate camera intrinsics"), QString(), tr("Camera intrinsics XML (*.xml)"));
	if (fileName.isEmpty())
	{
		return;
	}

	try
	{
		const geometry::CameraIntrinsics intrinsics = geometry::CameraIntrinsics::loadXml(fileName);
		ui->fxEstimateLineEdit->setText(QString::number(intrinsics.fx(), 'g', 15));
		ui->fyEstimateLineEdit->setText(QString::number(intrinsics.fy(), 'g', 15));
		ui->cxEstimateLineEdit->setText(QString::number(intrinsics.cx(), 'g', 15));
		ui->cyEstimateLineEdit->setText(QString::number(intrinsics.cy(), 'g', 15));
		ui->k1EstimateLineEdit->setText(QString::number(intrinsics.k1(), 'g', 15));
		ui->k2EstimateLineEdit->setText(QString::number(intrinsics.k2(), 'g', 15));
		ui->k3EstimateLineEdit->setText(QString::number(intrinsics.k3(), 'g', 15));
		ui->p1EstimateLineEdit->setText(QString::number(intrinsics.p1(), 'g', 15));
		ui->p2EstimateLineEdit->setText(QString::number(intrinsics.p2(), 'g', 15));
		LOG_MESSAGE(tr("Loaded estimate camera intrinsics from '%1'").arg(fileName), LOG_STANDARD);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::warning(this, tr("Load estimate camera intrinsics"), QString::fromStdString(exception.what()));
	}
}

void CameraCalibrationDialog::updatePointMarkers(std::size_t cameraIndex)
{
	if (cameraIndex >= m_imageCanvases.size() || m_imageCanvases[cameraIndex] == nullptr)
	{
		return;
	}
	const std::array<std::array<QDoubleSpinBox*, 8>, 2> pointSpinBoxes{{
		{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
			ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
			ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
			ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
		{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
			ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
			ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
			ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
	}};
	std::array<QPointF, 4> points;
	for (std::size_t index = 0; index < points.size(); ++index)
	{
		points[index] = QPointF(
			pointSpinBoxes[cameraIndex][index * 2]->value(),
			pointSpinBoxes[cameraIndex][index * 2 + 1]->value());
	}
	m_imageCanvases[cameraIndex]->setPoints(points);
}

bool CameraCalibrationDialog::eventFilter(QObject* watched, QEvent* event)
{
	const std::array<QLabel*, 2> imageLabels{ui->baseImageLabel, ui->estimateImageLabel};
	for (std::size_t index = 0; index < imageLabels.size(); ++index)
	{
		if (watched == imageLabels[index] && event->type() == QEvent::Resize)
		{
			m_imageCanvases[index]->setGeometry(imageLabels[index]->contentsRect());
			m_imageCanvases[index]->update();
			break;
		}
	}
	return QDialog::eventFilter(watched, event);
}

void CameraCalibrationDialog::estimateCameraPose()
{
	try
	{
		const auto readFiniteDouble = [](const QString& text, const char* fieldName)
		{
			bool ok = false;
			const double value = text.trimmed().toDouble(&ok);
			if (!ok || !std::isfinite(value))
			{
				throw std::invalid_argument(std::string("Enter a valid value for ") + fieldName + ".");
			}
			return value;
		};

		const geometry::CameraIntrinsics baseIntrinsics(
			readFiniteDouble(ui->fxBaseLineEdit->text(), "base Fx"),
			readFiniteDouble(ui->fyBaseLineEdit->text(), "base Fy"),
			readFiniteDouble(ui->cxBaseLineEdit->text(), "base Cx"),
			readFiniteDouble(ui->cyBaseLineEdit->text(), "base Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1BaseLineEdit->text(), "base K1"),
				readFiniteDouble(ui->k2BaseLineEdit->text(), "base K2"),
				readFiniteDouble(ui->k3BaseLineEdit->text(), "base K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1BaseLineEdit->text(), "base P1"),
				readFiniteDouble(ui->p2BaseLineEdit->text(), "base P2")));
		const geometry::CameraIntrinsics estimateIntrinsics(
			readFiniteDouble(ui->fxEstimateLineEdit->text(), "estimate Fx"),
			readFiniteDouble(ui->fyEstimateLineEdit->text(), "estimate Fy"),
			readFiniteDouble(ui->cxEstimateLineEdit->text(), "estimate Cx"),
			readFiniteDouble(ui->cyEstimateLineEdit->text(), "estimate Cy"),
			geometry::CameraIntrinsics::RadialDistortion(
				readFiniteDouble(ui->k1EstimateLineEdit->text(), "estimate K1"),
				readFiniteDouble(ui->k2EstimateLineEdit->text(), "estimate K2"),
				readFiniteDouble(ui->k3EstimateLineEdit->text(), "estimate K3")),
			geometry::CameraIntrinsics::TangentialDistortion(
				readFiniteDouble(ui->p1EstimateLineEdit->text(), "estimate P1"),
				readFiniteDouble(ui->p2EstimateLineEdit->text(), "estimate P2")));

		const std::array<std::array<QDoubleSpinBox*, 8>, 2> pointSpinBoxes{{
			{{ui->redBaseXSpinBox, ui->redBaseYSpinBox,
				ui->greenBaseXSpinBox, ui->greenBaseYSpinBox,
				ui->blueBaseXSpinBox, ui->blueBaseYSpinBox,
				ui->orangeBaseXSpinBox, ui->orangeBaseYSpinBox}},
			{{ui->redEstimateXSpinBox, ui->redEstimateYSpinBox,
				ui->greenEstimateXSpinBox, ui->greenEstimateYSpinBox,
				ui->blueEstimateXSpinBox, ui->blueEstimateYSpinBox,
				ui->orangeEstimateXSpinBox, ui->orangeEstimateYSpinBox}}
		}};
		std::array<geometry::PlanarPoseEstimator::ImagePoints, 2> imagePoints;
		for (std::size_t cameraIndex = 0; cameraIndex < imagePoints.size(); ++cameraIndex)
		{
			for (std::size_t pointIndex = 0; pointIndex < imagePoints[cameraIndex].size(); ++pointIndex)
			{
				imagePoints[cameraIndex][pointIndex] = Eigen::Vector2d(
					pointSpinBoxes[cameraIndex][pointIndex * 2]->value(),
					pointSpinBoxes[cameraIndex][pointIndex * 2 + 1]->value());
			}
		}

		const geometry::StereoCameraPoseEstimator::Distances distances{
			static_cast<double>(ui->baseRGSpinBox->value()),
			static_cast<double>(ui->baseRBSpinBox->value()),
			static_cast<double>(ui->baseROSpinBox->value()),
			static_cast<double>(ui->baseGBSpinBox->value()),
			static_cast<double>(ui->baseOGSpinBox->value()),
			static_cast<double>(ui->baseOBSpinBox->value())};

		const std::array<QLabel*, 12> basePoseLabels{
			ui->basePose00Label, ui->basePose01Label, ui->basePose02Label, ui->basePose03Label,
			ui->basePose10Label, ui->basePose11Label, ui->basePose12Label, ui->basePose13Label,
			ui->basePose20Label, ui->basePose21Label, ui->basePose22Label, ui->basePose23Label};
		geometry::CameraPose baseCameraPose;
		if (m_baseCameraPose)
		{
			baseCameraPose = *m_baseCameraPose;
		}
		else
		{
			geometry::CameraPose::Transform baseCameraToWorld = geometry::CameraPose::Transform::Identity();
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 4; ++column)
				{
					const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
					baseCameraToWorld.matrix()(row, column) =
						readFiniteDouble(basePoseLabels[poseIndex]->text(), "base camera pose");
				}
			}
			baseCameraPose = geometry::CameraPose(baseCameraToWorld);
		}

		const geometry::StereoCameraPoseEstimator::Result result = geometry::StereoCameraPoseEstimator::estimate(
			baseIntrinsics, imagePoints[0], estimateIntrinsics, imagePoints[1], distances, baseCameraPose);
		m_estimateCameraPose = result.camera2ToWorld;
		const auto& estimateCameraToWorld = m_estimateCameraPose->cameraToWorld().matrix();
		const std::array<QLabel*, 12> estimatePoseLabels{
			ui->estimatePose00Label, ui->estimatePose01Label, ui->estimatePose02Label, ui->estimatePose03Label,
			ui->estimatePose10Label, ui->estimatePose11Label, ui->estimatePose12Label, ui->estimatePose13Label,
			ui->estimatePose20Label, ui->estimatePose21Label, ui->estimatePose22Label, ui->estimatePose23Label};
		for (int row = 0; row < 3; ++row)
		{
			for (int column = 0; column < 4; ++column)
			{
				const std::size_t poseIndex = static_cast<std::size_t>(row * 4 + column);
				estimatePoseLabels[poseIndex]->setText(QString::number(estimateCameraToWorld(row, column), 'f', 4));
			}
		}

		ui->repErrorLabel->setText(tr("Base RMS: %1 px | Estimate RMS: %2 px | Combined RMS: %3 px")
			.arg(result.camera1ReprojectionRmsPixels, 0, 'f', 3)
			.arg(result.camera2ReprojectionRmsPixels, 0, 'f', 3)
			.arg(result.combinedReprojectionRmsPixels, 0, 'f', 3));
		LOG_MESSAGE(tr("Estimated camera pose; combined RMS: %1 px")
			.arg(result.combinedReprojectionRmsPixels, 0, 'f', 3), LOG_STANDARD);
	}
	catch (const std::exception& exception)
	{
		ui->repErrorLabel->setText(tr("Calculation failed: %1").arg(QString::fromUtf8(exception.what())));
		QMessageBox::warning(this, tr("Cannot estimate camera pose"), QString::fromUtf8(exception.what()));
	}
}
