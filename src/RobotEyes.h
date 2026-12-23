#ifndef ROBOT_EYES_H
#define ROBOT_EYES_H

#include <LovyanGFX.hpp>
#include <mutex>

enum Emotion
{
  NEUTRAL,
  HAPPY,
  ANGRY,
  SAD,
  SLEEPY,
  ASLEEP,
  INNOCENT,
  DIZZY,
  WAKEUP,
  GUARDING,
  PANIC,
  WARNING_ANIM,
  CLOCK_MODE,
  ALARM_RINGING,
  LOVE,
  EXCITED,
  CONFUSED
};

class RobotEyes
{
private:
  // --- CONFIG (Updated for 240x128 Display) ---
  int eyeW = 57;
  int eyeH = 76;
  int eyeR = 19;
  int eyeGap = 45;
  int pupilR = 16;

  uint16_t getEmotionColor(Emotion e);

  // --- PHYSICS STATE (PUPIL) ---
  float curX = 0, curY = 0;
  float targetX = 0, targetY = 0;
  float easeFactor = 0.2;

  // --- PHYSICS STATE (WHOLE EYE / SCLERA) ---
  float eyeOffsetX = 0, eyeOffsetY = 0;
  float targetEyeOffsetX = 0, targetEyeOffsetY = 0;

  Emotion currentEmotion = NEUTRAL;

  int animFrameIndex = 0;
  unsigned long lastAnimUpdate = 0;

  // Normal Blink & Double Blink
  unsigned long lastBlinkTime = 0;
  int blinkInterval = 3000;
  bool isBlinking = false;
  float blinkState = 0.0;
  bool isDoubleBlinking = false;
  int doubleBlinkPhase = 0; // 0=none, 1=closing, 2=opening, 3=closing2, 4=opening2
  
  // IDLE Hover & Background Effects
  float idleHoverAngle = 0.0f;
  
  static const int MAX_FIREFLIES = 6;
  struct Firefly {
    float x, y, vx, vy, alpha;
    bool active;
  } fireflies[MAX_FIREFLIES];
  unsigned long nextFireflyTimer = 0;

  // Sleepy/Asleep Physics
  float sleepyLidHeight = 0.0;
  unsigned long lastSleepCheck = 0;
  int sleepPhase = 0;
  unsigned long sleepPhaseTimer = 0;
  float sleepTrembleAngle = 0.0;
  float sleepBreathAngle = 0.0;
  float sleepBreathY = 0.0;
  float sleepMicroDriftX = 0.0;
  float sleepMicroTargetX = 0.0;
  unsigned long lastMicroDrift = 0;

  // Happy Physics
  float happyBounceY = 0;
  float happyBounceAngle = 0;
  float happyBlinkState = 0.0;
  bool happyIsBlinking = false;
  unsigned long lastHappyBlinkTime = 0;
  int happyBlinkInterval = 4000;
  float happyEyeWidthPulse = 0.0; // breathing swell
  float happyStarAngle = 0.0f;

  // Background Hearts (Happy)
  static const int MAX_HEARTS = 5;
  struct Heart {
    float x, y, vy, size;
    bool active;
  } hearts[MAX_HEARTS];
  unsigned long heartSpawnTimer = 0;

  // Innocent & Dizzy
  float innocentPulseAngle = 0.0;
  float dizzyAngle = 0.0;
  float dizzyTrailAngle[3] = {0, 0, 0}; // spiral trail
  float dizzyBackgroundAngle = 0.0;
  float dizzyOrbitAngle = 0.0;

  // Background Stars/Fireworks (Innocent)
  static const int MAX_STARS = 6;
  struct Star {
    float x, y, vy;
    bool active;
  } stars[MAX_STARS];
  unsigned long starSpawnTimer = 0;

  struct Firework {
    float x, y, radius, maxRadius, alpha;
    bool active;
  } firework;
  unsigned long fireworkTimer = 0;

  // Transition blink (smooth crossfade on emotion switch)
  float transitionBlink = 0.0f;

  // Guard & Panic Physics
  float guardScanAngle = 0.0f;
  float guardSirenAngle = 0.0f;
  unsigned long lastLookAtTime = 0;
  float guardPupilPulseAngle = 0.0f;
  float panicAngle = 0.0f;

  // Warning
  int warningFrame = 0;
  unsigned long lastWarningFrameTime = 0;

  // --- NEW: SAD TEARDROP ---
  bool sadTearActive = false;
  float sadTearX = 0, sadTearY = 0;
  float sadTearVy = 0;
  float sadTearW = 0, sadTearH = 0;
  unsigned long sadTearTimer = 0;
  float sadLidAngle = 0.0f; // droopy top lid

  // --- NEW: LOVE (Heart Eyes) ---
  float loveHeartPulse = 0.0f;
  float loveMorphScale = 0.0f; // 0 = normal eye, 1 = full heart

  // --- NEW: EXCITED (Starry-Eyed) ---
  float excitedEyeWidthPulse = 0.0f;
  static const int MAX_EXCITED_STARS = 6;
  struct ExcitedStar {
    float x, y, vy, alpha;
    bool active;
  } excitedStars[MAX_EXCITED_STARS];
  unsigned long excitedStarTimer = 0;

