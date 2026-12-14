#include <WiFi.h>
#include <WebServer.h>
#include <esp_system.h>
#include "web_ui.h"
#include "display.h"

// Safety switch: set to 0 when bench-testing without motor power
#define ENABLE_MOTOR_OUTPUT 1

// Dual-channel H-bridge (4-input PWM/GPIO control):
// IN1=GPIO3, IN2=GPIO2 (left motor), IN3=GPIO1, IN4=GPIO0 (right motor)
constexpr uint8_t PIN_INT1 = 3;
constexpr uint8_t PIN_INT2 = 2;
constexpr uint8_t PIN_INT3 = 1;
constexpr uint8_t PIN_INT4 = 0;

constexpr bool INVERT_LEFT_MOTOR = true;
constexpr bool INVERT_RIGHT_MOTOR = false;

constexpr char AP_SSID[] = "DesktopRobot-C3";
constexpr uint32_t DRIVE_FAILSAFE_MS = 1200;

enum RobotMode : uint8_t {
  MODE_SLEEP = 1,
  MODE_SEARCH = 2,
  MODE_EXPLORE = 3
};

struct MotionStep {
  float forward;
  float turn;
  uint16_t durationMs;
};

const MotionStep SEARCH_STEPS[] = {
  {0.00f, 0.00f, 300},
  {0.30f, 0.00f, 650},
  {0.00f, 0.00f, 250},
  {0.00f, 0.40f, 450},
  {0.30f, 0.00f, 650},
  {0.00f, 0.00f, 250},
  {0.00f, -0.40f, 450},
  {0.28f, 0.00f, 600},
  {0.00f, 0.00f, 300},
  {-0.18f, 0.00f, 300}
};

const MotionStep EXPLORE_STEPS[] = {
  {0.45f, 0.00f, 1500},
  {0.00f, 0.45f, 450},
  {0.40f, 0.00f, 1400},
  {-0.15f, 0.00f, 350},
  {0.00f, -0.45f, 500},
  {0.35f, 0.00f, 1200},
  {0.00f, 0.35f, 400},
  {0.42f, 0.00f, 1300}
};

WebServer server(80);
RobotMode currentMode = MODE_SLEEP;
float joyX = 0.0f;
float joyY = 0.0f;
bool hasRemoteCommand = false;
uint32_t lastMoveCommandMs = 0;
uint32_t modeStepStartedMs = 0;
uint8_t modeStep = 0;
int8_t exploreTurnSign = 1;
int8_t searchTurnSign = 1;
bool displayReady = false;
uint32_t lastDisplayMs = 0;
uint8_t lastRenderedMode = 0;
bool lastRenderedRemote = false;
uint32_t lastWifiLogMs = 0;

float clampUnit(float value) {
  if (value < -1.0f) return -1.0f;
  if (value > 1.0f) return 1.0f;
  return value;
}

