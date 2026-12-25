#include "widget/wmixorb.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "moc_wmixorb.cpp"
#include "skin/legacy/skincontext.h"
#include "util/math.h"

namespace {

constexpr int kFrameIntervalMillis = 40;
// The field is smooth, so a small image scaled up is all it takes.
constexpr int kFieldSize = 48;

double smoothstep(double value) {
    const double x = math_clamp(value, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

struct Rgb {
    double r;
    double g;
    double b;
};

Rgb toRgb(const QColor& color) {
    return {color.redF(), color.greenF(), color.blueF()};
}

Rgb mix(const Rgb& a, const Rgb& b, double t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

int toByte(double value) {
    return static_cast<int>(math_clamp(value, 0.0, 1.0) * 255.0 + 0.5);
}

} // namespace

WMixOrb::WMixOrb(QWidget* pParent)
        : WWidget(pParent),
          m_crossfader(QStringLiteral("[Master]"), QStringLiteral("crossfader")),
          m_mainVu(QStringLiteral("[Main]"), QStringLiteral("vu_meter")),
          m_left({QColor(0xff, 0xc4, 0x8f), QColor(0xff, 0x3d, 0x1f), QColor(0xf0, 0x6c, 0xb6)}),
          m_right({QColor(0xc9, 0xb6, 0xff), QColor(0x6a, 0x2c, 0xff), QColor(0x4c, 0xc4, 0xff)}),
          m_textColor(255, 255, 255, 210),
          m_cornerRadius(8),
          m_lean(0),
          m_level(0),
          m_field(kFieldSize, kFieldSize, QImage::Format_RGB32) {
    renderField();
    connect(&m_timer, &QTimer::timeout, this, &WMixOrb::slotTick);
    m_timer.start(kFrameIntervalMillis);
}

void WMixOrb::parsePalette(const QString& value, Palette* pPalette) {
    const QStringList names = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (names.size() != static_cast<int>(pPalette->size())) {
        return;
    }
    Palette palette;
    for (size_t i = 0; i < palette.size(); ++i) {
        palette[i] = QColor(names.at(static_cast<int>(i)).trimmed());
        if (!palette[i].isValid()) {
            return;
        }
    }
    *pPalette = palette;
}

void WMixOrb::setup(const QDomNode& node, const SkinContext& context) {
    parsePalette(context.selectString(node, QStringLiteral("LeftPalette")), &m_left);
    parsePalette(context.selectString(node, QStringLiteral("RightPalette")), &m_right);
    double radius = 0;
    if (context.hasNodeSelectDouble(node, QStringLiteral("CornerRadius"), &radius)) {
        m_cornerRadius = radius;
    }
    renderField();
}

void WMixOrb::slotTick() {
    if (!isVisible()) {
        return;
    }
    const double lean = math_clamp(m_crossfader.get(), -1.0, 1.0);
    const double level = math_clamp(m_mainVu.get(), 0.0, 1.0);
    const double nextLean = m_lean + (lean - m_lean) * 0.25;
    const double nextLevel = level > m_level ? level : m_level + (level - m_level) * 0.12;
    if (std::abs(nextLean - m_lean) < 0.001 && std::abs(nextLevel - m_level) < 0.001) {
        return;
    }
    m_lean = nextLean;
    m_level = nextLevel;
    renderField();
    update();
}

void WMixOrb::renderField() {
    const double blend = (m_lean + 1) / 2;
    const Rgb sky = mix(toRgb(m_left[0]), toRgb(m_right[0]), blend);
    const Rgb horizon = mix(toRgb(m_left[1]), toRgb(m_right[1]), blend);
    const Rgb core = mix(toRgb(m_left[2]), toRgb(m_right[2]), blend);
    const Rgb black = {0.05, 0.03, 0.05};

    const double centerX = 0.5 + 0.38 * m_lean;
    const double centerY = 1.08;
    const double radius = 0.60 + 0.12 * m_level;
    const double glow = 0.20 + 0.16 * m_level;

    for (int y = 0; y < kFieldSize; ++y) {
        auto* pLine = reinterpret_cast<QRgb*>(m_field.scanLine(y));
        const double v = (y + 0.5) / kFieldSize;
        for (int x = 0; x < kFieldSize; ++x) {
            const double u = (x + 0.5) / kFieldSize;
            const double distance = std::hypot((u - centerX) * 0.92, v - centerY);
            const double fromEdge = distance - radius;
            Rgb color;
            if (fromEdge >= 0) {
                // Above the horizon: hot at the rim, fading into the sky
                color = mix(horizon, sky, smoothstep(fromEdge / (glow * 2.2)));
                color = mix(black, color, smoothstep(0.35 + fromEdge / 0.10));
            } else {
                // Below it: night, with a glow coming up from the core
                color = mix(black, core, smoothstep((-fromEdge - 0.10) / 0.48));
                const double bleed = smoothstep(1 + fromEdge / 0.08) * 0.35;
                color = mix(color, horizon, bleed);
            }
            pLine[x] = qRgb(toByte(color.r), toByte(color.g), toByte(color.b));
        }
    }
}

void WMixOrb::renderGrain() {
    const double dpr = devicePixelRatioF();
    QImage grain(static_cast<int>(std::ceil(width() * dpr)),
            static_cast<int>(std::ceil(height() * dpr)),
            QImage::Format_ARGB32_Premultiplied);
    if (grain.isNull()) {
        return;
    }
    quint32 seed = 0x2545f491;
    for (int y = 0; y < grain.height(); ++y) {
        auto* pLine = reinterpret_cast<QRgb*>(grain.scanLine(y));
        for (int x = 0; x < grain.width(); ++x) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            const int alpha = static_cast<int>(seed & 0x1f);
            const int value = (seed & 0x100) ? alpha : 0;
            pLine[x] = qRgba(value, value, value, alpha);
        }
    }
    m_grain = QPixmap::fromImage(grain);
    m_grain.setDevicePixelRatio(dpr);
}

void WMixOrb::resizeEvent(QResizeEvent* pEvent) {
    Q_UNUSED(pEvent);
    renderGrain();
}

void WMixOrb::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), m_cornerRadius, m_cornerRadius);
    painter.setClipPath(clip);
    painter.drawImage(rect(), m_field);
    painter.drawPixmap(0, 0, m_grain);

}
