// Copyright (c) 2025 Jeffrey D. Bock, unless otherwise noted. Licensed under a Creative Commons Attribution-NonCommercial 4.0 International License.
// The license can be found here: <https://creativecommons.org/licenses/by-nc/4.0/>.
// Additional details can also be found in the license file in the root of the project.

#include "Pinball_Engine.h"
#include "Pinball.h"
#include "PBSequences.h"
#include "PBLightConfigValidation.h"
#include "light_animations_generated.h"
#include "PBDevice.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <set>
#ifdef ENABLE_PINBALL_HARDWARE
#include <unistd.h>  // for close() used by pbeScanI2CBus probe fds
#endif

// Define NeoPixel global arrays (declared as extern in Pinball_Engine.h)
stNeoPixelNode* g_NeoPixelNodeArray[2];
stNeoPixelNode g_NeoPixelNodes0[g_NeoPixelSize[0]];
stNeoPixelNode g_NeoPixelNodes1[g_NeoPixelSize[1]];

// Define NeoPixel SPI buffer arrays (declared as extern in Pinball_Engine.h)
unsigned char* g_NeoPixelSPIBufferArray[2];
unsigned char g_NeoPixelSPIBuffer0[g_NeoPixelSPIBufferSize[0]];
unsigned char g_NeoPixelSPIBuffer1[g_NeoPixelSPIBufferSize[1]];

// Class functions for PBEngine
 PBEngine::PBEngine()
         : m_gameplayRandomGenerator(std::random_device{}()),
             m_visualRandomGenerator(std::random_device{}()) {

    m_mainState = PB_BOOTUP;

    m_BootUpConsoleId = NOSPRITE; 
    m_BootUpStarsId = NOSPRITE;
    m_BootUpStarsId2 = NOSPRITE;
    m_BootUpStarsId3 = NOSPRITE;
    m_BootUpStarsId4 = NOSPRITE;
    m_BootUpTitleBarId = NOSPRITE;

    m_defaultFontSpriteId = NOSPRITE;

    m_StartMenuFontId = NOSPRITE;
    m_StartMenuSwordId = NOSPRITE;

    // This size is dependent on the font size and the size of the screen
    m_maxConsoleLines = 256;
    m_consoleTextHeight = 0;
    m_consoleStartLine = 0;

    // Start Menu variables
    m_CurrentMenuItem = 0;
    m_RestartMenu = true;
    m_GameStarted = false;

    // Setting Menu variables - at some points these should saved to a file and loaded from a file
    m_CurrentSettingsItem = 0;
    m_RestartSettings = true;

    // Diagnostics Menu variables
    m_CurrentDiagnosticsItem = 0;
    m_EnableOverlay = false;
    m_RestartDiagnostics = true;
    m_ShowFPS = false;
    m_RenderFPS = 0;

    // Credits screen variables
    m_CreditsScrollY = 480;
    m_TicksPerPixel = 30;
    m_RestartCredits = true;

    // Benchmark variables
    m_TicksPerScene = 10000; m_BenchmarkStartTick = 0;  m_CountDownTicks = 4000; m_BenchmarkDone = false;
    m_RestartBenchmark = true;
    m_bench3DModelId = 0;
    for (int i = 0; i < 4; i++) m_bench3DDiceInstance[i] = 0;
    m_bench3DDiceLoaded = false;

    // Test Sandbox variables
    m_RestartTestSandbox = true;
    m_sandboxVideoPlayer = nullptr;
    m_sandboxVideoSpriteId = NOSPRITE;
    m_sandboxVideoLoaded = false;
    m_videoFadeStartTick = 0;
    m_videoFadingIn = false;
    m_videoFadingOut = false;
    m_videoFadeDurationSec = 2.0f;
    m_simpleFlipEjector = nullptr;
    
    // Initialize 3D sandbox variables
    m_sandboxD20ModelId = 0;
    m_sandboxDiceLoaded = false;
    m_sandboxDiceInstance[0] = 0;
    m_sandboxDiceInstance[1] = 0;
    m_sandboxDiceInstance[2] = 0;
    m_sandboxDiceInstance[3] = 0;

    // Initialize tile-mapped sprite sandbox variables
    m_sandboxTileSpriteId = NOSPRITE;
    m_sandboxTileAnimId = NOSPRITE;
    m_sandboxTileStartId = NOSPRITE;
    m_sandboxTileEndId = NOSPRITE;
    m_sandboxTileLoaded = false;

    // Initialize crystalwing 3D animation test
    m_sandboxWingModelId = 0;
    m_sandboxWingInstance = 0;
    m_sandboxWingLoaded = false;
    m_sandboxWingTestState = 0;
    m_sandboxWingRotY = 0.0f;
    
    // Simple Flip Mode variables
    m_RestartSimpleFlipMode = true;
    m_OverlayWasOnBeforeSimpleFlip = false;

    // Prototype gameplay variables
    m_hopperDevice     = nullptr;
    m_leftInlaneLEDOn  = false;
    m_rightInlaneLEDOn = false;
    m_mainNeoPixelMode = 0;
    m_innLaneLEDOn[0]   = m_innLaneLEDOn[1]   = m_innLaneLEDOn[2]   = false;
    m_keyTargetLEDOn[0] = m_keyTargetLEDOn[1] = m_keyTargetLEDOn[2] = false;

    // High Scores screen variables
    m_RestartHighScores = true;

    // Test Mode variables
    m_TestMode = PB_TESTINPUT;
    m_LFON = false; m_RFON=false; m_LAON =false; m_RAON = false; 
    m_CurrentOutputItem = 0;
    m_RestartTestMode = true;

    m_PassSelfTest = true;
    m_RestartBootUp = true;

    // I2C scan results - initialized to zero; populated by pbeScanI2CBus() during pbeSetupIO()
    m_numIOChips    = 0;
    m_numLEDChips   = 0;
    m_numAmpDevices = 0;
    for (int i = 0; i < MAX_IO_CHIPS;  i++) m_IOChipAddresses[i]  = 0;
    for (int i = 0; i < MAX_LED_CHIPS; i++) m_LEDChipAddresses[i] = 0;
    m_ampAddress        = 0;
    m_scanIOConsoleLine  = "";
    m_scanLEDConsoleLine = "";
    m_scanAmpConsoleLine = "";

    /////////////////////
    // Table variables
    /////////////////////
    m_tableState = PBTableState::PBTBL_INIT; 
    m_tableSubScreenState = static_cast<int>(PBTBLStartScreenState::START_START);

    // Tables start screen variables
    m_PBTBLStartDoorId=0; m_PBTBLFlame1Id=0; m_PBTBLFlame2Id=0; m_PBTBLFlame3Id=0;
    m_PBTBLMainScreenBGId=0;
    m_PBTBLResetSpriteId=0;
    m_TowerClimbId=0;
    m_inTowerD20ModelId = 0;
    m_inTowerD20InstanceId = 0;
    m_inTowerD20Loaded = false;
    m_inTowerD20Spinning = false;
    m_inTowerD20SpinStartTick = 0;
    m_inTowerD20SpinBaseRotX = 0.0f;
    m_inTowerD20SpinBaseRotY = 0.0f;
    m_inTowerD20SpinBaseRotZ = 0.0f;
    m_inTowerD20RotX = 0.0f;
    m_inTowerD20RotY = 0.0f;
    m_inTowerD20RotZ = 0.0f;
    m_inTowerD20Value = 1;
    m_inTowerD20RollState = 0;
    m_inTowerD20StopTick = 0;
    m_inTowerCriticalFailure = false;
    m_inTowerCriticalSuccess = false;
    m_inTowerDungeonPhase = 0;
    m_inTowerShrinkAnimStartTick = 0;
    m_inTowerDoorJustOpened = false;
    m_inTowerOpenedRow = -1;
    m_inTowerOpenedCol = -1;
    m_inTowerAvatarRoomProgress = 0.0f;
    m_inTowerChallengeDoorOverrideActive = false;
    m_inTowerChallengeDoorOverrideRow = -1;
    m_inTowerChallengeDoorOverrideCol = -1;
    m_inTowerAvatarId = NOSPRITE;
    m_inTowerKnightPortraitId = NOSPRITE;
    m_inTowerPriestPortraitId = NOSPRITE;
    m_inTowerRangerPortraitId = NOSPRITE;
    m_inTowerChampionBorderId = NOSPRITE;
    m_inTowerAvatarOpenTick = 0;
    m_inTowerEnemyBaseId = NOSPRITE;
    for (int i = 0; i < 20; i++) m_inTowerEnemyInstanceIds[i] = NOSPRITE;
    m_inTowerEnemyLoaded = false;
    m_inTowerEnemiesActive = false;
    m_inTowerEnemiesNeedSpawn = false;
    m_inTowerEnemyCount = 0;
    m_inTowerEnemyRemaining = 0;
    m_inTowerRollEnemyCount = 0;
    m_inTowerEnemyAnimTick = 0;
    for (int i = 0; i < 20; i++) m_inTowerEnemyDeathTick[i] = 0;
    m_inTowerFlowState = InTowerFlowState::TOWER_INIT;
    m_inTowerFlowStateStartTick = 0;
    m_inTowerSelectedDoor = -1;
    m_inTowerChallengeMode = false;
    m_inTowerResolutionApplied = false;
    m_inTowerResolutionStep = 0;
    m_inTowerResolutionStepStartTick = 0;
    m_inTowerPendingDamage = 0;
    m_inTowerHitPointFlashTick = 0;
    m_inTowerVideoPlayer = nullptr;
    m_inTowerVideoSpriteId = NOSPRITE;
    m_inTowerVideoLoaded = false;
    m_inTowerVideoSkipRequested = false;
    m_dragonMultiballResult = 0;
    m_dragonMultiballResultTick = 0;
    m_RestartTable = true;
    
    // Extra ball video variables
    m_extraBallVideoPlayer = nullptr;
    m_extraBallVideoSpriteId = NOSPRITE;
    m_extraBallVideoLoaded = false;
    
    // Reset state initialization
    m_ResetButtonPressed = false;
    m_StateBeforeReset = PBTableState::PBTBL_START;
    m_ScreenBeforeResetState = PBTableState::PBTBL_END;
    m_ScreenBeforeResetSubState = -1;
    m_hasScreenBeforeReset = false;
    
    // Multi-player game state initialization
    m_currentPlayer = 0;
    for (int i = 0; i < 4; i++) {
        m_playerStates[i].reset(3); // Will be updated from save data when game starts
    }
    
    // Main score animation initialization
    m_mainScoreAnimStartTick = 0;
    m_mainScoreAnimActive = false;
    
    // Secondary score slot animation initialization
    for (int i = 0; i < 3; i++) {
        m_secondaryScoreAnims[i].reset();
    }
    
    // Status text animation initialization
    m_statustextFadeIn = true;
    m_statusTextFadeStart = 0;
    m_statusTextDisplayStart = 0;
    m_statusText[0] = "Welcome to Dragons of Destiny Pinball";
    m_statusText[1] = "Collect gold with the bumpers, hire heroes at the Inn";
    m_currentActiveText = 0;
    m_previousActiveText = 0;
    
    // NeoPixel sequence map is initialized on-demand when NeoPixel drivers are created
    
    // Initialize watchdog timer (timerId = 0)
    m_watchdogTimer.timerId = WATCHDOGTIMER_ID;
    m_watchdogTimer.durationMS = 0;
    m_watchdogTimer.startTickMS = 0;
    m_watchdogTimer.expireTickMS = 0;
    
    // Initialize load state tracking
    m_defaultBackgroundLoaded = false;
    m_bootUpLoaded = false;
    m_startMenuLoaded = false;
    m_gameStartLoaded = false;
    m_mainScreenLoaded = false;
    m_resetLoaded = false;
    m_gameEndLoaded = false;
    m_playerEndLoaded = false;
    m_inTowerLoaded = false;
    m_dragonMultiballLoaded = false;
    
    // Sword/shield ramp animation state initialization
    m_swordFireAnimActive     = false;
    m_swordFireAnimStartTick  = 0;
    m_shieldShakeAnimActive   = false;
    m_shieldShakeAnimStartTick  = 0;
    m_shieldShakeLastChangeTick = 0;
    m_shieldShakeOffsetX      = 0;
    m_shieldShakeOffsetY      = 0;
    m_shieldDentOffsetX       = 0;
    m_shieldDentOffsetY       = 0;
    m_shieldSlashActive       = false;
    m_shieldSlashStartTick    = 0;
    m_shieldSlashIndex        = 0;
    m_shieldSlashOffsetX      = 0;
    m_shieldSlashOffsetY      = 0;
    
    // Game End mode state initialization
    m_gameEndInitialized = false;
    m_gameEndCurrentQualifierIdx = 0;
    m_gameEndActiveLetterPos = 0;

    // Player End mode state initialization
    m_playerEndInitialized = false;
    m_playerEndNextPlayer  = 0;
    
    // Auto output control - default to disable since the menus launch first
    m_autoOutputEnable = false;
    
    // Screen manager initialization
    m_currentDisplayedTableState = PBTableState::PBTBL_END;
    m_currentDisplayedSubScreen = -1;
    m_currentScreenStartTick = 0;
 }

int PBEngine::pbeRandomInt(int upperExclusive) {
    if (upperExclusive <= 0) return 0;
    return std::uniform_int_distribution<int>(0, upperExclusive - 1)(m_gameplayRandomGenerator);
}

int PBEngine::pbeVisualRandomInt(int upperExclusive) {
    if (upperExclusive <= 0) return 0;
    return std::uniform_int_distribution<int>(0, upperExclusive - 1)(m_visualRandomGenerator);
}

 PBEngine::~PBEngine(){

    // Clean up video player
    if (m_sandboxVideoPlayer) {
        delete m_sandboxVideoPlayer;
        m_sandboxVideoPlayer = nullptr;
    }
    
    // Clean up extra ball video player
    if (m_extraBallVideoPlayer) {
        delete m_extraBallVideoPlayer;
        m_extraBallVideoPlayer = nullptr;
    }

    if (m_inTowerVideoPlayer) {
        delete m_inTowerVideoPlayer;
        m_inTowerVideoPlayer = nullptr;
    }
    
    // Clean up all registered devices
    pbeClearDevices();

}

bool PBEngine::pbeLoadSaveFile(bool loadDefaults, bool resetScores){
    
    // Try and load the save file - if it exists, load it, place it in the stSaveFileData structure and return true
    // otherwise load the defaults if not present, or if loadDefaults is true

    bool failed = false;
    bool osMismatch = false;

    // Determine this build's platform identifier
    #if defined(EXE_MODE_WINDOWS)
    constexpr uint8_t currentPlatform = SAVEPLATFORM_WINDOWS;
    #elif defined(EXE_MODE_RASPI)
    constexpr uint8_t currentPlatform = SAVEPLATFORM_RASPI;
    #else
    constexpr uint8_t currentPlatform = SAVEPLATFORM_DEBIAN;
    #endif

    std::ifstream saveFile(SAVEFILENAME, std::ios::binary);
    if (saveFile.is_open() && saveFile.good()) {
        // Validate file size before reading to guard against struct layout changes
        saveFile.seekg(0, std::ios::end);
        std::streampos fileSize = saveFile.tellg();
        saveFile.seekg(0, std::ios::beg);

        if (fileSize != static_cast<std::streampos>(sizeof(stSaveFileData))) {
            failed = true;
            pbeSendConsole("RasPin: WARNING: Save file size mismatch - file will be recreated");
        } else {
            saveFile.read(reinterpret_cast<char*>(&m_saveFileData), sizeof(stSaveFileData));
            if (!saveFile.good()) {
                failed = true;
            } else {
                // Check platform - detects Windows/Debian/RasPi cross-load
                if (m_saveFileData.osPlatform != currentPlatform) {
                    osMismatch = true;
                    failed = true;
                }
            }
        }
        saveFile.close();
        
        // If platform mismatch or failure detected, delete the file and reinitialize the structure
        if (osMismatch || failed) {
            if (osMismatch) {
                std::remove(SAVEFILENAME);
                pbeSendConsole("RasPin: WARNING: Save file created on different platform - file deleted and will be recreated");
            }
            m_saveFileData = stSaveFileData();
        }
    } else {
        failed = true;
    }
        
    if ((loadDefaults) || failed){
        // Set default values for the saveData structure
        m_saveFileData.osPlatform = currentPlatform;
        m_saveFileData.mainVolume = MAINVOLUME_DEFAULT;
        m_saveFileData.musicVolume = MUSICVOLUME_DEFAULT;
        m_saveFileData.ballsPerGame = BALLSPERGAME_DEFAULT;
        m_saveFileData.difficulty = PB_NORMAL;
    }

    // Set the stHighScoreData array scores to zero and name to "JEF"
    if ((resetScores) || failed) resetHighScores();
    
    // If we had to recreate the structure, save it immediately to create a valid file
    if (failed) {
        pbeSaveFile();
        pbeSendConsole("RasPin: Save file recreated with default values");
    }
    
    return (!failed);
}

void PBEngine::resetHighScores(){
    // Reset the high scores to zero and initials to "JEF"
    for (int i = 0; i < NUM_HIGHSCORES; i++) {
        m_saveFileData.highScores[i].highScore = 0;
        strncpy(m_saveFileData.highScores[i].playerInitials, "JEF", 3);
        m_saveFileData.highScores[i].playerInitials[3] = '\0';
        m_saveFileData.highScores[i].dungeonLevel = 0;
        m_saveFileData.highScores[i].dungeonFloor = 0;
    }
}

bool PBEngine::pbeSaveFile(){
    
    // Save the current settings and high scores to the save file, overwriting any previous data
    std::ofstream saveFile(SAVEFILENAME, std::ios::binary);
    if (!saveFile) {
        pbeSendConsole("ERROR: Failed to open save file for writing");
        return (false); // Failed to open the file for writing
    }

    saveFile.write(reinterpret_cast<const char*>(&m_saveFileData), sizeof(stSaveFileData));
    saveFile.close();

    return (true);
}

// Console functions - basically put strings into the queue
void PBEngine::pbeSendConsole(std::string output, bool debug){

#ifndef PB_ENABLE_DEBUG_CONSOLE
    if (debug) return;
#endif

    m_consoleQueue.push_back(output);

    // If we have too many lines, remove the oldest
    if (m_consoleQueue.size() > m_maxConsoleLines) m_consoleQueue.erase(m_consoleQueue.begin());

#ifdef PB_CONSOLE_LOG_TO_FILE
    static std::ofstream s_consoleLogFile;
    if (!s_consoleLogFile.is_open())
        s_consoleLogFile.open("console.txt", std::ios::out | std::ios::trunc);
    if (s_consoleLogFile.is_open()) {
        s_consoleLogFile << output << "\n";
        s_consoleLogFile.flush();
    }
#endif
}

void PBEngine::pbeClearConsole(){
    while (!m_consoleQueue.empty()) m_consoleQueue.pop_back();
}

// Helper function to calculate max console lines that fit on screen from a starting Y position
unsigned int PBEngine::pbeGetMaxConsoleLines(unsigned int startingY) {
    // Guard against uninitialized text height - if 0, font isn't loaded yet
    if (m_consoleTextHeight == 0) return 0;
    
    // Line height is text height plus 1 pixel spacing
    unsigned int lineHeight = m_consoleTextHeight + 1;
    
    unsigned int availableHeight = PB_SCREENHEIGHT - startingY;
    return availableHeight / lineHeight;
}

void PBEngine::pbeRenderConsole(unsigned int startingX, unsigned int startingY, unsigned int startLine){
    
     // Starting position for rendering
     unsigned int x = startingX;
     unsigned int y = startingY;
 
     // Calculate how many lines can fit on the screen
     unsigned int lineHeight = m_consoleTextHeight + 1;
     unsigned int maxLinesOnScreen = pbeGetMaxConsoleLines(startingY);
     
     // Get the total number of console lines
     unsigned int totalLines = (unsigned int)m_consoleQueue.size();
     
     // Determine the actual start line to render from
     unsigned int actualStartLine = 0;
     
     if (totalLines <= maxLinesOnScreen) {
         // If text lines <= lines that fit on screen, render from line 0 regardless of requested start
         actualStartLine = 0;
     } else {
         // Calculate the last possible start line that keeps last line at bottom
         unsigned int maxStartLine = totalLines - maxLinesOnScreen;
         
         // If requested start line would leave empty space at bottom, adjust to maxStartLine
         if (startLine > maxStartLine) {
             actualStartLine = maxStartLine;
         } else {
             actualStartLine = startLine;
         }
     }
 
     // Iterate through the vector starting from actualStartLine and render each string
     unsigned int lineIndex = 0;
     for (unsigned int i = actualStartLine; i < totalLines && lineIndex < maxLinesOnScreen; i++, lineIndex++) {
         gfxRenderString(m_defaultFontSpriteId, m_consoleQueue[i], x, y, 1, GFX_TEXTLEFT);
         y += lineHeight; // Move to the next row
     }
}

// Render the screen based on the main state of the game
// Play Game is final state right now for the menu screens.  If pinball ever exits, then we'd need to change this
bool PBEngine::pbeRenderScreen(unsigned long currentTick, unsigned long lastTick){
    
    switch (m_mainState) {
        case PB_BOOTUP: return pbeRenderBootScreen(currentTick, lastTick); break;
        case PB_STARTMENU: return pbeRenderStartMenu(currentTick, lastTick); break;
        case PB_PLAYGAME: return (true); break;
        case PB_TESTMODE: return pbeRenderTestMode(currentTick, lastTick); break;
        case PB_BENCHMARK: return pbeRenderBenchmark(currentTick, lastTick); break;
        case PB_CREDITS: return pbeRenderCredits(currentTick, lastTick); break;
        case PB_SETTINGS: return pbeRenderSettings(currentTick, lastTick); break;
        case PB_DIAGNOSTICS: return pbeRenderDiagnostics(currentTick, lastTick); break;
        case PB_TESTSANDBOX: return pbeRenderTestSandbox(currentTick, lastTick); break;
        case PB_SIMPLEFLIPMODE: return pbeRenderSimpleFlipMode(currentTick, lastTick); break;
        case PB_HIGHSCORES: return pbeRenderHighScores(currentTick, lastTick); break;
        case PB_LIGHTTEST: return pbeRenderLightTest(currentTick, lastTick); break;
        default:
            pbeSendConsole("ERROR: Unknown main state in pbeRenderScreen");
            return (false);
    }

    return (false);
}

// Load reasources for the boot up screen
bool PBEngine::pbeLoadDefaultBackground(){
    
    if (m_defaultBackgroundLoaded) return (true);

    pbeSendConsole("RasPin: Loading default background resources");

    m_BootUpConsoleId = gfxLoadSprite("Console", "src/user/resources/textures/Console.png", GFX_PNG, GFX_NOMAP, GFX_UPPERLEFT, false, true);
    gfxSetColor(m_BootUpConsoleId, 255, 255, 255, 196);
    gfxSetScaleFactor(m_BootUpConsoleId, 1.05, false);

    m_BootUpStarsId = gfxLoadSprite("Stars", "src/user/resources/textures/stars.png", GFX_PNG, GFX_NOMAP, GFX_CENTER, false, true);
    gfxSetColor(m_BootUpStarsId,  9, 28, 42, 128);
    gfxSetScaleFactor(m_BootUpStarsId, 4.0, false);

    m_BootUpStarsId2 = gfxInstanceSprite(m_BootUpStarsId);
    gfxSetColor(m_BootUpStarsId2, 9, 28, 42, 128);
    gfxSetScaleFactor(m_BootUpStarsId2, 1.5, false);

    m_BootUpStarsId3 = gfxInstanceSprite(m_BootUpStarsId);
    gfxSetColor(m_BootUpStarsId3,  9, 28, 42, 128);
    gfxSetScaleFactor(m_BootUpStarsId3, 0.4, false);
    
    m_BootUpStarsId4 = gfxInstanceSprite(m_BootUpStarsId);
    gfxSetColor(m_BootUpStarsId4,  9, 28, 42, 128);
    gfxSetScaleFactor(m_BootUpStarsId4, 0.1, false); 

    if (m_BootUpConsoleId == NOSPRITE || m_BootUpStarsId == NOSPRITE || m_BootUpStarsId2 == NOSPRITE ||  
        m_BootUpStarsId3 == NOSPRITE ||  m_BootUpStarsId4 == NOSPRITE ) {
        return (false);
    }

    m_defaultBackgroundLoaded = true;

    return (true);
}

// Load reasources for the boot up screen
bool PBEngine::pbeLoadBootUp(){
    
    if (m_bootUpLoaded) return (true);

    if (!pbeLoadDefaultBackground()) return (false);

    pbeSendConsole("RasPin: Loading boot screen resources");
    
    // Load the bootup screen items
    
    m_BootUpTitleBarId = gfxLoadSprite("Title Bar", "", GFX_NONE, GFX_NOMAP, GFX_UPPERLEFT, false, false);
    gfxSetColor(m_BootUpTitleBarId, 0, 0, 255, 255);
    gfxSetWH(m_BootUpTitleBarId, PB_SCREENWIDTH, 40);

    if (m_BootUpTitleBarId == NOSPRITE) return (false);

    // Start the menu music
    g_PBEngine.m_soundSystem.pbsPlayMusic(SOUNDMENUTHEME);

    m_bootUpLoaded = true;
    return (true);
}

