// Pinball_Engine.h:  Header file for the PBEngine class - the main pinball engine

// Copyright (c) 2025 Jeffrey D. Bock, unless otherwise noted. Licensed under a Creative Commons Attribution-NonCommercial 4.0 International License.
// The license can be found here: <https://creativecommons.org/licenses/by-nc/4.0/>.
// Additional details can also be found in the license file in the root of the project.

#ifndef Pinball_Engine_h
#define Pinball_Engine_h

// Platform and core includes
#include "PBBuildSwitch.h"
#include "PBOGLES.h"
#include "PBGfx.h"
#include "Pinball_IO.h"
#include "Pinball_Table.h"
#include "PBSound.h"
#include "PBDebounce.h"
#include "PBVideoPlayer.h"

// Forward declarations
class PBDevice;
class pbdEjector;
class pbdHopperEjector;

// Standard library includes
#include <iostream>
#include <stdio.h>
#include <vector>
#include <queue>
#include <map>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <string>
#include <array>
#include <climits>
#include <random>

// Hardware configuration defines
// These reflect the maximum number of addressable chips for each type:
//   IO  (TCA9555):  0x20-0x27 = 8 possible addresses
//   LED (TLC59116): 0x60-0x6F = 16 range, minus 0x68 All-Call = 15 usable
#define MAX_IO_CHIPS    8
#define MAX_LED_CHIPS   15

// Generated pixel IDs and chain sizes, indexed by NeoPixel boardIndex.
#include "neopixel_defs_generated.h"

// Calculate SPI buffer sizes: each LED is 3 bytes (GRB), each byte needs 4 SPI bytes
// Total: numLEDs * 3 * 4 bytes
constexpr unsigned int g_NeoPixelSPIBufferSize[] = {
    g_NeoPixelSize[0] * 3 * 4,  // Driver 0 SPI buffer size
    g_NeoPixelSize[1] * 3 * 4   // Driver 1 SPI buffer size
};

// Create a an array of NeoPixelNode arrays for each NeoPixel driver
// These all are pre-allocated during boot time to avoid dynamic memory allocation during runtime
// If you add more drivers, you will need to update this section - the BoardID of the NeoPixel in g_outputDef defines the index
extern stNeoPixelNode* g_NeoPixelNodeArray[2];
extern stNeoPixelNode g_NeoPixelNodes0[g_NeoPixelSize[0]];  // Driver 0 nodes
extern stNeoPixelNode g_NeoPixelNodes1[g_NeoPixelSize[1]];  // Driver 1 nodes

// Pre-allocated SPI buffers for each NeoPixel driver (can be null if not using SPI modes)
extern unsigned char* g_NeoPixelSPIBufferArray[2];
extern unsigned char g_NeoPixelSPIBuffer0[g_NeoPixelSPIBufferSize[0]];  // Driver 0 SPI buffer
extern unsigned char g_NeoPixelSPIBuffer1[g_NeoPixelSPIBufferSize[1]];  // Driver 1 SPI buffer

// Initialize NeoPixel array pointers - call during early initialization
inline void initNeoPixelArrays() {
    g_NeoPixelNodeArray[0] = g_NeoPixelNodes0;
    g_NeoPixelNodeArray[1] = g_NeoPixelNodes1;
    g_NeoPixelSPIBufferArray[0] = g_NeoPixelSPIBuffer0;
    g_NeoPixelSPIBufferArray[1] = g_NeoPixelSPIBuffer1;
}

// Sequence timing defines - this will need to be updated if more LED chips are added
#define LED0_SEQ_MASK 0x1
#define LED1_SEQ_MASK 0x2
#define LED2_SEQ_MASK 0x4
#define LEDALL_SEQ_MASK 0x7

// Forward declarations for enums and structs
enum PBMainState {
    PB_BOOTUP = 0,
    PB_STARTMENU = 1,
    PB_PLAYGAME = 2,
    PB_TESTMODE = 3,
    PB_BENCHMARK = 4,
    PB_CREDITS = 5,
    PB_SETTINGS = 6,
    PB_DIAGNOSTICS = 7,
    PB_TESTSANDBOX = 8,
    PB_SIMPLEFLIPMODE = 9,
    PB_HIGHSCORES = 10,
    PB_LIGHTTEST = 11
};

enum PBTestModeState{ 
    PB_TESTINPUT = 0,
    PB_TESTOUTPUT = 1
};

enum PBDifficultyMode{ 
    PB_EASY = 0,
    PB_NORMAL = 1,
    PB_HARD = 2,
    PB_EPIC = 3,
    PB_DMEND
};

enum PBSequenceLoopMode { 
    PB_NOLOOP = 0,
    PB_LOOP = 1,
    PB_PINGPONG = 2,
    PB_PINGPONGLOOP = 3
};

// Forward declarations for table enums
enum class PBTableState;

// Structure forward declarations and type definitions
struct stLEDSequence;
struct stNeoPixelSequence;
struct PBGeneratedLightAnimation;
struct PBGeneratedLightPreset;
constexpr unsigned int PB_ALL_LIGHTS = UINT_MAX;
constexpr unsigned int PB_OUTPUT_LIGHT = UINT_MAX - 1;

// LED Sequence data structure - compile-time friendly
struct stLEDSequenceData {
    const stLEDSequence* steps;  // Pointer to static array of steps
    int stepCount;               // Number of steps in the array (changed to int for consistency)
};

typedef const stLEDSequenceData LEDSequence;

// NeoPixel Sequence data structure - compile-time friendly
struct stNeoPixelSequenceData {
    const stNeoPixelSequence* steps;  // Pointer to static array of steps
    int stepCount;                     // Number of steps in the array
};

typedef const stNeoPixelSequenceData NeoPixelSequence;

// Input message structures
struct stInputMessage {
    PBInputMsg inputMsg;
    unsigned int inputId;
    PBPinState inputState;
    unsigned long sentTick; 
};

