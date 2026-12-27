#pragma once
#include "Arduino.h"
struct Preferences {                      // kept while the program runs; desk.cpp counts what would be in the board's memory
  std::map<std::string, std::string> m;
  void begin(const char*, bool) {}
  void clear() { m.clear(); }
  void remove(const char* k) { m.erase(k); }
  size_t putString(const char* k, const String& v) { m[k] = v.c_str();  return 1; }
  String getString(const char* k, const char* d) { return m.count(k) ? String(m[k]) : String(d); }
  void putBytes(const char* k, const void* p, size_t n) { if (n) m[k] = std::string((const char*)p, n); }
  size_t getBytesLength(const char* k) { return m.count(k) ? m[k].size() : 0; }
  void getBytes(const char* k, void* p, size_t n) { memcpy(p, m[k].data(), std::min(n, m[k].size())); }
};