// Render the bootup screen
bool PBEngine::pbeRenderDefaultBackground (unsigned long currentTick, unsigned long lastTick){

    float degreesPerTick = -0.001f, tickDiff = 0.0f;
    float degreesPerTick2 = -0.005f;
    float degreesPerTick3 = -0.025f;
    float degreesPerTick4 = -0.075f;
            
    tickDiff = (float)(currentTick - lastTick);

   // Show the console background - it's a full screen image
   gfxRenderSprite(m_BootUpConsoleId, 0, 0);

   // Show the rotating stars - tunnel-like effect
   gfxSetRotateDegrees(m_BootUpStarsId, (degreesPerTick * (float) tickDiff), true);
   gfxRenderSprite(m_BootUpStarsId, PB_SCREENWIDTH/2 + 42, (PB_SCREENHEIGHT / 2) + 220);

   gfxSetRotateDegrees(m_BootUpStarsId2, (degreesPerTick2 * (float) tickDiff), true);
   gfxRenderSprite(m_BootUpStarsId2, PB_SCREENWIDTH/2 + 42, (PB_SCREENHEIGHT / 2) + 205);

   gfxSetRotateDegrees(m_BootUpStarsId3, (degreesPerTick3 * (float) tickDiff), true);
   gfxRenderSprite(m_BootUpStarsId3, PB_SCREENWIDTH/2 + 42, (PB_SCREENHEIGHT / 2) + 170);

   gfxSetRotateDegrees(m_BootUpStarsId4, (degreesPerTick4 * (float) tickDiff), true);
   gfxRenderSprite(m_BootUpStarsId4, PB_SCREENWIDTH/2 + 42, (PB_SCREENHEIGHT / 2) + 145);

   return (true);
}

// Render the bootup screen
bool PBEngine::pbeRenderBootScreen(unsigned long currentTick, unsigned long lastTick){
        
    if (!pbeLoadBootUp()) {
        pbeSendConsole("ERROR: Failed to load boot screen resources");
        return (false);
    }

    if (m_RestartBootUp) {
        m_RestartBootUp = false;
                
        // Initialize console start line following render rules
        unsigned int maxLinesOnScreen = pbeGetMaxConsoleLines(CONSOLE_START_Y);
        unsigned int totalLines = (unsigned int)m_consoleQueue.size();
        
        if (totalLines <= maxLinesOnScreen) {
            m_consoleStartLine = 0;
        } else {
            m_consoleStartLine = totalLines - maxLinesOnScreen;
        }
    }

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);

    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);
         
    gfxRenderSprite(m_BootUpTitleBarId, 0, 0);
    gfxRenderShadowString(m_defaultFontSpriteId, "RasPin - Copyright 2025-26 Jeff Bock (Right/Left to scroll, Start = Exit)", (PB_SCREENWIDTH / 2), 10, 1, GFX_TEXTCENTER, 0, 0, 0, 255, 2);

    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);   
    pbeRenderConsole(1, CONSOLE_START_Y, m_consoleStartLine);

    return (true);
}

// Function generically renders a menu with a cursor at an x/y location, simplifies the use of creating new menus

bool PBEngine::pbeRenderGenericMenu(unsigned int cursorSprite, unsigned int fontSprite, unsigned int selectedItem, 
                                    int x, int y, int lineSpacing, std::map<unsigned int, std::string>* menuItems,
                                    bool useShadow, bool useCursor, unsigned int redShadow, 
                                    unsigned int greenShadow, unsigned int blueShadow, unsigned int alphaShadow, unsigned int shadowOffset,
                                    unsigned int disabledItemsMask){

    // Check that the cursor sprite and font sprite are valid, and fontSprite is actually a font
    if ((gfxIsSprite(cursorSprite) == false) && (useCursor ==  true)) {
        pbeSendConsole("ERROR: Invalid cursor sprite in pbeRenderGenericMenu");
        return (false);
    }
    if (gfxIsFontSprite(fontSprite) == false) {
        pbeSendConsole("ERROR: Invalid font sprite in pbeRenderGenericMenu");
        return (false);
    }

    unsigned int cursorX = x, cursorY = y;
    unsigned int menuX = x, menuY = y;
    
    // Get the cursor and font scale factors
    float cursorScale = 0; 
    int cursorWidth = 0, cursorHeight  = 0; 
    unsigned int cursorCenterOffset = 0;

    // If using the cursor, get the metrics, if not using, then scale factors will be 0, but they will not be used anywhere
    if (useCursor) {
        cursorScale = gfxGetScaleFactor(cursorSprite);
        cursorHeight = gfxGetBaseHeight(cursorSprite);
        cursorWidth = gfxGetBaseWidth(cursorSprite);    

         // Calculate the scaled width and height of the cursor
        cursorWidth = (int)((float)cursorWidth * cursorScale);
        cursorHeight = (int)((float)cursorHeight * cursorScale);
    }
    
    // Calculate the scaled max height of the font
    float fontScale = gfxGetScaleFactor(fontSprite);
    int fontHeight  = gfxGetTextHeight(fontSprite);
    fontHeight = (int)((float)fontHeight * fontScale);

    cursorCenterOffset = (fontHeight - cursorHeight) / 2;

    // Get the count of items in the menu, then loop through each of the items and render them.  If the item is selected, render the cursor and make use the shadow text
    unsigned int itemIndex = 0;

    for (auto& item : *menuItems) {
        // Get the item text and calculate the width
        std::string itemText = item.second;
        unsigned int itemWidth = gfxStringWidth(fontSprite, itemText, 1);

        // Calculate the x position of the menu item
        menuY = y + (itemIndex * (fontHeight + lineSpacing));

        // Check if this item is disabled (bit is set in the mask)
        bool isDisabled = (disabledItemsMask & (1 << item.first)) != 0;

        // Render the menu item with shadow depending on the selected item
        if (selectedItem == item.first) {
            // If disabled, render in grey even for selected items
            if (isDisabled) {
                gfxSetColor(fontSprite, 128, 128, 128, 255);
            }
            
            if (useShadow && !isDisabled) {
                gfxRenderShadowString(fontSprite, itemText, menuX + cursorWidth + CURSOR_TO_MENU_SPACING, menuY, 1, GFX_TEXTLEFT, redShadow, greenShadow, blueShadow, alphaShadow, shadowOffset);
            } else {
                gfxRenderString(fontSprite, itemText, menuX + cursorWidth + CURSOR_TO_MENU_SPACING, menuY, 1, GFX_TEXTLEFT);
            }

            // Restore original color if it was changed
            if (isDisabled) {
                gfxSetColor(fontSprite, 255, 255, 255, 255);
            }

            if (useCursor) gfxRenderSprite (cursorSprite, cursorX, menuY + cursorCenterOffset);
        } else {
            // If disabled, render in grey (128, 128, 128)
            if (isDisabled) {
                gfxSetColor(fontSprite, 128, 128, 128, 255);
            }
            gfxRenderString(fontSprite, itemText, menuX + cursorWidth + CURSOR_TO_MENU_SPACING, menuY, 1, GFX_TEXTLEFT);
            // Restore original color if it was changed
            if (isDisabled) {
                gfxSetColor(fontSprite, 255, 255, 255, 255);
            }
        }
        itemIndex++;
    }
    
    return (true);
}

// Main Menu Screen Setup

bool PBEngine::pbeLoadStartMenu(){

    if (m_startMenuLoaded) return (true);

    // Load the font for the start menu
    m_StartMenuFontId = gfxLoadSprite("Start Menu Font", MENUFONT, GFX_PNG, GFX_TEXTMAP, GFX_UPPERLEFT, true, true);
    if (m_StartMenuFontId == NOSPRITE) return (false);


    gfxSetColor(m_StartMenuFontId, 255, 255, 255, 255);

    m_StartMenuSwordId = gfxLoadSprite("Start Menu Sword", MENUSWORD, GFX_PNG, GFX_NOMAP, GFX_UPPERLEFT, false, true);
    if (m_StartMenuSwordId == NOSPRITE) return (false);

    gfxSetScaleFactor(m_StartMenuSwordId, 0.35, false);
    gfxSetColor(m_StartMenuSwordId, 200, 200, 200, 200);

    m_startMenuLoaded = true;
    return (true);
}

// Renders the main menu
bool PBEngine::pbeRenderStartMenu(unsigned long currentTick, unsigned long lastTick){

   if (!pbeLoadStartMenu()) {
       pbeSendConsole("ERROR: Failed to load start menu resources");
       return (false); 
   } 

   if (m_RestartMenu) {
        m_CurrentSettingsItem = 0; 
        m_RestartMenu = false;
        gfxSetScaleFactor(m_StartMenuSwordId, 0.9, false);
        gfxSetRotateDegrees(m_StartMenuSwordId, 0.0f, false);
        // Disable auto outputs whenever we enter/return to the main menu
        SetAutoOutputEnable(false);
        // Restart the menu music when returning to main menu
        m_soundSystem.pbsPlayMusic(SOUNDMENUTHEME);
    } 
    
    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);

    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);

    int tempX = PB_SCREENWIDTH / 2;

    gfxSetColor(m_StartMenuFontId, 255 ,165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 2.0, false);
    gfxRenderShadowString(m_StartMenuFontId, MenuTitle, tempX, 15, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);
    gfxSetScaleFactor(m_StartMenuFontId, 1.5, false);

    gfxSetColor(m_StartMenuFontId, 255 ,255, 255, 255);

    // Render the menu items with shadow depending on the selected item
    // If self-test failed, disable "Play Pinball" menu item (index 0)
    unsigned int disabledItemsMask = m_PassSelfTest ? 0x0 : (1 << 0);  // Bit 0 = "Play Pinball"
    pbeRenderGenericMenu(m_StartMenuSwordId, m_StartMenuFontId, m_CurrentMenuItem, 620, 260, 25, &g_mainMenu, true, true, 64, 0, 255, 255, 8, disabledItemsMask);

    // Add insturctions to the bottom of the screen - calculate the x position based on string length
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "L/R flip = move", PB_SCREENWIDTH - 200, PB_SCREENHEIGHT - 50, 1, GFX_TEXTLEFT, 0,0,0,255,2);
    gfxRenderShadowString(m_defaultFontSpriteId, "L/R active = select", PB_SCREENWIDTH - 200, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0,0,0,255,2);

    return (true);
}

// Test Mode Screen
bool PBEngine::pbeLoadTestMode(){
    // Test mode currently only requires the default background and font
    if (!pbeLoadDefaultBackground()) {
        pbeSendConsole("ERROR: Failed to load default background in pbeLoadTestMode");
        return (false);
    }

    return (true);
}

bool PBEngine::pbeRenderTestMode(unsigned long currentTick, unsigned long lastTick){

    if (!pbeLoadTestMode()) {
        pbeSendConsole("ERROR: Failed to load test mode resources");
        return (false); 
    } 

    if (m_RestartTestMode) {
        m_LFON = false; m_RFON=false; m_LAON =false; m_RAON = false;
        m_CurrentOutputItem = 0;
        m_testIOOutputs.clear();
        for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
            if (IsDiagnosticIOOutput(g_outputDef[i]))
                m_testIOOutputs.push_back(i);
        }
        m_TestMode = PB_TESTINPUT;
        m_RestartTestMode = false;
    }

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
    
    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Test Playfield I/O: [LF+RF] Toggle I/O, [LA+RA] Exit", (PB_SCREENWIDTH /2), 4, 1, GFX_TEXTCENTER, 0, 0, 0, 255, 2);

    int limit = 0;
    std::string temp;

    if (m_TestMode == PB_TESTINPUT) limit = NUM_INPUTS;
    else limit = static_cast<int>(m_testIOOutputs.size());

    gfxSetColor(m_defaultFontSpriteId, 255,255, 255, 255);

    if (m_TestMode == PB_TESTINPUT) gfxRenderShadowString(m_defaultFontSpriteId, "INPUTS", 10, 30, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    else gfxRenderShadowString(m_defaultFontSpriteId, "OUTPUTS", 10, 30, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);  
    
    for (int i = 0; i < limit; i++) {
        #ifndef ENABLE_PINBALL_HARDWARE
            if (m_TestMode == PB_TESTINPUT)  temp = g_inputDef[i].inputName + "(" + g_inputDef[i].simMapKey + "): ";
            else temp = g_outputDef[m_testIOOutputs[i]].outputName + ": ";
        #endif
        #ifdef ENABLE_PINBALL_HARDWARE
            if (m_TestMode == PB_TESTINPUT) temp = g_inputDef[i].inputName + ": ";
            else temp = g_outputDef[m_testIOOutputs[i]].outputName + ": ";
        #endif
        
        if ((i == m_CurrentOutputItem) && (m_TestMode == PB_TESTOUTPUT)) gfxSetColor (m_defaultFontSpriteId, 255, 0, 0, 255);
        else gfxSetColor (m_defaultFontSpriteId, 255, 255, 255, 255);

        int itemp =  ((i % 19) * 40);
        gfxRenderString(m_defaultFontSpriteId, temp, 10 + ((i / 24) * 220), 60 + ((i % 24) * 26), 1, GFX_TEXTLEFT);
        
        // Print the state of the input (and highlight in RED) if ON
        if ((m_TestMode == PB_TESTINPUT && g_inputDef[i].lastState == PB_ON) ||
            (m_TestMode == PB_TESTOUTPUT && g_outputDef[m_testIOOutputs[i]].lastState == PB_ON)) {
            gfxSetColor(m_defaultFontSpriteId, 255,0, 0, 255);
            temp = "ON";
        }
        else {
            gfxSetColor(m_defaultFontSpriteId, 255,255, 255, 255);
            temp = "OFF";
        };
        gfxRenderString(m_defaultFontSpriteId, temp, 260 + ((i / 24) * 220), 60 + ((i % 24) * 26), 1, GFX_TEXTLEFT);
    }
    
    return (true);   
}

// Helper functions to convert enums to strings for overlay display

std::string PBEngine::MainStateToString(PBMainState state) {
    switch (state) {
        case PB_BOOTUP: return "BOOTUP";
        case PB_STARTMENU: return "STARTMENU";
        case PB_PLAYGAME: return "PLAYGAME";
        case PB_TESTMODE: return "TESTMODE";
        case PB_BENCHMARK: return "BENCHMARK";
        case PB_CREDITS: return "CREDITS";
        case PB_SETTINGS: return "SETTINGS";
        case PB_DIAGNOSTICS: return "DIAGNOSTICS";
        case PB_TESTSANDBOX: return "TESTSANDBOX";
        case PB_SIMPLEFLIPMODE: return "SIMPLEFLIPMODE";
        case PB_HIGHSCORES: return "HIGHSCORES";
        case PB_LIGHTTEST: return "LIGHTTEST";
        default: return "UNKNOWN";
    }
}

std::string PBEngine::TableStateToString(PBTableState state) {
    switch (state) {
        case PBTableState::PBTBL_INIT: return "INIT";
        case PBTableState::PBTBL_START: return "START";
        case PBTableState::PBTBL_MAIN: return "MAIN";
        case PBTableState::PBTBL_RESET: return "RESET";
        case PBTableState::PBTBL_GAMEEND: return "GAMEEND";
        case PBTableState::PBTBL_PLAYEREND: return "PLAYEREND";
        case PBTableState::PBTBL_INTOWER: return "INTOWER";
        case PBTableState::PBTBL_DRAGONMULTIBALL: return "DRAGONMULTIBALL";
        case PBTableState::PBTBL_END: return "END";
        default: return "UNKNOWN";
    }
}

std::string PBEngine::TableScreenStateToString(PBTableState tableState, int subScreenState) {
    switch (tableState) {
        case PBTableState::PBTBL_INIT:
            return "INIT (No Sub States)";
        case PBTableState::PBTBL_RESET:
            return "RESET (No Sub States)";
        case PBTableState::PBTBL_START: {
            PBTBLStartScreenState startState = static_cast<PBTBLStartScreenState>(subScreenState);
            switch (startState) {
                case PBTBLStartScreenState::START_START: return "START_START";
                case PBTBLStartScreenState::START_INST: return "START_INST";
                case PBTBLStartScreenState::START_SCORES: return "START_SCORES";
                case PBTBLStartScreenState::START_OPENDOOR: return "START_OPENDOOR";
                case PBTBLStartScreenState::START_END: return "START_END";
                default: return "START_UNKNOWN";
            }
        }
        case PBTableState::PBTBL_MAIN: {
            PBTBLMainScreenState mainState = static_cast<PBTBLMainScreenState>(subScreenState);
            switch (mainState) {
                case PBTBLMainScreenState::MAIN_NORMAL: return "MAIN_NORMAL";
                case PBTBLMainScreenState::MAIN_EXTRABALL: return "MAIN_EXTRABALL";
                case PBTBLMainScreenState::MAIN_BALLSAVED: return "MAIN_BALLSAVED";
                case PBTBLMainScreenState::MAIN_INN_OPEN: return "MAIN_INN_OPEN";
                case PBTBLMainScreenState::MAIN_KEY_OBTAINED: return "MAIN_KEY_OBTAINED";
                case PBTBLMainScreenState::MAIN_END: return "MAIN_END";
                default: return "MAIN_UNKNOWN";
            }
        }
        case PBTableState::PBTBL_GAMEEND: {
            PBTBLGameEndState gameEndState = static_cast<PBTBLGameEndState>(subScreenState);
            switch (gameEndState) {
                case PBTBLGameEndState::GAMEEND_INIT: return "GAMEEND_INIT";
                case PBTBLGameEndState::GAMEEND_ENTERINITIALS: return "GAMEEND_ENTERINITIALS";
                case PBTBLGameEndState::GAMEEND_COMPLETE: return "GAMEEND_COMPLETE";
                case PBTBLGameEndState::GAMEEND_END: return "GAMEEND_END";
                default: return "GAMEEND_UNKNOWN";
            }
        }
        case PBTableState::PBTBL_END:
            return "END (No Sub States)";
        case PBTableState::PBTBL_PLAYEREND: {
            PBTBLPlayerEndState playerEndState = static_cast<PBTBLPlayerEndState>(subScreenState);
            switch (playerEndState) {
                case PBTBLPlayerEndState::PLAYEREND_DISPLAY:  return "PLAYEREND_DISPLAY";
                case PBTBLPlayerEndState::PLAYEREND_EJECTING: return "PLAYEREND_EJECTING";
                case PBTBLPlayerEndState::PLAYEREND_END:      return "PLAYEREND_END";
                default: return "PLAYEREND_UNKNOWN";
            }
        }
        case PBTableState::PBTBL_INTOWER: {
            PBTBLInTowerScreenState inTowerScreenState = static_cast<PBTBLInTowerScreenState>(subScreenState);
            switch (inTowerScreenState) {
                case PBTBLInTowerScreenState::INTOWER_SCREEN_ACTIVE: return "INTOWER_ACTIVE";
                case PBTBLInTowerScreenState::INTOWER_SCREEN_END:    return "INTOWER_END";
                default: return "INTOWER_UNKNOWN";
            }
        }
        default:
            return "UNKNOWN";
    }
}

std::string PBEngine::TableModeToString(PBTableMode mode) {
    switch (mode) {
        case PBTableMode::MODE_NORMAL_PLAY: return "NORMAL_PLAY";
        case PBTableMode::MODE_MULTIBALL: return "MULTIBALL";
        case PBTableMode::MODE_INTOWER: return "INTOWER";
        case PBTableMode::MODE_END: return "MODE_END";
        default: return "MODE_UNKNOWN";
    }
}

std::string PBEngine::NormalPlayStateToString(PBNormalPlayState state) {
    switch (state) {
        case PBNormalPlayState::NORMAL_IDLE: return "IDLE";
        case PBNormalPlayState::NORMAL_ACTIVE: return "ACTIVE";
        case PBNormalPlayState::NORMAL_DRAIN: return "DRAIN";
        case PBNormalPlayState::NORMAL_END: return "NORMAL_END";
        default: return "NORMAL_UNKNOWN";
    }
}

std::string PBEngine::MultiballStateToString(PBMultiballState state) {
    switch (state) {
        case PBMultiballState::MULTIBALL_START: return "START";
        case PBMultiballState::MULTIBALL_ACTIVE: return "ACTIVE";
        case PBMultiballState::MULTIBALL_ENDING: return "ENDING";
        case PBMultiballState::MULTIBALL_END: return "MULTIBALL_END";
        default: return "MULTIBALL_UNKNOWN";
    }
}

std::string PBEngine::InTowerStateToString(PBInTowerState state) {
    switch (state) {
        case PBInTowerState::INTOWER_IDLE:     return "IDLE";
        case PBInTowerState::INTOWER_RUNNING:  return "RUNNING";
        case PBInTowerState::INTOWER_COMPLETE: return "COMPLETE";
        default: return "INTOWER_UNKNOWN";
    }
}

// I/O Overlay Rendering - Shows current state of all inputs and outputs

