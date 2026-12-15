#include <WiFi.h>
#include <WebServer.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <math.h>
#include <stdlib.h>
#include "web_ui.h"
#include "display.h"

// Safety switch: set to 0 when bench-testing without motor power
#define ENABLE_MOTOR_OUTPUT 1

// Dual-channel H-bridge (4-input PWM/GPIO control):
// IN1=GPIO3, IN2=GPIO2 (left motor), IN3=GPIO1, IN4=GPIO0 (right motor)
// NOTE: GPIO2 is an ESP32-C3 strapping pin (pulled high briefly in ROM boot).
// We drive all motor pins LOW on the very first lines of setup() to minimize boot spin.
constexpr uint8_t PIN_INT1 = 3;
constexpr uint8_t PIN_INT2 = 2;
constexpr uint8_t PIN_INT3 = 1;
constexpr uint8_t PIN_INT4 = 0;

// Motor polarity calibration (flip individually if either wheel runs backwards)
constexpr bool INVERT_LEFT_MOTOR = false;
constexpr bool INVERT_RIGHT_MOTOR = true;

constexpr char AP_SSID[] = "DesktopRobot-C3";
constexpr char AP_PASS[] = "123456789";
constexpr uint8_t AP_CHANNEL = 6;  // Channel 6 avoids crowded Channel 1 interference
constexpr uint32_t DRIVE_FAILSAFE_MS = 700;  // Tight 700ms heartbeat watchdog
constexpr uint32_t DIZZY_DURATION_MS = 2500;

// Soft-start & deadzone parameters to prevent N20 stall buzzing and 18650 brownout spikes
constexpr float MOTOR_DEADZONE = 0.05f;
constexpr uint8_t MIN_PWM_DUTY = 75;
constexpr float MAX_SLEW_PER_SEC = 4.5f;  // 0 -> 1.0 in ~220ms

enum RobotMode : uint8_t {
  MODE_SLEEP = 1,
  MODE_SEARCH = 2,
  MODE_EXPLORE = 3
};

enum EmoteType : uint8_t {
  EMOTE_NONE = 0,
  EMOTE_SPIN = 1,
  EMOTE_SHAKE = 2,
  EMOTE_WIGGLE = 3
};

struct MotionStep {
  float forward;
  float turn;
  uint16_t durationMs;
};

const MotionStep SEARCH_STEPS[] = {
  {0.00f, 0.00f, 300},
  {0.35f, 0.00f, 650},
  {0.00f, 0.00f, 250},
  {0.00f, 0.45f, 450},
  {0.35f, 0.00f, 650},
  {0.00f, 0.00f, 250},
  {0.00f, -0.45f, 450},
  {0.32f, 0.00f, 600},
  {0.00f, 0.00f, 300},
  {-0.22f, 0.00f, 300}
};

const MotionStep EXPLORE_STEPS[] = {
  {0.50f, 0.00f, 1500},
  {0.00f, 0.48f, 450},
  {0.45f, 0.00f, 1400},
  {-0.20f, 0.00f, 350},
  {0.00f, -0.48f, 500},
  {0.40f, 0.00f, 1200},
  {0.00f, 0.40f, 400},
  {0.46f, 0.00f, 1300}
};

const MotionStep EMOTE_SPIN_STEPS[] = {
  {0.00f, 0.65f, 650},
  {0.00f, 0.00f, 140},
  {0.00f, -0.65f, 650},
  {0.00f, 0.00f, 120}
};

const MotionStep EMOTE_SHAKE_STEPS[] = {
  {0.00f, 0.55f, 220},
  {0.00f, -0.55f, 220},
  {0.00f, 0.55f, 220},
  {0.00f, -0.55f, 220},
  {0.00f, 0.55f, 200},
  {0.00f, 0.00f, 120}
};

const MotionStep EMOTE_WIGGLE_STEPS[] = {
  {0.38f, 0.45f, 220},
  {0.38f, -0.45f, 220},
  {-0.38f, 0.45f, 220},
  {-0.38f, -0.45f, 220},
  {0.38f, 0.45f, 220},
  {0.00f, 0.00f, 120}
};

