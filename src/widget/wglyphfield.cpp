#include "widget/wglyphfield.h"

#include <QFont>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_wglyphfield.cpp"
#include "skin/legacy/skincontext.h"
#include "track/track.h"
#include "util/math.h"
#include "waveform/visualplayposition.h"
#include "waveform/waveform.h"

namespace {

constexpr int kActiveIntervalMillis = 40;
constexpr int kIdleIntervalMillis = 100;
constexpr int kGlyphSetCount = 6;
constexpr double kSecondsPerColumn = 0.045;

const QString kConfigGroup = QStringLiteral("[MixxedEr]");
const QString kAsciiRamp = QStringLiteral(".:-=+*#%@");
const QString kHexDigits = QStringLiteral("0123456789abcdef");

double smoothstep(double low, double high, double value) {
    const double x = math_clamp((value - low) / (high - low), 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

quint32 hash(int x, int y, int z) {
    quint32 h = static_cast<quint32>(x) * 374761393u +
            static_cast<quint32>(y) * 668265263u +
            static_cast<quint32>(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

double lattice(int x, int y, int z) {
    return hash(x, y, z) / 4294967295.0;
}

/// Smooth 3D value noise in 0..1
double noise(double x, double y, double z) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const int zi = static_cast<int>(std::floor(z));
    const double u = smoothstep(0, 1, x - xi);
    const double v = smoothstep(0, 1, y - yi);
    const double w = smoothstep(0, 1, z - zi);
    const auto mix = [](double a, double b, double t) {
        return a + (b - a) * t;
    };
    const double front = mix(mix(lattice(xi, yi, zi), lattice(xi + 1, yi, zi), u),
            mix(lattice(xi, yi + 1, zi), lattice(xi + 1, yi + 1, zi), u),
            v);
    const double back = mix(mix(lattice(xi, yi, zi + 1), lattice(xi + 1, yi, zi + 1), u),
            mix(lattice(xi, yi + 1, zi + 1), lattice(xi + 1, yi + 1, zi + 1), u),
            v);
    return mix(front, back, w);
}

QVector<QColor> parsePalette(const QString& value) {
    QVector<QColor> palette;
    const QStringList names = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& name : names) {
        const QColor color(name.trimmed());
        if (color.isValid()) {
            palette.append(color);
        }
    }
    return palette;
}

} // namespace

WGlyphField::Source::Source(const QString& group, BaseTrackPlayer* pPlayer)
        : pPlayer(pPlayer),
          pVisualPlayPos(VisualPlayPosition::getVisualPlayPosition(group)),
          play(group, QStringLiteral("play")),
          volume(group, QStringLiteral("volume")),
          trackSampleRate(group, QStringLiteral("track_samplerate")),
          palette({QColor(0x2a, 0x2a, 0x30),
                  QColor(0x55, 0x4a, 0x7a),
                  QColor(0x8f, 0xa3, 0xd9),
                  QColor(0xc9, 0xb6, 0xff)}) {
}

WGlyphField::WGlyphField(QWidget* pParent,
        UserSettingsPointer pConfig,
        PlayerManager* pPlayerManager)
        : WWidget(pParent),
          m_pConfig(pConfig),
          m_pPlayerManager(pPlayerManager),
          m_glyphSetKey(kConfigGroup, QStringLiteral("glyph_set")),
          m_glyphSet(GlyphSet::Dots),
          m_time(0),
          m_columns(0),
          m_rows(4),
          m_cellWidth(9),
          m_cellHeight(9) {
    setCursor(Qt::PointingHandCursor);
    connect(&m_timer, &QTimer::timeout, this, &WGlyphField::slotTick);
    m_timer.start(kIdleIntervalMillis);
}

void WGlyphField::setup(const QDomNode& node, const SkinContext& context) {
    const QString name = context.selectString(node, QStringLiteral("Name"));
    if (!name.isEmpty()) {
        m_glyphSetKey = ConfigKey(kConfigGroup, QStringLiteral("glyph_set_") + name);
    }
    const int defaultSet = context.selectInt(node, QStringLiteral("GlyphSet"));
    m_glyphSet = static_cast<GlyphSet>(math_clamp(
            m_pConfig->getValue(m_glyphSetKey, defaultSet), 0, kGlyphSetCount - 1));

    int rows = 0;
    if (context.hasNodeSelectInt(node, QStringLiteral("Rows"), &rows) && rows > 0) {
        m_rows = rows;
    }

    m_sources.clear();
    const QStringList groups =
            context.selectString(node, QStringLiteral("Groups"))
                    .split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& entry : groups) {
        const QString group = entry.trimmed();
        BaseTrackPlayer* pPlayer = m_pPlayerManager->getPlayer(group);
        if (!pPlayer) {
            continue;
        }
        auto pSource = std::make_unique<Source>(group, pPlayer);
        const QVector<QColor> palette = parsePalette(context.selectString(
                node, QStringLiteral("Palette%1").arg(m_sources.size() + 1)));
        if (palette.size() >= 2) {
            pSource->palette = palette;
        }
        m_sources.push_back(std::move(pSource));
    }
    updateGrid();
}

void WGlyphField::updateGrid() {
    m_cellHeight = static_cast<double>(height()) / m_rows;
    // Cells are a little narrower than tall, like characters in a terminal
    m_cellWidth = std::max(4.0, m_cellHeight * 0.78);
    m_columns = std::max(1, static_cast<int>(width() / m_cellWidth));
    m_cells.assign(static_cast<size_t>(m_columns) * m_rows, Cell());
    m_glyphCache.clear();
    updateLevels();
}

void WGlyphField::resizeEvent(QResizeEvent* pEvent) {
    Q_UNUSED(pEvent);
    updateGrid();
}

void WGlyphField::slotTick() {
    if (!isVisible()) {
        return;
    }
    m_time += m_timer.interval() / 1000.0;
    const bool active = updateLevels();
    const int interval = active ? kActiveIntervalMillis : kIdleIntervalMillis;
    if (m_timer.interval() != interval) {
        m_timer.setInterval(interval);
    }
    update();
}

bool WGlyphField::updateLevels() {
    struct Reading {
        ConstWaveformPointer pWaveform;
        double center = 0;
        double step = 0;
        double gain = 0;
    };
    std::vector<Reading> readings(m_sources.size());
    bool active = false;
    for (size_t i = 0; i < m_sources.size(); ++i) {
        const Source& source = *m_sources[i];
        const TrackPointer pTrack = source.pPlayer->getLoadedTrack();
        if (!pTrack || source.pVisualPlayPos.isNull()) {
            continue;
        }
        Reading& reading = readings[i];
        reading.pWaveform = pTrack->getWaveform();
        if (!reading.pWaveform || reading.pWaveform->getDataSize() <= 2) {
            reading.pWaveform.reset();
            continue;
        }
        const bool playing = source.play.toBool();
        active = active || playing;
        reading.center = source.pVisualPlayPos->getEnginePlayPos() * reading.pWaveform->getDataSize() / 2;
        // Visual samples per second of audio
        const double audioVisualRatio = reading.pWaveform->getAudioVisualRatio();
        reading.step = audioVisualRatio > 0
                ? source.trackSampleRate.get() / audioVisualRatio * kSecondsPerColumn
                : 0;
        const double volume = math_clamp(source.volume.get(), 0.0, 1.0);
        reading.gain = playing ? 0.35 + 0.65 * volume : 0.3;
    }

    for (int column = 0; column < m_columns; ++column) {
        const double across = m_columns > 1
                ? static_cast<double>(column) / (m_columns - 1)
                : 0.5;
        const double edge = smoothstep(0, 0.08, across) * smoothstep(0, 0.08, 1 - across);
        for (int row = 0; row < m_rows; ++row) {
            // 0 is the bottom row
            const double band = m_rows > 1
                    ? 1.0 - static_cast<double>(row) / (m_rows - 1)
                    : 0.0;
            Cell cell;
            // Slow drifting clouds, so the field is never quite empty
            const double cloud = noise(column * 0.14, row * 0.55, m_time * 0.22);
            cell.level = static_cast<float>(0.42 * smoothstep(0.52, 0.95, cloud) * edge);
            cell.source = m_sources.size() > 1 && across > 0.5 ? 1 : 0;

            for (size_t i = 0; i < readings.size(); ++i) {
                const Reading& reading = readings[i];
                if (!reading.pWaveform) {
                    continue;
                }
                const int frame = static_cast<int>(
                        reading.center + (column - m_columns / 2) * reading.step);
                const int index = frame * 2;
                if (index < 0 || index + 1 >= reading.pWaveform->getDataSize()) {
                    continue;
                }
                const WaveformFilteredData& left = reading.pWaveform->get(index).filtered;
                const WaveformFilteredData& right = reading.pWaveform->get(index + 1).filtered;
                const double low = std::max(left.low, right.low) / 255.0;
                const double mid = std::max(left.mid, right.mid) / 255.0;
                const double high = std::max(left.high, right.high) / 255.0;
                const double energy = low * std::max(0.0, 1 - 1.6 * band) +
                        mid * std::max(0.0, 1 - std::abs(2.2 * band - 1.0)) +
                        high * std::max(0.0, 2.0 * band - 0.8);
                const double texture = 0.62 + 0.6 * noise(frame * 0.02, row * 0.9, i * 7.0);
                const double level = std::pow(math_clamp(energy, 0.0, 1.0), 0.75) *
                        texture * reading.gain * edge;
                if (level > cell.level) {
                    cell.level = static_cast<float>(std::min(1.0, level));
                    cell.source = static_cast<int>(i);
                }
            }
            m_cells[static_cast<size_t>(row) * m_columns + column] = cell;
        }
    }
    return active;
}

QColor WGlyphField::colorFor(const Cell& cell) const {
    if (m_sources.empty()) {
        return QColor(0x55, 0x55, 0x5c);
    }
    const QVector<QColor>& palette = m_sources[cell.source]->palette;
    const int index = static_cast<int>(cell.level * palette.size());
    return palette.at(std::min(index, static_cast<int>(palette.size()) - 1));
}

void WGlyphField::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const double offset = (width() - m_columns * m_cellWidth) / 2.0;
    for (int row = 0; row < m_rows; ++row) {
        for (int column = 0; column < m_columns; ++column) {
            const Cell& cell = m_cells[static_cast<size_t>(row) * m_columns + column];
            const QRectF rect(offset + column * m_cellWidth,
                    row * m_cellHeight,
                    m_cellWidth,
                    m_cellHeight);
            drawCell(&painter, rect, cell, column, row);
        }
    }
}

