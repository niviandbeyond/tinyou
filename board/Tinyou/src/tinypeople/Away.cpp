#include "Away.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include <esp_http_client.h>
#include <mqtt_client.h>
#include <atomic>
#include <memory>
#include "Home.h"
#include "Lock.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/pk.h"
#include "mbedtls/x509_csr.h"

namespace {
// Amazon Root CA 1 and 3, from amazontrust.com/repository. Only servers with a certificate from these are trusted.
const char ROOTS[] = R"PEM(-----BEGIN CERTIFICATE-----
MIIDQTCCAimgAwIBAgITBmyfz5m/jAo54vB4ikPmljZbyjANBgkqhkiG9w0BAQsF
ADA5MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6
b24gUm9vdCBDQSAxMB4XDTE1MDUyNjAwMDAwMFoXDTM4MDExNzAwMDAwMFowOTEL
MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv
b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj
ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM
9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw
IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6
VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L
93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm
jgSubJrIqg0CAwEAAaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMC
AYYwHQYDVR0OBBYEFIQYzIU07LwMlJQuCFmcx7IQTgoIMA0GCSqGSIb3DQEBCwUA
A4IBAQCY8jdaQZChGsV2USggNiMOruYou6r4lK5IpDB/G/wkjUu0yKGX9rbxenDI
U5PMCCjjmCXPI6T53iHTfIUJrU6adTrCC2qJeHZERxhlbI1Bjjt/msv0tadQ1wUs
N+gDS63pYaACbvXy8MWy7Vu33PqUXHeeE6V/Uq2V8viTO96LXFvKWlJbYK8U90vv
o/ufQJVtMVT8QtPHRh8jrdkPSHCa2XV4cdFyQzR1bldZwgJcJmApzyMZFo6IQ6XU
5MsI+yMRQ+hDKXJioaldXgjUkK642M4UwtBV8ob2xJNDd2ZhwLnoQdeXeGADbkpy
rqXRfboQnoZsG4q5WTP468SQvvG5
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIBtjCCAVugAwIBAgITBmyf1XSXNmY/Owua2eiedgPySjAKBggqhkjOPQQDAjA5
MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6b24g
Um9vdCBDQSAzMB4XDTE1MDUyNjAwMDAwMFoXDTQwMDUyNjAwMDAwMFowOTELMAkG
A1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJvb3Qg
Q0EgMzBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABCmXp8ZBf8ANm+gBG1bG8lKl
ui2yEujSLtf6ycXYqm0fc4E7O5hrOXwzpcVOho6AF2hiRVd9RFgdszflZwjrZt6j
QjBAMA8GA1UdEwEB/wQFMAMBAf8wDgYDVR0PAQH/BAQDAgGGMB0GA1UdDgQWBBSr
ttvXBp43rDCGB5Fwx5zEGbF4wDAKBggqhkjOPQQDAgNJADBGAiEA4IWSoxe3jfkr
BqWTrBqYaGFy+uGh0PsceGCmQ5nFuMQCIQCcAu/xlJyzlvnrxir4tiz+OpAUFteM
YyRIHN8wfdVoOw==
-----END CERTIFICATE-----
)PEM";
const char* UP = "tinyou/desk/up";
const char* DOWN = "tinyou/desk/down";
const int PHONES = 8, WAITING = 16;
const uint32_t PAIR_MS = 180000;

struct Mail { Message m; int64_t sent; bool mine; };
struct Said { char id[16], text[Away::TEXT + 1], but[9]; };
struct Reply { Said what; char phone[9]; uint64_t n; int ticket; };         // ticket = the number MQTT gave it, 0 = not on its way