// Output message structures
struct stOutputOptions {
    unsigned int onBlinkMS = 0;
    unsigned int offBlinkMS = 0;
    unsigned int brightness = 255;
    PBSequenceLoopMode loopMode = PB_NOLOOP;
    uint16_t activeLEDMask[MAX_LED_CHIPS] = {};
    const LEDSequence *setLEDSequence = nullptr;
    const NeoPixelSequence *setNeoPixelSequence = nullptr;
    const PBGeneratedLightAnimation* setLightAnimation = nullptr;
    const PBGeneratedLightPreset* setLightPreset = nullptr;
    unsigned int lightId = 0;
    uint32_t lightMain = 0xff000000u;
    uint32_t lightAlternate = 0xff000000u;
    uint8_t neoPixelRed = 0;
    uint8_t neoPixelGreen = 0;
    uint8_t neoPixelBlue = 0;
    unsigned int neoPixelIndex = ALLNEOPIXELS;
};

struct stOutputMessage {
    PBOutputMsg outputMsg;
    unsigned int outputId;
    PBPinState outputState;
    bool usePulse;
    unsigned long sentTick;
    stOutputOptions *options;  // Pointer for backward compatibility, but will be copied
    stOutputOptions optionsCopy;  // Actual storage for options data
    bool hasOptions;  // Flag to indicate if options are valid
};

struct stOutputPulse {
    unsigned int outputId;
    unsigned int onTimeMS;
    unsigned int offTimeMS;
    unsigned long startTickMS;
    unsigned int lightIndex = ALLNEOPIXELS;
    uint32_t lightArgb = 0xffffffffu;
};

// Timer structure for pbeSetTimer functionality
struct stTimerEntry {
    unsigned int timerId;          // User-supplied timer ID
    unsigned int durationMS;       // Timer duration in milliseconds
    unsigned long startTickMS;     // Time when timer was started
    unsigned long expireTickMS;    // Time when timer should expire
    bool repeat;                   // If true, timer automatically restarts after expiring
};

// Reserved timer ID for the watchdog timer
#define WATCHDOGTIMER_ID 0

// Timer ID for game-end "Game Over" display (10-second auto-return to start)
#define GAMEEND_COMPLETE_TIMER_ID 200

// Timer ID for inlane-triggered ball save (5-second timeout)
#define BALLSAVE_TIMER_ID 201

// Timer ID for PlayerEnd 4-second display countdown
#define PLAYEREND_DISPLAY_TIMER_ID 202

// Maximum number of active timers allowed
#define MAX_TIMERS 10

// Console rendering start Y position (below title bar)
#define CONSOLE_START_Y 42

struct stLEDSequenceInfo {
    bool sequenceEnabled = false;
};

struct stLEDSequence {
    uint16_t LEDOnBits [MAX_LED_CHIPS];
    unsigned int onDurationMS;
    unsigned int offDurationMS;
};

// NeoPixel sequence step structure
struct stNeoPixelSequence {
    const stNeoPixelNode* nodeArray;  // Pointer to array of RGBB values for this step
    unsigned int onDurationMS;         // Duration to display this step
    uint8_t brightness;                // Brightness for this step (0-255, default 255)
};

// NeoPixel sequence info structure
struct stNeoPixelSequenceInfo {
    bool sequenceEnabled;
    bool firstTime;
    PBSequenceLoopMode loopMode;
    unsigned long sequenceStartTick;
    unsigned long stepStartTick;
    int currentSeqIndex;
    int previousSeqIndex;
    int indexStep;
    NeoPixelSequence *pNeoPixelSequence;
    unsigned int driverIndex;  // Which NeoPixel driver this sequence is for
};

// Save file structures
// NOTE: All members must be POD-safe types for binary serialization.
// std::string is NOT safe - it contains internal heap pointers that become invalid
// when loaded from disk. Use fixed char arrays instead.
struct stHighScoreData {
    unsigned long highScore;
    char playerInitials[4];  // Fixed-size null-terminated array; POD-safe for binary serialization
    int dungeonLevel;        // Tower level achieved
    int dungeonFloor;        // Highest floor achieved
    
    // Default constructor for safe initialization
    stHighScoreData() : highScore(0), playerInitials{}, dungeonLevel(0), dungeonFloor(0) {}
};

#define NUM_HIGHSCORES 10
#define MAINVOLUME_DEFAULT 10
#define MUSICVOLUME_DEFAULT 10
#define BALLSPERGAME_DEFAULT 3
#define DIFFICULTY_DEFAULT PB_NORMAL

// Platform identifiers stored in save file - must detect all three build modes
#define SAVEPLATFORM_WINDOWS 0
#define SAVEPLATFORM_DEBIAN  1
#define SAVEPLATFORM_RASPI   2

struct stSaveFileData {
    uint8_t osPlatform;  // Which OS/platform created this file (SAVEPLATFORM_*)
    unsigned int mainVolume;
    unsigned int musicVolume;
    unsigned int ballsPerGame;
    PBDifficultyMode difficulty;
    std::array<stHighScoreData, NUM_HIGHSCORES> highScores;
    
    // Default constructor for safe initialization
    stSaveFileData() : osPlatform(SAVEPLATFORM_DEBIAN), mainVolume(MAINVOLUME_DEFAULT), 
                       musicVolume(MUSICVOLUME_DEFAULT), ballsPerGame(BALLSPERGAME_DEFAULT),
                       difficulty(PB_NORMAL) {}
};

// Make new class named PBGame that inheritis from PBOGLES with just essential functions
class PBEngine : public PBGfx {
public:
    PBEngine();
    ~PBEngine();

