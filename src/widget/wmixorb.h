#pragma once

#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QTimer>
#include <array>

#include "control/pollingcontrolproxy.h"
#include "widget/wwidget.h"

class QDomNode;
class SkinContext;

/// A grainy sunrise that shows the mix: it leans towards the side the
/// crossfader is on, takes on the colours of that deck and its horizon swells
/// with the main output level.
class WMixOrb : public WWidget {
    Q_OBJECT
  public:
    explicit WMixOrb(QWidget* pParent);
    ~WMixOrb() override = default;

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void resizeEvent(QResizeEvent* pEvent) override;

  private slots:
    void slotTick();

  private:
    void renderField();
    void renderGrain();

    // sky, horizon, core
    using Palette = std::array<QColor, 3>;
    static void parsePalette(const QString& value, Palette* pPalette);

    PollingControlProxy m_crossfader;
    PollingControlProxy m_mainVu;
    QTimer m_timer;
    Palette m_left;
    Palette m_right;
    QColor m_textColor;
    double m_cornerRadius;

    double m_lean;
    double m_level;
    QImage m_field;
    QPixmap m_grain;
};