// Direct 4-pin hardware self-test steps (100% duty, bypasses ramp & speed gear)
struct SelfTestStep {
  const char* label;
  uint8_t d1;
  uint8_t d2;
  uint8_t d3;
  uint8_t d4;
  uint16_t durationMs;
};

const SelfTestStep SELFTEST_STEPS[] = {
  {"LEFT_FWD(GPIO3=255)",  255, 0,   0,   0,   600},
  {"PAUSE",                0,   0,   0,   0,   250},
  {"LEFT_REV(GPIO2=255)",  0,   255, 0,   0,   600},
  {"PAUSE",                0,   0,   0,   0,   250},
  {"RIGHT_FWD(GPIO0=255)", 0,   0,   0,   255, 600},
  {"PAUSE",                0,   0,   0,   0,   250},
  {"RIGHT_REV(GPIO1=255)", 0,   0,   255, 0,   600},
  {"DONE",                 0,   0,   0,   0,   100}
};

WebServer server(80);

RobotMode currentMode = MODE_SLEEP;
EmoteType activeEmote = EMOTE_NONE;
uint8_t emoteStep = 0;
uint32_t emoteStepStartedMs = 0;

bool selfTestRunning = false;
uint8_t selfTestStep = 0;
uint32_t selfTestStepStartedMs = 0;
bool selfTestStepLogged = false;

uint8_t speedGear = 2;  // 1=slow(50%), 2=medium(75%), 3=fast(100%)
float joyX = 0.0f;
float joyY = 0.0f;
bool hasRemoteCommand = false;
uint32_t lastMoveCommandMs = 0;

// Anti-replay + Failsafe Latch state:
// Any packet with sid <= blockedMaxSid or out-of-order seq <= lastMoveSeq is dropped.
// After disconnect/timeout/E-Stop, safetyLocked stays true until a brand-new gesture (arm=1 & sid > blockedMaxSid).
uint64_t activeSid = 0;
uint64_t blockedMaxSid = 0;
uint32_t lastMoveSeq = 0;
bool safetyLocked = false;
volatile bool wifiDropPending = false;

uint32_t modeStepStartedMs = 0;
uint8_t modeStep = 0;
int8_t exploreTurnSign = 1;
int8_t searchTurnSign = 1;

float currentLeftOut = 0.0f;
float currentRightOut = 0.0f;
uint32_t lastRampMs = 0;
bool pwmInitialized = false;

bool displayReady = false;
uint32_t lastDisplayMs = 0;
uint8_t lastRenderedMode = 0;
bool lastRenderedRemote = false;
bool lastRenderedDizzy = false;
bool lastRenderedDancing = false;
uint32_t dizzyUntilMs = 0;

uint32_t lastWifiLogMs = 0;
const char* bootResetReason = "UNKNOWN";

float clampUnit(float value) {
  if (value < -1.0f) return -1.0f;
  if (value > 1.0f) return 1.0f;
  return value;
}

uint64_t parseU64(const String& s) {
  if (s.length() == 0) return 0;
  return strtoull(s.c_str(), nullptr, 10);
}

float speedScaleForGear(uint8_t gear) {
  switch (gear) {
    case 1: return 0.50f;
    case 3: return 1.00f;
    default: return 0.75f;
  }
}

const char* modeName(RobotMode mode) {
  switch (mode) {
    case MODE_SLEEP: return "sleep";
    case MODE_SEARCH: return "search";
    case MODE_EXPLORE: return "explore";
    default: return "unknown";
  }
}

const char* emoteName(EmoteType emote) {
  switch (emote) {
    case EMOTE_SPIN: return "spin";
    case EMOTE_SHAKE: return "shake";
    case EMOTE_WIGGLE: return "wiggle";
    default: return "none";
  }
}

const char* resetReasonName(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_USB: return "USB";
    default: return "OTHER";
  }
}