Preferences store;
SemaphoreHandle_t lock = xSemaphoreCreateRecursiveMutex();                 // MQTT, the page and the screen run beside each other
struct Guard { Guard() { xSemaphoreTakeRecursive(lock, portMAX_DELAY); } ~Guard() { xSemaphoreGiveRecursive(lock); } };
QueueHandle_t mail, spoken, calIn, calOut, songs;                                                  // in, and the replies picked on the screen. So the drawing never waits for the lock
std::atomic<int> count_{0}, helper_{-1};
std::atomic<bool> paired{false};
esp_mqtt_client_handle_t mqtt = nullptr;
String host, cert, key, pageAt, code_, him_, her_;
Lock::Phone phones[PHONES], coming = {};                                    // coming = the phone whose code is on the screen
int phoneCount = 0;
uint32_t comingAt = 0;
bool tellAgain = false;
bool full = false;                                                          // letters are waiting that did not fit; they are asked for again
Reply reply[WAITING];
int replies = 0;
uint8_t calKey[32];
uint64_t calSince = 0;                                                      // how far the calendar was read
bool calAsk = false, calGap = false;
uint32_t calAskAt = 0;
std::atomic<bool> calNew{false};
struct { char id[9]; uint8_t key[32]; } songOf = {};                        // whose music, and the key to her sign-in at the post office
Away::Music music_ = Away::NoMusic;
uint64_t songSeen = 0;
char coverOf[13] = "";                                                      // which cover is kept below, so it comes only once
uint8_t coverNow[Away::COVER];
uint32_t songAt = 0, songWait = 0;                                          // when it was asked for, and how long until the next time
int early[8], earlyAt = 0;                                                  // answers that came before their ticket was written down
std::atomic<int> state_{Away::Off};
std::atomic<int> lineError{0}, tlsError{0};
std::atomic<bool> stuck_{false};
uint32_t fine = 0, again = 0;                                               // the last time that nothing was wrong with the line, and when it was last made new
bool wasOn = false;
std::atomic<bool> paused_{false}, resting_{false}, awake_{true};

uint64_t now() { timeval t; gettimeofday(&t, nullptr); return (uint64_t)t.tv_sec * 1000 + t.tv_usec / 1000; }
bool clockSet() { return time(nullptr) > 1780000000; }

Lock::Phone* find(const char* id);
int helperAt() { for (int i = 0; i < phoneCount; i++) if (phones[i].helper) return i; return -1; }
void noSong() { songOf = {}; coverOf[0] = 0; store.remove("song"); static const Away::Song none = {}; xQueueOverwrite(songs, &none); }
void keepPhones() { count_ = phoneCount; helper_ = helperAt(); store.putBytes("phones", phones, phoneCount * sizeof(Lock::Phone)); if (!phoneCount) store.remove("phones"); if (songOf.id[0] && !find(songOf.id)) noSong(); }
void keepReplies() { store.putBytes("replies", reply, replies * sizeof(Reply)); if (!replies) store.remove("replies"); }

Lock::Phone* find(const char* id) {
  if (coming.id[0] && !strcmp(coming.id, id)) return &coming;
  for (int i = 0; i < phoneCount; i++) if (!strcmp(phones[i].id, id)) return &phones[i];
  return nullptr;
}

// MQTT holds a lock of its own while it calls heard(). So other tasks must never call it while they hold ours: run() writes
// a letter under our lock, lets go, and then hands it over.

// The post office learns which phones may use it, never their keys.
String hello() {
  static uint64_t last = 0;
  last = max(last + 1, now());
  String s = "{\"t\":\"hi\",\"at\":" + String(last) + ",\"phones\":{";
  char b[Lock::BADGE];
  bool first = true;
  auto add = [&](const Lock::Phone& p) { if (Lock::badge(p, b)) { s += String(first ? "" : ",") + "\"" + p.id + "\":\"" + b + "\""; first = false; } };
  for (int i = 0; i < phoneCount; i++) add(phones[i]);
  if (coming.id[0]) add(coming);
  return s + "}}";
}

String letter(Reply& r) {                                                   // "" = it cannot be sent any more
  Lock::Phone* p = find(r.phone);
  char words[Lock::WORDS + 1], c[Lock::LOCKED];
  int k = snprintf(words, sizeof words, "v=1&say=%s&by=%s&her=%s", r.what.id, him_.c_str(), her_.c_str());
  if (!strcmp(r.what.id, "hello")) { char b[Lock::BADGE]; Lock::keyText(calKey, b); k += snprintf(words + k, sizeof words - k, "&k=%s", b); }
  if (r.what.text[0] && !writeWords(r.what.text, words + k + 3, sizeof words - k - 3)) return "";
  if (r.what.text[0]) memcpy(words + k, "&t=", 3);
  if (!p || !Lock::seal(*p, r.n, words, c, sizeof c)) return "";
  return String("{\"t\":\"say\",\"id\":\"") + r.phone + "\",\"n\":" + String(r.n) + ",\"c\":\"" + c + "\"}";
}

