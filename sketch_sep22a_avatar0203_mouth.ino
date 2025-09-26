// sketch_sep22a_avatar0202_full.ino
// Full integrated sketch: custom portal on port 80, RoboEyes + RoboMouth, MQTT control.
// Requirements: TFT_eSPI (Bodmer), PubSubClient, ArduinoJson, Preferences

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>


#include "RoboEyesTFT_eSPI.h"
#include "RoboMouthTFT_eSPI.h"

//
// Config defaults
//
const char* apName = "RoboEyes-Setup";
const char* apPassword = "rob0eyes123";
const char* default_mqtt_server = "broker.hivemq.com";
const uint16_t default_mqtt_port = 1883;
const char* default_mqtt_topic  = "roboeyes/face";
const char* mqttClientId = "RoboEyesESP32";

//
// Globals and objects
//
TFT_eSPI tft = TFT_eSPI();
TFT_RoboEyes roboEyes(tft, true, 1);
TFT_RoboMouth roboMouth(tft);

WebServer server(80);
Preferences prefs;
WiFiClient espClient;
PubSubClient mqttClient(espClient);

String mqtt_server;
uint16_t mqtt_port;
String mqtt_topic;
String mqtt_user;
String mqtt_pass;

unsigned long blinkCloseTime = 0;
const unsigned long blinkDuration = 150; // ms

const unsigned long laughDuration = 3500;
unsigned long laughStartMillis = 0;
bool laughActive = false;