void sendJson(int statusCode, const String& payload) {
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Connection", "close");
  server.send(statusCode, "application/json", payload);
}

uint8_t mapDuty(float magnitude) {
  if (magnitude <= MOTOR_DEADZONE) return 0;
  const float norm = (magnitude - MOTOR_DEADZONE) / (1.0f - MOTOR_DEADZONE);
  const float duty = static_cast<float>(MIN_PWM_DUTY) + norm * static_cast<float>(255 - MIN_PWM_DUTY);
  if (duty >= 255.0f) return 255;
  return static_cast<uint8_t>(duty);
}

void applyMotorChannel(uint8_t inA, uint8_t inB, float value, bool invert) {
#if !ENABLE_MOTOR_OUTPUT
  if (pwmInitialized) {
    analogWrite(inA, 0);
    analogWrite(inB, 0);
  } else {
    digitalWrite(inA, LOW);
    digitalWrite(inB, LOW);
  }
  return;
#endif
  if (invert) value = -value;
  value = clampUnit(value);

  if (fabsf(value) <= MOTOR_DEADZONE) {
    if (pwmInitialized) {
      analogWrite(inA, 0);
      analogWrite(inB, 0);
    } else {
      digitalWrite(inA, LOW);
      digitalWrite(inB, LOW);
    }
    return;
  }

  pwmInitialized = true;
  const uint8_t duty = mapDuty(fabsf(value));
  if (value > 0.0f) {
    analogWrite(inA, duty);
    analogWrite(inB, 0);
  } else {
    analogWrite(inA, 0);
    analogWrite(inB, duty);
  }
}

void stopMotors() {
  currentLeftOut = 0.0f;
  currentRightOut = 0.0f;
  lastRampMs = millis();
  if (pwmInitialized) {
    analogWrite(PIN_INT1, 0);
    analogWrite(PIN_INT2, 0);
    analogWrite(PIN_INT3, 0);
    analogWrite(PIN_INT4, 0);
  } else {
    digitalWrite(PIN_INT1, LOW);
    digitalWrite(PIN_INT2, LOW);
    digitalWrite(PIN_INT3, LOW);
    digitalWrite(PIN_INT4, LOW);
  }
}

float slewToward(float current, float target, float maxDelta) {
  if (fabsf(target) <= MOTOR_DEADZONE) return 0.0f;
  const float diff = target - current;
  if (fabsf(diff) <= maxDelta) return target;
  return current + (diff > 0.0f ? maxDelta : -maxDelta);
}

void drive(float forward, float turn) {
  const float targetLeft = clampUnit(forward + turn);
  const float targetRight = clampUnit(forward - turn);

  const uint32_t now = millis();
  uint32_t dtMs = now - lastRampMs;
  if (dtMs > 50) dtMs = 50;
  lastRampMs = now;
  const float maxDelta = MAX_SLEW_PER_SEC * (static_cast<float>(dtMs) / 1000.0f);

  currentLeftOut = slewToward(currentLeftOut, targetLeft, maxDelta);
  currentRightOut = slewToward(currentRightOut, targetRight, maxDelta);

  applyMotorChannel(PIN_INT1, PIN_INT2, currentLeftOut, INVERT_LEFT_MOTOR);
  applyMotorChannel(PIN_INT3, PIN_INT4, currentRightOut, INVERT_RIGHT_MOTOR);
}

bool remoteOverrideActive() {
  return hasRemoteCommand && !safetyLocked && ((millis() - lastMoveCommandMs) < DRIVE_FAILSAFE_MS);
}

bool dizzyActive() {
  return dizzyUntilMs != 0 && static_cast<int32_t>(dizzyUntilMs - millis()) > 0;
}

void clearRemoteCommand() {
  hasRemoteCommand = false;
  lastMoveCommandMs = 0;
  joyX = 0.0f;
  joyY = 0.0f;
}

