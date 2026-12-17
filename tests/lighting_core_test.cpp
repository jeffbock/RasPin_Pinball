#include "PBLighting.h"
#include "PBLightConfigValidation.h"
#include "Pinball_IO.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

int main() {
    stOutputDef output{};
    output.boardType = PB_RASPI;
    assert(IsDiagnosticIOOutput(output));
    output.isLight = true;
    assert(!IsDiagnosticIOOutput(output));
    output.boardType = PB_IO;
    output.isLight = false;
    assert(IsDiagnosticIOOutput(output));
    output.boardType = PB_LED;
    assert(!IsDiagnosticIOOutput(output));
    output.boardType = PB_NEOPIXEL;
    assert(!IsDiagnosticIOOutput(output));

    const char* configPath = "lighting_config_validation_test.json";
    const unsigned char expected[] = {'{', '}'};
    std::string error;
    assert(PBValidateLightConfigFile(configPath, expected, 2, false, error));
    std::FILE* config = std::fopen(configPath, "wb");
    assert(config != nullptr);
    assert(std::fwrite(expected, 1, 2, config) == 2);
    assert(std::fclose(config) == 0);
    assert(PBValidateLightConfigFile(configPath, expected, 2, true, error));
    assert(!PBValidateLightConfigFile(configPath, expected, 2, false, error));
    assert(!PBValidateLightConfigFile(configPath, expected, 1, true, error));
    assert(std::remove(configPath) == 0);
    assert(!PBValidateLightConfigFile(configPath, expected, 2, true, error));

    assert(PBLightOutputValue(PBLightType::NeoPixel, 0x00ffffff) == 0);
    assert(PBLightOutputValue(PBLightType::NeoPixel, 0xffff8040) == 0xff8040);
    assert(PBLightOutputValue(PBLightType::NeoPixel, 0x80ff8040) == 0x804020);
    assert(PBLightOutputValue(PBLightType::White, 0xffff0000) == 76);
    assert(PBLightOutputValue(PBLightType::Green, 0xff123456) == 0x34);
    assert(PBLightOutputValue(PBLightType::Gpio, 0xff000001) == 255);
    assert(PBLightOutputValue(PBLightType::Gpio, 0x00ffffff) == 0);

    PBLightState pixel;
    pixel.type = PBLightType::NeoPixel;
    PBLightChain chain({pixel}, 10);
    unsigned int calls = 0;
    bool fail = false;
    std::vector<uint32_t> last;
    auto sink = [&](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
        ++calls;
        last = values;
        assert(dirty[0]);
        return std::vector<bool>{!fail};
    };

    assert(chain.Update(0, sink));
    assert(calls == 1 && last[0] == 0);
    assert(chain.SetMode(0, 0xffff0000));
    assert(chain.Update(5, sink));
    assert(calls == 1);
    assert(chain.SetMode(0, 0xff000000));
    assert(chain.Update(10, sink));
    assert(calls == 1);
    assert(chain.SetBlink(0, 0xffff0000, 0xff0000ff, 5, 5, 10));
    assert(chain.Update(10, sink));
    assert(last[0] == 0xff0000);
    assert(chain.Update(15, sink));
    assert(calls == 2);
    assert(chain.Update(20, sink));
    assert(calls == 2);

    assert(chain.SetAnimation(0, 0xff00ff00));
    assert(chain.SetMode(0, 0xff0000ff));
    fail = true;
    assert(!chain.Update(20, sink));
    assert(chain.Get(0)->currentValue == 0xff0000);
    fail = false;
    assert(chain.Update(30, sink));
    assert(last[0] == 0x00ff00);
    assert(chain.ClearAnimation(0));
    assert(chain.Update(40, sink));
    assert(last[0] == 0x0000ff);
    assert(chain.SetMode(0, 0x80ff0000));
    chain.SetAlphaLimit(64);
    assert(chain.Update(50, sink));
    assert(last[0] == 0x400000);
    chain.SetAlphaLimit(128);
    assert(chain.Update(60, sink));
    assert(last[0] == 0x800000);

    PBLightState known = pixel;
    known.currentKnown = true;
    PBLightChain independent({known, known});
    assert(independent.SetMode(0, 0xffff0000));
    assert(independent.SetMode(1, 0xff00ff00));
    unsigned int attempts = 0;
    auto partialSink = [&](const std::vector<uint32_t>&, const std::vector<bool>& dirty) {
        ++attempts;
        if (attempts == 1) {
            assert(dirty[0] && dirty[1]);
            return std::vector<bool>{true, false};
        }
        assert(!dirty[0] && dirty[1]);
        return std::vector<bool>{true, true};
    };
    assert(!independent.Update(0, partialSink));
    assert(independent.Get(0)->currentValue == 0xff0000);
    assert(independent.Get(1)->currentValue == 0);
    assert(independent.Update(1, partialSink));
    assert(independent.Get(1)->currentValue == 0x00ff00);

    PBLightChain blink({pixel});
    assert(blink.SetBlink(0, 0xffff0000, 0xff0000ff, 0, 10, 0));
    assert(blink.Update(0, sink));
    assert(last[0] == 0x0000ff);
    assert(blink.SetBlink(0, 0xffff0000, 0xff0000ff, 10, 0, 0));
    assert(blink.Update(1, sink));
    assert(last[0] == 0xff0000);
    assert(blink.SetMode(0, 0xff00ff00));
    assert(blink.SetBlink(0, 0xffff0000, 0xff0000ff, 0, 0, 0));
    assert(blink.Update(2, sink));
    assert(last[0] == 0x00ff00);
    assert(blink.SetBlink(0, 0xffff0000, 0xff0000ff, 10, 10, 0xfffffff8u));
    assert(blink.Update(3, sink));
    assert(last[0] == 0x0000ff);
    assert(!chain.SetMode(1, 0));
    assert(chain.Get(1) == nullptr);

    std::vector<PBLightType> colors{PBLightType::Red, PBLightType::Green, PBLightType::Blue};
    do {
        std::vector<PBLightState> lights(3);
        for (std::size_t i = 0; i < lights.size(); ++i) {
            lights[i].type = colors[i];
            lights[i].rgbMember = true;
            lights[i].rgbFirst = i == 0;
            lights[i].pin = static_cast<unsigned int>(2 - i);
        }
        PBLightChain rgb(lights);
        assert(rgb.SetMode(0, 0xff123456));
        assert(rgb.Update(0, [&](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
            for (std::size_t i = 0; i < values.size(); ++i) {
                assert(dirty[i]);
                const uint32_t expected = colors[i] == PBLightType::Red ? 0x12 :
                    colors[i] == PBLightType::Green ? 0x34 : 0x56;
                assert(values[i] == expected);
            }
            return std::vector<bool>(3, true);
        }));
        const std::vector<PBLightAnimationStep> rgbSteps{{10, {{0, 0xffabcdef}}}};
        std::string groupError;
        assert(rgb.StartSequence(rgbSteps, PBLightLoopMode::Once, 0, groupError));
        assert(rgb.Update(0, [&](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
            for (std::size_t i = 0; i < values.size(); ++i) {
                assert(dirty[i]);
                const uint32_t expected = colors[i] == PBLightType::Red ? 0xab :
                    colors[i] == PBLightType::Green ? 0xcd : 0xef;
                assert(values[i] == expected);
            }
            return std::vector<bool>(3, true);
        }));
        const std::vector<PBLightAnimationStep> overlap{{10, {{0, 0xffffffff}, {1, 0xffffffff}}}};
        assert(!rgb.StartSequence(overlap, PBLightLoopMode::Once, 0, groupError));
        assert(rgb.IsSequenceActive());
        assert(!rgb.SetPreset(3, true, 0xff000000, {{0, 0xffffffff}, {1, 0xffffffff}}, groupError));
        assert(rgb.Get(0)->nextValue == 0xff123456);
        assert(rgb.SetPreset(3, true, 0xff000000, {{0, 0xff010203}}, groupError));
        assert(rgb.Get(2)->nextValue == 0xff010203);
        lights[2].pin = 4;
        PBLightChain invalid(lights);
        assert(!invalid.SetMode(0, 0xffffffff));
        assert(invalid.Get(0)->nextValue == 0xff000000);
    } while (std::next_permutation(colors.begin(), colors.end()));

    PBLightChain sequence({pixel, pixel});
    std::vector<uint32_t> frame;
    auto sequenceSink = [&](const std::vector<uint32_t>& values, const std::vector<bool>& dirty) {
        frame = values;
        return dirty;
    };
    std::string sequenceError;
    const std::vector<PBLightAnimationStep> steps{
        {10, {{0, 0xffff0000}}},
        {20, {{0, 0xff0000ff}}}
    };
    assert(sequence.SetMode(1, 0xff00ff00));
    assert(sequence.StartSequence(steps, PBLightLoopMode::Once, 0, sequenceError));
    assert(sequence.Update(0, sequenceSink));
    assert(frame[0] == 0xff0000 && frame[1] == 0x00ff00);
    assert(sequence.SetMode(0, 0xffffffff));
    assert(sequence.Update(10, sequenceSink));
    assert(frame[0] == 0x0000ff && frame[1] == 0x00ff00);
    assert(sequence.Update(30, sequenceSink));
    assert(!sequence.IsSequenceActive() && frame[0] == 0xffffff);
    const std::vector<PBLightAnimationStep> invalidSteps{
        {10, {{0, 0xffff0000}}},
        {10, {{1, 0xff0000ff}}}
    };
    assert(!sequence.StartSequence(invalidSteps, PBLightLoopMode::Loop, 0, sequenceError));
    assert(!sequenceError.empty());
    assert(sequence.StartSequence(steps, PBLightLoopMode::Loop, 100, sequenceError));
    assert(sequence.Update(1000000000, sequenceSink));
    assert(sequence.IsSequenceActive());
    assert(sequence.StartSequence(steps, PBLightLoopMode::PingPong, 0xfffffff8u, sequenceError));
    assert(sequence.Update(2, sequenceSink));
    assert(frame[0] == 0x0000ff);
    assert(sequence.Update(22, sequenceSink));
    assert(frame[0] == 0xff0000);
    assert(sequence.Update(32, sequenceSink));
    assert(!sequence.IsSequenceActive() && frame[0] == 0xffffff);
    const std::vector<PBLightAnimationStep> oneStep{{5, {{0, 0xffff0000}}}};
    assert(sequence.StartSequence(oneStep, PBLightLoopMode::PingPong, 40, sequenceError));
    assert(sequence.Update(40, sequenceSink));
    assert(frame[0] == 0xff0000);
    assert(sequence.Update(45, sequenceSink));
    assert(!sequence.IsSequenceActive() && frame[0] == 0xffffff);
    assert(sequence.StartSequence(oneStep, PBLightLoopMode::PingPongLoop, 50, sequenceError));
    assert(sequence.Update(5000, sequenceSink));
    assert(sequence.IsSequenceActive() && frame[0] == 0xff0000);
    assert(!sequence.StartSequence(oneStep, static_cast<PBLightLoopMode>(99), 5001, sequenceError));
    assert(sequence.IsSequenceActive());
}
