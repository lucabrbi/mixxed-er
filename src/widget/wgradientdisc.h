#pragma once

#include <QColor>
#include <QImage>
#include <QSharedPointer>
#include <QTimer>
#include <QVector>

#include "control/pollingcontrolproxy.h"
#include "preferences/usersettings.h"
#include "track/track_decl.h"
#include "widget/trackdroptarget.h"
#include "widget/wwidget.h"

class BaseTrackPlayer;
class QDomNode;
class SkinContext;
class VisualPlayPosition;

/// The Mixxed-er platter: a grainy conic gradient disc whose colour seam turns
/// like the marker sticker on a record. A ring of ticks around it shows the
/// position in the track, the time is set large over the disc and the title
/// runs up the left hand side.
///
/// Drag the disc to scratch, drop a track on it to load.
class WGradientDisc : public WWidget, public TrackDropTarget {
    Q_OBJECT
  public:
    WGradientDisc(QWidget* pParent,
            const QString& group,
            UserSettingsPointer pConfig,
            BaseTrackPlayer* pPlayer);
    ~WGradientDisc() override = default;

    void setup(const QDomNode& node, const SkinContext& context);

  public slots:
    void slotLoadTrack(TrackPointer pTrack);
    void slotLoadingTrack(TrackPointer pNewTrack, TrackPointer pOldTrack);

  signals:
    void trackDropped(const QString& filename, const QString& group) override;
    void cloneDeck(const QString& sourceGroup, const QString& targetGroup) override;

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void hideEvent(QHideEvent* pEvent) override;
    void dragEnterEvent(QDragEnterEvent* pEvent) override;
    void dropEvent(QDropEvent* pEvent) override;

  private slots:
    void slotTick();
    void slotTrackChanged();

  private:
    void updateGeometryCache();
    void renderDisc();
    void endScratch();
    double trackSeconds() const;
    double playPosition() const;
    double angleAt(const QPointF& point) const;
    void drawTickRing(QPainter* pPainter, double position) const;
    void drawTitle(QPainter* pPainter) const;
    void drawTime(QPainter* pPainter, double position) const;

    const QString m_group;
    const UserSettingsPointer m_pConfig;
    BaseTrackPlayer* const m_pPlayer;
    TrackPointer m_pTrack;

    QSharedPointer<VisualPlayPosition> m_pVisualPlayPos;
    PollingControlProxy m_trackSamples;
    PollingControlProxy m_trackSampleRate;
    PollingControlProxy m_rateRatio;
    PollingControlProxy m_play;
    PollingControlProxy m_vuMeter;
    PollingControlProxy m_endOfTrack;
    PollingControlProxy m_scratchEnable;
    PollingControlProxy m_scratchPosition;

    QTimer m_timer;

    QVector<QColor> m_gradient;
    QColor m_textColor;
    QColor m_mutedColor;
    QColor m_accentColor;
    QColor m_tickColor;
    QColor m_hubColor;
    QColor m_warningColor;

    // Cached rendering
    QImage m_disc;
    QPointF m_center;
    bool m_mirrored;
    double m_radius;

    // Last painted state, so that we only repaint when something moved
    double m_lastPosition;
    double m_vu;
    bool m_lastPlaying;

    // Scratching
    bool m_scratching;
    double m_lastTheta;
    double m_scratchDegrees;
};
