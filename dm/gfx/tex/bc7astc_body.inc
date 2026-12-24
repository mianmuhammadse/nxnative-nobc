// BC7 block → ASTC 4x4 LDR block, the second half of the transcoder: shared between C and Metal like bc2astc_body.inc (same editing rules, see bc2astc_core.h) and included right after it,
// as it uses its helpers. BC7 and ASTC 4x4 are both 16 bytes a block, a quarter of the RGBA8 a GPU without BC would otherwise store. A block is decoded, then fitted again: one line through
// its colours (12 weight levels when opaque, 8 with alpha), or that line with one channel on weights of its own when that is closer (masks packed in one texture, alpha apart from colour)
BCA_BODY(
enum { BCA7_OPAQUE = 1, BCA7_ALPHA = 2, BCA7_DUAL = 3, BCA7_EXACT = 4, BCA7_TWO = 5 };   // layout ids of bca7_transcode, beside BCA_L0_SOLID; or'ed with BCA_SWAPPED
// Partitions (one bit, or two, a texel) and the texels whose index has one bit less: from dm/third_party/bcdec, checked against it in the tests
BCA_K u32 bca7_p2[64] = {
    52428,34952,61166,60616,51328,65260,65224,60544,51200,65516,65152,59392,65512,65280,65520,61440,
    63248,142,28928,2254,140,29456,12544,36046,2188,12560,26214,13932,6120,4080,29070,14748,
    43690,61680,23130,13260,15420,21930,38550,42330,29646,5064,12876,15324,27030,49980,39270,1632,
    626,1252,20032,10016,51510,37740,14790,25500,37686,40134,33150,59160,52464,4044,30532,60962 };
BCA_K u32 bca7_p3[64] = {
    0xaa685050u,0x6a5a5040u,0x5a5a4200u,0x5450a0a8u,0xa5a50000u,0xa0a05050u,0x5555a0a0u,0x5a5a5050u,
    0xaa550000u,0xaa555500u,0xaaaa5500u,0x90909090u,0x94949494u,0xa4a4a4a4u,0xa9a59450u,0x2a0a4250u,
    0xa5945040u,0x0a425054u,0xa5a5a500u,0x55a0a0a0u,0xa8a85454u,0x6a6a4040u,0xa4a45000u,0x1a1a0500u,
    0x0050a4a4u,0xaaa59090u,0x14696914u,0x69691400u,0xa08585a0u,0xaa821414u,0x50a4a450u,0x6a5a0200u,
    0xa9a58000u,0x5090a0a8u,0xa8a09050u,0x24242424u,0x00aa5500u,0x24924924u,0x24499224u,0x50a50a50u,
    0x500aa550u,0xaaaa4444u,0x66660000u,0xa5a0a5a0u,0x50a050a0u,0x69286928u,0x44aaaa44u,0x66666600u,
    0xaa444444u,0x54a854a8u,0x95809580u,0x96969600u,0xa85454a8u,0x80959580u,0xaa141414u,0x96960000u,
    0xaaaa1414u,0xa05050a0u,0xa0a5a5a0u,0x96000000u,0x40804080u,0xa9a8a9a8u,0xaaaaaa44u,0x2a4a5254u };
BCA_K u8 bca7_a2[64] = { 15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,2,8,2,2,8,8,15,2,8,2,2,8,8,2,2,15,15,6,8,2,8,15,15,2,8,2,2,2,15,15,6,6,2,6,8,15,15,2,2,15,15,15,15,15,2,2,15 };
BCA_K u8 bca7_a3[64] = { 243,131,143,63,248,243,63,143,248,248,246,246,246,245,243,131,243,131,248,63,243,131,246,138,53,248,104,166,248,245,175,143,248,63,243,165,166,138,152,175,111,243,143,245,63,111,111,143,243,63,245,245,245,248,245,250,245,250,248,253,63,252,243,131 };   // subset 1 | subset 2 << 4
// Per mode: subsets, partition bits, rotation bits, index selection bits, colour bits, alpha bits, P-bits (1 = one an endpoint, 2 = one a subset), index bits, second index bits
BCA_K u8 bca7_mode[8][9] = { {3,4,0,0,4,0,1,3,0}, {2,6,0,0,6,0,2,3,0}, {3,6,0,0,5,0,0,2,0}, {2,6,0,0,7,0,1,2,0}, {1,0,2,1,5,6,0,2,3}, {1,0,2,0,7,8,0,2,2}, {1,0,0,0,7,7,1,4,0}, {2,6,0,0,5,5,1,2,0} };
BCA_K u8 bca7_w[3][16] = { {0,21,43,64,0,0,0,0,0,0,0,0,0,0,0,0}, {0,9,18,27,37,46,55,64,0,0,0,0,0,0,0,0}, {0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64} };
// ASTC weights of the three layouts sorted by value (4, 8 and 12 levels) and the codes written for the 12 levels (a trit range is scrambled)
BCA_K u8 bca7_lev[4][12] = { {0,21,43,64,0,0,0,0,0,0,0,0}, {0,9,18,27,37,46,55,64,0,0,0,0}, {0,5,11,17,23,28,36,41,47,53,59,64}, {0,21,43,64,0,0,0,0,0,0,0,0} };
BCA_K u8 bca7_near[4][65] = { {0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3},
    {0,0,0,0,0,1,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3,3,3,4,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,6,6,6,6,6,6,6,6,6,7,7,7,7,7},
    {0,0,0,1,1,1,1,1,1,2,2,2,2,2,2,3,3,3,3,3,3,4,4,4,4,4,5,5,5,5,5,5,5,6,6,6,6,6,6,7,7,7,7,7,7,8,8,8,8,8,8,9,9,9,9,9,9,10,10,10,10,10,11,11,11},
    {0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3,3,3,3} };   // the level nearest to a weight of 0..64
BCA_K u8 bca7_raw12[12] = { 0,4,8,2,6,10,11,7,3,9,5,1 };
// The 192-level endpoint range (trit + 6 bits): the value nearest to x, and the code of that value
BCA_K u8 bca7_q192[256] = {
    0,1,2,2,4,5,6,6,8,9,10,10,12,13,14,14,16,17,18,18,20,21,22,22,24,25,26,26,28,29,30,30,
    32,33,34,34,36,37,38,38,40,41,42,42,44,45,46,46,48,49,50,50,52,53,54,54,56,57,58,58,60,61,62,62,
    64,65,66,66,68,69,70,70,72,73,74,74,76,77,78,78,80,81,82,82,84,85,86,86,88,89,90,90,92,93,94,94,
    96,97,98,98,100,101,102,102,104,105,106,106,108,109,110,110,112,113,114,114,116,117,118,118,120,121,122,122,124,125,126,126,
    129,129,130,131,131,133,134,135,135,137,138,139,139,141,142,143,143,145,146,147,147,149,150,151,151,153,154,155,155,157,158,159,
    159,161,162,163,163,165,166,167,167,169,170,171,171,173,174,175,175,177,178,179,179,181,182,183,183,185,186,187,187,189,190,191,
    191,193,194,195,195,197,198,199,199,201,202,203,203,205,206,207,207,209,210,211,211,213,214,215,215,217,218,219,219,221,222,223,
    223,225,226,227,227,229,230,231,231,233,234,235,235,237,238,239,239,241,242,243,243,245,246,247,247,249,250,251,251,253,254,255 };
BCA_K u8 bca7_raw192[256] = {
    0,64,128,128,2,66,130,130,4,68,132,132,6,70,134,134,8,72,136,136,10,74,138,138,12,76,140,140,14,78,142,142,
    16,80,144,144,18,82,146,146,20,84,148,148,22,86,150,150,24,88,152,152,26,90,154,154,28,92,156,156,30,94,158,158,
    32,96,160,160,34,98,162,162,36,100,164,164,38,102,166,166,40,104,168,168,42,106,170,170,44,108,172,172,46,110,174,174,
    48,112,176,176,50,114,178,178,52,116,180,180,54,118,182,182,56,120,184,184,58,122,186,186,60,124,188,188,62,126,190,190,
    191,191,127,63,63,189,125,61,61,187,123,59,59,185,121,57,57,183,119,55,55,181,117,53,53,179,115,51,51,177,113,49,
    49,175,111,47,47,173,109,45,45,171,107,43,43,169,105,41,41,167,103,39,39,165,101,37,37,163,99,35,35,161,97,33,
    33,159,95,31,31,157,93,29,29,155,91,27,27,153,89,25,25,151,87,23,23,149,85,21,21,147,83,19,19,145,81,17,
    17,143,79,15,15,141,77,13,13,139,75,11,11,137,73,9,9,135,71,7,7,133,69,5,5,131,67,3,3,129,65,1 };
// ASTC's partition seed for each two-subset shape of BC7 (+ 1024: the subsets are the other way round), 65535 where ASTC has no such pattern (34 rare shapes)
BCA_K u32 bca7_seed[64] = {
    28,20,1040,29,1115,9,1131,1096,149,1228,50,1138,1520,1041,78,1063,
    65535,1276,1852,43,156,116,1234,1500,273,1708,359,65535,65535,1270,65535,65535,
    1219,1718,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,
    65535,65535,65535,65535,1548,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535,65535 };
// The 40-level endpoint range (quint + 3 bits): the value of each code, the code nearest to x; and the 7 bits that hold three quints (q0 + 5 q1 + 25 q2)
BCA_K u8 bca7_unq40[40] = { 0,255,32,223,65,190,97,158,6,249,39,216,71,184,104,151,13,242,45,210,78,177,110,145,19,236,52,203,84,171,117,138,26,229,58,197,91,164,123,132 };
BCA_K u8 bca7_code40[256] = {
    0,0,0,0,8,8,8,8,8,8,16,16,16,16,16,16,16,24,24,24,24,24,24,32,32,32,32,32,32,32,2,2,
    2,2,2,2,10,10,10,10,10,10,10,18,18,18,18,18,18,26,26,26,26,26,26,26,34,34,34,34,34,34,4,4,
    4,4,4,4,4,12,12,12,12,12,12,20,20,20,20,20,20,20,28,28,28,28,28,28,36,36,36,36,36,36,36,6,
    6,6,6,6,6,14,14,14,14,14,14,14,22,22,22,22,22,22,30,30,30,30,30,30,30,38,38,38,38,38,38,38,
    39,39,39,39,39,39,39,39,31,31,31,31,31,31,23,23,23,23,23,23,23,15,15,15,15,15,15,7,7,7,7,7,
    7,7,37,37,37,37,37,37,29,29,29,29,29,29,29,21,21,21,21,21,21,13,13,13,13,13,13,13,5,5,5,5,
    5,5,35,35,35,35,35,35,35,27,27,27,27,27,27,19,19,19,19,19,19,19,11,11,11,11,11,11,3,3,3,3,
    3,3,3,33,33,33,33,33,33,25,25,25,25,25,25,25,17,17,17,17,17,17,9,9,9,9,9,9,9,1,1,1 };
BCA_K u8 bca7_quint[125] = {
    0,1,2,3,4,8,9,10,11,12,16,17,18,19,20,24,25,26,27,28,5,13,21,29,6,
    32,33,34,35,36,40,41,42,43,44,48,49,50,51,52,56,57,58,59,60,37,45,53,61,14,
    64,65,66,67,68,72,73,74,75,76,80,81,82,83,84,88,89,90,91,92,69,77,85,93,22,
    96,97,98,99,100,104,105,106,107,108,112,113,114,115,116,120,121,122,123,124,101,109,117,125,30,
    102,103,70,71,38,110,111,78,79,46,118,119,86,87,54,126,127,94,95,62,39,47,55,63,7 };

BCA_FN u32 bca7_bits(BCA_T const u32 *w, BCA_T u32 *pos, u32 n) {   // the next n (0..8) bits
    u32 p = *pos, i = p >> 5, s = p & 31u;
    if (!n || p + n > 128u) return 0u;
    u32 v = w[i] >> s; if (s + n > 32u) v |= w[i + 1u] << (32u - s);
    *pos = p + n; return v & ((1u << n) - 1u);
}
// px[texel * 4 + channel]; e[endpoint * 4 + channel] in 8 bits and wc / wa the weights (0..64) of colour and alpha, all before the rotation. Returns mode | rotation << 4 (8: reserved mode)
BCA_FN u32 bca7_decode(BCA_T const u32 *bc, BCA_T s32 *px, BCA_T u32 *e, BCA_T u32 *wc, BCA_T u32 *wa) {
    u32 mode = 0, pos = 0;
    for (u32 i = 0; i < 8; i++) if (!((bc[0] >> i) & 1u) && mode == i) mode = i + 1u;
    if (mode > 7u) { for (u32 i = 0; i < 64; i++) px[i] = 0; return 8u; }   // reserved: transparent black
    pos = mode + 1u;
    u32 ns = bca7_mode[mode][0], cb = bca7_mode[mode][4], ab = bca7_mode[mode][5], pb = bca7_mode[mode][6], ib = bca7_mode[mode][7], ib2 = bca7_mode[mode][8];
    u32 part = bca7_bits(bc, &pos, bca7_mode[mode][1]), rot = bca7_bits(bc, &pos, bca7_mode[mode][2]), sel = bca7_bits(bc, &pos, bca7_mode[mode][3]);
    u32 ne = ns * 2u, ix[16], ix2[16];
    for (u32 i = 0; i < 24; i++) e[i] = 0;
    for (u32 c = 0; c < 4; c++) for (u32 k = 0; k < ne; k++) e[k * 4u + c] = bca7_bits(bc, &pos, c < 3u ? cb : ab);
    if (pb) {
        u32 last = 0;
        for (u32 k = 0; k < ne; k++) {
            if (pb == 1u || !(k & 1u)) last = bca7_bits(bc, &pos, 1);
            for (u32 c = 0; c < 4; c++) e[k * 4u + c] = (e[k * 4u + c] << 1) | last;
        }
        cb++; if (ab) ab++;
    }
    for (u32 k = 0; k < ne; k++) for (u32 c = 0; c < 4; c++) {
        u32 b = c < 3u ? cb : ab;
        if (!b) { e[k * 4u + c] = 255u; continue; }
        u32 v = e[k * 4u + c] << (8u - b); e[k * 4u + c] = v | (v >> b);
    }
    u32 sub[16];
    for (u32 i = 0; i < 16; i++) {
        sub[i] = ns == 1u ? 0u : ns == 2u ? (bca7_p2[part] >> i) & 1u : (bca7_p3[part] >> (2u * i)) & 3u;
        u32 fix = (i == 0u || (ns == 2u && i == (u32)bca7_a2[part]) || (ns == 3u && (i == ((u32)bca7_a3[part] & 15u) || i == ((u32)bca7_a3[part] >> 4)))) ? 1u : 0u;
        ix[i] = bca7_bits(bc, &pos, ib - fix);
    }
    for (u32 i = 0; i < 16; i++) ix2[i] = ib2 ? bca7_bits(bc, &pos, ib2 - (i ? 0u : 1u)) : 0u;
    for (u32 i = 0; i < 16; i++) {
        wc[i] = bca7_w[ib - 2u][ix[i]]; wa[i] = wc[i];
        if (ib2) { u32 w2 = bca7_w[ib2 - 2u][ix2[i]]; if (sel) wc[i] = w2; else wa[i] = w2; }
        for (u32 c = 0; c < 4; c++) { u32 w = c < 3u ? wc[i] : wa[i]; px[i * 4u + c] = (s32)((e[sub[i] * 8u + c] * (64u - w) + e[sub[i] * 8u + 4u + c] * w + 32u) >> 6); }
        if (rot) { s32 t = px[i * 4u + 3u]; px[i * 4u + 3u] = px[i * 4u + rot - 1u]; px[i * 4u + rot - 1u] = t; }
    }
    return mode | (rot << 4);
}
BCA_FN s32 bca7_near48(s32 x) {   // as bca_near48, from the two levels around x
    s32 l = (x * 47 + 127) / 255, best = l, bd = 1 << 20;
    for (s32 i = l - 1; i <= l + 1; i++) { if (i < 0 || i > 47) continue; s32 d = (s32)bca_unq48[i] - x; d = d < 0 ? -d : d; if (d < bd) { bd = d; best = i; } }
    return best;
}
BCA_FN s32 bca7_quant(s32 x, u32 lay) {   // the endpoint value of the layout's range nearest to x (layout 0: 48 levels, 1: 192, 2: all 256)
    x = x < 0 ? 0 : (x > 255 ? 255 : x);
    return lay >= 2u ? x : lay == 1u ? (s32)bca7_q192[x] : (s32)bca_unq48[bca7_near48(x)];
}
// One line through the channels of mask: endpoints e0 / e1 (values of the layout's range) and a weight level a texel. Returns the squared error over those channels
BCA_FN s32 bca7_fit(BCA_T const s32 *px, u32 mask, u32 lay, BCA_T s32 *e0, BCA_T s32 *e1, BCA_T u32 *wi) {
    s32 mean[4], cov[4][4], v[4];
    for (u32 c = 0; c < 4; c++) { s32 s = 8; for (u32 i = 0; i < 16; i++) s += px[i * 4u + c]; mean[c] = s >> 4; v[c] = 0; }
    u32 big = 0; s32 bigv = -1;
    for (u32 a = 0; a < 4; a++) for (u32 b = a; b < 4; b++) {
        s32 s = 0; if (((mask >> a) & 1u) && ((mask >> b) & 1u)) for (u32 i = 0; i < 16; i++) s += (px[i * 4u + a] - mean[a]) * (px[i * 4u + b] - mean[b]);
        cov[a][b] = s; cov[b][a] = s; if (a == b && s > bigv) { bigv = s; big = a; }
    }
    for (u32 c = 0; c < 4; c++) v[c] = cov[big][c];
    for (u32 it = 0; it < 6; it++) {   // power iteration: the direction of the largest variance, kept within 8 bits
        s32 m = 0, n[4];
        for (u32 c = 0; c < 4; c++) { s32 a = v[c] < 0 ? -v[c] : v[c]; m = a > m ? a : m; }
        s32 sh = 0; for (s32 k = 16; k > 0; k >>= 1) if ((m >> sh) >> k > 127) sh += k;
        if ((m >> sh) > 255) sh++;
        for (u32 c = 0; c < 4; c++) v[c] = v[c] < 0 ? -((-v[c]) >> sh) : v[c] >> sh;
        if (it == 5u) break;
        for (u32 a = 0; a < 4; a++) { n[a] = 0; for (u32 b = 0; b < 4; b++) n[a] += cov[a][b] * v[b]; }
        for (u32 c = 0; c < 4; c++) v[c] = n[c];
    }
    s32 vv = 0, lo = 1 << 30, hi = -(1 << 30);
    for (u32 c = 0; c < 4; c++) vv += v[c] * v[c];
    for (u32 i = 0; i < 16; i++) { s32 t = 0; for (u32 c = 0; c < 4; c++) t += (px[i * 4u + c] - mean[c]) * v[c]; lo = t < lo ? t : lo; hi = t > hi ? t : hi; }
    if (!vv) vv = 1;
    s32 t0[4], t1[4], best = 1 << 30; u32 tw[16];
    for (u32 c = 0; c < 4; c++) { t0[c] = mean[c] + v[c] * lo / vv; t1[c] = mean[c] + v[c] * hi / vv; }
    for (u32 it = 0; it < 2; it++) {
        s32 dd = 0, err = 0;
        for (u32 c = 0; c < 4; c++) { t0[c] = bca7_quant(t0[c], lay); t1[c] = bca7_quant(t1[c], lay); if ((mask >> c) & 1u) dd += (t1[c] - t0[c]) * (t1[c] - t0[c]); }
        s32 sh = 0; for (s32 k = 8; k > 0; k >>= 1) if ((dd >> sh) >> k > 1023) sh += k;
        if ((dd >> sh) > 1023) sh++;
        s32 rec = dd ? (64 << 16) / ((dd >> sh) + 1) : 0;   // one division a pass: weight = t * 64 / dd
        for (u32 i = 0; i < 16; i++) {
            s32 t = 0; for (u32 c = 0; c < 4; c++) if ((mask >> c) & 1u) t += (px[i * 4u + c] - t0[c]) * (t1[c] - t0[c]);
            t = t <= 0 ? 0 : t >= dd ? 64 : ((t >> sh) * rec + 32768) >> 16; tw[i] = (u32)bca7_near[lay][t];
            for (u32 c = 0; c < 4; c++) if ((mask >> c) & 1u) { s32 d = bca_lerp(t0[c], t1[c], (s32)bca7_lev[lay][tw[i]]) - px[i * 4u + c]; err += d * d; }
        }
        if (err < best) { best = err; for (u32 c = 0; c < 4; c++) { e0[c] = t0[c]; e1[c] = t1[c]; } for (u32 i = 0; i < 16; i++) wi[i] = tw[i]; }
        if (it == 1u || !err) break;
        s32 saa = 0, sab = 0, sbb = 0;   // least squares: the best endpoints for these weights, within 32 bits (the sums of products lose their low 4 bits)
        for (u32 i = 0; i < 16; i++) { s32 b = (s32)bca7_lev[lay][tw[i]], a = 64 - b; saa += a * a; sab += a * b; sbb += b * b; }
        saa >>= 4; sab >>= 4; sbb >>= 4;
        s32 det = (saa * sbb - sab * sab) >> 2; if (det <= 0) break;   // 2^6 of scale: the 64 the weights sum to
        for (u32 c = 0; c < 4; c++) {
            s32 sac = 0, sbc = 0; for (u32 i = 0; i < 16; i++) { s32 b = (s32)bca7_lev[lay][tw[i]]; sac += (64 - b) * px[i * 4u + c]; sbc += b * px[i * 4u + c]; }
            t0[c] = (sac * sbb - sbc * sab + det / 2) / det; t1[c] = (saa * sbc - sab * sac + det / 2) / det;
        }
    }
    return best;
}
// bc: the BC7 block as four little-endian words. out: the ASTC block as four words (zeroed here). Returns the layout id (| BCA_SWAPPED)
BCA_FN u32 bca7_transcode(BCA_T const u32 *bc, BCA_T u32 *out) {
    s32 px[64]; u32 be[24], wc[16], wa[16], info = bca7_decode(bc, px, be, wc, wa);
    out[0] = 0; out[1] = 0; out[2] = 0; out[3] = 0;
    u32 same = 1, opaque = 1;
    for (u32 i = 0; i < 16; i++) { for (u32 c = 0; c < 4; c++) if (px[i * 4u + c] != px[c]) same = 0; if (px[i * 4u + 3u] != 255) opaque = 0; }
    if (same) {   // void-extent block, exact
        out[0] = 0xFFFFFDFCu; out[1] = 0xFFFFFFFFu;
        out[2] = (u32)(px[0] * 257) | ((u32)(px[1] * 257) << 16); out[3] = (u32)(px[2] * 257) | ((u32)(px[3] * 257) << 16);
        return BCA_L0_SOLID;
    }
    if (((info & 15u) == 1u || (info & 15u) == 3u || (info & 15u) == 7u)) {   // two lines, each with BC7's own endpoints and weights, where ASTC has the shape
        u32 part = (info & 15u) == 1u ? (bc[0] >> 2) & 63u : (info & 15u) == 3u ? (bc[0] >> 4) & 63u : (bc[0] >> 8) & 63u, seed = bca7_seed[part];
        if (seed != 65535u) {
            u32 inv = seed >> 10, n = opaque ? 3u : 4u, tp[4], flip = 0, pos = 29, cd[16]; tp[0] = 0; tp[1] = 0; tp[2] = 0; tp[3] = 0;
            for (u32 i = 0; i < 16; i++) cd[i] = 0;
            for (u32 k = 0; k < 2; k++) {
                u32 q = (k ^ inv) * 8u, at = k * 2u * n; s32 d = 0;   // k: ASTC's partition
                for (u32 c = 0; c < n; c++) for (u32 j = 0; j < 2; j++) {
                    u32 x = be[q + 4u * j + c], v = opaque ? (u32)bca7_code40[x] : (x * 15u + 127u) / 255u; cd[at + 2u * c + j] = v;
                    if (c < 3u) { s32 y = opaque ? (s32)bca7_unq40[v] : (s32)(v * 17u); d += j ? y : -y; }
                }
                if (d < 0) { flip |= 1u << k; for (u32 c = 0; c < n; c++) { u32 t = cd[at + 2u * c]; cd[at + 2u * c] = cd[at + 2u * c + 1u]; cd[at + 2u * c + 1u] = t; } }
            }
            bca_putl(out, 0, 128, 11, 0x42u); bca_putl(out, 11, 128, 2, 1u); bca_putl(out, 13, 128, 10, seed & 1023u); bca_putl(out, 23, 128, 6, (opaque ? 8u : 12u) << 2);
            if (opaque) for (u32 g = 0; g < 12; g += 3) {
                u32 Q = bca7_quint[(cd[g] >> 3) + 5u * (cd[g + 1u] >> 3) + 25u * (cd[g + 2u] >> 3)];
                bca_putl(out, pos, 128, 16, (cd[g] & 7u) | ((Q & 7u) << 3) | ((cd[g + 1u] & 7u) << 6) | (((Q >> 3) & 3u) << 9) | ((cd[g + 2u] & 7u) << 11) | ((Q >> 5) << 14)); pos += 16;
            } else for (u32 i = 0; i < 16; i++) { bca_putl(out, pos, 128, 4, cd[i]); pos += 4; }
            for (u32 i = 0; i < 16; i++) { u32 k = ((bca7_p2[part] >> i) & 1u) ^ inv, v = bca7_near[0][wc[i]]; bca_putl(tp, 2u * i, 128, 2, ((flip >> k) & 1u) ? 3u - v : v); }
            bca_rev(out, tp, 32);
            return flip ? (BCA7_TWO | BCA_SWAPPED) : BCA7_TWO;
        }
    }
    s32 e0[4], e1[4], a0[4], a1[4], err = 1 << 30, er2 = 0; u32 w[16], w2[16], v1[16], all = opaque ? 7u : 15u, lay = opaque ? 2u : 1u, id = opaque ? BCA7_OPAQUE : BCA7_ALPHA, ch = 3u, sw = 0;
    u32 mode = info & 15u, rot = info >> 4;
    if (mode >= 4u && mode <= 6u) {   // one line: BC7's own endpoints and weights, not a new fit. Modes 4 and 5 have a channel on weights of its own: the alpha field, or the channel swapped with it
        u32 own = 0, line = 0;   // whether the own channel, and the others, change across the block
        ch = rot ? rot - 1u : 3u;
        for (u32 c = 0; c < 4; c++) { e0[c] = (s32)be[c]; e1[c] = (s32)be[4u + c]; }
        if (rot) { s32 t = e0[3]; e0[3] = e0[ch]; e0[ch] = t; t = e1[3]; e1[3] = e1[ch]; e1[ch] = t; }
        for (u32 i = 1; i < 16; i++) for (u32 c = 0; c < 4; c++) if (px[i * 4u + c] != px[c]) { if (c == ch) own = 1u; else line = 1u; }
        if (mode != 6u) {
            u32 eight = 0;
            if (!own) { e0[ch] = px[ch]; e1[ch] = px[ch]; }
            else if (!line) for (u32 c = 0; c < 4; c++) if (c != ch) { e0[c] = px[c]; e1[c] = px[c]; }
            for (u32 i = 0; i < 16; i++) { w2[i] = wa[i]; w[i] = line ? wc[i] : wa[i]; if (w[i] != 0u && w[i] != 21u && w[i] != 43u && w[i] != 64u) eight = 1u; }
            lay = own && line ? 0u : eight ? 1u : 3u; id = lay == 0u ? BCA7_DUAL : lay == 1u ? BCA7_ALPHA : BCA7_EXACT;
        } else for (u32 i = 0; i < 16; i++) w[i] = wc[i];
        for (u32 c = 0; c < 4; c++) { e0[c] = bca7_quant(e0[c], lay); e1[c] = bca7_quant(e1[c], lay); }
        for (u32 i = 0; i < 16; i++) { w[i] = bca7_near[lay][w[i]]; if (!lay) w2[i] = bca7_near[0][w2[i]]; }
    } else
    for (u32 pass = 0; pass < 3; pass++) {   // 0: one line; 1: the other channels, 2: the channel that fits worst, on weights of its own. One call for all three, so that neighbouring blocks stay in step on the GPU
        s32 q0[4], q1[4]; u32 q[16];
        s32 e = bca7_fit(px, pass == 0u ? all : pass == 1u ? all & ~(1u << ch) : 1u << ch, pass ? 0u : lay, q0, q1, q);
        if (pass == 0u) {
            err = e; for (u32 c = 0; c < 4; c++) { e0[c] = q0[c]; e1[c] = q1[c]; }
            for (u32 i = 0; i < 16; i++) w[i] = q[i];
            if (err <= 256) break;   // within 4 levels on average a texel
            s32 worst = -1;
            for (u32 c = 0; c < (opaque ? 3u : 4u); c++) { s32 s = 0; for (u32 i = 0; i < 16; i++) { s32 d = bca_lerp(e0[c], e1[c], (s32)bca7_lev[lay][w[i]]) - px[i * 4u + c]; s += d * d; } if (s > worst) { worst = s; ch = c; } }
        } else if (pass == 1u) {
            er2 = e; if (er2 >= err) break;
            for (u32 c = 0; c < 4; c++) { a0[c] = q0[c]; a1[c] = q1[c]; }
            for (u32 i = 0; i < 16; i++) v1[i] = q[i];
        } else if (er2 + e < err) {
            for (u32 i = 0; i < 16; i++) { w[i] = v1[i]; w2[i] = q[i]; }
            for (u32 c = 0; c < 4; c++) { e0[c] = c == ch ? q0[c] : a0[c]; e1[c] = c == ch ? q1[c] : a1[c]; }
            if (opaque) { e0[3] = 255; e1[3] = 255; }
            lay = 0; id = BCA7_DUAL;
        }
    }
    if (e1[0] + e1[1] + e1[2] < e0[0] + e0[1] + e0[2]) {   // the decoder would blue-contract: swap the endpoints, invert the weights
        u32 top = lay == 2u ? 11u : lay == 1u ? 7u : 3u;   // 3: layouts 0 and 3
        sw = BCA_SWAPPED;
        for (u32 c = 0; c < 4; c++) { s32 t = e0[c]; e0[c] = e1[c]; e1[c] = t; }
        for (u32 i = 0; i < 16; i++) { w[i] = top - w[i]; if (!lay) w2[i] = 3u - w2[i]; }
    }
    u32 ev[8], tmp[4]; tmp[0] = 0; tmp[1] = 0; tmp[2] = 0; tmp[3] = 0;
    for (u32 c = 0; c < 4; c++) {
        u32 a = (u32)e0[c], b = (u32)e1[c];
        ev[2u * c] = lay >= 2u ? a : lay == 1u ? (u32)bca7_raw192[a] : (u32)bca_raw48[bca7_near48(e0[c])];
        ev[2u * c + 1u] = lay >= 2u ? b : lay == 1u ? (u32)bca7_raw192[b] : (u32)bca_raw48[bca7_near48(e1[c])];
    }
    if (lay == 2u) {
        for (u32 i = 0; i < 16; i++) w[i] = bca7_raw12[w[i]];
        bca_putl(out, 0, 128, 11, 0x251u); bca_putl(out, 13, 128, 4, 8u);
        for (u32 i = 0; i < 6; i++) bca_putl(out, 17u + 8u * i, 128, 8, ev[i]);
        u32 n = bca_ise_trit(tmp, 0, w, 16, 2); bca_rev(out, tmp, n);
    } else if (lay == 3u) {   // the layout of BC2 / BC3 blocks with one alpha: exact
        bca_putl(out, 0, 128, 11, 0x42u); bca_putl(out, 13, 128, 4, 12u);
        for (u32 i = 0; i < 8; i++) bca_putl(out, 17u + 8u * i, 128, 8, ev[i]);
        for (u32 i = 0; i < 16; i++) bca_putl(tmp, 2u * i, 128, 2, w[i]);
        bca_rev(out, tmp, 32);
    } else if (lay == 1u) {
        bca_putl(out, 0, 128, 11, 0x53u); bca_putl(out, 13, 128, 4, 12u);
        bca_ise_trit(out, 17, ev, 8, 6);
        for (u32 i = 0; i < 16; i++) bca_putl(tmp, 3u * i, 128, 3, w[i]);
        bca_rev(out, tmp, 48);
    } else {
        bca_putl(out, 0, 128, 11, 0x442u); bca_putl(out, 13, 128, 4, 12u);
        bca_ise_trit(out, 17, ev, 8, 4);
        for (u32 i = 0; i < 16; i++) { bca_putl(tmp, 4u * i, 128, 2, w[i]); bca_putl(tmp, 4u * i + 2u, 128, 2, w2[i]); }
        bca_rev(out, tmp, 64); bca_putl(out, 62, 128, 2, ch);
    }
    return id | sw;
}
)