bool PBEngine::pbeRenderOverlay(unsigned long currentTick, unsigned long lastTick){
    
    // Uses the same resources as test mode
    if (!pbeLoadTestMode()) {
        pbeSendConsole("ERROR: Failed to load test mode resources for overlay selection");
        return (false); 
    } 

    // Set up transparent background for overlay
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    
    // STATE DISPLAY Section - Display at top of screen (two lines)
    PBTableState overlayTableState = (m_currentDisplayedTableState != PBTableState::PBTBL_END) ? m_currentDisplayedTableState : m_tableState;
    int overlaySubState = (m_currentDisplayedSubScreen >= 0) ? m_currentDisplayedSubScreen : m_tableSubScreenState;
    
    // Line 1: Main states
    std::string stateDisplay1 = "MainState: " + MainStateToString(m_mainState) + 
                                "  TableState: " + TableStateToString(m_tableState);
    
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 0, 255);  // Yellow for state display
    gfxRenderShadowString(m_defaultFontSpriteId, stateDisplay1, (PB_SCREENWIDTH / 2), 5, 0.4, GFX_TEXTCENTER, 0, 0, 0, 255, 1);
    
    // Line 2: Mode, sub-mode, and screen states
    ModeState& modeState = m_playerStates[m_currentPlayer].modeState;
    std::string subModeStr;
    if (modeState.currentMode == PBTableMode::MODE_NORMAL_PLAY) {
        subModeStr = "NormalPlay: " + NormalPlayStateToString(modeState.normalPlayState);
    } else if (modeState.currentMode == PBTableMode::MODE_MULTIBALL) {
        subModeStr = "Multiball: " + MultiballStateToString(modeState.multiballState);
    } else if (modeState.currentMode == PBTableMode::MODE_INTOWER) {
        subModeStr = "InTower: " + InTowerStateToString(modeState.inTowerState);
    } else {
        subModeStr = "SubMode: N/A";
    }
    
    std::string stateDisplay2 = "TableMode: " + TableModeToString(modeState.currentMode) + 
                                "  " + subModeStr + 
                                "  ScreenState: " + TableScreenStateToString(overlayTableState, overlaySubState);
    
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 0, 255);  // Yellow for state display
    gfxRenderShadowString(m_defaultFontSpriteId, stateDisplay2, (PB_SCREENWIDTH / 2), 26, 0.4, GFX_TEXTCENTER, 0, 0, 0, 255, 1);
    
    // INPUTS Section (moved down to accommodate second state line)
    gfxSetColor(m_defaultFontSpriteId, 0, 255, 255, 255);  // Cyan for inputs header
    #ifndef ENABLE_PINBALL_HARDWARE
    gfxRenderShadowString(m_defaultFontSpriteId, "Inputs (Simulated)", 20, 36, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    #else
    gfxRenderShadowString(m_defaultFontSpriteId, "Inputs", 20, 36, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    #endif
    
    // Render inputs in one column (48 items will fit with 40% scale)
    for (int i = 0; i < NUM_INPUTS; i++) {
        #ifndef ENABLE_PINBALL_HARDWARE
        std::string temp = g_inputDef[i].inputName + " (" + g_inputDef[i].simMapKey + "): ";
        #else
        std::string temp = g_inputDef[i].inputName + ": ";
        #endif
        
        int x = 20;                   // Single column
        int y = 66 + (i * 25);        // Start below header with proper spacing (adjusted for second state line)
        
        // Render input name
        gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, temp, x, y, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        
        // Render state with appropriate color
        std::string stateText;
        switch (g_inputDef[i].lastState) {
            case PB_ON:
                stateText = "ON";
                gfxSetColor(m_defaultFontSpriteId, 0, 255, 0, 255);  // Green for ON
                break;
            case PB_OFF:
                stateText = "OFF";
                gfxSetColor(m_defaultFontSpriteId, 128, 128, 128, 255);  // Gray for OFF
                break;
            default:
                stateText = "UNK";
                gfxSetColor(m_defaultFontSpriteId, 255, 0, 255, 255);  // Magenta for unknown
                break;
        }
        gfxRenderShadowString(m_defaultFontSpriteId, stateText, x + 225, y, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    }
    
    // OUTPUTS Section - Position moved 225 pixels further right total
    int outputStartX = PB_SCREENWIDTH - 305;  // Shifted left 25px to avoid overlap with ON/OFF state
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 0, 255);  // Yellow for outputs header
    gfxRenderShadowString(m_defaultFontSpriteId, "Outputs", outputStartX, 36, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    
    // Render outputs in one column (48 items will fit with 40% scale)
    for (int i = 0; i < NUM_OUTPUTS; i++) {
        std::string temp = g_outputDef[i].outputName + ": ";
        
        int x = outputStartX;         // Single column
        int y = 66 + (i * 25);        // Start below header with proper spacing (adjusted for second state line)
        
        // Render output name
        gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, temp, x, y, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        
        // Render state with appropriate color
        std::string stateText;
        // Check if this is a NeoPixel output
        if (g_outputDef[i].boardType == PB_NEOPIXEL) {
            stateText = "NeoPixel";
            gfxSetColor(m_defaultFontSpriteId, 128, 128, 128, 255);  // Gray for NeoPixel
        } else {
            switch (g_outputDef[i].lastState) {
                case PB_ON:
                    stateText = "ON";
                    gfxSetColor(m_defaultFontSpriteId, 0, 255, 0, 255);  // Green for ON
                    break;
                case PB_OFF:
                    stateText = "OFF";
                    gfxSetColor(m_defaultFontSpriteId, 128, 128, 128, 255);  // Gray for OFF
                    break;
                case PB_BLINK:
                    stateText = "BLNK";
                    gfxSetColor(m_defaultFontSpriteId, 255, 255, 0, 255);  // Yellow for BLINK
                    break;
                case PB_BRIGHTNESS:
                    stateText = "BRGT";
                    gfxSetColor(m_defaultFontSpriteId, 255, 128, 0, 255);  // Orange for BRIGHTNESS
                    break;
                default:
                    stateText = "UNK";
                    gfxSetColor(m_defaultFontSpriteId, 255, 0, 255, 255);  // Magenta for unknown
                    break;
            }
        }
        gfxRenderShadowString(m_defaultFontSpriteId, stateText, x + 225, y, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    }

    // I2C scan result strings - rendered serially on one line, centered as a group at the bottom
    // Each segment may be a different color (yellow = WARNING, white = normal)
    // Only render when scan data is available (strings are populated by pbeScanI2CBus)
    if (!g_PBEngine.m_scanIOConsoleLine.empty()) {
        // Note: spacingPixels=0.4 truncates to 0 as unsigned int; gfxStringWidth already applies scaleFactor
        auto getScanTextColor = [](const std::string& s, uint8_t& r, uint8_t& g, uint8_t& b) {
            if (s.find("WARNING") != std::string::npos) {
                r = 255; g = 255; b = 0;   // yellow for warnings
            } else {
                r = 255; g = 255; b = 255; // white for normal
            }
        };

        const std::string scanSep = "  |  ";
        const int         scanY   = PB_SCREENHEIGHT - 29;

        // Measure total width using spacingPixels=0 to match actual rendering
        int totalScanWidth = gfxStringWidth(m_defaultFontSpriteId, g_PBEngine.m_scanIOConsoleLine,  0) +
                             gfxStringWidth(m_defaultFontSpriteId, scanSep, 0) +
                             gfxStringWidth(m_defaultFontSpriteId, g_PBEngine.m_scanLEDConsoleLine, 0) +
                             gfxStringWidth(m_defaultFontSpriteId, scanSep, 0) +
                             gfxStringWidth(m_defaultFontSpriteId, g_PBEngine.m_scanAmpConsoleLine, 0);
        int scanX = PB_SCREENWIDTH / 2 - totalScanWidth / 2;

        uint8_t scanR, scanG, scanB;

        // IO string
        getScanTextColor(g_PBEngine.m_scanIOConsoleLine, scanR, scanG, scanB);
        gfxSetColor(m_defaultFontSpriteId, scanR, scanG, scanB, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, g_PBEngine.m_scanIOConsoleLine, scanX, scanY, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        scanX += gfxStringWidth(m_defaultFontSpriteId, g_PBEngine.m_scanIOConsoleLine, 0);

        // Separator
        gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, scanSep, scanX, scanY, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        scanX += gfxStringWidth(m_defaultFontSpriteId, scanSep, 0);

        // LED string
        getScanTextColor(g_PBEngine.m_scanLEDConsoleLine, scanR, scanG, scanB);
        gfxSetColor(m_defaultFontSpriteId, scanR, scanG, scanB, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, g_PBEngine.m_scanLEDConsoleLine, scanX, scanY, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        scanX += gfxStringWidth(m_defaultFontSpriteId, g_PBEngine.m_scanLEDConsoleLine, 0);

        // Separator
        gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, scanSep, scanX, scanY, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
        scanX += gfxStringWidth(m_defaultFontSpriteId, scanSep, 0);

        // Amp string
        getScanTextColor(g_PBEngine.m_scanAmpConsoleLine, scanR, scanG, scanB);
        gfxSetColor(m_defaultFontSpriteId, scanR, scanG, scanB, 255);
        gfxRenderShadowString(m_defaultFontSpriteId, g_PBEngine.m_scanAmpConsoleLine, scanX, scanY, 0.4, GFX_TEXTLEFT, 0, 0, 0, 255, 1);
    }

    return (true);   
}

// Settings Menu Screen

bool PBEngine::pbeLoadSettings(){

    if (!pbeLoadStartMenu()) {
        pbeSendConsole("ERROR: Failed to load start menu resources in pbeLoadSettings");
        return (false); 
    }

    return (true);
}

bool PBEngine::pbeRenderSettings(unsigned long currentTick, unsigned long lastTick){

    if (!pbeLoadSettings()) {
        pbeSendConsole("ERROR: Failed to load settings screen resources");
        return (false); 
    } 

    std::map<unsigned int, std::string> tempMenu = g_settingsMenu;

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
 
    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);
 
    gfxSetColor(m_StartMenuFontId, 255 ,165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 2.0, false);
    gfxRenderShadowString(m_StartMenuFontId, MenuSettings, (PB_SCREENWIDTH/2), 15, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);
    gfxSetScaleFactor(m_StartMenuFontId, 1.5, false);
    gfxSetColor(m_StartMenuFontId, 255 ,255, 255, 255);

    gfxSetScaleFactor(m_StartMenuSwordId, 0.9, false);
    gfxSetRotateDegrees(m_StartMenuSwordId, 0.0f, false);

    // Add the extra data to the menu strings before displaying
    tempMenu[0] += std::to_string(m_saveFileData.mainVolume);
    tempMenu[1] += std::to_string(m_saveFileData.musicVolume);
    tempMenu[2] += std::to_string(m_saveFileData.ballsPerGame);
    switch (m_saveFileData.difficulty) {
        case PB_EASY: tempMenu[3] += "Easy"; break;
        case PB_NORMAL: tempMenu[3] += "Normal"; break;
        case PB_HARD: tempMenu[3] += "Hard"; break;
        case PB_EPIC: tempMenu[3] += "Epic"; break;
    }
    
    // Render the menu items with shadow depending on the selected item
    pbeRenderGenericMenu(m_StartMenuSwordId, m_StartMenuFontId, m_CurrentSettingsItem, (PB_SCREENWIDTH/2) - 470, 250, 15, &tempMenu, true, true, 64, 0, 255, 255, 8);

    // Add insturctions how to exit
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Start = exit", PB_SCREENWIDTH - 130, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0,0,0,255,2);
        
     return (true);
}

bool PBEngine::pbeLoadDiagnostics(){
    if (!pbeLoadStartMenu()) {
        pbeSendConsole("ERROR: Failed to load start menu resources in pbeLoadDiagnostics");
        return (false); 
    }

    return (true);
}

bool PBEngine::pbeRenderDiagnostics(unsigned long currentTick, unsigned long lastTick){

    if (!pbeLoadDiagnostics()) {
        pbeSendConsole("ERROR: Failed to load diagnostics screen resources");
        return (false); 
    } 

    std::map<unsigned int, std::string> tempMenu = g_diagnosticsMenu;

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
 
    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);
 
    gfxSetColor(m_StartMenuFontId, 255 ,165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 2.0, false);
    gfxRenderShadowString(m_StartMenuFontId, MenuDiagnostics, (PB_SCREENWIDTH/2), 5, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);
    gfxSetScaleFactor(m_StartMenuFontId, 1.5, false);
    gfxSetColor(m_StartMenuFontId, 255 ,255, 255, 255);

    gfxSetScaleFactor(m_StartMenuSwordId, 0.9, false);
    gfxSetRotateDegrees(m_StartMenuSwordId, 0.0f, false);

    // Add the extra data to the menu strings before displaying
    if (m_EnableOverlay) tempMenu[2] += PB_ON_TEXT;
    else tempMenu[2] += PB_OFF_TEXT;
    
    if (m_ShowFPS) tempMenu[3] += PB_ON_TEXT;
    else tempMenu[3] += PB_OFF_TEXT;
        
    // Render the menu items with shadow depending on the selected item
    pbeRenderGenericMenu(m_StartMenuSwordId, m_StartMenuFontId, m_CurrentDiagnosticsItem, (PB_SCREENWIDTH/2) - 500, 250, 25, &tempMenu, true, true, 64, 0, 255, 255, 8);

    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Start = exit", PB_SCREENWIDTH - 130, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0,0,0,255,2);
        
     return (true);
}

const std::vector<PBEngine::LightTestEffect>& PBEngine::pbeLightTestEffects() const {
    static const std::vector<LightTestEffect> effects = {
        {"Original Step", &PBEngine::pbeLightTestOriginal},
        {"Fade", &PBEngine::pbeLightTestFade},
        {"Sweep", &PBEngine::pbeLightTestSweep},
        {"Toggle", &PBEngine::pbeLightTestToggle},
        {"Split Toggle", &PBEngine::pbeLightTestSplit},
        {"Strobe", &PBEngine::pbeLightTestStrobe},
        {"Snake", &PBEngine::pbeLightTestSnake}
    };
    return effects;
}

void PBEngine::pbeApplyLightPreset(const char* mode) {
    if (!m_lightAnimationsValid || !mode) return;
    std::vector<std::pair<std::string, unsigned int>> chains;
    bool gpioAdded = false;
    bool ledAdded = false;
    std::set<unsigned int> neoBoards;
    for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
        const stOutputDef& output = g_outputDef[i];
        if (output.boardType == PB_RASPI && output.isLight && !gpioAdded) {
            chains.push_back({"GPIO", i});
            gpioAdded = true;
        } else if (output.boardType == PB_LED && output.boardIndex < m_numLEDChips && !ledAdded) {
            chains.push_back({"LED", i});
            ledAdded = true;
        } else if (output.boardType == PB_NEOPIXEL &&
                   m_NeoPixelDriverMap.find(static_cast<int>(output.boardIndex)) != m_NeoPixelDriverMap.end() &&
                   neoBoards.insert(output.boardIndex).second) {
            chains.push_back({"NEO" + std::to_string(output.boardIndex), i});
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (unsigned int i = 0; i < g_LightPresetCount; ++i) {
            const PBGeneratedLightPreset& preset = g_LightPresets[i];
            if (!preset.mode || std::string(preset.mode) != mode || !preset.chain) continue;
            const bool all = std::string(preset.chain) == "ALL";
            if (all != (pass == 0)) continue;
            for (const auto& chain : chains) {
                if (!all && chain.first != preset.chain) continue;
                stOutputOptions options{};
                options.setLightPreset = &preset;
                SendOutputMsg(PB_OMSG_LIGHT_PRESET, chain.second, PB_ON, false, &options);
            }
        }
    }
}

void PBEngine::pbeBeginLightTest() {
    m_lightTestChains.clear();
    m_lightTestSelection = 0;
    m_lightTestNamePage = 0;
    LightTestChain gpio;
    gpio.name = "GPIO LEDs";
    gpio.gpio = true;
    LightTestChain leds;
    leds.name = "LED drivers";
    for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
        const stOutputDef& output = g_outputDef[i];
        if (output.boardType == PB_RASPI && output.isLight) gpio.outputs.push_back(i);
        else if (output.boardType == PB_LED && output.boardIndex < m_numLEDChips)
            leds.outputs.push_back(i);
    }
    if (!gpio.outputs.empty()) m_lightTestChains.push_back(gpio);
    if (!leds.outputs.empty()) m_lightTestChains.push_back(leds);
    std::set<unsigned int> neoBoards;
    for (unsigned int i = 0; i < NUM_OUTPUTS; ++i) {
        const stOutputDef& output = g_outputDef[i];
        if (output.boardType != PB_NEOPIXEL ||
            m_NeoPixelDriverMap.find(static_cast<int>(output.boardIndex)) == m_NeoPixelDriverMap.end() ||
            !neoBoards.insert(output.boardIndex).second)
            continue;
        LightTestChain neo;
        neo.name = "NeoPixel " + std::to_string(output.boardIndex);
        neo.neoPixel = true;
        neo.neoBoard = output.boardIndex;
        neo.outputs.push_back(i);
        neo.effects = pbeLightTestEffects();
        const std::string chainName = "NEO" + std::to_string(output.boardIndex);
        if (m_lightAnimationsValid) {
            for (unsigned int animation = 0; animation < g_LightAnimationCount; ++animation) {
                if (chainName == g_LightAnimations[animation].chain)
                    neo.effects.push_back({g_LightAnimations[animation].name, nullptr,
                                           &g_LightAnimations[animation]});
            }
        }
        m_lightTestChains.push_back(neo);
    }
    pbeBlackoutLightTest();
}

void PBEngine::pbeBlackoutLightTest() {
    if (m_LEDSequenceInfo.sequenceEnabled)
        SendSeqMsg(nullptr, nullptr, PB_NOLOOP, PB_OFF);
    for (LightTestChain& chain : m_lightTestChains) {
        chain.choice = 0;
        if (chain.neoPixel) {
            SendOutputMsg(PB_OMSG_NEOPIXEL_SEQUENCE, chain.outputs[0], PB_OFF, false);
            SendNeoPixelAllMsg(chain.outputs[0], 0, 0, 0);
        } else {
            if (!chain.outputs.empty())
                SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, chain.outputs[0], PB_OFF, false);
            for (unsigned int id : chain.outputs) {
                m_outputPulseMap.erase(id);
                SendOutputMsg(g_outputDef[id].outputMsg, id, PB_OFF, false);
            }
        }
    }
}

void PBEngine::pbeApplyLightTestChoice(LightTestChain& chain) {
    if (chain.neoPixel) {
        static const uint8_t colors[][3] = {
            {0, 0, 0}, {255, 255, 255}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}
        };
        SendOutputMsg(PB_OMSG_NEOPIXEL_SEQUENCE, chain.outputs[0], PB_OFF, false);
        const unsigned int color = chain.choice < 5 ? chain.choice : 0;
        SendNeoPixelAllMsg(chain.outputs[0], colors[color][0], colors[color][1], colors[color][2]);
        if (chain.choice >= 5 && chain.effects[chain.choice - 5].generated) {
            stOutputOptions options{};
            options.setLightAnimation = chain.effects[chain.choice - 5].generated;
            SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, chain.outputs[0], PB_ON, false, &options);
        }
    } else {
        if (!chain.outputs.empty())
            SendOutputMsg(PB_OMSG_LIGHT_ANIMATION, chain.outputs[0], PB_OFF, false);
        for (std::size_t i = 0; i < chain.outputs.size(); ++i) {
            const unsigned int id = chain.outputs[i];
            const bool on = chain.choice == 1 || (chain.choice >= 2 && chain.choice - 2 == i);
            SendOutputMsg(g_outputDef[id].outputMsg, id, on ? PB_ON : PB_OFF, false);
        }
    }
}

bool PBEngine::pbeRenderLightTest(unsigned long currentTick, unsigned long lastTick) {
    if (!pbeLoadDefaultBackground()) return false;
    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
    pbeRenderDefaultBackground(currentTick, lastTick);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderString(m_defaultFontSpriteId,
        "Light Test: Flippers select, Activate changes, Reset pages, Start exits",
        10, 5, 1, GFX_TEXTLEFT);
    static const char* colors[] = {"Black", "White", "Red", "Green", "Blue"};
    for (std::size_t i = 0; i < m_lightTestChains.size(); ++i) {
        LightTestChain& chain = m_lightTestChains[i];
        std::string choice;
        if (chain.neoPixel) {
            if (chain.choice < 5) choice = colors[chain.choice];
            else {
                const LightTestEffect& effect = chain.effects[chain.choice - 5];
                choice = effect.name;
                if (effect.step) (this->*effect.step)(chain.outputs[0]);
            }
        } else if (chain.choice == 0) choice = "All OFF";
        else if (chain.choice == 1) choice = "All ON";
        else choice = "ID " + std::to_string(chain.choice - 2) + " - " +
                      g_outputDef[chain.outputs[chain.choice - 2]].outputName;
        gfxSetColor(m_defaultFontSpriteId, i == m_lightTestSelection ? 255 : 200,
                    i == m_lightTestSelection ? 165 : 200,
                    i == m_lightTestSelection ? 0 : 200, 255);
        gfxRenderString(m_defaultFontSpriteId, chain.name + ": " + choice,
                        20, 45 + static_cast<int>(i) * 32, 1, GFX_TEXTLEFT);
    }
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    const int detailsY = 65 + static_cast<int>(m_lightTestChains.size()) * 32;
    gfxRenderString(m_defaultFontSpriteId,
        "Enabled chains: " + std::to_string(m_lightTestChains.size()),
        20, detailsY, 1, GFX_TEXTLEFT);
    if (m_lightTestChains.empty()) return true;
    const LightTestChain& selected = m_lightTestChains[m_lightTestSelection];
    const unsigned int count = selected.neoPixel ? g_NeoPixelSize[selected.neoBoard] :
                               static_cast<unsigned int>(selected.outputs.size());
    gfxRenderString(m_defaultFontSpriteId, selected.name + " length: " + std::to_string(count),
                    20, detailsY + 28, 1, GFX_TEXTLEFT);
    bool unnamed = selected.neoPixel;
    if (selected.neoPixel) {
        for (unsigned int i = 0; i < count; ++i) {
            const PBNeoPixelDefinition& def = g_NeoPixelDefinitions[selected.neoBoard][i];
            if (!def.defaultId || !def.defaultName) unnamed = false;
        }
    }
    if (unnamed) {
        gfxRenderString(m_defaultFontSpriteId, "IDs: 0.." + std::to_string(count - 1),
                        20, detailsY + 56, 1, GFX_TEXTLEFT);
    } else {
        const unsigned int start = m_lightTestNamePage * 12;
        for (unsigned int i = start; i < count && i < start + 12; ++i) {
            std::string name = selected.neoPixel ?
                std::string(g_NeoPixelDefinitions[selected.neoBoard][i].id) + " - " +
                    g_NeoPixelDefinitions[selected.neoBoard][i].name :
                g_outputDef[selected.outputs[i]].outputName;
            gfxRenderString(m_defaultFontSpriteId, std::to_string(i) + ": " + name,
                            20, detailsY + 56 + static_cast<int>(i - start) * 25, 1, GFX_TEXTLEFT);
        }
    }
    return true;
}

void PBEngine::pbeLightTestFade(unsigned int id) {
    neoPixelGradualFade(255, 0, 0, 0, 0, 255, id, 100, 3000, false, true);
}
void PBEngine::pbeLightTestSweep(unsigned int id) {
    neoPixelSweepFromEnds(0, 255, 0, 128, 0, 128, id, 100, 4000, false, true);
}
void PBEngine::pbeLightTestToggle(unsigned int id) {
    neoPixelToggle(0, 255, 255, 255, 255, 0, 0, 255, 0, 255, 0, 0, 0x0f, id, 200, 0, true);
}
void PBEngine::pbeLightTestSplit(unsigned int id) {
    neoPixelSplitToggle(128, 0, 128, 255, 165, 0, id, 400, 0, true);
}
void PBEngine::pbeLightTestStrobe(unsigned int id) {
    neoPixelStrobe(255, 255, 255, id, 2000, 20000, true);
}
void PBEngine::pbeLightTestSnake(unsigned int id) {
    neoPixelSnake(0, 0, 64, 255, 0, 0, 10, true, id, 100);
}

// Test Sandbox Screen

bool PBEngine::pbeLoadTestSandbox(){
    if (!pbeLoadStartMenu()) {
        pbeSendConsole("ERROR: Failed to load start menu resources in pbeLoadTestSandbox");
        return (false);
    }
    
    // Create and register sandbox ejector device if not already created
    if (!m_simpleFlipEjector) {
        m_simpleFlipEjector = new pbdHopperEjector(this, IDI_BALLREADY, IDO_EJECT, IDI_BALLDELIVERED);
        pbeAddDevice(m_simpleFlipEjector);
    }
    
    // Initialize video player if not already created
    if (!m_sandboxVideoPlayer) {
        m_sandboxVideoPlayer = new PBVideoPlayer(this, &m_soundSystem);
        
        // Load the video with 720p dimensions (1280x720)
        // Center it horizontally and position below the text
        // With 75% scale: 1280 * 0.75 = 960 width, 720 * 0.75 = 540 height
        int scaledWidth = (int)(1280 * 0.75f);
        int scaledHeight = (int)(720 * 0.75f);
        
        // Center horizontally and position below text (text ends around y=250)
        int videoX = (PB_SCREENWIDTH - scaledWidth) / 2;
        int videoY = 480;  // Below the button descriptions (pushed down 200px)
        
        m_sandboxVideoSpriteId = m_sandboxVideoPlayer->pbvpLoadVideo(
            "src/user/resources/videos/darktown_sound_h264.mp4",
            videoX,
            videoY,
            false  // Don't keep resident
        );
        
        if (m_sandboxVideoSpriteId != NOSPRITE) {
            // Scale the video sprite to 75%
            m_sandboxVideoPlayer->pbvpSetScaleFactor(0.75f);
            
            // Start with alpha at 0 for fade in
            gfxSetTextureAlpha(m_sandboxVideoSpriteId, 0.0f);
            
            m_sandboxVideoLoaded = true;
        } else {
            m_sandboxVideoLoaded = false;
        }
    }
    
    
    // Load 3D D20 dice model and create instances for the sandbox test
    if (!m_sandboxDiceLoaded) {
        m_sandboxD20ModelId = pb3dLoadModel("src/user/resources/3d/diceset.glb");
        
        if (m_sandboxD20ModelId != 0) {
            // Create 4 instances
            for (int i = 0; i < 4; i++) {
                m_sandboxDiceInstance[i] = pb3dCreateInstance(m_sandboxD20ModelId);
            }
            
            // Set initial positions (around where the video renders)
            // Position dice in pixel space around the video.
            // Camera is set automatically by PB3D (eye=0,0,8, FOV=45).
            // Video: 960x540 at pixel (480,480) -> occupies X[480,1440] Y[480,1020].
            // Left column centre ~px 120, right column centre ~px 1800.
            // Row 1 (above video centre): py 350  |  Row 2 (mid-video): py 820.
            pb3dSetInstancePositionPx(m_sandboxDiceInstance[0],  170.0f, 290.0f, 0.0f);  // Left top    (above label y=440)
            pb3dSetInstancePositionPx(m_sandboxDiceInstance[1], 1750.0f, 290.0f, 0.0f);  // Right top
            pb3dSetInstancePositionPx(m_sandboxDiceInstance[2],  170.0f, 760.0f, 0.0f);  // Left bottom  (above label y=910)
            pb3dSetInstancePositionPx(m_sandboxDiceInstance[3], 1750.0f, 760.0f, 0.0f);  // Right bottom
            
            // Set scale to 0.75 (half of previous 1.5)
            for (int i = 0; i < 4; i++) {
                pb3dSetInstanceScale(m_sandboxDiceInstance[i], 0.75f);
                pb3dSetInstanceVisible(m_sandboxDiceInstance[i], false);
            }
            
            unsigned long currentTick = GetTickCountGfx();

            // DICE 1 â€” NORMAL + REVERSE (smooth continuous Y-axis spin + Z pulse in/out)
            st3DAnimateData anim1 = {};
            anim1.animateInstanceId = m_sandboxDiceInstance[0];
            anim1.typeMask = ANIM3D_ROTY_MASK | ANIM3D_POSZ_MASK;
            anim1.animType = GFX_ANIM_NORMAL;
            anim1.loop = GFX_REVERSE;
            anim1.startRotY = 0.0f;
            anim1.endRotY = 360.0f;
            anim1.startPosZ = 0.0f;   anim1.endPosZ = -4.5f;   // drift back 4.5 world units then reverse
            anim1.animateTimeSec = 3.0f;
            anim1.rotateClockwiseY = true;
            anim1.isActive = true;
            anim1.startTick = currentTick;
            anim1.startScale = 0.8f; anim1.endScale = 0.8f;
            anim1.startAlpha = 1.0f; anim1.endAlpha = 1.0f;
            pb3dCreateAnimation(anim1, true);
            
            // DICE 2 â€” ACCL (accelerating free spin + Z arc: drifts back then returns to 0 at cycle end)
            st3DAnimateData anim2 = {};
            anim2.animateInstanceId = m_sandboxDiceInstance[1];
            anim2.typeMask = ANIM3D_ROTY_MASK | ANIM3D_POSZ_MASK;
            anim2.animType = GFX_ANIM_ACCL;
            anim2.loop = GFX_RESTART;
            anim2.startRotY = 0.0f; anim2.endRotY = 0.0f;
            anim2.initialVelRotY = 30.0f;
            anim2.accelRotY = 15.0f;
            anim2.startPosZ = 0.0f;
            anim2.initialVelZ = -1.5f;   // drift back at start
            anim2.accelZ     =  0.6f;    // decelerate back: z = -1.5t + 0.3t^2 = 0 at t=5s
            anim2.animateTimeSec = 5.0f;
            anim2.isActive = true;
            anim2.startTick = currentTick;
            pb3dCreateAnimation(anim2, true);
            
            // DICE 3 â€” FADE IN/OUT + REVERSE (alpha fades 0->1->0 in a continuous loop with a gentle Y-spin)
            st3DAnimateData anim3 = {};
            anim3.animateInstanceId = m_sandboxDiceInstance[2];
            anim3.typeMask = ANIM3D_ALPHA_MASK | ANIM3D_ROTY_MASK;
            anim3.animType = GFX_ANIM_NORMAL;
            anim3.loop = GFX_REVERSE;
            anim3.startAlpha = 0.0f;  anim3.endAlpha = 1.0f;
            anim3.startRotY = 0.0f;   anim3.endRotY = 360.0f;
            anim3.rotateClockwiseY = true;
            anim3.animateTimeSec = 2.0f;
            anim3.isActive = true;
            anim3.startTick = currentTick;
            pb3dCreateAnimation(anim3, true);
            
            // Dice 4 position (lower-right) replaced by tile-mapped sprite
            pb3dSetInstanceVisible(m_sandboxDiceInstance[3], false);
            
            m_sandboxDiceLoaded = true;
        }

    }

    // Load tile-mapped walking sprite
    // Loading a sprite creates the base sprite plus its first instance (same id). We render
    // and animate that instance directly by driving its selected tile each frame - no animation
    // system is used (tile-specific animation routines will be added later).
    if (!m_sandboxTileLoaded) {
        m_sandboxTileSpriteId = gfxLoadTileSprite("WarriorTiles", "src/user/resources/textures/warriortilesmall.png",
                                                   GFX_PNG, GFX_UPPERLEFT, true, 256, 256);
        if (m_sandboxTileSpriteId != NOSPRITE) {
            // Two 320px sprites (256px * 1.25) rendered side-by-side, equally spaced about the
            // original X anchor (1563): the base instance (tiles 0-2) sits to the left and a
            // second instance (tiles 3-5) to the right, with a small gap centered on 1563.
            gfxSetXY(m_sandboxTileSpriteId, 1403, 606, false);
            gfxSetScaleFactor(m_sandboxTileSpriteId, 1.25f, false);
            gfxSetSelectedTile(m_sandboxTileSpriteId, 0);

            // Second instance renders the next row of tiles (3-5) just right of the old X anchor.
            m_sandboxTileAnimId = gfxInstanceSprite(m_sandboxTileSpriteId);
            gfxSetXY(m_sandboxTileAnimId, 1653, 606, false);
            gfxSetScaleFactor(m_sandboxTileAnimId, 1.25f, false);
            gfxSetSelectedTile(m_sandboxTileAnimId, 3);

            m_sandboxTileLoaded = true;
        }
    }

    // Load crystalwing animated 3D model
    // forceStatic=true: load all meshes via the simple 8-float static path (no skinning)
    // to isolate geometry rendering from any skinned-shader issues.
    if (!m_sandboxWingLoaded) {
        m_sandboxWingModelId = pb3dLoadModel("src/user/resources/3d/crystalwing.glb");
        if (m_sandboxWingModelId != 0) {
            m_sandboxWingInstance = pb3dCreateInstance(m_sandboxWingModelId);
            // Position: center screen shifted right 25px, up 50px
            pb3dSetInstancePositionPx(m_sandboxWingInstance, 985.0f, 795.0f, 0.0f);
            pb3dSetInstanceScale(m_sandboxWingInstance, 1.5f);
            // -90 X faces camera, +15 X tilts nose slightly downward toward viewer
            pb3dSetInstanceRotation(m_sandboxWingInstance, -75.0f, 0.0f, 0.0f);
            pb3dSetInstanceVisible(m_sandboxWingInstance, true);  // visible immediately for static debug render
            m_sandboxWingLoaded = true;
        }
    }

    return (true);
}