void cancelEmote() {
  activeEmote = EMOTE_NONE;
  emoteStep = 0;
  emoteStepStartedMs = 0;
}

void cancelSelfTest() {
  selfTestRunning = false;
  selfTestStep = 0;
  selfTestStepStartedMs = 0;
  selfTestStepLogged = false;
}

// Enter latched safe state: hard-stop motors, invalidate active session so stale packets cannot replay
void triggerSafetyLock(const char* reason, bool showDizzy) {
  if (activeSid > blockedMaxSid) blockedMaxSid = activeSid;
  activeSid = 0;
  lastMoveSeq = 0;
  safetyLocked = true;
  currentMode = MODE_SLEEP;
  cancelEmote();
  cancelSelfTest();
  clearRemoteCommand();
  stopMotors();
  if (showDizzy) dizzyUntilMs = millis() + DIZZY_DURATION_MS;
  Serial.printf("SAFETY_LOCK reason=%s\n", reason);
}

void resetModeState(RobotMode mode) {
  if (activeSid > blockedMaxSid) blockedMaxSid = activeSid;
  activeSid = 0;
  lastMoveSeq = 0;
  safetyLocked = false;
  currentMode = mode;
  modeStep = 0;
  modeStepStartedMs = millis();
  cancelEmote();
  cancelSelfTest();
  clearRemoteCommand();
  stopMotors();
  Serial.printf("MODE=%s\n", modeName(currentMode));
}

void startEmote(EmoteType emote) {
  if (activeSid > blockedMaxSid) blockedMaxSid = activeSid;
  activeSid = 0;
  lastMoveSeq = 0;
  safetyLocked = false;
  currentMode = MODE_SLEEP;
  cancelSelfTest();
  clearRemoteCommand();
  dizzyUntilMs = 0;
  activeEmote = emote;
  emoteStep = 0;
  emoteStepStartedMs = millis();
  stopMotors();
  Serial.printf("EMOTE=%s\n", emoteName(activeEmote));
}

void startSelfTest() {
  if (activeSid > blockedMaxSid) blockedMaxSid = activeSid;
  activeSid = 0;
  lastMoveSeq = 0;
  safetyLocked = false;
  currentMode = MODE_SLEEP;
  cancelEmote();
  clearRemoteCommand();
  dizzyUntilMs = 0;
  selfTestRunning = true;
  selfTestStep = 0;
  selfTestStepStartedMs = millis();
  selfTestStepLogged = false;
  stopMotors();
  Serial.println("SELFTEST=started");
}

void runSelfTest() {
  const uint8_t stepCount = sizeof(SELFTEST_STEPS) / sizeof(SELFTEST_STEPS[0]);
  if (selfTestStep >= stepCount) {
    cancelSelfTest();
    stopMotors();
    Serial.println("SELFTEST=finished");
    return;
  }

  if (millis() - selfTestStepStartedMs >= SELFTEST_STEPS[selfTestStep].durationMs) {
    selfTestStep++;
    selfTestStepStartedMs = millis();
    selfTestStepLogged = false;
    if (selfTestStep >= stepCount) {
      cancelSelfTest();
      stopMotors();
      Serial.println("SELFTEST=finished");
      return;
    }
  }

  const SelfTestStep& st = SELFTEST_STEPS[selfTestStep];
  if (!selfTestStepLogged) {
    selfTestStepLogged = true;
    Serial.printf("SELFTEST step=%s\n", st.label);
  }
#if ENABLE_MOTOR_OUTPUT
  pwmInitialized = true;
  analogWrite(PIN_INT1, st.d1);
  analogWrite(PIN_INT2, st.d2);
  analogWrite(PIN_INT3, st.d3);
  analogWrite(PIN_INT4, st.d4);
#else
  stopMotors();
#endif
}

