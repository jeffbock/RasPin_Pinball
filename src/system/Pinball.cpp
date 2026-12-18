
// Pinball:  A complete pinball framework for building 1/2 scale phyical pinball machines with Raspberry Pi

// Copyright (c) 2025 Jeffrey D. Bock, unless otherwise noted. Licensed under a Creative Commons Attribution-NonCommercial 4.0 International License.
// The license can be found here: <https://creativecommons.org/licenses/by-nc/4.0/>.
// Additional details can also be found in the license file in the root of the project.

// Pinball.cpp is the main entry and control flow for the RasPi Pinball Engine.
// It includes the primary global PBEngine Class, and I/O functions for Windows and Raspberry Pi, all all intial setup and initialization flows.
// Selection of the platform is done through the EXE_MODE_RASPI or EXE_MODE_WINDOWS defines in PBuildSwitch.h

// All I/O is done thorugh input and output message queues.  The pinball engine consumes input messages and produces output messages.
// The I/O process is kept separate from the engine to allow for different I/O methods on different platforms, and potentially multi-threading in the future.
// The Raspberry Pi IO and LED chip managemeent is designed to minimize I2C traffic, as well as independently handle messages from the engine. 
// As much as possible, the RasPi engine is "fire and forget" to the I/O chips, and complexities are managed in the this main I/O file.
// All IO and LED Pin and behavior definitions can be found in Pinball_IO.cpp and Pinball_IO.h and should be defined as needed for the specific table.

// Key IO Points
// - All IO chips are handled through the IODriverDebounce and LEDDriver classes, which manage the low level I2C and state tracking
// - The IO loop is designed to be called as often as possible, and will read inputs and process outputs as quickly as possible
//   - Includes capability for automatic input to output message generation (eg: flipper button results in immediate output to flipper)
// - Input pins are debounced in the IODriverDebounce class, which is used for each IO chip, as well as for the Raspberry Pi GPIO pins
// - Input messages are generated when a pin state changes, and placed on the input message queue.
// - Output messages are placed on the output message queue by the engine, and processed in the IO loop
//    - IO and LED Messages support pulsing, which means a defined on/off time when until completed, other output requests are ignored (good for solenoids)
//    - LED Message support On, Off, Automatic Blink and Automatic Brightness
//    - LED system supports "sequences" which are pre-defined patterns of LED states and brightness that can be started and stopped by the engine
//      - Mode changes made during a sequence take effect when the sequence stops

#include "Pinball.h"
#include "PBLighting.h"
#include "light_animations_generated.h"
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#ifdef EXE_MODE_WINDOWS
#include <direct.h>
#include <stdlib.h>
#include <sys/stat.h>
#define getcwd _getcwd
#define chdir _chdir
// Define PATH_MAX using Windows MAX_PATH value
#ifndef PATH_MAX
#define PATH_MAX 260
#endif
#endif

#ifndef EXE_MODE_WINDOWS
#include <unistd.h>
#include <sys/stat.h>
// PATH_MAX should be defined in limits.h on POSIX systems, but provide fallback
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#endif

 // Global pinball engine object
PBEngine g_PBEngine;

namespace {
std::map<int, PBLightChain> g_neoPixelLightChains;
std::set<int> g_neoPixelErrorsReported;
std::vector<unsigned int> g_gpioLightOutputs;
std::unique_ptr<PBLightChain> g_gpioLightChain;
struct LedLightPin {
    unsigned int board;
    unsigned int pin;
    int outputId;
};
std::vector<LedLightPin> g_ledLightPins;
std::vector<bool> g_ledPending;
std::vector<int> g_ledLegacyBrightness;
std::vector<bool> g_ledBrightnessDeferredNotified;
bool g_ledBrightnessErrorReported = false;
std::size_t g_ledConfiguredCount = 0;
std::unique_ptr<PBLightChain> g_ledLightChain;
bool g_ledErrorReported = false;

PBLightChain& LedLightChain() {
    if (!g_ledLightChain || g_ledLightChain->Size() == 0) {
        std::vector<PBLightState> lights;
        g_ledLightPins.clear();
        unsigned int groupPosition = 0;
        const auto add = [&](unsigned int board, unsigned int pin, int outputId) {
            PBLightState light;
            light.type = PBLightType::White;
            if (outputId >= 0) {
                light.type = g_outputDef[outputId].lightType;
                light.rgbMember = g_outputDef[outputId].rgbMember;
                if (light.rgbMember) {
                    light.rgbFirst = groupPosition % 3 == 0;
                    ++groupPosition;
                } else {
                    groupPosition = 0;
                }
            }
            light.deviceIndex = board;
            light.pin = pin;
            uint32_t value = 0;
            if (board < static_cast<unsigned int>(g_PBEngine.m_numLEDChips) && pin < 16) {
                LEDDriver& driver = g_PBEngine.m_LEDChip[board];
                const LEDState state = driver.GetLEDStateFromVal(
                    driver.ReadLEDControl(CurrentHW, static_cast<uint8_t>(pin / 4)), pin);
                value = state == LEDOn ? 255 :
                    (state == LEDDimming || state == LEDGroup
                        ? driver.ReadLEDBrightness(CurrentHW, static_cast<uint8_t>(pin)) : 0);
            }
            light.currentValue = value;
            light.currentKnown = true;
            const uint32_t color = outputId >= 0
                ? (g_outputDef[outputId].lastState == PB_ON ? 0xffffffffu : 0xff000000u)
                : 0xff000000u | (value * 0x010101u);
            light.nextValue = color;
            light.currentModeValue = color;
            lights.push_back(light);
            g_ledLightPins.push_back({board, pin, outputId});
        };
        for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
            const stOutputDef& output = g_outputDef[i];
            if (output.boardType == PB_LED)
                add(output.boardIndex, output.pin, static_cast<int>(i));
        }
        g_ledConfiguredCount = lights.size();
        for (int board = 0; board < g_PBEngine.m_numLEDChips; ++board) {
            for (unsigned int pin = 0; pin < 16; ++pin) {
                const auto found = std::find_if(g_ledLightPins.begin(), g_ledLightPins.end(),
                    [board, pin](const LedLightPin& item) {
                        return item.board == static_cast<unsigned int>(board) && item.pin == pin;
                    });
                if (found == g_ledLightPins.end()) add(static_cast<unsigned int>(board), pin, -1);
            }
        }
        g_ledPending.assign(lights.size(), false);
        g_ledLegacyBrightness.assign(lights.size(), -1);
        g_ledBrightnessDeferredNotified.assign(lights.size(), false);
        g_ledLightChain.reset(new PBLightChain(std::move(lights)));
    }
    return *g_ledLightChain;
}

void QueueLegacyLedBrightness(const stOutputMessage& message) {
    PBLightChain& chain = LedLightChain();
    const auto item = std::find_if(g_ledLightPins.begin(), g_ledLightPins.end(),
        [&](const LedLightPin& pin) { return pin.outputId == static_cast<int>(message.outputId); });
    const unsigned int brightness = message.hasOptions ? message.optionsCopy.brightness : 255;
    if (item == g_ledLightPins.end() || brightness > 255) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid legacy LED brightness request");
        return;
    }
    const std::size_t id = item - g_ledLightPins.begin();
    g_ledLegacyBrightness[id] = static_cast<int>(brightness);
    g_ledBrightnessDeferredNotified[id] = false;
}

void UpdateLegacyLedBrightness() {
    if (!g_ledLightChain) return;
    bool failed = false;
    for (std::size_t i = 0; i < g_ledLegacyBrightness.size(); ++i) {
        if (g_ledLegacyBrightness[i] < 0) continue;
        const PBLightState* light = g_ledLightChain->Get(i);
        if (light->animated || (light->currentValue > 0 && light->currentValue < 255)) {
            if (!g_ledBrightnessDeferredNotified[i]) {
                g_PBEngine.pbeSendConsole("RasPin: INFO: LED brightness deferred while per-light control is active");
                g_ledBrightnessDeferredNotified[i] = true;
            }
            continue;
        }
        const LedLightPin& pin = g_ledLightPins[i];
        if (pin.board >= static_cast<unsigned int>(g_PBEngine.m_numLEDChips) || pin.pin >= 16) {
            failed = true;
            continue;
        }
        LEDDriver& driver = g_PBEngine.m_LEDChip[pin.board];
        driver.StageLEDBrightness(false, pin.pin, static_cast<uint8_t>(g_ledLegacyBrightness[i]));
        if (driver.SendStagedLEDBrightness(pin.pin)) g_ledLegacyBrightness[i] = -1;
        else failed = true;
    }
    if (failed && !g_ledBrightnessErrorReported) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Legacy LED brightness update failed; retrying");
        g_ledBrightnessErrorReported = true;
    } else if (!failed) {
        g_ledBrightnessErrorReported = false;
    }
}

void SetLedLightMode(unsigned int outputId, PBPinState state) {
    PBLightChain& chain = LedLightChain();
    const auto item = std::find_if(g_ledLightPins.begin(), g_ledLightPins.end(),
        [outputId](const LedLightPin& pin) { return pin.outputId == static_cast<int>(outputId); });
    if (item == g_ledLightPins.end() || (state != PB_ON && state != PB_OFF)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid LED light output or state");
        return;
    }
    const std::size_t id = static_cast<std::size_t>(item - g_ledLightPins.begin());
    chain.SetIndividualMode(id, state == PB_ON ? 0xffffffffu : 0xff000000u);
    if (item->board < static_cast<unsigned int>(g_PBEngine.m_numLEDChips) && item->pin < 16) {
        LEDDriver& driver = g_PBEngine.m_LEDChip[item->board];
        const LEDState actual = driver.GetLEDStateFromVal(
            driver.ReadLEDControl(CurrentHW, static_cast<uint8_t>(item->pin / 4)), item->pin);
        if (actual == LEDGroup || actual == LEDDimming) chain.Invalidate(id);
    }
}

void InvalidateLedGroupControl(PBLightChain& chain, std::size_t id) {
    const LedLightPin& pin = g_ledLightPins[id];
    if (pin.board >= static_cast<unsigned int>(g_PBEngine.m_numLEDChips) || pin.pin >= 16) return;
    LEDDriver& driver = g_PBEngine.m_LEDChip[pin.board];
    const LEDState state = driver.GetLEDStateFromVal(
        driver.ReadLEDControl(CurrentHW, static_cast<uint8_t>(pin.pin / 4)), pin.pin);
    if (state == LEDGroup) chain.Invalidate(id);
}