String here(Lock::Phone& p, char* words, size_t most, char* c, size_t room) {      // for the helper: the board is there, and awake or not
  uint64_t at = Lock::next(p, now());
  snprintf(words, most, "v=1&say=here&me=1&awake=%d", (int)awake_);
  if (!Lock::seal(p, at, words, c, room)) return "";
  return String("{\"t\":\"say\",\"id\":\"") + p.id + "\",\"n\":" + String(at) + ",\"c\":\"" + c + "\"}";
}

void add(const Said& what, Lock::Phone& p) {
  if (replies == WAITING) memmove(reply, reply + 1, --replies * sizeof(Reply));      // the oldest gives way
  Reply& r = reply[replies++];
  r = {};
  r.what = what;
  strcpy(r.phone, p.id);
  r.n = Lock::next(p, now());
}

void tidy() {
  int n = 0;
  for (int i = 0; i < replies; i++) if (reply[i].phone[0]) reply[n++] = reply[i];
  replies = n;
  keepReplies();
}

// The post office writes these itself, so the values hold no quotes or backslashes.
bool field(const char* json, const char* name, char* out, size_t room) {
  char want[16];
  snprintf(want, sizeof want, "\"%s\":", name);
  const char* s = strstr(json, want);
  if (!s) return false;
  s += strlen(want);
  bool text = *s == '"';
  if (text) s++;
  size_t n = strcspn(s, text ? "\"" : ",}");
  if (n >= room) return false;
  memcpy(out, s, n);
  out[n] = 0;
  return true;
}

void newCalendar() {
  esp_fill_random(calKey, sizeof calKey);
  store.putBytes("cal", calKey, sizeof calKey);
  calNew = true;
}

// One entry of the calendar. "m" says that there are more: they are asked for once this one is taken, so they never pile up here.
void entry(const char* json, char* c, size_t room) {
  static Diary::Row r;
  char v[24], s[24], more[4];
  r = {};
  if (!field(json, "id", r.id, sizeof r.id) || !field(json, "v", v, sizeof v) || !field(json, "s", s, sizeof s) || !field(json, "c", c, room)) return;
  r.v = strtoull(v, nullptr, 10);
  uint64_t at = strtoull(s, nullptr, 10);
  r.live = !at;
  if (!strncmp(r.id, "coming", 6) || !Lock::openShared(calKey, r.id, r.v, c, r.words, sizeof r.words)) {}
  else if (calGap || xQueueSend(calIn, &r, 0) != pdTRUE) { calGap = true; return; }      // asked for again from the last one that fitted
  if (at > calSince) calSince = at;
  if (field(json, "m", more, sizeof more)) calAsk = true;
}

// What she plays. The post office answers only when it was asked.
void song(const char* json, char* c, size_t room, char* words, size_t most) {
  char id[12], v[24], n[16];
  static Away::Song s;
  if (!field(json, "id", id, sizeof id) || strcmp(id, songOf.id)) return;
  if (field(json, "off", n, sizeof n)) { Serial.println("[song] no longer shared"); return noSong(); }      // she turned it off
  if (field(json, "e", n, sizeof n)) return (void)Serial.printf("[song] Spotify answered %s\n", n);
  if (!field(json, "v", v, sizeof v) || !field(json, "c", c, room)) return;
  uint64_t at = strtoull(v, nullptr, 10);
  if (at <= songSeen || !Lock::openShared(songOf.key, id, at, c, words, most)) return (void)Serial.println("[song] an answer that does not count");
  songSeen = at;
  s = {};
  int left = readField(words, "left", n, sizeof n) ? atoi(n) : 0;
  if (readField(words, "t", s.title, sizeof s.title)) { readField(words, "by", s.by, sizeof s.by); readField(words, "u", s.link, sizeof s.link); readField(words, "a", s.cover, sizeof s.cover); songWait = min(max(left + 2, 5), 30) * 1000; }
  else { s = {}; songWait = 20000; }
  if (s.title[0] || !readField(words, "w", n, sizeof n)) strcpy(n, s.title[0] ? "one plays" : "quiet");
  Serial.printf("[song] %s\n", n);                                                  // never which
  xQueueOverwrite(songs, &s);
}