bool PBEngine::pbeRenderTestSandbox(unsigned long currentTick, unsigned long lastTick){
    
    if (m_RestartTestSandbox) {
        m_RestartTestSandbox = false;
        
        // Clean up 3D resources when restarting sandbox
        if (m_sandboxDiceLoaded) {
            pb3dAnimateClear(0);
            for (int i = 0; i < 4; i++) {
                if (m_sandboxDiceInstance[i]) pb3dDestroyInstance(m_sandboxDiceInstance[i]);
                m_sandboxDiceInstance[i] = 0;
            }
            if (m_sandboxD20ModelId) pb3dUnloadModel(m_sandboxD20ModelId);
            m_sandboxD20ModelId = 0;
            m_sandboxDiceLoaded = false;
        }

        // Clean up tile-mapped sprite resources
        if (m_sandboxTileLoaded) {
            m_sandboxTileSpriteId = NOSPRITE;
            m_sandboxTileAnimId = NOSPRITE;
            m_sandboxTileLoaded = false;
        }

        // Clean up crystalwing animated model
        if (m_sandboxWingLoaded) {
            pb3dStopAnimClip(m_sandboxWingInstance);
            pb3dDestroyInstance(m_sandboxWingInstance);
            pb3dUnloadModel(m_sandboxWingModelId);
            m_sandboxWingInstance = 0;
            m_sandboxWingModelId = 0;
            m_sandboxWingLoaded = false;
        }
        
        // Clean up any existing video player when restarting sandbox
        if (m_sandboxVideoPlayer) {
            m_sandboxVideoPlayer->pbvpStop();
            m_sandboxVideoPlayer->pbvpUnloadVideo();
            delete m_sandboxVideoPlayer;
            m_sandboxVideoPlayer = nullptr;
            m_sandboxVideoSpriteId = NOSPRITE;
            m_sandboxVideoLoaded = false;
        }
        // Reset fade state so stale flags don't carry over
        m_videoFadingIn = false;
        m_videoFadingOut = false;
        m_videoFadeStartTick = 0;
    }
    
    if (!pbeLoadTestSandbox()) {
        pbeSendConsole("ERROR: Failed to load test sandbox resources");
        return (false);
    }

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
    
    // Render the default background
    pbeRenderDefaultBackground(currentTick, lastTick);
    
    // Render title
    gfxSetColor(m_StartMenuFontId, 255, 165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 2.0, false);
    gfxRenderShadowString(m_StartMenuFontId, "Test Sandbox", (PB_SCREENWIDTH/2), 15, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);
    gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);
    
    // Render button descriptions in the middle of the screen
    int centerX = PB_SCREENWIDTH / 2;
    int startY = 200;
    int lineSpacing = 50;
    
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxSetScaleFactor(m_defaultFontSpriteId, 1.2, false);
    
    // Left Flipper - Bright RED (lighter, more vibrant)
    std::string lfState = m_LFON ? " (ON)" : " (OFF)";
    gfxSetColor(m_defaultFontSpriteId, 255, 64, 64, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Left Flipper" + lfState + ":", centerX - 200, startY, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Output Test", centerX + 50, startY, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    
    // Left Activate - Bright Cyan-Blue (like blue LED light)
    std::string laState = m_LAON ? " (ON)" : " (OFF)";
    gfxSetColor(m_defaultFontSpriteId, 64, 192, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Left Activate" + laState + ":", centerX - 200, startY + (2.5 * lineSpacing), 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Video / 3D Test", centerX + 50, startY + (2.5 * lineSpacing), 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    
    // Right Activate - Bright Cyan-Blue (like blue LED light)
    std::string raState = m_RAON ? " (ON)" : " (OFF)";
    gfxSetColor(m_defaultFontSpriteId, 64, 192, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Right Activate" + raState + ":", centerX - 200, startY + (3.5 * lineSpacing), 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    {
        std::string wingLabel;
        if (!m_sandboxWingLoaded || m_sandboxWingTestState == 0) {
            wingLabel = "3D Model - Static";
        } else {
            auto wclips = pb3dListAnimClips(m_sandboxWingModelId);
            int cidx = m_sandboxWingTestState - 1;
            std::string cname = (cidx >= 0 && cidx < (int)wclips.size()) ? wclips[cidx] : "?";
            wingLabel = "3D Model - " + cname;
        }
        gfxRenderShadowString(m_defaultFontSpriteId, wingLabel, centerX + 50, startY + (3.5 * lineSpacing), 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    }
    
    // Reset scale
    gfxSetScaleFactor(m_defaultFontSpriteId, 1.0, false);

    // Update all 3D animations once per frame (dice transforms + wing skeleton)
    pb3dAnimateInstance(0, currentTick);

    // Update and render video if loaded and playing
    if (m_sandboxVideoLoaded && m_sandboxVideoPlayer) {
        pbvPlaybackState videoState = m_sandboxVideoPlayer->pbvpGetPlaybackState();
        
        if (videoState == PBV_PLAYING) {
            // Update video frame (this decodes next frame, updates texture, and plays audio)
            m_sandboxVideoPlayer->pbvpUpdate(currentTick);
            
            // Track current video alpha for text rendering
            float currentVideoAlpha = 1.0f;
            
            // Handle fade in
            if (m_videoFadingIn) {
                float fadeElapsed = (currentTick - m_videoFadeStartTick) / 1000.0f;
                float fadeProgress = fadeElapsed / m_videoFadeDurationSec;
                
                if (fadeProgress >= 1.0f) {
                    // Fade in complete
                    currentVideoAlpha = 1.0f;
                    gfxSetTextureAlpha(m_sandboxVideoSpriteId, currentVideoAlpha);
                    m_videoFadingIn = false;
                } else {
                    // Fade in progress
                    currentVideoAlpha = fadeProgress;
                    gfxSetTextureAlpha(m_sandboxVideoSpriteId, currentVideoAlpha);
                }
            }
            
            // Handle fade out
            if (m_videoFadingOut) {
                float fadeElapsed = (currentTick - m_videoFadeStartTick) / 1000.0f;
                float fadeProgress = fadeElapsed / m_videoFadeDurationSec;
                
                if (fadeProgress >= 1.0f) {
                    // Fade out complete - stop the video
                    currentVideoAlpha = 0.0f;
                    gfxSetTextureAlpha(m_sandboxVideoSpriteId, currentVideoAlpha);
                    m_videoFadingOut = false;
                    m_sandboxVideoPlayer->pbvpStop();
                    // Hide 3D dice when video stops
                    for (int i = 0; i < 3; i++)
                        pb3dSetInstanceVisible(m_sandboxDiceInstance[i], false);
                    // Reset walking sprites to their first tile when video stops
                    if (m_sandboxTileLoaded) {
                        gfxSetSelectedTile(m_sandboxTileSpriteId, 0);
                        gfxSetSelectedTile(m_sandboxTileAnimId, 3);
                    }
                } else {
                    // Fade out progress (1.0 to 0.0)
                    currentVideoAlpha = 1.0f - fadeProgress;
                    gfxSetTextureAlpha(m_sandboxVideoSpriteId, currentVideoAlpha);
                }
            }
            
            // Render the video sprite
            m_sandboxVideoPlayer->pbvpRender();
            
            // Render 3D dice around the video if loaded (3 dice - lower-right replaced by tile sprite)
            if (m_sandboxDiceLoaded) {
                // Show dice at full opacity while video plays
                for (int i = 0; i < 3; i++) {
                    pb3dSetInstanceVisible(m_sandboxDiceInstance[i], true);
                    pb3dSetInstanceAlpha(m_sandboxDiceInstance[i], 1.0f);
                }
                
                // Render 3D dice (animations updated once per frame above)
                pb3dBegin();
                for (int i = 0; i < 3; i++) {
                    pb3dRenderInstance(m_sandboxDiceInstance[i]);
                }
                pb3dEnd();

                unsigned int labelAlpha = (unsigned int)(currentVideoAlpha * 255.0f);
                gfxSetColor(m_defaultFontSpriteId, 200, 200, 200, labelAlpha);
                // Labels sit just below each die (dice centers at py 210 and 680)
                gfxRenderShadowString(m_defaultFontSpriteId, "NORMAL+REVERSE",  195,  440, 1, GFX_TEXTCENTER, 0, 0, 0, labelAlpha, 1);
                gfxRenderShadowString(m_defaultFontSpriteId, "ACCELERATE",      1725, 440, 1, GFX_TEXTCENTER, 0, 0, 0, labelAlpha, 1);
                gfxRenderShadowString(m_defaultFontSpriteId, "FADE IN/OUT",      195,  910, 1, GFX_TEXTCENTER, 0, 0, 0, labelAlpha, 1);
                gfxRenderShadowString(m_defaultFontSpriteId, "TILE ANIM",       1725, 910, 1, GFX_TEXTCENTER, 0, 0, 0, labelAlpha, 1);
                gfxSetScaleFactor(m_defaultFontSpriteId, 1.0f, false);
            }

            // Render tile-mapped walking sprites (lower-right, replaces dice 4)
            if (m_sandboxTileLoaded) {
                // Drive both walking animations directly: each cycles its 3-tile set every 0.5s.
                unsigned int frame = (currentTick / 500) % 3;
                gfxSetSelectedTile(m_sandboxTileSpriteId, frame);       // tiles 0-2 (left)
                gfxRenderSprite(m_sandboxTileSpriteId);
                gfxSetSelectedTile(m_sandboxTileAnimId, 3 + frame);     // tiles 3-5 (right)
                gfxRenderSprite(m_sandboxTileAnimId);
            }
            
            // Render video title over the video at the top, matching video alpha
            // Video is at Y=480, so position title just below that
            unsigned int textAlpha = (unsigned int)(currentVideoAlpha * 255.0f);
            gfxSetColor(m_StartMenuFontId, 139, 0, 0, textAlpha);  // Blood red with matching alpha
            gfxSetScaleFactor(m_StartMenuFontId, 0.75, false);
            gfxRenderShadowString(m_StartMenuFontId, "Town of Darkside", (PB_SCREENWIDTH/2), 495, 2, GFX_TEXTCENTER, 0, 0, 0, textAlpha, 2);
            gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);
        }
    }
    
    // Render crystalwing animated 3D model (center screen, 2/3 down)
    // Only render when visible
    if (m_sandboxWingLoaded && pb3dGetInstanceVisible(m_sandboxWingInstance)) {
        // Slowly rotate around Y axis (both static and animated)
        if (m_sandboxWingLoaded) {
            float deltaSec = (currentTick - lastTick) / 1000.0f;
            m_sandboxWingRotY += 30.0f * deltaSec;  // 30 degrees/sec
            if (m_sandboxWingRotY >= 360.0f) m_sandboxWingRotY -= 360.0f;
            if (m_sandboxWingTestState == 0) {
                // Static: just Y rotation, keep original X tilt
                pb3dSetInstanceRotation(m_sandboxWingInstance, -90.0f, m_sandboxWingRotY, 0.0f);
            } else {
                pb3dSetInstanceRotation(m_sandboxWingInstance, -75.0f, m_sandboxWingRotY, -45.0f);
            }
        }
        pb3dBegin();
        pb3dRenderInstance(m_sandboxWingInstance);
        pb3dEnd();
    }

    // Add instructions to exit
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Start = exit", PB_SCREENWIDTH - 130, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);
    
    return (true);
}

// Credits Screen processing

bool PBEngine::pbeLoadCredits(){

    if (!pbeLoadDefaultBackground()) {
        pbeSendConsole("ERROR: Failed to load default background in pbeLoadCredits");
        return (false);
    }
    return (true);
}

bool PBEngine::pbeRenderCredits(unsigned long currentTick, unsigned long lastTick){

    if (!pbeLoadCredits()) {
        pbeSendConsole("ERROR: Failed to load credits screen resources");
        return (false);
    }

    if (m_RestartCredits) {
        m_RestartCredits = false;
        m_StartTick = GetTickCountGfx(); 
    }

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
 
    // Render the default background
    pbeRenderDefaultBackground (currentTick, lastTick);

    int pixelShiftY = ((currentTick - m_StartTick) / m_TicksPerPixel);
    int tempX = PB_SCREENWIDTH / 2;

    // Once we fix the ability to render to negative coordinates, we can remove this and let it scroll off the screen
    if (pixelShiftY < (PB_SCREENHEIGHT * 2)) {

        m_CreditsScrollY = PB_SCREENHEIGHT - pixelShiftY;
        int spacing = 45;

        gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
        gfxSetScaleFactor(m_defaultFontSpriteId, 1.5, false);
        gfxRenderShadowString(m_defaultFontSpriteId, "Credits", tempX, m_CreditsScrollY, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Dragons of Destiny Pinball", tempX, m_CreditsScrollY + (1*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Designed, Art and Programmed by: Jeffrey Bock", tempX, m_CreditsScrollY + (2*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Additional design and 3D printing: Tremayne Bock", tempX, m_CreditsScrollY + (3*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Using RasPin Pinball Engine", tempX, m_CreditsScrollY + (4*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Full code and 3D models available at:", tempX, m_CreditsScrollY + (5*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "https://github.com/jeffbock/RasPin_Pinball", tempX, m_CreditsScrollY + (6*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Thanks to Kim, Ally, Katie and Ruth for inspiration", tempX, m_CreditsScrollY + (7*spacing), 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, " ", tempX, m_CreditsScrollY + (8*spacing), 1, GFX_TEXTCENTER, 0,0,0,0,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Using the these excellent open source libraries", tempX, m_CreditsScrollY + (9*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "STB Single Header: http://nothings.org/stb", tempX, m_CreditsScrollY + (10*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "cgltf https://github.com/jkuhlmann/cgltf", tempX, m_CreditsScrollY + (11*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "linmath.h https://github.com/datenwolf/linmath.h", tempX, m_CreditsScrollY + (12*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "JSON.hpp https://github.com/nlohmann/json", tempX, m_CreditsScrollY + (13*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "WiringPi https://github.com/WiringPi/WiringPi", tempX, m_CreditsScrollY + (14*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "FFmpeg https://github.com/BtbN/FFmpeg-Builds", tempX, m_CreditsScrollY + (15*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "SDL https://github.com/libsdl-org/SDL", tempX, m_CreditsScrollY + (16*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "SDL Mixer https://github.com/libsdl-org/SDL_mixer", tempX, m_CreditsScrollY + (17*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Characters developed at https://www.heroforge.com/", tempX, m_CreditsScrollY + (18*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Free D20 dice model from https://sketchfab.com, VertexDon", tempX, m_CreditsScrollY + (19*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Various images, sounds and music from https://pixabay.com/", tempX, m_CreditsScrollY + (20*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxRenderShadowString(m_defaultFontSpriteId, "Microsoft Copilot AI tools utilized with art and code ", tempX, m_CreditsScrollY + (21*spacing) +2, 1, GFX_TEXTCENTER, 0,0,0,255,2);
        gfxSetScaleFactor(m_defaultFontSpriteId, 1.0, false);
    }

    return (true);   
}
 
// Simple Flip Mode Screen

bool PBEngine::pbeLoadSimpleFlipMode(){
    // Simple Flip Mode uses test mode resources
    if (!pbeLoadTestMode()) {
        pbeSendConsole("ERROR: Failed to load test mode resources in pbeLoadSimpleFlipMode");
        return (false);
    }

    // Create and register sandbox ejector device if not already created
    if (!m_simpleFlipEjector) {
        m_simpleFlipEjector = new pbdHopperEjector(this, IDI_BALLREADY, IDO_EJECT, IDI_BALLDELIVERED);
        pbeAddDevice(m_simpleFlipEjector);
    }

    return (true);
}

bool PBEngine::pbeRenderSimpleFlipMode(unsigned long currentTick, unsigned long lastTick){
    
    if (!pbeLoadSimpleFlipMode()) {
        pbeSendConsole("ERROR: Failed to load simple flip mode resources");
        return (false);
    }
    
    if (m_RestartSimpleFlipMode) {
        m_RestartSimpleFlipMode = false;
        
        // Remember if overlay was already on before entering
        m_OverlayWasOnBeforeSimpleFlip = m_EnableOverlay;
        
        // Enable overlay for this mode
        if (!m_EnableOverlay) {
            m_EnableOverlay = true;
        }
        
        // Enable auto outputs (flippers/slings)
        SetAutoOutputEnable(true);

        // Turn on all gameplay indicator lights
        SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED,   PB_ON, false);
        SendOutputMsg(PB_OMSG_LED,        IDO_LSLINGLED,  PB_ON, false);
        SendOutputMsg(PB_OMSG_LED,        IDO_RSLINGLED,  PB_ON, false);
        SendOutputMsg(PB_OMSG_LED,        IDO_LINLANELED, PB_ON, false);
        SendOutputMsg(PB_OMSG_LED,        IDO_RINLANELED, PB_ON, false);
        SendOutputMsg(PB_OMSG_LED,        IDO_SAVELED,    PB_ON, false);
        // Set NeoPixel strip to white
        SendNeoPixelAllMsg(IDO_NEOPIXEL0, PB_LEDWHITE, 255);

        // Start the ejector on mode entry
        if (m_simpleFlipEjector) {
            m_simpleFlipEjector->pbdEnable(true);
            m_simpleFlipEjector->pdbStartRun(RUN_CONTINUOUS);
        }
    }
    
    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
    
    // Render the default background
    pbeRenderDefaultBackground(currentTick, lastTick);
    
    // Render title (matching other menu title formats)
    gfxSetColor(m_StartMenuFontId, 255, 165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 2.0, false);
    gfxRenderShadowString(m_StartMenuFontId, "Simple Flip Mode", (PB_SCREENWIDTH/2), 15, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);
    gfxSetScaleFactor(m_StartMenuFontId, 1.5, false);
    
    // Render exit instructions in lower right
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Start = exit", PB_SCREENWIDTH - 150, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);

    return (true);
}

// High Scores Screen

bool PBEngine::pbeLoadHighScores(){
    // High Scores screen uses start menu resources (font + background)
    if (!pbeLoadStartMenu()) {
        pbeSendConsole("ERROR: Failed to load start menu resources in pbeLoadHighScores");
        return (false);
    }
    return (true);
}

bool PBEngine::pbeRenderHighScores(unsigned long currentTick, unsigned long lastTick){

    if (!pbeLoadHighScores()) {
        pbeSendConsole("ERROR: Failed to load high scores screen resources");
        return (false);
    }

    if (m_RestartHighScores) {
        m_RestartHighScores = false;
        // No per-restart initialization required; resources are loaded via pbeLoadStartMenu()
    }

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);

    // Render the default background
    pbeRenderDefaultBackground(currentTick, lastTick);

    int centerX = PB_SCREENWIDTH / 2;

    // Render screen title "High Scores" in orange at the top
    gfxSetColor(m_StartMenuFontId, 255, 165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 1.25, false);
    gfxRenderShadowString(m_StartMenuFontId, "High Scores", centerX, 15, 2, GFX_TEXTCENTER, 0, 0, 0, 255, 6);

    // Grand Champion section (first high score) - same orange as title
    gfxSetColor(m_StartMenuFontId, 255, 165, 0, 255);
    gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);
    gfxRenderShadowString(m_StartMenuFontId, "Grand Champion", centerX, 145, 10, GFX_TEXTCENTER, 0, 0, 0, 255, 3);

    gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);
    gfxRenderShadowString(m_StartMenuFontId, m_saveFileData.highScores[0].playerInitials, centerX, 230, 10, GFX_TEXTCENTER, 0, 0, 0, 255, 3);

    gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);
    std::string gcScoreText = std::to_string(m_saveFileData.highScores[0].highScore) + " (L:" + std::to_string(m_saveFileData.highScores[0].dungeonLevel) + " F:" + std::to_string(m_saveFileData.highScores[0].dungeonFloor) + ")";
    gfxRenderShadowString(m_StartMenuFontId, gcScoreText, centerX, 315, 10, GFX_TEXTCENTER, 0, 0, 0, 255, 3);

    // Render remaining high scores (2-10) in white
    gfxSetScaleFactor(m_StartMenuFontId, 0.75, false);
    int scoreStartY = 435;
    int scoreSpacing = 69;
    for (int i = 1; i < NUM_HIGHSCORES; i++) {
        std::string rankText = std::to_string(i + 1) + ":";
        std::string initialsText = m_saveFileData.highScores[i].playerInitials;
        std::string scoreText = std::to_string(m_saveFileData.highScores[i].highScore) + " (L:" + std::to_string(m_saveFileData.highScores[i].dungeonLevel) + " F:" + std::to_string(m_saveFileData.highScores[i].dungeonFloor) + ")";
        int yPos = scoreStartY + ((i - 1) * scoreSpacing);

        gfxSetColor(m_StartMenuFontId, 255, 255, 255, 255);
        gfxRenderShadowString(m_StartMenuFontId, rankText, centerX - 280, yPos, 10, GFX_TEXTRIGHT, 0, 0, 0, 255, 3);
        gfxRenderShadowString(m_StartMenuFontId, initialsText, centerX - 255, yPos, 10, GFX_TEXTLEFT, 0, 0, 0, 255, 3);
        gfxRenderShadowString(m_StartMenuFontId, scoreText, centerX + 310, yPos, 3, GFX_TEXTRIGHT, 0, 0, 0, 255, 3);
    }

    gfxSetScaleFactor(m_StartMenuFontId, 1.0, false);

    // Render exit instructions in lower right
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);
    gfxRenderShadowString(m_defaultFontSpriteId, "Start = exit", PB_SCREENWIDTH - 150, PB_SCREENHEIGHT - 25, 1, GFX_TEXTLEFT, 0, 0, 0, 255, 2);

    return (true);
}