    // Public funcation for dealing w/ rendering and loading screens by screen state
    bool pbeRenderScreen(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderGameScreen(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderOverlay(unsigned long currentTick, unsigned long lastTick);
    bool pbeLoadGameScreen (PBMainState state);

    // Console functions
    void pbeSendConsole(std::string output, bool debug = false);
    void pb3dSendConsole(const std::string& msg, bool debug = false) override { pbeSendConsole(msg, debug); }
    void pbeClearConsole();
    void pbeRenderConsole(unsigned int startingX, unsigned int startingY, unsigned int startLine);

    // Functions to manage the game states (main and pinball game)
    void pbeUpdateState(stInputMessage inputMessage);
    void pbeUpdateGameState(stInputMessage inputMessage);
    void pbeSetTableState(PBTableState state);
    void pbeApplyLightPreset(const char* mode);
    void pbeForceUpdateState();
    PBMainState pbeGetMainState() { return m_mainState; }

    // ========================================================================
    // MODE SYSTEM FUNCTIONS
    // ========================================================================
    
    // Mode management functions
    void pbeUpdateModeState(unsigned long currentTick);
    bool pbeCheckModeTransition(unsigned long currentTick);
    void pbeEnterMode(PBTableMode newMode, unsigned long currentTick);
    void pbeExitMode(PBTableMode exitingMode, unsigned long currentTick);
    
    // Helper function to update mode system (reduces code duplication)
    void pbeUpdateModeSystem(stInputMessage inputMessage, unsigned long currentTick);
    
    // Mode-specific state update functions
    void pbeUpdateNormalPlayMode(stInputMessage inputMessage, unsigned long currentTick);
    void pbeUpdateMultiballMode(stInputMessage inputMessage, unsigned long currentTick);
    void pbeUpdateInTowerMode(stInputMessage inputMessage, unsigned long currentTick);
    
    // Mode qualification check functions
    bool pbeCheckMultiballQualified();
    
    // Screen manager functions
    void pbeRequestScreen(PBTableState tableState, int subScreenState, ScreenPriority priority, unsigned long durationMs, bool canBePreempted);
    void pbeUpdateScreenManager(unsigned long currentTick);
    void pbeClearScreenRequests();
    void pbeClearPriority0Screen();  // Clear only priority 0 screen, leaving numbered priority queue
    PBTableState pbeGetCurrentScreenState();
    int pbeGetCurrentSubScreenState();

    // Save File Functions
    bool pbeLoadSaveFile(bool loadDefaults, bool resetScores);
    bool pbeSaveFile();
    void resetHighScores();

    // Setup input / outputs
    bool pbeSetupIO();
    
    // Output message functions
    void SendOutputMsg(PBOutputMsg outputMsg, unsigned int outputId, PBPinState outputState, bool usePulse, stOutputOptions* options = nullptr);
    void SendRGBMsg(unsigned int redId, unsigned int greenId, unsigned int blueId, PBLEDColor color, PBPinState outputState, bool usePulse, stOutputOptions* options = nullptr);
    void SendSeqMsg(const LEDSequence* sequence, const uint16_t* mask, PBSequenceLoopMode loopMode, PBPinState outputState);
    void SendLightMsg(unsigned int chainOutputId, unsigned int lightId, uint32_t argb);
    void SendOutputLightMsg(unsigned int outputId, uint32_t argb);
    void SendLightBlinkMsg(unsigned int chainOutputId, unsigned int lightId,
                           uint32_t mainArgb, uint32_t alternateArgb,
                           unsigned int mainMs, unsigned int alternateMs);
    void SendNeoPixelAllMsg(unsigned int neoPixelId, uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness = 255);
    void SendNeoPixelAllMsg(unsigned int neoPixelId, PBLEDColor color, uint8_t brightness = 255);
    void SendNeoPixelSingleMsg(unsigned int neoPixelId, unsigned int pixelIndex, uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness = 255);
    void SendNeoPixelSingleMsg(unsigned int neoPixelId, unsigned int pixelIndex, PBLEDColor color, uint8_t brightness = 255);
    
    // Input configuration functions
    bool SetAutoOutput(unsigned int index, bool autoOutputEnabled);
    
    // Auto output enable/disable functions
    void SetAutoOutputEnable(bool enable) { m_autoOutputEnable = enable; }
    bool GetAutoOutputEnable() const { return m_autoOutputEnable; }
    
    // Device management functions
    void pbeAddDevice(PBDevice* device);
    void pbeClearDevices();
    void pbeExecuteDevices();
    
    // Timer functions
    bool pbeSetTimer(unsigned int timerId, unsigned int timerValueMS, bool repeat = false);
    bool pbeSetWatchdogTimer(unsigned int timerValueMS);
    void pbeProcessTimers();
    bool pbeTimerActive(unsigned int timerId);
    void pbeTimerStop(unsigned int timerId);
    void pbeTimerStopAll(bool stopWatchdog = false);
    
    #ifdef ENABLE_PINBALL_HARDWARE
        // This map is used for whatever arbitrary Raspberry Pi inputs are used (from the main board)
        // Note: IO expansion chips are not included in the structure
        std::map<int, cDebounceInput> m_inputPiMap;
    #endif

    // Member variables for LED and IO chips - in Windows they are just faked
    // Chip arrays are pre-allocated to MAX size; actual count discovered at runtime via pbeScanI2CBus()
    // It costs extra memory to pre-allocate the max size, but it simplifies the code and avoids dynamic memory allocation during runtime
    
    IODriverDebounce m_IOChip[MAX_IO_CHIPS] = {
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1),
        IODriverDebounce(0, 0xFF, 1)
    };

    LEDDriver m_LEDChip[MAX_LED_CHIPS] = {
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0),
        LEDDriver(0)
    };

    AmpDriver m_ampDriver = AmpDriver(0);

    // I2C bus scan results - populated by pbeScanI2CBus() at startup
    int m_numIOChips    = 0;
    int m_numLEDChips   = 0;
    int m_numAmpDevices = 0;
    uint8_t m_IOChipAddresses[MAX_IO_CHIPS]   = {};
    uint8_t m_LEDChipAddresses[MAX_LED_CHIPS] = {};
    uint8_t m_ampAddress = 0;

