// The no-bc branch's entry points that upstream's separate modules call (docs/no-bc-fallbacks.md). Each is defined in nvn_mtl.m's unit (nvn_upload.inc, nvn_nobc_sparse.inc), which holds the no-BC
// decision and the budget; nvn_tex_mtl.m and nvn_shader.m define weak versions that do nothing, so the tests which link those modules without nvn_mtl.m need none of it
#pragma once
#import <Metal/Metal.h>
#include <stdint.h>
#include "nvn_tex.h"
@class NvSparse;
static inline int nvn_fmt_bc(uint32_t f) { return f >= 0x41 && f <= 0x50; }   // NVN BC1–7 / BC6H formats (0x41 RGB_DXT1 … 0x50 BC6H unsigned)
int nobc_converted(int format);                                               // a BC format on a GPU without BC: the host texture is ASTC or decompressed, never the guest's blocks
uint32_t nobc_stored_pf(int format, MTLPixelFormat base, uint32_t pf);        // the Metal format a BC format has in base's storage without BC; else pf
int nobc_sparse_guard(const tex_t *t, int gpu);                               // 1: sparse_make leaves t to the whole path
void nobc_sparse_made(NvSparse *s, const tex_t *t);                           // marks the 1:1 path (NvSparse::bcastc)
void nobc_bc_to_astc(const tex_t *t, uint8_t *scratch, uint8_t *blocks, size_t pitch, uint32_t w, uint32_t h);
int nobc_heap_refuse(uint64_t bytes, int is3d);                               // 1: a placement heap over the budget is not made
void nobc_heap_made(uint64_t bytes);                                          // counted in the budget
void nobc_keep_load(NSString *path);                                          // the BC3 keep table (bc3_keep_rgba8.tsv)