// Benchmark Screen
bool PBEngine::pbeLoadBenchmark(){

    // Benchmark will just use default font and the start menu items
    if (!pbeLoadStartMenu()) {
        pbeSendConsole("ERROR: Failed to load start menu resources in pbeLoadBenchmark");
        return (false); 
    }

    // Load 3D diceset model for the 3D rendering benchmark scene
    if (!m_bench3DDiceLoaded) {
        m_bench3DModelId = pb3dLoadModel("src/user/resources/3d/diceset.glb");
        if (m_bench3DModelId != 0) {
            // Create 4 instances arranged in a 2x2 grid centred on screen
            const float posX[4] = { PB_SCREENWIDTH * 0.33f, PB_SCREENWIDTH * 0.67f,
                                    PB_SCREENWIDTH * 0.33f, PB_SCREENWIDTH * 0.67f };
            const float posY[4] = { PB_SCREENHEIGHT * 0.40f, PB_SCREENHEIGHT * 0.40f,
                                    PB_SCREENHEIGHT * 0.70f, PB_SCREENHEIGHT * 0.70f };
            for (int i = 0; i < 4; i++) {
                m_bench3DDiceInstance[i] = pb3dCreateInstance(m_bench3DModelId);
                pb3dSetInstancePositionPx(m_bench3DDiceInstance[i], posX[i], posY[i], 0.0f);
                pb3dSetInstanceScale(m_bench3DDiceInstance[i], 1.0f);
            }

            // Each die spins at a slightly different rate for visual variety
            const float spinSpeeds[4] = { 2.5f, 2.0f, 3.0f, 1.5f };
            unsigned long startTick = GetTickCountGfx();
            for (int i = 0; i < 4; i++) {
                st3DAnimateData anim = {};
                anim.animateInstanceId = m_bench3DDiceInstance[i];
                anim.typeMask         = ANIM3D_ROTY_MASK;
                anim.animType         = GFX_ANIM_NORMAL;
                anim.loop             = GFX_RESTART;
                anim.startRotY        = 0.0f;
                anim.endRotY          = 360.0f;
                anim.animateTimeSec   = spinSpeeds[i];
                anim.rotateClockwiseY = true;
                anim.isActive         = true;
                anim.startTick        = startTick;
                pb3dCreateAnimation(anim, true);
            }

            m_bench3DDiceLoaded = true;
        } else {
            pbeSendConsole("WARNING: Failed to load diceset.glb for 3D benchmark scene");
        }
    }

    return (true);
}

bool PBEngine::pbeRenderBenchmark(unsigned long currentTick, unsigned long lastTick){

    static unsigned int FPSSwap, smallSpriteCount, spriteTransformCount, bigSpriteCount, bench3DCount;
    static unsigned int msForSwapTest, msForSmallSprite, msForTransformSprite, msForBigSprite, msFor3DRender;
    unsigned int msRender = 25;
    
    if (!pbeLoadBenchmark()) {
        pbeSendConsole("ERROR: Failed to load benchmark resources");
        return (false); 
    } 

    if (m_RestartBenchmark) {
        m_BenchmarkStartTick =  GetTickCountGfx(); 
        m_BenchmarkDone = false;
        m_RestartBenchmark = false;
        FPSSwap = 0; smallSpriteCount = 0; spriteTransformCount = 0; bigSpriteCount = 0; bench3DCount = 0;
        msForSwapTest = 0; msForSmallSprite = 0; msForTransformSprite = 0; msForBigSprite = 0; msFor3DRender = 0;
        m_TicksPerScene = 3000; m_CountDownTicks = 4000;

        // Destroy 3D resources so they are re-created with fresh animations on the next run
        if (m_bench3DDiceLoaded) {
            pb3dAnimateClear(0);
            for (int i = 0; i < 4; i++) {
                if (m_bench3DDiceInstance[i]) { pb3dDestroyInstance(m_bench3DDiceInstance[i]); m_bench3DDiceInstance[i] = 0; }
            }
            if (m_bench3DModelId) { pb3dUnloadModel(m_bench3DModelId); m_bench3DModelId = 0; }
            m_bench3DDiceLoaded = false;
        }

        return (true);
    }

    unsigned long elapsedTime = (currentTick - m_BenchmarkStartTick);

    gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
    gfxSetColor(m_defaultFontSpriteId, 255, 255, 255, 255);

    gfxAnimateSprite(m_aniId, currentTick);
    gfxRenderSprite(m_aniId);

    std::string temp;
    int tempX = PB_SCREENWIDTH / 2;
    int x, y;

    if (elapsedTime < m_CountDownTicks) {
        
        temp = "Benchmark Starting in " + std::to_string((m_CountDownTicks - elapsedTime) / 1000);
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        gfxRenderShadowString(m_defaultFontSpriteId, "System will be unresponsive", tempX, 225, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        return (true);
    }
    
    // Clear and Swap rate (may be limited by monitor refresh rate)
    if (elapsedTime < (m_TicksPerScene + m_CountDownTicks)) {
        while ((GetTickCountGfx() - currentTick) < msRender) {
            gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
            temp = "Clear and Swap Test: Swap " + std::to_string(FPSSwap);
            gfxRenderShadowString(m_defaultFontSpriteId, temp , tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
            FPSSwap++;
        }

        msForSwapTest += GetTickCountGfx() - currentTick;
        return (true);
    }

    // Small, untransformed sprites per second (with a clear)
    if (elapsedTime < ((m_TicksPerScene *2) + m_CountDownTicks)) {
        gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
        gfxSetScaleFactor(m_StartMenuSwordId, 0.10, false);
        while ((GetTickCountGfx() - currentTick) < msRender) {
            // Get and random X and Y value, within the screen bounds
            x = pbeVisualRandomInt(PB_SCREENWIDTH);
            y = pbeVisualRandomInt(PB_SCREENHEIGHT);
            gfxRenderSprite(m_StartMenuSwordId, x, y);
            smallSpriteCount++;
        }

        msForSmallSprite += GetTickCountGfx() - currentTick;
        gfxRenderShadowString(m_defaultFontSpriteId, "Small Sprite Test", tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        return (true);
    }

    // Big, untransformed sprites per second (with a clear)
    if (elapsedTime < ((m_TicksPerScene *3) + m_CountDownTicks)) {
        gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
        
        while ((GetTickCountGfx() - currentTick) < msRender ){
            // Get a ramdom value from -ScreenWidth  to +ScreenWidth and -ScreenHeight to +ScreenHeight
            x = pbeVisualRandomInt(PB_SCREENWIDTH * 2) - PB_SCREENWIDTH;
            y = pbeVisualRandomInt(PB_SCREENHEIGHT * 2) - PB_SCREENHEIGHT;
            gfxRenderSprite(m_BootUpConsoleId, x, y);
            bigSpriteCount++;
        }

        msForBigSprite += GetTickCountGfx() - currentTick;
        gfxRenderShadowString(m_defaultFontSpriteId, "Large Sprite Test", tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        return (true);
    }

    // Full Transformed, random untransformed sprites per second (with a clear)
    if (elapsedTime < ((m_TicksPerScene *4) + m_CountDownTicks)) {
        gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
        
        while ((GetTickCountGfx() - currentTick) < msRender) {
            // Get and random X and Y value, within the screen bounds
            x = pbeVisualRandomInt(PB_SCREENWIDTH);
            y = pbeVisualRandomInt(PB_SCREENHEIGHT);
            // Get a random scale and rotation value
            float scale = pbeVisualRandomInt(100) / 100.0f;
            float rotation = (float)pbeVisualRandomInt(360);
            gfxSetScaleFactor(m_StartMenuSwordId, scale, false);
            gfxSetRotateDegrees(m_StartMenuSwordId, rotation, false);
            gfxRenderSprite(m_StartMenuSwordId, x, y);
            spriteTransformCount++;
        }

        msForTransformSprite += GetTickCountGfx() - currentTick;
        gfxRenderShadowString(m_defaultFontSpriteId, "Transformed Sprite Test", tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        return (true);
        // Print the final results when done
    }

    // 3D rendering benchmark â€” instances per second (inner-loop, same pattern as sprite tests)
    // Each draw call repositions, reorients, and rescales the instance before rendering so the
    // GPU workload is representative (no batching of identical transforms).
    // pb3dBegin/End wraps the whole burst to avoid distorting the count with state-switch overhead.
    if (elapsedTime < ((m_TicksPerScene * 5) + m_CountDownTicks)) {
        gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);

        if (m_bench3DDiceLoaded) {
            pb3dBegin();
            while ((GetTickCountGfx() - currentTick) < msRender) {
                unsigned int idx = bench3DCount % 4;
                // Random screen position + depth, matching the screen-range used by the sprite tests
                float px    = (float)pbeVisualRandomInt(PB_SCREENWIDTH);
                float py    = (float)pbeVisualRandomInt(PB_SCREENHEIGHT);
                float pz    = -((float)pbeVisualRandomInt(300) / 100.0f);   // 0.0 .. -3.0 depth
                float rx    = (float)pbeVisualRandomInt(360);
                float ry    = (float)pbeVisualRandomInt(360);
                float rz    = (float)pbeVisualRandomInt(360);
                float scale = 0.5f + (float)pbeVisualRandomInt(100) / 100.0f; // 0.5 .. 1.5
                pb3dSetInstancePositionPx(m_bench3DDiceInstance[idx], px, py, pz);
                pb3dSetInstanceRotation  (m_bench3DDiceInstance[idx], rx, ry, rz);
                pb3dSetInstanceScale     (m_bench3DDiceInstance[idx], scale);
                pb3dRenderInstance(m_bench3DDiceInstance[idx]);
                bench3DCount++;
            }
            pb3dEnd();
        }

        msFor3DRender += GetTickCountGfx() - currentTick;
        gfxRenderShadowString(m_defaultFontSpriteId, "3D Rendering Test", tempX, 200, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        return (true);
    }
    
    if (elapsedTime >= ((m_TicksPerScene * 5) + m_CountDownTicks)) {

        gfxClear(0.0f, 0.0f, 0.0f, 1.0f, false);
        temp = "Benchmark Complete - Results";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 180, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        temp = "Clear + Swap Rate: " + std::to_string(msForSwapTest > 0 ? FPSSwap * 1000 / msForSwapTest : 0) + " FPS";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 215, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        temp = "Small Sprite Rate: " + std::to_string(msForSmallSprite > 0 ? smallSpriteCount / msForSmallSprite : 0) + "k SPS";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 240, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        temp = "Large Sprite Rate: " + std::to_string(msForBigSprite > 0 ? bigSpriteCount / msForBigSprite : 0) + "k SPS";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 265, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        temp = "Transformed Sprite Rate: " + std::to_string(msForTransformSprite > 0 ? spriteTransformCount / msForTransformSprite : 0) + "k SPS";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 290, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);
        temp = "3D Render Rate: " + std::to_string(msFor3DRender > 0 ? bench3DCount / msFor3DRender : 0) + "k OPS";
        gfxRenderShadowString(m_defaultFontSpriteId, temp, tempX, 315, 1, GFX_TEXTCENTER, 0, 0, 255, 255, 2);

        m_BenchmarkDone = true;
    }

    return (true);   
}

// Texture management functions
void PBEngine::pbeReleaseMenuTextures(){

    gfxUnloadTexture(m_BootUpConsoleId);
    gfxUnloadTexture(m_BootUpStarsId);
    gfxUnloadTexture(m_StartMenuSwordId);
}

// Helper function to force a state update by adding an empty message to the input queue
// This is useful when a forced state update is needed in the state update code that's not tied to rendering (which happens every frame)
void PBEngine::pbeForceUpdateState() {
    stInputMessage emptyMessage;
    emptyMessage.inputMsg = PB_IMSG_EMPTY;
    emptyMessage.inputId = 0;
    emptyMessage.inputState = PB_ON;
    m_inputQueue.push(emptyMessage);
}

void PBEngine::pbeUpdateState(stInputMessage inputMessage){
    const PBMainState previousMainState = m_mainState;
    
    // Handle timer messages
    if (inputMessage.inputMsg == PB_IMSG_TIMER) {
        if (inputMessage.inputId == WATCHDOGTIMER_ID) {
            pbeSendConsole("Watchdog timer (ID=0) fired!");
        } else if (inputMessage.inputId == 200) {
            pbeSendConsole("Normal timer (ID=200) fired!");
        }
    }
    
    switch (m_mainState) {
        case PB_BOOTUP: {
            // Handle button presses in BOOTUP state
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                // Only start button exits to start menu
                if (inputMessage.inputId == IDI_START) {
                    m_mainState = PB_STARTMENU;
                    m_RestartMenu = true;
                }
                // Left flipper or left activate: scroll console one line earlier (up)
                else if (inputMessage.inputId == IDI_LFLIP || inputMessage.inputId == IDI_LACTIVATE) {
                    if (m_consoleStartLine > 0) {
                        m_consoleStartLine--;
                    }
                }
                // Right flipper or right activate: scroll console one line later (down)
                else if (inputMessage.inputId == IDI_RFLIP || inputMessage.inputId == IDI_RACTIVATE) {
                    // Calculate the maximum start line using helper function
                    unsigned int maxLinesOnScreen = pbeGetMaxConsoleLines(CONSOLE_START_Y);
                    unsigned int totalLines = (unsigned int)m_consoleQueue.size();
                    
                    if (totalLines > maxLinesOnScreen) {
                        unsigned int maxStartLine = totalLines - maxLinesOnScreen;
                        if (m_consoleStartLine < maxStartLine) {
                            m_consoleStartLine++;
                        }
                    }
                }
            }
            break;
        }
        case PB_STARTMENU: {
            // If either left button is pressed, subtract 1 from m_currentMenuItem
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                if (inputMessage.inputId == IDI_LFLIP) {
                    // Get the current menu item count from g_mainMenu
                    if (m_CurrentMenuItem > 0) {
                        m_CurrentMenuItem--;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }
                // If either right button is pressed, add 1 to m_currentMenuItem
                if (inputMessage.inputId == IDI_RFLIP) {
                    int temp = g_mainMenu.size();
                    if (m_CurrentMenuItem < (temp -1)) {
                        m_CurrentMenuItem++;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }

                if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                    // Do something based on the menu item
                    switch (m_CurrentMenuItem) {
                        case (0):  if (m_PassSelfTest) m_mainState = PB_PLAYGAME; break;
                        case (1):  m_mainState = PB_SETTINGS; m_RestartSettings = true; break;
                        case (2):  m_mainState = PB_DIAGNOSTICS; m_RestartDiagnostics = true; break;
                        case (3):  m_mainState = PB_CREDITS; m_RestartCredits = true; break;
                        #if MAIN_MENU_OPTION == 1
                        case (4):  
                            m_mainState = PB_TESTSANDBOX; 
                            m_RestartTestSandbox = true; 
                            // Pause background music when entering sandbox
                            m_soundSystem.pbsPauseMusic();
                            break;
                        #elif MAIN_MENU_OPTION == 2
                        case (4):
                            m_mainState = PB_SIMPLEFLIPMODE;
                            m_RestartSimpleFlipMode = true;
                            // Don't pause music for simple flip mode
                            break;
                        #else
                        case (4):
                            m_mainState = PB_HIGHSCORES;
                            m_RestartHighScores = true;
                            break;
                        #endif
                        default: break;
                    }
                }
            }
            break;
        }
        case PB_DIAGNOSTICS: {

            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                if (inputMessage.inputId == IDI_LFLIP) {
                    // Get the current menu item count from g_mainMenu
                    if (m_CurrentDiagnosticsItem > 0) {
                        m_CurrentDiagnosticsItem--;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }
                // If either right button is pressed, add 1 to m_currentMenuItem
                if (inputMessage.inputId == IDI_RFLIP) {
                    int temp = g_diagnosticsMenu.size();
                    if (m_CurrentDiagnosticsItem < (temp -1)) {
                        m_CurrentDiagnosticsItem++;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }
            }

            if (((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) && inputMessage.inputState == PB_ON){
                switch (m_CurrentDiagnosticsItem) {
                    case (0): m_mainState = PB_TESTMODE; m_RestartTestMode = true; m_EnableOverlay = false; break;
                    case (1): m_mainState = PB_BENCHMARK; m_RestartBenchmark = true; break;
                    case (2): if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                        if (m_EnableOverlay) m_EnableOverlay = false;
                        else m_EnableOverlay = true;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                    }
                    break;
                    case (3): if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                        if (m_ShowFPS) m_ShowFPS = false;
                        else m_ShowFPS = true;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                    }
                    break;
                    case (4): if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                        m_mainState = PB_BOOTUP;
                        m_RestartBootUp = true;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                    }
                    break;
                    case (5): pbeBeginLightTest(); m_mainState = PB_LIGHTTEST; break;
                    default: break;
                }
            }

            if (inputMessage.inputId == IDI_START && inputMessage.inputState == PB_ON) {
                // Save the values to the settings file and exit the screen
                m_mainState = PB_STARTMENU;
                m_RestartMenu = true;
            }

            break;
        }

        case PB_TESTMODE: {
            
            // Record state of flipper and activation buttons
            if (inputMessage.inputId == IDI_LFLIP) {
                if (inputMessage.inputState == PB_ON) m_LFON = true;
                else m_LFON = false;
            }
            if (inputMessage.inputId == IDI_RFLIP) {
                if (inputMessage.inputState == PB_ON) m_RFON = true;
                else m_RFON = false;
            }
            if (inputMessage.inputId == IDI_LACTIVATE) {
                if (inputMessage.inputState == PB_ON) m_LAON = true;
                else m_LAON = false;
            }
            if (inputMessage.inputId == IDI_RACTIVATE) {
                if (inputMessage.inputState == PB_ON) m_RAON = true;
                else m_RAON = false;
            }

            // Check the mode and send output message if needed
            if (m_TestMode == PB_TESTOUTPUT && !m_testIOOutputs.empty()) {
                // Send the output message to the output queue - this will be connected to HW
                if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON && (!m_LAON && !m_RAON)) {
                    if (inputMessage.inputId == IDI_LFLIP) {
                        if (m_CurrentOutputItem > 0) m_CurrentOutputItem--;
                    }
                    // If either right button is pressed, add 1 to m_currentMenuItem
                    if (inputMessage.inputId == IDI_RFLIP) {
                        if (m_CurrentOutputItem + 1 < m_testIOOutputs.size()) m_CurrentOutputItem++;
                    }
                }

                if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                    if (inputMessage.inputState == PB_ON) {
                        const unsigned int outputId = m_testIOOutputs[m_CurrentOutputItem];
                        // Regular outputs - toggle state and send message on press
                        if (g_outputDef[outputId].lastState == PB_ON) g_outputDef[outputId].lastState = PB_OFF;
                        else g_outputDef[outputId].lastState = PB_ON;

                        // Send the message to the output queue using SendOutputMsg function
                        SendOutputMsg(g_outputDef[outputId].outputMsg,
                                    outputId,
                                    g_outputDef[outputId].lastState,
                                    false);
                    }
                }
            }
            
            // If both left and right flippers are pressed, toggle the test mode
            if (m_LFON && m_RFON) {
                if (m_TestMode == PB_TESTINPUT) m_TestMode = PB_TESTOUTPUT;
                else m_TestMode = PB_TESTINPUT;
                m_LFON = false; m_RFON=false; m_LAON =false; m_RAON = false;
            }
            // If both left and right activations are pressed, exit test mode
            if (m_LAON && m_RAON) {
                m_mainState = PB_DIAGNOSTICS;
                m_RestartDiagnostics = true;
            }
            // Send the output message to the output queue - this will be connected to HW


            break;
        }
        case PB_LIGHTTEST: {
            if (inputMessage.inputMsg != PB_IMSG_BUTTON || inputMessage.inputState != PB_ON) break;
            if (inputMessage.inputId == IDI_START) {
                pbeBlackoutLightTest();
                m_mainState = PB_DIAGNOSTICS;
                m_RestartDiagnostics = true;
                break;
            }
            if (m_lightTestChains.empty()) break;
            if (inputMessage.inputId == IDI_LFLIP && m_lightTestSelection > 0) {
                --m_lightTestSelection;
                m_lightTestNamePage = 0;
            } else if (inputMessage.inputId == IDI_RFLIP &&
                       m_lightTestSelection + 1 < m_lightTestChains.size()) {
                ++m_lightTestSelection;
                m_lightTestNamePage = 0;
            } else if (inputMessage.inputId == IDI_RESET) {
                const LightTestChain& chain = m_lightTestChains[m_lightTestSelection];
                const unsigned int count = chain.neoPixel ? g_NeoPixelSize[chain.neoBoard] :
                                           static_cast<unsigned int>(chain.outputs.size());
                m_lightTestNamePage = (m_lightTestNamePage + 1) % ((count + 11) / 12);
            } else if (inputMessage.inputId == IDI_LACTIVATE || inputMessage.inputId == IDI_RACTIVATE) {
                LightTestChain& chain = m_lightTestChains[m_lightTestSelection];
                const unsigned int choices = chain.neoPixel ?
                    static_cast<unsigned int>(5 + chain.effects.size()) :
                    static_cast<unsigned int>(2 + chain.outputs.size());
                if (inputMessage.inputId == IDI_RACTIVATE) chain.choice = (chain.choice + 1) % choices;
                else chain.choice = (chain.choice + choices - 1) % choices;
                pbeApplyLightTestChoice(chain);
            }
            break;
        }
        case PB_SETTINGS: {
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                if (inputMessage.inputId == IDI_LFLIP) {
                    if (m_CurrentSettingsItem > 0) {
                        m_CurrentSettingsItem--;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }
                // If either right button is pressed, add 1 to m_currentMenuItem
                if (inputMessage.inputId == IDI_RFLIP) {
                    int temp = g_settingsMenu.size();
                    if (m_CurrentSettingsItem < (temp -1)) {
                        m_CurrentSettingsItem++;
                        g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDSWORDCUT);
                    }
                }
                if (inputMessage.inputId == IDI_START) {
                    // Save the values to the settings file and exit the screen
                    pbeSaveFile();
                    m_mainState = PB_STARTMENU;
                    m_RestartMenu = true;
                }
            }

            if (((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) && inputMessage.inputState == PB_ON){
                switch (m_CurrentSettingsItem) {
                    case (0): {
                        if (inputMessage.inputId == IDI_RACTIVATE) {
                            if (m_saveFileData.mainVolume < 10) {
                                m_saveFileData.mainVolume++;
                                m_ampDriver.SetVolume(m_saveFileData.mainVolume * 10);  // Convert 0-10 to 0-100%
                                g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                            }
                        }
                        if (inputMessage.inputId == IDI_LACTIVATE) {
                            if (m_saveFileData.mainVolume > 0) {
                                m_saveFileData.mainVolume--;
                                m_ampDriver.SetVolume(m_saveFileData.mainVolume * 10);  // Convert 0-10 to 0-100%
                                g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                            }
                        }
                        break;
                    }
                    case (1): {
                        if (inputMessage.inputId == IDI_RACTIVATE) {
                            if (m_saveFileData.musicVolume < 10) m_saveFileData.musicVolume++;
                            g_PBEngine.m_soundSystem.pbsSetMusicVolume(m_saveFileData.musicVolume * 10);
                            g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                        }
                        if (inputMessage.inputId == IDI_LACTIVATE) {
                            if (m_saveFileData.musicVolume > 0) m_saveFileData.musicVolume--;
                            g_PBEngine.m_soundSystem.pbsSetMusicVolume(m_saveFileData.musicVolume * 10);
                            g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                        }
                        break;
                    }
                    case (2): {
                        if (inputMessage.inputId == IDI_RACTIVATE) {
                            if (m_saveFileData.ballsPerGame < 9) {
                                m_saveFileData.ballsPerGame++;
                                g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                            }
                        }
                        if (inputMessage.inputId == IDI_LACTIVATE) {
                            if (m_saveFileData.ballsPerGame > 1) {
                                m_saveFileData.ballsPerGame--;
                                g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                            }
                        }
                        break;
                    }
                    case (3): {
                        if (inputMessage.inputId == IDI_RACTIVATE) {
                            switch (m_saveFileData.difficulty) {
                                case PB_EASY: m_saveFileData.difficulty = PB_NORMAL; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                                case PB_NORMAL: m_saveFileData.difficulty = PB_HARD; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                                case PB_HARD: m_saveFileData.difficulty = PB_EPIC; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                                case PB_EPIC: m_saveFileData.difficulty = PB_EPIC; break;
                            }
                        }
                        if (inputMessage.inputId == IDI_LACTIVATE) {
                            switch (m_saveFileData.difficulty) {
                                case PB_EASY: m_saveFileData.difficulty = PB_EASY; break;
                                case PB_NORMAL: m_saveFileData.difficulty = PB_EASY; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                                case PB_HARD: m_saveFileData.difficulty = PB_NORMAL; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                                case PB_EPIC: m_saveFileData.difficulty = PB_HARD; g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);break;
                            }
                        }
                        break;
                    }
                    case (4): {
                        if ((inputMessage.inputId == IDI_RACTIVATE) || (inputMessage.inputId == IDI_LACTIVATE)) {
                            resetHighScores();
                            g_PBEngine.m_soundSystem.pbsPlayEffect(SOUNDCLICK);
                        }
                    }
                    default: break;
                }
            }
            break;
        }
        case PB_CREDITS: {
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                m_mainState = PB_STARTMENU;
                m_RestartMenu = true;
            }
        break;
        }
        case PB_BENCHMARK: {
            if (m_BenchmarkDone && (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON)) {
                m_mainState = PB_DIAGNOSTICS;
                m_RestartDiagnostics = true;
            }
        break;
        }

        case PB_PLAYGAME: {
            pbeReleaseMenuTextures();
            m_GameStarted = true;
            m_RestartTable = true;
            m_mainState = PB_PLAYGAME;
        break;
        }

        case PB_TESTSANDBOX: {
            // Track button states for display (only for button messages)
            if (inputMessage.inputMsg == PB_IMSG_BUTTON) {
                if (inputMessage.inputId == IDI_LFLIP) {
                    if (inputMessage.inputState == PB_ON) m_LFON = true;
                    else m_LFON = false;
                }
                if (inputMessage.inputId == IDI_RFLIP) {
                    if (inputMessage.inputState == PB_ON) m_RFON = true;
                    else m_RFON = false;
                }
                if (inputMessage.inputId == IDI_LACTIVATE) {
                    if (inputMessage.inputState == PB_ON) m_LAON = true;
                    else m_LAON = false;
                }
                if (inputMessage.inputId == IDI_RACTIVATE) {
                    if (inputMessage.inputState == PB_ON) m_RAON = true;
                    else m_RAON = false;
                }
            }
            
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                
                // Start button exits to Start Menu
                if (inputMessage.inputId == IDI_START) {
                    // Clean up 3D resources before exiting
                    if (m_sandboxDiceLoaded) {
                        pb3dAnimateClear(0);
                        for (int i = 0; i < 4; i++) {
                            if (m_sandboxDiceInstance[i]) pb3dDestroyInstance(m_sandboxDiceInstance[i]);
                            m_sandboxDiceInstance[i] = 0;
                        }
                        if (m_sandboxD20ModelId) pb3dUnloadModel(m_sandboxD20ModelId);
                        m_sandboxD20ModelId = 0;
                        m_sandboxDiceLoaded = false;
                    }

                    // Clean up tile-mapped sprite resources before exiting
                    if (m_sandboxTileLoaded) {
                        m_sandboxTileSpriteId = NOSPRITE;
                        m_sandboxTileAnimId = NOSPRITE;
                        m_sandboxTileLoaded = false;
                    }

                    // Clean up crystalwing animated model before exiting
                    if (m_sandboxWingLoaded) {
                        pb3dStopAnimClip(m_sandboxWingInstance);
                        pb3dDestroyInstance(m_sandboxWingInstance);
                        pb3dUnloadModel(m_sandboxWingModelId);
                        m_sandboxWingInstance = 0;
                        m_sandboxWingModelId = 0;
                        m_sandboxWingLoaded = false;
                    }
                    
                    // Clean up video player before exiting
                    if (m_sandboxVideoPlayer) {
                        m_sandboxVideoPlayer->pbvpStop();
                        m_sandboxVideoPlayer->pbvpUnloadVideo();
                        delete m_sandboxVideoPlayer;
                        m_sandboxVideoPlayer = nullptr;
                        m_sandboxVideoSpriteId = NOSPRITE;
                        m_sandboxVideoLoaded = false;
                    }
                    // Reset fade state so stale flags don't carry over
                    m_videoFadingIn = false;
                    m_videoFadingOut = false;
                    m_videoFadeStartTick = 0;
                    
                    // Clean up sandbox ejector device before exiting
                    if (m_simpleFlipEjector) {
                        m_simpleFlipEjector->pbdEnable(false);
                        m_simpleFlipEjector->pbdInit();
                        m_simpleFlipEjector = nullptr;  // Will be deleted by pbeClearDevices
                    }
                    
                    // Clear all devices when exiting sandbox
                    pbeClearDevices();
                    
                    // Resume background music when exiting sandbox
                    m_soundSystem.pbsResumeMusic();
                    
                    m_mainState = PB_STARTMENU;
                    m_RestartMenu = true;
                }
                
                // Left Flipper - Test 1
                if (inputMessage.inputId == IDI_LFLIP) {
                    SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_LSLING, PB_ON, true);
                    SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_EJECT, PB_ON, true);
                }
                
                // Left Activate - Test 3 - Video Playback Test (Toggle fade in/out)
                if (inputMessage.inputId == IDI_LACTIVATE) {
                    if (m_sandboxVideoLoaded && m_sandboxVideoPlayer) {
                        pbvPlaybackState videoState = m_sandboxVideoPlayer->pbvpGetPlaybackState();
                        
                        if (videoState == PBV_STOPPED || videoState == PBV_FINISHED) {
                            // Start video playback with fade in
                            m_sandboxVideoPlayer->pbvpSetLooping(true);  // Enable looping
                            gfxSetTextureAlpha(m_sandboxVideoSpriteId, 0.0f);    // Start fully transparent
                            m_sandboxVideoPlayer->pbvpPlay();
                            
                            // Initialize fade in
                            m_videoFadingIn = true;
                            m_videoFadingOut = false;
                            m_videoFadeStartTick = GetTickCountGfx();
                        } else if (videoState == PBV_PLAYING) {
                            // Toggle between fade in and fade out
                            if (!m_videoFadingIn && !m_videoFadingOut) {
                                // Currently fully visible, start fade out
                                m_videoFadingOut = true;
                                m_videoFadingIn = false;
                                m_videoFadeStartTick = GetTickCountGfx();
                            } else if (m_videoFadingOut) {
                                // Currently fading out, reverse to fade in
                                m_videoFadingIn = true;
                                m_videoFadingOut = false;
                                m_videoFadeStartTick = GetTickCountGfx();
                            } else if (m_videoFadingIn) {
                                // Currently fading in, reverse to fade out
                                m_videoFadingOut = true;
                                m_videoFadingIn = false;
                                m_videoFadeStartTick = GetTickCountGfx();
                            }
                        }
                    }
                }
                
                // Right Activate - Cycle through: static bind pose, then each animation clip.
                // State 0 = static. State 1..N = clip index 0..N-1. Wraps back to static.
                if (inputMessage.inputId == IDI_RACTIVATE) {
                    if (m_sandboxWingLoaded) {
                        auto wingClipNames = pb3dListAnimClips(m_sandboxWingModelId);
                        int clipCount = (int)wingClipNames.size();

                        // Advance state
                        m_sandboxWingTestState++;
                        if (m_sandboxWingTestState > clipCount) m_sandboxWingTestState = 0;

                        if (m_sandboxWingTestState == 0) {
                            // Static bind-pose
                            m_sandboxWingRotY = 0.0f;
                            pb3dStopAnimClip(m_sandboxWingInstance);
                            pb3dSetInstanceRotation(m_sandboxWingInstance, -75.0f, 0.0f, 0.0f);
                            pbeSendConsole("Wing: static bind pose");
                        } else {
                            // Animated — clip index is state-1
                            int clipIdx = m_sandboxWingTestState - 1;
                            std::string clipName = (clipIdx < clipCount) ? wingClipNames[clipIdx] : "?";
                            pb3dSetInstanceRotation(m_sandboxWingInstance, -90.0f, 0.0f, -45.0f);
                            pb3dPlayAnimClip(m_sandboxWingInstance, clipIdx, true);
                        }
                    }
                }
            }
        break;
        }
        
        case PB_SIMPLEFLIPMODE: {
            // Simple Flip Mode - Just handle Start button to exit
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                if (inputMessage.inputId == IDI_START) {
                    // Destroy the sandbox ejector
                    if (m_simpleFlipEjector) {
                        m_simpleFlipEjector->pbdEnable(false);
                        m_simpleFlipEjector->pbdInit();
                        m_simpleFlipEjector = nullptr;  // Will be deleted by pbeClearDevices
                    }

                    // Turn off all gameplay indicator lights
                    SendOutputMsg(PB_OMSG_GENERIC_IO, IDO_STARTLED,   PB_OFF, false);
                    SendOutputMsg(PB_OMSG_LED,        IDO_LSLINGLED,  PB_OFF, false);
                    SendOutputMsg(PB_OMSG_LED,        IDO_RSLINGLED,  PB_OFF, false);
                    SendOutputMsg(PB_OMSG_LED,        IDO_LINLANELED, PB_OFF, false);
                    SendOutputMsg(PB_OMSG_LED,        IDO_RINLANELED, PB_OFF, false);
                    SendOutputMsg(PB_OMSG_LED,        IDO_SAVELED,    PB_OFF, false);

                    // Disable auto outputs
                    SetAutoOutputEnable(false);
                    
                    // Restore overlay state to what it was before entering
                    if (!m_OverlayWasOnBeforeSimpleFlip) {
                        m_EnableOverlay = false;
                    }
                    
                    // Return to main menu
                    m_mainState = PB_STARTMENU;
                    m_RestartMenu = true;
                }
            }
        break;
        }
        
        case PB_HIGHSCORES: {
            if (inputMessage.inputMsg == PB_IMSG_BUTTON && inputMessage.inputState == PB_ON) {
                if (inputMessage.inputId == IDI_START) {
                    m_mainState = PB_STARTMENU;
                    m_RestartMenu = true;
                }
            }
        break;
        }

        default: break;
    }
    if (m_mainState == PB_STARTMENU && !m_preGamePresetApplied) {
        pbeApplyLightPreset("pregame");
        m_preGamePresetApplied = true;
    } else if (m_mainState == PB_PLAYGAME || m_mainState == PB_TESTSANDBOX ||
               m_mainState == PB_SIMPLEFLIPMODE) {
        m_preGamePresetApplied = false;
    }
    if (m_mainState == PB_PLAYGAME && previousMainState != PB_PLAYGAME)
        m_tablePresetInitialized = false;
}

