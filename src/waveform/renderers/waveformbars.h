#pragma once

#include "audio/frame.h"
#include "track/beats.h"

/// Mixxx beat grids don't know the downbeat, so bars of 4 beats are counted
/// from the beat nearest to the main cue, or the first beat without a cue.
namespace waveformBars {

constexpr int kBeatsPerBar = 4;

inline mixxx::Beats::ConstIterator nearestBeat(
        const mixxx::Beats& beats, mixxx::audio::FramePos position) {
    auto next = beats.iteratorFrom(position);
    auto previous = next;
    --previous;
    return position - *previous < *next - position ? previous : next;
}

/// cueSamplePosition is the value of the "cue_point" control, -1 if unset.
inline mixxx::Beats::ConstIterator firstDownbeat(
        const mixxx::Beats& beats, double cueSamplePosition) {
    if (cueSamplePosition < 0) {
        return beats.cfirstmarker();
    }
    return nearestBeat(beats,
            mixxx::audio::FramePos::fromEngineSamplePos(cueSamplePosition));
}

} // namespace waveformBars