// The cover of her song, before the song itself: 12 letters that name it, then what Away::COVER says.
void cover(char* json) {
  char id[12], v[24], with[16];
  if (!field(json, "id", id, sizeof id) || strcmp(id, songOf.id) || !field(json, "v", v, sizeof v)) return;
  char* c = strstr(json, "\"c\":\"");
  if (!c) return;
  c += 5;
  char* end = strchr(c, '"');
  uint64_t at = strtoull(v, nullptr, 10);
  size_t len;
  if (!end || end[1] != '}') return;                                                 // it is the last field, so there is room behind it
  *end = 0;
  snprintf(with, sizeof with, "%s-art", id);
  if (at <= songSeen || !Lock::openInPlace(songOf.key, with, at, c, len) || len != 12 + sizeof coverNow) return;
  memcpy(coverOf, c, 12);
  memcpy(coverNow, c + 12, sizeof coverNow);
}

void arrived(char* json) {
  char t[8] = "", id[12], num[24];
  static char c[Lock::LOCKED + 1], words[Lock::LOCKED];                               // only the MQTT task comes here, and its stack is small
  if (field(json, "t", t, sizeof t) && !strcmp(t, "cal")) return entry(json, c, sizeof c);
  if (!strcmp(t, "art")) return cover(json);
  if (!strcmp(t, "song")) return song(json, c, sizeof c, words, sizeof words);
  if (!field(json, "t", t, sizeof t) || !field(json, "id", id, sizeof id)) return;
  Lock::Phone* p = find(id);
  if (!p) return;
  if (!strcmp(t, "gone")) {                                                           // the phone removed itself
    for (int i = 0; i < phoneCount; i++) if (p == &phones[i]) { memmove(phones + i, phones + i + 1, (--phoneCount - i) * sizeof *phones); keepPhones(); return; }
    return;
  }
  if (strcmp(t, "msg") || !field(json, "n", num, sizeof num) || !field(json, "c", c, sizeof c)) return;
  uint64_t n = strtoull(num, nullptr, 10);
  if (Lock::fresh(*p, n)) {
    if (full || !uxQueueSpacesAvailable(mail)) { full = true; return; }               // it stays in the mailbox. Later ones wait too, so the order holds
    if (Lock::open(*p, n, c, words, sizeof words)) {
      Mail m;
      bool ping = false;
      Lock::mark(*p, n);
      bool good = readMessage(words, m.m);
      if (good && p->helper && p != &coming && !strcmp(m.m.action, "ping")) {           // asks often, so nothing is written to flash for it
        String s = here(*p, words, sizeof words, c, sizeof c);
        if (s.length()) esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
        ping = true;
      } else if (good && !strcmp(m.m.action, "hello")) {
        int old = p == &coming && coming.helper ? helperAt() : -1;                       // one helper at a time
        if (old >= 0) { memmove(phones + old, phones + old + 1, (--phoneCount - old) * sizeof *phones); tellAgain = true; }
        if (p == &coming && phoneCount < PHONES) {
          p = &phones[phoneCount++];
          *p = coming;
          coming = {};
          p->ready = 1;
          paired = true;
        }
        add({ "hello", "" }, *p);                                                             // tells the phone both names
        keepReplies();
      } else if (good && p != &coming && !p->helper && !strcmp(m.m.action, "song")) {   // she shares her music, or stops
        char k[48];
        uint8_t new_[32];
        if (music_ == Away::NoMusic || !readField(words, "t", k, sizeof k)) {}
        else if (Lock::keyFrom(k, new_)) { strcpy(songOf.id, p->id); memcpy(songOf.key, new_, 32); store.putBytes("song", &songOf, sizeof songOf); songSeen = 0; songWait = 0; Serial.println("[song] shared"); }
        else if (!strcmp(songOf.id, p->id)) noSong();
      } else if (good && p != &coming) {
        m.sent = min((int64_t)(n / 1000), (int64_t)time(nullptr));
        m.mine = p->helper;
        static Said s;
        s = {};
        int h = helperAt();
        if (p->helper) {                                                              // he said it somewhere else: to her phones
          strlcpy(s.id, m.m.action, sizeof s.id);
          if (strlen(m.m.text) < sizeof s.text) strcpy(s.text, m.m.text);
          for (int i = 0; i < phoneCount; i++) if (!phones[i].helper) add(s, phones[i]);
        } else if (h >= 0) {                                                          // he hears there that something came: which button, never typed words
          strcpy(s.id, "got");
          strlcpy(s.text, m.m.action, sizeof s.text);
          add(s, phones[h]);
        }
        keepReplies();
        xQueueSend(mail, &m, 0);
      }
      if (!ping) keepPhones();
    }
  }
  Serial.printf("[aws] a message arrived, stack left %u\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  String s = String("{\"t\":\"ok\",\"id\":\"") + id + "\",\"n\":" + num + "}";           // also for one that does not open, or it would come for ever
  esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
}

void heard(void*, esp_event_base_t, int32_t what, void* data) {
  esp_mqtt_event_handle_t e = (esp_mqtt_event_handle_t)data;
  Guard g;
  switch (what) {
    case MQTT_EVENT_CONNECTED: esp_mqtt_client_subscribe_single(mqtt, DOWN, 1); break;
    case MQTT_EVENT_SUBSCRIBED:
      tellAgain = calAsk = true;
      songWait = 0;
      calSince = calSince > 5000 ? calSince - 5000 : 0;                              // two entries can be stored in one moment
      for (int i = 0; i < replies; i++) reply[i].ticket = 0;                          // what was not confirmed goes again; the mailbox keeps one of each
      state_ = Away::On;
      break;
    case MQTT_EVENT_PUBLISHED:
      early[earlyAt++ & 7] = e->msg_id;
      for (int i = 0; i < replies; i++) if (reply[i].ticket == e->msg_id) { reply[i].phone[0] = 0; tidy(); break; }
      break;
    case MQTT_EVENT_ERROR:
      lineError = e->error_handle->esp_tls_last_esp_err ? e->error_handle->esp_tls_last_esp_err : -1;      // told by run(): this task's stack is small
      tlsError = e->error_handle->esp_tls_stack_err;
      break;
    case MQTT_EVENT_DISCONNECTED: if (state_ == Away::On) state_ = Away::Connecting; break;
    case MQTT_EVENT_DATA: {
      static char text[1400];
      if (e->current_data_offset || e->data_len != e->total_data_len || e->data_len >= (int)sizeof text) break;
      memcpy(text, e->data, e->data_len);
      text[e->data_len] = 0;
      arrived(text);
      break;
    }
    default: break;
  }
}

void connect() {
  esp_mqtt_client_config_t c = {};
  static String uri;
  uri = "mqtts://" + host + ":8883";
  c.broker.address.uri = uri.c_str();
  c.broker.verification.certificate = ROOTS;
  c.credentials.client_id = "tinyou-desk";
  c.credentials.authentication.certificate = cert.c_str();
  c.credentials.authentication.key = key.c_str();
  c.session.keepalive = 60;
  c.network.reconnect_timeout_ms = 15000;
  c.buffer.size = 1536;
  c.task.stack_size = 5632;
  c.outbox.limit = 12288;
  mqtt = esp_mqtt_client_init(&c);
  esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, heard, nullptr);
  esp_mqtt_client_start(mqtt);
}

