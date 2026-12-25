#pragma once

#include <memory>

#include "rendergraph/geometrynode.h"
#include "util/class.h"
#include "waveform/renderers/allshader/waveformrenderersignalbase.h"
#include "waveform/waveform.h"

class ControlProxy;

namespace allshader {
class WaveformRendererFiltered;
} // namespace allshader

class allshader::WaveformRendererFiltered final
        : public allshader::WaveformRendererSignalBase,
          public rendergraph::GeometryNode {
  public:
    explicit WaveformRendererFiltered(WaveformWidgetRenderer* waveformWidget,
            bool rgbStacked);

    // Pure virtual from WaveformRendererSignalBase, not used
    void onSetup(const QDomNode& node) override;
    bool onInit() override;

    // Virtuals for rendergraph::Node
    void preprocess() override;

  private:
    const bool m_bRgbStacked;
    bool preprocessInner();
    float normalizeGain(const ConstWaveformPointer& pWaveform);
    std::unique_ptr<ControlProxy> m_pPregain;

    // The loudest value of this waveform up to m_peakIndex.
    ConstWaveformPointer m_pPeakWaveform;
    int m_peakIndex{};
    uchar m_peak{};

    DISALLOW_COPY_AND_ASSIGN(WaveformRendererFiltered);
};