void runEmote() {
  const MotionStep* steps = nullptr;
  uint8_t stepCount = 0;
  switch (activeEmote) {
    case EMOTE_SPIN:
      steps = EMOTE_SPIN_STEPS;
      stepCount = sizeof(EMOTE_SPIN_STEPS) / sizeof(EMOTE_SPIN_STEPS[0]);
      break;
    case EMOTE_SHAKE:
      steps = EMOTE_SHAKE_STEPS;
      stepCount = sizeof(EMOTE_SHAKE_STEPS) / sizeof(EMOTE_SHAKE_STEPS[0]);
      break;
    case EMOTE_WIGGLE:
      steps = EMOTE_WIGGLE_STEPS;
      stepCount = sizeof(EMOTE_WIGGLE_STEPS) / sizeof(EMOTE_WIGGLE_STEPS[0]);
      break;
    default:
      cancelEmote();
      stopMotors();
      return;
  }

  if (millis() - emoteStepStartedMs >= steps[emoteStep].durationMs) {
    emoteStep++;
    emoteStepStartedMs = millis();
    if (emoteStep >= stepCount) {
      cancelEmote();
      stopMotors();
      Serial.println("EMOTE=done");
      return;
    }
  }

  const float scale = speedScaleForGear(speedGear);
  const MotionStep& step = steps[emoteStep];
  drive(step.forward * scale, step.turn * scale);
}

void runSearchMode() {
  const uint8_t stepCount = sizeof(SEARCH_STEPS) / sizeof(SEARCH_STEPS[0]);
  if (millis() - modeStepStartedMs >= SEARCH_STEPS[modeStep].durationMs) {
    modeStep = (modeStep + 1) % stepCount;
    modeStepStartedMs = millis();
    if (modeStep == 0) searchTurnSign = random(2) ? 1 : -1;
  }
  const float scale = speedScaleForGear(speedGear);
  const MotionStep& step = SEARCH_STEPS[modeStep];
  float turn = step.turn;
  if (turn != 0.0f) turn *= searchTurnSign;
  drive(step.forward * scale, turn * scale);
}

void runExploreMode() {
  const uint8_t stepCount = sizeof(EXPLORE_STEPS) / sizeof(EXPLORE_STEPS[0]);
  if (millis() - modeStepStartedMs >= EXPLORE_STEPS[modeStep].durationMs) {
    modeStep = (modeStep + 1) % stepCount;
    modeStepStartedMs = millis();
    if (modeStep == 0) exploreTurnSign = random(2) ? 1 : -1;
  }
  const float scale = speedScaleForGear(speedGear);
  const MotionStep& step = EXPLORE_STEPS[modeStep];
  float turn = step.turn;
  if (turn != 0.0f) turn *= exploreTurnSign;
  drive(step.forward * scale, turn * scale);
}

void updateRobot() {
  if (wifiDropPending) {
    wifiDropPending = false;
    if (hasRemoteCommand || currentMode != MODE_SLEEP || activeEmote != EMOTE_NONE || selfTestRunning) {
      triggerSafetyLock("wifi_disconnected", true);
    }
  }

  if (safetyLocked) {
    stopMotors();
    return;
  }

  if (selfTestRunning) {
    runSelfTest();
    return;
  }

  if (hasRemoteCommand) {
    if ((millis() - lastMoveCommandMs) < DRIVE_FAILSAFE_MS) {
      const float scale = speedScaleForGear(speedGear);
      drive(joyY * scale, joyX * (scale * 0.85f));
      return;
    }
    triggerSafetyLock("heartbeat_timeout", true);
    return;
  }

  if (activeEmote != EMOTE_NONE) {
    runEmote();
    return;
  }

  if (currentMode == MODE_SLEEP) {
    stopMotors();
    return;
  }

  if (currentMode == MODE_SEARCH) runSearchMode();
  else if (currentMode == MODE_EXPLORE) runExploreMode();
}

