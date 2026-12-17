#include "PBLighting.h"

#include <algorithm>
#include <utility>

namespace {
uint8_t Scale(uint8_t value, uint8_t alpha) {
    if (alpha == 0) return 0;
    if (alpha == 255) return value;
    return static_cast<uint8_t>((static_cast<uint32_t>(value) * alpha + 127) / 255);
}
}

uint32_t PBLightOutputValue(PBLightType type, uint32_t argb) {
    const uint8_t alpha = static_cast<uint8_t>(argb >> 24);
    const uint8_t red = Scale(static_cast<uint8_t>(argb >> 16), alpha);
    const uint8_t green = Scale(static_cast<uint8_t>(argb >> 8), alpha);
    const uint8_t blue = Scale(static_cast<uint8_t>(argb), alpha);
    switch (type) {
        case PBLightType::NeoPixel:
            return (static_cast<uint32_t>(red) << 16) |
                   (static_cast<uint32_t>(green) << 8) | blue;
        case PBLightType::White:
            return (299u * red + 587u * green + 114u * blue + 500u) / 1000u;
        case PBLightType::Red: return red;
        case PBLightType::Green: return green;
        case PBLightType::Blue: return blue;
        case PBLightType::Gpio: return (red || green || blue) ? 255u : 0u;
    }
    return 0;
}

PBLightChain::PBLightChain(std::vector<PBLightState> lights, uint32_t updateIntervalMs)
    : m_lights(std::move(lights)), m_values(m_lights.size()),
      m_dirty(m_lights.size()), m_updateIntervalMs(updateIntervalMs) {}

std::size_t PBLightChain::Size() const { return m_lights.size(); }

const PBLightState* PBLightChain::Get(std::size_t id) const {
    return id < m_lights.size() ? &m_lights[id] : nullptr;
}

bool PBLightChain::ResolveModeTargets(std::size_t id, std::array<std::size_t, 3>& targets,
                                     std::size_t& count) const {
    if (id >= m_lights.size()) return false;
    if (!m_lights[id].rgbMember) {
        targets[0] = id;
        count = 1;
        return true;
    }
    if (!m_lights[id].rgbFirst) return false;
    if (m_lights.size() - id < 3) return false;
    bool red = false;
    bool green = false;
    bool blue = false;
    unsigned int pins[3];
    for (std::size_t offset = 0; offset < 3; ++offset) {
        const PBLightState& light = m_lights[id + offset];
        if (!light.rgbMember || (offset != 0 && light.rgbFirst) ||
            light.deviceIndex != m_lights[id].deviceIndex) return false;
        if (light.type == PBLightType::Red && !red) red = true;
        else if (light.type == PBLightType::Green && !green) green = true;
        else if (light.type == PBLightType::Blue && !blue) blue = true;
        else return false;
        pins[offset] = light.pin;
    }
    std::sort(pins, pins + 3);
    if (pins[1] - pins[0] != 1 || pins[2] - pins[1] != 1) return false;
    targets = {id, id + 1, id + 2};
    count = 3;
    return true;
}

bool PBLightChain::SetMode(std::size_t id, uint32_t argb) {
    std::array<std::size_t, 3> targets;
    std::size_t count = 0;
    if (!ResolveModeTargets(id, targets, count)) return false;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t target = targets[i];
        SetIndividualMode(target, argb);
    }
    return true;
}

bool PBLightChain::SetIndividualMode(std::size_t id, uint32_t argb) {
    if (id >= m_lights.size()) return false;
    PBLightState& light = m_lights[id];
    light.currentModeValue = argb;
    light.nextValue = argb;
    light.mainDurationMs = 0;
    light.alternateDurationMs = 0;
    return true;
}

bool PBLightChain::SetPreset(std::size_t limit, bool hasDefault, uint32_t defaultValue,
                             const std::vector<PBLightAnimationValue>& values, std::string& error) {
    if (limit > m_lights.size() || (!hasDefault && values.empty())) {
        error = "invalid preset size or empty preset";
        return false;
    }
    std::vector<bool> used(limit, false);
    for (const PBLightAnimationValue& value : values) {
        std::array<std::size_t, 3> targets;
        std::size_t count = 0;
        if (value.id >= limit || !ResolveModeTargets(value.id, targets, count)) {
            error = "invalid preset light ID or RGB group";
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (targets[i] >= limit || used[targets[i]]) {
                error = "overlapping preset light IDs";
                return false;
            }
            used[targets[i]] = true;
        }
    }
    if (hasDefault)
        for (std::size_t i = 0; i < limit; ++i) SetIndividualMode(i, defaultValue);
    for (const PBLightAnimationValue& value : values) SetMode(value.id, value.argb);
    return true;
}

