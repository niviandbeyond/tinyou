#include "Meter.h"

namespace {
struct Count { uint32_t n = 0, worst = 0; uint64_t sum = 0; void add(uint32_t v) { n++; sum += v; if (v > worst) worst = v; } float mean() const { return n ? sum / (float)n : 0; } };
Count pictures, wire, taps, rounds;
int skippedAll = 0;
uint32_t tapAt = 0, since = 0, lastRound = 0;

void print(uint32_t now) {
  static TaskStatus_t t[28];                                    // too big for the stack
  static uint32_t before[28], beforeAll = 0;
  static UBaseType_t beforeNumber[28];
  uint32_t all = 0;
  Serial.printf("[meter] %lu s | %lu pictures, %d skipped | drawing %.1f ms, worst %.1f (screen wires %.1f) | longest round %.1f ms | tap to picture %.0f ms, worst %.0f of %lu\n", (now - since) / 1000, pictures.n, skippedAll,
                pictures.mean() / 1000, pictures.worst / 1000.0, wire.mean() / 1000, rounds.worst / 1000.0, taps.mean() / 1000, taps.worst / 1000.0, taps.n);
  Serial.printf("[meter] memory: free %u, lowest ever %u, largest piece %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  int n = uxTaskGetSystemState(t, 28, &all);
  Serial.print("[meter] tasks (part of one processor, stack never used):");
  for (int i = 0; i < n; i++) {
    uint32_t had = 0;
    for (int k = 0; k < 28; k++) if (beforeNumber[k] == t[i].xTaskNumber) had = before[k];
    Serial.printf(" %s@%s p%u %.1f%% %u", t[i].pcTaskName, t[i].xCoreID == 0 ? "0" : t[i].xCoreID == 1 ? "1" : "any", (unsigned)t[i].uxCurrentPriority, 100.0f * (t[i].ulRunTimeCounter - had) / (all - beforeAll), (unsigned)t[i].usStackHighWaterMark);
    Serial.print(i < n - 1 ? "," : "\n");
  }
  for (int i = 0; i < 28; i++) { before[i] = i < n ? t[i].ulRunTimeCounter : 0; beforeNumber[i] = i < n ? t[i].xTaskNumber : 0; }
  beforeAll = all;
  pictures = wire = taps = rounds = Count();
  skippedAll = 0;
  since = now;
  lastRound = 0;                                                // printing is slow and does not count
}
}  // namespace

void Meter::picture(uint32_t us, uint32_t wireUs, int skipped) {
  pictures.add(us);
  wire.add(wireUs);
  skippedAll += skipped;
  if (tapAt) { taps.add(micros() - tapAt); tapAt = 0; }
}

void Meter::tapped() { tapAt = micros() | 1; }

void Meter::round(uint32_t now, char letter) {
  uint32_t t = micros();
  if (lastRound) rounds.add(t - lastRound);
  lastRound = t | 1;
  if (letter == 'm' || now - since > 60000) print(now);
}