    // Saved I2C scan result strings (set by pbeScanI2CBus, shown in overlay)
    std::string m_scanIOConsoleLine;
    std::string m_scanLEDConsoleLine;
    std::string m_scanAmpConsoleLine;

    // NeoPixel driver map - drivers are created dynamically during initialization
    // Key: boardIndex from g_outputDef
    std::map<int, NeoPixelDriver> m_NeoPixelDriverMap;

    // Sound system for background music and effects
    PBSound m_soundSystem;

    // Member variables for the sprites used in the screens
    // We might switch this to a query by name mechansim, but that would be slower...
    unsigned int m_defaultFontSpriteId;
    unsigned int m_consoleTextHeight;

    // Boot Screen variables
    unsigned int m_BootUpConsoleId, m_BootUpStarsId, m_BootUpStarsId2, m_BootUpStarsId3, m_BootUpStarsId4, m_BootUpTitleBarId;
    bool m_PassSelfTest, m_RestartBootUp;
    bool m_lightAnimationsValid = false;

    // Start Menu Screen variables
    unsigned int m_StartMenuFontId, m_StartMenuSwordId, m_CurrentMenuItem;
    bool m_RestartMenu,  m_GameStarted;

    // Test Mode Screen variables
    PBTestModeState m_TestMode;
    bool m_LFON, m_RFON, m_LAON, m_RAON,  m_RestartTestMode;
    unsigned int m_CurrentOutputItem;
    std::vector<unsigned int> m_testIOOutputs;

    // Settings screen / game variables
    unsigned int m_CurrentSettingsItem;
    stSaveFileData m_saveFileData;
    bool m_RestartSettings; 

    // Diagnostics Menu
    unsigned int m_CurrentDiagnosticsItem;
    bool m_EnableOverlay;
    bool m_RestartDiagnostics;
    bool m_ShowFPS;
    int m_RenderFPS;

    // Credits screen
    unsigned int m_CreditsScrollY, m_TicksPerPixel, m_StartTick;
    bool m_RestartCredits;

    // Benchmark screen
    unsigned int m_TicksPerScene, m_BenchmarkStartTick, m_CountDownTicks, m_aniId;
    bool m_BenchmarkDone, m_RestartBenchmark;
    // 3D benchmark
    unsigned int m_bench3DModelId;
    unsigned int m_bench3DDiceInstance[4];
    bool m_bench3DDiceLoaded;

    // Test Sandbox screen variables
    bool m_RestartTestSandbox;
    PBVideoPlayer* m_sandboxVideoPlayer;
    unsigned int m_sandboxVideoSpriteId;
    bool m_sandboxVideoLoaded;
    unsigned long m_videoFadeStartTick;
    bool m_videoFadingIn;
    bool m_videoFadingOut;
    float m_videoFadeDurationSec;
    pbdHopperEjector* m_simpleFlipEjector;
    
    // 3D sandbox test variables
    unsigned int m_sandboxD20ModelId;
    unsigned int m_sandboxDiceInstance[4];
    bool m_sandboxDiceLoaded;

    // Tile-mapped sprite sandbox test variables
    unsigned int m_sandboxTileSpriteId;
    unsigned int m_sandboxTileAnimId;
    unsigned int m_sandboxTileStartId;
    unsigned int m_sandboxTileEndId;
    bool m_sandboxTileLoaded;

    // Crystalwing animated 3D model test
    unsigned int m_sandboxWingModelId;
    unsigned int m_sandboxWingInstance;
    bool m_sandboxWingLoaded;
    int   m_sandboxWingTestState;  // 0=static, 1..N=clip index 0..N-1
    float m_sandboxWingRotY;         // current Y rotation for animated model (degrees)
    
    // Simple Flip Mode screen variables
    bool m_RestartSimpleFlipMode;
    bool m_OverlayWasOnBeforeSimpleFlip;  // Track if overlay was already on when entering

    // Basic Table Variables
    pbdHopperEjector* m_hopperDevice;    // Ball hopper ejector device
    bool m_leftInlaneLEDOn;              // Left inlane LED current state
    bool m_rightInlaneLEDOn;             // Right inlane LED current state
    int  m_mainNeoPixelMode;             // 0=unset, 1=pulse_blue, 2=snake, 3=off(gameend)
    bool m_innLaneLEDOn[3];             // Inn lane 1/2/3 LED states
    bool m_keyTargetLEDOn[3];           // Key target 1/2/3 LED states

    // High Scores screen variables
    bool m_RestartHighScores;

    // Message queue variables
    std::queue<stInputMessage> m_inputQueue;
    std::mutex m_inputQMutex;
    std::queue<stOutputMessage> m_outputQueue;
    std::mutex m_outputQMutex;
    std::map<unsigned int, stOutputPulse> m_outputPulseMap;
    stLEDSequenceInfo m_LEDSequenceInfo;
    std::map<int, stNeoPixelSequenceInfo> m_NeoPixelSequenceMap;  // Key: boardIndex
    std::mutex m_deferredQMutex;
    std::vector<stTimerEntry> m_timerQueue;
    std::mutex m_timerQMutex;
    stTimerEntry m_watchdogTimer;  // Dedicated watchdog timer (timerId = 0)

    // Main Backglass Variables
    unsigned int m_PBTBLBackglassId;
    
    // Main screen variables
    unsigned int m_PBTBLMainScreenBGId;
    unsigned int m_PBTBLStarBackgroundId;
    unsigned int m_PBTBLCharacterCircle256Id, m_PBTBLDungeon256Id, m_PBTBLShield256Id, m_PBTBLSword256Id, m_PBTBLTreasure256Id;
    unsigned int m_PBTBLDungeonEyesBlinkId;
    unsigned long m_dungeonBlinkNextTick;
    unsigned int m_PBTBLDragonCoinSmallId;
    unsigned int m_PBTBLDragonCoinSmallInstId[4];
    bool m_coinDropActive[4];
    unsigned long m_coinDropStartTick[4];
    int m_coinDropXOffset[4];
    unsigned int m_PBTBLArcherHeadshot256Id, m_PBTBLKnightHeadshot256Id, m_PBTBLWolfHeadshot256Id;