void StageLedLight(std::size_t id, uint32_t value) {
    const LedLightPin& pin = g_ledLightPins[id];
    if (pin.board >= static_cast<unsigned int>(g_PBEngine.m_numLEDChips) || pin.pin >= 16) return;
    LEDDriver& driver = g_PBEngine.m_LEDChip[pin.board];
    if (value > 0 && value < 255)
        driver.StageLEDBrightness(false, pin.pin, static_cast<uint8_t>(value));
    else if (g_ledPending[id])
        driver.StageLEDBrightness(false, pin.pin,
            driver.ReadLEDBrightness(CurrentHW, static_cast<uint8_t>(pin.pin)));
    driver.StageLEDControl(false, pin.pin, value == 0 ? LEDOff : value == 255 ? LEDOn : LEDDimming);
}

void UpdateLedLights() {
    if (!g_ledLightChain) return;
    PBLightChain& chain = *g_ledLightChain;
    const bool ok = chain.Update(static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()),
        [&](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
            std::vector<bool> acknowledged(values.size(), true);
            for (std::size_t i = 0; i < values.size(); ++i)
                if (dirty[i] || g_ledPending[i]) StageLedLight(i, values[i]);
            for (int board = 0; board < g_PBEngine.m_numLEDChips; ++board)
                g_PBEngine.m_LEDChip[board].SendStagedLED();
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (!dirty[i] && !g_ledPending[i]) continue;
                const LedLightPin& pin = g_ledLightPins[i];
                bool applied = pin.board < static_cast<unsigned int>(g_PBEngine.m_numLEDChips) && pin.pin < 16;
                if (applied) {
                    LEDDriver& driver = g_PBEngine.m_LEDChip[pin.board];
                    const LEDState actual = driver.GetLEDStateFromVal(
                        driver.ReadLEDControl(CurrentHW, static_cast<uint8_t>(pin.pin / 4)), pin.pin);
                    const LEDState expected = values[i] == 0 ? LEDOff : values[i] == 255 ? LEDOn : LEDDimming;
                    applied = actual == expected && (expected != LEDDimming ||
                        driver.ReadLEDBrightness(CurrentHW, static_cast<uint8_t>(pin.pin)) == values[i]);
                }
                acknowledged[i] = applied;
                g_ledPending[i] = !applied;
                if (applied && pin.outputId >= 0)
                    g_outputDef[pin.outputId].lastState = values[i] ? PB_ON : PB_OFF;
            }
            return acknowledged;
        });
    for (std::size_t i = 0; i < g_ledPending.size(); ++i) {
        if (!g_ledPending[i]) continue;
        const PBLightState* light = chain.Get(i);
        const uint32_t desired = PBLightOutputValue(light->type, light->resolvedValue);
        StageLedLight(i, desired);
        if (light->currentKnown && light->currentValue == desired) {
            const LedLightPin& pin = g_ledLightPins[i];
            bool applied = pin.board < static_cast<unsigned int>(g_PBEngine.m_numLEDChips) && pin.pin < 16;
            if (applied) {
                LEDDriver& driver = g_PBEngine.m_LEDChip[pin.board];
                const LEDState expected = desired == 0 ? LEDOff : desired == 255 ? LEDOn : LEDDimming;
                const LEDState actual = driver.GetLEDStateFromVal(
                    driver.ReadLEDControl(CurrentHW, static_cast<uint8_t>(pin.pin / 4)), pin.pin);
                applied = actual == expected && (expected != LEDDimming ||
                    driver.ReadLEDBrightness(CurrentHW, static_cast<uint8_t>(pin.pin)) == desired);
            }
            if (applied) g_ledPending[i] = false;
            else chain.Invalidate(i);
        }
    }
    g_PBEngine.m_LEDSequenceInfo.sequenceEnabled = chain.IsSequenceActive();
    UpdateLegacyLedBrightness();
    if (!ok && !g_ledErrorReported) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: LED chain update failed; retrying");
        g_ledErrorReported = true;
    } else if (ok && std::find(g_ledPending.begin(), g_ledPending.end(), true) == g_ledPending.end()) {
        g_ledErrorReported = false;
    }
}

PBLightChain& GpioLightChain() {
    if (!g_gpioLightChain || g_gpioLightChain->Size() == 0) {
        std::vector<PBLightState> lights;
        for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
            const stOutputDef& output = g_outputDef[i];
            if (output.boardType != PB_RASPI || !output.isLight) continue;
            PBLightState light;
            light.type = PBLightType::Gpio;
            light.pin = output.pin;
            light.currentValue = output.lastState == PB_ON ? 255 : 0;
            light.currentKnown = true;
            light.nextValue = output.lastState == PB_ON ? 0xffffffffu : 0xff000000u;
            light.currentModeValue = light.nextValue;
            lights.push_back(light);
            g_gpioLightOutputs.push_back(i);
        }
        g_gpioLightChain.reset(new PBLightChain(std::move(lights)));
    }
    return *g_gpioLightChain;
}

void SetGpioLightMode(unsigned int outputId, PBPinState state) {
    PBLightChain& chain = GpioLightChain();
    const auto id = std::find(g_gpioLightOutputs.begin(), g_gpioLightOutputs.end(), outputId);
    if (id == g_gpioLightOutputs.end() || (state != PB_ON && state != PB_OFF)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid GPIO light output or state");
        return;
    }
    chain.SetMode(static_cast<std::size_t>(id - g_gpioLightOutputs.begin()),
                  state == PB_ON ? 0xffffffffu : 0xff000000u);
}

void UpdateGpioLights() {
    if (!g_gpioLightChain) return;
    g_gpioLightChain->Update(static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()),
        [](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
            std::vector<bool> acknowledged(values.size(), true);
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (!dirty[i]) continue;
                stOutputDef& output = g_outputDef[g_gpioLightOutputs[i]];
                const bool on = values[i] != 0;
#ifdef ENABLE_PINBALL_HARDWARE
                digitalWrite(output.pin, on ? LOW : HIGH);
#endif
                output.lastState = on ? PB_ON : PB_OFF;
            }
            return acknowledged;
        });
}

PBLightChain* NeoPixelLightChain(int driverIndex) {
    auto driver = g_PBEngine.m_NeoPixelDriverMap.find(driverIndex);
    if (driver == g_PBEngine.m_NeoPixelDriverMap.end()) return nullptr;
    auto chain = g_neoPixelLightChains.find(driverIndex);
    if (chain == g_neoPixelLightChains.end()) {
        std::vector<PBLightState> lights(driver->second.GetNumLEDs());
        for (auto& light : lights) light.type = PBLightType::NeoPixel;
        chain = g_neoPixelLightChains.emplace(
            std::piecewise_construct, std::forward_as_tuple(driverIndex),
            std::forward_as_tuple(std::move(lights))).first;
    }
    return &chain->second;
}

uint32_t NeoPixelArgb(uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness) {
    return (static_cast<uint32_t>(brightness) << 24) |
           (static_cast<uint32_t>(red) << 16) |
           (static_cast<uint32_t>(green) << 8) | blue;
}

void UpdateNeoPixelLightChains() {
    const uint32_t tick = static_cast<uint32_t>(g_PBEngine.GetTickCountGfx());
    for (auto& entry : g_neoPixelLightChains) {
        auto driverIt = g_PBEngine.m_NeoPixelDriverMap.find(entry.first);
        if (driverIt == g_PBEngine.m_NeoPixelDriverMap.end()) continue;
        NeoPixelDriver& driver = driverIt->second;
        PBLightChain& chain = entry.second;
        chain.SetAlphaLimit(driver.GetMaxBrightness());
        const auto stage = [&](std::size_t i) {
            const uint32_t value = chain.Get(i)->resolvedValue;
            driver.StageNeoPixel(static_cast<unsigned int>(i),
                static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 8),
                static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 24));
        };
        const bool ok = chain.Update(tick, [&](const std::vector<uint32_t>&,
                                                const std::vector<bool>& dirty) {
            for (std::size_t i = 0; i < dirty.size(); ++i) {
                if (!dirty[i] && !driver.IsPixelStaged(static_cast<unsigned int>(i))) continue;
                stage(i);
            }
            driver.SendStagedNeoPixels();
            const bool sent = driver.GetTimingMethod() != NEOPIXEL_TIMING_DISABLED &&
                              !driver.HasStagedChanges();
            return std::vector<bool>(dirty.size(), sent);
        });
        auto sequence = g_PBEngine.m_NeoPixelSequenceMap.find(entry.first);
        if (sequence != g_PBEngine.m_NeoPixelSequenceMap.end())
            sequence->second.sequenceEnabled = chain.IsSequenceActive();
        if (driver.HasStagedChanges()) {
            for (std::size_t i = 0; i < chain.Size(); ++i) {
                if (driver.IsPixelStaged(static_cast<unsigned int>(i))) stage(i);
            }
        }
        if (!ok && g_neoPixelErrorsReported.insert(entry.first).second) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel chain " +
                std::to_string(entry.first) +
                (driver.GetTimingMethod() == NEOPIXEL_TIMING_DISABLED
                    ? " is disabled; update not applied" : " update failed; retrying"));
        } else if (ok) {
            g_neoPixelErrorsReported.erase(entry.first);
        }
    }
}

bool StartGeneratedLightAnimation(const stOutputMessage& message, PBLightChain& chain,
                                  const std::string& expectedChain,
                                  std::size_t maxId = static_cast<std::size_t>(-1)) {
    if (!g_PBEngine.m_lightAnimationsValid) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light animation configuration is invalid");
        return false;
    }
    if (!message.hasOptions || message.optionsCopy.setLightAnimation == nullptr) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Missing light animation definition");
        return false;
    }
    const PBGeneratedLightAnimation& animation = *message.optionsCopy.setLightAnimation;
    if (animation.chain == nullptr || expectedChain != animation.chain ||
        animation.steps == nullptr || animation.count == 0) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light animation is incompatible with " + expectedChain);
        return false;
    }
    std::vector<PBLightAnimationStep> steps;
    steps.reserve(animation.count);
    for (unsigned int i = 0; i < animation.count; ++i) {
        const PBGeneratedLightStep& source = animation.steps[i];
        if (source.values == nullptr || source.count == 0) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Light animation contains an empty step");
            return false;
        }
        PBLightAnimationStep step;
        step.durationMs = source.durationMs;
        step.values.reserve(source.count);
        for (unsigned int j = 0; j < source.count; ++j) {
            if (source.values[j].id >= maxId) {
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Light animation ID is not configured for " + expectedChain);
                return false;
            }
            step.values.push_back({source.values[j].id, source.values[j].argb});
        }
        steps.push_back(std::move(step));
    }
    std::string error;
    if (!chain.StartSequence(steps, animation.loop,
                             static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()), error)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light animation " +
                                 std::string(animation.name ? animation.name : "<unnamed>") + ": " + error);
        return false;
    }
    return true;
}

