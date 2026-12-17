// Shared, hardware-independent light state and output scheduling.
#ifndef PB_LIGHTING_H
#define PB_LIGHTING_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

enum class PBLightType {
    NeoPixel,
    White,
    Red,
    Green,
    Blue,
    Gpio
};

struct PBLightState {
    uint32_t mainValue = 0xff000000;
    uint32_t alternateValue = 0xff000000;
    uint32_t currentAnimatedValue = 0xff000000;
    uint32_t currentModeValue = 0xff000000;
    uint32_t currentValue = 0;
    uint32_t nextValue = 0xff000000;
    uint32_t resolvedValue = 0xff000000;
    uint32_t mainDurationMs = 0;
    uint32_t alternateDurationMs = 0;
    uint32_t blinkStartTick = 0;
    PBLightType type = PBLightType::White;
    unsigned int deviceIndex = 0;
    unsigned int pin = 0;
    bool rgbMember = false;
    bool rgbFirst = false;
    bool animated = false;
    bool currentKnown = false;
};

// Output values are RGB for NeoPixels, and 0..255 for LED/GPIO outputs.
uint32_t PBLightOutputValue(PBLightType type, uint32_t argb);

struct PBLightAnimationValue {
    std::size_t id;
    uint32_t argb;
};

struct PBLightAnimationStep {
    uint32_t durationMs;
    std::vector<PBLightAnimationValue> values;
};

enum class PBLightLoopMode {
    Once,
    Loop,
    PingPong,
    PingPongLoop
};

class PBLightChain {
public:
    // The sink receives one value and dirty flag per light and returns an
    // acknowledgement per light. Failed writes remain dirty for retry.
    using Sink = std::function<std::vector<bool>(
        const std::vector<uint32_t>&, const std::vector<bool>&)>;

    explicit PBLightChain(std::vector<PBLightState> lights,
                          uint32_t updateIntervalMs = 0);

    std::size_t Size() const;
    const PBLightState* Get(std::size_t id) const;
    bool SetMode(std::size_t id, uint32_t argb);
    bool SetIndividualMode(std::size_t id, uint32_t argb);
    bool SetPreset(std::size_t limit, bool hasDefault, uint32_t defaultValue,
                   const std::vector<PBLightAnimationValue>& values, std::string& error);
    bool Invalidate(std::size_t id);
    bool SetBlink(std::size_t id, uint32_t mainValue, uint32_t alternateValue,
                  uint32_t mainDurationMs, uint32_t alternateDurationMs,
                  uint32_t startTick);
    bool SetIndividualBlink(std::size_t id, uint32_t mainValue, uint32_t alternateValue,
                            uint32_t mainDurationMs, uint32_t alternateDurationMs,
                            uint32_t startTick);
    bool SetAnimation(std::size_t id, uint32_t argb);
    bool ClearAnimation(std::size_t id);
    bool StartSequence(const std::vector<PBLightAnimationStep>& steps,
                       PBLightLoopMode mode, uint32_t tick, std::string& error,
                       bool expandGroups = true);
    void StopSequence();
    bool IsSequenceActive() const;
    void SetUpdateInterval(uint32_t intervalMs);
    void SetAlphaLimit(uint8_t limit);
    bool Update(uint32_t tick, const Sink& sink);

private:
    bool ResolveModeTargets(std::size_t id, std::array<std::size_t, 3>& targets,
                            std::size_t& count) const;
    void ApplySequenceStep();
    void AdvanceSequence(uint32_t tick);
    std::vector<PBLightState> m_lights;
    std::vector<uint32_t> m_values;
    std::vector<bool> m_dirty;
    std::vector<PBLightAnimationStep> m_sequence;
    PBLightLoopMode m_sequenceMode = PBLightLoopMode::Once;
    std::size_t m_sequenceStep = 0;
    int m_sequenceDirection = 1;
    uint32_t m_sequenceTick = 0;
    uint64_t m_sequenceCycleMs = 0;
    bool m_sequenceActive = false;
    uint32_t m_updateIntervalMs;
    uint8_t m_alphaLimit = 255;
    uint32_t m_lastAttemptTick = 0;
    bool m_hasAttempted = false;
};

#endif