    // Sword ramp fire animation sprites and state
    unsigned int m_PBTBLFireSmall1Id, m_PBTBLFireSmall2Id, m_PBTBLFireSmall3Id, m_PBTBLFireSmall4Id;
    bool m_swordFireAnimActive;
    unsigned long m_swordFireAnimStartTick;

    // Shield ramp shake + dent animation sprites and state
    unsigned int m_PBTBLDentId;
    bool m_shieldShakeAnimActive;
    unsigned long m_shieldShakeAnimStartTick;
    unsigned long m_shieldShakeLastChangeTick;
    int m_shieldShakeOffsetX;
    int m_shieldShakeOffsetY;
    int m_shieldDentOffsetX;
    int m_shieldDentOffsetY;

    // Shield slash overlay sprites and fade state
    unsigned int m_PBTBLSlash1Id, m_PBTBLSlash2Id, m_PBTBLSlashClawId;
    bool m_shieldSlashActive;
    unsigned long m_shieldSlashStartTick;
    int m_shieldSlashIndex;
    int m_shieldSlashOffsetX;
    int m_shieldSlashOffsetY;
    
    // Extra ball screen variables
    PBVideoPlayer* m_extraBallVideoPlayer;
    unsigned int m_extraBallVideoSpriteId;
    bool m_extraBallVideoLoaded;

    // Start state
    unsigned int m_PBTBLStartDoorId, m_PBTBLLeftDoorId, m_PBTBLRightDoorId, m_PBTBLFlame1Id, m_PBTBLFlame2Id, m_PBTBLFlame3Id; 
    unsigned int m_PBTBLDoorDragonId, m_PBTBLDragonEyesId, m_PBTBLDoorDungeonId;
    unsigned int m_PBTBLFlame1StartId, m_PBTBLFlame2StartId, m_PBTBLFlame3StartId, m_PBTBLeftDoorStartId, m_PBTBRightDoorStartId;
    unsigned int m_PBTBLFlame1EndId, m_PBTBLFlame2EndId, m_PBTBLFlame3EndId, m_PBTBLeftDoorEndId, m_PBTBRightDoorEndId;
    unsigned int m_PBTBLTextStartId, m_PBTBLTextEndId;
    bool m_PBTBLStartDoorsDone, m_PBTBLOpenDoors;

    bool m_RestartTable;
    
    // Reset state tracking
    bool m_ResetButtonPressed;         // Track if reset was pressed once
    PBTableState m_StateBeforeReset;   // State to return to if reset is cancelled
    PBTableState m_ScreenBeforeResetState; // Table state to restore if reset is cancelled
    int m_ScreenBeforeResetSubState;   // Subscreen state to restore if reset is cancelled
    bool m_hasScreenBeforeReset;       // Track if we have a saved screen to restore
    unsigned int m_PBTBLResetSpriteId; // Sprite ID for reset screen background

    // InTower mode sprite IDs
    unsigned int m_TowerClimbId;       // Sprite ID for towerclimb.png
    unsigned int m_DoorOpenId;         // Sprite ID for dooropen.png
    unsigned int m_DoorClosedId;       // Sprite ID for doorclosed.png
    unsigned int m_DoorBlockedId;      // Sprite ID for doorblocked.png
    unsigned int m_DoorWall1Id;        // Sprite ID for doorwall1.png (hallway with torch)
    unsigned int m_DoorWall2Id;        // Sprite ID for doorwall2.png (hallway without torch)
    unsigned int m_DoorStairsId;       // Sprite ID for doorstairs.png (open door with stairs/ladder room)
    unsigned int m_TowerSmallTopId;    // Sprite ID for towersmalltop.png (top cap of side mini-tower)
    unsigned int m_TowerSmallOpenId;   // Sprite ID for towersmallopen.png (open TC / base TO)
    unsigned int m_TowerSmallClosedId; // Sprite ID for towersmallclosed.png (closed TC)
    unsigned int m_TowerSectionId;     // Sprite ID for towersection.png (TS connecting section)
    unsigned int m_DoorLeftId;          // Sprite ID for doorleft.png  (floor left cap)
    unsigned int m_DoorRightId;         // Sprite ID for doorright.png (floor right cap)
    unsigned int m_DoorMidId;           // Sprite ID for doormid.png   (floor middle tile, tiled)
    unsigned int m_inTowerAvatarId;     // Sprite ID for avatarsprite.png (tile sequence 0-3)
    unsigned int m_inTowerKnightPortraitId; // Center-anchored Knight portrait for exit animation
    unsigned int m_inTowerPriestPortraitId; // Center-anchored Priest portrait for exit animation
    unsigned int m_inTowerRangerPortraitId; // Center-anchored Ranger portrait for exit animation
    unsigned int m_inTowerChampionBorderId; // Center-anchored portrait border for exit animation
    unsigned long m_inTowerAvatarOpenTick; // Tick the active door-avatar animation began
    unsigned int m_inTowerD20ModelId;  // 3D model ID for InTower d20
    unsigned int m_inTowerD20InstanceId; // 3D instance ID for InTower d20
    bool         m_inTowerD20Loaded;   // True when model+instance are ready
    bool         m_inTowerD20Spinning; // True while 0.5s spin is active
    unsigned long m_inTowerD20SpinStartTick; // Spin start tick
    float        m_inTowerD20SpinBaseRotX; // Spin base rot X (degrees)
    float        m_inTowerD20SpinBaseRotY; // Spin base rot Y (degrees)
    float        m_inTowerD20SpinBaseRotZ; // Spin base rot Z (degrees)
    float        m_inTowerD20RotX;     // Current rot X (degrees)
    float        m_inTowerD20RotY;     // Current rot Y (degrees)
    float        m_inTowerD20RotZ;     // Current rot Z (degrees)
    int          m_inTowerD20Value;    // Face value currently facing the user
    // Dice roll sub-state (within dungeon phase 2): flippers start then stop the
    // spin, then advance.  0 = idle (ready to roll), 1 = spinning, 2 = stopped.
    int          m_inTowerD20RollState;
    unsigned long m_inTowerD20StopTick; // tick when the spin stopped (bounce settle)
    bool         m_inTowerCriticalFailure; // True when the current D20 roll is a 1
    bool         m_inTowerCriticalSuccess; // True when the current D20 roll is a 20