void ProcessGeneratedNeoPixelAnimation(const stOutputMessage& message, const stOutputDef& output) {
    if (message.outputState == PB_OFF) {
        EndNeoPixelSequence(static_cast<int>(output.boardIndex));
        return;
    }
    if (message.outputState != PB_ON) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid light animation state");
        return;
    }
    PBLightChain* chain = NeoPixelLightChain(static_cast<int>(output.boardIndex));
    if (chain == nullptr) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel chain " +
                                 std::to_string(output.boardIndex) + " is not initialized");
        return;
    }
    if (!StartGeneratedLightAnimation(message, *chain, "NEO" + std::to_string(output.boardIndex)))
        return;
    stNeoPixelSequenceInfo& info = g_PBEngine.m_NeoPixelSequenceMap[output.boardIndex];
    info.sequenceEnabled = true;
    info.driverIndex = output.boardIndex;
}

void ProcessGeneratedGpioAnimation(const stOutputMessage& message) {
    if (message.outputState == PB_OFF) {
        if (g_gpioLightChain) g_gpioLightChain->StopSequence();
    } else if (message.outputState == PB_ON) {
        StartGeneratedLightAnimation(message, GpioLightChain(), "GPIO");
    } else {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid light animation state");
    }
}

void ProcessGeneratedLedAnimation(const stOutputMessage& message) {
    PBLightChain& chain = LedLightChain();
    if (message.outputState == PB_OFF) {
        chain.StopSequence();
    } else if (message.outputState == PB_ON) {
        if (StartGeneratedLightAnimation(message, chain, "LED", g_ledConfiguredCount)) {
            for (std::size_t i = 0; i < g_ledConfiguredCount; ++i)
                if (chain.Get(i)->animated) InvalidateLedGroupControl(chain, i);
        }
    } else {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid light animation state");
    }
}

void ProcessLightPreset(const stOutputMessage& message, const stOutputDef& output) {
    if (!g_PBEngine.m_lightAnimationsValid || !message.hasOptions ||
        !message.optionsCopy.setLightPreset) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid light preset");
        return;
    }
    PBLightChain* chain = nullptr;
    std::size_t limit = 0;
    std::string name;
    if (output.boardType == PB_LED) {
        chain = &LedLightChain();
        limit = g_ledConfiguredCount;
        name = "LED";
    } else if (output.boardType == PB_RASPI && output.isLight) {
        chain = &GpioLightChain();
        limit = chain->Size();
        name = "GPIO";
    } else if (output.boardType == PB_NEOPIXEL) {
        chain = NeoPixelLightChain(static_cast<int>(output.boardIndex));
        if (chain) limit = chain->Size();
        name = "NEO" + std::to_string(output.boardIndex);
    }
    const PBGeneratedLightPreset& preset = *message.optionsCopy.setLightPreset;
    if (!chain || !preset.chain || (name != preset.chain && std::string(preset.chain) != "ALL") ||
        (preset.count && !preset.values)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light preset is incompatible with " + name);
        return;
    }
    std::vector<PBLightAnimationValue> values;
    for (unsigned int i = 0; i < preset.count; ++i)
        values.push_back({preset.values[i].id, preset.values[i].argb});
    std::string error;
    if (!chain->SetPreset(limit, preset.hasDefault, preset.defaultArgb, values, error)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light preset " +
                                  std::string(preset.name ? preset.name : "<unnamed>") + ": " + error);
    } else if (output.boardType == PB_LED) {
        if (preset.hasDefault) {
            for (std::size_t i = 0; i < limit; ++i) InvalidateLedGroupControl(*chain, i);
        } else {
            for (const PBLightAnimationValue& value : values) {
                const std::size_t count = chain->Get(value.id)->rgbMember ? 3 : 1;
                for (std::size_t i = 0; i < count; ++i)
                    InvalidateLedGroupControl(*chain, value.id + i);
            }
        }
    }
}

void ProcessLightCommand(const stOutputMessage& message, const stOutputDef& output) {
    if (!message.hasOptions) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Missing light command options");
        return;
    }
    PBLightChain* chain = nullptr;
    std::size_t limit = 0;
    std::size_t outputLight = static_cast<std::size_t>(-1);
    if (output.boardType == PB_LED) {
        chain = &LedLightChain();
        limit = g_ledConfiguredCount;
        const auto found = std::find_if(g_ledLightPins.begin(), g_ledLightPins.begin() + limit,
            [&](const LedLightPin& pin) { return pin.outputId == static_cast<int>(message.outputId); });
        if (found != g_ledLightPins.begin() + limit) outputLight = found - g_ledLightPins.begin();
    } else if (output.boardType == PB_RASPI && output.isLight) {
        chain = &GpioLightChain();
        limit = chain->Size();
        const auto found = std::find(g_gpioLightOutputs.begin(), g_gpioLightOutputs.end(), message.outputId);
        if (found != g_gpioLightOutputs.end()) outputLight = found - g_gpioLightOutputs.begin();
    } else if (output.boardType == PB_NEOPIXEL) {
        chain = NeoPixelLightChain(static_cast<int>(output.boardIndex));
        if (chain) limit = chain->Size();
    }
    if (!chain) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Light command references an unavailable chain");
        return;
    }
    const stOutputOptions& options = message.optionsCopy;
    const std::size_t id = options.lightId == PB_OUTPUT_LIGHT ? outputLight : options.lightId;
    bool valid = true;
    if (id == PB_ALL_LIGHTS) {
        if (message.outputMsg == PB_OMSG_LIGHT_SET) {
            std::string error;
            valid = chain->SetPreset(limit, true, options.lightMain, {}, error);
        } else {
            const uint32_t tick = static_cast<uint32_t>(g_PBEngine.GetTickCountGfx());
            for (std::size_t i = 0; i < limit; ++i)
                chain->SetIndividualBlink(i, options.lightMain, options.lightAlternate,
                                          options.onBlinkMS, options.offBlinkMS, tick);
        }
    } else if (id >= limit) {
        valid = false;
    } else if (message.outputMsg == PB_OMSG_LIGHT_SET) {
        valid = chain->SetMode(id, options.lightMain);
    } else {
        valid = chain->SetBlink(id, options.lightMain, options.lightAlternate,
                                options.onBlinkMS, options.offBlinkMS,
                                static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()));
    }
    if (valid && output.boardType == PB_LED) {
        if (id == PB_ALL_LIGHTS) {
            for (std::size_t i = 0; i < limit; ++i) InvalidateLedGroupControl(*chain, i);
        } else {
            const std::size_t count = chain->Get(id)->rgbMember ? 3 : 1;
            for (std::size_t i = 0; i < count; ++i) InvalidateLedGroupControl(*chain, id + i);
        }
    }
    if (!valid)
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid light ID or RGB group");
}

void ProcessSharedLedSequence(const stOutputMessage& message) {
    PBLightChain& chain = LedLightChain();
    if (message.outputState == PB_OFF) {
        chain.StopSequence();
        return;
    }
    if (message.outputState != PB_ON || !message.hasOptions ||
        !message.optionsCopy.setLEDSequence || !message.optionsCopy.setLEDSequence->steps ||
        message.optionsCopy.setLEDSequence->stepCount <= 0) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid LED sequence");
        return;
    }
    PBLightLoopMode loop;
    switch (message.optionsCopy.loopMode) {
        case PB_NOLOOP: loop = PBLightLoopMode::Once; break;
        case PB_LOOP: loop = PBLightLoopMode::Loop; break;
        case PB_PINGPONG: loop = PBLightLoopMode::PingPong; break;
        case PB_PINGPONGLOOP: loop = PBLightLoopMode::PingPongLoop; break;
        default:
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid LED sequence loop mode");
            return;
    }
    const LEDSequence& sequence = *message.optionsCopy.setLEDSequence;
    std::vector<PBLightAnimationStep> steps;
    steps.reserve(sequence.stepCount);
    for (int stepIndex = 0; stepIndex < sequence.stepCount; ++stepIndex) {
        const stLEDSequence& source = sequence.steps[stepIndex];
        const uint64_t duration = static_cast<uint64_t>(source.onDurationMS) + source.offDurationMS;
        if (duration == 0 || duration > UINT32_MAX) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid LED sequence duration");
            return;
        }
        PBLightAnimationStep step;
        step.durationMs = static_cast<uint32_t>(duration);
        for (std::size_t id = 0; id < g_ledLightPins.size(); ++id) {
            const LedLightPin& pin = g_ledLightPins[id];
            if (pin.board >= MAX_LED_CHIPS || pin.pin >= 16 ||
                !(message.optionsCopy.activeLEDMask[pin.board] & (1u << pin.pin))) continue;
            const bool on = (source.LEDOnBits[pin.board] & (1u << pin.pin)) != 0;
            step.values.push_back({id, on ? 0xffffffffu : 0xff000000u});
        }
        steps.push_back(std::move(step));
    }
    std::string error;
    if (!chain.StartSequence(steps, loop, static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()), error, false)) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: LED sequence: " + error);
        return;
    }
    for (const PBLightAnimationValue& value : steps.front().values) {
        InvalidateLedGroupControl(chain, value.id);
        const int outputId = g_ledLightPins[value.id].outputId;
        if (outputId >= 0) g_PBEngine.m_outputPulseMap.erase(static_cast<unsigned int>(outputId));
    }
}
}

bool PBSetLightChainUpdateInterval(PBBoardType type, unsigned int boardIndex, uint32_t intervalMs) {
    PBLightChain* chain = nullptr;
    if (type == PB_RASPI && boardIndex == 0) chain = &GpioLightChain();
    else if (type == PB_LED && boardIndex == 0 && g_PBEngine.m_numLEDChips > 0) chain = &LedLightChain();
    else if (type == PB_NEOPIXEL && boardIndex <= static_cast<unsigned int>(INT_MAX))
        chain = NeoPixelLightChain(static_cast<int>(boardIndex));
    if (chain == nullptr || chain->Size() == 0) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: Cannot set update interval for this light chain");
        return false;
    }
    chain->SetUpdateInterval(intervalMs);
    return true;
}