void disconnect() {
  esp_mqtt_client_handle_t m = mqtt;
  if (!m) return;
  esp_mqtt_client_stop(m);                                                            // waits for its task, so not while holding the lock
  esp_mqtt_client_destroy(m);
  mqtt = nullptr;
}

// A key made here, and a request for a certificate that shows only its public half.
bool makeKey(String& keyText, String& request) {
  mbedtls_pk_context pk;
  mbedtls_x509write_csr csr;
  mbedtls_entropy_context e;
  mbedtls_ctr_drbg_context r;
  mbedtls_pk_init(&pk);
  mbedtls_x509write_csr_init(&csr);
  mbedtls_entropy_init(&e);
  mbedtls_ctr_drbg_init(&r);
  std::unique_ptr<char[]> room(new char[1000]);
  char* b = room.get();
  bool ok = !mbedtls_ctr_drbg_seed(&r, mbedtls_entropy_func, &e, (const uint8_t*)"tinyou", 6) && !mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) &&
            !mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), mbedtls_ctr_drbg_random, &r) && !mbedtls_pk_write_key_pem(&pk, (uint8_t*)b, 1000);
  if (ok) keyText = b;
  if (ok) {
    mbedtls_x509write_csr_set_md_alg(&csr, MBEDTLS_MD_SHA256);
    mbedtls_x509write_csr_set_key(&csr, &pk);
    ok = !mbedtls_x509write_csr_set_subject_name(&csr, "CN=tinyou-desk") && !mbedtls_x509write_csr_pem(&csr, (uint8_t*)b, 1000, mbedtls_ctr_drbg_random, &r);
  }
  if (ok) request = b;
  memset(b, 0, 1000);
  mbedtls_ctr_drbg_free(&r);
  mbedtls_entropy_free(&e);
  mbedtls_x509write_csr_free(&csr);
  mbedtls_pk_free(&pk);
  return ok;
}

