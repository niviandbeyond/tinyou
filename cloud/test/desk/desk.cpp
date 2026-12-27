// The board's real Away.cpp and Lock.cpp, run on a computer. One line in, one line out:
//   in:  join CODE | pair | pair helper | unpair | say ID | tell ID (the helper too) | mood 0/1 | take | wifi 0/1 | net 0/1 | down JSON | got ID | answer STATUS BODY | remove I | state
//   out: JOIN URL BODY | SUBSCRIBED | UP ID JSON | and an answer to each question
#include <iostream>
#include <condition_variable>
#include <random>
#include "Arduino.h"
#include "Preferences.h"
#include "esp_http_client.h"
#include "mqtt_client.h"
#include "../../../board/Tinyou/src/tinypeople/Away.h"
#include "../../../board/Tinyou/src/tinypeople/Home.h"
#include "../../../board/Tinyou/src/tinypeople/Diary.h"

static std::mutex outLock, api;          // api = the lock the real MQTT library holds while it calls back
static void say(const std::string& s) { std::lock_guard<std::mutex> g(outLock); std::cout << s << std::endl; }
static bool wifi = true, net = true;
Home::State Home::state() { return wifi ? Joined : NotFound; }
uint32_t millis() { static auto t = std::chrono::steady_clock::now(); return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count(); }
void esp_fill_random(void* p, size_t n) { std::random_device r; for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] = (uint8_t)r(); }

struct Http { std::string url, body, answer; int status = 0; size_t at = 0; };
static std::mutex am; static std::condition_variable ac; static std::deque<std::pair<int, std::string>> answers;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* c) { auto* h = new Http; h->url = c->url; return h; }
int esp_http_client_set_header(esp_http_client_handle_t, const char*, const char*) { return 0; }
int esp_http_client_open(esp_http_client_handle_t, int) { return net ? 0 : -1; }
int esp_http_client_write(esp_http_client_handle_t h, const char* b, int n) { h->body.assign(b, n); return n; }
int esp_http_client_fetch_headers(esp_http_client_handle_t h) { say("JOIN " + h->url + " " + h->body); std::unique_lock<std::mutex> l(am); ac.wait(l, [] { return !answers.empty(); }); h->status = answers.front().first; h->answer = answers.front().second; answers.pop_front(); return 0; }
int esp_http_client_get_status_code(esp_http_client_handle_t h) { return h->status; }
int esp_http_client_read(esp_http_client_handle_t h, char* b, int n) { n = (int)std::min((size_t)n, h->answer.size() - h->at); memcpy(b, h->answer.data() + h->at, n); h->at += n; return n; }
void esp_http_client_cleanup(esp_http_client_handle_t h) { delete h; }

struct Mqtt { void (*f)(void*, esp_event_base_t, int32_t, void*) = nullptr; bool on = false; int ids = 0; std::map<int, std::string> waiting; };
static Mqtt* client = nullptr;
static void event(int what, esp_mqtt_event_t e = {}) { std::lock_guard<std::mutex> g(api); if (client && client->f) client->f(nullptr, "", what, &e); }
static std::recursive_mutex cm;
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t* c) { say(std::string("MQTT ") + c->broker.address.uri + " " + std::to_string(strlen(c->credentials.authentication.certificate)) + " " + std::to_string(strlen(c->credentials.authentication.key))); return client = new Mqtt; }
int esp_mqtt_client_register_event(esp_mqtt_client_handle_t m, int, void (*f)(void*, esp_event_base_t, int32_t, void*), void*) { m->f = f; return 0; }
static void connectNow() {
  if (!client || client->on || !net || !wifi) return;
  client->on = true; event(MQTT_EVENT_CONNECTED); event(MQTT_EVENT_SUBSCRIBED); say("SUBSCRIBED");
  std::lock_guard<std::mutex> g(api); for (auto& [i, s] : client->waiting) say("UP " + std::to_string(i) + " " + s);
}
int esp_mqtt_client_start(esp_mqtt_client_handle_t) { std::thread(connectNow).detach(); return 0; }
int esp_mqtt_client_stop(esp_mqtt_client_handle_t m) { m->on = false; return 0; }
int esp_mqtt_client_destroy(esp_mqtt_client_handle_t) { std::lock_guard<std::mutex> g(api); client = nullptr; return 0; }
int esp_mqtt_client_subscribe_single(esp_mqtt_client_handle_t, const char*, int) { return 1; }
static thread_local bool inside = false;
int esp_mqtt_client_enqueue(esp_mqtt_client_handle_t m, const char*, const char* d, int n, int, int, bool) {
  bool mine = inside; if (!mine) api.lock();                 // the real one is a recursive lock
  int id = ++m->ids; std::string s(d, n); m->waiting[id] = s; if (m->on) say("UP " + std::to_string(id) + " " + s);
  if (!mine) api.unlock();
  return id;
}

