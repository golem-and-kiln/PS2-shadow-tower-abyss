#include "port/bug_media.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint8_t *read_entire_file(const char *path, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) {
        free(buf);
        return NULL;
    }
    *out_size = got;
    return buf;
}

static int run_encode_raw_rgba(const char *in_path, uint32_t w, uint32_t h, const char *out_path) {
    size_t sz = 0;
    uint8_t *raw = read_entire_file(in_path, &sz);
    size_t expected = (size_t)w * h * 4u;
    if (!raw || sz < expected) {
        fprintf(stderr, "bug_media_test: bad raw rgba %s (%zu vs %zu)\n", in_path, sz, expected);
        free(raw);
        return 1;
    }
    int ok = port_bug_write_jpeg(out_path, (const uint32_t *)raw, w, h, 1600, 900, 82, 350u * 1024u);
    free(raw);
    if (!ok) {
        fprintf(stderr, "bug_media_test: port_bug_write_jpeg failed\n");
        return 1;
    }
    return 0;
}

static int run_encode_wav(const char *in_path, const char *out_path) {
    size_t sz = 0;
    uint8_t *wav = read_entire_file(in_path, &sz);
    if (!wav || sz < 44 || memcmp(wav, "RIFF", 4) != 0 || memcmp(wav + 8, "WAVE", 4) != 0) {
        fprintf(stderr, "bug_media_test: invalid WAV %s\n", in_path);
        free(wav);
        return 1;
    }
    size_t pos = 12;
    const uint8_t *data_ptr = NULL;
    uint32_t data_sz = 0;
    while (pos + 8 <= sz) {
        uint32_t csz = rd_u32_le(wav + pos + 4);
        if (memcmp(wav + pos, "data", 4) == 0) {
            data_ptr = wav + pos + 8;
            data_sz = csz;
            if (pos + 8 + data_sz > sz) {
                data_sz = (uint32_t)(sz - (pos + 8));
            }
            break;
        }
        pos += 8 + csz + (csz & 1u);
    }
    if (!data_ptr || data_sz < 4) {
        fprintf(stderr, "bug_media_test: missing data chunk in %s\n", in_path);
        free(wav);
        return 1;
    }
    uint32_t frames = data_sz / 4u;
    int ok = port_bug_write_ima_adpcm_wav(out_path, (const int16_t *)data_ptr, frames, 20u);
    free(wav);
    if (!ok) {
        fprintf(stderr, "bug_media_test: port_bug_write_ima_adpcm_wav failed\n");
        return 1;
    }
    return 0;
}

static int verify_jpeg_file(const char *path, uint16_t expected_w, uint16_t expected_h, size_t max_bytes) {
    size_t sz = 0;
    uint8_t *data = read_entire_file(path, &sz);
    if (!data || sz < 128) {
        fprintf(stderr, "verify_jpeg: failed to read %s\n", path);
        free(data);
        return 0;
    }
    if (data[0] != 0xFF || data[1] != 0xD8 || data[sz - 2] != 0xFF || data[sz - 1] != 0xD9) {
        fprintf(stderr, "verify_jpeg: bad SOI/EOI markers\n");
        free(data);
        return 0;
    }
    if (sz > max_bytes) {
        fprintf(stderr, "verify_jpeg: size %zu exceeds max %zu\n", sz, max_bytes);
        free(data);
        return 0;
    }

    int found_sof0 = 0;
    uint16_t got_w = 0, got_h = 0;
    size_t pos = 2;
    while (pos + 4 <= sz) {
        if (data[pos] != 0xFF) {
            pos++;
            continue;
        }
        uint8_t marker = data[pos + 1];
        if (marker == 0xD9 || marker == 0xDA) {
            break;
        }
        if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) {
            pos += 2;
            continue;
        }
        uint16_t seg_len = rd_u16_be(data + pos + 2);
        if (marker == 0xC0 && pos + 9 <= sz) {
            got_h = rd_u16_be(data + pos + 5);
            got_w = rd_u16_be(data + pos + 7);
            found_sof0 = 1;
        }
        pos += 2u + seg_len;
    }
    free(data);

    if (!found_sof0 || got_w != expected_w || got_h != expected_h) {
        fprintf(stderr, "verify_jpeg: SOF0=%d got %ux%u expected %ux%u\n",
                found_sof0, got_w, got_h, expected_w, expected_h);
        return 0;
    }
    printf("[bug_media_test] JPEG OK: %ux%u, %zu bytes\n", got_w, got_h, sz);
    return 1;
}

