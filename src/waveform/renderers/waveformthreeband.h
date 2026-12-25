#pragma once

#include <algorithm>
#include <cmath>

/// Height shaping of the "3Band" (filtered) waveform: blue lows as the body,
/// orange mids inside it and near white highs on top.
namespace waveformThreeBand {

// Per band: low, mid, high.
// Height of a full scale peak, relative to the available height.
constexpr float kBandHeight[] = {0.98f, 1.25f, 1.1f};
// Mids and highs are quieter in most music, so they are drawn larger, up to this.
constexpr float kMaxHeight[] = {0.98f, 0.8f, 0.6f};
// Curve applied to the peak, so that transients stand out from sustained sound.
constexpr float kBandExponent[] = {1.35f, 1.1f, 1.1f};

// A bass note swings slower than the waveform is drawn, so its peaks would show
// up as a comb of thin lines. Holding each peak for half a swing, and letting it
// fall off after that, fills them to one shape. Only what came before is held,
// which leaves the start of a kick sharp. Counted in frames of the waveform data
// (about 2.3 ms each).
constexpr int kHoldFrames[] = {6, 1, 0};
constexpr int kReleaseFrames[] = {10, 3, 0};
constexpr int kMaxTailFrames = 16;

/// How much of a peak is left after this many frames.
inline float tail(int frames, int band) {
    if (frames <= kHoldFrames[band]) {
        return 1.f;
    }
    const float fall = static_cast<float>(frames - kHoldFrames[band]) /
            static_cast<float>(kReleaseFrames[band] + 1);
    return fall >= 1.f ? 0.f : (1.f - fall) * (1.f - fall);
}

/// Quiet songs are drawn up to this much taller, so that all are easy to read.
constexpr float kMaxNormalizeGain = 1.8f;

/// Both value and result are in the range 0..255.
inline float height(float value, int band) {
    return 255.f *
            std::min(kMaxHeight[band],
                    kBandHeight[band] * std::pow(value / 255.f, kBandExponent[band]));
}

/// Without the curve, which would make the small overviews too faint.
inline float overviewHeight(float value, int band) {
    return std::min(value * kBandHeight[band], 255.f * kMaxHeight[band]);
}

} // namespace waveformThreeBand