static Diary diary;
static uint64_t ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
static uint32_t any() { static std::random_device r; return r(); }
static int32_t today() { return ms() / 86400000; }
// What sharing() in the sketch does, once: takes what came, then sends what is new. FINISHED lines first, then the list.
static void days() {
  static Diary::Row r;
  std::string s;
  char by[Diary::BY], text[Diary::TEXT + 1];
  if (Away::freshCalendar()) diary.tellAll();
  while (Away::shared(r)) if (diary.heard(r.id, r.v, r.words, today(), by, text, r.live) == Diary::Finished) { s += std::string("FINISHED ") + by + ": " + text + "; "; char* p = strchr(by, '~'); Away::said("done", text, false, p ? p + 1 : ""); }
  diary.stamp(ms(), any);
  static int from = -1;
  from = diary.unsent(from, "Sam", r);
  if (from >= 0 && !Away::share(r)) from--;
  for (int i = 0; i < diary.count(); i++) s += std::to_string(diary.entry(i).day - today()) + "/" + std::to_string(diary.entry(i).minute) + "/" + std::to_string(diary.entry(i).repeat) + "/" + (diary.finished(i, today()) ? "done/" : "") + diary.entry(i).text + "/" + std::to_string(diary.share().tag[i].send) + "; ";
  say("DAYS " + s);
}

static char coverName[13] = "";
int main() {
  Away::begin("Sam", "Alex", Away::Covers);
  for (std::string l; std::getline(std::cin, l);) {
    size_t sp = l.find(' '); std::string w = l.substr(0, sp), a = sp == std::string::npos ? "" : l.substr(sp + 1);
    if (w == "join") say(Away::join(a.c_str()) ? "ok" : "no");
    else if (w == "pair") say(std::string("CODE ") + Away::openPairing(a == "helper").c_str());
    else if (w == "unpair") { Away::closePairing(); say("ok"); }
    else if (w == "tell") { size_t s = a.find(' '); Away::said(a.substr(0, s).c_str(), s == std::string::npos ? "" : a.c_str() + s + 1, true); say("ok"); }
    else if (w == "days") days();
    else if (w == "add") { Diary::Entry e = {}; int d, m, r, n; sscanf(a.c_str(), "%d %d %d %n", &d, &m, &r, &n); e.day = today() + d; e.minute = m; e.repeat = r; strncpy(e.text, a.c_str() + n, Diary::TEXT); say(diary.set(-1, e, today()) ? "ok" : "no"); }
    else if (w == "finish") { int i = atoi(a.c_str()); Away::said("done", diary.entry(i).text); diary.done(i, today()); say("ok"); }
    else if (w == "erase") { diary.remove(atoi(a.c_str())); say("ok"); }
    else if (w == "askall") { Away::askAll(); say("ok"); }
    else if (w == "song") { static Away::Song s; static uint8_t c0[Away::COVER]; bool got = Away::song(s); if (got) snprintf(coverName, sizeof coverName, "%s", s.cover); say(got ? std::string("SONG ") + s.title + "|" + s.by + "|" + s.link + (Away::cover(c0, s.cover) ? " cover" : "") : "SAME"); }
    else if (w == "cover") { uint8_t c[Away::COVER] = {}; char h[3]; std::string x; Away::cover(c, coverName); for (uint8_t b : c) { snprintf(h, 3, "%02x", b); x += h; } say("COVER " + x); }
    else if (w == "mood") { Away::mood(a == "1"); say("ok"); }
    else if (w == "say") { size_t s = a.find(' '); Away::said(a.substr(0, s).c_str(), s == std::string::npos ? "" : a.c_str() + s + 1); say("ok"); }
    else if (w == "take") { Message m; int64_t t; bool h; if (Away::take(m, t, h)) say(std::string(h ? "HELPER " : "GOT ") + m.action + " " + std::to_string(t) + (m.text[0] ? std::string(" ") + m.text : "")); else say("NONE"); }
    else if (w == "wifi") { wifi = a == "1"; if (!wifi && client && client->on) { client->on = false; event(MQTT_EVENT_DISCONNECTED); } say("ok"); if (wifi) connectNow(); }
    else if (w == "down") { esp_mqtt_event_t e = {}; std::string b = a; e.data = &b[0]; e.data_len = e.total_data_len = (int)b.size(); if (client && client->on) { inside = true; event(MQTT_EVENT_DATA, e); inside = false; } }
    else if (w == "got") { esp_mqtt_event_t e = {}; e.msg_id = atoi(a.c_str()); { std::lock_guard<std::mutex> g(api); if (client) client->waiting.erase(e.msg_id); } event(MQTT_EVENT_PUBLISHED, e); }
    else if (w == "answer") { size_t s = a.find(' '); { std::lock_guard<std::mutex> g(am); answers.push_back({ atoi(a.c_str()), a.substr(s + 1) }); } ac.notify_all(); }
    else if (w == "remove") { Away::remove(atoi(a.c_str())); say("ok"); }
    else if (w == "leave") { Away::leave(); say("ok"); }
    else if (w == "state") say("STATE " + std::to_string(Away::state()) + " " + std::to_string(Away::count()) + " " + (Away::takePaired() ? "1" : "0") + " " + Away::page().c_str());
  }
  _Exit(0);
}
