#pragma once
#define MALLOC_CAP_8BIT 4
inline unsigned heap_caps_get_minimum_free_size(int) { return 0; }
inline unsigned heap_caps_get_free_size(int) { return 0; }
inline unsigned heap_caps_get_largest_free_block(int) { return 1 << 20; }
