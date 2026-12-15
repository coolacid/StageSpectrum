#pragma once

#include "RfItem.h"
#include <QPointF>
#include <QWidget>

class QMouseEvent;
class QWheelEvent;

class BandPlanWidget : public QWidget {
    Q_OBJECT
public:
    struct NoiseRegion {
        double lowMHz = 0.0;
        double highMHz = 0.0;
        float peakDb = 0.0f;
    };
    explicit BandPlanWidget(QWidget *parent = nullptr);
    void setPlan(double minMHz, double maxMHz, const QString &title, const QVector<Assignment> &assignments);
    void setNoiseRegions(const QVector<NoiseRegion> &regions);
    void setRestrictedRegions(const QVector<QPair<double, double>> &regionsMHz);
    void setUnavailable(const QString &message);
    void setSelectedAssignmentIndex(int index);

signals:
    void assignmentClicked(int assignmentIndex);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    int heightForWidth(int width) const override;
    bool hasHeightForWidth() const override { return true; }

private:
    struct PlottedAssignment {
        Assignment assignment;
        int assignmentIndex = -1;
        double centerMHz = 0.0;
        double bandwidthMHz = 0.2;
        QString label;
    };
    struct Geometry {
        double centerX = 0.0;
        double blockWidth = 8.0;
        int lane = 0;
    };
    QVector<Geometry> layoutForWidth(int width, double left, double plotWidth) const;
    int laneCountForWidth(int width) const;

    QString m_title;
    double m_minMHz = 0.0;
    double m_maxMHz = 1.0;
    double m_viewMinMHz = 0.0;
    double m_viewMaxMHz = 1.0;
    QVector<PlottedAssignment> m_items;
    QVector<NoiseRegion> m_noiseRegions;
    QVector<QPair<double, double>> m_restrictedRegionsMHz;
    bool m_available = true;
    int m_selectedAssignmentIndex = -1;
    int m_hoveredAssignmentIndex = -1;
    int m_hoveredNoiseIndex = -1;
    QPointF m_dragStart;
    double m_dragStartMinMHz = 0.0;
    bool m_dragging = false;
    bool m_dragged = false;
};