// Helper: returns true if the given path is an existing directory (cross-platform)
static bool PathIsDirectory(const std::string& path) {
#ifdef EXE_MODE_WINDOWS
    struct _stat st;
    return (_stat(path.c_str(), &st) == 0) && (st.st_mode & _S_IFDIR);
#else
    struct stat st;
    return (stat(path.c_str(), &st) == 0) && S_ISDIR(st.st_mode);
#endif
}

// Check and adjust working directory if needed.
// Walks up from the executable location to find the project root (identified by
// the presence of a "src/user" subdirectory) and changes CWD to it.
// This makes all resource paths work correctly regardless of where the EXE lives
// in the build tree (e.g. build/windows/debug/, build/raspi/release/, etc.).
// Returns true on success, false on failure.
bool AdjustWorkingDirectory(const char* exePath) {
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        std::cerr << "ERROR: Failed to get current working directory: " << strerror(errno) << std::endl;
        return false;
    }

    std::string exeDir;

    #ifndef EXE_MODE_WINDOWS
    // Non-Windows: resolve from /proc/self/exe so launches via PATH still find project root.
    char exeResolvedPath[PATH_MAX];
    ssize_t exeLen = readlink("/proc/self/exe", exeResolvedPath, sizeof(exeResolvedPath) - 1);
    if (exeLen > 0) {
        exeResolvedPath[exeLen] = '\0';
        std::string exePathStr(exeResolvedPath);
        size_t lastSlash = exePathStr.find_last_of("/\\");
        exeDir = (lastSlash != std::string::npos) ? exePathStr.substr(0, lastSlash) : ".";
    } else {
        // Fallback to argv[0] behavior if /proc/self/exe is unavailable.
        std::string exePathStr(exePath);
        size_t lastSlash = exePathStr.find_last_of("/\\");
        exeDir = (lastSlash != std::string::npos) ? exePathStr.substr(0, lastSlash) : ".";
    }
    #else
    {
        std::string exePathStr(exePath);
        size_t lastSlash = exePathStr.find_last_of("/\\");
        exeDir = (lastSlash != std::string::npos) ? exePathStr.substr(0, lastSlash) : ".";
    }
    #endif

    // Resolve exe directory to an absolute path
    char absExeDir[PATH_MAX];
    #ifdef EXE_MODE_WINDOWS
    if (_fullpath(absExeDir, exeDir.c_str(), PATH_MAX) == NULL) {
    #else
    if (realpath(exeDir.c_str(), absExeDir) == NULL) {
    #endif
        std::cerr << "ERROR: Failed to resolve executable directory path: " << strerror(errno) << std::endl;
        return false;
    }

    // Walk up from the exe directory, searching for the project root.
    // The project root is identified by having a "src/user" subdirectory.
    // We allow up to 6 levels of nesting to handle deep build trees
    // (e.g. build/windows/debug/ is 3 levels below the project root).
    std::string searchDir = absExeDir;
    std::string projectRoot;
    for (int level = 0; level <= 6; level++) {
        if (PathIsDirectory(searchDir + "/src/user")) {
            projectRoot = searchDir;
            break;
        }
        size_t lastSlash = searchDir.find_last_of("/\\");
        if (lastSlash == std::string::npos || lastSlash == 0) break;
        searchDir = searchDir.substr(0, lastSlash);
    }

    if (!projectRoot.empty()) {
        if (std::string(cwd) != projectRoot) {
            if (chdir(projectRoot.c_str()) != 0) {
                std::cerr << "ERROR: Failed to change working directory to project root: " << strerror(errno) << std::endl;
                return false;
            }
        }
    } else {
        std::cerr << "WARNING: Could not locate project root (src/user not found within 6 levels of exe). Using CWD as-is." << std::endl;
    }

    // Report the final working directory
    char newCwd[PATH_MAX];
    if (getcwd(newCwd, sizeof(newCwd)) != NULL) {
        g_PBEngine.pbeSendConsole("RasPin: Confirmed correct working directory: " + std::string(newCwd));
    }

    return true;
}

bool SetNeoPixelPulseMode(const stOutputDef& output, const stOutputPulse& pulse, bool on);

// Version display function
void ShowVersion() {
    std::string versionStr = "RasPin Pinball Engine v" + 
                           std::to_string(PB_VERSION_MAJOR) + "." + 
                           std::to_string(PB_VERSION_MINOR) + "." + 
                           std::to_string(PB_VERSION_BUILD);
    g_PBEngine.pbeSendConsole(versionStr);
}

// Simulator output processing: drain the output queue and update lastState for overlay display.
// Used by both Windows and Linux simulator builds (no actual hardware calls).
#if defined(EXE_MODE_WINDOWS) || defined(EXE_MODE_DEBIAN) || (defined(EXE_MODE_RASPI) && !defined(ENABLE_PINBALL_HARDWARE))
bool PBSimulatorProcessOutput() {
    while (!g_PBEngine.m_outputQueue.empty()) {
        stOutputMessage tempMessage = g_PBEngine.m_outputQueue.front();
        g_PBEngine.m_outputQueue.pop();

        if (tempMessage.hasOptions) tempMessage.options = &tempMessage.optionsCopy;
        unsigned int outputId = tempMessage.outputId;
        if (outputId >= NUM_OUTPUTS) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid output ID " + std::to_string(outputId));
            continue;
        }

        if ((tempMessage.outputMsg == PB_OMSG_GENERIC_IO || tempMessage.outputMsg == PB_OMSG_LED ||
             tempMessage.outputMsg == PB_OMSG_LEDSET_BRIGHTNESS) &&
            g_PBEngine.m_outputPulseMap.find(outputId) != g_PBEngine.m_outputPulseMap.end()) continue;

        stOutputDef& outputDef = g_outputDef[outputId];

        if (tempMessage.outputMsg == PB_OMSG_NEOPIXEL && outputDef.boardType == PB_NEOPIXEL) {
            ProcessNeoPixelOutputMessage(tempMessage, outputDef);
        } else if (tempMessage.outputMsg == PB_OMSG_LIGHT_PRESET) {
            ProcessLightPreset(tempMessage, outputDef);
        } else if (tempMessage.outputMsg == PB_OMSG_LIGHT_SET ||
                   tempMessage.outputMsg == PB_OMSG_LIGHT_BLINK) {
            ProcessLightCommand(tempMessage, outputDef);
        } else if (tempMessage.outputMsg == PB_OMSG_LIGHT_ANIMATION) {
            if (outputDef.boardType == PB_NEOPIXEL)
                ProcessGeneratedNeoPixelAnimation(tempMessage, outputDef);
            else if (outputDef.boardType == PB_RASPI && outputDef.isLight)
                ProcessGeneratedGpioAnimation(tempMessage);
            else if (outputDef.boardType == PB_LED)
                ProcessGeneratedLedAnimation(tempMessage);
            else
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Output is not a light chain");
        } else if (tempMessage.outputMsg == PB_OMSG_LED_SEQUENCE) {
            ProcessSharedLedSequence(tempMessage);
        } else if (tempMessage.outputMsg == PB_OMSG_LEDSET_BRIGHTNESS &&
                   outputDef.boardType == PB_LED) {
            QueueLegacyLedBrightness(tempMessage);
        } else if (tempMessage.outputMsg == PB_OMSG_NEOPIXEL_SEQUENCE &&
                   outputDef.boardType == PB_NEOPIXEL) {
            ProcessNeoPixelSequenceMessage(tempMessage);
        } else if (tempMessage.outputMsg == PB_OMSG_GENERIC_IO || tempMessage.outputMsg == PB_OMSG_LED) {
            bool isPulseOutput = tempMessage.usePulse && (outputDef.onTimeMS > 0 || outputDef.offTimeMS > 0);
            if (isPulseOutput) {
                stOutputPulse pulse;
                pulse.outputId = outputId;
                pulse.onTimeMS = outputDef.onTimeMS;
                pulse.offTimeMS = outputDef.offTimeMS;
                pulse.startTickMS = tempMessage.sentTick;
                g_PBEngine.m_outputPulseMap[outputId] = pulse;
            }
            if (outputDef.boardType == PB_RASPI && outputDef.isLight)
                SetGpioLightMode(outputId, tempMessage.outputState);
            else if (outputDef.boardType == PB_LED && tempMessage.outputMsg == PB_OMSG_LED)
                SetLedLightMode(outputId, tempMessage.outputState);
            else
                outputDef.lastState = tempMessage.outputState;
        }
    }

    unsigned long currentMS = g_PBEngine.GetTickCountGfx();
    auto it = g_PBEngine.m_outputPulseMap.begin();
    while (it != g_PBEngine.m_outputPulseMap.end()) {
        stOutputPulse& pulse = it->second;
        unsigned long elapsed = currentMS - pulse.startTickMS;
        if (elapsed >= (unsigned long)(pulse.onTimeMS + pulse.offTimeMS)) {
            if (pulse.outputId < NUM_OUTPUTS) {
                stOutputDef& output = g_outputDef[pulse.outputId];
                if (output.boardType == PB_RASPI && output.isLight)
                    SetGpioLightMode(pulse.outputId, PB_OFF);
                else if (output.boardType == PB_LED)
                    SetLedLightMode(pulse.outputId, PB_OFF);
                else if (output.boardType == PB_NEOPIXEL)
                    SetNeoPixelPulseMode(output, pulse, false);
                else output.lastState = PB_OFF;
            }
            it = g_PBEngine.m_outputPulseMap.erase(it);
        } else {
            if (elapsed >= (unsigned long)pulse.onTimeMS && pulse.outputId < NUM_OUTPUTS) {
                stOutputDef& output = g_outputDef[pulse.outputId];
                if (output.boardType == PB_RASPI && output.isLight)
                    SetGpioLightMode(pulse.outputId, PB_OFF);
                else if (output.boardType == PB_LED)
                    SetLedLightMode(pulse.outputId, PB_OFF);
                else if (output.boardType == PB_NEOPIXEL)
                    SetNeoPixelPulseMode(output, pulse, false);
                else output.lastState = PB_OFF;
            }
            ++it;
        }
    }

    UpdateGpioLights();
    UpdateLedLights();
    UpdateNeoPixelLightChains();
    return true;
}
#endif