void updateDisplay() {
  if (!displayReady) return;
  const uint32_t now = millis();
  const bool remote = remoteOverrideActive();
  const bool dizzy = dizzyActive();
  const bool dancing = (activeEmote != EMOTE_NONE) || selfTestRunning;
  const uint8_t modeVal = static_cast<uint8_t>(currentMode);
  const bool stateChanged = (modeVal != lastRenderedMode) ||
                            (remote != lastRenderedRemote) ||
                            (dizzy != lastRenderedDizzy) ||
                            (dancing != lastRenderedDancing);

  // Avoid unnecessary I2C transfers while in calm static sleep screen
  if (modeVal == MODE_SLEEP && !remote && !dizzy && !dancing && !stateChanged) return;
  const uint32_t minIntervalMs = (remote || dancing) ? 150 : 180;
  if (!stateChanged && (now - lastDisplayMs < minIntervalMs)) return;

  lastDisplayMs = now;
  lastRenderedMode = modeVal;
  lastRenderedRemote = remote;
  lastRenderedDizzy = dizzy;
  lastRenderedDancing = dancing;
  OledDisplay::render(modeVal, remote, joyX, joyY, dizzy, dancing, now);
}

void sendJsonStatus() {
  String json;
  json.reserve(450);
  json += "{\"mode\":";
  json += static_cast<uint8_t>(currentMode);
  json += ",\"modeName\":\"";
  json += modeName(currentMode);
  json += "\",\"remote\":";
  json += remoteOverrideActive() ? "true" : "false";
  json += ",\"locked\":";
  json += safetyLocked ? "true" : "false";
  json += ",\"x\":" + String(joyX, 2);
  json += ",\"y\":" + String(joyY, 2);
  json += ",\"speed\":" + String(speedGear);
  json += ",\"emote\":\"";
  json += emoteName(activeEmote);
  json += "\",\"selftest\":\"";
  json += selfTestRunning ? SELFTEST_STEPS[selfTestStep].label : "idle";
  json += "\",\"dizzy\":";
  json += dizzyActive() ? "true" : "false";
  json += ",\"motorOutput\":";
  json += ENABLE_MOTOR_OUTPUT ? "true" : "false";
  json += ",\"oled\":";
  json += displayReady ? "true" : "false";
  json += ",\"resetReason\":\"";
  json += bootResetReason;
  json += "\",\"stations\":" + String(WiFi.softAPgetStationNum());
  json += ",\"uptime\":" + String(millis() / 1000);
  json += "}";
  sendJson(200, json);
}

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleMove() {
  if (!server.hasArg("x") || !server.hasArg("y") || !server.hasArg("sid") || !server.hasArg("seq")) {
    sendJson(400, "{\"error\":\"x, y, sid and seq required\"}");
    return;
  }

  const uint64_t sid = parseU64(server.arg("sid"));
  const uint32_t seq = static_cast<uint32_t>(strtoul(server.arg("seq").c_str(), nullptr, 10));
  const bool isRelease = server.hasArg("release") && server.arg("release") == "1";
  const bool isArm = server.hasArg("arm") && server.arg("arm") == "1";

  if (sid == 0 || seq == 0) {
    sendJson(400, "{\"error\":\"invalid sid/seq\"}");
    return;
  }

  // Always allow release for current/newer session and immediately invalidate that session
  // so no delayed in-flight packet from the finished gesture can make the robot lurch.
  if (isRelease) {
    if (sid >= activeSid) {
      if (sid > blockedMaxSid) blockedMaxSid = sid;
      activeSid = 0;
      lastMoveSeq = 0;
      clearRemoteCommand();
      stopMotors();
    }
    sendJson(200, "{\"ok\":true,\"released\":true}");
    return;
  }

  // Drop any stale packet from an invalidated / timed-out / released gesture
  if (sid <= blockedMaxSid) {
    Serial.printf("DROP_STALE sid<=blocked seq=%lu\n", static_cast<unsigned long>(seq));
    sendJson(409, "{\"ok\":false,\"stale\":true,\"locked\":true}");
    return;
  }

  // If latched locked (after disconnect/timeout/E-Stop), require explicit arm=1 with fresh sid
  if (safetyLocked) {
    if (!isArm) {
      sendJson(423, "{\"ok\":false,\"locked\":true}");
      return;
    }
    safetyLocked = false;
    activeSid = sid;
    lastMoveSeq = seq;
    Serial.println("SAFETY_UNLOCK=armed");
  } else if (sid != activeSid) {
    // New gesture must explicitly arm=1 and be newer than any prior session
    if (!isArm || sid < activeSid) {
      sendJson(409, "{\"ok\":false,\"stale\":true}");
      return;
    }
    activeSid = sid;
    lastMoveSeq = seq;
  } else {
    // Same active session: strictly require monotonic increasing seq (drop delayed duplicates/reorders)
    if (seq <= lastMoveSeq) {
      sendJson(409, "{\"ok\":false,\"out_of_order\":true}");
      return;
    }
    lastMoveSeq = seq;
  }

  cancelEmote();
  cancelSelfTest();
  dizzyUntilMs = 0;
  joyX = clampUnit(server.arg("x").toFloat());
  joyY = clampUnit(server.arg("y").toFloat());
  hasRemoteCommand = true;
  lastMoveCommandMs = millis();
  sendJson(200, "{\"ok\":true}");
}