void WGlyphField::drawCell(QPainter* pPainter,
        const QRectF& rect,
        const Cell& cell,
        int column,
        int row) {
    const double level = cell.level;
    const QColor color = colorFor(cell);
    const double unit = std::min(rect.width(), rect.height());

    switch (m_glyphSet) {
    case GlyphSet::Dots: {
        if (level < 0.03 && (column + row) % 3 != 0) {
            return;
        }
        const double radius = level < 0.12 ? 0.7
                : level < 0.3              ? unit * 0.2
                                           : unit * 0.46;
        pPainter->setPen(Qt::NoPen);
        pPainter->setBrush(color);
        pPainter->drawEllipse(rect.center(), radius, radius);
        return;
    }
    case GlyphSet::Rings: {
        const double radius = level < 0.12 ? 0.7 : unit * 0.40;
        if (level < 0.03 && (column + row) % 3 != 0) {
            return;
        }
        if (level < 0.12 || level > 0.62) {
            pPainter->setPen(Qt::NoPen);
            pPainter->setBrush(color);
        } else {
            pPainter->setPen(QPen(color, 1));
            pPainter->setBrush(Qt::NoBrush);
        }
        pPainter->drawEllipse(rect.center(), radius, radius);
        if (level > 0.34 && level <= 0.62) {
            pPainter->drawEllipse(rect.center(), radius * 0.45, radius * 0.45);
        }
        return;
    }
    case GlyphSet::Bars: {
        const double barHeight = std::max(1.0, std::round(level * 8) / 8 * rect.height());
        pPainter->fillRect(QRectF(rect.left(),
                                   rect.bottom() - barHeight,
                                   rect.width() + 0.4,
                                   barHeight),
                color);
        return;
    }
    case GlyphSet::Shade: {
        if (level < 0.06) {
            return;
        }
        if (level > 0.6) {
            pPainter->fillRect(rect.adjusted(0, 0, 0.4, 0.4), color);
            return;
        }
        // Dithered blocks
        const double pitch = 3;
        const double size = level < 0.22 ? 0.9 : level < 0.4 ? 1.4 : 2.0;
        for (double y = rect.top() + 1; y < rect.bottom() - 0.5; y += pitch) {
            for (double x = rect.left() + 1; x < rect.right() - 0.5; x += pitch) {
                pPainter->fillRect(QRectF(x, y, size, size), color);
            }
        }
        return;
    }
    case GlyphSet::Ascii: {
        if (level < 0.02) {
            return;
        }
        const int index = std::min(static_cast<int>(level * kAsciiRamp.size()),
                static_cast<int>(kAsciiRamp.size()) - 1);
        drawGlyph(pPainter, rect, kAsciiRamp.at(index), color);
        return;
    }
    case GlyphSet::Hex: {
        if (level < 0.05) {
            return;
        }
        // Digits change every so often, quicker where it is loud
        const int phase = static_cast<int>(m_time * (0.5 + 5 * level));
        const int digit = static_cast<int>(hash(column, row, phase) % 16);
        drawGlyph(pPainter, rect, kHexDigits.at(digit), color);
        return;
    }
    }
}

