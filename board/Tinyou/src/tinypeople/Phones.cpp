#include "Phones.h"
#include <atomic>
#include <memory>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include "mbedtls/sha256.h"
#include "Away.h"
#include "Home.h"
#include "Plan.h"

namespace {
const char* HOST = "192.168.4.1";
// A phone often opens a second connection and says nothing on it. The library would wait five seconds for that one while the page stands still.
struct Server : WebServer {
  using WebServer::WebServer;
  void tick() {
    if (_currentStatus == HC_WAIT_READ && millis() - _statusChange > 250 && !client().available()) { closeClient(); _currentStatus = HC_NONE; }
    handleClient();
  }
} web(80);
Preferences store;
QueueHandle_t wishes;
SemaphoreHandle_t lock;
String ssid, password;
std::atomic<uint32_t> askedAt{0}, usedAt{0};      // when somebody at the screen wanted the page, and when a phone last used it
std::atomic<bool> asked{false}, serving{false}, closing{false};

struct Key { uint8_t hash[32]; };
Phones::Setup setup_;
Key keys[16];                  // oldest first
int keyCount = 0;

// guarded by lock, because the page runs beside the animation
Phones::State now_ = {};
char pairCode[33] = "";
uint32_t pairAt = 0;
bool paired = false;
uint32_t phoneTime = 0;
String planShown, festivalsShown, planNew, saidJson;  // saidJson: [number, local seconds, "id", "typed words"], oldest first
uint32_t saidCount = 0;
bool saidNew = false;                 // to be written down by another task, so the drawing does not wait for it

struct Guard { Guard() { xSemaphoreTake(lock, portMAX_DELAY); } ~Guard() { xSemaphoreGive(lock); } };

String randomHex() {
  uint8_t b[16];
  esp_fill_random(b, sizeof b);
  char s[33];
  for (int i = 0; i < 16; i++) sprintf(s + 2 * i, "%02x", b[i]);
  return s;
}

String randomWord(int n) {             // no letters that look alike
  static const char set[] = "abcdefghjkmnpqrstuvwxyz23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
  String s;
  while ((int)s.length() < n) { uint32_t r = esp_random() & 63; if (r < sizeof set - 1) s += set[r]; }
  return s;
}

bool same(const void* a, const void* b, size_t n) {      // takes equally long whether or not it matches
  uint8_t d = 0;
  for (size_t i = 0; i < n; i++) d |= ((const uint8_t*)a)[i] ^ ((const uint8_t*)b)[i];
  return d == 0;
}

Key fingerprint(const String& s) {
  Key k;
  mbedtls_sha256((const uint8_t*)s.c_str(), s.length(), k.hash, 0);
  return k;
}

void saveKeys() { store.putBytes("phones", keys, keyCount * sizeof(Key)); if (!keyCount) store.remove("phones"); }

int phone() {                          // which allowed phone is asking, or -1
  String c = web.header("Cookie");
  int at = c.indexOf("person=");
  if (at < 0 || (int)c.length() < at + 39) return -1;
  Key k = fingerprint(c.substring(at + 7, at + 39));
  int found = -1;
  for (int i = 0; i < keyCount; i++) if (same(k.hash, keys[i].hash, 32)) found = i;
  return found;
}

void answer(int code, const char* type, const String& body) {
  web.sendHeader("Cache-Control", "no-store");
  web.sendHeader("X-Content-Type-Options", "nosniff");
  web.send(code, type, body);
}

// Only over the hotspot, never from the home network the board may have joined.
bool here() { return web.header("Host") == HOST && web.client().localIP() == WiFi.softAPIP(); }

// Other websites cannot send this header or use this address, so they cannot press the buttons.
// Only this counts as use: a page that is just left open asks for news all the time, and would keep the line to AWS closed.
bool fromOurPage() { bool ok = here() && web.header("X-Person") == "1"; if (ok) usedAt = millis(); return ok; }

void sendPage() {
  if (web.client().localIP() != WiFi.softAPIP()) return answer(404, "text/plain", "");
  usedAt = millis();
  web.sendHeader("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
  web.sendHeader("Referrer-Policy", "no-referrer");
  web.sendHeader("X-Content-Type-Options", "nosniff");
  web.sendHeader("Cache-Control", "no-cache");
  web.sendHeader("Content-Encoding", "gzip");
  web.send_P(200, "text/html; charset=utf-8", (PGM_P)setup_.page, setup_.pageSize);
}

void sendPair() {
  static uint32_t lastTry = 0;
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (millis() - lastTry < 500) return answer(429, "text/plain", "slow down");
  lastTry = millis();
  String code = web.header("X-Code");
  {
    Guard g;
    bool ok = pairCode[0] && millis() - pairAt < setup_.pairMs && code.length() == 32 && same(code.c_str(), pairCode, 32);
    if (!ok) return answer(403, "text/plain", "no");
    pairCode[0] = 0;                   // works once
    paired = true;
  }
  String key = randomHex();
  if (keyCount == setup_.maxPhones) { memmove(keys, keys + 1, (setup_.maxPhones - 1) * sizeof(Key)); keyCount--; }
  keys[keyCount++] = fingerprint(key);
  saveKeys();
  web.sendHeader("Set-Cookie", "person=" + key + "; Max-Age=31536000; Path=/; HttpOnly; SameSite=Strict");
  answer(200, "text/plain", "ok");
}

void sendState() {
  if (!here() || phone() < 0) return answer(401, "text/plain", "not paired");
  Phones::State s;
  { Guard g; s = now_; }
  String j;
  j.reserve(2400);                     // in one piece, so the memory stays whole over the weeks
  j += String("{\"asleep\":") + (s.asleep ? "true" : "false") + ",\"knocking\":" + (s.knocking ? "true" : "false") +
             ",\"taps\":" + s.taps + ",\"answers\":" + s.answers + ",\"missed\":" + s.missed + ",\"working\":" + (s.working ? "true" : "false") + ",\"actions\":[";
  bool first = true;
  for (int i = 0; i < setup_.actionCount; i++) {
    if (!setup_.actions[i].listed) continue;
    j += String(first ? "" : ",") + "[\"" + setup_.actions[i].id + "\",\"" + setup_.actions[i].emoji + "\",\"" + setup_.actions[i].label + "\"]";
    first = false;
  }
  { Guard g; j += "],\"said\":[" + saidJson; }
  answer(200, "application/json", j + "]}");
}

void sendDo() {
  static uint32_t last = 0;
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (phone() < 0) return answer(401, "text/plain", "not paired");
  if (millis() - last < 300) return answer(429, "text/plain", "slow down");
  last = millis();
  Message m;
  if (!readMessage(web.header("X-Message").c_str(), m)) return answer(400, "text/plain", "not a message");
  answer(xQueueSend(wishes, &m, 0) == pdTRUE ? 200 : 429, "text/plain", "");
}

void sendClock() {
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (phone() < 0) return answer(401, "text/plain", "not paired");
  String t = web.header("X-Time");
  if (t.length() != 10 || strspn(t.c_str(), "0123456789") != 10) return answer(400, "text/plain", "not a time");
  Home::zone(web.header("X-Zone"));                            // the phone is beside the board, so it knows where that is
  { Guard g; phoneTime = strtoul(t.c_str(), nullptr, 10); }
  answer(200, "text/plain", "ok");
}

void sendPlan() {
  if (!here() || phone() < 0) return answer(401, "text/plain", "not paired");
  String s;
  { Guard g; s = planShown; }
  answer(200, "text/plain", s);
}

void sendFestivals() {
  if (!here() || phone() < 0) return answer(401, "text/plain", "not paired");
  String s;
  { Guard g; s = festivalsShown; }
  answer(200, "application/json", s.length() ? s : String("[]"));
}

void changePlan() {
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (phone() < 0) return answer(401, "text/plain", "not paired");
  if (web.clientContentLength() >= Plan::TEXT) return answer(413, "text/plain", "too long");
  std::unique_ptr<Plan> check(new Plan);        // too big for the stack
  String s = web.arg("plain");
  if (!check->read(s.c_str())) return answer(400, "text/plain", "not a plan");
  { Guard g; planShown = planNew = s; }
  answer(200, "text/plain", "ok");
}

void sendForget() {                    // a phone can remove itself
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  int i = phone();
  if (i < 0) return answer(401, "text/plain", "not paired");
  memmove(keys + i, keys + i + 1, (keyCount - i - 1) * sizeof(Key));
  keyCount--;
  saveKeys();
  web.sendHeader("Set-Cookie", "person=; Max-Age=0; Path=/; HttpOnly; SameSite=Strict");
  answer(200, "text/plain", "ok");
}

// Home Wi-Fi. The password goes in but never comes out.
void sendHome() {
  if (!here() || phone() < 0) return answer(401, "text/plain", "not paired");
  if (web.hasArg("look")) usedAt = millis();                                       // somebody is choosing a network
  static const char* names[] = { "off", "joining", "joined", "password", "missing", "failed", "address", "weak", "security" };
  String n = Home::name();
  n.replace("\\", "\\\\");
  n.replace("\"", "\\\"");
  answer(200, "application/json", String("{\"state\":\"") + names[Home::state()] + "\",\"name\":\"" + n + "\",\"code\":" + Home::reason() + ",\"signal\":" + Home::signal() + ",\"near\":" + (web.hasArg("look") ? Home::nearby() : String("null")) + "}");
}

void changeHome() {                     // first line the name, second line the password; empty = leave
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (phone() < 0) return answer(401, "text/plain", "not paired");
  if (web.clientContentLength() > 200) return answer(413, "text/plain", "too long");
  String s = web.arg("plain");
  int cut = s.indexOf('\n');
  if (!s.length()) { Home::leave(); return answer(200, "text/plain", "ok"); }
  if (cut < 0) return answer(400, "text/plain", "not a network");
  bool ok = Home::join(s.substring(0, cut), s.substring(cut + 1));
  answer(ok ? 200 : 400, "text/plain", ok ? "ok" : "not a network");
}

// Messages from anywhere. The code goes in but never comes out.
void sendAway() {
  if (!here() || phone() < 0) return answer(401, "text/plain", "not paired");
  static const char* names[] = { "off", "nowifi", "joining", "connecting", "on", "code", "failed" };      // the line rests while this page is open
  answer(200, "application/json", String("{\"state\":\"") + (Away::joined() && Away::state() != Away::Joining ? "paused" : names[Away::state()]) + "\",\"phones\":" + Away::count() + "}");
}

void changeAway() {                     // the line from the setup page; empty = leave
  if (!fromOurPage()) return answer(403, "text/plain", "no");
  if (phone() < 0) return answer(401, "text/plain", "not paired");
  if (web.clientContentLength() > 200) return answer(413, "text/plain", "too long");
  String s = web.arg("plain");
  if (!s.length()) { Away::leave(); return answer(200, "text/plain", "ok"); }
  bool ok = Away::join(s);
  answer(ok ? 200 : 400, "text/plain", ok ? "ok" : "not a code");
}

void serve(void*) {
  web.begin();
  while (!closing) { web.tick(); vTaskDelay(pdMS_TO_TICKS(5)); }
  web.stop();
  serving = false;
  vTaskDelete(nullptr);
}

// Before the board has joined AWS its own hotspot is always there. Afterwards it opens only when somebody asks for it at the screen,
// and the line to AWS rests meanwhile: there is not enough memory for both. Messages wait in AWS.
void hotspot() {
  static bool up = false, joinedBefore = false;
  bool joined = Away::joined();
  uint32_t now = millis();
  if (joined && !joinedBefore && up) { asked = true; askedAt = usedAt = now; }                    // joined from the page, which is still open
  joinedBefore = joined;
  if (asked && ((int32_t)(now - askedAt) > 20 * 60000 || ((int32_t)(now - askedAt) > 180000 && (int32_t)(now - usedAt) > 120000))) asked = false;
  bool want = !joined || asked;
  Away::pause(joined && want);
  if (want && up && closing) {                                                                   // wanted again before it was quite closed
    if (serving) return;
    WiFi.softAPdisconnect(true);
    up = false;
  }
  if (want == up) return;
  if (want) {
    if (joined && !Away::resting()) return;
    WiFi.softAP(ssid.c_str(), password.c_str(), 6, 0, 4);
    closing = false;
    serving = true;
    if (xTaskCreatePinnedToCore(serve, "page", 8192, nullptr, 1, nullptr, 0) != pdPASS) { serving = false; return; }
  } else {
    closing = true;
    if (serving) return;
    WiFi.softAPdisconnect(true);
  }
  up = want;
  Serial.printf("[page] %s, free memory %u, largest piece %u\n", up ? "open" : "closed", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

void watch(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    Home::tick();
    hotspot();
    String s;
    uint32_t n = 0;
    { Guard g; if (saidNew) { saidNew = false; s = saidJson; n = saidCount; } }
    if (s.length()) { store.putString("said", s); store.putUInt("saidn", n); }
  }
}
}  // namespace

void Phones::begin(const Setup& s) {
  setup_ = s;
  if (setup_.maxPhones > 16) setup_.maxPhones = 16;
  lock = xSemaphoreCreateMutex();
  wishes = xQueueCreate(4, sizeof(Message));
  store.begin("phones", false);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);                     // the radio also feeds the random number generator
  ssid = store.getString("ssid", "");
  password = store.getString("pass", "");
  if (password.length() < 12) {
    ssid = String(setup_.wifiName) + "-" + randomWord(4);
    password = randomWord(16);
    store.putString("ssid", ssid);
    store.putString("pass", password);
  }
  saidJson = store.getString("said", "");
  saidCount = store.getUInt("saidn", 0);
  size_t n = store.getBytesLength("phones");
  if (n && n <= setup_.maxPhones * sizeof(Key) && n % sizeof(Key) == 0) { store.getBytes("phones", keys, n); keyCount = n / sizeof(Key); }
  Home::begin(setup_.timezone);

  static const char* wanted[] = { "Host", "Cookie", "X-Person", "X-Code", "X-Message", "X-Time", "X-Zone" };
  web.collectHeaders(wanted, 7);
  web.on("/", HTTP_GET, sendPage);
  web.on("/state", HTTP_GET, sendState);
  web.on("/pair", HTTP_POST, sendPair);
  web.on("/do", HTTP_POST, sendDo);
  web.on("/clock", HTTP_POST, sendClock);
  web.on("/plan", HTTP_GET, sendPlan);
  web.on("/plan", HTTP_POST, changePlan);
  web.on("/festivals", HTTP_GET, sendFestivals);
  web.on("/home", HTTP_GET, sendHome);
  web.on("/home", HTTP_POST, changeHome);
  web.on("/away", HTTP_GET, sendAway);
  web.on("/away", HTTP_POST, changeAway);
  web.on("/forget", HTTP_POST, sendForget);
  web.onNotFound([]() { answer(404, "text/plain", ""); });
  xTaskCreatePinnedToCore(watch, "wifi-watch", 4608, nullptr, 1, nullptr, 0);
}

void Phones::publish(const State& s) { Guard g; now_ = s; }
bool Phones::takeClock(uint32_t& t) { Guard g; t = phoneTime; phoneTime = 0; return t != 0; }
void Phones::showPlan(const char* text) { Guard g; planShown = text; }
void Phones::showFestivals(const char* json) { Guard g; festivalsShown = json; }
bool Phones::takePlan(String& t) { Guard g; t = planNew; planNew = ""; return t.length() > 0; }
void Phones::said(const char* id, uint32_t at, const char* text) {
  String t;                                                    // signs that mean something in JSON, or to the counting below
  for (const char* c = text; *c; c++) { if (strchr("\"\\[]", *c)) { char u[8]; snprintf(u, sizeof u, "\\u%04x", *c); t += u; } else t += *c; }
  Guard g;
  int kept = 0;
  for (char c : saidJson) kept += c == '[';
  if (kept >= 6) saidJson.remove(0, saidJson.indexOf("],") + 2);
  saidJson += String(saidJson.length() ? "," : "") + "[" + ++saidCount + "," + at + ",\"" + id + "\"" + (t.length() ? ",\"" + t + "\"" : String()) + "]";
  saidNew = true;
}
bool Phones::take(Message& m) { return xQueueReceive(wishes, &m, 0) == pdTRUE; }
String Phones::wifiCode() {
  askedAt = usedAt = millis();
  asked = true;
  return "WIFI:T:WPA;S:" + ssid + ";P:" + password + ";;";
}
bool Phones::open() { return asked; }
void Phones::close() { asked = false; }
String Phones::openPairing() {
  String c = randomHex();
  askedAt = usedAt = millis();
  Guard g;
  strcpy(pairCode, c.c_str());
  pairAt = millis();
  return String("http://") + HOST + "/#" + c;
}
void Phones::closePairing() { Guard g; pairCode[0] = 0; }
bool Phones::takePaired() { Guard g; bool p = paired; paired = false; return p; }
int Phones::connected() { return WiFi.softAPgetStationNum(); }
int Phones::count() { return keyCount; }
void Phones::forgetAll() { { Guard g; saidJson = ""; saidNew = false; keyCount = 0; } store.clear(); Home::leave(true); }