int ask(const String& url, const String& body, String& answer) {
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.cert_pem = ROOTS;
  c.method = HTTP_METHOD_POST;
  c.timeout_ms = 20000;
  c.disable_auto_redirect = true;
  esp_http_client_handle_t h = esp_http_client_init(&c);
  esp_http_client_set_header(h, "Content-Type", "application/json");
  int status = 0;
  if (!esp_http_client_open(h, body.length()) && esp_http_client_write(h, body.c_str(), body.length()) == (int)body.length()) {
    esp_http_client_fetch_headers(h);
    status = esp_http_client_get_status_code(h);
    static char b[513];
    for (int n; answer.length() < 6000 && (n = esp_http_client_read(h, b, 512)) > 0;) { b[n] = 0; answer += b; }
  }
  esp_http_client_cleanup(h);
  return status;
}

bool text(const String& json, const char* name, String& out) {                        // a JSON string; \n is the only escape in it
  int at = json.indexOf(String("\"") + name + "\":\"");
  if (at < 0) return false;
  at += strlen(name) + 4;
  int end = json.indexOf('"', at);
  if (end < 0) return false;
  out = json.substring(at, end);
  out.replace("\\n", "\n");
  return out.length() > 0;
}

void joinNow(const String& code) {
  int a = code.indexOf('.'), b = code.lastIndexOf('.');
  String k, request, answer, ce, ho, pa;
  if (!makeKey(k, request)) { state_ = Away::Failed; return; }
  request.replace("\n", "\\n");
  int status = ask("https://" + code.substring(0, a) + ".lambda-url." + code.substring(a + 1, b) + ".on.aws/join", "{\"code\":\"" + code.substring(b + 1) + "\",\"csr\":\"" + request + "\"}", answer);
  Serial.printf("[aws] asked the post office, lowest free memory ever %u\n", (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
  if (status == 403) { state_ = Away::WrongCode; return; }
  if (status != 200 || !text(answer, "cert", ce) || !text(answer, "host", ho) || !text(answer, "page", pa)) { Serial.printf("The post office answered %d\n", status); state_ = Away::Failed; return; }
  Guard g;
  cert = ce;
  key = k;
  host = ho;
  pageAt = pa;
  newCalendar();                                                                      // AWS starts with an empty one
  calSince = 0;
  if (!store.putString("cert", cert) || !store.putString("key", key) || !store.putString("host", host) || !store.putString("page", pageAt)) Serial.println("[aws] no room to keep this: it is forgotten at the next start");
  state_ = Away::Connecting;
}

void post() {
  String s;
  { Guard g; if (tellAgain) { tellAgain = false; s = hello(); } }
  if (s.length()) esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
  static bool told = true;
  if (told != awake_) {                                                                // the helper hears it without asking
    { Guard g; told = awake_; char words[48], c[128]; s = helperAt() >= 0 ? here(phones[helperAt()], words, sizeof words, c, sizeof c) : String(); }
    if (s.length()) esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
  }
  if (!uxQueueMessagesWaiting(calIn) && (calAsk || calGap) && millis() - calAskAt > 1000) {
    { Guard g; calAskAt = millis(); calAsk = calGap = false; s = "{\"t\":\"cal?\",\"at\":" + String(calSince) + "}"; }
    if (esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true) < 0) calAsk = true;
  }
  if (songOf.id[0] && awake_ && millis() - songAt >= songWait) {                      // while somebody may look at the screen
    { Guard g; char k[Lock::BADGE]; Lock::keyText(songOf.key, k); s = String("{\"t\":\"song?\",\"id\":\"") + songOf.id + "\",\"k\":\"" + k + (music_ == Away::Covers ? String("\",\"a\":\"") + coverOf : String()) + "\"}"; songAt = millis(); songWait = 30000; Serial.println("[song] asks"); }
    esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 0, 0, true);
  }
  static Diary::Row r;
  if (xQueueReceive(calOut, &r, 0) == pdTRUE) {
    std::unique_ptr<char[]> c(new char[600]);
    uint8_t nonce[12];
    esp_fill_random(nonce, sizeof nonce);
    if (Lock::sealShared(calKey, r.id, r.v, nonce, r.words, c.get(), 600)) {
      s = String("{\"t\":\"cal\",\"id\":\"") + r.id + "\",\"v\":" + String(r.v) + ",\"old\":" + (r.old ? "1" : "0") + ",\"c\":\"" + c.get() + "\"}";
      esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
    }
  }
  for (;;) {
    uint64_t n = 0;
    char to[9] = "";
    {
      Guard g;
      s = "";
      for (int i = 0; i < replies && !n; i++) if (!reply[i].ticket) {
        s = letter(reply[i]);
        if (!s.length()) { reply[i].phone[0] = 0; tidy(); i = -1; continue; }
        n = reply[i].n;
        strcpy(to, reply[i].phone);
        reply[i].ticket = -1;
      }
      if (!n) return;
    }
    int t = esp_mqtt_client_enqueue(mqtt, UP, s.c_str(), s.length(), 1, 0, true);
    Guard g;
    for (int i = 0; i < replies; i++) if (reply[i].n == n && !strcmp(reply[i].phone, to)) {
      reply[i].ticket = t > 0 ? t : 0;
      for (int k : early) if (t > 0 && k == t) { reply[i].phone[0] = 0; tidy(); break; }
      break;
    }
    if (t <= 0) return;                                                               // its queue is full: later
  }
}

