// BC 2D arrays and cubes uploaded without BC (pkg_upload_): one deswizzle dispatch covers a run of layers (nvn_deswz_gpu_encode_layers_m4), then each layer takes a kernel job of its own (bca: BC1 / BC2 / BC3 to
// ASTC 4x4; bcd: BC4 / BC5 decompressed). Every level of every layer is read back and compared with the CPU's conversion, after a whole upload and after a re-upload of only the images a write touched (runs with gaps).
// Forced no-BC inside. Not in `make run`. Run by hand: ./nobc_layers_up
#include "../nvn/nvn_mtl.m"
void *front_metal_layer(void) { return NULL; }
module_t *module_of(const void *p) { (void)p; return NULL; }
module_t *g_mod; int g_nmod;
void svc_thread_dump(void) {}
uint64_t now_ns(void) { return bp_now(); }
static int checks, failed;
static const char *g_case = "";
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("  FAIL %s: ", g_case); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { tex_t t; pool_t pool; void *mem; size_t poolsize; unsigned layers, levels, bpb; uint8_t *bc[8][16]; } fix_t;
static void dims(const fix_t *f, unsigned l, uint32_t *w, uint32_t *h, size_t *pitch, size_t *rows) {
    *w = MAX(f->t.d.width >> l, 1u); *h = MAX(f->t.d.height >> l, 1u); *pitch = (size_t)((*w + 3) / 4) * f->bpb; *rows = (*h + 3) / 4;
}
// New blocks for one image, swizzled into the guest's storage
static void write_image(fix_t *f, unsigned l, unsigned a, unsigned k) {
    uint32_t w, h; size_t pitch, rows; dims(f, l, &w, &h, &pitch, &rows);
    if (!f->bc[l][a]) f->bc[l][a] = malloc(pitch * rows);
    uint32_t s = 12345u + a * 7919u + l * 104729u + k * 1299709u;
    for (size_t i = 0; i < pitch * rows; i++) { s = s * 1664525u + 1013904223u; f->bc[l][a][i] = (uint8_t)(s >> 24); }
    size_t lo = a * f->t.L.layer_size + nvn_tex_level_offset(&f->t.d, l), hi = a * f->t.L.layer_size + (l + 1 < f->levels ? nvn_tex_level_offset(&f->t.d, l + 1) : f->t.L.layer_size);
    dm_guest_write_prepare((uint8_t *)f->t.mem + lo, hi - lo);
    CHECK(!nvn_swizzle(&f->t.d, l, a, f->bc[l][a], (uint32_t)pitch, f->t.mem), "level %u layer %u: reference swizzle", l, a);
}
static void content(fix_t *f, id<MTLTexture> mt, const char *what) {
    uint32_t pf = 0; int bpp = 0, astc = is_astc4(mt.pixelFormat);
    if (!astc) CHECK(nvn_bc_unpacked((uint32_t)f->t.d.format, &pf, &bpp), "%s: neither ASTC nor a decompressed format (Metal format %lu)", what, (unsigned long)mt.pixelFormat);
    if (!astc && !bpp) return;
    unsigned bad = 0;
    for (unsigned l = 0; l < f->levels; l++) for (unsigned a = 0; a < f->layers; a++) {
        uint32_t w, h; size_t pitch, rows; dims(f, l, &w, &h, &pitch, &rows);
        size_t dp = astc ? (size_t)((w + 3) / 4) * 16 : (size_t)w * (size_t)bpp, n = dp * (astc ? rows : h);
        uint8_t *want = calloc(1, n);
        int conv = astc ? nvn_bc2astc((uint32_t)f->t.d.format, f->bc[l][a], pitch, w, h, want, dp) : nvn_bc_decode((uint32_t)f->t.d.format, f->bc[l][a], pitch, w, h, want, dp);
        CHECK(!conv, "%s: level %u layer %u: CPU reference", what, l, a);
        id<MTLBuffer> rb = [g_dev newBufferWithLength:n options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> cb = q_cb(); id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
        [e copyFromTexture:mt sourceSlice:a sourceLevel:l sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1) toBuffer:rb destinationOffset:0 destinationBytesPerRow:dp destinationBytesPerImage:n];
        [e endEncoding]; [cb commit]; [cb waitUntilCompleted];
        const uint8_t *got = rb.contents; int worst = cb.status == MTLCommandBufferStatusCompleted ? 0 : 255;
        for (size_t i = 0; i < n; i++) worst = MAX(worst, abs((int)got[i] - (int)want[i]));
        int ok = worst <= (astc ? 0 : 2);   // the ASTC transcoder is byte-identical; the decompression kernel works in floats and may round the other way
        if (!ok && bad++ < 4) printf("  %s %s: level %u layer %u differs by up to %d\n", g_case, what, l, a, worst);
        free(want);
    }
    CHECK(!bad, "%s: %u images differ from the CPU's conversion", what, bad);
}
// One use in a submission of its own. jobs: the images the GPU kernels must convert (the CPU fallback would give the same texels and hide a refused dispatch)
static void look(fix_t *f, int jobs, const char *what) {
    mtl_sub_begin();
    int j0 = g_nup_asts + g_nup_decs; id<MTLTexture> mt = tex_mtl(&f->t); int j = g_nup_asts + g_nup_decs - j0;
    CHECK(mtl_wait(mtl_sub_commit(), 5000000000ull) && !mtl_last_commit_error(), "%s: the submission completes", what);
    CHECK(mt != nil, "%s: resolves", what);
    if (jobs >= 0) CHECK(j == jobs, "%s: %d images converted on the GPU, expected %d", what, j, jobs); else CHECK(j > 0 && j < (int)(f->layers * f->levels), "%s: %d images converted on the GPU, expected some of %u", what, j, f->layers * f->levels);
    if (mt) content(f, mt, what);
}
static void run(const char *name, int target, uint32_t format, unsigned w, unsigned h, unsigned layers, unsigned levels) {
    static uint64_t serial = 98000; g_case = name; int bw, bh; size_t pg = (size_t)getpagesize();
    fix_t *f = calloc(1, sizeof *f); f->layers = layers; f->levels = levels; f->bpb = (unsigned)nvn_fmt_bpb(format, &bw, &bh);
    f->t = (tex_t){.magic = MAGIC('T', 'E', 'X', 0), .has_layout = 1, .serial = serial++};
    f->t.d = (nvn_texdesc){.target = target, .format = format, .width = w, .height = h, .depth = target == NVN_TEXTURE_TARGET_2D_ARRAY ? layers : 1, .levels = levels, .samples = 1};
    nvn_tex_layout(&f->t.d, &f->t.L);
    f->poolsize = (f->t.L.size + pg - 1) & ~(pg - 1); if (posix_memalign(&f->mem, pg, f->poolsize)) abort(); memset(f->mem, 0, f->poolsize);
    f->pool = (pool_t){.magic = MAGIC('P', 'O', 'O', 'L'), .mem = f->mem, .size = f->poolsize, .flags = NVN_MEMORY_POOL_FLAGS_CPU_UNCACHED | NVN_MEMORY_POOL_FLAGS_GPU_CACHED};
    f->t.pool = &f->pool; f->t.mem = f->mem; mtl_pool_add(f->mem, f->poolsize); nvn_dirty_add_range(f->mem, f->poolsize);
    for (unsigned l = 0; l < levels; l++) for (unsigned a = 0; a < layers; a++) write_image(f, l, a, 0);
    look(f, (int)(layers * levels), "whole upload");
    write_image(f, 0, 1, 1); write_image(f, 0, layers - 2, 1);   // two layers apart: the runs of written images have gaps
    look(f, -1, "two layers written");
    mtl_tex_release(&f->t); mtl_drain(); mtl_alias_drop_pool(&f->pool); nvn_dirty_remove_range(f->mem); mtl_pool_del(f->mem); mtl_drain();
    for (unsigned l = 0; l < levels; l++) for (unsigned a = 0; a < layers; a++) free(f->bc[l][a]);
    free(f->mem); free(f);
}
// A BC format and its sRGB form over one storage share one package (pkg_share_key_from, upstream 8106f7268), whose texture has the first one's stand-in format: the other reads it through a view of its own half of the
// pair (pkg_tex_for_fmt, nobc_stored_pf). Compared with the native BC format instead, the view was never made, and an sRGB texture was read as linear (or the reverse). 3D: the decompressed stand-in
static void twins(const char *name, int target, uint32_t first, uint32_t second, MTLPixelFormat pf1, MTLPixelFormat pf2) {
    static uint64_t serial = 98500; g_case = name; size_t pg = (size_t)getpagesize();
    tex_t t[2]; uint32_t f[2] = {first, second}; MTLPixelFormat pf[2] = {pf1, pf2}; pool_t pool; void *mem = NULL; size_t n = 0;
    for (int i = 0; i < 2; i++) {
        t[i] = (tex_t){.magic = MAGIC('T', 'E', 'X', 0), .has_layout = 1, .serial = serial++};
        t[i].d = (nvn_texdesc){.target = target, .format = (int)f[i], .width = 128, .height = 128, .depth = target == NVN_TEXTURE_TARGET_3D ? 4 : 1, .levels = 1, .samples = 1};
        nvn_tex_layout(&t[i].d, &t[i].L);
    }
    n = (t[0].L.size + pg - 1) & ~(pg - 1); if (posix_memalign(&mem, pg, n)) abort(); memset(mem, 0x11, n);
    pool = (pool_t){.magic = MAGIC('P', 'O', 'O', 'L'), .mem = mem, .size = n, .flags = NVN_MEMORY_POOL_FLAGS_CPU_UNCACHED | NVN_MEMORY_POOL_FLAGS_GPU_CACHED};
    mtl_pool_add(mem, n); nvn_dirty_add_range(mem, n);
    for (int i = 0; i < 2; i++) { t[i].pool = &pool; t[i].mem = mem; }
    for (int round = 0; round < 2; round++) {
        const char *what = round ? "after a re-upload" : "first use";
        if (round) { dm_guest_write_prepare(mem, n); memset(mem, 0x22, n); }
        mtl_sub_begin();
        for (int j = 0; j < 2; j++) { int i = round ? 1 - j : j;   // the second round's re-upload is asked for by the other texture
            id<MTLTexture> mt = tex_mtl(&t[i]);
            CHECK(mt && mt.pixelFormat == pf[i], "%s: format %#x resolves to Metal format %lu, expected %lu", what, f[i], (unsigned long)mt.pixelFormat, (unsigned long)pf[i]);
        }
        CHECK(mtl_wait(mtl_sub_commit(), 5000000000ull) && !mtl_last_commit_error(), "%s: the submission completes", what);
        CHECK([tex_get(t[0].serial) isKindOfClass:[NvPkg class]] && tex_get(t[0].serial) == tex_get(t[1].serial), "%s: the pair shares one package", what);
    }
    for (int i = 0; i < 2; i++) mtl_tex_release(&t[i]);
    mtl_drain(); mtl_alias_drop_pool(&pool); nvn_dirty_remove_range(mem); mtl_pool_del(mem); mtl_drain(); free(mem);
}
int main(void) { @autoreleasepool {
    setenv("DM_TEST_NO_BC", "1", 1);
    mtl_init();
    CHECK(no_bc(), "no-BC mode is forced");
    CHECK(g_nvn_deswz_gpu, "the GPU deswizzle is on");
    run("BC1 array", NVN_TEXTURE_TARGET_2D_ARRAY, 0x42, 256, 256, 6, 5);
    run("BC2 array", NVN_TEXTURE_TARGET_2D_ARRAY, 0x43, 256, 128, 5, 4);
    run("BC3 array", NVN_TEXTURE_TARGET_2D_ARRAY, 0x44, 512, 256, 8, 6);
    run("BC3 array, odd size", NVN_TEXTURE_TARGET_2D_ARRAY, 0x44, 300, 212, 7, 4);
    run("BC3 cube", NVN_TEXTURE_TARGET_CUBEMAP, 0x44, 256, 256, 6, 5);
    run("BC4 array", NVN_TEXTURE_TARGET_2D_ARRAY, 0x49, 256, 256, 6, 5);
    run("BC5 cube", NVN_TEXTURE_TARGET_CUBEMAP, 0x4b, 256, 256, 6, 5);
    twins("BC1 pair", NVN_TEXTURE_TARGET_2D, 0x42, 0x46, MTLPixelFormatASTC_4x4_LDR, MTLPixelFormatASTC_4x4_sRGB);
    twins("BC1 pair, sRGB first", NVN_TEXTURE_TARGET_2D, 0x46, 0x42, MTLPixelFormatASTC_4x4_sRGB, MTLPixelFormatASTC_4x4_LDR);
    twins("BC3 pair", NVN_TEXTURE_TARGET_2D, 0x44, 0x48, MTLPixelFormatASTC_4x4_LDR, MTLPixelFormatASTC_4x4_sRGB);
    twins("BC7 pair", NVN_TEXTURE_TARGET_2D, 0x4d, 0x4e, MTLPixelFormatASTC_4x4_LDR, MTLPixelFormatASTC_4x4_sRGB);
    twins("BC1 pair, 3D (decompressed)", NVN_TEXTURE_TARGET_3D, 0x42, 0x46, MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm_sRGB);
    printf("nobc_layers_up: %d checks, %d failed\n", checks, failed);
    return failed != 0;
} }
