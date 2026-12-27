#include "Home.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <atomic>
#include <time.h>

namespace {
Preferences store;
SemaphoreHandle_t lock_ = xSemaphoreCreateRecursiveMutex();                                  // the page and the screen both ask
struct Guard { Guard() { xSemaphoreTakeRecursive(lock_, portMAX_DELAY); } ~Guard() { xSemaphoreGiveRecursive(lock_); } };
String name_, password_;                    // in use or being tried
String told_;                               // the name to talk about: the one tried last
bool trying_ = false;                       // typed just now and not proven yet
std::atomic<int> state_{Home::Off}, lost_{0};
std::atomic<bool> linked_{false};           // the network let the board in; an address may still be missing
enum { Looking, Linking, Pausing } step_ = Looking;
uint32_t nextTry_ = 0, startedAt_ = 0, stepAt_ = 0;
int failures_ = 0, tries_ = 0, refused_ = 0, unseen_ = 0;
int channel_ = 0, signal_ = 0, reason_ = 0;           // of the last look and the last refusal
String zone_;
const int WEAK = -80;                       // dBm; below this a link often breaks off

void step(decltype(step_) s) { step_ = s; stepAt_ = millis(); }

void look() {                               // first see what is there: it tells a network that is missing from one that refuses, and saves searching all channels again
  step(Looking);
  if (WiFi.scanComplete() != WIFI_SCAN_RUNNING) { WiFi.scanDelete(); WiFi.scanNetworks(true); }
}

void link() {
  step(Linking);
  lost_ = 0;
  linked_ = false;
  tries_++;
  WiFi.begin(name_.c_str(), password_.length() ? password_.c_str() : nullptr, channel_);
}

void start() {
  state_ = Home::Joining;
  told_ = name_;
  startedAt_ = millis();
  tries_ = refused_ = unseen_ = channel_ = signal_ = reason_ = 0;
  look();
}

void load() {
  name_ = store.getString("name", "");
  password_ = store.getString("pass", "");
}

// Never prints a name or a password.
void failed(Home::State why) {
  static const char* const WORDS[] = { "off", "joining", "joined", "wrong password", "not found", "no answer", "no address", "weak signal", "kind of security not supported" };
  Serial.printf("[wifi] gave up: %s, last reason %d, signal %d, %d tries, free memory %u\n", WORDS[why], reason_, signal_, tries_, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
  WiFi.disconnect(false, false);
  lost_ = 0;
  state_ = why;
  if (trying_ && (why == Home::WrongPassword || store.isKey("name"))) { trying_ = false; failures_ = 0; load(); nextTry_ = millis() + 60000; return; }     // back to the network that worked
  static const uint16_t WAIT[] = { 10, 30, 60, 300 };                                             // looking for it disturbs the hotspot, so ever less often
  nextTry_ = millis() + WAIT[min(failures_, 3)] * 1000UL;
  failures_++;
}

// Goes on with joining. One refusal says little: routers often turn the first try away, so it tries again for a while.
void join() {
  uint32_t now = millis();
  if (step_ == Looking) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING && now - stepAt_ < 15000) return;
    int best = -1;
    for (int i = 0; i < n; i++) if (WiFi.SSID(i) == name_ && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
    if (best < 0) {
      WiFi.scanDelete();
      Serial.printf("[wifi] not among the %d networks heard\n", n);
      if (++unseen_ < 2) return look();
      channel_ = 0;                                                                              // a hidden network does not show, but may still answer
      return link();
    }
    channel_ = WiFi.channel(best);
    signal_ = WiFi.RSSI(best);
    int kind = WiFi.encryptionType(best);
    WiFi.scanDelete();
    Serial.printf("[wifi] heard it on channel %d, signal %d, security %d\n", channel_, signal_, kind);
    if (kind == WIFI_AUTH_WEP || kind == WIFI_AUTH_WPA_PSK || kind == WIFI_AUTH_ENTERPRISE || kind == WIFI_AUTH_WPA3_ENT_192 || kind == WIFI_AUTH_WPA3_ENTERPRISE || kind == WIFI_AUTH_WPA2_WPA3_ENTERPRISE || kind == WIFI_AUTH_WPA_ENTERPRISE) return failed(Home::Unsupported);
    return link();
  }
  if (step_ == Pausing) { if (now - stepAt_ > 700) link(); return; }
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress()) {
    if (trying_) { store.putString("name", name_); store.putString("pass", password_); trying_ = false; }
    failures_ = 0;
    signal_ = WiFi.RSSI();
    Serial.printf("[wifi] joined after %lu ms and %d tries, signal %d\n", now - startedAt_, tries_, signal_);
    state_ = Home::Joined;
    configTzTime(zone_.c_str(), "pool.ntp.org", "time.google.com");
    return;
  }
  int why = lost_;
  bool late = now - startedAt_ > 45000;
  if (why) {
    reason_ = why;
    Serial.printf("[wifi] refused, reason %d, try %d\n", why, tries_);
    if (why == WIFI_REASON_NO_AP_FOUND && unseen_ >= 2) return failed(Home::NotFound);
    if (why == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY || why == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD) return failed(Home::Unsupported);
    if (why == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || why == WIFI_REASON_HANDSHAKE_TIMEOUT || why == WIFI_REASON_AUTH_FAIL || why == WIFI_REASON_MIC_FAILURE) refused_++;
    if (refused_ >= 3) return failed(signal_ < WEAK ? Home::Weak : Home::WrongPassword);
    if (tries_ >= 8 || late) return failed(signal_ && signal_ < WEAK ? Home::Weak : Home::Failed);
    channel_ = 0;                                                                                // it may have moved, or another of its boxes may take the board
    WiFi.disconnect(false, false);
    return step(Pausing);
  }
  if (linked_ && now - stepAt_ > 20000) return failed(Home::NoAddress);
  if (late) return failed(signal_ && signal_ < WEAK ? Home::Weak : Home::Failed);
  if (!linked_ && now - stepAt_ > 12000) { WiFi.disconnect(false, false); step(Pausing); }        // no word at all
}