void WGlyphField::drawGlyph(
        QPainter* pPainter, const QRectF& rect, QChar glyph, const QColor& color) {
    const quint64 key = (static_cast<quint64>(glyph.unicode()) << 32) | color.rgba();
    auto it = m_glyphCache.find(key);
    if (it == m_glyphCache.end()) {
        const double dpr = devicePixelRatioF();
        QPixmap pixmap(static_cast<int>(std::ceil(rect.width() * dpr)),
                static_cast<int>(std::ceil(rect.height() * dpr)));
        pixmap.setDevicePixelRatio(dpr);
        pixmap.fill(Qt::transparent);
        QPainter glyphPainter(&pixmap);
        QFont font(QStringLiteral("Menlo"));
        font.setPixelSize(std::max(7, static_cast<int>(rect.height() * 1.12)));
        glyphPainter.setFont(font);
        glyphPainter.setPen(color);
        glyphPainter.drawText(QRectF(-4, -4, rect.width() + 8, rect.height() + 8),
                Qt::AlignCenter,
                QString(glyph));
        glyphPainter.end();
        it = m_glyphCache.insert(key, pixmap);
    }
    pPainter->drawPixmap(rect.topLeft(), it.value());
}

void WGlyphField::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {
        return;
    }
    const int next = (static_cast<int>(m_glyphSet) + 1) % kGlyphSetCount;
    m_glyphSet = static_cast<GlyphSet>(next);
    m_pConfig->setValue(m_glyphSetKey, next);
    m_glyphCache.clear();
    update();
}