//
// Simple HTML pages (dark)
//
const char* rootPage = R"rawliteral(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>RoboEyes Setup</title>
<style>:root{color-scheme:dark}body{background:#0b0f12;color:#e6eef6;font-family:-apple-system,Segoe UI,Roboto,Arial;margin:0;padding:18px}
.card{max-width:720px;margin:18px auto;padding:18px;background:#0f1417;border:1px solid #20282c;border-radius:10px}
h1{color:#bfe9ff;margin:0 0 8px 0}p{color:#cfe8ff}code{background:#081016;color:#cbe8ff;padding:2px 6px;border-radius:4px}
.btn{display:inline-block;background:#2a9df4;color:#021425;padding:8px 12px;border-radius:6px;text-decoration:none}
.section{margin-top:12px}.small{color:#93a6b2;font-size:13px}
</style></head><body>
<div class="card"><h1>RoboEyes Setup</h1>
<p class="small">Open the configuration form to set Wi‑Fi and MQTT. After saving the device will try to join the network.</p>
<div class="section">
<a class="btn" href="/config">Open configuration form</a>
<a class="btn" href="/examples" style="margin-left:8px">Examples</a>
</div><div class="section small">Device IP (AP): <code>192.168.4.1</code></div></div></body></html>
)rawliteral";

const char* examplesPage = R"rawliteral(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>Examples</title>
<style>:root{color-scheme:dark}body{background:#0b0f12;color:#e6eef6;font-family:-apple-system,Segoe UI,Roboto,Arial;margin:0;padding:18px}.card{max-width:720px;margin:18px auto;padding:18px;background:#0f1417;border-radius:10px}code{background:#081016;padding:2px 6px;border-radius:4px}</style></head><body>
<div class="card"><h1>Example Commands</h1>
<p>Publish to the configured topic (default <code>roboeyes/face</code>):</p>
<ul>
<li><code>happy</code> — set eye expression</li>
<li><code>{"expr":"laugh"}</code> — JSON eye control</li>
<li><code>speak:hello how are you</code> — speak plain text</li>
<li><code>{"speak":"hello how are you"}</code> — speak via JSON</li>
<li><code>{"expr":"happy","speak":"hello"}</code> — both in one message</li>
</ul></div></body></html>
)rawliteral";

String makeConfigForm() {
  String ssid = prefs.getString("ssid", "");
  String ms = prefs.getString("mqtt_server", default_mqtt_server);
  String mp = String(prefs.getUInt("mqtt_port", default_mqtt_port));
  String mt = prefs.getString("mqtt_topic", default_mqtt_topic);
  String mu = prefs.getString("mqtt_user", "");
  String html = R"rawliteral(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>Configure</title>
<style>:root{color-scheme:dark}body{background:#0b0f12;color:#e6eef6;font-family:-apple-system,Segoe UI,Roboto,Arial;margin:0;padding:18px}.card{max-width:720px;margin:18px auto;padding:18px;background:#0f1417;border-radius:10px}label{display:block;margin-top:8px}.field{width:100%;padding:8px;border-radius:6px;border:1px solid #27414a;background:#081016;color:#cfe8ff}button{margin-top:12px;padding:10px 14px;border-radius:6px;border:none;background:#2a9df4;color:#021425}</style>
</head><body><div class="card"><h1>Configure Wi-Fi and MQTT</h1>
<form method="POST" action="/save">
<label>Wi-Fi SSID <input name="ssid" class="field" value=")rawliteral";
  html += ssid;
  html += R"rawliteral("></label>
<label>Wi-Fi Password <input name="wifipass" type="password" class="field" value=""></label>
<label>MQTT Server <input name="mqtt_server" class="field" value=")rawliteral";
  html += ms;
  html += R"rawliteral("></label>
<label>MQTT Port <input name="mqtt_port" class="field" value=")rawliteral";
  html += mp;
  html += R"rawliteral("></label>
<label>MQTT Topic <input name="mqtt_topic" class="field" value=")rawliteral";
  html += mt;
  html += R"rawliteral("></label>
<label>MQTT User <input name="mqtt_user" class="field" value=")rawliteral";
  html += mu;
  html += R"rawliteral("></label>
<label>MQTT Password <input name="mqtt_pass" type="password" class="field" value=""></label>
<button type="submit">Save and Connect</button>
</form></div></body></html>)rawliteral";
  return html;
}

//
// Helpers prototypes
//
void handleRoot();
void handleExamples();
void handleConfig();
void handleSave();
void startAP();
void loadPrefs();
void drawAPCard(const char* statusLine = nullptr);
void mqttCallback(char* topic, byte* payload, unsigned int length);
void connectMQTT();
String payloadToString(byte* payload, unsigned int length);
void showExpressionByName(const String &name);
void showExpressionByIndex(int idx);

//
// Display helper
//
void drawAPCard(const char* statusLine) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(8, 8);
  tft.print("RoboEyes Setup Mode");
  tft.setTextSize(2);
  tft.setCursor(8, 34);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.print("Connect to Wi‑Fi");
  tft.setTextSize(1);
  tft.setCursor(8, 68);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.print("AP SSID:");
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setCursor(8, 84);
  tft.print(apName);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setCursor(8, 104);
  tft.print("AP Pass:");
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setCursor(8, 120);
  tft.print(apPassword);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setCursor(8, tft.height() - 42);
  tft.print("AP IP:");
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.setCursor(8, tft.height() - 28);
  tft.print(WiFi.softAPIP().toString());
  if (statusLine) {
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.setCursor(8, tft.height() - 12);
    tft.print(statusLine);
  }
}

//
// Web handlers
//
void handleRoot() {
  server.sendHeader("Cache-Control","no-cache, no-store, must-revalidate");
  server.sendHeader("Pragma","no-cache");
  server.sendHeader("Expires","0");
  server.send(200, "text/html", rootPage);
}
void handleExamples() { server.send(200, "text/html", examplesPage); }
void handleConfig() { server.send(200, "text/html", makeConfigForm()); }

void handleSave() {
  if (server.method() != HTTP_POST) {
    server.send(405, "text/plain", "Method Not Allowed");
    return;
  }
  String ssid = server.arg("ssid");
  String wifipass = server.arg("wifipass");
  String ms = server.arg("mqtt_server");
  String mp = server.arg("mqtt_port");
  String mt = server.arg("mqtt_topic");
  String mu = server.arg("mqtt_user");
  String mpw = server.arg("mqtt_pass");

  prefs.begin("cfg", false);
  prefs.putString("ssid", ssid);
  prefs.putString("wifipass", wifipass);
  prefs.putString("mqtt_server", ms);
  prefs.putUInt("mqtt_port", (uint16_t)mp.toInt());
  prefs.putString("mqtt_topic", mt);
  prefs.putString("mqtt_user", mu);
  prefs.putString("mqtt_pass", mpw);
  prefs.end();

  String body = "<!doctype html><html><body><h2>Saved. Attempting to connect...</h2><p>The device will restart and try to join the Wi-Fi network you provided.</p></body></html>";
  server.send(200, "text/html", body);

  delay(500);
  ESP.restart();
}

//
// AP mode
//
void startAP() {
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_AP);
  IPAddress local_ip(192,168,4,1);
  IPAddress gateway(192,168,4,1);
  IPAddress subnet(255,255,255,0);
  WiFi.softAPConfig(local_ip, gateway, subnet);
  WiFi.softAP(apName, apPassword);
  Serial.print("AP started: "); Serial.println(apName);
  Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());
  drawAPCard("AP mode - open http://192.168.4.1/");
}

//
// load prefs and try to connect STA or start AP
//
void loadPrefs() {
  prefs.begin("cfg", true);
  String ssid = prefs.getString("ssid", "");
  String wifipass = prefs.getString("wifipass", "");
  mqtt_server = prefs.getString("mqtt_server", default_mqtt_server);
  mqtt_port = prefs.getUInt("mqtt_port", default_mqtt_port);
  mqtt_topic = prefs.getString("mqtt_topic", default_mqtt_topic);
  mqtt_user = prefs.getString("mqtt_user", "");
  mqtt_pass = prefs.getString("mqtt_pass", "");
  prefs.end();

  Serial.println("Loaded config:");
  Serial.print("ssid: "); Serial.println(ssid);
  if (ssid.length()) {
    Serial.println("Attempting to join Wi-Fi from prefs...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), wifipass.c_str());
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
      delay(200);
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("Joined Wi-Fi, IP: "); Serial.println(WiFi.localIP());
    } else {
      Serial.println("Failed to join saved Wi-Fi, falling back to AP mode");
      startAP();
    }
  } else {
    Serial.println("No Wi-Fi saved, starting AP mode");
    startAP();
  }
}

//
// MQTT helpers
//
String payloadToString(byte* payload, unsigned int length) {
  return String((char*)payload).substring(0, length);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = payloadToString(payload, length);
  msg.trim();
  Serial.print("MQTT msg ["); Serial.print(topic); Serial.print("]: "); Serial.println(msg);

  StaticJsonDocument<300> doc;
  DeserializationError err = deserializeJson(doc, msg);
  if (!err) {
    if (doc.containsKey("expr")) {
      String expr = doc["expr"].as<String>(); expr.trim(); expr.toLowerCase();
      showExpressionByName(expr);
    }
    if (doc.containsKey("speak")) {
      String sentence = doc["speak"].as<String>(); sentence.trim();
      if (sentence.length()) roboMouth.speak(sentence, roboMouth.defaultVisemeMs);
    }
    return;
  }

  // plain text support
  if (msg.startsWith("speak:") || msg.startsWith("Speak:")) {
    String sentence = msg.substring(msg.indexOf(':') + 1); sentence.trim();
    if (sentence.length()) roboMouth.speak(sentence, roboMouth.defaultVisemeMs);
    return;
  }

  String plain = msg; plain.toLowerCase();
  showExpressionByName(plain);
}

void connectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting to MQTT... ");
    bool ok = false;
    if (mqtt_user.length() > 0) {
      ok = mqttClient.connect(mqttClientId, mqtt_user.c_str(), mqtt_pass.c_str());
      if (ok) Serial.println("connected (auth)"); else { Serial.print("failed auth rc="); Serial.println(mqttClient.state()); }
    } else {
      ok = mqttClient.connect(mqttClientId);
      if (ok) Serial.println("connected (no auth)"); else { Serial.print("failed rc="); Serial.println(mqttClient.state()); }
    }
    if (ok) {
      mqttClient.subscribe(mqtt_topic.c_str());
      String statusTopic = String(mqtt_topic) + "/status";
      mqttClient.publish(statusTopic.c_str(), "RoboEyes online");
      break;
    } else {
      delay(2000);
    }
  }
}