bool PBLightChain::Invalidate(std::size_t id) {
    if (id >= m_lights.size()) return false;
    m_lights[id].currentKnown = false;
    return true;
}

bool PBLightChain::SetBlink(std::size_t id, uint32_t mainValue, uint32_t alternateValue,
                            uint32_t mainDurationMs, uint32_t alternateDurationMs,
                            uint32_t startTick) {
    std::array<std::size_t, 3> targets;
    std::size_t count = 0;
    if (!ResolveModeTargets(id, targets, count)) return false;
    for (std::size_t i = 0; i < count; ++i) {
        SetIndividualBlink(targets[i], mainValue, alternateValue, mainDurationMs,
                           alternateDurationMs, startTick);
    }
    return true;
}

bool PBLightChain::SetIndividualBlink(std::size_t id, uint32_t mainValue, uint32_t alternateValue,
                                      uint32_t mainDurationMs, uint32_t alternateDurationMs,
                                      uint32_t startTick) {
    if (id >= m_lights.size()) return false;
    PBLightState& light = m_lights[id];
    light.mainValue = mainValue;
    light.alternateValue = alternateValue;
    light.mainDurationMs = mainDurationMs;
    light.alternateDurationMs = alternateDurationMs;
    light.blinkStartTick = startTick;
    return true;
}

bool PBLightChain::SetAnimation(std::size_t id, uint32_t argb) {
    if (id >= m_lights.size()) return false;
    m_lights[id].currentAnimatedValue = argb;
    m_lights[id].animated = true;
    return true;
}

bool PBLightChain::ClearAnimation(std::size_t id) {
    if (id >= m_lights.size()) return false;
    m_lights[id].animated = false;
    return true;
}

bool PBLightChain::StartSequence(const std::vector<PBLightAnimationStep>& steps,
                                 PBLightLoopMode mode, uint32_t tick, std::string& error,
                                 bool expandGroups) {
    switch (mode) {
        case PBLightLoopMode::Once:
        case PBLightLoopMode::Loop:
        case PBLightLoopMode::PingPong:
        case PBLightLoopMode::PingPongLoop:
            break;
        default:
            error = "invalid animation loop mode";
            return false;
    }
    if (steps.empty()) {
        error = "animation must contain at least one step";
        return false;
    }
    std::vector<std::size_t> participants;
    std::vector<PBLightAnimationStep> expanded;
    uint64_t forwardDuration = 0;
    for (std::size_t step = 0; step < steps.size(); ++step) {
        if (steps[step].durationMs == 0 || steps[step].values.empty()) {
            error = "animation step " + std::to_string(step) + " must have a duration and lights";
            return false;
        }
        std::vector<std::size_t> ids;
        PBLightAnimationStep expandedStep;
        expandedStep.durationMs = steps[step].durationMs;
        for (const PBLightAnimationValue& value : steps[step].values) {
            if (value.id >= m_lights.size()) {
                error = "animation step " + std::to_string(step) + ": light ID out of range";
                return false;
            }
            std::array<std::size_t, 3> targets;
            std::size_t count = 1;
            targets[0] = value.id;
            if (expandGroups && !ResolveModeTargets(value.id, targets, count)) {
                error = "animation step " + std::to_string(step) + ": invalid RGB group";
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                ids.push_back(targets[i]);
                expandedStep.values.push_back({targets[i], value.argb});
            }
        }
        std::sort(ids.begin(), ids.end());
        if (std::adjacent_find(ids.begin(), ids.end()) != ids.end()) {
            error = "animation step " + std::to_string(step) + ": duplicate light ID";
            return false;
        }
        if (step == 0) participants = ids;
        else if (ids != participants) {
            error = "animation step " + std::to_string(step) + ": inconsistent light IDs";
            return false;
        }
        forwardDuration += steps[step].durationMs;
        expanded.push_back(std::move(expandedStep));
    }

    StopSequence();
    m_sequence = std::move(expanded);
    m_sequenceMode = mode;
    m_sequenceStep = 0;
    m_sequenceDirection = 1;
    m_sequenceTick = tick;
    m_sequenceCycleMs = forwardDuration;
    if (mode == PBLightLoopMode::PingPongLoop && steps.size() > 2) {
        for (std::size_t i = 1; i + 1 < steps.size(); ++i)
            m_sequenceCycleMs += steps[i].durationMs;
    }
    m_sequenceActive = true;
    ApplySequenceStep();
    return true;
}