void run(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(150));
    bool online = Home::state() == Home::Joined && clockSet();                        // certificates can be checked only once the date is known
    String todo;
    bool forget = false;
    {
      Guard g;
      if (code_ == "-") { forget = true; code_ = ""; }
      else if (online) { todo = code_; code_ = ""; }
    }
    if (forget || todo.length()) disconnect();
    if (forget) {
      Guard g;
      store.clear();
      cert = key = host = pageAt = "";
      noSong();
      phoneCount = replies = count_ = 0;
      helper_ = -1;
      coming = {};
      state_ = Away::Off;
      continue;
    }
    if (todo.length()) { state_ = Away::Joining; joinNow(todo); }
    if (!host.length() || todo.length()) fine = again = millis();
    if (!host.length()) continue;                                                     // from here on the board has joined
    bool rest = paused_;
    if (rest) { disconnect(); state_ = Away::Connecting; }
    resting_ = rest;
    if (rest) {}                                                                      // replies are still taken in below, and go later
    else if (!mqtt) { if (online) { state_ = Away::Connecting; connect(); } else state_ = Away::NoWifi; }
    else if (state_ != Away::On) state_ = online ? Away::Connecting : Away::NoWifi;
    if (rest || !online || state_ == Away::On) { fine = again = millis(); stuck_ = false; }
    if (state_ == Away::On) wasOn = true;
    if (lineError) { Serial.printf("[aws] no line: %x %x, free %u, largest piece %u\n", (int)lineError, (int)tlsError, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)); lineError = 0; }
    if (millis() - again > 600000) {                                               // ten minutes without: a new start of the line
      again = millis();
      disconnect();
      if (millis() - fine > 1700000 && (wasOn || esp_reset_reason() != ESP_RST_SW)) stuck_ = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 24000;      // measured while the line has no memory
    }
    if (full && !uxQueueMessagesWaiting(mail)) { Guard g; full = false; tellAgain = true; }
    Said what;
    while (xQueueReceive(spoken, &what, 0) == pdTRUE) {
      Guard g;
      bool shared = !strcmp(what.id, "due") || !strcmp(what.id, "done");                 // about the calendar, which the helper may read
      for (int i = 0; i < phoneCount; i++) if (!phones[i].helper && strcmp(phones[i].id, what.but)) add(what, phones[i]);
      if (shared && helperAt() >= 0) add(what, phones[helperAt()]);
      tidy();
      keepPhones();
    }
    { Guard g; if (coming.id[0] && millis() - comingAt > PAIR_MS) { coming = {}; tellAgain = true; } }
    if (state_ == Away::On) post();
  }
}
}  // namespace