void handleMode() {
  if (!server.hasArg("value")) {
    sendJson(400, "{\"error\":\"value required\"}");
    return;
  }
  const int requested = server.arg("value").toInt();
  if (requested < MODE_SLEEP || requested > MODE_EXPLORE) {
    sendJson(400, "{\"error\":\"mode must be 1, 2 or 3\"}");
    return;
  }
  dizzyUntilMs = 0;
  resetModeState(static_cast<RobotMode>(requested));
  sendJson(200, "{\"ok\":true}");
}

void handleSpeed() {
  if (!server.hasArg("level")) {
    sendJson(400, "{\"error\":\"level required\"}");
    return;
  }
  const int lvl = server.arg("level").toInt();
  if (lvl < 1 || lvl > 3) {
    sendJson(400, "{\"error\":\"level must be 1, 2 or 3\"}");
    return;
  }
  speedGear = static_cast<uint8_t>(lvl);
  Serial.printf("SPEED=%u\n", speedGear);
  sendJson(200, String("{\"ok\":true,\"speed\":") + speedGear + "}");
}

void handleEmote() {
  if (!server.hasArg("name")) {
    sendJson(400, "{\"error\":\"name required\"}");
    return;
  }
  const String name = server.arg("name");
  if (name == "spin") startEmote(EMOTE_SPIN);
  else if (name == "shake") startEmote(EMOTE_SHAKE);
  else if (name == "wiggle") startEmote(EMOTE_WIGGLE);
  else {
    sendJson(400, "{\"error\":\"unknown emote\"}");
    return;
  }
  sendJson(200, String("{\"ok\":true,\"emote\":\"") + emoteName(activeEmote) + "\"}");
}

void handleSelfTest() {
  startSelfTest();
  sendJson(200, "{\"ok\":true,\"selftest\":\"started\"}");
}

void handleStop() {
  triggerSafetyLock("estop", true);
  sendJson(200, "{\"ok\":true,\"mode\":1,\"locked\":true}");
}

void setupServerRoutes() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, sendJsonStatus);
  server.on("/api/move", HTTP_GET, handleMove);
  server.on("/api/mode", HTTP_GET, handleMode);
  server.on("/api/speed", HTTP_GET, handleSpeed);
  server.on("/api/emote", HTTP_GET, handleEmote);
  server.on("/api/selftest", HTTP_GET, handleSelfTest);
  server.on("/api/stop", HTTP_GET, handleStop);
  server.on("/favicon.ico", HTTP_GET, []() {
    server.sendHeader("Connection", "close");
    server.send(204);
  });
  server.onNotFound([]() {
    sendJson(404, "{\"error\":\"not found\"}");
  });
}