// Scans the I2C bus for all known peripheral device types and populates member variables.
// Must be called after wiringPiSetupPinType(). Results stored in m_numIOChips, m_numLEDChips,
// m_numAmpDevices, m_IOChipAddresses, m_LEDChipAddresses, m_ampAddress, and the three console strings.
void PBEngine::pbeScanI2CBus()
{
#ifdef ENABLE_PINBALL_HARDWARE

    // Helper lambda: build a "devices" substring like "(0) 0x20, (1) 0x21"
    // or "WARNING: No Devices found" if the count is zero
    auto buildDeviceList = [](uint8_t* addrs, int count) -> std::string {
        if (count == 0) return "WARNING: No Devices found";
        std::string s;
        char buf[32];
        for (int i = 0; i < count; i++) {
            if (i > 0) s += ", ";
            snprintf(buf, sizeof(buf), "(%d) 0x%02X", i, addrs[i]);
            s += buf;
        }
        return s;
    };

    // --- IO Expanders (TCA9555) ---
    m_numIOChips = 0;
    for (int i = 0; i < PB_ADD_IO_SCAN_COUNT && m_numIOChips < MAX_IO_CHIPS; i++) {
        uint8_t addr = (uint8_t)(PB_ADD_IO_BASE + i);
        int fd = wiringPiI2CSetup(addr);
        if (fd >= 0) {
            int result = wiringPiI2CReadReg8(fd, 0x00);
            if (result >= 0) {
                m_IOChipAddresses[m_numIOChips++] = addr;
            }
            close(fd);  // Close probe fd; chip constructors open their own
        }
    }
    for (int i = 0; i < m_numIOChips; i++)
        m_IOChip[i] = IODriverDebounce(m_IOChipAddresses[i], 0xFF, 1);

    // --- LED Drivers (TLC59116) ---
    m_numLEDChips = 0;
    for (int i = 0; i < PB_ADD_LED_SCAN_COUNT && m_numLEDChips < MAX_LED_CHIPS; i++) {
        uint8_t addr = (uint8_t)(PB_ADD_LED_BASE + i);
        if (addr == PB_ADD_LED_ALLCALL) continue;  // Skip All-Call address
        int fd = wiringPiI2CSetup(addr);
        if (fd >= 0) {
            int result = wiringPiI2CReadReg8(fd, 0x00);
            if (result >= 0) {
                m_LEDChipAddresses[m_numLEDChips++] = addr;
            }
            close(fd);  // Close probe fd; chip constructors open their own
        }
    }
    for (int i = 0; i < m_numLEDChips; i++)
        m_LEDChip[i] = LEDDriver(m_LEDChipAddresses[i]);

    // --- Amplifier (MAX9744) ---
    m_numAmpDevices = 0;
    m_ampAddress    = 0;
    for (int i = 0; i < PB_AMP_SCAN_COUNT; i++) {
        uint8_t addr = (uint8_t)(PB_I2C_AMPLIFIER_BASE + i);
        int fd = wiringPiI2CSetup(addr);
        if (fd >= 0) {
            int result = wiringPiI2CRead(fd);
            if (result >= 0) {
                m_ampAddress    = addr;
                m_numAmpDevices = 1;
                close(fd);  // Close probe fd; AmpDriver constructor opens its own
                break;
            }
            close(fd);  // Close probe fd for non-matching device
        }
    }
    if (m_numAmpDevices > 0)
        m_ampDriver = AmpDriver(m_ampAddress);

    // --- Build and send console strings ---
    char ampBuf[32] = {0};
    if (m_numAmpDevices > 0)
        snprintf(ampBuf, sizeof(ampBuf), "(0) 0x%02X", m_ampAddress);

    m_scanIOConsoleLine  = "IO (TCA9555): "  + buildDeviceList(m_IOChipAddresses,  m_numIOChips);
    m_scanLEDConsoleLine = "LED (TLC59116): " + buildDeviceList(m_LEDChipAddresses, m_numLEDChips);
    m_scanAmpConsoleLine = "Amp (MAX9744): "  + (m_numAmpDevices > 0 ? std::string(ampBuf) : "WARNING: No Devices found");

#else
    // Non-hardware (Windows / simulation): assume all MAX devices present with default addresses
    m_numIOChips    = MAX_IO_CHIPS;
    m_numLEDChips   = MAX_LED_CHIPS;
    m_numAmpDevices = 1;
    for (int i = 0; i < MAX_IO_CHIPS;  i++) { m_IOChipAddresses[i]  = (uint8_t)(PB_ADD_IO_BASE  + i); m_IOChip[i]  = IODriverDebounce(m_IOChipAddresses[i],  0xFF, 1); }
    {
        int ledIdx = 0;
        for (int i = 0; i < PB_ADD_LED_SCAN_COUNT && ledIdx < MAX_LED_CHIPS; i++) {
            uint8_t addr = (uint8_t)(PB_ADD_LED_BASE + i);
            if (addr == PB_ADD_LED_ALLCALL) continue;  // Skip All-Call address, same as hardware scan
            m_LEDChipAddresses[ledIdx] = addr;
            m_LEDChip[ledIdx] = LEDDriver(addr);
            ledIdx++;
        }
        m_numLEDChips = ledIdx;
    }
    m_ampAddress = PB_I2C_AMPLIFIER_BASE;
    m_ampDriver  = AmpDriver(m_ampAddress);

    pbeSendConsole("RasPin: I2C scan: Hardware not present - peripheral scan skipped, using simulated devices");

    m_scanIOConsoleLine  = "IO (TCA9555): Simulated";
    m_scanLEDConsoleLine = "LED (TLC59116): Simulated";
    m_scanAmpConsoleLine = "Amp (MAX9744): Simulated";
#endif // ENABLE_PINBALL_HARDWARE

    pbeSendConsole("RasPin: I2C scan - " + m_scanIOConsoleLine);
    pbeSendConsole("RasPin: I2C scan - " + m_scanLEDConsoleLine);
    pbeSendConsole("RasPin: I2C scan - " + m_scanAmpConsoleLine);
}

// Function checks the input / output structures for errors and if Raspberry Pi, sets up the GPIO pins
bool PBEngine::pbeSetupIO()
{
    std::string animationConfigError;
    m_lightAnimationsValid = PBValidateLightConfigFile(
            "src/user/light_animations.json", g_LightAnimationsConfigBytes,
            g_LightAnimationsConfigSize, g_LightAnimationsConfigPresent, animationConfigError);
    if (!m_lightAnimationsValid) {
        pbeSendConsole("RasPin: ERROR: " + animationConfigError);
        m_PassSelfTest = false;
    } else if (!PBValidateLightConfigFile(
                   "src/user/io_definitions.json", g_LightAnimationsIOBytes,
                   g_LightAnimationsIOSize, true, animationConfigError)) {
        pbeSendConsole("RasPin: ERROR: " + animationConfigError);
        m_lightAnimationsValid = false;
        m_PassSelfTest = false;
    } else if (!g_LightAnimationsConfigPresent) {
        pbeSendConsole("RasPin: INFO: No light animation configuration; using empty definitions");
    }
    std::string neoPixelConfigError;
    const bool neoPixelConfigValid = PBValidateLightConfigFile(
        "src/user/neopixels.json", g_NeoPixelConfigBytes, g_NeoPixelConfigSize,
        g_NeoPixelConfigPresent, neoPixelConfigError);
    if (!neoPixelConfigValid) {
        pbeSendConsole("RasPin: ERROR: " + neoPixelConfigError);
        m_PassSelfTest = false;
    }

    // Scan I2C bus first to discover which chips are present and assign chip objects
    #ifdef ENABLE_PINBALL_HARDWARE
    wiringPiSetupPinType(WPI_PIN_BCM);
    #endif // ENABLE_PINBALL_HARDWARE
    g_PBEngine.pbeScanI2CBus();

    // Validation checks for input/output definitions
    // These checks verify the configuration is valid after initialization
    g_PBEngine.pbeSendConsole("RasPin: Validating I/O configuration");
    {
        int raspiInputs = 0, stdInputs = 0;
        for (int i = 0; i < NUM_INPUTS; i++) {
            if (g_inputDef[i].boardType == PB_RASPI) raspiInputs++;
            else if (g_inputDef[i].boardType == PB_IO) stdInputs++;
        }
        g_PBEngine.pbeSendConsole("RasPin: Total Inputs: " + std::to_string(NUM_INPUTS) +
            " (" + std::to_string(raspiInputs) + " RasPi, " + std::to_string(stdInputs) + " STD)");
    }
    {
        int raspiOutputs = 0, stdOutputs = 0, ledOutputs = 0;
        for (int i = 0; i < NUM_OUTPUTS; i++) {
            if (g_outputDef[i].boardType == PB_RASPI) raspiOutputs++;
            else if (g_outputDef[i].boardType == PB_IO) stdOutputs++;
            else if (g_outputDef[i].boardType == PB_LED) ledOutputs++;
        }
        g_PBEngine.pbeSendConsole("RasPin: Total Outputs: " + std::to_string(NUM_OUTPUTS) +
            " (" + std::to_string(raspiOutputs) + " RasPi, " + std::to_string(stdOutputs) + " STD, " + std::to_string(ledOutputs) + " LED)");
    }
    {
        // Collect unique NeoPixel board indices from output definitions
        std::set<int> neoPixelIndices;
        for (int i = 0; i < NUM_OUTPUTS; i++) {
            if (g_outputDef[i].boardType == PB_NEOPIXEL)
                neoPixelIndices.insert(g_outputDef[i].boardIndex);
        }
        unsigned int numNeoPixelStrings = (unsigned int)neoPixelIndices.size();
        unsigned int numNeoPixelSizes = sizeof(g_NeoPixelSize) / sizeof(g_NeoPixelSize[0]);
        std::string neoDetail = "";
        for (int idx : neoPixelIndices) {
            if (!neoDetail.empty()) neoDetail += ", ";
            unsigned int ledCount = (idx < (int)numNeoPixelSizes) ? g_NeoPixelSize[idx] : 0;
            neoDetail += "String " + std::to_string(idx) + ": " + std::to_string(ledCount) + " LEDs";
            if (neoPixelConfigValid && idx >= 0 && idx < static_cast<int>(numNeoPixelSizes)) {
                if (g_NeoPixelDefaultLength[idx])
                    pbeSendConsole("RasPin: INFO: NeoPixel chain " + std::to_string(idx) +
                                   " uses default length " + std::to_string(ledCount));
                for (unsigned int pixel = 0; pixel < ledCount; ++pixel) {
                    const PBNeoPixelDefinition& def = g_NeoPixelDefinitions[idx][pixel];
                    if (def.defaultId || def.defaultName) {
                        pbeSendConsole("RasPin: INFO: NeoPixel chain " + std::to_string(idx) +
                            " pixel " + std::to_string(pixel) + " uses default " +
                            (def.defaultId && def.defaultName ? "ID and name" :
                             def.defaultId ? "ID" : "name"));
                    }
                }
            }
        }
        g_PBEngine.pbeSendConsole("RasPin: NeoPixel Strings: " + std::to_string(numNeoPixelStrings) +
            (neoDetail.empty() ? "" : " (" + neoDetail + ")"));
    }

    // Check for duplicate board/pin assignments in inputs
    for (int i = 0; i < NUM_INPUTS; i++) {
        for (int j = i + 1; j < NUM_INPUTS; j++) {
            if (g_inputDef[i].boardType == g_inputDef[j].boardType && 
                g_inputDef[i].boardIndex == g_inputDef[j].boardIndex && 
                g_inputDef[i].pin == g_inputDef[j].pin) {
                std::string boardName = (g_inputDef[i].boardType == PB_RASPI) ? "RASPI" : 
                                       (g_inputDef[i].boardType == PB_IO) ? "IO" : "UNKNOWN";
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Duplicate input pin assignment - " + 
                    g_inputDef[i].inputName + " and " + g_inputDef[j].inputName + 
                    " both use " + boardName + " board " + std::to_string(g_inputDef[i].boardIndex) + 
                    " pin " + std::to_string(g_inputDef[i].pin));
                g_PBEngine.m_PassSelfTest = false;
            }
        }
    }
    
    // Check for invalid board type configurations in inputs
    for (int i = 0; i < NUM_INPUTS; i++) {
        // LED boards cannot be inputs
        if (g_inputDef[i].boardType == PB_LED) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Input " + g_inputDef[i].inputName + 
                " (index " + std::to_string(i) + ") is configured as PB_LED - LED boards are output-only!");
            g_PBEngine.m_PassSelfTest = false;
        }
        // NeoPixel boards cannot be inputs
        if (g_inputDef[i].boardType == PB_NEOPIXEL) {
            g_PBEngine.pbeSendConsole("RasPin: ERROR: Input " + g_inputDef[i].inputName + 
                " (index " + std::to_string(i) + ") is configured as PB_NEOPIXEL - NeoPixels are output-only!");
            g_PBEngine.m_PassSelfTest = false;
        }
    }

    // Check for duplicate board/pin assignments in outputs
    for (int i = 0; i < NUM_OUTPUTS; i++) {
        for (int j = i + 1; j < NUM_OUTPUTS; j++) {
            if (g_outputDef[i].boardType == g_outputDef[j].boardType && 
                g_outputDef[i].boardIndex == g_outputDef[j].boardIndex && 
                g_outputDef[i].pin == g_outputDef[j].pin) {
                std::string boardName = (g_outputDef[i].boardType == PB_RASPI) ? "RASPI" : 
                                       (g_outputDef[i].boardType == PB_IO) ? "IO" :
                                       (g_outputDef[i].boardType == PB_LED) ? "LED" :
                                       (g_outputDef[i].boardType == PB_NEOPIXEL) ? "NEOPIXEL" : "UNKNOWN";
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Duplicate output pin assignment - " + 
                    g_outputDef[i].outputName + " and " + g_outputDef[j].outputName + 
                    " both use " + boardName + " board " + std::to_string(g_outputDef[i].boardIndex) + 
                    " pin " + std::to_string(g_outputDef[i].pin));
                g_PBEngine.m_PassSelfTest = false;
            }
        }
    }
    
    // Check for conflicting pin usage between inputs and outputs on same board/pin
    for (int i = 0; i < NUM_INPUTS; i++) {
        for (int j = 0; j < NUM_OUTPUTS; j++) {
            // Only check boards that support both input and output (RASPI and IO)
            if ((g_inputDef[i].boardType == PB_RASPI || g_inputDef[i].boardType == PB_IO) &&
                g_inputDef[i].boardType == g_outputDef[j].boardType &&
                g_inputDef[i].boardIndex == g_outputDef[j].boardIndex &&
                g_inputDef[i].pin == g_outputDef[j].pin) {
                std::string boardName = (g_inputDef[i].boardType == PB_RASPI) ? "RASPI" : "IO";
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Pin conflict - Input " + g_inputDef[i].inputName + 
                    " and output " + g_outputDef[j].outputName + " both use " + boardName + 
                    " board " + std::to_string(g_inputDef[i].boardIndex) + 
                    " pin " + std::to_string(g_inputDef[i].pin) + 
                    " - a pin cannot be both input and output!");
                g_PBEngine.m_PassSelfTest = false;
            }
        }
    }

    // Loop through each of the inputs and program the GPIOs and setup the debounce class for each input
     g_PBEngine.pbeSendConsole("RasPin: Intializing Inputs");

    // Set up inputs
    for (int i = 0; i < NUM_INPUTS; i++) {
        if (g_inputDef[i].boardType == PB_RASPI){
            #ifdef ENABLE_PINBALL_HARDWARE
                cDebounceInput debounceInput(g_inputDef[i].pin, g_inputDef[i].debounceTimeMS, true, true);
                g_PBEngine.m_inputPiMap.emplace(i, debounceInput);  // Use array index as ID
            #endif
        }
        else if (g_inputDef[i].boardType == PB_IO) {
            // Configure the pin as input on the appropriate IO chip
            if (g_inputDef[i].boardIndex < g_PBEngine.m_numIOChips) {
                g_PBEngine.m_IOChip[g_inputDef[i].boardIndex].ConfigurePin(g_inputDef[i].pin, PB_INPUT);
                g_PBEngine.m_IOChip[g_inputDef[i].boardIndex].SetPinDebounceTime(g_inputDef[i].pin, g_inputDef[i].debounceTimeMS);
            } else {
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Input " + g_inputDef[i].inputName + 
                    " references IO board " + std::to_string(g_inputDef[i].boardIndex) + 
                    " which exceeds discovered IO chip count (" + std::to_string(g_PBEngine.m_numIOChips) + ")");
                g_PBEngine.m_PassSelfTest = false;
            }
        }
    }

    // Repeat for outputs - key point - "ON" is always active LOW output by design.
     g_PBEngine.pbeSendConsole("RasPin: Intializing Outputs");

    for (int i = 0; i < NUM_OUTPUTS; i++) {
        if (g_outputDef[i].boardType == PB_RASPI){
            #ifdef ENABLE_PINBALL_HARDWARE
                pinMode(g_outputDef[i].pin, OUTPUT);
                if (g_outputDef[i].lastState == PB_ON) {
                    digitalWrite(g_outputDef[i].pin,LOW);
                } else {
                    digitalWrite(g_outputDef[i].pin,HIGH);
                }
            #endif
        }
        else if (g_outputDef[i].boardType == PB_IO) {
            // Configure the pin as output on the appropriate IO chip
            if (g_outputDef[i].boardIndex < g_PBEngine.m_numIOChips) {
                g_PBEngine.m_IOChip[g_outputDef[i].boardIndex].ConfigurePin(g_outputDef[i].pin, PB_OUTPUT);    
                g_PBEngine.m_IOChip[g_outputDef[i].boardIndex].StageOutputPin(g_outputDef[i].pin, g_outputDef[i].lastState);  // Initialize to HIGH
            } else {
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Output " + g_outputDef[i].outputName + 
                    " references IO board " + std::to_string(g_outputDef[i].boardIndex) + 
                    " which exceeds discovered IO chip count (" + std::to_string(g_PBEngine.m_numIOChips) + ")");
                g_PBEngine.m_PassSelfTest = false;
            }
        }
        else if (g_outputDef[i].boardType == PB_LED) {
            // Configure the LED on the appropriate LED chip
            if (g_outputDef[i].boardIndex < g_PBEngine.m_numLEDChips) {
                g_PBEngine.m_LEDChip[g_outputDef[i].boardIndex].StageLEDControl(
                    false, g_outputDef[i].pin, g_outputDef[i].lastState == PB_ON ? LEDOn : LEDOff);
            } else {
                g_PBEngine.pbeSendConsole("RasPin: ERROR: Output " + g_outputDef[i].outputName + 
                    " references LED board " + std::to_string(g_outputDef[i].boardIndex) + 
                    " which exceeds discovered LED chip count (" + std::to_string(g_PBEngine.m_numLEDChips) + ")");
                g_PBEngine.m_PassSelfTest = false;
            }
        }
        else if (g_outputDef[i].boardType == PB_NEOPIXEL) {
            // Initialize NeoPixel driver if not already created for this boardIndex
            int boardIndex = g_outputDef[i].boardIndex;
            if (!neoPixelConfigValid) continue;
            if (boardIndex < 0 || static_cast<unsigned int>(boardIndex) >=
                    sizeof(g_NeoPixelSize) / sizeof(g_NeoPixelSize[0])) {
                pbeSendConsole("RasPin: ERROR: NeoPixel output " + g_outputDef[i].outputName +
                               " references an unsupported chain " + std::to_string(boardIndex));
                m_PassSelfTest = false;
                continue;
            }
            if (g_PBEngine.m_NeoPixelDriverMap.find(boardIndex) == g_PBEngine.m_NeoPixelDriverMap.end()) {
                // Create NeoPixel driver with index and SPI buffer - it will look up pin and LED count automatically
                g_PBEngine.m_NeoPixelDriverMap.emplace(std::piecewise_construct,
                    std::forward_as_tuple(boardIndex),
                    std::forward_as_tuple(boardIndex, g_NeoPixelSPIBufferArray[boardIndex]));
                
                // Initialize GPIO for this NeoPixel driver
                g_PBEngine.m_NeoPixelDriverMap.at(boardIndex).InitializeGPIO();
                // Stage initial black (off) state for all LEDs
                g_PBEngine.m_NeoPixelDriverMap.at(boardIndex).StageNeoPixelAll(0, 0, 0);  
            }
        }
    }

    // Send all staged changes to IO and LED chips
    g_PBEngine.pbeSendConsole("RasPin: Sending programmed outputs to pins (LED and IO)");

    #ifdef ENABLE_PINBALL_HARDWARE
        SendAllStagedIO();
        SendAllStagedLED();
        SendAllStagedNeoPixels();
    #endif

    // Hardware validation checks (only do this for actual Raspberry Pi HW)

    #ifdef ENABLE_PINBALL_HARDWARE
    g_PBEngine.pbeSendConsole("RasPin: Verifying HW LED and IO Setup");
    
    // Check LEDDriver MODE1 registers - bit 4 should be 0 (normal operation)
    for (int i = 0; i < g_PBEngine.m_numLEDChips; i++) {
        uint8_t mode1 = g_PBEngine.m_LEDChip[i].ReadModeRegister(1);
        if ((mode1 & 0x10) != 0) {  // Check bit 4
            uint8_t address = g_PBEngine.m_LEDChip[i].GetAddress();
            g_PBEngine.pbeSendConsole("RasPin: ERROR: LED chip " + std::to_string(i) + " (address 0x" + std::to_string(address) + ") not detected");
            g_PBEngine.m_PassSelfTest = false;
        }
    }
    
    // Check IODriver POLARITY_PORT0 registers - should return 0x00 (normal polarity)
    for (int i = 0; i < g_PBEngine.m_numIOChips; i++) {
        uint8_t polarity0 = g_PBEngine.m_IOChip[i].ReadPolarityPort(0);
        if (polarity0 != 0x00) {  // Should be 0x00, not 0xFF
            uint8_t address = g_PBEngine.m_IOChip[i].GetAddress();
            g_PBEngine.pbeSendConsole("RasPin: ERROR: IO chip " + std::to_string(i) + " (address 0x" + std::to_string(address) + ") not detected");
            g_PBEngine.m_PassSelfTest = false;
        }
    }
    #endif // ENABLE_PINBALL_HARDWARE

    // Setup and verify the amplifier (amplifier not found is a warning only - does not block table start)
    g_PBEngine.pbeSendConsole("RasPin: Initializing amplifier");
    g_PBEngine.m_ampDriver.SetVolume(0);  
    
    if (!g_PBEngine.m_ampDriver.IsConnected()) {
        uint8_t address = g_PBEngine.m_ampDriver.GetAddress();
        g_PBEngine.pbeSendConsole("RasPin: WARNING: Amplifier (address 0x" + std::to_string(address) + ") not detected - audio will not work");
        // Note: amplifier missing does NOT set m_PassSelfTest = false; table can still start without audio
    } 
    
    return (g_PBEngine.m_PassSelfTest);
}