//
// Eyes expression helpers
//
void setAllFlagsOff() {
  roboEyes.tired = false;
  roboEyes.angry = false;
  roboEyes.happy = false;
  roboEyes.curious = false;
  roboEyes.confused = false;
  roboEyes.laugh = false;
  roboEyes.autoblinker = true;
}

void showExpressionByName(const String &name) {
  String s = name; s.trim(); s.toLowerCase();
  setAllFlagsOff();

  if (s == "default" || s == "neutral" || s == "normal") {}
  else if (s == "happy") { roboEyes.happy = true; roboEyes.autoblinker = true; }
  else if (s == "angry") { roboEyes.angry = true; roboEyes.autoblinker = false; }
  else if (s == "tired" || s == "sleepy") { roboEyes.tired = true; roboEyes.autoblinker = false; }
  else if (s == "curious") { roboEyes.curious = true; roboEyes.autoblinker = true; }
  else if (s == "laugh" || s == "laughing") {
    roboEyes.laugh = true;
    roboEyes.happy = true;
    roboEyes.autoblinker = true;
    laughActive = true;
    laughStartMillis = millis();
  } else if (s == "confused") { roboEyes.confused = true; roboEyes.autoblinker = true; }
  else if (s == "blink") {
    roboEyes.eyeL_open = false; roboEyes.eyeR_open = false; roboEyes.autoblinker = false; blinkCloseTime = millis();
  } else {
    Serial.print("Unknown expr name: "); Serial.println(s);
  }
}