void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
    Serial.printf("AP-EVENT station_connected total=%u\n", WiFi.softAPgetStationNum());
  } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
    const uint8_t remain = WiFi.softAPgetStationNum();
    Serial.printf("AP-EVENT station_disconnected reason=%u total=%u\n",
                  info.wifi_ap_stadisconnected.reason,
                  remain);
    if (remain == 0) {
      wifiDropPending = true;
    }
  }
}

void logWifiState() {
  if (millis() - lastWifiLogMs < 5000) return;
  lastWifiLogMs = millis();
  Serial.printf("AP-STATUS ip=%s ch=%u stations=%u mode=%s locked=%s speed=%u emote=%s remote=%s oled=%s rst=%s\n",
                WiFi.softAPIP().toString().c_str(),
                AP_CHANNEL,
                WiFi.softAPgetStationNum(),
                modeName(currentMode),
                safetyLocked ? "yes" : "no",
                speedGear,
                emoteName(activeEmote),
                remoteOverrideActive() ? "yes" : "no",
                displayReady ? "yes" : "no",
                bootResetReason);
}

void setup() {
  // FIRST: immediately clamp all 4 H-bridge pins LOW before any delay/Serial/Wi-Fi
  // to stop GPIO2 boot-time motor spin and prevent 18650 power-rail brownout.
  pinMode(PIN_INT1, OUTPUT);
  pinMode(PIN_INT2, OUTPUT);
  pinMode(PIN_INT3, OUTPUT);
  pinMode(PIN_INT4, OUTPUT);
  digitalWrite(PIN_INT1, LOW);
  digitalWrite(PIN_INT2, LOW);
  digitalWrite(PIN_INT3, LOW);
  digitalWrite(PIN_INT4, LOW);

  const esp_reset_reason_t rst = esp_reset_reason();
  bootResetReason = resetReasonName(rst);

  Serial.begin(115200);
  delay(80);
  randomSeed(micros());

  OledDisplay::init();
  displayReady = OledDisplay::ready;
  OledDisplay::render(static_cast<uint8_t>(MODE_SLEEP), false, 0.0f, 0.0f, false, false, millis());
  lastRenderedMode = static_cast<uint8_t>(MODE_SLEEP);
  lastRenderedRemote = false;
  lastRenderedDizzy = false;
  lastRenderedDancing = false;

  IPAddress apIp(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);

  WiFi.onEvent(onWifiEvent);
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  delay(100);
  WiFi.setSleep(false);
  WiFi.softAPConfig(apIp, gateway, subnet);
  const bool apStarted = WiFi.softAP(AP_SSID, AP_PASS, AP_CHANNEL, 0, 4);
  delay(50);
  // ESP32-C3 SuperMini max-stability RF profile:
  // 1) Pure 802.11b/g + 20MHz avoids fragile 802.11n HT bursts on mismatched ceramic antenna
  // 2) WPA2-PSK avoids Intel AX200 / phone Open-AP security-session churn
  // 3) 8.5 dBm avoids SuperMini RF self-interference & brownout spikes
  esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G);
  esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
  esp_wifi_set_ps(WIFI_PS_NONE);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  Serial.println();
  Serial.println("ESP32-C3 Edge Web Controller");
  Serial.printf("ResetReason=%s (%d)\n", bootResetReason, static_cast<int>(rst));
  Serial.printf("SoftAP started=%s ip=%s ssid=%s auth=WPA2 ch=%u proto=11bg txPower=8.5dBm\n",
                apStarted ? "true" : "false",
                WiFi.softAPIP().toString().c_str(),
                AP_SSID,
                AP_CHANNEL);
  Serial.printf("MotorOutput=%s OLED=%s Watchdog=%lums\n",
                ENABLE_MOTOR_OUTPUT ? "enabled" : "disabled",
                displayReady ? "yes" : "no",
                static_cast<unsigned long>(DRIVE_FAILSAFE_MS));

  setupServerRoutes();
  server.begin();
  resetModeState(MODE_SLEEP);
}

void loop() {
  server.handleClient();
  updateRobot();
  updateDisplay();
  logWifiState();
  delay(1);
}