bool plain(const String& s) { for (char c : s) if ((uint8_t)c < 32 || c == 127) return false; return true; }
}  // namespace

void Home::begin(const char* timezone) {
  store.begin("home", false);
  zone_ = store.getString("zone", timezone);
  load();
  told_ = name_;
  WiFi.setAutoReconnect(false);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);                    // with several boxes of one name, the strongest
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t e) {
    int why = e.wifi_sta_disconnected.reason;
    linked_ = false;
    if (why != WIFI_REASON_ASSOC_LEAVE) lost_ = why ? why : 1;    // leaving is the board's own doing
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) { linked_ = true; }, ARDUINO_EVENT_WIFI_STA_CONNECTED);
  setenv("TZ", zone_.c_str(), 1);
  tzset();
  nextTry_ = millis() + 1500;
}

void Home::tick() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 200) return;
  last = now;
  Guard g;
  if (state_ == Joining) {
    ::join();
  } else if (state_ == Joined) {
    if (WiFi.status() != WL_CONNECTED) { reason_ = lost_; signal_ = 0; tries_ = 0; failed(Failed); nextTry_ = now + 2000; }        // lost it: back at once
  } else if (name_.length() && (int32_t)(now - nextTry_) >= 0 && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
    start();
  }
}

bool Home::join(const String& name, const String& password) {
  size_t n = password.length();
  if (!name.length() || name.length() > 32 || (n && (n < 8 || n > 63)) || !plain(name) || !plain(password)) return false;
  Guard g;
  WiFi.disconnect(false, false);
  name_ = name;
  password_ = password;
  trying_ = true;
  failures_ = 0;
  state_ = Joining;                          // the page asks at once
  start();
  return true;
}

void Home::zone(const String& timezone) {
  size_t n = timezone.length();
  if (n < 4 || n > 60 || timezone[0] != '<' || strspn(timezone.c_str(), "<>+-:,./0123456789M") != n) return;
  Guard g;
  if (timezone == zone_) return;
  zone_ = timezone;
  store.putString("zone", zone_);
  setenv("TZ", zone_.c_str(), 1);
  tzset();
}

void Home::leave(bool all) {
  Guard g;
  store.remove("name");
  store.remove("pass");
  if (all) store.remove("zone");
  name_ = password_ = told_ = "";
  trying_ = false;
  state_ = Off;
  WiFi.disconnect(false, true);
}

Home::State Home::state() { return (State)state_.load(); }
String Home::name() { Guard g; return told_; }
int Home::signal() { return signal_; }
int Home::reason() { return reason_; }

int Home::nearby(char (*names)[33], int room) {
  Guard g;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return -1;
  if (n < 0) { if (state_ != Joining) WiFi.scanNetworks(true); return -1; }
  int listed = 0;
  for (int i = 0; i < n && listed < room; i++) {                          // strongest first
    String s = WiFi.SSID(i);
    bool again = !s.length() || s.length() > 32 || !plain(s);
    for (int k = 0; k < listed && !again; k++) again = s == names[k];
    if (!again) strcpy(names[listed++], s.c_str());
  }
  WiFi.scanDelete();                                                      // the next question looks again
  return listed;
}

String Home::nearby() {
  char names[15][33];
  int n = nearby(names, 15);
  if (n < 0) return "null";
  String j = "[";
  for (int i = 0; i < n; i++) {
    String s = names[i];
    s.replace("\\", "\\\\");
    s.replace("\"", "\\\"");
    j += String(i ? "," : "") + "\"" + s + "\"";
  }
  return j + "]";
}

bool Home::localTime(int64_t& seconds) {
  time_t t = time(nullptr);
  if (t < 1780000000) return false;                                       // before 2026: not set yet
  struct tm l, u;
  localtime_r(&t, &l);
  gmtime_r(&t, &u);
  int days = l.tm_year != u.tm_year ? (l.tm_year > u.tm_year ? 1 : -1) : l.tm_yday - u.tm_yday;
  seconds = (int64_t)t + days * 86400 + (l.tm_hour - u.tm_hour) * 3600 + (l.tm_min - u.tm_min) * 60;
  return true;
}
