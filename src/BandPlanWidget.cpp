#include "BandPlanWidget.h"

#include <QPainter>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr double leftMargin = 66.0;
constexpr double rightMargin = 24.0;
constexpr double laneHeight = 32.0;

}

BandPlanWidget::BandPlanWidget(QWidget *parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumHeight(120);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
    setMouseTracking(true);
}

void BandPlanWidget::setPlan(double minMHz, double maxMHz, const QString &title, const QVector<Assignment> &assignments) {
    QToolTip::hideText();
    m_hoveredAssignmentIndex = -1;
    m_hoveredNoiseIndex = -1;
    m_available = true;
    m_title = title;
    m_items.clear();
    const double oldMinMHz = m_minMHz;
    const double oldMaxMHz = m_maxMHz;
    m_minMHz = minMHz;
    m_maxMHz = maxMHz > minMHz ? maxMHz : minMHz + 1.0;
    if (std::abs(oldMinMHz - m_minMHz) > 1e-9 || std::abs(oldMaxMHz - m_maxMHz) > 1e-9) {
        const double oldFullSpan = oldMaxMHz - oldMinMHz;
        const double oldViewSpan = m_viewMaxMHz - m_viewMinMHz;
        const double span = oldFullSpan > 0.0 && oldViewSpan < oldFullSpan * 0.999
            ? std::min(oldViewSpan, m_maxMHz - m_minMHz) : m_maxMHz - m_minMHz;
        m_viewMinMHz = m_minMHz;
        m_viewMaxMHz = m_minMHz + span;
        m_selectedAssignmentIndex = -1;
    }
    for (int i = 0; i < assignments.size(); ++i) {
        const auto &assignment = assignments[i];
        if (assignment.frequencyMHz < m_minMHz || assignment.frequencyMHz > m_maxMHz) continue;
        PlottedAssignment plotted;
        plotted.assignment = assignment;
        plotted.assignmentIndex = i;
        plotted.centerMHz = assignment.frequencyMHz;
        plotted.bandwidthMHz = std::max(1.0, assignment.occupiedBandwidthKHz) / 1000.0;
        plotted.label = assignment.label;
        m_items.push_back(plotted);
    }
    std::sort(m_items.begin(), m_items.end(), [](const auto &a, const auto &b) { return a.centerMHz < b.centerMHz; });
    updateGeometry();
    setMinimumHeight(std::max(120, heightForWidth(width())));
    update();
}

void BandPlanWidget::setNoiseRegions(const QVector<NoiseRegion> &regions) {
    m_noiseRegions = regions;
    m_hoveredNoiseIndex = -1;
    update();
}

void BandPlanWidget::setRestrictedRegions(const QVector<QPair<double, double>> &regionsMHz) {
    m_restrictedRegionsMHz = regionsMHz;
    update();
}

void BandPlanWidget::setSelectedAssignmentIndex(int index) {
    if (m_selectedAssignmentIndex == index) return;
    m_selectedAssignmentIndex = index;
    for (const auto &item : m_items) if (item.assignmentIndex == index) {
        const double span = m_viewMaxMHz - m_viewMinMHz;
        if (span < (m_maxMHz - m_minMHz) * 0.999) {
            m_viewMinMHz = std::clamp(item.centerMHz - span / 2.0, m_minMHz, m_maxMHz - span);
            m_viewMaxMHz = m_viewMinMHz + span;
        }
        break;
    }
    update();
}

void BandPlanWidget::setUnavailable(const QString &message) {
    m_available = false;
    m_title = message;
    m_items.clear();
    m_viewMinMHz = m_minMHz;
    m_viewMaxMHz = m_maxMHz;
    updateGeometry();
    setMinimumHeight(120);
    update();
}

