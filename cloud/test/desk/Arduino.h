#pragma once
// Just enough of Arduino, FreeRTOS and ESP-IDF to run Away.cpp on a computer. The internet is stdin and stdout; see desk.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using std::max; using std::min;

class String {
  std::string s;
public:
  String(const char* c = "") : s(c) {}
  String(const std::string& c) : s(c) {}
  explicit String(int v) : s(std::to_string(v)) {}
  explicit String(unsigned long v) : s(std::to_string(v)) {}
  String& operator+=(const String& o) { s += o.s; return *this; }
  String operator+(const String& o) const { return s + o.s; }
  friend String operator+(const char* a, const String& b) { return a + b.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator==(const String& o) const { return s == o.s; }
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  int indexOf(const String& o, int from = 0) const { return (int)s.find(o.s, from); }
  int indexOf(char c, int from = 0) const { return (int)s.find(c, from); }
  int lastIndexOf(char c) const { return (int)s.rfind(c); }
  String substring(int a) const { return s.substr(a); }
  String substring(int a, int b) const { return s.substr(a, b - a); }
  void trim() { size_t a = s.find_first_not_of(" \r\n\t"), b = s.find_last_not_of(" \r\n\t"); s = a == std::string::npos ? "" : s.substr(a, b - a + 1); }
  void replace(const char* a, const char* b) { for (size_t i = 0; (i = s.find(a, i)) != std::string::npos; i += strlen(b)) s.replace(i, strlen(a), b); }
  auto begin() const { return s.begin(); }
  auto end() const { return s.end(); }
};

struct Out { void println(const char* s) { fprintf(stderr, "%s\n", s); } template <class... A> void printf(const char* f, A... a) { fprintf(stderr, f, a...); } };
inline Out Serial;
uint32_t millis();
void esp_fill_random(void* p, size_t n);
#if !defined(__APPLE__) && (!defined(__GLIBC__) || __GLIBC__ < 2 || __GLIBC_MINOR__ < 38)
inline size_t strlcpy(char* d, const char* s, size_t n) { snprintf(d, n, "%s", s); return strlen(s); }
#endif

typedef std::recursive_mutex* SemaphoreHandle_t;
const uint32_t portMAX_DELAY = 0xffffffff;
const int pdTRUE = 1;
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return new std::recursive_mutex; }
inline void xSemaphoreTakeRecursive(SemaphoreHandle_t m, uint32_t) { m->lock(); }
inline void xSemaphoreGiveRecursive(SemaphoreHandle_t m) { m->unlock(); }
struct Queue { std::mutex m; std::deque<std::string> q; size_t room, size; };
typedef Queue* QueueHandle_t;
inline QueueHandle_t xQueueCreate(size_t room, size_t size) { auto* q = new Queue; q->room = room; q->size = size; return q; }
inline int uxQueueSpacesAvailable(QueueHandle_t q) { std::lock_guard<std::mutex> g(q->m); return (int)(q->room - q->q.size()); }
inline int uxQueueMessagesWaiting(QueueHandle_t q) { std::lock_guard<std::mutex> g(q->m); return (int)q->q.size(); }
inline int xQueueSend(QueueHandle_t q, const void* p, int) { std::lock_guard<std::mutex> g(q->m); if (q->q.size() >= q->room) return 0; q->q.emplace_back((const char*)p, q->size); return 1; }
inline int xQueueOverwrite(QueueHandle_t q, const void* p) { std::lock_guard<std::mutex> g(q->m); q->q.clear(); q->q.emplace_back((const char*)p, q->size); return 1; }
inline int xQueueReceive(QueueHandle_t q, void* p, int) { std::lock_guard<std::mutex> g(q->m); if (q->q.empty()) return 0; memcpy(p, q->q.front().data(), q->size); q->q.pop_front(); return pdTRUE; }
#define pdMS_TO_TICKS(x) (x)
inline void vTaskDelay(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline void xTaskCreatePinnedToCore(void (*f)(void*), const char*, int, void* p, int, void*, int) { std::thread(f, p).detach(); }
inline void delay(int) {}
inline int uxTaskGetStackHighWaterMark(void*) { return 0; }
enum { ESP_RST_SW = 3 };
inline int esp_reset_reason() { return 1; }
struct Chip { void restart() { abort(); } };
inline Chip ESP;