void Away::begin(const char* him, const char* her, Music music) {
  music_ = music;
  him_ = him;
  her_ = her;
  mail = xQueueCreate(6, sizeof(Mail));
  spoken = xQueueCreate(4, sizeof(Said));
  calIn = xQueueCreate(3, sizeof(Diary::Row));
  calOut = xQueueCreate(1, sizeof(Diary::Row));
  songs = xQueueCreate(1, sizeof(Song));
  store.begin("away", false);
  if (music == NoMusic) store.remove("song");
  if (store.getBytesLength("song") == sizeof songOf) store.getBytes("song", &songOf, sizeof songOf);
  if (store.getBytesLength("cal") == sizeof calKey) store.getBytes("cal", calKey, sizeof calKey); else newCalendar();
  cert = store.getString("cert", "");
  key = store.getString("key", "");
  host = store.getString("host", "");
  pageAt = store.getString("page", "");
  size_t n = store.getBytesLength("phones");
  if (n && n <= sizeof phones && n % sizeof(Lock::Phone) == 0) { store.getBytes("phones", phones, n); count_ = phoneCount = n / sizeof(Lock::Phone); helper_ = helperAt(); }
  String made = String(him) + "|" + her + "|3";                               // the last number changes when letter() writes something else, or Reply looks different
  if (store.getString("made", "") == made) {
    n = store.getBytesLength("replies");
    if (n && n <= sizeof reply && n % sizeof(Reply) == 0) { store.getBytes("replies", reply, n); replies = n / sizeof(Reply); }
  } else {                                                                      // the same number must never lock two different texts
    store.remove("replies");
    store.putString("made", made);
  }
  if (host.length()) state_ = NoWifi;
  xTaskCreatePinnedToCore(run, "away", 6656, nullptr, 1, nullptr, 0);
}

bool Away::join(const String& line) {
  String s = line;
  s.trim();
  int a = s.indexOf('.'), b = s.lastIndexOf('.');
  if (a < 8 || a > 63 || b <= a + 6 || b > a + 20 || s.length() - b != 21) return false;
  for (char c : s) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return false;
  Guard g;
  code_ = s;
  state_ = Joining;
  return true;
}

bool Away::stuck() { return stuck_; }
bool Away::joined() { Guard g; return host.length() > 0; }
void Away::pause(bool yes) { paused_ = yes; }
bool Away::resting() { return resting_; }

void Away::leave() { Guard g; code_ = "-"; }
Away::State Away::state() { return (State)state_.load(); }
String Away::page() { Guard g; return pageAt; }

bool Away::take(Message& m, int64_t& sent, bool& mine) {
  Mail x;
  if (xQueueReceive(mail, &x, 0) != pdTRUE) return false;
  m = x.m;
  sent = x.sent;
  mine = x.mine;
  return true;
}

void Away::said(const char* id, const char* text, const char* but) {
  Said s = {};
  strlcpy(s.id, id, sizeof s.id);
  strlcpy(s.text, text, sizeof s.text);
  strlcpy(s.but, but, sizeof s.but);
  if (count_ && clockSet()) xQueueSend(spoken, &s, 0);
}

String Away::openPairing(bool helper) {
  uint8_t r[40];
  esp_fill_random(r, sizeof r);
  char c[Lock::CODE];
  Guard g;
  if (phoneCount == PHONES && !(helper && helperAt() >= 0)) return "";
  Lock::make(coming, r);
  coming.helper = helper;
  Lock::code(coming, c);
  comingAt = millis();
  tellAgain = true;
  return c;
}

void Away::closePairing() { Guard g; if (coming.id[0] && !coming.helper) { coming = {}; tellAgain = true; } }
bool Away::takePaired() { return paired.exchange(false); }
int Away::count() { return count_; }
int Away::helper() { return helper_; }
bool Away::share(const Diary::Row& r) { return state_ == On && xQueueSend(calOut, &r, 0) == pdTRUE; }
bool Away::shared(Diary::Row& r) { return xQueueReceive(calIn, &r, 0) == pdTRUE; }
bool Away::freshCalendar() { return calNew.exchange(false); }
void Away::askAll() { Guard g; calSince = 0; calAsk = true; }
bool Away::cover(uint8_t to[COVER], const char* name) { Guard g; bool here = *name && !strcmp(name, coverOf); if (here) memcpy(to, coverNow, COVER); return here; }
bool Away::song(Song& s) { return xQueueReceive(songs, &s, 0) == pdTRUE; }
void Away::mood(bool awake) { awake_ = awake; }

void Away::remove(int i) {
  Guard g;
  if (i < 0 || i >= phoneCount) return;
  memmove(phones + i, phones + i + 1, (--phoneCount - i) * sizeof *phones);
  keepPhones();
  tellAgain = true;
}