QVector<BandPlanWidget::Geometry> BandPlanWidget::layoutForWidth(int width, double left, double plotWidth) const {
    QVector<Geometry> result;
    const double span = std::max(1e-9, m_viewMaxMHz - m_viewMinMHz);
    result.reserve(m_items.size());
    for (const auto &item : m_items) {
        Geometry g;
        if (item.centerMHz + item.bandwidthMHz / 2.0 < m_viewMinMHz
            || item.centerMHz - item.bandwidthMHz / 2.0 > m_viewMaxMHz) {
            g.lane = -1;
            result.push_back(g);
            continue;
        }
        g.centerX = left + (item.centerMHz - m_viewMinMHz) / span * plotWidth;
        g.blockWidth = std::max(8.0, item.bandwidthMHz / span * plotWidth);
        g.lane = 0;
        result.push_back(g);
    }
    Q_UNUSED(width);
    return result;
}

int BandPlanWidget::laneCountForWidth(int width) const {
    Q_UNUSED(width);
    return 1;
}

int BandPlanWidget::heightForWidth(int width) const {
    return int(80 + laneCountForWidth(width) * laneHeight);
}

void BandPlanWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (m_available) setMinimumHeight(std::max(120, heightForWidth(event->size().width())));
}

void BandPlanWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_dragging && (event->buttons() & Qt::LeftButton) && m_viewMaxMHz - m_viewMinMHz < m_maxMHz - m_minMHz) {
        const double plotWidth = std::max(100.0, width() - leftMargin - rightMargin);
        const double deltaMHz = (m_dragStart.x() - event->position().x()) / plotWidth * (m_viewMaxMHz - m_viewMinMHz);
        const double span = m_viewMaxMHz - m_viewMinMHz;
        m_viewMinMHz = std::clamp(m_dragStartMinMHz + deltaMHz, m_minMHz, m_maxMHz - span);
        m_viewMaxMHz = m_viewMinMHz + span;
        m_dragged = m_dragged || std::abs(event->position().x() - m_dragStart.x()) > 3.0;
        update();
        event->accept();
        return;
    }
    int hovered = -1;
    int hoveredNoise = -1;
    if (m_available) {
        const double left = leftMargin;
        const double plotWidth = std::max(100.0, width() - leftMargin - rightMargin);
        const auto geometry = layoutForWidth(width(), left, plotWidth);
        const QPointF point = event->position();
        double closestMarker = std::numeric_limits<double>::max();
        for (int i = 0; point.x() >= left && point.x() <= left + plotWidth && i < geometry.size(); ++i) {
            const auto &g = geometry[i];
            if (g.lane < 0) continue;
            const double laneTop = 63.0 + g.lane * laneHeight;
            const QRectF block(g.centerX - g.blockWidth / 2.0, laneTop + 2.0, g.blockWidth, 20.0);
            if (block.adjusted(-3, -3, 3, 3).contains(point)
                && std::abs(g.centerX - point.x()) < closestMarker) {
                closestMarker = std::abs(g.centerX - point.x());
                hovered = m_items[i].assignmentIndex;
            }
        }
        if (hovered < 0 && point.y() >= 48.0 && point.y() < height() - 12) {
            for (int i = 0; i < m_noiseRegions.size(); ++i) {
                const auto &region = m_noiseRegions[i];
                if (region.highMHz <= m_viewMinMHz || region.lowMHz >= m_viewMaxMHz) continue;
                const double x1 = leftMargin + (std::max(region.lowMHz, m_viewMinMHz) - m_viewMinMHz) / (m_viewMaxMHz - m_viewMinMHz) * plotWidth;
                const double x2 = leftMargin + (std::min(region.highMHz, m_viewMaxMHz) - m_viewMinMHz) / (m_viewMaxMHz - m_viewMinMHz) * plotWidth;
                if (point.x() >= x1 - 2.0 && point.x() <= std::max(x1 + 2.0, x2 + 2.0)) { hoveredNoise = i; break; }
            }
        }
    }
    if (hovered != m_hoveredAssignmentIndex || hoveredNoise != m_hoveredNoiseIndex) {
        m_hoveredAssignmentIndex = hovered;
        m_hoveredNoiseIndex = hoveredNoise;
        update();
        if (hovered >= 0) {
            const auto item = std::find_if(m_items.cbegin(), m_items.cend(), [hovered](const PlottedAssignment &p) { return p.assignmentIndex == hovered; });
            if (item != m_items.cend()) QToolTip::showText(event->globalPosition().toPoint(), item->label, this);
        } else if (hoveredNoise >= 0) {
            const auto &region = m_noiseRegions[hoveredNoise];
            QToolTip::showText(event->globalPosition().toPoint(),
                tr("Elevated RF energy · estimated width %1 kHz · peak %2 dBFS")
                    .arg((region.highMHz - region.lowMHz) * 1000.0, 0, 'f', 1).arg(region.peakDb, 0, 'f', 1), this);
        } else QToolTip::hideText();
    }
    setCursor((m_viewMaxMHz - m_viewMinMHz < m_maxMHz - m_minMHz) ? Qt::OpenHandCursor
              : hovered >= 0 ? Qt::PointingHandCursor : hoveredNoise >= 0 ? Qt::WhatsThisCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void BandPlanWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_viewMaxMHz - m_viewMinMHz < m_maxMHz - m_minMHz) {
        m_dragging = true;
        m_dragged = false;
        m_dragStart = event->position();
        m_dragStartMinMHz = m_viewMinMHz;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void BandPlanWidget::mouseReleaseEvent(QMouseEvent *event) {
    const bool wasDragging = m_dragging;
    m_dragging = false;
    if (wasDragging) setCursor(Qt::OpenHandCursor);
    if (wasDragging && m_dragged) { event->accept(); return; }
    if (event->button() == Qt::LeftButton && m_available) {
        const double left = leftMargin;
        const double plotWidth = std::max(100.0, width() - leftMargin - rightMargin);
        const auto geometry = layoutForWidth(width(), left, plotWidth);
        const QPointF point = event->position();
        int clickedItem = -1;
        double closestMarker = std::numeric_limits<double>::max();
        for (int i = 0; point.x() >= left && point.x() <= left + plotWidth && i < geometry.size(); ++i) {
            const auto &g = geometry[i];
            if (g.lane < 0) continue;
            const double laneTop = 63.0 + g.lane * laneHeight;
            const QRectF block(g.centerX - g.blockWidth / 2.0, laneTop + 2.0, g.blockWidth, 20.0);
            if (block.adjusted(-3, -3, 3, 3).contains(point)
                && std::abs(g.centerX - point.x()) < closestMarker) {
                clickedItem = i;
                closestMarker = std::abs(g.centerX - point.x());
            }
        }
        if (clickedItem >= 0) {
            emit assignmentClicked(m_items[clickedItem].assignmentIndex);
            event->accept();
            return;
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void BandPlanWidget::wheelEvent(QWheelEvent *event) {
    if (!m_available || m_maxMHz <= m_minMHz) { QWidget::wheelEvent(event); return; }
    const double fullSpan = m_maxMHz - m_minMHz;
    const double oldSpan = m_viewMaxMHz - m_viewMinMHz;
    const double newSpan = std::clamp(oldSpan * std::pow(1.2, -event->angleDelta().y() / 120.0), fullSpan / 100.0, fullSpan);
    if (std::abs(newSpan - oldSpan) < 1e-9) { event->accept(); return; }
    const double fraction = std::clamp((event->position().x() - leftMargin) / std::max(100.0, width() - leftMargin - rightMargin), 0.0, 1.0);
    const double anchorMHz = m_viewMinMHz + fraction * oldSpan;
    m_viewMinMHz = std::clamp(anchorMHz - fraction * newSpan, m_minMHz, m_maxMHz - newSpan);
    m_viewMaxMHz = m_viewMinMHz + newSpan;
    update();
    event->accept();
}

void BandPlanWidget::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().base());
    if (!m_available) {
        painter.setPen(palette().text().color());
        painter.drawText(rect().adjusted(24, 12, -24, -12), Qt::AlignCenter, m_title);
        return;
    }
    const double left = leftMargin;
    const double plotWidth = std::max(100.0, width() - leftMargin - rightMargin);
    const double axisY = 48.0;
    painter.setPen(palette().text().color());
    QFont titleFont = font(); titleFont.setBold(true); titleFont.setPointSize(titleFont.pointSize() + 1);
    painter.setFont(titleFont);
    painter.drawText(QRectF(left, 8, plotWidth, 26), Qt::AlignVCenter | Qt::AlignLeft, m_title);
    painter.setFont(font());
    painter.setPen(palette().mid().color());
    painter.drawText(QRectF(left, 8, plotWidth, 26), Qt::AlignVCenter | Qt::AlignRight,
        QStringLiteral("%1–%2 MHz").arg(m_minMHz, 0, 'f', 1).arg(m_maxMHz, 0, 'f', 1));

    const double span = m_viewMaxMHz - m_viewMinMHz;
    const int tickPrecision = span < 10.0 ? 3 : 1;
    painter.setPen(QPen(palette().mid().color(), 1));
    painter.drawLine(QPointF(left, axisY), QPointF(left + plotWidth, axisY));
    const int ticks = std::clamp(int(plotWidth / 150.0), 3, 9);
    for (int i = 0; i <= ticks; ++i) {
        const double x = left + plotWidth * i / ticks;
        const double mhz = m_viewMinMHz + span * i / ticks;
        painter.setPen(QPen(palette().mid().color(), 1));
        painter.drawLine(QPointF(x, axisY - 4), QPointF(x, height() - 12));
        painter.setPen(palette().text().color());
        painter.drawText(QRectF(x - 38, 27, 76, 17), Qt::AlignHCenter | Qt::AlignVCenter, QString::number(mhz, 'f', tickPrecision));
    }

    for (const auto &region : m_restrictedRegionsMHz) {
        if (region.second <= m_viewMinMHz || region.first >= m_viewMaxMHz) continue;
        const double x1 = left + (std::max(region.first, m_viewMinMHz) - m_viewMinMHz) / span * plotWidth;
        const double x2 = left + (std::min(region.second, m_viewMaxMHz) - m_viewMinMHz) / span * plotWidth;
        const QRectF restrictedRect(x1, axisY + 1, std::max(2.0, x2 - x1), height() - axisY - 13);
        painter.fillRect(restrictedRect, QBrush(QColor(220, 35, 45, 60), Qt::BDiagPattern));
        painter.setPen(QPen(QColor(200, 20, 30, 210), 1));
        painter.drawRect(restrictedRect);
    }

    for (const auto &region : m_noiseRegions) {
        if (region.highMHz <= m_viewMinMHz || region.lowMHz >= m_viewMaxMHz) continue;
        const double x1 = left + (std::max(region.lowMHz, m_viewMinMHz) - m_viewMinMHz) / span * plotWidth;
        const double x2 = left + (std::min(region.highMHz, m_viewMaxMHz) - m_viewMinMHz) / span * plotWidth;
        const QRectF noiseRect(x1, axisY + 1, std::max(2.0, x2 - x1), height() - axisY - 13);
        painter.fillRect(noiseRect, QColor(255, 210, 20, 115));
        painter.setPen(QPen(QColor(225, 160, 0, 220), 1));
        painter.drawRect(noiseRect);
    }

    if (m_items.isEmpty()) {
        painter.setPen(palette().mid().color());
        painter.drawText(QRectF(left, 66, plotWidth, 30), Qt::AlignCenter, tr("No RF assignments in this band"));
        return;
    }

    const auto geometry = layoutForWidth(width(), left, plotWidth);
    painter.save();
    painter.setClipRect(QRectF(left, axisY, plotWidth, height() - axisY));
    for (int i = 0; i < m_items.size(); ++i) {
        const auto &item = m_items[i];
        const auto &g = geometry[i];
        if (g.lane < 0) continue;
        const double laneTop = 63.0 + g.lane * laneHeight;
        const double blockY = laneTop + 2.0;
        const QRectF block(g.centerX - g.blockWidth / 2.0, blockY, g.blockWidth, 20.0);
        const QColor color(70, 135, 205);
        const bool selected = item.assignmentIndex == m_selectedAssignmentIndex;
        const bool hovered = item.assignmentIndex == m_hoveredAssignmentIndex;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color.darker(112));
        painter.drawRoundedRect(block, 2.0, 2.0);
        if (selected || hovered) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(selected ? palette().highlight().color() : color.darker(150), selected ? 3 : 2));
            painter.drawRoundedRect(block.adjusted(-2, -2, 2, 2), 3.0, 3.0);
        }
    }
    painter.restore();
}