// Function to create and queue an output message
void PBEngine::SendOutputMsg(PBOutputMsg outputMsg, unsigned int outputId, PBPinState outputState, bool usePulse, stOutputOptions* options)
{
    stOutputMessage outputMessage;
    outputMessage.outputMsg = outputMsg;
    outputMessage.outputId = outputId;
    outputMessage.outputState = outputState;
    outputMessage.usePulse = usePulse;
    outputMessage.sentTick = GetTickCountGfx();
    
    // Copy options data if provided, otherwise mark as not having options
    if (options != nullptr) {
        outputMessage.optionsCopy = *options;  // Copy the data
        outputMessage.options = &outputMessage.optionsCopy;  // Point to our copy
        outputMessage.hasOptions = true;
    } else {
        outputMessage.options = nullptr;
        outputMessage.hasOptions = false;
    }
    
    // Lock the output queue mutex and add the message
    // std::lock_guard<std::mutex> lock(m_outputQMutex);
    m_outputQueue.push(outputMessage);
}

// Function to send RGB color messages to three separate LED outputs - makes it RGB LEDs to be a single call
// Specify which output IDs to use for the outputs and then set them by color enum
void PBEngine::SendRGBMsg(unsigned int redId, unsigned int greenId, unsigned int blueId, PBLEDColor color, PBPinState outputState, bool usePulse, stOutputOptions* options)
{
    // Determine the state for each color channel based on the requested color
    PBPinState redState = PB_OFF;
    PBPinState greenState = PB_OFF;
    PBPinState blueState = PB_OFF;
    
    // Set the appropriate color channels based on the color enum
    switch (color) {
        case PB_LEDRED:     redState = outputState; break;
        case PB_LEDGREEN:   greenState = outputState; break;
        case PB_LEDBLUE:    blueState = outputState; break;
        case PB_LEDWHITE:   redState = greenState = blueState = outputState; break;
        case PB_LEDPURPLE:  redState = blueState = outputState; break;
        case PB_LEDYELLOW:  redState = greenState = outputState; break;
        case PB_LEDCYAN:    greenState = blueState = outputState; break;
        default:            break; // Unknown color, turn all off
    }
    
    // If outputState is PB_OFF, override all colors to be off regardless of enum
    if (outputState == PB_OFF) {
        redState = greenState = blueState = PB_OFF;
    }
    
    // Send messages to each color channel
    // Red channel
    SendOutputMsg(PB_OMSG_LED, redId, redState, usePulse, options);
    
    // Green channel  
    SendOutputMsg(PB_OMSG_LED, greenId, greenState, usePulse, options);
    
    // Blue channel
    SendOutputMsg(PB_OMSG_LED, blueId, blueState, usePulse, options);
}

void PBEngine::SendLightMsg(unsigned int chainOutputId, unsigned int lightId, uint32_t argb) {
    stOutputOptions options{};
    options.lightId = lightId;
    options.lightMain = argb;
    SendOutputMsg(PB_OMSG_LIGHT_SET, chainOutputId, PB_ON, false, &options);
}

void PBEngine::SendOutputLightMsg(unsigned int outputId, uint32_t argb) {
    SendLightMsg(outputId, PB_OUTPUT_LIGHT, argb);
}

void PBEngine::SendLightBlinkMsg(unsigned int chainOutputId, unsigned int lightId,
                                 uint32_t mainArgb, uint32_t alternateArgb,
                                 unsigned int mainMs, unsigned int alternateMs) {
    stOutputOptions options{};
    options.lightId = lightId;
    options.lightMain = mainArgb;
    options.lightAlternate = alternateArgb;
    options.onBlinkMS = mainMs;
    options.offBlinkMS = alternateMs;
    SendOutputMsg(PB_OMSG_LIGHT_BLINK, chainOutputId, PB_ON, false, &options);
}

void PBEngine::SendSeqMsg(const LEDSequence* sequence, const uint16_t* mask, PBSequenceLoopMode loopMode, PBPinState outputState)
{
    if (outputState == PB_ON) {
        if (!sequence || !mask) {
            pbeSendConsole("RasPin: ERROR: LED sequence and mask are required");
            return;
        }
        // Set up sequence options
        stOutputOptions seqOptions;
        seqOptions.loopMode = loopMode;
        seqOptions.setLEDSequence = sequence;
        
        // Copy the mask for all LED chips
        for (int i = 0; i < MAX_LED_CHIPS; i++) {
            seqOptions.activeLEDMask[i] = mask[i];
        }
        
        // Send the sequence start message
        SendOutputMsg(PB_OMSG_LED_SEQUENCE, 0, PB_ON, false, &seqOptions);
    }
    else {
        // Send the sequence stop message
        SendOutputMsg(PB_OMSG_LED_SEQUENCE, 0, PB_OFF, false);
    }
}

// Send NeoPixel message to set all LEDs in a chain to specific RGB values
void PBEngine::SendNeoPixelAllMsg(unsigned int neoPixelId, uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness)
{
    // Set up NeoPixel options with RGB values and brightness
    stOutputOptions neoOptions;
    neoOptions.neoPixelRed = red;
    neoOptions.neoPixelGreen = green;
    neoOptions.neoPixelBlue = blue;
    neoOptions.brightness = brightness;
    neoOptions.neoPixelIndex = ALLNEOPIXELS;  // ALLNEOPIXELS means all pixels
    
    // Send the message - the processing will set all LEDs to these RGB values scaled by brightness
    // NeoPixels are always "on" when a message is sent - use black (0,0,0) to turn off
    SendOutputMsg(PB_OMSG_NEOPIXEL, neoPixelId, PB_ON, false, &neoOptions);
}

// Helper function to convert PBLEDColor enum to RGB values
void PBEngine::ConvertColorToRGB(PBLEDColor color, uint8_t& red, uint8_t& green, uint8_t& blue)
{
    // Initialize to 0 (off/black)
    red = green = blue = 0;
    
    // Map color enum to full brightness RGB (0 or 255)
    // Note: Use a color enum with all zeros (or call the RGB version with 0,0,0) to turn off
    switch (color) {
        case PB_LEDRED:     red = 255; break;
        case PB_LEDGREEN:   green = 255; break;
        case PB_LEDBLUE:    blue = 255; break;
        case PB_LEDWHITE:   red = green = blue = 255; break;
        case PB_LEDPURPLE:  red = blue = 255; break;
        case PB_LEDYELLOW:  red = green = 255; break;
        case PB_LEDCYAN:    green = blue = 255; break;
        default:            break; // Unknown color, all stay at 0 (off/black)
    }
}

// Send NeoPixel message to set all LEDs in a chain to a specific color (enum)
void PBEngine::SendNeoPixelAllMsg(unsigned int neoPixelId, PBLEDColor color, uint8_t brightness)
{
    // Convert color enum to RGB values
    uint8_t red = 0, green = 0, blue = 0;
    ConvertColorToRGB(color, red, green, blue);
    
    // Call the RGB version with brightness
    SendNeoPixelAllMsg(neoPixelId, red, green, blue, brightness);
}

// Send NeoPixel message to set a single LED in a chain to specific RGB values
void PBEngine::SendNeoPixelSingleMsg(unsigned int neoPixelId, unsigned int pixelIndex, uint8_t red, uint8_t green, uint8_t blue, uint8_t brightness)
{
    // Set up NeoPixel options with RGB values, brightness, and pixel index
    stOutputOptions neoOptions;
    neoOptions.neoPixelRed = red;
    neoOptions.neoPixelGreen = green;
    neoOptions.neoPixelBlue = blue;
    neoOptions.brightness = brightness;
    neoOptions.neoPixelIndex = pixelIndex;  // Use 0-based index directly (9999 means all pixels)
    
    // Send the message - the processing will set the specific LED to these RGB values scaled by brightness
    SendOutputMsg(PB_OMSG_NEOPIXEL, neoPixelId, PB_ON, false, &neoOptions);
}

// Send NeoPixel message to set a single LED in a chain to a specific color (enum)
void PBEngine::SendNeoPixelSingleMsg(unsigned int neoPixelId, unsigned int pixelIndex, PBLEDColor color, uint8_t brightness)
{
    // Convert color enum to RGB values
    uint8_t red = 0, green = 0, blue = 0;
    ConvertColorToRGB(color, red, green, blue);
    
    // Call the RGB version with brightness
    SendNeoPixelSingleMsg(neoPixelId, pixelIndex, red, green, blue, brightness);
}

// Function to set or unset autoOutput for an input by ID
bool PBEngine::SetAutoOutput(unsigned int id, bool autoOutputEnabled)
{
    // id is the array index - no bounds check needed, arrays are pre-validated
    g_inputDef[id].autoOutput = autoOutputEnabled;
    return true;
}
//==============================================================================
// Device Management Functions
//==============================================================================

// Add a device to the device vector
void PBEngine::pbeAddDevice(PBDevice* device) {
    if (device != nullptr) {
        m_devices.push_back(device);
    }
}

// Clear all devices and free memory
void PBEngine::pbeClearDevices() {
    for (auto device : m_devices) {
        if (device != nullptr) {
            delete device;
        }
    }
    m_devices.clear();
}

// Execute all registered devices
void PBEngine::pbeExecuteDevices() {
    for (auto device : m_devices) {
        if (device != nullptr) {
            device->pbdExecute();
        }
    }
}

//==============================================================================
// Timer Functions
//==============================================================================

// Set the watchdog timer with a duration in milliseconds
// When the timer expires, an input message with PB_IMSG_TIMER will be sent
// with the inputId set to WATCHDOGTIMER_ID (0)
// This is a dedicated timer that doesn't use the timer queue
bool PBEngine::pbeSetWatchdogTimer(unsigned int timerValueMS) {
    unsigned long currentTick = GetTickCountGfx();
    
    m_watchdogTimer.timerId = WATCHDOGTIMER_ID;
    m_watchdogTimer.durationMS = timerValueMS;
    m_watchdogTimer.startTickMS = currentTick;
    m_watchdogTimer.expireTickMS = currentTick + timerValueMS;
    
    return true;
}

// Set a timer with a user-supplied timer ID and duration in milliseconds
// When the timer expires, an input message with PB_IMSG_TIMER will be sent
// with the inputId set to the user-supplied timerId
// Returns true if timer was added successfully, false if limit reached or timerId is 0
bool PBEngine::pbeSetTimer(unsigned int timerId, unsigned int timerValueMS, bool repeat) {
    // Timer ID 0 is reserved for the watchdog timer
    if (timerId == WATCHDOGTIMER_ID) {
        return false;
    }
    
    unsigned long currentTick = GetTickCountGfx();
    
    // If a timer with this ID already exists, restart it in-place
    for (auto& entry : m_timerQueue) {
        if (entry.timerId == timerId) {
            entry.durationMS = timerValueMS;
            entry.startTickMS = currentTick;
            entry.expireTickMS = currentTick + timerValueMS;
            entry.repeat = repeat;
            return true;
        }
    }
    
    // Check if we've reached the maximum number of active timers
    if (m_timerQueue.size() >= MAX_TIMERS) {
        return false;
    }
    
    stTimerEntry timerEntry;
    timerEntry.timerId = timerId;
    timerEntry.durationMS = timerValueMS;
    timerEntry.startTickMS = currentTick;
    timerEntry.expireTickMS = currentTick + timerValueMS;
    timerEntry.repeat = repeat;
    
    // Note: Currently single-threaded, mutex locking not needed
    // std::lock_guard<std::mutex> lock(m_timerQMutex);
    m_timerQueue.push_back(timerEntry);
    return true;
}

// Process all timers, check for expired timers,
// and send input messages for any that have expired.
// Uses in-place vector processing to avoid per-frame allocations.
void PBEngine::pbeProcessTimers() {
    unsigned long currentTick = GetTickCountGfx();
    
    // Check watchdog timer first (timerId = 0)
    if (m_watchdogTimer.durationMS > 0 && currentTick >= m_watchdogTimer.expireTickMS) {
        // Watchdog timer has expired - send an input message
        stInputMessage inputMessage;
        inputMessage.inputMsg = PB_IMSG_TIMER;
        inputMessage.inputId = WATCHDOGTIMER_ID;
        inputMessage.inputState = PB_ON;
        inputMessage.sentTick = currentTick;
        
        m_inputQueue.push(inputMessage);
        
        // Clear the watchdog timer after it fires
        m_watchdogTimer.durationMS = 0;
        m_watchdogTimer.expireTickMS = 0;
    }
    
    // Early exit if no timers
    if (m_timerQueue.empty()) {
        return;
    }
    
    // Note: Currently single-threaded, mutex locking not needed
    // std::lock_guard<std::mutex> lock(m_timerQMutex);
    
    // Process all timers in-place, removing expired ones
    for (size_t i = 0; i < m_timerQueue.size(); ) {
        stTimerEntry& timerEntry = m_timerQueue[i];
        
        // Check if this timer has expired
        if (currentTick >= timerEntry.expireTickMS) {
            // Timer has expired - send an input message with the timer ID
            stInputMessage inputMessage;
            inputMessage.inputMsg = PB_IMSG_TIMER;
            inputMessage.inputId = timerEntry.timerId;
            inputMessage.inputState = PB_ON;
            inputMessage.sentTick = currentTick;
            
            m_inputQueue.push(inputMessage);
            
            // If this is a repeat timer, restart it in-place
            if (timerEntry.repeat) {
                timerEntry.startTickMS = currentTick;
                timerEntry.expireTickMS = currentTick + timerEntry.durationMS;
                ++i;  // Keep this entry, advance
            } else {
                // Remove by swapping with last element (order doesn't matter for timers)
                m_timerQueue[i] = m_timerQueue.back();
                m_timerQueue.pop_back();
                // Don't increment i - need to check the swapped element
            }
        } else {
            ++i;  // Timer still active, advance
        }
    }
}

// Check if a timer with the given ID exists and is not expired
// Returns true if the timer is active (exists and not expired), false otherwise
bool PBEngine::pbeTimerActive(unsigned int timerId) {
    unsigned long currentTick = GetTickCountGfx();
    
    // Check watchdog timer first (timerId = 0)
    if (timerId == WATCHDOGTIMER_ID) {
        return (m_watchdogTimer.durationMS > 0 && currentTick < m_watchdogTimer.expireTickMS);
    }
    
    // Search through all timers in the vector
    for (const auto& timerEntry : m_timerQueue) {
        if (timerEntry.timerId == timerId && currentTick < timerEntry.expireTickMS) {
            return true;
        }
    }
    
    return false;
}

// Remove a timer with the given ID if it exists
void PBEngine::pbeTimerStop(unsigned int timerId) {
    // Handle watchdog timer first (timerId = 0)
    if (timerId == WATCHDOGTIMER_ID) {
        m_watchdogTimer.durationMS = 0;
        m_watchdogTimer.expireTickMS = 0;
        return;
    }
    
    // Remove all timers matching the given ID
    m_timerQueue.erase(
        std::remove_if(m_timerQueue.begin(), m_timerQueue.end(),
            [timerId](const stTimerEntry& entry) { return entry.timerId == timerId; }),
        m_timerQueue.end());
}

// Stop all timers, and optionally stop the watchdog timer
void PBEngine::pbeTimerStopAll(bool stopWatchdog) {
    m_timerQueue.clear();
    
    // Stop the watchdog timer if requested
    if (stopWatchdog) {
        m_watchdogTimer.durationMS = 0;
        m_watchdogTimer.expireTickMS = 0;
    }
}

// Reload function to reset all engine screen load states
void PBEngine::pbeEngineReload() {
    m_defaultBackgroundLoaded = false;
    m_bootUpLoaded = false;
    m_startMenuLoaded = false;
    m_RestartMenu = true;
}

void PBEngine::pbeLightTestOriginal(unsigned int outputId) {
    struct State {
        int position = -1;
        bool movingUp = true;
        bool initialized = false;
        unsigned long lastTick = 0;
    };
    static std::map<unsigned int, State> states;
    State& state = states[outputId];
    const unsigned long tick = GetTickCountGfx();
    if (state.initialized && tick - state.lastTick < 100) return;
    state.initialized = true;
    state.lastTick = tick;
    const unsigned int board = g_outputDef[outputId].boardIndex;
    const auto driver = m_NeoPixelDriverMap.find(static_cast<int>(board));
    if (driver == m_NeoPixelDriverMap.end()) return;
    const int count = static_cast<int>(driver->second.GetNumLEDs());
    if (count == 0) return;
    if (state.movingUp) {
        if (++state.position >= count - 1) {
            state.position = count - 1;
            state.movingUp = false;
        }
    } else if (--state.position <= 0) {
        state.position = 0;
        state.movingUp = true;
    }
    SendNeoPixelAllMsg(outputId, PB_LEDBLUE, 32);
    for (int offset = -1; offset <= 1; ++offset) {
        const int position = state.position + offset;
        if (position >= 0 && position < count)
            SendNeoPixelSingleMsg(outputId, static_cast<unsigned int>(position),
                                  offset == 0 ? PB_LEDRED : PB_LEDPURPLE, 255);
    }
}

// NeoPixel Gradual Fade - All pixels fade from start color to end color over time
// Parameters:
//   startR, startG, startB: Starting color (RGB 0-255)
//   endR, endG, endB: Ending color (RGB 0-255)
//   neoPixelId: Which NeoPixel output pin/chain to control
//   stepTimeMS: Minimum time in milliseconds between updates
//   totalDurationMS: Total duration for the full transition
//   restart: If true, restart the animation when complete
//   loop: If true, fade back to start color when done (bidirectional). If false, stop at end color.
void PBEngine::neoPixelGradualFade(uint8_t startR, uint8_t startG, uint8_t startB,
                                   uint8_t endR, uint8_t endG, uint8_t endB,
                                   unsigned int neoPixelId, unsigned int stepTimeMS,
                                   unsigned int totalDurationMS, bool restart, bool loop)
{
    // Structure to hold state for each neoPixelId
    struct FadeState {
        bool initialized;
        unsigned long startTimeMS;
        unsigned long lastStepTimeMS;
        bool fadingForward;  // True = start to end, False = end to start
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, FadeState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    FadeState& state = stateMap[neoPixelId];
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.startTimeMS = currentTimeMS;
        state.lastStepTimeMS = currentTimeMS;
        
        // Initialize all pixels to start color
        SendNeoPixelAllMsg(neoPixelId, startR, startG, startB, 255);
        return;
    }
    
    // Check if step time has elapsed
    unsigned long stepElapsedMS = currentTimeMS - state.lastStepTimeMS;
    if (stepElapsedMS < stepTimeMS) {
        return; // Not time for next step yet
    }
    
    // Update last step time
    state.lastStepTimeMS = currentTimeMS;
    
    // Calculate elapsed time since start
    unsigned long elapsedMS = currentTimeMS - state.startTimeMS;
    
    // Check if animation is complete
    if (elapsedMS >= totalDurationMS) {
        if (loop) {
            // Loop mode: reverse direction and continue
            state.fadingForward = !state.fadingForward;
            state.startTimeMS = currentTimeMS;
            elapsedMS = 0;
        } else if (restart) {
            // Restart mode: jump back to beginning
            state.startTimeMS = currentTimeMS;
            state.fadingForward = true;
            elapsedMS = 0;
        } else {
            // One-shot mode: stop at final color
            SendNeoPixelAllMsg(neoPixelId, endR, endG, endB, 255);
            return;
        }
    }
    
    // Calculate interpolation factor (0.0 to 1.0)
    float progress = (float)elapsedMS / (float)totalDurationMS;
    
    // Interpolate color values based on fade direction
    uint8_t currentR, currentG, currentB;
    if (state.fadingForward) {
        // Fading from start to end
        currentR = (uint8_t)(startR + (endR - startR) * progress);
        currentG = (uint8_t)(startG + (endG - startG) * progress);
        currentB = (uint8_t)(startB + (endB - startB) * progress);
    } else {
        // Fading from end to start
        currentR = (uint8_t)(endR + (startR - endR) * progress);
        currentG = (uint8_t)(endG + (startG - endG) * progress);
        currentB = (uint8_t)(endB + (startB - endB) * progress);
    }
    
    // Update all pixels with interpolated color
    SendNeoPixelAllMsg(neoPixelId, currentR, currentG, currentB, 255);
}