// Windows startup and render code
#ifdef EXE_MODE_WINDOWS
#include "PBWinRender.h"

HWND g_WHND = NULL;

// Init the render system for Windows
bool PBInitRender (long width, long height) {

#ifdef SIMULATOR_SMALL_WINDOW
    const long winWidth  = width  / 2;
    const long winHeight = height / 2;
#else
    const long winWidth  = width;
    const long winHeight = height;
#endif
g_WHND = PBInitWinRender (winWidth, winHeight);
if (g_WHND == NULL) return (false);

// For windows, OGLNativeWindows type is HWND
if (!g_PBEngine.oglInit (width, height, g_WHND)) return (false);

if (!g_PBEngine.gfxInit()) return (false);

// Initialize sound system
g_PBEngine.m_soundSystem.pbsInitialize();

return (true);
}

// Tranlates windows keys into PBEngine input messages
void PBWinSimInput(std::string character, PBPinState inputState, stInputMessage* inputMessage){

    // Find the character in the input definition global
    for (int i = 0; i < NUM_INPUTS; i++) {
        if (g_inputDef[i].simMapKey == character) {
            inputMessage->inputMsg = g_inputDef[i].inputMsg;
            inputMessage->inputId = i;  // Use array index as ID
            inputMessage->inputState = inputState;
            inputMessage->sentTick = g_PBEngine.GetTickCountGfx();

            // Update the various state items for the input, could be used by the progam later
            g_inputDef[i].lastState = inputState;
            g_inputDef[i].lastStateTick = inputMessage->sentTick;

            // Fire auto-output if enabled globally and for this input
            if (g_PBEngine.GetAutoOutputEnable() && g_inputDef[i].autoOutput) {
                unsigned int autoOutputId = g_inputDef[i].autoOutputId;
                PBOutputMsg outputType = g_outputDef[autoOutputId].outputMsg;
                PBPinState outputState = (g_inputDef[i].autoPinState == PB_ON) ? inputState :
                                         (inputState == PB_ON ? PB_OFF : PB_ON);
                g_PBEngine.SendOutputMsg(outputType, g_inputDef[i].autoOutputId, outputState, g_inputDef[i].autoOutputUsePulse);
            }

            return;
        }
    }
}

// Process input for Windows
// Returns true as long as the application should continue running
// This will be need to be expanding to take input for the windows simluator
bool PBProcessInput() {

    // Process Windows Messages
    MSG msg;
    
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return (false);

        TranslateMessage(&msg);
        DispatchMessage(&msg);

        // Handle WM_KEYDOWN message
        if ((msg.message == WM_KEYDOWN) || (msg.message == WM_KEYUP)) {
            // Get the virtual key code
            WPARAM key = msg.wParam;

            // ESC or OEM_3 (`/~) exits simulator immediately.
            if ((key == VK_ESCAPE || key == VK_OEM_3) && msg.message == WM_KEYDOWN) {
                return false;
            }

            // Convert the virtual key code to a string
            char character = MapVirtualKey(key, MAPVK_VK_TO_CHAR);
            std::string temp = "";
            temp += character;
            
            // Check if the key press is an auto-repeat
            bool isAutoRepeat = (msg.lParam & (1 << 30)) != 0;

            // Simulate receiving a message
            if ((!isAutoRepeat) || (msg.message == WM_KEYUP)) {
                stInputMessage inputMessage;
                // Translate input keys to PBMessages and place on message queue
                if (msg.message == WM_KEYDOWN) PBWinSimInput(temp, PB_ON, &inputMessage);
                if (msg.message == WM_KEYUP) PBWinSimInput(temp, PB_OFF, &inputMessage);

                g_PBEngine.m_inputQueue.push(inputMessage);
            }
        }
    }
    return (true);
}

bool PBProcessOutput() { return PBSimulatorProcessOutput(); }

bool PBProcessIO() {
    if (!PBProcessInput()) return false;
    PBProcessOutput();
    return true;
}

#endif

// Linux simulator startup and render code
#if defined(EXE_MODE_DEBIAN) || (defined(EXE_MODE_RASPI) && !defined(ENABLE_PINBALL_HARDWARE))
#include "PBLinuxRender.h"
#include <X11/keysym.h>

EGLNativeWindowType g_LinuxWindow;

bool PBInitRender(long width, long height) {
#ifdef SIMULATOR_SMALL_WINDOW
    const long winWidth  = width  / 2;
    const long winHeight = height / 2;
#else
    const long winWidth  = width;
    const long winHeight = height;
#endif
    g_LinuxWindow = PBInitLinuxRender(winWidth, winHeight);
    if (g_LinuxWindow == 0) return false;

    if (!g_PBEngine.oglInit(width, height, g_LinuxWindow)) return false;
    if (!g_PBEngine.gfxInit()) return false;

    // Linux simulator uses SDL audio, unlike Windows simulator.
    g_PBEngine.m_soundSystem.pbsInitialize();
    return true;
}

static bool PBLinuxKeyToSimChar(const XKeyEvent& keyEvent, std::string& outCharacter) {
    KeySym keySym = XLookupKeysym(const_cast<XKeyEvent*>(&keyEvent), 0);

    if (keySym >= XK_a && keySym <= XK_z) {
        outCharacter.assign(1, static_cast<char>('A' + (keySym - XK_a)));
        return true;
    }

    if ((keySym >= XK_A && keySym <= XK_Z) || (keySym >= XK_0 && keySym <= XK_9)) {
        outCharacter.assign(1, static_cast<char>(keySym));
        return true;
    }

    return false;
}

static bool PBLinuxIsExitKey(const XKeyEvent& keyEvent) {
    KeySym keySym = XLookupKeysym(const_cast<XKeyEvent*>(&keyEvent), 0);

    return (keySym == XK_Escape ||
            keySym == XK_asciitilde ||
            keySym == XK_grave ||
            keySym == XK_dead_tilde ||
            keySym == XK_F12);
}

bool PBLinuxSimInput(const std::string& character, PBPinState inputState, stInputMessage* inputMessage) {
    for (int i = 0; i < NUM_INPUTS; i++) {
        if (g_inputDef[i].simMapKey == character) {
            inputMessage->inputMsg = g_inputDef[i].inputMsg;
            inputMessage->inputId = i;
            inputMessage->inputState = inputState;
            inputMessage->sentTick = g_PBEngine.GetTickCountGfx();

            g_inputDef[i].lastState = inputState;
            g_inputDef[i].lastStateTick = inputMessage->sentTick;

            // Fire auto-output if enabled globally and for this input
            if (g_PBEngine.GetAutoOutputEnable() && g_inputDef[i].autoOutput) {
                unsigned int autoOutputId = g_inputDef[i].autoOutputId;
                PBOutputMsg outputType = g_outputDef[autoOutputId].outputMsg;
                PBPinState outputState = (g_inputDef[i].autoPinState == PB_ON) ? inputState :
                                         (inputState == PB_ON ? PB_OFF : PB_ON);
                g_PBEngine.SendOutputMsg(outputType, g_inputDef[i].autoOutputId, outputState, g_inputDef[i].autoOutputUsePulse);
            }

            return true;
        }
    }

    return false;
}

bool PBProcessInput() {
    Display* display = PBGetLinuxDisplay();
    if (display == nullptr) return true;

    static std::array<bool, 256> pressedKeys = {};
    XEvent event;

    while (XPending(display) > 0) {
        XNextEvent(display, &event);

        if (event.type == DestroyNotify) return false;

        // Handle the close button: the WM delivers WM_DELETE_WINDOW as a ClientMessage
        // when the user clicks the X on the title bar.
        if (event.type == ClientMessage) {
            if ((Atom)event.xclient.data.l[0] == PBGetLinuxWMDeleteWindow()) {
                return false;
            }
            continue;
        }

        if (event.type != KeyPress && event.type != KeyRelease) continue;

        if (event.type == KeyPress) {
            if (PBLinuxIsExitKey(event.xkey)) {
                return false;
            }
        }

        const int keyCode = static_cast<int>(event.xkey.keycode);
        if (keyCode < 0 || keyCode >= static_cast<int>(pressedKeys.size())) continue;

        if (event.type == KeyRelease) {
            bool isAutoRepeat = false;
            if (XPending(display) > 0) {
                XEvent nextEvent;
                XPeekEvent(display, &nextEvent);
                if (nextEvent.type == KeyPress &&
                    nextEvent.xkey.keycode == event.xkey.keycode &&
                    nextEvent.xkey.time == event.xkey.time) {
                    isAutoRepeat = true;
                }
            }

            if (isAutoRepeat || !pressedKeys[keyCode]) continue;
            pressedKeys[keyCode] = false;
        } else {
            if (pressedKeys[keyCode]) continue;
            pressedKeys[keyCode] = true;
        }

        std::string mappedCharacter;
        if (!PBLinuxKeyToSimChar(event.xkey, mappedCharacter)) continue;

        stInputMessage inputMessage;
        PBPinState state = (event.type == KeyPress) ? PB_ON : PB_OFF;
        if (PBLinuxSimInput(mappedCharacter, state, &inputMessage)) {
            g_PBEngine.m_inputQueue.push(inputMessage);
        }
    }

    return true;
}

bool PBProcessOutput() { return PBSimulatorProcessOutput(); }

bool PBProcessIO() {
    if (!PBProcessInput()) return false;
    PBProcessOutput();
    return true;
}
#endif

// Raspberry Pi hardware startup and render code
#if defined(EXE_MODE_RASPI) && defined(ENABLE_PINBALL_HARDWARE)
#include "PBLinuxRender.h"

EGLNativeWindowType g_PiWindow;

bool PBInitRender (long width, long height) {

g_PiWindow = PBInitLinuxRender (width, height);
if (g_PiWindow == 0) return (false);

// For Rasberry Pi, OGLNativeWindows type is TBD
if (!g_PBEngine.oglInit (width, height, g_PiWindow)) return (false);

if (!g_PBEngine.gfxInit()) return (false);

// Initialize sound system
g_PBEngine.m_soundSystem.pbsInitialize();

return true;

}

// Reads all the inputs as defined by the input map from Raspberry Pi and any I/O chips and returns the values.