void PBLightChain::StopSequence() {
    if (!m_sequenceActive) return;
    for (const PBLightAnimationValue& value : m_sequence.front().values)
        m_lights[value.id].animated = false;
    m_sequenceActive = false;
}

bool PBLightChain::IsSequenceActive() const { return m_sequenceActive; }

void PBLightChain::ApplySequenceStep() {
    for (const PBLightAnimationValue& value : m_sequence[m_sequenceStep].values) {
        m_lights[value.id].currentAnimatedValue = value.argb;
        m_lights[value.id].animated = true;
    }
}

void PBLightChain::AdvanceSequence(uint32_t tick) {
    if (!m_sequenceActive) return;
    uint32_t elapsed = tick - m_sequenceTick;
    const bool looping = m_sequenceMode == PBLightLoopMode::Loop ||
                         m_sequenceMode == PBLightLoopMode::PingPongLoop;
    if (looping && m_sequenceCycleMs <= elapsed) {
        elapsed = static_cast<uint32_t>(elapsed % m_sequenceCycleMs);
        m_sequenceTick = tick - elapsed;
    }
    while (m_sequenceActive && elapsed >= m_sequence[m_sequenceStep].durationMs) {
        const uint32_t duration = m_sequence[m_sequenceStep].durationMs;
        elapsed -= duration;
        m_sequenceTick += duration;
        if (m_sequence.size() == 1) {
            if (!looping) StopSequence();
        } else if (m_sequenceDirection > 0) {
            if (m_sequenceStep + 1 < m_sequence.size()) {
                ++m_sequenceStep;
            } else if (m_sequenceMode == PBLightLoopMode::Loop) {
                m_sequenceStep = 0;
            } else if (m_sequenceMode == PBLightLoopMode::Once) {
                StopSequence();
            } else {
                m_sequenceDirection = -1;
                --m_sequenceStep;
            }
        } else if (m_sequenceStep > 0) {
            --m_sequenceStep;
        } else if (m_sequenceMode == PBLightLoopMode::PingPongLoop) {
            m_sequenceDirection = 1;
            m_sequenceStep = 1;
        } else {
            StopSequence();
        }
        if (m_sequenceActive) ApplySequenceStep();
    }
}

void PBLightChain::SetUpdateInterval(uint32_t intervalMs) {
    m_updateIntervalMs = intervalMs;
}

void PBLightChain::SetAlphaLimit(uint8_t limit) {
    m_alphaLimit = limit;
}

bool PBLightChain::Update(uint32_t tick, const Sink& sink) {
    AdvanceSequence(tick);
    bool anyDirty = false;

    for (std::size_t i = 0; i < m_lights.size(); ++i) {
        PBLightState& light = m_lights[i];
        uint32_t modeValue = light.nextValue;
        if (light.mainDurationMs || light.alternateDurationMs) {
            if (!light.mainDurationMs) modeValue = light.alternateValue;
            else if (!light.alternateDurationMs) modeValue = light.mainValue;
            else {
                const uint64_t period = static_cast<uint64_t>(light.mainDurationMs) +
                                        light.alternateDurationMs;
                const uint32_t elapsed = tick - light.blinkStartTick;
                modeValue = (elapsed % period < light.mainDurationMs)
                    ? light.mainValue : light.alternateValue;
            }
        }
        const uint32_t resolved = light.animated ? light.currentAnimatedValue : modeValue;
        const uint32_t alpha = std::min(static_cast<uint32_t>(m_alphaLimit), resolved >> 24);
        light.resolvedValue = (resolved & 0x00ffffffu) | (alpha << 24);
        const uint32_t value = PBLightOutputValue(light.type, light.resolvedValue);
        const bool changed = !light.currentKnown || value != light.currentValue;
        m_values[i] = value;
        m_dirty[i] = changed;
        anyDirty = anyDirty || changed;
    }

    if (!anyDirty || (m_hasAttempted && tick - m_lastAttemptTick < m_updateIntervalMs))
        return true;

    m_lastAttemptTick = tick;
    m_hasAttempted = true;
    const std::vector<bool> acknowledged = sink(m_values, m_dirty);
    if (acknowledged.size() != m_lights.size()) return false;
    bool success = true;
    for (std::size_t i = 0; i < m_lights.size(); ++i) {
        if (m_dirty[i] && acknowledged[i]) {
            m_lights[i].currentValue = m_values[i];
            m_lights[i].currentKnown = true;
        } else if (m_dirty[i]) {
            success = false;
        }
    }
    return success;
}