    // InTower dungeon grid zoom-in animation state
    unsigned long m_dungeonGridAnimStartTick;  // Tick when zoom-in animation started
    bool          m_dungeonGridAnimPending;    // True = reset animation on next render call

    // InTower dungeon presentation phase
    //   0 = fullscreen, no dice
    //   1 = shrinking from fullscreen to small (door already opened)
    //   2 = small + dice shown, waiting for roll
    //   3 = small + dice rolling / settled, waiting for reset
    int           m_inTowerDungeonPhase;
    unsigned long m_inTowerShrinkAnimStartTick; // Tick when shrink animation began
    bool          m_inTowerDoorJustOpened;      // True after door opened, waiting for shrink press
    int           m_inTowerOpenedRow;           // Row of the door opened this visit (-1 = none)
    int           m_inTowerOpenedCol;           // Col of the door opened this visit (-1 = none)
    float         m_inTowerAvatarRoomProgress;  // Completed door-entry progress retained during a room fight
    bool          m_inTowerChallengeDoorOverrideActive; // Render-only override keeps the challenge door visually closed
    int           m_inTowerChallengeDoorOverrideRow;    // Row of the door to override while the challenge is active
    int           m_inTowerChallengeDoorOverrideCol;    // Col of the door to override while the challenge is active

    // InTower warrior enemy tile-sprites (drawn under the dice during the roll)
    unsigned int  m_inTowerEnemyBaseId;         // Base tile sprite (warriortilesmall.png)
    unsigned int  m_inTowerEnemyInstanceIds[20];// 20 renderable instances
    bool          m_inTowerEnemyLoaded;         // True when sprite + instances are ready
    bool          m_inTowerEnemiesActive;       // True while enemies should draw/animate
    bool          m_inTowerEnemiesNeedSpawn;    // True = randomize positions/tiles next render
    int           m_inTowerEnemyCount;          // Number of enemies to draw (0-20)
    int           m_inTowerEnemyRemaining;      // Survivors after the roll (rest render as corpses)
    int           m_inTowerRollEnemyCount;      // Survivors alive when the current D20 roll started
    unsigned long m_inTowerEnemyAnimTick;       // Tick of last 250ms animation step
    unsigned int  m_inTowerEnemySlashType[20];  // Per-enemy slash variant (0=slash1,1=slash2) for the death overlay
    unsigned long m_inTowerEnemyDeathTick[20];  // Per-enemy defeat tick for independent slash/fade timing
    InTowerFlowState m_inTowerFlowState;
    unsigned long m_inTowerFlowStateStartTick;
    int m_inTowerSelectedDoor;
    bool m_inTowerChallengeMode;
    bool m_inTowerResolutionApplied;
    int m_inTowerResolutionStep; // 0=none, 1=sword, 2=shield, 3=HP, 4=result hold
    unsigned long m_inTowerResolutionStepStartTick;
    int m_inTowerPendingDamage;
    unsigned long m_inTowerHitPointFlashTick;
    PBVideoPlayer* m_inTowerVideoPlayer;
    unsigned int m_inTowerVideoSpriteId;
    bool m_inTowerVideoLoaded;
    bool m_inTowerVideoSkipRequested;

    int m_dragonMultiballResult; // 0=selecting, 1=failed, 2=defeated
    unsigned long m_dragonMultiballResultTick;

    // Multi-player game state
    pbGameState m_playerStates[4];    // Array of 4 player states
    unsigned int m_currentPlayer;     // Current active player (0-3)
    
    // Main score animation tracking
    unsigned long m_mainScoreAnimStartTick;
    bool m_mainScoreAnimActive;
    
    // Secondary score slot animations (up to 3 slots for non-current players)
    SecondaryScoreAnimState m_secondaryScoreAnims[3];
    
    // Status text fade animation tracking
    bool m_statustextFadeIn;
    unsigned long m_statusTextFadeStart;
    unsigned long m_statusTextDisplayStart;
    std::string m_statusText[2];
    int m_currentActiveText;
    int m_previousActiveText;
private:
    struct LightTestEffect {
        const char* name;
        void (PBEngine::*step)(unsigned int);
        const PBGeneratedLightAnimation* generated = nullptr;
    };
    struct LightTestChain {
        std::string name;
        std::vector<unsigned int> outputs;
        std::vector<LightTestEffect> effects;
        unsigned int neoBoard = 0;
        bool gpio = false;
        unsigned int choice = 0;
        bool neoPixel = false;
    };
    std::vector<LightTestChain> m_lightTestChains;
    unsigned int m_lightTestSelection = 0;
    unsigned int m_lightTestNamePage = 0;
    const std::vector<LightTestEffect>& pbeLightTestEffects() const;
    void pbeBeginLightTest();
    void pbeBlackoutLightTest();
    void pbeApplyLightTestChoice(LightTestChain& chain);
    bool pbeRenderLightTest(unsigned long currentTick, unsigned long lastTick);
    void pbeLightTestOriginal(unsigned int outputId);
    void pbeLightTestFade(unsigned int outputId);
    void pbeLightTestSweep(unsigned int outputId);
    void pbeLightTestToggle(unsigned int outputId);
    void pbeLightTestSplit(unsigned int outputId);
    void pbeLightTestStrobe(unsigned int outputId);
    void pbeLightTestSnake(unsigned int outputId);

    PBMainState m_mainState;
    bool m_preGamePresetApplied = false;
    bool m_tablePresetInitialized = false;
    std::mt19937 m_gameplayRandomGenerator;
    std::mt19937 m_visualRandomGenerator;