bool  PBProcessInput() {

    static stInputMessage inputMessage;
    static int IOReadValue[MAX_IO_CHIPS] = {0};

    // Loop through all the inputs in m_inputPiMap and, read them, check for state change, and send a message if changed

    // Read the Raspberry Pi inputs first
    for (auto& inputPair : g_PBEngine.m_inputPiMap) {
        int inputId = inputPair.first;
        cDebounceInput& input = inputPair.second;

        // Read the current state of the input
        int currentState = input.readPin();
        inputMessage.sentTick = g_PBEngine.GetTickCountGfx();

        // inputId is the array index (pre-validated, no bounds check needed)
        int inputDefIndex = inputId;

        // Check if the state has changed
        if (currentState != g_inputDef[inputDefIndex].lastState) {
            // Create an input message
            inputMessage.inputMsg = g_inputDef[inputDefIndex].inputMsg;
            inputMessage.inputId = inputDefIndex;  // Use array index as ID
            if (currentState == 0) {
                inputMessage.inputState = PB_ON;
                g_inputDef[inputDefIndex].lastState = PB_ON;
            }
            else{
                inputMessage.inputState = PB_OFF;
                g_inputDef[inputDefIndex].lastState = PB_OFF;
            }
            
            g_PBEngine.m_inputQueue.push(inputMessage);
            
            // Check if autoOutput is enabled globally and for this input
            if (g_PBEngine.GetAutoOutputEnable() && g_inputDef[inputDefIndex].autoOutput) {
                // Get output type for autoOutputId (array index - no bounds check needed)
                unsigned int autoOutputId = g_inputDef[inputDefIndex].autoOutputId;
                PBOutputMsg outputType = g_outputDef[autoOutputId].outputMsg;
                
                // Send output message with current input state (autoPinState can be used to invert if needed)
                PBPinState outputState = (g_inputDef[inputDefIndex].autoPinState == PB_ON) ? inputMessage.inputState : 
                                         (inputMessage.inputState == PB_ON ? PB_OFF : PB_ON);
                // Use pulse mode based on autoOutputUsePulse field
                g_PBEngine.SendOutputMsg(outputType, g_inputDef[inputDefIndex].autoOutputId, outputState, g_inputDef[inputDefIndex].autoOutputUsePulse);
            }
        }
    }
    
    // Read each IODriver and place it in the array value
    for (int i = 0; i < g_PBEngine.m_numIOChips; i++) {
        IOReadValue[i] = g_PBEngine.m_IOChip[i].ReadInputsDB();
    }

    inputMessage.sentTick = g_PBEngine.GetTickCountGfx();

    // Loop through the g_inputDef values, and for each PB_IO input, check the corresponding read value and pin
    for (int i = 0; i < NUM_INPUTS; i++) {
        if (g_inputDef[i].boardType == PB_IO) {
            int chip = g_inputDef[i].boardIndex;
            int pin = g_inputDef[i].pin;
            int mask = 1 << pin;
            PBPinState pinState = (IOReadValue[chip] & mask) ? PB_OFF : PB_ON;

            // Check if the state has changed
            if (pinState != g_inputDef[i].lastState) {
                // Create an input message
                inputMessage.inputMsg = g_inputDef[i].inputMsg;
                inputMessage.inputId = i;  // Use array index as ID
                inputMessage.inputState = pinState;
                
                // Update the last state
                g_inputDef[i].lastState = pinState;

                // Push the message to the queue
                g_PBEngine.m_inputQueue.push(inputMessage);
                
                // Check if autoOutput is enabled globally and for this input
                if (g_PBEngine.GetAutoOutputEnable() && g_inputDef[i].autoOutput) {
                    // Get output type for autoOutputId (which is now also an array index)
                    unsigned int autoOutputId = g_inputDef[i].autoOutputId;
                    PBOutputMsg outputType = g_outputDef[autoOutputId].outputMsg;
                    
                    // Send output message with current input state (autoPinState can be used to invert if needed)
                    PBPinState outputState = (g_inputDef[i].autoPinState == PB_ON) ? inputMessage.inputState : 
                                             (inputMessage.inputState == PB_ON ? PB_OFF : PB_ON);
                    // Use pulse mode based on autoOutputUsePulse field
                    g_PBEngine.SendOutputMsg(outputType, g_inputDef[i].autoOutputId, outputState, g_inputDef[i].autoOutputUsePulse);
                }
            }
        }
    }
            
    return (true);
}

// Process output messages from the output queue, sending them to the appropriate hardware
// Pulse outputs ignore new messages until their fixed timing completes.
//   Pulse Outputs:  Once fired, the pulse must be completed (fixed on/off times).  Any message for that outputId is ignored until the pulse is complete
//                   These are intended to used for things like slingshots, which may need to ignore messages, inputs while the pulse is active
//
// Note: LED and IO chips are most efficient at managing I2C as HW transactions will only happen when there are changes to the staged values
//       Raspberry PI GPIOs and LED Config changes are generally sent immediately as there is no staging capability - so use these messages sparingly

bool PBProcessOutput() {

    // Process all messages from the output queue
    while (!g_PBEngine.m_outputQueue.empty()) {    
        stOutputMessage tempMessage = g_PBEngine.m_outputQueue.front();
        g_PBEngine.m_outputQueue.pop();
        
        // Fix the options pointer to point to our copied data
        if (tempMessage.hasOptions) {
            tempMessage.options = &tempMessage.optionsCopy;
        }

        // Find the output definition that matches this outputId
        int outputDefIndex = FindOutputDefIndex(tempMessage.outputId);
        if (outputDefIndex == -1) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid output ID " +
                                     std::to_string(tempMessage.outputId));
            continue;
        }

        // If we found a matching output definition, process it
        if (outputDefIndex != -1) {
            stOutputDef& outputDef = g_outputDef[outputDefIndex];
            bool skipProcessing = false;
            
            // Handle different message types
            switch (tempMessage.outputMsg) {
                case PB_OMSG_GENERIC_IO:
                    if (outputDef.boardType == PB_IO || outputDef.boardType == PB_RASPI) ProcessIOOutputMessage(tempMessage, outputDef);
                    break;
                case PB_OMSG_LED:
                case PB_OMSG_LEDSET_BRIGHTNESS:
                    if (outputDef.boardType == PB_LED) ProcessLEDOutputMessage(tempMessage, outputDef);
                    break;
                case PB_OMSG_LEDCFG_GROUPDIM:
                case PB_OMSG_LEDCFG_GROUPBLINK:
                    if (outputDef.boardType == PB_LED) ProcessLEDConfigMessage(tempMessage, outputDef);
                    break;
                case PB_OMSG_LED_SEQUENCE:
                    ProcessSharedLedSequence(tempMessage);
                    skipProcessing = true;
                    break;
                case PB_OMSG_NEOPIXEL:
                    if (outputDef.boardType == PB_NEOPIXEL) ProcessNeoPixelOutputMessage(tempMessage, outputDef);
                    break;
                case PB_OMSG_NEOPIXEL_SEQUENCE:
                    ProcessNeoPixelSequenceMessage(tempMessage);
                    skipProcessing = true;
                    break;
                case PB_OMSG_LIGHT_ANIMATION:
                    if (outputDef.boardType == PB_NEOPIXEL)
                        ProcessGeneratedNeoPixelAnimation(tempMessage, outputDef);
                    else if (outputDef.boardType == PB_RASPI && outputDef.isLight)
                        ProcessGeneratedGpioAnimation(tempMessage);
                    else if (outputDef.boardType == PB_LED)
                        ProcessGeneratedLedAnimation(tempMessage);
                    else
                        g_PBEngine.pbeSendConsole("RasPin: ERROR: Output is not a light chain");
                    break;
                case PB_OMSG_LIGHT_PRESET:
                    ProcessLightPreset(tempMessage, outputDef);
                    break;
                case PB_OMSG_LIGHT_SET:
                case PB_OMSG_LIGHT_BLINK:
                    ProcessLightCommand(tempMessage, outputDef);
                    break;
                default:
                    break;
            }
            
            if (skipProcessing) continue;  // Jump to the next message
        }
    }
    
    // Process pulse outputs from the pulse map
    ProcessActivePulseOutputs();
    UpdateGpioLights();
    
    // Send all staged outputs to IODriver chips
    SendAllStagedIO();
    
    UpdateLedLights();
    
    // Send all staged outputs to NeoPixel drivers
    UpdateNeoPixelLightChains();
    
    return true;
}

// Helper function to find output definition index by outputId
// Since outputId is the array index (pre-validated), this is trivial
int FindOutputDefIndex(unsigned int outputId) {
    return outputId < NUM_OUTPUTS ? static_cast<int>(outputId) : -1;
}

// Helper function to send all staged IO outputs to hardware
void SendAllStagedIO() {
    for (int i = 0; i < g_PBEngine.m_numIOChips; i++) {
        g_PBEngine.m_IOChip[i].SendStagedOutput();
    }
}

// Helper function to send all staged LED outputs to hardware
void SendAllStagedLED() {
    for (int i = 0; i < g_PBEngine.m_numLEDChips; i++) {
        g_PBEngine.m_LEDChip[i].SendStagedLED();
    }
}

// Process IO and RASPI output messages
void ProcessIOOutputMessage(const stOutputMessage& message, stOutputDef& outputDef) {
    // Check if it's currently in the pulse output map - if so, ignore this message
    if (g_PBEngine.m_outputPulseMap.find(message.outputId) != g_PBEngine.m_outputPulseMap.end()) {
        return;
    }
    
    // Check if it's a pulse output
    bool isPulseOutput = message.usePulse && (outputDef.onTimeMS > 0 || outputDef.offTimeMS > 0);
    
    if (isPulseOutput) {
        // Put it in the pulse output map
        stOutputPulse pulse;
        pulse.outputId = message.outputId;
        pulse.onTimeMS = outputDef.onTimeMS;
        pulse.offTimeMS = outputDef.offTimeMS;
        pulse.startTickMS = message.sentTick;
        g_PBEngine.m_outputPulseMap[message.outputId] = pulse;
    } else {
        // Not a pulse output - stage or send immediately
        // All logic is active low (so ON = LOW, OFF = HIGH)
        int outputValue = (message.outputState == PB_OFF) ? HIGH : LOW;
        
        if (outputDef.boardType == PB_RASPI) {
            // Send immediately to GPIO pin
            if (outputDef.isLight) SetGpioLightMode(message.outputId, message.outputState);
            else digitalWrite(outputDef.pin, outputValue);
        } else if (outputDef.boardType == PB_IO) {
            // Stage the output value to the appropriate IODriver chip
            if (outputDef.boardIndex < g_PBEngine.m_numIOChips) {
                g_PBEngine.m_IOChip[outputDef.boardIndex].StageOutputPin(outputDef.pin, message.outputState);
            }
        }
        
        // Update the lastState in the output definition
        if (!(outputDef.boardType == PB_RASPI && outputDef.isLight))
            outputDef.lastState = message.outputState;
    }
}

