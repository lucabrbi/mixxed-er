#include "widget/wgradientdisc.h"

#include <QFontDatabase>
#include <QApplication>
#include <QConicalGradient>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

#include "mixer/basetrackplayer.h"
#include "moc_wgradientdisc.cpp"
#include "skin/legacy/skincontext.h"
#include "track/track.h"
#include "util/dnd.h"
#include "util/fpclassify.h"
#include "util/math.h"
#include "waveform/visualplayposition.h"

namespace {

constexpr int kFrameIntervalMillis = 16;
// 33 1/3 rpm
constexpr double kRotationsPerSecond = 100.0 / 3.0 / 60.0;
constexpr int kTickCount = 120;
constexpr double kTitleGutter = 40;
constexpr double kRing = 24;
// How far the grain may push a colour channel up or down
constexpr int kGrainStrength = 9;

// The system font, so that the numerals match the rest of macOS
QFont displayFont(double pixelSize, QFont::Weight weight) {
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPixelSize(static_cast<int>(pixelSize));
    font.setWeight(weight);
    return font;
}

QColor colorFromNode(const QDomNode& node,
        const SkinContext& context,
        const QString& name,
        const QColor& fallback) {
    QString value;
    if (context.hasNodeSelectString(node, name, &value)) {
        const QColor color(value.trimmed());
        if (color.isValid()) {
            return color;
        }
    }
    return fallback;
}

QString formatTime(double seconds) {
    const int total = static_cast<int>(std::max(0.0, seconds));
    const int minutes = total / 60;
    return QStringLiteral("%1:%2")
            .arg(minutes)
            .arg(total % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

WGradientDisc::WGradientDisc(QWidget* pParent,
        const QString& group,
        UserSettingsPointer pConfig,
        BaseTrackPlayer* pPlayer)
        : WWidget(pParent),
          m_group(group),
          m_pConfig(pConfig),
          m_pPlayer(pPlayer),
          m_pVisualPlayPos(VisualPlayPosition::getVisualPlayPosition(group)),
          m_trackSamples(group, QStringLiteral("track_samples")),
          m_trackSampleRate(group, QStringLiteral("track_samplerate")),
          m_rateRatio(group, QStringLiteral("rate_ratio")),
          m_play(group, QStringLiteral("play")),
          m_vuMeter(group, QStringLiteral("vu_meter")),
          m_endOfTrack(group, QStringLiteral("end_of_track")),
          m_scratchEnable(group, QStringLiteral("scratch_position_enable")),
          m_scratchPosition(group, QStringLiteral("scratch_position")),
          m_gradient({QColor(0xff, 0x2d, 0x2d), QColor(0xa9, 0xb8, 0xff)}),
          m_textColor(Qt::white),
          m_mutedColor(0x8a, 0x8a, 0x92),
          m_accentColor(0xff, 0x5a, 0x1f),
          m_tickColor(0x2c, 0x2c, 0x33),
          m_hubColor(0x0b, 0x0b, 0x0d),
          m_warningColor(0xff, 0x4d, 0x6d),
          m_mirrored(false),
          m_radius(0),
          m_lastPosition(-1),
          m_vu(0),
          m_lastPlaying(false),
          m_scratching(false),
          m_lastTheta(0),
          m_scratchDegrees(0) {
    setAcceptDrops(true);
    setCursor(Qt::OpenHandCursor);

    connect(m_pPlayer, &BaseTrackPlayer::newTrackLoaded, this, &WGradientDisc::slotLoadTrack);
    connect(m_pPlayer, &BaseTrackPlayer::loadingTrack, this, &WGradientDisc::slotLoadingTrack);
    slotLoadTrack(m_pPlayer->getLoadedTrack());

    connect(&m_timer, &QTimer::timeout, this, &WGradientDisc::slotTick);
    m_timer.start(kFrameIntervalMillis);
}

void WGradientDisc::setup(const QDomNode& node, const SkinContext& context) {
    QString gradient;
    if (context.hasNodeSelectString(node, QStringLiteral("Gradient"), &gradient)) {
        QVector<QColor> colors;
        const QStringList names = gradient.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString& name : names) {
            const QColor color(name.trimmed());
            if (color.isValid()) {
                colors.append(color);
            }
        }
        if (colors.size() >= 2) {
            m_gradient = colors;
        }
    }
    m_textColor = colorFromNode(node, context, QStringLiteral("TextColor"), m_textColor);
    m_mutedColor = colorFromNode(node, context, QStringLiteral("MutedColor"), m_mutedColor);
    m_accentColor = colorFromNode(node, context, QStringLiteral("AccentColor"), m_accentColor);
    m_tickColor = colorFromNode(node, context, QStringLiteral("TickColor"), m_tickColor);
    m_hubColor = colorFromNode(node, context, QStringLiteral("HubColor"), m_hubColor);
    m_warningColor = colorFromNode(node, context, QStringLiteral("WarningColor"), m_warningColor);
    m_mirrored = context.selectBool(node, QStringLiteral("Mirrored"), false);
    renderDisc();
}

void WGradientDisc::slotLoadTrack(TrackPointer pTrack) {
    if (m_pTrack) {
        m_pTrack->disconnect(this);
    }
    m_pTrack = pTrack;
    if (m_pTrack) {
        // Follow edits to the title and artist while the track is loaded
        connect(m_pTrack.get(), &Track::changed, this, &WGradientDisc::slotTrackChanged);
    }
    update();
}

void WGradientDisc::slotLoadingTrack(TrackPointer pNewTrack, TrackPointer pOldTrack) {
    Q_UNUSED(pNewTrack);
    Q_UNUSED(pOldTrack);
    endScratch();
    slotLoadTrack(TrackPointer());
}

void WGradientDisc::slotTrackChanged() {
    update();
}

double WGradientDisc::trackSeconds() const {
    const double sampleRate = m_trackSampleRate.get();
    if (sampleRate <= 0) {
        return 0;
    }
    return m_trackSamples.get() / 2.0 / sampleRate;
}

double WGradientDisc::playPosition() const {
    if (!m_pTrack || m_pVisualPlayPos.isNull()) {
        return 0;
    }
    const double position = m_pVisualPlayPos->getEnginePlayPos();
    return util_isfinite(position) ? position : 0;
}

void WGradientDisc::slotTick() {
    if (!isVisible()) {
        return;
    }
    const double position = playPosition();
    const bool playing = m_play.toBool();
    // Fast attack, slow release
    const double vu = m_pTrack ? math_clamp(m_vuMeter.get(), 0.0, 1.0) : 0.0;
    const double smoothedVu = vu > m_vu ? vu : m_vu * 0.90;
    const bool vuMoved = std::abs(smoothedVu - m_vu) > 0.004;
    m_vu = smoothedVu < 0.004 ? 0.0 : smoothedVu;

    if (position != m_lastPosition || playing != m_lastPlaying || vuMoved) {
        m_lastPosition = position;
        m_lastPlaying = playing;
        update();
    }
}

void WGradientDisc::updateGeometryCache() {
    const double ring = kRing;
    const double availableWidth = width() - kTitleGutter - 2 * ring;
    const double availableHeight = height() - 2 * ring;
    m_radius = std::max(20.0, std::min(availableWidth, availableHeight) / 2.0);
    const double left = m_mirrored ? 0 : kTitleGutter;
    m_center = QPointF(left + (width() - kTitleGutter) / 2.0, height() / 2.0);
}

void WGradientDisc::renderDisc() {
    updateGeometryCache();
    const double dpr = devicePixelRatioF();
    const int size = static_cast<int>(std::ceil(m_radius * 2 * dpr));
    if (size <= 0) {
        return;
    }
    QImage disc(size, size, QImage::Format_ARGB32_Premultiplied);
    disc.fill(Qt::transparent);

    QPainter painter(&disc);
    painter.setRenderHint(QPainter::Antialiasing);
    // The seam between the last and the first colour sits at 12 o'clock.
    QConicalGradient gradient(size / 2.0, size / 2.0, 90);
    const int last = m_gradient.size() - 1;
    for (int i = 0; i <= last; ++i) {
        // Conical gradients run counter-clockwise
        gradient.setColorAt(1.0 - static_cast<double>(i) / last, m_gradient.at(i));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawEllipse(QRectF(0.5, 0.5, size - 1, size - 1));
    painter.end();

    // Film grain. A fixed seed keeps it stable when the window is resized.
    quint32 seed = 0x9e3779b9;
    for (int y = 0; y < size; ++y) {
        auto* pLine = reinterpret_cast<QRgb*>(disc.scanLine(y));
        for (int x = 0; x < size; ++x) {
            const QRgb pixel = pLine[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 0) {
                continue;
            }
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            const int noise = static_cast<int>(seed % (2 * kGrainStrength + 1)) - kGrainStrength;
            pLine[x] = qRgba(math_clamp(qRed(pixel) + noise, 0, alpha),
                    math_clamp(qGreen(pixel) + noise, 0, alpha),
                    math_clamp(qBlue(pixel) + noise, 0, alpha),
                    alpha);
        }
    }
    m_disc = disc;
}

void WGradientDisc::resizeEvent(QResizeEvent* pEvent) {
    Q_UNUSED(pEvent);
    renderDisc();
}

void WGradientDisc::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    if (m_disc.isNull()) {
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::TextAntialiasing);

    const bool loaded = static_cast<bool>(m_pTrack);
    const double position = playPosition();
    const double seconds = position * trackSeconds();

    // Halo that breathes with the level of the deck
    if (m_vu > 0) {
        const double haloRadius = m_radius + kRing;
        QColor inner = m_accentColor;
        inner.setAlphaF(static_cast<float>(0.34 * m_vu));
        QColor outer = m_accentColor;
        outer.setAlpha(0);
        QRadialGradient halo(m_center, haloRadius);
        halo.setColorAt(m_radius / haloRadius - 0.02, inner);
        halo.setColorAt(1.0, outer);
        painter.setPen(Qt::NoPen);
        painter.setBrush(halo);
        painter.drawEllipse(m_center, haloRadius, haloRadius);
    }

    drawTickRing(&painter, loaded ? position : 0);

    // The platter
    painter.save();
    painter.translate(m_center);
    painter.rotate(std::fmod(seconds * kRotationsPerSecond * 360.0, 360.0));
    painter.setOpacity(loaded ? (m_play.toBool() || m_scratching ? 1.0 : 0.88) : 0.16);
    painter.drawImage(QRectF(-m_radius, -m_radius, 2 * m_radius, 2 * m_radius), m_disc);
    painter.restore();

    if (loaded) {
        // A still, soft shadow in the middle keeps the time readable on every
        // colour that passes underneath it.
        QRadialGradient shade(m_center, m_radius * 0.92);
        shade.setColorAt(0.0, QColor(0, 0, 0, 104));
        shade.setColorAt(0.45, QColor(0, 0, 0, 72));
        shade.setColorAt(1.0, QColor(0, 0, 0, 0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(shade);
        painter.drawEllipse(m_center, m_radius, m_radius);
    }

    drawTitle(&painter);
    drawTime(&painter, position);
}

void WGradientDisc::drawTickRing(QPainter* pPainter, double position) const {
    const int lit = static_cast<int>(math_clamp(position, 0.0, 1.0) * kTickCount);
    pPainter->save();
    pPainter->translate(m_center);
    const QPen litPen(m_accentColor, 1.2, Qt::SolidLine, Qt::FlatCap);
    const QPen dimPen(m_tickColor, 1.0, Qt::SolidLine, Qt::FlatCap);
    const double outer = m_radius + 11;
    for (int i = 0; i < kTickCount; ++i) {
        const bool major = i % 10 == 0;
        pPainter->setPen(m_pTrack && i <= lit ? litPen : dimPen);
        pPainter->drawLine(QPointF(0, -outer),
                QPointF(0, -(m_radius + (major ? 5 : 7.5))));
        pPainter->rotate(360.0 / kTickCount);
    }
    pPainter->restore();
}

void WGradientDisc::drawTitle(QPainter* pPainter) const {
    const QFont titleFont = displayFont(17, QFont::DemiBold);
    const QFont artistFont = displayFont(12, QFont::Normal);

    QString title = tr("Drop a track");
    QString artist;
    if (m_pTrack) {
        title = m_pTrack->getTitle();
        if (title.isEmpty()) {
            title = m_pTrack->getFileInfo().fileName();
        }
        artist = m_pTrack->getArtist();
    }

    // Reads upwards along the outer edge of the deck
    const double available = height() - 28;
    pPainter->save();
    pPainter->translate(m_mirrored ? width() - kTitleGutter : 0, height() - 14);
    pPainter->rotate(-90);
    pPainter->setFont(titleFont);
    pPainter->setPen(m_pTrack ? m_textColor : m_mutedColor);
    pPainter->drawText(QPointF(0, 16),
            QFontMetricsF(titleFont).elidedText(title, Qt::ElideRight, available));
    pPainter->setFont(artistFont);
    pPainter->setPen(m_mutedColor);
    pPainter->drawText(QPointF(0, 33),
            QFontMetricsF(artistFont).elidedText(artist, Qt::ElideRight, available));
    pPainter->restore();
}

void WGradientDisc::drawTime(QPainter* pPainter, double position) const {
    if (!m_pTrack) {
        return;
    }
    const double rate = m_rateRatio.get() > 0 ? m_rateRatio.get() : 1.0;
    const double total = trackSeconds() / rate;
    const double elapsed = total * position;

    QFont timeFont = displayFont(math_clamp(m_radius * 0.60, 24.0, 84.0), QFont::Thin);
    timeFont.setLetterSpacing(QFont::PercentageSpacing, 97);
    const QFontMetricsF timeMetrics(timeFont);
    const double capHeight = timeMetrics.capHeight();
    const double baseline = m_center.y() + capHeight / 2.0;

    pPainter->setFont(timeFont);
    pPainter->setPen(Qt::white);
    pPainter->drawText(QRectF(m_center.x() - m_radius,
                               baseline - timeMetrics.ascent(),
                               2 * m_radius,
                               timeMetrics.height()),
            Qt::AlignHCenter | Qt::AlignTop,
            formatTime(elapsed));

    const QFont remainingFont = displayFont(13, QFont::Medium);
    pPainter->setFont(remainingFont);
    pPainter->setPen(m_endOfTrack.toBool() ? m_warningColor : QColor(255, 255, 255, 190));
    pPainter->drawText(QRectF(m_center.x() - m_radius,
                               baseline + m_radius * 0.13,
                               2 * m_radius,
                               18),
            Qt::AlignHCenter | Qt::AlignTop,
            QStringLiteral("\u2212") + formatTime(total - elapsed));
}

double WGradientDisc::angleAt(const QPointF& point) const {
    const QPointF delta = point - m_center;
    return std::atan2(delta.x(), -delta.y()) * 180.0 / M_PI;
}

void WGradientDisc::mousePressEvent(QMouseEvent* pEvent) {
    if (!m_pTrack || pEvent->button() != Qt::LeftButton) {
        return;
    }
    const QPointF delta = pEvent->position() - m_center;
    if (std::hypot(delta.x(), delta.y()) > m_radius) {
        return;
    }
    m_lastTheta = angleAt(pEvent->position());
    m_scratchDegrees = 0;
    m_scratching = true;
    m_scratchPosition.set(0);
    m_scratchEnable.set(1);
    setCursor(Qt::ClosedHandCursor);
    update();
}

void WGradientDisc::mouseMoveEvent(QMouseEvent* pEvent) {
    if (!m_scratching) {
        return;
    }
    const double theta = angleAt(pEvent->position());
    double step = theta - m_lastTheta;
    // Crossing 6 o'clock flips the sign of the angle
    if (step > 180) {
        step -= 360;
    } else if (step < -180) {
        step += 360;
    }
    m_lastTheta = theta;
    m_scratchDegrees += step;
    const double seconds = m_scratchDegrees / 360.0 / kRotationsPerSecond;
    m_scratchPosition.set(seconds * m_trackSampleRate.get() * 2.0);
}

void WGradientDisc::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton) {
        endScratch();
    }
}

void WGradientDisc::hideEvent(QHideEvent* pEvent) {
    Q_UNUSED(pEvent);
    endScratch();
}

void WGradientDisc::endScratch() {
    if (!m_scratching) {
        return;
    }
    m_scratching = false;
    m_scratchEnable.set(0);
    setCursor(Qt::OpenHandCursor);
    update();
}

void WGradientDisc::dragEnterEvent(QDragEnterEvent* pEvent) {
    DragAndDropHelper::handleTrackDragEnterEvent(pEvent, m_group, m_pConfig);
}

void WGradientDisc::dropEvent(QDropEvent* pEvent) {
    DragAndDropHelper::handleTrackDropEvent(pEvent, *this, m_group, m_pConfig);
}