    int pbeRandomInt(int upperExclusive);
    int pbeVisualRandomInt(int upperExclusive);

    // Main Table Variables, etc..
    PBTableState m_tableState; 
    int m_tableSubScreenState;

    // Console variables
    std::vector<std::string> m_consoleQueue;
    unsigned int m_maxConsoleLines;
    unsigned int m_consoleStartLine;  // Current start line for console rendering in BOOTUP state
    
    // Helper function to calculate console rendering parameters
    unsigned int pbeGetMaxConsoleLines(unsigned int startingY);

    // Helper function to convert PBLEDColor enum to RGB values
    void ConvertColorToRGB(PBLEDColor color, uint8_t& red, uint8_t& green, uint8_t& blue);

    // Helper functions to convert state enums to strings for overlay display
    std::string MainStateToString(PBMainState state);
    std::string TableStateToString(PBTableState state);
    std::string TableScreenStateToString(PBTableState tableState, int subScreenState);
    std::string TableModeToString(PBTableMode mode);
    std::string NormalPlayStateToString(PBNormalPlayState state);
    std::string MultiballStateToString(PBMultiballState state);
    std::string InTowerStateToString(PBInTowerState state);

    // Main table Variables, etc..
    bool m_PBTBLStartLoaded; 
    
    // Auto output control
    bool m_autoOutputEnable;
    
    // Load state tracking for Engine screens
    bool m_defaultBackgroundLoaded;
    bool m_bootUpLoaded;
    bool m_startMenuLoaded;
    
    // Load state tracking for Table screens
    bool m_initScreenLoaded;
    bool m_gameStartLoaded;
    bool m_mainScreenLoaded;
    bool m_resetLoaded; 
    bool m_gameEndLoaded;
    bool m_playerEndLoaded;       // Whether PlayerEnd screen resources are loaded
    bool m_playerEndInitialized;  // Whether the PlayerEnd sub-state has been set up
    int  m_playerEndNextPlayer;   // Player index to activate after the countdown
    bool m_inTowerLoaded;         // Whether InTower screen resources are loaded
    bool m_dragonMultiballLoaded; // Whether DragonMultiball resources are loaded

    // Game End mode state tracking
    bool m_gameEndInitialized;                           // Whether high score qualifiers have been determined
    std::vector<GameEndQualifier> m_gameEndQualifiers;   // Players that qualify for high score board (P1-P4 order)
    int m_gameEndCurrentQualifierIdx;                    // Index into m_gameEndQualifiers for current player
    int m_gameEndActiveLetterPos;                        // Active letter position being edited (0-2)