// Process LED output messages
void ProcessLEDOutputMessage(const stOutputMessage& message, stOutputDef& outputDef) {

     // Check if it's currently in the pulse output map - if so, ignore this message
    if (g_PBEngine.m_outputPulseMap.find(message.outputId) != g_PBEngine.m_outputPulseMap.end()) {
        return;
    }
    
    // Check if it's a pulse output
    bool isPulseOutput = message.usePulse && (outputDef.onTimeMS > 0 || outputDef.offTimeMS > 0);
    
    if (isPulseOutput) {
        // Put it in the pulse output map
        stOutputPulse pulse;
        pulse.outputId = message.outputId;
        pulse.onTimeMS = outputDef.onTimeMS;
        pulse.offTimeMS = outputDef.offTimeMS;
        pulse.startTickMS = message.sentTick;
        g_PBEngine.m_outputPulseMap[message.outputId] = pulse;
    } else {
        // Handle regular LED pin control
        if (message.outputMsg == PB_OMSG_LED) {
            SetLedLightMode(message.outputId, message.outputState);
        }
        else if (message.outputMsg == PB_OMSG_LEDSET_BRIGHTNESS) {
            QueueLegacyLedBrightness(message);
        }
    }
}

// Process LED configuration messages that write immediately
void ProcessLEDConfigMessage(const stOutputMessage& message, stOutputDef& outputDef) {
    // LED config messages always write immediately, no staging
    if (outputDef.boardIndex < g_PBEngine.m_numLEDChips) {
        if (message.outputMsg == PB_OMSG_LEDCFG_GROUPDIM) {
            unsigned int brightness = message.options ? message.options->brightness : 255;
            g_PBEngine.m_LEDChip[outputDef.boardIndex].SetGroupMode(GroupModeDimming, brightness, 0, 0);
        } else if (message.outputMsg == PB_OMSG_LEDCFG_GROUPBLINK) {
            unsigned int onTime = message.options ? message.options->onBlinkMS : 500;
            unsigned int offTime = message.options ? message.options->offBlinkMS : 500;
            g_PBEngine.m_LEDChip[outputDef.boardIndex].SetGroupMode(GroupModeBlinking, 0, onTime, offTime);
        }
    }
}

// Process active pulse outputs and manage their timing
void ProcessActivePulseOutputs() {
    auto pulseIt = g_PBEngine.m_outputPulseMap.begin();
    while (pulseIt != g_PBEngine.m_outputPulseMap.end()) {
        stOutputPulse& pulse = pulseIt->second;
        unsigned long currentTime = g_PBEngine.GetTickCountGfx();
        unsigned long elapsedTime = currentTime - pulse.startTickMS;
        
        // Find the output definition for this pulse
        int outputDefIndex = FindOutputDefIndex(pulse.outputId);
        
        if (outputDefIndex != -1) {
            stOutputDef& outputDef = g_outputDef[outputDefIndex];
            bool pulseComplete = false;
            
            if (elapsedTime < pulse.onTimeMS) {
                // ON phase
                if (outputDef.boardType == PB_RASPI) {
                    if (outputDef.isLight) SetGpioLightMode(pulse.outputId, PB_ON);
                    else digitalWrite(outputDef.pin, LOW);
                } else if (outputDef.boardType == PB_IO && outputDef.boardIndex < g_PBEngine.m_numIOChips) {
                    g_PBEngine.m_IOChip[outputDef.boardIndex].StageOutputPin(outputDef.pin, PB_ON);
                } else if (outputDef.boardType == PB_LED && outputDef.boardIndex < g_PBEngine.m_numLEDChips) {
                    SetLedLightMode(pulse.outputId, PB_ON);
                } else if (outputDef.boardType == PB_NEOPIXEL) {
                    if (SetNeoPixelPulseMode(outputDef, pulse, true)) outputDef.lastState = PB_ON;
                }
                if (!(outputDef.boardType == PB_RASPI && outputDef.isLight) && outputDef.boardType != PB_LED)
                    outputDef.lastState = PB_ON;
            } else if (elapsedTime >= pulse.onTimeMS ) {
                // OFF phase
                if (outputDef.boardType == PB_RASPI) {
                    if (outputDef.isLight) SetGpioLightMode(pulse.outputId, PB_OFF);
                    else digitalWrite(outputDef.pin, HIGH);
                } else if (outputDef.boardType == PB_IO && outputDef.boardIndex < g_PBEngine.m_numIOChips) {
                    g_PBEngine.m_IOChip[outputDef.boardIndex].StageOutputPin(outputDef.pin, PB_OFF);
                } else if (outputDef.boardType == PB_LED && outputDef.boardIndex < g_PBEngine.m_numLEDChips) {
                    SetLedLightMode(pulse.outputId, PB_OFF);
                } else if (outputDef.boardType == PB_NEOPIXEL) {
                    if (SetNeoPixelPulseMode(outputDef, pulse, false)) outputDef.lastState = PB_OFF;
                }
                if (!(outputDef.boardType == PB_RASPI && outputDef.isLight) && outputDef.boardType != PB_LED)
                    outputDef.lastState = PB_OFF;
                if (elapsedTime >= (pulse.onTimeMS + pulse.offTimeMS)) {
                    // Pulse complete
                    pulseComplete = true;
                }
            }
            
            if (pulseComplete) {
                pulseIt = g_PBEngine.m_outputPulseMap.erase(pulseIt);
            } else {
                ++pulseIt;
            }
        } else {
            // Output definition not found, remove from map
            pulseIt = g_PBEngine.m_outputPulseMap.erase(pulseIt);
        }
    }
}

#endif // Raspberry Pi hardware output processing

// NeoPixel output processing is shared by hardware and simulator builds.

// Helper function to send all staged NeoPixel outputs to hardware
void SendAllStagedNeoPixels() {
    for (auto& pair : g_PBEngine.m_NeoPixelDriverMap) {
        pair.second.SendStagedNeoPixels();
    }
}

bool SetNeoPixelPulseMode(const stOutputDef& output, const stOutputPulse& pulse, bool on) {
    PBLightChain* chain = NeoPixelLightChain(static_cast<int>(output.boardIndex));
    if (chain == nullptr) return false;
    const uint32_t value = on ? pulse.lightArgb : 0xff000000u;
    if (pulse.lightIndex == ALLNEOPIXELS) {
        for (std::size_t i = 0; i < chain->Size(); ++i) chain->SetMode(i, value);
    } else if (!chain->SetMode(pulse.lightIndex, value)) {
        return false;
    }
    return true;
}

// Process NeoPixel output messages
void ProcessNeoPixelOutputMessage(const stOutputMessage& message, stOutputDef& outputDef) {
    int boardIndex = outputDef.boardIndex;
    
    // Check if driver exists
    if (g_PBEngine.m_NeoPixelDriverMap.find(boardIndex) == g_PBEngine.m_NeoPixelDriverMap.end()) {
        return;  // Driver not initialized
    }

    if (g_PBEngine.m_outputPulseMap.find(message.outputId) != g_PBEngine.m_outputPulseMap.end())
        return;

    PBLightChain* chain = NeoPixelLightChain(boardIndex);
    if (message.usePulse && (outputDef.onTimeMS > 0 || outputDef.offTimeMS > 0)) {
        stOutputPulse pulse{};
        pulse.outputId = message.outputId;
        pulse.onTimeMS = outputDef.onTimeMS;
        pulse.offTimeMS = outputDef.offTimeMS;
        pulse.startTickMS = message.sentTick;
        pulse.lightIndex = message.hasOptions
            ? message.optionsCopy.neoPixelIndex : outputDef.neoPixelIndex;
        if (message.hasOptions) {
            const stOutputOptions& options = message.optionsCopy;
            pulse.lightArgb = (static_cast<uint32_t>(static_cast<uint8_t>(options.brightness)) << 24) |
                (static_cast<uint32_t>(options.neoPixelRed) << 16) |
                (static_cast<uint32_t>(options.neoPixelGreen) << 8) |
                options.neoPixelBlue;
        }
        if (pulse.lightIndex != ALLNEOPIXELS && !chain->Get(pulse.lightIndex)) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel pulse index is out of range");
            return;
        }
        g_PBEngine.m_outputPulseMap[message.outputId] = pulse;
        if (SetNeoPixelPulseMode(outputDef, pulse, true)) outputDef.lastState = PB_ON;
        return;
    }
    
    // Get RGB values from message options
    if (message.hasOptions) {
        uint8_t red = message.optionsCopy.neoPixelRed;
        uint8_t green = message.optionsCopy.neoPixelGreen;
        uint8_t blue = message.optionsCopy.neoPixelBlue;
        uint8_t brightness = static_cast<uint8_t>(message.optionsCopy.brightness);
        unsigned int neoPixelIndex = message.optionsCopy.neoPixelIndex;  // Get index from options
        
        const uint32_t value = NeoPixelArgb(red, green, blue, brightness);
        if (neoPixelIndex == ALLNEOPIXELS) {
            for (std::size_t i = 0; i < chain->Size(); ++i) chain->SetMode(i, value);
        } else if (!chain->SetMode(neoPixelIndex, value)) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel chain " +
                std::to_string(boardIndex) + " pixel " + std::to_string(neoPixelIndex) +
                " is out of range");
        }
    }
    
    // Update last state
    outputDef.lastState = message.outputState;
}

