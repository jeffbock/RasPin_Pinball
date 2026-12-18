#include "Pinball.h"
#include "light_animations_generated.h"

#include <cassert>

namespace {
void Press(unsigned int id) {
    stInputMessage message{};
    message.inputMsg = PB_IMSG_BUTTON;
    message.inputId = id;
    message.inputState = PB_ON;
    g_PBEngine.pbeUpdateState(message);
}

void ClearOutputQueue() {
    while (!g_PBEngine.m_outputQueue.empty()) g_PBEngine.m_outputQueue.pop();
}
}

int main() {
    assert(!PBSetLightChainUpdateInterval(PB_RASPI, 0, 100));
    InitializeInputDefs();
    InitializeOutputDefs();
    initNeoPixelArrays();
    assert(g_PBEngine.pbeSetupIO());
    ClearOutputQueue();

    LEDDriver led(0);
    led.StageLEDControl(false, 0, LEDOn);
    assert(led.HasStagedChanges());
    led.StageLEDControl(false, 0, LEDOff);
    assert(!led.HasStagedChanges());
    led.StageLEDControl(false, 0, LEDOn);
    led.StageLEDControl(false, 1, LEDOn);
    led.StageLEDControl(false, 0, LEDOff);
    assert(led.HasStagedChanges());
    led.SendStagedLED();
    assert(led.ReadLEDControl(CurrentHW, 0) == led.ReadLEDControl(StagedHW, 0));
    led.StageLEDBrightness(false, 1, 100);
    led.StageLEDBrightness(false, 1, 255);
    assert(!led.HasStagedChanges());

    NeoPixelDriver& neo = g_PBEngine.m_NeoPixelDriverMap.at(0);
    neo.InitializeGPIO();
    neo.StageNeoPixel(0, 255, 0, 0);
    neo.StageNeoPixel(0, 0, 0, 0);
    assert(!neo.HasStagedChanges());
    neo.StageNeoPixel(0, 255, 0, 0);
    neo.StageNeoPixel(1, 0, 255, 0);
    neo.StageNeoPixel(0, 0, 0, 0);
    assert(neo.HasStagedChanges());
    neo.SendStagedNeoPixels();
    assert(g_NeoPixelNodeArray[0][0].currentRed == 0);
    assert(g_NeoPixelNodeArray[0][1].currentGreen == 255);
    neo.StageNeoPixelAll(0, 0, 0);
    neo.StageNeoPixel(1, 0, 255, 0);
    assert(!neo.HasStagedChanges());
    assert(PBScaleNeoPixelBrightness(255, 255) == 255);
    assert(PBScaleNeoPixelBrightness(255, 0) == 0);
    assert(PBScaleNeoPixelBrightness(255, 128) == 128);

    Press(IDI_START);
    {
        auto queued = g_PBEngine.m_outputQueue;
        unsigned int presets = 0;
        while (!queued.empty()) {
            if (queued.front().outputMsg == PB_OMSG_LIGHT_PRESET) ++presets;
            queued.pop();
        }
        assert(presets == 3);
    }
    assert(PBProcessOutput());
    Press(IDI_RFLIP);
    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_DIAGNOSTICS);
    assert(g_diagnosticsMenu.at(0) == "Test Input/Output");
    assert(g_diagnosticsMenu.at(1) == "Light Test");
    assert(g_diagnosticsMenu.at(2) == "Run Benchmark");
    assert(g_diagnosticsMenu.at(3) == "I/O Overlay: ");
    assert(g_diagnosticsMenu.at(4) == "Show FPS: ");
    assert(g_diagnosticsMenu.at(5) == "Show Console");
    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_LIGHTTEST);

    bool gpioOff = false;
    bool ledOff = false;
    bool neoBlack = false;
    auto messages = g_PBEngine.m_outputQueue;
    while (!messages.empty()) {
        const stOutputMessage message = messages.front();
        messages.pop();
        gpioOff |= message.outputId == IDO_STARTLED && message.outputState == PB_OFF;
        ledOff |= message.outputMsg == PB_OMSG_LED && message.outputState == PB_OFF;
        neoBlack |= message.outputMsg == PB_OMSG_NEOPIXEL && message.hasOptions &&
            message.optionsCopy.neoPixelRed == 0 && message.optionsCopy.neoPixelGreen == 0 &&
            message.optionsCopy.neoPixelBlue == 0;
    }
    assert(gpioOff && ledOff && neoBlack);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_ON, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_OFF, false);
    assert(PBProcessOutput());
    g_outputDef[IDO_STARTLED].onTimeMS = 10;
    g_outputDef[IDO_STARTLED].offTimeMS = 0;
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_ON, true);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.m_outputPulseMap.at(IDO_STARTLED).startTickMS = g_PBEngine.GetTickCountGfx() - 11;
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    g_outputDef[IDO_STARTLED].onTimeMS = 0;
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    g_outputDef[IDO_NEOPIXEL0].onTimeMS = 10;
    g_outputDef[IDO_NEOPIXEL0].offTimeMS = 10;
    g_outputDef[IDO_NEOPIXEL0].neoPixelIndex = 1;
    g_PBEngine.SendOutputMsg(PB_OMSG_NEOPIXEL, IDO_NEOPIXEL0, PB_ON, true);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_outputPulseMap.count(IDO_NEOPIXEL0) == 1);
    assert(g_NeoPixelNodeArray[0][1].currentRed == 255);
    assert(g_NeoPixelNodeArray[0][1].currentGreen == 255);
    assert(g_NeoPixelNodeArray[0][1].currentBlue == 255);
    g_PBEngine.m_outputPulseMap.at(IDO_NEOPIXEL0).startTickMS = g_PBEngine.GetTickCountGfx() - 11;
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][1].currentRed == 0);
    assert(g_NeoPixelNodeArray[0][1].currentGreen == 0);
    assert(g_NeoPixelNodeArray[0][1].currentBlue == 0);
    assert(g_PBEngine.m_outputPulseMap.count(IDO_NEOPIXEL0) == 1);
    g_PBEngine.m_outputPulseMap.at(IDO_NEOPIXEL0).startTickMS = g_PBEngine.GetTickCountGfx() - 21;
    assert(PBProcessOutput());
    assert(g_PBEngine.m_outputPulseMap.count(IDO_NEOPIXEL0) == 0);
    g_outputDef[IDO_NEOPIXEL0].onTimeMS = 0;
    g_outputDef[IDO_NEOPIXEL0].offTimeMS = 0;
    const PBGeneratedLightValue gpioValues[] = {{0, 0xffffffffu}};
    const PBGeneratedLightStep gpioSteps[] = {{100000, gpioValues, 1}};
    const PBGeneratedLightAnimation gpioAnimation = {
        "gpio", "GPIO", "GPIO", PBLightLoopMode::Loop, gpioSteps, 1};
    stOutputOptions gpioOptions{};
    gpioOptions.setLightAnimation = &gpioAnimation;
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_STARTLED, PB_ON, false, &gpioOptions);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_STARTLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    assert(PBSetLightChainUpdateInterval(PB_RASPI, 0, 100000));
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_ON, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    assert(PBSetLightChainUpdateInterval(PB_RASPI, 0, 0));
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_OFF, false);
    assert(PBProcessOutput());

    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(!g_PBEngine.m_outputQueue.empty());
    messages = g_PBEngine.m_outputQueue;
    while (!messages.empty()) {
        const stOutputMessage message = messages.front();
        messages.pop();
        assert((message.outputMsg == PB_OMSG_LED && message.outputState == PB_ON) ||
               (message.outputMsg == PB_OMSG_LIGHT_ANIMATION && message.outputState == PB_OFF));
    }
    assert(PBProcessOutput());
    for (unsigned int i = 0; i < NUM_OUTPUTS; ++i)
        if (g_outputDef[i].boardType == PB_LED) assert(g_outputDef[i].lastState == PB_ON);

    Press(IDI_RACTIVATE);
    assert(PBProcessOutput());
    unsigned int onCount = 0;
    for (unsigned int i = 0; i < NUM_OUTPUTS; ++i)
        if (g_outputDef[i].boardType == PB_LED && g_outputDef[i].lastState == PB_ON) ++onCount;
    assert(onCount == 1);

    g_PBEngine.SendLightMsg(IDO_LSLINGLED, 0, 0x80ffffffu);
    g_PBEngine.SendOutputLightMsg(IDO_STARTLED, 0xffffffffu);
    g_PBEngine.SendLightMsg(IDO_NEOPIXEL0, PB_ALL_LIGHTS, 0xff010203u);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_LEDChip[0].ReadLEDBrightness(CurrentHW, 0) == 128);
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 1);
    assert(g_NeoPixelNodeArray[0][1].currentBlue == 3);
    g_PBEngine.SendLightBlinkMsg(IDO_STARTLED, 0, 0xffffffffu, 0xff000000u, 0, 10);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    g_PBEngine.SendOutputLightMsg(IDO_STARTLED, 0xff000000u);

    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_OFF, false);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_RSLINGLED, PB_ON, false);
    assert(PBProcessOutput());
    const PBGeneratedLightValue ledValues[] = {{0, 0xffff0000u}};
    const PBGeneratedLightStep ledSteps[] = {{100000, ledValues, 1}};
    const PBGeneratedLightAnimation ledAnimation = {
        "led", "LED", "LED", PBLightLoopMode::Loop, ledSteps, 1};
    stOutputOptions ledOptions{};
    ledOptions.setLightAnimation = &ledAnimation;
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_LSLINGLED, PB_ON, false, &ledOptions);
    assert(PBProcessOutput());
    LEDDriver& ledChip = g_PBEngine.m_LEDChip[0];
    assert(ledChip.GetLEDStateFromVal(ledChip.ReadLEDControl(CurrentHW, 0), 0) == LEDDimming);
    assert(ledChip.ReadLEDBrightness(CurrentHW, 0) == 76);
    stOutputOptions brightnessOptions{};
    brightnessOptions.brightness = 34;
    g_PBEngine.SendOutputMsg(PB_OMSG_LEDSET_BRIGHTNESS, IDO_LSLINGLED, PB_ON, false, &brightnessOptions);
    assert(PBProcessOutput());
    assert(ledChip.ReadLEDBrightness(CurrentHW, 0) == 76);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_OFF, false);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_RSLINGLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_ON);
    assert(g_outputDef[IDO_RSLINGLED].lastState == PB_OFF);
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_LSLINGLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_OFF);
    assert(ledChip.ReadLEDBrightness(CurrentHW, 0) == 34);

    stLEDSequence legacyStep{};
    legacyStep.LEDOnBits[0] = 1;
    legacyStep.onDurationMS = 100000;
    const stLEDSequenceData legacySequence = {&legacyStep, 1};
    uint16_t legacyMask[MAX_LED_CHIPS] = {};
    legacyMask[0] = 1;
    g_PBEngine.SendSeqMsg(&legacySequence, legacyMask, PB_LOOP, PB_ON);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_ON);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_ON);
    g_PBEngine.SendSeqMsg(nullptr, nullptr, PB_NOLOOP, PB_OFF);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_OFF);
    assert(PBSetLightChainUpdateInterval(PB_LED, 0, 100000));
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_ON, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_OFF);
    assert(PBSetLightChainUpdateInterval(PB_LED, 0, 0));
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_ON);

    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(!g_PBEngine.m_outputQueue.empty());
    messages = g_PBEngine.m_outputQueue;
    bool white = false;
    while (!messages.empty()) {
        const stOutputMessage message = messages.front();
        messages.pop();
        white |= message.outputMsg == PB_OMSG_NEOPIXEL && message.hasOptions &&
                 message.optionsCopy.neoPixelRed == 255 && message.optionsCopy.neoPixelGreen == 255 &&
                 message.optionsCopy.neoPixelBlue == 255;
    }
    assert(white);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    assert(g_NeoPixelNodeArray[0][0].currentGreen == 255);
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 255);

    for (int i = 0; i < 11; ++i) Press(IDI_RACTIVATE);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_NeoPixelSequenceMap.at(0).sequenceEnabled);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    assert(g_NeoPixelNodeArray[0][0].currentGreen == 0);
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 255);
    assert(g_NeoPixelNodeArray[0][1].currentRed == 0);

    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_STARTLED, PB_ON, false, &gpioOptions);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_ON);
    Press(IDI_START);
    assert(g_PBEngine.pbeGetMainState() == PB_DIAGNOSTICS);
    assert(!g_PBEngine.m_outputQueue.empty());
    messages = g_PBEngine.m_outputQueue;
    while (!messages.empty()) {
        const stOutputMessage message = messages.front();
        messages.pop();
        if (message.outputMsg == PB_OMSG_NEOPIXEL) {
            assert(message.optionsCopy.neoPixelRed == 0 && message.optionsCopy.neoPixelGreen == 0 &&
                   message.optionsCopy.neoPixelBlue == 0);
        } else {
            assert(message.outputState == PB_OFF);
        }
    }
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 0);
    assert(g_NeoPixelNodeArray[0][0].currentGreen == 0);
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 0);
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);

    stNeoPixelNode sequenceNodes[g_NeoPixelSize[0]]{};
    sequenceNodes[0].stagedRed = 42;
    sequenceNodes[0].stagedBrightness = 255;
    const stNeoPixelSequence sequenceSteps[] = {{sequenceNodes, 100000, 255}};
    const stNeoPixelSequenceData sequence = {sequenceSteps, 1};
    stOutputOptions options{};
    options.setNeoPixelSequence = &sequence;
    options.loopMode = PB_LOOP;
    g_PBEngine.SendOutputMsg(PB_OMSG_NEOPIXEL_SEQUENCE, IDO_NEOPIXEL0, PB_ON, false, &options);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 42);
    const stNeoPixelSequence badSteps[] = {{sequenceNodes, 0, 255}};
    const stNeoPixelSequenceData badSequence = {badSteps, 1};
    options.setNeoPixelSequence = &badSequence;
    g_PBEngine.SendOutputMsg(PB_OMSG_NEOPIXEL_SEQUENCE, IDO_NEOPIXEL0, PB_ON, false, &options);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_NeoPixelSequenceMap.at(0).sequenceEnabled);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 42);
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 0, 0, 180);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 42);
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 0);
    g_PBEngine.SendOutputMsg(PB_OMSG_NEOPIXEL_SEQUENCE, IDO_NEOPIXEL0, PB_OFF, false);
    assert(PBProcessOutput());
    assert(!g_PBEngine.m_NeoPixelSequenceMap.at(0).sequenceEnabled);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 0);
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 180);

    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 1, 0, 100, 0);
    assert(PBProcessOutput());
    const PBGeneratedLightValue generatedValues[] = {{0, 0xffff0000u}};
    const PBGeneratedLightStep generatedSteps[] = {{100000, generatedValues, 1}};
    const PBGeneratedLightAnimation generated = {
        "red", "Red", "NEO0", PBLightLoopMode::Loop, generatedSteps, 1};
    stOutputOptions generatedOptions{};
    generatedOptions.setLightAnimation = &generated;
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_NEOPIXEL0, PB_ON, false, &generatedOptions);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    assert(g_NeoPixelNodeArray[0][1].currentGreen == 100);
    const PBGeneratedLightAnimation wrongChain = {
        "wrong", "Wrong", "NEO1", PBLightLoopMode::Once, generatedSteps, 1};
    generatedOptions.setLightAnimation = &wrongChain;
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_NEOPIXEL0, PB_ON, false, &generatedOptions);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_NeoPixelSequenceMap.at(0).sequenceEnabled);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    g_PBEngine.m_lightAnimationsValid = false;
    generatedOptions.setLightAnimation = &generated;
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_NEOPIXEL0, PB_ON, false, &generatedOptions);
    assert(PBProcessOutput());
    assert(g_PBEngine.m_NeoPixelSequenceMap.at(0).sequenceEnabled);
    g_PBEngine.m_lightAnimationsValid = true;
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 0, 0, 180);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    g_PBEngine.SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, IDO_NEOPIXEL0, PB_OFF, false);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 180);
    assert(g_NeoPixelNodeArray[0][1].currentGreen == 100);

    assert(PBSetLightChainUpdateInterval(PB_NEOPIXEL, 0, 100000));
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 0, 50, 0);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentBlue == 180);
    assert(PBSetLightChainUpdateInterval(PB_NEOPIXEL, 0, 0));
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentGreen == 50);

    neo.SetMaxBrightness(64);
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 128, 0, 0, 255);
    assert(PBProcessOutput());
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 255, 0, 0, 128);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    assert(g_NeoPixelNodeArray[0][0].currentBrightness == 64);
    neo.SetMaxBrightness(128);
    assert(PBProcessOutput());
    assert(g_NeoPixelNodeArray[0][0].currentBrightness == 128);

    g_PBEngine.SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED, PB_ON, false);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_ON, false);
    g_PBEngine.SendNeoPixelAllMsg(IDO_NEOPIXEL0, 100, 100, 100);
    assert(PBProcessOutput());
    g_PBEngine.pbeSetTableState(PBTableState::PBTBL_START);
    g_PBEngine.SendOutputMsg(PB_OMSG_LED, IDO_LSLINGLED, PB_ON, false);
    assert(PBProcessOutput());
    assert(g_outputDef[IDO_STARTLED].lastState == PB_OFF);
    assert(g_outputDef[IDO_LSLINGLED].lastState == PB_ON);
    assert(g_NeoPixelNodeArray[0][0].currentRed == 0);
    g_PBEngine.pbeSetTableState(PBTableState::PBTBL_START);
    assert(g_PBEngine.m_outputQueue.empty());

    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 255, 0, 0, 128);
    assert(PBProcessOutput());
    neo.SetTimingMethod(NEOPIXEL_TIMING_DISABLED);
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 0, 255, 0);
    assert(PBProcessOutput());
    assert(neo.HasStagedChanges());
    assert(g_NeoPixelNodeArray[0][0].currentRed == 255);
    g_PBEngine.SendNeoPixelSingleMsg(IDO_NEOPIXEL0, 0, 255, 0, 0, 128);
    assert(PBProcessOutput());
    assert(!neo.HasStagedChanges());

    Press(IDI_LFLIP);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_TESTMODE);
    Press(IDI_LACTIVATE);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_DIAGNOSTICS);
    Press(IDI_RFLIP);
    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_BENCHMARK);
    g_PBEngine.m_BenchmarkDone = true;
    Press(IDI_START);
    assert(g_PBEngine.pbeGetMainState() == PB_DIAGNOSTICS);
    Press(IDI_RFLIP);
    const bool overlay = g_PBEngine.m_EnableOverlay;
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.m_EnableOverlay != overlay);
    Press(IDI_RFLIP);
    const bool fps = g_PBEngine.m_ShowFPS;
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.m_ShowFPS != fps);
    Press(IDI_RFLIP);
    Press(IDI_RACTIVATE);
    assert(g_PBEngine.pbeGetMainState() == PB_BOOTUP);
}