  // --- NEW: CONFUSED (Side glance & Question Mark) ---
  float confusedGlanceX = 0.0f;
  float confusedQuestionMarkY = 0.0f;
  float confusedQuestionMarkAlpha = 0.0f;
  bool confusedQuestionMarkActive = false;

  // --- NEW: ANGRY TWITCH & PARTICLES ---
  float angryTwitchAngle = 0.0f;
  float angryTwitchOffset = 0.0f;
  unsigned long angryTwitchTimer = 0;
  bool angryTwitching = false;

  static const int MAX_STEAM = 8;
  struct SteamPuff {
    float x, y, vy, radius;
    float alpha;
    bool active;
  } steamPuffs[MAX_STEAM];
  unsigned long steamSpawnTimer = 0;

  float angerIntensityAngle = 0.0f; // For radiating lines/dots

  // --- NEW: PANIC SWEAT ---
  float panicSweatY = 0.0f;
  bool panicSweatActive = false;
  unsigned long panicSweatTimer = 0;
  // --- NEW: ASLEEP Zzz PARTICLES ---
  static const int MAX_ZZZ = 3;
  struct ZParticle {
    float x, y, size;
    unsigned long spawnTime;
    bool active;
  } zParticles[MAX_ZZZ];
  unsigned long zSpawnTimer = 0;
  int panicSweatSide = 1; // which eye side

  // --- NEW: INTERACTIVE EYE POKING ---
  int pokedEyeSide = 0; // -1 = Left, 1 = Right, 0 = None
  float leftPokeBlink = 0.0f;
  float rightPokeBlink = 0.0f;
  unsigned long lastPokeTrigger = 0;
  int pokeCount = 0;

  // --- NEW: NEUTRAL IDLE GAZE ---
  float idleDriftAngle = 0.0f;
  float idleDriftX = 0.0f, idleDriftY = 0.0f;
  float idleTargetX = 0.0f, idleTargetY = 0.0f;
  unsigned long idleGazeTimer = 0;
  bool mpuActive = false; // set true if MPU is moving (overrides idle)

  // --- NEW: INNOCENT ---
  unsigned long innocentFlickTimer = 0;
  bool innocentFlicking = false;
  float innocentFlickTarget = 0.0f;

  // --- CLOCK BACKGROUND PARTICLES ---
  static const int MAX_RAIN_DROPS = 20;
  struct RainDrop {
    float x, y, speed;
    int len;
    bool active;
  } rainDrops[MAX_RAIN_DROPS];

  static const int MAX_CLOCK_STARS = 15;
  struct ClockStar {
    float x, y;
    float twinkleAngle;
    float twinkleSpeed;
    uint8_t size;
  } clockStars[MAX_CLOCK_STARS];

  static const int MAX_BG_CLOUDS = 3;
  struct BgCloud {
    float x, y, speed;
    uint8_t alpha; // dimmed
  } bgClouds[MAX_BG_CLOUDS];

  bool clockBgInitialized = false;
  int  clockBgHour = -1; // track when to re-init background

public:
  // Several tasks use this object. update(), draw() and setEmotion() lock it themselves.
  // Hold it while reading or changing a String member, which other tasks may do at the same time.
  std::recursive_mutex mutex;

  // AI State Overrides
  bool isListening = false;
  bool isThinking = false;
  bool isWaiting = false;

  void init();
  void update();
  void draw(LGFX_Sprite *spr);
  void lookAt(float x, float y);
  void setEyeOffset(float x, float y);
  void setEmotion(Emotion e);
  void setPokedEye(int side);
  int getPokeCount() { return pokeCount; }
  void resetPokeCount() { pokeCount = 0; }
  void setMpuActive(bool active) { mpuActive = active; }
  Emotion getEmotion() { return currentEmotion; }
  Emotion baseEmotion = NEUTRAL; // Default mode to return to (NEUTRAL or CLOCK_MODE)

  // --- LLM SPEECH BUBBLE ---
  String speechBubbleText = "";
  unsigned long speechBubbleTimer = 0;
  unsigned long speechBubbleStartTime = 0;
  void showSpeechBubble(String text);

  // What is ringing while ALARM_RINGING, nullptr = the alarm, which shows the time
  const char* ringText = nullptr;

  // --- UTILITY DATA ---
  String timeString = "--:--";
  int    clockHour  = 12; // 0-23 for sky color logic
  String weatherIcon = ""; // "sun", "cloud", "rain"
  float weatherTemp = 0.0f;
  String weatherCondition = ""; // e.g. "Clear", "Rain"
  uint16_t clockColor = 0xFFFF; // Default to white (TFT_WHITE)
  
  // --- STATUS BAR ---
  bool enableStatusBar = false;
  bool sbShowWifi = false;
  bool sbShowTime = false;
  uint8_t currentWifiFrame = 0;
  unsigned long lastWifiFrameTime = 0;
  // Timer
  bool timerActive = false;
  float timerProgress = 0.0f; // 0.0 to 1.0

private:
  void drawEye(LGFX_Sprite *spr, int x, int y, int side, int wOverride = 0, int hOverride = 0);
};

#endif