static int verify_ima_wav_file(const char *path, size_t max_bytes) {
    size_t sz = 0;
    uint8_t *data = read_entire_file(path, &sz);
    if (!data || sz < 60) {
        fprintf(stderr, "verify_wav: failed to read %s\n", path);
        free(data);
        return 0;
    }
    if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0 ||
        memcmp(data + 12, "fmt ", 4) != 0 || memcmp(data + 40, "fact", 4) != 0 ||
        memcmp(data + 52, "data", 4) != 0) {
        fprintf(stderr, "verify_wav: invalid chunk layout\n");
        free(data);
        return 0;
    }
    uint16_t fmt_tag = rd_u16_le(data + 20);
    uint16_t channels = rd_u16_le(data + 22);
    uint32_t rate = rd_u32_le(data + 24);
    uint16_t block_align = rd_u16_le(data + 32);
    uint16_t bps = rd_u16_le(data + 34);
    if (fmt_tag != 0x0011u || channels != 2u || rate != 24000u || block_align != 1024u || bps != 4u) {
        fprintf(stderr, "verify_wav: unexpected fmt tag=0x%04x ch=%u rate=%u ba=%u bps=%u\n",
                fmt_tag, channels, rate, block_align, bps);
        free(data);
        return 0;
    }
    if (sz > max_bytes) {
        fprintf(stderr, "verify_wav: size %zu exceeds max %zu\n", sz, max_bytes);
        free(data);
        return 0;
    }
    free(data);
    printf("[bug_media_test] IMA ADPCM WAV OK: %zu bytes\n", sz);
    return 1;
}

int main(int argc, char **argv) {
    if (argc == 6 && strcmp(argv[1], "--encode-raw-rgba") == 0) {
        return run_encode_raw_rgba(argv[2], (uint32_t)strtoul(argv[3], NULL, 10),
                                   (uint32_t)strtoul(argv[4], NULL, 10), argv[5]);
    }
    if (argc == 4 && strcmp(argv[1], "--encode-wav") == 0) {
        return run_encode_wav(argv[2], argv[3]);
    }

    const char *tmp = getenv("TEMP");
    if (!tmp || !tmp[0]) tmp = getenv("TMP");
    if (!tmp || !tmp[0]) tmp = ".";

    char jpg_path[512], wav20_path[512], wav_trim_path[512], wav_sil_path[512];
    snprintf(jpg_path, sizeof(jpg_path), "%s/golem_bug_media_test.jpg", tmp);
    snprintf(wav20_path, sizeof(wav20_path), "%s/golem_bug_media_test_20s.wav", tmp);
    snprintf(wav_trim_path, sizeof(wav_trim_path), "%s/golem_bug_media_test_trim.wav", tmp);
    snprintf(wav_sil_path, sizeof(wav_sil_path), "%s/golem_bug_media_test_sil.wav", tmp);

    /* 1. 2560x1440 synthetic RGBA frame -> <= 1600x900 JPEG < 350 KB */
    const uint32_t w = 2560u, h = 1440u;
    uint32_t *rgba = (uint32_t *)malloc((size_t)w * h * sizeof(uint32_t));
    if (!rgba) return 1;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t r = (uint8_t)((x * 255u) / w);
            uint8_t g = (uint8_t)((y * 255u) / h);
            uint8_t b = (uint8_t)(((x ^ y) & 31u) * 8u);
            if (((x / 32u) + (y / 32u)) % 17u == 0) {
                r = 240; g = 220; b = 120;
            }
            rgba[(size_t)y * w + x] = (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u;
        }
    }
    if (!port_bug_write_jpeg(jpg_path, rgba, w, h, 1600u, 900u, 82, 350u * 1024u) ||
        !verify_jpeg_file(jpg_path, 1600u, 900u, 350u * 1024u)) {
        free(rgba);
        return 1;
    }
    free(rgba);

    /* 2. 20s 48 kHz stereo sine wave -> IMA ADPCM WAV < 500 KB */
    const uint32_t frames = 48000u * 20u;
    int16_t *pcm = (int16_t *)malloc((size_t)frames * 2u * sizeof(int16_t));
    if (!pcm) return 1;
    for (uint32_t i = 0; i < frames; i++) {
        double t = (double)i / 48000.0;
        pcm[(size_t)i * 2u] = (int16_t)(18000.0 * sin(2.0 * 3.14159265358979323846 * 440.0 * t));
        pcm[(size_t)i * 2u + 1u] = (int16_t)(16000.0 * sin(2.0 * 3.14159265358979323846 * 660.0 * t));
    }
    if (!port_bug_write_ima_adpcm_wav(wav20_path, pcm, frames, 20u) ||
        !verify_ima_wav_file(wav20_path, 500u * 1024u)) {
        free(pcm);
        return 1;
    }

    /* 3. 18.5s silence + 1.5s tone -> trimmed < 100 KB */
    memset(pcm, 0, (size_t)(48000u * 18u + 24000u) * 2u * sizeof(int16_t));
    if (!port_bug_write_ima_adpcm_wav(wav_trim_path, pcm, frames, 20u) ||
        !verify_ima_wav_file(wav_trim_path, 100u * 1024u)) {
        free(pcm);
        return 1;
    }

    /* 4. 20s full silence -> <= 1s kept < 60 KB */
    memset(pcm, 0, (size_t)frames * 2u * sizeof(int16_t));
    if (!port_bug_write_ima_adpcm_wav(wav_sil_path, pcm, frames, 20u) ||
        !verify_ima_wav_file(wav_sil_path, 60u * 1024u)) {
        free(pcm);
        return 1;
    }

    free(pcm);
    remove(jpg_path);
    remove(wav20_path);
    remove(wav_trim_path);
    remove(wav_sil_path);
    printf("[bug_media_test] ALL TESTS PASSED\n");
    return 0;
}