void showExpressionByIndex(int idx) {
  switch (idx) {
    case 0: showExpressionByName("default"); break;
    case 1: showExpressionByName("happy"); break;
    case 2: showExpressionByName("angry"); break;
    case 3: showExpressionByName("tired"); break;
    case 4: showExpressionByName("curious"); break;
    case 5: showExpressionByName("laugh"); break;
    case 6: showExpressionByName("confused"); break;
    case 7: showExpressionByName("blink"); break;
    default: Serial.printf("Unknown expression index %d\n", idx); break;
  }
}

//
// Setup + loop
//
void setup() {
  Serial.begin(115200);
  delay(100);

  // TFT init and portrait rotation
  tft.init();
  tft.setRotation(0); // portrait
  tft.fillScreen(TFT_BLACK);

  // RoboEyes init
  roboEyes.frameInterval = 30;
  roboEyes.begin(50);

  // RoboMouth: compute centered X based on screen and set Y under eyes
  int mouthW = roboMouth.width;
  int screenCenterX = tft.width() / 2;
  int mouthX = screenCenterX - (mouthW / 2);
  int mouthY = 200; // tune if needed; this places mouth under eyes for common layouts

  roboMouth.setPosition(mouthX, mouthY);
  roboMouth.defaultVisemeMs = 140;
  roboMouth.begin();

  // load prefs and start AP or join Wi-Fi
  loadPrefs();

  // web handlers and server
  server.on("/", handleRoot);
  server.on("/examples", handleExamples);
  server.on("/config", handleConfig);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  Serial.println("Web server started on port 80");

  // MQTT
  mqttClient.setCallback(mqttCallback);
  mqttClient.setServer(mqtt_server.c_str(), mqtt_port);
  if (WiFi.status() == WL_CONNECTED) connectMQTT();

  drawAPCard("Ready");
}

void loop() {
  server.handleClient();

  if (WiFi.status() == WL_CONNECTED) {
    if (!mqttClient.connected()) connectMQTT();
    mqttClient.loop();
  }

  // laugh auto-revert
  if (laughActive && millis() - laughStartMillis >= laughDuration) {
    laughActive = false;
    showExpressionByName("default");
  }

  // blink reopen logic
  if (blinkCloseTime != 0 && millis() - blinkCloseTime >= blinkDuration) {
    roboEyes.eyeL_open = true;
    roboEyes.eyeR_open = true;
    roboEyes.autoblinker = true;
    blinkCloseTime = 0;
  }

  // update eyes first, then mouth (mouth drawn on top)
  roboEyes.update();
  roboMouth.update();

  delay(roboEyes.frameInterval);
}