// Process NeoPixel sequence start/stop messages
void ProcessNeoPixelSequenceMessage(const stOutputMessage& message) {
    if (message.outputId >= NUM_OUTPUTS || g_outputDef[message.outputId].boardType != PB_NEOPIXEL) {
        g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel sequence references an invalid output");
        return;
    }
    const int driverIndex = g_outputDef[message.outputId].boardIndex;
    
    // Check if driver exists
    if (g_PBEngine.m_NeoPixelDriverMap.find(driverIndex) == g_PBEngine.m_NeoPixelDriverMap.end()) {
        return;  // Driver not initialized
    }
    
    if (message.outputState == PB_ON) {
        if (message.options == nullptr || message.options->setNeoPixelSequence == nullptr ||
            message.options->setNeoPixelSequence->steps == nullptr ||
            message.options->setNeoPixelSequence->stepCount <= 0 ||
            message.options->loopMode < PB_NOLOOP || message.options->loopMode > PB_PINGPONGLOOP) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid NeoPixel sequence for chain " +
                                     std::to_string(driverIndex));
            return;
        }
        const NeoPixelSequence& sequence = *message.options->setNeoPixelSequence;
        for (int i = 0; i < sequence.stepCount; ++i) {
            if (sequence.steps[i].nodeArray == nullptr || sequence.steps[i].onDurationMS == 0) {
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Invalid step " + std::to_string(i) +
                                         " in NeoPixel sequence for chain " + std::to_string(driverIndex));
                return;
            }
        }
        PBLightChain* chain = NeoPixelLightChain(driverIndex);
        std::vector<PBLightAnimationStep> steps;
        steps.reserve(static_cast<std::size_t>(sequence.stepCount));
        for (int step = 0; step < sequence.stepCount; ++step) {
            const stNeoPixelSequence& source = sequence.steps[step];
            PBLightAnimationStep converted;
            converted.durationMs = source.onDurationMS;
            converted.values.reserve(chain->Size());
            for (std::size_t i = 0; i < chain->Size(); ++i) {
                const stNeoPixelNode& node = source.nodeArray[i];
                const uint8_t brightness = static_cast<uint8_t>(
                    (node.stagedBrightness * source.brightness) / 255);
                converted.values.push_back({i, NeoPixelArgb(
                    node.stagedRed, node.stagedGreen, node.stagedBlue, brightness)});
            }
            steps.push_back(std::move(converted));
        }
        PBLightLoopMode mode = PBLightLoopMode::Once;
        switch (message.options->loopMode) {
            case PB_NOLOOP: break;
            case PB_LOOP: mode = PBLightLoopMode::Loop; break;
            case PB_PINGPONG: mode = PBLightLoopMode::PingPong; break;
            case PB_PINGPONGLOOP: mode = PBLightLoopMode::PingPongLoop; break;
        }
        std::string error;
        if (!chain->StartSequence(steps, mode,
                                  static_cast<uint32_t>(g_PBEngine.GetTickCountGfx()), error)) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: NeoPixel chain " +
                                     std::to_string(driverIndex) + ": " + error);
            return;
        }
        stNeoPixelSequenceInfo& info = g_PBEngine.m_NeoPixelSequenceMap[driverIndex];
        info.sequenceEnabled = true;
        info.loopMode = message.options->loopMode;
        info.driverIndex = driverIndex;
    } else {
        // Stop NeoPixel sequence mode
        EndNeoPixelSequence(driverIndex);
    }
}

// End NeoPixel sequence for a specific driver
void EndNeoPixelSequence(int driverIndex) {
    if (g_PBEngine.m_NeoPixelSequenceMap.find(driverIndex) != g_PBEngine.m_NeoPixelSequenceMap.end()) {
        g_PBEngine.m_NeoPixelSequenceMap[driverIndex].sequenceEnabled = false;
    }
    auto chain = g_neoPixelLightChains.find(driverIndex);
    if (chain != g_neoPixelLightChains.end()) chain->second.StopSequence();
}

#if defined(EXE_MODE_RASPI) && defined(ENABLE_PINBALL_HARDWARE)
// Overall IO processing - putting this in one function allows for easier timing control and to process all at once
bool PBProcessIO() {

    PBProcessInput();
    PBProcessOutput();
    return (true);
}

#endif // RapberryPi Specific code

// End the platform specific code and functions

// Main program start!!   
int main(int argc, char const *argv[])
{
    // Show version information first
    ShowVersion();

    // Check and adjust working directory if needed
    if (!AdjustWorkingDirectory(argv[0])) {
        return 1;
    }
    
    std::string temp;
    static unsigned int startFrameTime = 0;
    static bool didLimitRender = false;
    
    g_PBEngine.pbeSendConsole("OpenGL ES: Initialize");
    if (!PBInitRender (PB_SCREENWIDTH, PB_SCREENHEIGHT)) return (false);

    g_PBEngine.pbeSendConsole("OpenGL ES: Successful");

    temp = "Screen Width: " + std::to_string(g_PBEngine.oglGetScreenWidth()) + " Screen Height: " + std::to_string(g_PBEngine.oglGetScreenHeight());
    g_PBEngine.pbeSendConsole(temp);

    g_PBEngine.pbeSendConsole("RasPin: Loading system font");

    // Get the system font sprite Id and default height for console
    g_PBEngine.m_defaultFontSpriteId = g_PBEngine.gfxGetSystemFontSpriteId();
    g_PBEngine.m_consoleTextHeight = g_PBEngine.gfxGetTextHeight(g_PBEngine.m_defaultFontSpriteId);

    g_PBEngine.pbeSendConsole("RasPin: System font ready");

    // Setup the inputs and outputs
    g_PBEngine.pbeSendConsole("RasPin: Setting up I/O");
    
    // Initialize input and output definition arrays
    InitializeInputDefs();
    InitializeOutputDefs();
    
    // Initialize NeoPixel array pointers
    initNeoPixelArrays();
    g_PBEngine.pbeSetupIO();
    
    // Load the saved values for settings and high scores
    if (!g_PBEngine.pbeLoadSaveFile(false, false)) {
        std::string temp2 = SAVEFILENAME;
        std::string temp = "RasPin: ERROR Using settings defaults, failed: " + temp2;
        g_PBEngine.pbeSendConsole(temp);
        g_PBEngine.pbeSaveFile ();
    }
    else g_PBEngine.pbeSendConsole("RasPin: Loaded settings and score file"); 

    // Set amplifier volume from saved settings (convert 0-10 range to 0-100%)
    g_PBEngine.m_ampDriver.SetVolume(g_PBEngine.m_saveFileData.mainVolume * 10);
    g_PBEngine.pbeSendConsole("RasPin: Set amplifier volume to " + std::to_string(g_PBEngine.m_saveFileData.mainVolume * 10) + "%");

    // Set the mixer volumes and start the background music
    g_PBEngine.pbeSendConsole("RasPin: Starting main menu music");    
    g_PBEngine.m_soundSystem.pbsSetMasterVolume(100);
    g_PBEngine.m_soundSystem.pbsSetMusicVolume(g_PBEngine.m_saveFileData.musicVolume * 10);

    g_PBEngine.pbeSendConsole("RasPin: Starting main processing loop");    
   
    // Main loop for the pinball game                                
    unsigned long currentTick = g_PBEngine.GetTickCountGfx();
    unsigned long lastTick = currentTick;

    // Start the input thread
    // std::thread inputThread(&PBProcessInput);

    // The main game engine loop
    startFrameTime = g_PBEngine.GetTickCountGfx();

    while (true) {

        currentTick = g_PBEngine.GetTickCountGfx();
        stInputMessage inputMessage;
        static bool firstLoop = true;
        
        // PB Process Input and Output will be a thread in the PiOS side since it won't have windows messages
        // Will need to fix this later...
        // Don't want to do it on the first render loop since all the state may not be set up yet
        if (!firstLoop){

            // Execute all registered devices
            g_PBEngine.pbeExecuteDevices();

            // Process timers and generate timer expiration input messages
            g_PBEngine.pbeProcessTimers();

            if (!PBProcessIO()) {
                break;
            }
            // Process all the input message queue and update the game state
            while (!g_PBEngine.m_inputQueue.empty()){
                inputMessage = g_PBEngine.m_inputQueue.front();
                g_PBEngine.m_inputQueue.pop();

                // Update the game state based on the input message
                if (!g_PBEngine.m_GameStarted) g_PBEngine.pbeUpdateState (inputMessage); 
                else g_PBEngine.pbeUpdateGameState (inputMessage);
            }
        }
        else firstLoop = false;

        // Limit the render speed to per the #defines ( PB_MS_PER_FRAME)
        if (((currentTick - startFrameTime) >= PB_MS_PER_FRAME) || (PB_MS_PER_FRAME == 0)) {
            didLimitRender = false;
            startFrameTime = currentTick;
        }

        if (!didLimitRender){
            
            // FPS tracking variables - only count when actually rendering
            static unsigned long frameCount = 0;
            static unsigned long fpsLastTime = currentTick;
            static unsigned long fpsUpdateInterval = 1000; // Update FPS every 1 second
            
            // Calculate FPS based on actual rendered frames
            frameCount++;
            if (currentTick - fpsLastTime >= fpsUpdateInterval) {
                g_PBEngine.m_RenderFPS = (int)((float)frameCount / ((float)(currentTick - fpsLastTime) / 1000.0f));
                frameCount = 0;
                fpsLastTime = currentTick;
            }

            if (!g_PBEngine.m_GameStarted)g_PBEngine.pbeRenderScreen(currentTick, lastTick);
            else g_PBEngine.pbeRenderGameScreen(currentTick, lastTick);

            // Show the IO overlay if enabled
            if (g_PBEngine.m_EnableOverlay) g_PBEngine.pbeRenderOverlay(currentTick, lastTick);

            // Render the current FPS if enabled, at the bottom left corner
            if (g_PBEngine.m_ShowFPS) {
                std::string temp = "FPS: " + std::to_string(g_PBEngine.m_RenderFPS);
                g_PBEngine.gfxSetColor(g_PBEngine.m_defaultFontSpriteId, 255, 255, 255, 255);
                g_PBEngine.gfxRenderShadowString(g_PBEngine.m_defaultFontSpriteId, temp, 10, PB_SCREENHEIGHT - 30, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
            }

            // Flush the swap when running the benchmark
            if (g_PBEngine.pbeGetMainState() == PB_BENCHMARK) g_PBEngine.gfxSwap(true);
            else g_PBEngine.gfxSwap(false);

            lastTick = currentTick;
            didLimitRender = true;
        }
#ifdef ENABLE_IDLE_SLEEP
        else if (!firstLoop) {
            // Processing was done but rendering was skipped this iteration.
            // Yield CPU briefly to reduce power/thermal load without meaningfully
            // impacting sensor polling rate. At 100us, this caps the non-render
            // loop rate to ~10,000 iterations/sec which is still far faster than
            // any mechanical switch can change state.
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
#endif
    }

   // Join the input thread before exiting
   // inputThread.join();

   return 0;
}

