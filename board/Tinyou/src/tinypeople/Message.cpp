#include "Message.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool plain(const char* s, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-')) return false;
  return n > 0;
}

// Undoes %20 and friends. false = too long, not proper UTF-8, or not something that can be shown.
static bool words(const char* s, size_t n, char* out, size_t room) {
  auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    if (k + 1 >= room) return false;
    if (s[i] != '%') { out[k++] = s[i]; continue; }
    if (i + 2 >= n || hex(s[i + 1]) < 0 || hex(s[i + 2]) < 0) return false;
    out[k++] = hex(s[i + 1]) * 16 + hex(s[i + 2]);
    i += 2;
  }
  out[k] = 0;
  bool seen = false;
  for (size_t i = 0; i < k;) {
    uint8_t c = out[i++];
    if (c < 32 || c == 127) return false;
    seen |= c != ' ';
    int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    if (more < 0) return false;
    while (more--) if (((uint8_t)out[i++] & 0xC0) != 0x80) return false;       // the 0 at the end stops this too
  }
  return seen;
}

bool readMessage(const char* text, Message& out) {
  out = Message();
  if (!text || strlen(text) > 600) return false;
  while (*text) {
    size_t n = strcspn(text, "&");
    const char* eq = (const char*)memchr(text, '=', n);
    if (!eq) return false;
    size_t name = eq - text, value = n - name - 1;
    if (name == 1 && *text == 'v') {
      if (value < 1 || value > 3 || strspn(eq + 1, "0123456789") < value) return false;
      out.version = atoi(eq + 1);
    } else if (name == 2 && !memcmp(text, "do", 2)) {
      if (value >= sizeof out.action || !plain(eq + 1, value)) return false;
      memcpy(out.action, eq + 1, value);
      out.action[value] = 0;
    }
    else if (name == 1 && *text == 't' && !words(eq + 1, value, out.text, sizeof out.text)) { out.text[0] = 0; return false; }
    text += n + (text[n] == '&');
  }
  bool typed = !strcmp(out.action, "text");
  if (!typed) out.text[0] = 0;
  return out.version >= 1 && out.action[0] && (!typed || out.text[0]);
}

bool readField(const char* text, const char* name, char* out, size_t room) {
  size_t k = strlen(name);
  for (; *text; text += strspn(text, "&")) {
    size_t n = strcspn(text, "&");
    if (n > k && !memcmp(text, name, k) && text[k] == '=') return words(text + k + 1, n - k - 1, out, room);
    text += n;
  }
  return false;
}

size_t writeWords(const char* s, char* out, size_t room) {
  size_t n = 0;
  if (!room) return 0;
  for (; *s; s++) {
    if (n + 4 > room) { out[0] = 0; return 0; }
    uint8_t c = *s;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == ',' || c == '!' || c == '?' || c == '-') out[n++] = c;
    else n += snprintf(out + n, room - n, "%%%02X", c);
  }
  out[n] = 0;
  return n;
}

size_t writeMessage(const Message& m, char* out, size_t room) {
  int n = snprintf(out, room, "v=%d&do=%s", Message::VERSION, m.action);
  return n > 0 && (size_t)n < room ? n : 0;
}