// NeoPixel Sweep From Ends - Color changes symmetrically from both ends toward middle
// with gradient effect based on distance from center
// Parameters:
//   startR, startG, startB: Starting color (RGB 0-255)
//   endR, endG, endB: Ending color (RGB 0-255)
//   neoPixelId: Which NeoPixel output pin/chain to control
//   stepTimeMS: Minimum time in milliseconds between pixel updates
//   totalDurationMS: Total duration for the full transition
//   restart: If true, restart the animation when complete
//   loop: If true, sweep back from center to ends when done (bidirectional). If false, stop at end color.
void PBEngine::neoPixelSweepFromEnds(uint8_t startR, uint8_t startG, uint8_t startB,
                                     uint8_t endR, uint8_t endG, uint8_t endB,
                                     unsigned int neoPixelId, unsigned int stepTimeMS,
                                     unsigned int totalDurationMS, bool restart, bool loop)
{
    // Constants for numerical stability and animation thresholds
    static const float EPSILON = 0.0001f;
    static const float COMPLETION_THRESHOLD = 0.999f;
    
    // Structure to hold state for each neoPixelId
    struct SweepState {
        bool initialized;
        unsigned long startTimeMS;
        unsigned long lastStepTimeMS;
        bool sweepingForward;  // True = ends to center, False = center to ends
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, SweepState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    SweepState& state = stateMap[neoPixelId];
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.startTimeMS = currentTimeMS;
        state.lastStepTimeMS = currentTimeMS;
        
        // Initialize all pixels to start color
        SendNeoPixelAllMsg(neoPixelId, startR, startG, startB, 255);
        return;
    }
    
    // Check if step time has elapsed
    unsigned long stepElapsedMS = currentTimeMS - state.lastStepTimeMS;
    if (stepElapsedMS < stepTimeMS) {
        return; // Not time for next step yet
    }
    
    // Update last step time
    state.lastStepTimeMS = currentTimeMS;
    
    // Get LED count - use neoPixelId as array index to get board index
    unsigned int numLEDs = 0;
    int boardIndex = -1;
    
    // Get board index directly from neoPixelId (array index - no bounds check needed)
    if (g_outputDef[neoPixelId].boardType == PB_NEOPIXEL) {
        boardIndex = g_outputDef[neoPixelId].boardIndex;
    }
    
    // Get LED count using board index
    if (boardIndex >= 0 && m_NeoPixelDriverMap.find(boardIndex) != m_NeoPixelDriverMap.end()) {
        numLEDs = m_NeoPixelDriverMap.at(boardIndex).GetNumLEDs();
    }
    
    if (numLEDs == 0) {
        return; // No LEDs to control
    }
    
    // Calculate elapsed time since start
    unsigned long elapsedMS = currentTimeMS - state.startTimeMS;
    
    // Check if animation is complete
    if (elapsedMS >= totalDurationMS) {
        if (loop) {
            // Loop mode: reverse direction and continue
            state.sweepingForward = !state.sweepingForward;
            state.startTimeMS = currentTimeMS;
            elapsedMS = 0;
        } else if (restart) {
            // Restart mode: jump back to beginning
            state.startTimeMS = currentTimeMS;
            state.sweepingForward = true;
            elapsedMS = 0;
        } else {
            // One-shot mode: keep all pixels at final color, don't reset
            // Don't send message - pixels are already at their final state from last update
            return;
        }
    }
    
    // Calculate overall progress (0.0 to 1.0)
    float overallProgress = (float)elapsedMS / (float)totalDurationMS;
    
    // Calculate center position (works for both even and odd number of LEDs)
    float center = (float)(numLEDs - 1) / 2.0f;
    
    // Update each pixel with gradient based on distance from center
    for (unsigned int i = 0; i < numLEDs; i++) {
        // Calculate distance from center (0.0 to 1.0)
        // Pixels at the ends (0 and numLEDs-1) have distance 1.0
        // Pixels at the center have distance 0.0
        float distanceFromCenter = fabs((float)i - center) / (center + EPSILON); // Add small value to avoid division by zero
        
        // Calculate pixel progress based on overall time and distance from center
        // When sweeping forward: outer pixels (ends) progress faster
        // When sweeping backward: inner pixels (center) progress faster
        float pixelProgress = 0.0f;
        
        if (overallProgress > 0.0f) {
            float threshold, progressRange;
            
            if (state.sweepingForward) {
                // Sweeping from ends to center
                // Pixels at ends start immediately (threshold = 0)
                // Pixels at center start later (threshold closer to 1)
                threshold = 1.0f - distanceFromCenter;
                progressRange = distanceFromCenter;
            } else {
                // Sweeping from center to ends (reverse)
                // Pixels at center start immediately (threshold = 0)
                // Pixels at ends start later (threshold closer to 1)
                threshold = distanceFromCenter;
                progressRange = 1.0f - distanceFromCenter;
            }
            
            if (overallProgress >= threshold) {
                // This pixel should be changing now
                // Map the remaining time to this pixel's progress
                if (progressRange > EPSILON) {
                    pixelProgress = (overallProgress - threshold) / progressRange;
                    if (pixelProgress > 1.0f) pixelProgress = 1.0f;
                } else {
                    // Edge case for center/end pixels
                    pixelProgress = (overallProgress >= COMPLETION_THRESHOLD) ? 1.0f : 0.0f;
                }
            }
        }
        
        // Interpolate color for this pixel based on sweep direction
        uint8_t currentR, currentG, currentB;
        if (state.sweepingForward) {
            // Sweeping from ends (start color) to center (end color)
            currentR = (uint8_t)(startR + (endR - startR) * pixelProgress);
            currentG = (uint8_t)(startG + (endG - startG) * pixelProgress);
            currentB = (uint8_t)(startB + (endB - startB) * pixelProgress);
        } else {
            // Sweeping from center (end color) back to ends (start color)
            currentR = (uint8_t)(endR + (startR - endR) * pixelProgress);
            currentG = (uint8_t)(endG + (startG - endG) * pixelProgress);
            currentB = (uint8_t)(endB + (startB - endB) * pixelProgress);
        }
        
        
        SendNeoPixelSingleMsg(neoPixelId, i, currentR, currentG, currentB, 255);
    }
}

// NeoPixel Toggle - Pixels cycle through up to 4 colors, shifting on each step
// Parameters:
//   color1R/G/B through color4R/G/B: Four colors to cycle (RGB 0-255)
//   colorMask: Bitmask to select active colors (bit 0-3 for colors 1-4)
//              Example: 0x0F (0b1111) = all 4 colors, 0x03 (0b0011) = only colors 1-2
//   neoPixelId: Which NeoPixel output pin/chain to control
//   stepTimeMS: Time in milliseconds between shifts
//   totalDurationMS: Total duration (ignored if loop=true)
//   loop: If true, rotate continuously. If false, stop after totalDurationMS.
void PBEngine::neoPixelToggle(uint8_t color1R, uint8_t color1G, uint8_t color1B,
                              uint8_t color2R, uint8_t color2G, uint8_t color2B,
                              uint8_t color3R, uint8_t color3G, uint8_t color3B,
                              uint8_t color4R, uint8_t color4G, uint8_t color4B,
                              uint8_t colorMask,
                              unsigned int neoPixelId, unsigned int stepTimeMS,
                              unsigned int totalDurationMS, bool loop)
{
    // Structure to hold state for each neoPixelId
    struct ToggleState {
        bool initialized;
        unsigned long startTimeMS;
        unsigned long lastStepTimeMS;
        int shiftOffset;  // Current rotation offset (0-3)
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, ToggleState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    ToggleState& state = stateMap[neoPixelId];
    
    // Build color array based on mask
    struct Color { uint8_t r, g, b; };
    Color colors[4];
    int activeColors[4];
    int numActiveColors = 0;
    
    // Populate color array
    colors[0] = {color1R, color1G, color1B};
    colors[1] = {color2R, color2G, color2B};
    colors[2] = {color3R, color3G, color3B};
    colors[3] = {color4R, color4G, color4B};
    
    // Build list of active colors based on mask
    for (int i = 0; i < 4; i++) {
        if (colorMask & (1 << i)) {
            activeColors[numActiveColors++] = i;
        }
    }
    
    // Need at least one active color
    if (numActiveColors == 0) {
        return;
    }
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.startTimeMS = currentTimeMS;
        state.lastStepTimeMS = currentTimeMS;
        state.shiftOffset = 0;
        
        // Get LED count - need to find the board index from the output ID
        unsigned int numLEDs = 0;
        int boardIndex = -1;
        
        // Get board index directly from neoPixelId (array index - no bounds check needed)
        if (g_outputDef[neoPixelId].boardType == PB_NEOPIXEL) {
            boardIndex = g_outputDef[neoPixelId].boardIndex;
        }
        
        // Get LED count using board index
        if (boardIndex >= 0 && m_NeoPixelDriverMap.find(boardIndex) != m_NeoPixelDriverMap.end()) {
            numLEDs = m_NeoPixelDriverMap.at(boardIndex).GetNumLEDs();
        }
        
        // Initialize pixels with color pattern
        for (unsigned int i = 0; i < numLEDs; i++) {
            int colorIndex = activeColors[i % numActiveColors];
            SendNeoPixelSingleMsg(neoPixelId, i, colors[colorIndex].r, colors[colorIndex].g, colors[colorIndex].b, 255);
        }
        return;
    }
    
    // Check if step time has elapsed
    unsigned long stepElapsedMS = currentTimeMS - state.lastStepTimeMS;
    if (stepElapsedMS < stepTimeMS) {
        return; // Not time for next step yet
    }
    
    // Update last step time
    state.lastStepTimeMS = currentTimeMS;
    
    // Check if animation should stop (only if not looping)
    if (!loop) {
        unsigned long totalElapsedMS = currentTimeMS - state.startTimeMS;
        if (totalElapsedMS >= totalDurationMS) {
            // Animation complete, keep current state
            return;
        }
    }
    
    // Increment shift offset (rotates colors)
    state.shiftOffset = (state.shiftOffset + 1) % numActiveColors;
    
    // Get LED count
    unsigned int numLEDs = 0;
    int boardIndex = -1;
    
    // Get board index directly from neoPixelId (array index - no bounds check needed)
    if (g_outputDef[neoPixelId].boardType == PB_NEOPIXEL) {
        boardIndex = g_outputDef[neoPixelId].boardIndex;
    }
    
    // Get LED count using board index
    if (boardIndex >= 0 && m_NeoPixelDriverMap.find(boardIndex) != m_NeoPixelDriverMap.end()) {
        numLEDs = m_NeoPixelDriverMap.at(boardIndex).GetNumLEDs();
    }
    
    if (numLEDs == 0) {
        return; // No LEDs to control
    }
    
    // Update all pixels with shifted pattern
    for (unsigned int i = 0; i < numLEDs; i++) {
        // Calculate which color this pixel gets after rotation
        int patternIndex = (i + state.shiftOffset) % numActiveColors;
        int colorIndex = activeColors[patternIndex];
        SendNeoPixelSingleMsg(neoPixelId, i, colors[colorIndex].r, colors[colorIndex].g, colors[colorIndex].b, 255);
    }
}

// NeoPixel Split Toggle - First half one color, second half another, swap on each step
// Parameters:
//   startR, startG, startB: First color (RGB 0-255)
//   endR, endG, endB: Second color (RGB 0-255)
//   neoPixelId: Which NeoPixel output pin/chain to control
//   stepTimeMS: Time in milliseconds between swaps
//   totalDurationMS: Total duration (ignored if loop=true)
//   loop: If true, toggle continuously. If false, stop after totalDurationMS.
void PBEngine::neoPixelSplitToggle(uint8_t startR, uint8_t startG, uint8_t startB,
                                   uint8_t endR, uint8_t endG, uint8_t endB,
                                   unsigned int neoPixelId, unsigned int stepTimeMS,
                                   unsigned int totalDurationMS, bool loop)
{
    // Structure to hold state for each neoPixelId
    struct SplitToggleState {
        bool initialized;
        unsigned long startTimeMS;
        unsigned long lastStepTimeMS;
        bool swapped;  // True when colors are swapped
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, SplitToggleState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    SplitToggleState& state = stateMap[neoPixelId];
    
    // Get LED count - use neoPixelId as array index to get board index
    unsigned int numLEDs = 0;
    int boardIndex = -1;
    
    // Get board index directly from neoPixelId (array index - no bounds check needed)
    if (g_outputDef[neoPixelId].boardType == PB_NEOPIXEL) {
        boardIndex = g_outputDef[neoPixelId].boardIndex;
    }
    
    // Get LED count using board index
    if (boardIndex >= 0 && m_NeoPixelDriverMap.find(boardIndex) != m_NeoPixelDriverMap.end()) {
        numLEDs = m_NeoPixelDriverMap.at(boardIndex).GetNumLEDs();
    }
    
    if (numLEDs == 0) {
        return; // No LEDs to control
    }
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.startTimeMS = currentTimeMS;
        state.lastStepTimeMS = currentTimeMS;
        state.swapped = false;
        
        // Initialize pixels with split pattern
        int midPoint = numLEDs / 2;
        
        for (unsigned int i = 0; i < numLEDs; i++) {
            if (i < midPoint) {
                // First half: start color
                SendNeoPixelSingleMsg(neoPixelId, i, startR, startG, startB, 255);
            } else if (i > midPoint || numLEDs % 2 == 0) {
                // Second half: end color (skip middle pixel if odd count)
                SendNeoPixelSingleMsg(neoPixelId, i, endR, endG, endB, 255);
            } else {
                // Middle pixel (only if odd number of LEDs): blend the two colors
                uint8_t blendR = (startR + endR) / 2;
                uint8_t blendG = (startG + endG) / 2;
                uint8_t blendB = (startB + endB) / 2;
                SendNeoPixelSingleMsg(neoPixelId, i, blendR, blendG, blendB, 255);
            }
        }
        return;
    }
    
    // Check if step time has elapsed
    unsigned long stepElapsedMS = currentTimeMS - state.lastStepTimeMS;
    if (stepElapsedMS < stepTimeMS) {
        return; // Not time for next step yet
    }
    
    // Update last step time
    state.lastStepTimeMS = currentTimeMS;
    
    // Check if animation should stop (only if not looping)
    if (!loop) {
        unsigned long totalElapsedMS = currentTimeMS - state.startTimeMS;
        if (totalElapsedMS >= totalDurationMS) {
            // Animation complete, keep current state
            return;
        }
    }
    
    // Toggle the swap state
    state.swapped = !state.swapped;
    
    // Update all pixels with swapped pattern
    int midPoint = numLEDs / 2;
    
    for (unsigned int i = 0; i < numLEDs; i++) {
        if (i < midPoint) {
            // First half
            if (state.swapped) {
                SendNeoPixelSingleMsg(neoPixelId, i, endR, endG, endB, 255);
            } else {
                SendNeoPixelSingleMsg(neoPixelId, i, startR, startG, startB, 255);
            }
        } else if (i > midPoint || numLEDs % 2 == 0) {
            // Second half
            if (state.swapped) {
                SendNeoPixelSingleMsg(neoPixelId, i, startR, startG, startB, 255);
            } else {
                SendNeoPixelSingleMsg(neoPixelId, i, endR, endG, endB, 255);
            }
        } else {
            // Middle pixel (only if odd number of LEDs): always blend the two colors
            uint8_t blendR = (startR + endR) / 2;
            uint8_t blendG = (startG + endG) / 2;
            uint8_t blendB = (startB + endB) / 2;
            SendNeoPixelSingleMsg(neoPixelId, i, blendR, blendG, blendB, 255);
        }
    }
}

// NeoPixel Strobe - Flashes between black and a specified color
// Parameters:
//   colorR, colorG, colorB: The color to strobe (RGB 0-255)
//   neoPixelId: Which NeoPixel output pin/chain to control
//   timeOffMS: Base off time in milliseconds (on time is fixed at 5ms)
//   timeOverallMS: If non-zero, scales off time based on remaining time and stops when elapsed
//   loop: If true, strobe continuously. If false, stop after one cycle.
//   resetState: If true, resets the strobe state to start from the beginning
void PBEngine::neoPixelStrobe(uint8_t colorR, uint8_t colorG, uint8_t colorB,
                              unsigned int neoPixelId, unsigned int timeOffMS,
                              unsigned int timeOverallMS, bool loop,
                              bool resetState)
{
    // Structure to hold state for each neoPixelId
    struct StrobeState {
        bool initialized;
        unsigned long startTimeMS;      // Start time for overall duration tracking
        unsigned long lastToggleTimeMS; // Last time we toggled color
        bool colorOn;                   // True when color is on, false when black
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, StrobeState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    StrobeState& state = stateMap[neoPixelId];
    
    // Reset state if requested
    if (resetState) {
        state.initialized = false;
    }
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.startTimeMS = currentTimeMS;
        state.lastToggleTimeMS = currentTimeMS;
        state.colorOn = true;  // Start with color on
        
        // Initialize all pixels to the specified color
        SendNeoPixelAllMsg(neoPixelId, colorR, colorG, colorB, 255);
        return;
    }
    
    // Define the on time as 5ms
    const unsigned int onTimeMS = 5;
    
    // Calculate current off time based on timeOverallMS
    unsigned int currentOffTimeMS = timeOffMS;
    
    if (timeOverallMS > 0) {
        // Calculate elapsed time since start
        unsigned long elapsedTotalMS = currentTimeMS - state.startTimeMS;
        
        // Check if overall time has expired
        if (elapsedTotalMS >= timeOverallMS) {
            // Time is up - set all pixels to the on color and stop
            SendNeoPixelAllMsg(neoPixelId, colorR, colorG, colorB, 255);
            return;
        }
        
        // Calculate remaining time as a fraction (0.0 to 1.0)
        float remainingFraction = (float)(timeOverallMS - elapsedTotalMS) / (float)timeOverallMS;
        
        // Scale the off time by remaining fraction
        currentOffTimeMS = (unsigned int)(timeOffMS * remainingFraction);
        
        // Ensure minimum off time of 1ms to avoid divide-by-zero or too-fast strobing
        if (currentOffTimeMS < 1) {
            currentOffTimeMS = 1;
        }
    }
    
    // Calculate elapsed time since last toggle
    unsigned long elapsedMS = currentTimeMS - state.lastToggleTimeMS;
    
    // Check if it's time to toggle
    bool shouldToggle = false;
    if (state.colorOn && elapsedMS >= onTimeMS) {
        // Color is on and on time has elapsed, switch to black
        shouldToggle = true;
    } else if (!state.colorOn && elapsedMS >= currentOffTimeMS) {
        // Color is off and off time has elapsed
        if (loop || timeOverallMS > 0) {
            // In loop mode or with overall time, switch back to color
            shouldToggle = true;
        } else {
            // In one-shot mode, stay black
            return;
        }
    }
    
    if (shouldToggle) {
        // Toggle the state
        state.colorOn = !state.colorOn;
        state.lastToggleTimeMS = currentTimeMS;
        
        // Update all pixels
        if (state.colorOn) {
            SendNeoPixelAllMsg(neoPixelId, colorR, colorG, colorB, 255);
        } else {
            SendNeoPixelAllMsg(neoPixelId, 0, 0, 0, 255);  // Black
        }
    }
}

// NeoPixel Snake - A moving snake of pixels runs along the LED string
// Parameters:
//   baseR, baseG, baseB: Base color for non-snake pixels (RGB 0-255)
//   snakeR, snakeG, snakeB: Snake color for the moving snake (RGB 0-255)
//   snakeLength: Length of the snake in pixels
//   wrapMode: If true, snake wraps around. If false, snake exits before restarting
//   neoPixelId: Which NeoPixel output pin/chain to control
//   stepTimeMS: Time in milliseconds between snake movements
void PBEngine::neoPixelSnake(uint8_t baseR, uint8_t baseG, uint8_t baseB,
                             uint8_t snakeR, uint8_t snakeG, uint8_t snakeB,
                             unsigned int snakeLength, bool wrapMode,
                             unsigned int neoPixelId, unsigned int stepTimeMS)
{
    // Structure to hold state for each neoPixelId
    struct SnakeState {
        bool initialized;
        unsigned long lastStepTimeMS;
        int headPosition;  // Current position of the snake head (-snakeLength to numLEDs-1 for no wrap, can be higher for wrap)
    };
    
    // Static map to track state per neoPixelId
    static std::map<unsigned int, SnakeState> stateMap;
    
    // Get current time
    unsigned long currentTimeMS = GetTickCountGfx();
    
    // Get or create state for this neoPixelId
    SnakeState& state = stateMap[neoPixelId];
    
    // Get LED count - use neoPixelId as array index to get board index
    unsigned int numLEDs = 0;
    int boardIndex = -1;
    
    // Get board index directly from neoPixelId (array index - no bounds check needed)
    if (g_outputDef[neoPixelId].boardType == PB_NEOPIXEL) {
        boardIndex = g_outputDef[neoPixelId].boardIndex;
    }
    
    // Get LED count using board index
    if (boardIndex >= 0 && m_NeoPixelDriverMap.find(boardIndex) != m_NeoPixelDriverMap.end()) {
        numLEDs = m_NeoPixelDriverMap.at(boardIndex).GetNumLEDs();
    }
    
    if (numLEDs == 0) {
        return; // No LEDs to control
    }
    
    // Initialize or reset if this is the first call
    if (!state.initialized) {
        state.initialized = true;
        state.lastStepTimeMS = currentTimeMS;
        state.headPosition = 0;  // Start snake head at position 0
        
        // Initialize all pixels to base color
        SendNeoPixelAllMsg(neoPixelId, baseR, baseG, baseB, 255);
        return;
    }
    
    // Check if step time has elapsed
    unsigned long stepElapsedMS = currentTimeMS - state.lastStepTimeMS;
    if (stepElapsedMS < stepTimeMS) {
        return; // Not time for next step yet
    }
    
    // Update last step time
    state.lastStepTimeMS = currentTimeMS;
    
    // Move the snake head forward by one position
    state.headPosition++;
    
    // Handle wrap mode vs no-wrap mode
    if (wrapMode) {
        // Wrap mode: snake wraps around continuously
        // If snake is longer than the string, wait until tail has moved at least one pixel past start
        if (snakeLength > numLEDs) {
            // Reset when the tail has moved past position 0 by at least 1 pixel
            // tailPosition = headPosition - snakeLength + 1
            // We want tailPosition > 0, so headPosition > snakeLength - 1
            if (state.headPosition >= (int)snakeLength) {
                state.headPosition = 0;  // Restart from beginning
            }
        } else {
            // Normal wrap: restart when head completes the full cycle
            if (state.headPosition >= (int)numLEDs) {
                state.headPosition = 0;
            }
        }
    } else {
        // No-wrap mode: don't show head at first pixel again until tail exits
        // The snake fully exits when tailPosition >= numLEDs
        // tailPosition = headPosition - snakeLength + 1
        // We want tailPosition >= numLEDs, so headPosition >= numLEDs + snakeLength - 1
        if (state.headPosition >= (int)(numLEDs + snakeLength)) {
            state.headPosition = 0;  // Restart from beginning
        }
    }
    
    // Update all pixels based on snake position
    for (unsigned int i = 0; i < numLEDs; i++) {
        // Calculate if this pixel is part of the snake
        // Snake occupies positions from (headPosition - snakeLength + 1) to headPosition
        int tailPosition = state.headPosition - (int)snakeLength + 1;
        
        bool isSnake = false;
        
        if (wrapMode) {
            // In wrap mode, handle wrapping for both head and tail
            for (int j = 0; j < (int)snakeLength; j++) {
                int snakePos = state.headPosition - j;
                // Wrap snake position to valid range [0, numLEDs-1]
                while (snakePos < 0) snakePos += numLEDs;
                while (snakePos >= (int)numLEDs) snakePos -= numLEDs;
                
                if (snakePos == (int)i) {
                    isSnake = true;
                    break;
                }
            }
        } else {
            // In no-wrap mode, only show snake if within valid bounds
            if ((int)i >= tailPosition && (int)i <= state.headPosition) {
                isSnake = true;
            }
        }
        
        // Set pixel color based on whether it's part of the snake
        if (isSnake) {
            SendNeoPixelSingleMsg(neoPixelId, i, snakeR, snakeG, snakeB, 255);
        } else {
            SendNeoPixelSingleMsg(neoPixelId, i, baseR, baseG, baseB, 255);
        }
    }
}