const char* modeName(RobotMode mode) {
  switch (mode) {
    case MODE_SLEEP: return "sleep";
    case MODE_SEARCH: return "search";
    case MODE_EXPLORE: return "explore";
    default: return "unknown";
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

void setMotorChannel(uint8_t inA, uint8_t inB, float value, bool invert) {
#if !ENABLE_MOTOR_OUTPUT
  analogWrite(inA, 0);
  analogWrite(inB, 0);
  return;
#endif
  if (invert) value = -value;
  value = clampUnit(value);

  if (value > 0.04f) {
    const uint8_t duty = static_cast<uint8_t>(value * 255.0f);
    analogWrite(inA, duty);
    analogWrite(inB, 0);
  } else if (value < -0.04f) {
    const uint8_t duty = static_cast<uint8_t>(-value * 255.0f);
    analogWrite(inA, 0);
    analogWrite(inB, duty);
  } else {
    analogWrite(inA, 0);
    analogWrite(inB, 0);
  }
}

void drive(float forward, float turn) {
  forward = -forward;
  const float left = clampUnit(forward + turn);
  const float right = clampUnit(forward - turn);
  setMotorChannel(PIN_INT1, PIN_INT2, left, INVERT_LEFT_MOTOR);
  setMotorChannel(PIN_INT3, PIN_INT4, right, INVERT_RIGHT_MOTOR);
}

void stopMotors() {
  analogWrite(PIN_INT1, 0);
  analogWrite(PIN_INT2, 0);
  analogWrite(PIN_INT3, 0);
  analogWrite(PIN_INT4, 0);
}

bool remoteOverrideActive() {
  return hasRemoteCommand && ((millis() - lastMoveCommandMs) < DRIVE_FAILSAFE_MS);
}

void clearRemoteCommand() {
  hasRemoteCommand = false;
  lastMoveCommandMs = 0;
  joyX = 0.0f;
  joyY = 0.0f;
}

void resetModeState(RobotMode mode) {
  currentMode = mode;
  modeStep = 0;
  modeStepStartedMs = millis();
  clearRemoteCommand();
  stopMotors();
  Serial.printf("MODE=%s\n", modeName(currentMode));
}

void runSearchMode() {
  const uint8_t stepCount = sizeof(SEARCH_STEPS) / sizeof(SEARCH_STEPS[0]);
  if (millis() - modeStepStartedMs >= SEARCH_STEPS[modeStep].durationMs) {
    modeStep = (modeStep + 1) % stepCount;
    modeStepStartedMs = millis();
    if (modeStep == 0) searchTurnSign = random(2) ? 1 : -1;
  }
  const MotionStep& step = SEARCH_STEPS[modeStep];
  float turn = step.turn;
  if (turn != 0.0f) turn *= searchTurnSign;
  drive(step.forward, turn);
}

void runExploreMode() {
  const uint8_t stepCount = sizeof(EXPLORE_STEPS) / sizeof(EXPLORE_STEPS[0]);
  if (millis() - modeStepStartedMs >= EXPLORE_STEPS[modeStep].durationMs) {
    modeStep = (modeStep + 1) % stepCount;
    modeStepStartedMs = millis();
    if (modeStep == 0) exploreTurnSign = random(2) ? 1 : -1;
  }
  const MotionStep& step = EXPLORE_STEPS[modeStep];
  float turn = step.turn;
  if (turn != 0.0f) turn *= exploreTurnSign;
  drive(step.forward, turn);
}

void updateRobot() {
  if (hasRemoteCommand) {
    if ((millis() - lastMoveCommandMs) < DRIVE_FAILSAFE_MS) {
      drive(joyY * 0.85f, joyX * 0.70f);
      return;
    }
    // Control command timeout failsafe: clear stale remote state and stop motors immediately
    clearRemoteCommand();
    stopMotors();
    Serial.println("FAILSAFE=control_timeout");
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
  const bool remote = remoteOverrideActive();
  const uint8_t modeVal = static_cast<uint8_t>(currentMode);
  const bool stateChanged = (modeVal != lastRenderedMode) || (remote != lastRenderedRemote);

  // Avoid unnecessary I2C full-frame transfers while in static sleep screen
  if (modeVal == MODE_SLEEP && !remote && !stateChanged) return;
  if (!stateChanged && (millis() - lastDisplayMs < 180)) return;

  lastDisplayMs = millis();
  lastRenderedMode = modeVal;
  lastRenderedRemote = remote;
  OledDisplay::render(modeVal, remote, millis());
}

void sendJsonStatus() {
  String json;
  json.reserve(280);
  json += "{\"mode\":";
  json += static_cast<uint8_t>(currentMode);
  json += ",\"modeName\":\"";
  json += modeName(currentMode);
  json += "\",\"remote\":";
  json += remoteOverrideActive() ? "true" : "false";
  json += ",\"x\":" + String(joyX, 2);
  json += ",\"y\":" + String(joyY, 2);
  json += ",\"motorOutput\":";
  json += ENABLE_MOTOR_OUTPUT ? "true" : "false";
  json += ",\"oled\":";
  json += displayReady ? "true" : "false";
  json += ",\"stations\":" + String(WiFi.softAPgetStationNum());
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
  if (!server.hasArg("x") || !server.hasArg("y")) {
    sendJson(400, "{\"error\":\"x and y required\"}");
    return;
  }
  if (server.hasArg("release") && server.arg("release") == "1") {
    clearRemoteCommand();
    stopMotors();
  } else {
    joyX = clampUnit(server.arg("x").toFloat());
    joyY = clampUnit(server.arg("y").toFloat());
    hasRemoteCommand = true;
    lastMoveCommandMs = millis();
  }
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
  resetModeState(static_cast<RobotMode>(requested));
  sendJson(200, "{\"ok\":true}");
}

void handleStop() {
  resetModeState(MODE_SLEEP);
  Serial.println("ESTOP=triggered");
  sendJson(200, "{\"ok\":true,\"mode\":1}");
}

void setupServerRoutes() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, sendJsonStatus);
  server.on("/api/move", HTTP_GET, handleMove);
  server.on("/api/mode", HTTP_GET, handleMode);
  server.on("/api/stop", HTTP_GET, handleStop);
  server.on("/favicon.ico", HTTP_GET, []() {
    server.sendHeader("Connection", "close");
    server.send(204);
  });
  server.onNotFound([]() {
    sendJson(404, "{\"error\":\"not found\"}");
  });
}

void logWifiState() {
  if (millis() - lastWifiLogMs < 5000) return;
  lastWifiLogMs = millis();
  Serial.printf("AP-STATUS ip=%s stations=%u mode=%s remote=%s oled=%s\n",
                WiFi.softAPIP().toString().c_str(),
                WiFi.softAPgetStationNum(),
                modeName(currentMode),
                remoteOverrideActive() ? "yes" : "no",
                displayReady ? "yes" : "no");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  randomSeed(micros());

  const esp_reset_reason_t rst = esp_reset_reason();

  pinMode(PIN_INT1, OUTPUT);
  pinMode(PIN_INT2, OUTPUT);
  pinMode(PIN_INT3, OUTPUT);
  pinMode(PIN_INT4, OUTPUT);
  stopMotors();

  OledDisplay::init();
  displayReady = OledDisplay::ready;
  OledDisplay::render(static_cast<uint8_t>(MODE_SLEEP), false, millis());
  lastRenderedMode = static_cast<uint8_t>(MODE_SLEEP);
  lastRenderedRemote = false;

  IPAddress apIp(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  delay(200);
  WiFi.setSleep(false);
  // Raise TX power to 15 dBm for stable phone link while keeping current draw moderate on ESP32-C3
  WiFi.setTxPower(WIFI_POWER_15dBm);
  WiFi.softAPConfig(apIp, gateway, subnet);
  const bool apStarted = WiFi.softAP(AP_SSID, nullptr, 1, 0, 4);

  Serial.println();
  Serial.println("ESP32-C3 Edge Web Controller");
  Serial.printf("ResetReason=%s (%d)\n", resetReasonName(rst), static_cast<int>(rst));
  Serial.printf("SoftAP started=%s ip=%s ssid=%s\n",
                apStarted ? "true" : "false",
                WiFi.softAPIP().toString().c_str(),
                AP_SSID);
  Serial.printf("MotorOutput=%s OLED=%s\n",
                ENABLE_MOTOR_OUTPUT ? "enabled" : "disabled",
                displayReady ? "yes" : "no");

  setupServerRoutes();
  server.begin();
  resetModeState(MODE_SLEEP);
}

void loop() {
  server.handleClient();
  updateRobot();
  updateDisplay();
  logWifiState();
  delay(2);
}
