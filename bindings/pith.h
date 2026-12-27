// Pith from C, and from anything that can call C. `make lib` builds the library.
//
// Both calls give back NULL if they worked, and then *out holds *out_size bytes
// to hand to pith_free_bytes. If not, they give back why, in words that last
// until the same thread calls again, and *out is NULL.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
const char* pith_pack(const void* data, size_t size, int smallest, uint8_t** out, size_t* out_size);  // smallest: 1 for what -s does, or 0
const char* pith_unpack(const void* data, size_t size, uint8_t** out, size_t* out_size);
void pith_free_bytes(uint8_t* out);
#ifdef __cplusplus
}
#endif
