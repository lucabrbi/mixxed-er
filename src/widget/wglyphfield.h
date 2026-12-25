#pragma once

#include <QColor>
#include <QHash>
#include <QPixmap>
#include <QSharedPointer>
#include <QTimer>
#include <QVector>
#include <memory>
#include <vector>

#include "control/pollingcontrolproxy.h"
#include "preferences/usersettings.h"
#include "widget/wwidget.h"

class BaseTrackPlayer;
class PlayerManager;
class QDomNode;
class SkinContext;
class VisualPlayPosition;

/// A field of small glyphs driven by the music around the play position.
///
/// Columns are moments in time, rows are frequency bands (bass at the bottom).
/// The data comes from the analysed waveform of the loaded tracks. With more
/// than one deck every cell takes the colour of the deck that is loudest there.
/// Click to step through the glyph sets.
class WGlyphField : public WWidget {
    Q_OBJECT
  public:
    enum class GlyphSet {
        Dots,
        Ascii,
        Shade,
        Hex,
        Bars,
        Rings,
    };

    WGlyphField(QWidget* pParent,
            UserSettingsPointer pConfig,
            PlayerManager* pPlayerManager);
    ~WGlyphField() override = default;

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;

  private slots:
    void slotTick();

  private:
    struct Source {
        Source(const QString& group, BaseTrackPlayer* pPlayer);

        BaseTrackPlayer* pPlayer;
        QSharedPointer<VisualPlayPosition> pVisualPlayPos;
        PollingControlProxy play;
        PollingControlProxy volume;
        PollingControlProxy trackSampleRate;
        QVector<QColor> palette;
    };

    struct Cell {
        float level = 0;
        int source = 0;
    };

    void updateGrid();
    bool updateLevels();
    void drawCell(QPainter* pPainter,
            const QRectF& rect,
            const Cell& cell,
            int column,
            int row);
    void drawGlyph(QPainter* pPainter, const QRectF& rect, QChar glyph, const QColor& color);
    QColor colorFor(const Cell& cell) const;

    const UserSettingsPointer m_pConfig;
    PlayerManager* const m_pPlayerManager;
    std::vector<std::unique_ptr<Source>> m_sources;
    ConfigKey m_glyphSetKey;
    GlyphSet m_glyphSet;

    QTimer m_timer;
    double m_time;
    int m_columns;
    int m_rows;
    double m_cellWidth;
    double m_cellHeight;
    std::vector<Cell> m_cells;
    QHash<quint64, QPixmap> m_glyphCache;
};