    // Private functions for rendering main state screens
    bool pbeRenderDefaultBackground (unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderBootScreen(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderStartMenu(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderTestMode(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderBenchmark(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderCredits(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderSettings(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderDiagnostics(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderTestSandbox(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderSimpleFlipMode(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderHighScores(unsigned long currentTick, unsigned long lastTick);

    // Generic menu rendering function
    bool pbeRenderGenericMenu(unsigned int cursorSprite, unsigned int fontSprite, unsigned int selectedItem, 
                              int x, int y, int lineSpacing, std::map<unsigned int, std::string>* menuItems,
                              bool useShadow, bool useCursor, unsigned int redShadow, 
                              unsigned int greenShadow, unsigned int blueShadow, unsigned int alphaShadow, unsigned int shadowOffset,
                              unsigned int disabledItemsMask = 0x0);

    // Private functions for loading main state screens
    bool pbeLoadDefaultBackground();
    bool pbeLoadBootUp();
    bool pbeLoadStartMenu();
    bool pbeLoadTestMode();
    bool pbeLoadBenchmark();
    bool pbeLoadCredits();
    bool pbeLoadSettings();
    bool pbeLoadDiagnostics();
    bool pbeLoadTestSandbox();
    bool pbeLoadSimpleFlipMode();
    bool pbeLoadHighScores();
    
    // Reload functions to reset load state
    void pbeEngineReload();  // Reset all engine screen load states
    void pbeTableReload();   // Reset all table screen load states

    // I2C bus scan - called at start of pbeSetupIO()
    void pbeScanI2CBus();

    ///////////////////////////////
    // Specfic Game Table Functions
    // Each mode's load/render/update functions are in src/tablemodes/Pinball_Table_ModeX.cpp
    ///////////////////////////////
    
    // Per-mode state update functions (called from pbeUpdateGameState)
    void pbeUpdateStateInit(stInputMessage inputMessage);     // tablemodes/Pinball_Table_ModeInit.cpp
    void pbeUpdateStateStart(stInputMessage inputMessage);    // tablemodes/Pinball_Table_ModeStart.cpp
    void pbeUpdateStateMain(stInputMessage inputMessage);     // tablemodes/Pinball_Table_ModeMain.cpp
    void pbeUpdateStateReset(stInputMessage inputMessage);    // tablemodes/Pinball_Table_ModeReset.cpp
    void pbeUpdateStateGameEnd(stInputMessage inputMessage);  // tablemodes/Pinball_Table_ModeGameEnd.cpp
    void pbeUpdateStatePlayerEnd(stInputMessage inputMessage); // tablemodes/Pinball_Table_ModePlayerEnd.cpp
    void pbeUpdateStateInTower(stInputMessage inputMessage);  // tablemodes/Pinball_Table_ModeInTower.cpp
    void pbeUpdateStateDragonMultiball(stInputMessage inputMessage);
    
    // Render functions for the pinball game table
    bool pbeRenderInitScreen(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderGameStart(unsigned long currentTick, unsigned long lastTick, PBTBLStartScreenState subScreenState);
    bool pbeRenderMainScreen(unsigned long currentTick, unsigned long lastTick, PBTBLMainScreenState subScreenState);
    void pbeRenderStarBackground();  // Renders the shared star background (loads it on demand)
    bool pbeRenderMainScreenBase(unsigned long currentTick, unsigned long lastTick);  // Always renders: background, scores, status
    bool pbeRenderMainScreenNormal(unsigned long currentTick, unsigned long lastTick); // Normal score/message display
    bool pbeRenderMainScreenExtraBall(unsigned long currentTick, unsigned long lastTick); // Extra ball video display
    bool pbeRenderMainScreenBallSaved(unsigned long currentTick, unsigned long lastTick); // Ball saved message display
    bool pbeRenderMainScreenInnOpen(unsigned long currentTick, unsigned long lastTick);    // "Inn Open!" flash message
    bool pbeRenderMainScreenKeyObtained(unsigned long currentTick, unsigned long lastTick); // "Key Obtained!" flash message
    bool pbeRenderStatus(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderReset(unsigned long currentTick, unsigned long lastTick);
    bool pbeRenderGameEnd(unsigned long currentTick, unsigned long lastTick, PBTBLGameEndState subScreenState);
    bool pbeRenderPlayerEnd(unsigned long currentTick, unsigned long lastTick, PBTBLPlayerEndState subScreenState);
    bool pbeRenderInTower(unsigned long currentTick, unsigned long lastTick, PBTBLInTowerScreenState subScreenState);
    bool pbeRenderDragonMultiball(unsigned long currentTick, unsigned long lastTick,
                                  PBTBLDragonMultiballScreenState subScreenState);
    void pbeRenderDungeonGrid(float scale, int centerX, int centerY, bool animate, unsigned long currentTick, unsigned long lastTick);
    void pbeInitDungeonGrid(int playerNum, int level);
    void pbeUpdateInTowerD20(unsigned long currentTick);
    bool pbeLoadDragonMultiball();

    // Load functions for the pinball game table
    bool pbeLoadInitScreen(); // Load the init screen for the pinball game
    bool pbeLoadGameStart(); // Load the start screen for the pinball game
    bool pbeLoadMainScreen(); // Load the main screen for the pinball game
    bool pbeLoadReset(); // Load the reset screen
    bool pbeLoadGameEnd(); // Load the game end screen
    bool pbeLoadPlayerEnd(); // Load the player end screen
    bool pbeLoadInTower(); // Load the InTower screen
    
    // Table initialization
    bool pbeTableInit(); // Initialize table devices and state

    // Player management functions
    bool pbeTryAddPlayer(); // Try to add a new player, returns true if successful
    void pbeActivatePlayer(unsigned int playerIdx); // Reset visual state and prepare hardware for a player's turn
    unsigned long getCurrentPlayerScore(); // Get current player's score
    bool isCurrentPlayerEnabled(); // Get current player's enabled state
    PBTableState& getPlayerGameState(); // Get current player's game state
    PBTBLMainScreenState& getPlayerScreenState(); // Get current player's main screen substate
    void addPlayerScore(unsigned long points); // Add score to current player
    
    // Helper functions
    std::string formatScoreWithCommas(unsigned long score); // Format score with thousand separators
    void pbeRenderPlayerScores(unsigned long currentTick, unsigned long lastTick, bool renderMainScore = true); // Render all player scores
    void pbeRenderStatusText(unsigned long currentTick, unsigned long lastTick); // Render status text with fade effects
    void pbeSetStatusText(int index, const std::string& text); // Set status text by index (0 or 1)
    
    // NeoPixel step functions for color transitions
    void neoPixelGradualFade(uint8_t startR, uint8_t startG, uint8_t startB,
                             uint8_t endR, uint8_t endG, uint8_t endB,
                             unsigned int neoPixelId, unsigned int stepTimeMS,
                             unsigned int totalDurationMS, bool restart, bool loop = false);
    
    void neoPixelSweepFromEnds(uint8_t startR, uint8_t startG, uint8_t startB,
                               uint8_t endR, uint8_t endG, uint8_t endB,
                               unsigned int neoPixelId, unsigned int stepTimeMS,
                               unsigned int totalDurationMS, bool restart, bool loop = false);
    
    void neoPixelToggle(uint8_t color1R, uint8_t color1G, uint8_t color1B,
                        uint8_t color2R, uint8_t color2G, uint8_t color2B,
                        uint8_t color3R, uint8_t color3G, uint8_t color3B,
                        uint8_t color4R, uint8_t color4G, uint8_t color4B,
                        uint8_t colorMask,
                        unsigned int neoPixelId, unsigned int stepTimeMS,
                        unsigned int totalDurationMS, bool loop = false);
    
    void neoPixelSplitToggle(uint8_t startR, uint8_t startG, uint8_t startB,
                             uint8_t endR, uint8_t endG, uint8_t endB,
                             unsigned int neoPixelId, unsigned int stepTimeMS,
                             unsigned int totalDurationMS, bool loop = false);
    
    void neoPixelStrobe(uint8_t colorR, uint8_t colorG, uint8_t colorB,
                        unsigned int neoPixelId, unsigned int timeOffMS,
                        unsigned int timeOverallMS = 0, bool loop = true,
                        bool resetState = false);
    
    void neoPixelSnake(uint8_t baseR, uint8_t baseG, uint8_t baseB,
                       uint8_t snakeR, uint8_t snakeG, uint8_t snakeB,
                       unsigned int snakeLength, bool wrapMode,
                       unsigned int neoPixelId, unsigned int stepTimeMS);

    // Texture release functions
    void pbeReleaseMenuTextures();

    // Main Table functions - these will need to be modified per table
    
    // Device management - vector of all registered devices
    std::vector<PBDevice*> m_devices;
    
    // ========================================================================
    // MODE SYSTEM PRIVATE MEMBERS
    // ========================================================================
    
    // Centralized screen manager
    std::vector<ScreenRequest> m_screenQueue;
    PBTableState m_currentDisplayedTableState;
    int m_currentDisplayedSubScreen;
    unsigned long m_currentScreenStartTick;
};

// Global variable declaration
extern PBEngine g_PBEngine;

#endif // Pinball_Engine_h
