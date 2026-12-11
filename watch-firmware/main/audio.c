#include "audio.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bsp/esp-bsp.h"
#include "esp_audio_simple_dec.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "decoder/esp_audio_dec_default.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "storage.h"

static const char *TAG = "audio";

#define CLIP_MAX_BYTES (64 * 1024)
#define PCM_CHUNK      4608  // one MP3 frame of stereo 16-bit is 4608 bytes; mono needs half

typedef struct {
    int n;
    char paths[AUDIO_MAX_SEQ][48];
} job_t;

static QueueHandle_t s_q;
static esp_codec_dev_handle_t s_spk;
static atomic_bool s_busy;
static _Atomic float s_level;
static int s_open_rate, s_open_ch;
static volatile int s_volume = 90;
static esp_pm_lock_handle_t s_pm;  // full CPU speed while decoding  // kept here: the codec drops volume changes while it is closed

static void update_level(const int16_t *pcm, int samples)
{
    if (samples <= 0) {
        return;
    }
    double acc = 0;
    for (int i = 0; i < samples; i++) {
        acc += (double)pcm[i] * pcm[i];
    }
    float rms = (float)sqrt(acc / samples) / 8000.0f;  // speech at -16 LUFS sits around 0.3..1
    if (rms > 1.0f) {
        rms = 1.0f;
    }
    float prev = atomic_load(&s_level);
    atomic_store(&s_level, prev * 0.4f + rms * 0.6f);
}

static bool ensure_open(int rate, int ch)
{
    if (rate == s_open_rate && ch == s_open_ch) {
        return true;
    }
    if (s_open_rate) {
        esp_codec_dev_close(s_spk);
    }
    esp_codec_dev_sample_info_t fs = {.bits_per_sample = 16, .channel = (uint8_t)ch, .sample_rate = (uint32_t)rate};
    if (esp_codec_dev_open(s_spk, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "codec open %d Hz x%d failed", rate, ch);
        s_open_rate = 0;
        return false;
    }
    s_open_rate = rate;
    s_open_ch = ch;
    esp_codec_dev_set_out_vol(s_spk, s_volume);
    return true;
}

static void play_file(const char *rel, uint8_t *in, uint8_t **out, uint32_t *out_len)
{
    char path[80];
    snprintf(path, sizeof path, FS_ROOT "/audio/%s", rel);
    FILE *f = fopen(path, "rb");
    if (!f) {
        ESP_LOGW(TAG, "missing clip %s", path);
        return;
    }
    size_t len = fread(in, 1, CLIP_MAX_BYTES, f);
    fclose(f);

    esp_audio_simple_dec_cfg_t cfg = {.dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3};
    esp_audio_simple_dec_handle_t dec = NULL;
    if (esp_audio_simple_dec_open(&cfg, &dec) != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "decoder open failed");
        return;
    }
    esp_audio_simple_dec_raw_t raw = {.buffer = in, .len = (uint32_t)len, .eos = true};
    esp_audio_simple_dec_out_t fr = {.buffer = *out, .len = *out_len};
    bool info_done = false;
    while (raw.len) {
        esp_audio_err_t r = esp_audio_simple_dec_process(dec, &raw, &fr);
        if (r == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
            uint8_t *nb = heap_caps_realloc(*out, fr.needed_size, MALLOC_CAP_SPIRAM);
            if (!nb) {
                break;
            }
            *out = nb;
            *out_len = fr.needed_size;
            fr.buffer = nb;
            fr.len = fr.needed_size;
            continue;
        }
        if (r != ESP_AUDIO_ERR_OK) {
            ESP_LOGE(TAG, "decode error %d in %s", r, rel);
            break;
        }
        if (fr.decoded_size) {
            if (!info_done) {
                esp_audio_simple_dec_info_t info = {0};
                esp_audio_simple_dec_get_info(dec, &info);
                if (!ensure_open((int)info.sample_rate, info.channel)) {
                    break;
                }
                info_done = true;
            }
            update_level((const int16_t *)fr.buffer, (int)(fr.decoded_size / 2));
            esp_codec_dev_write(s_spk, fr.buffer, (int)fr.decoded_size);
        }
        raw.len -= raw.consumed;
        raw.buffer += raw.consumed;
    }
    esp_audio_simple_dec_close(dec);
}

static void audio_task(void *arg)
{
    uint8_t *in = heap_caps_malloc(CLIP_MAX_BYTES, MALLOC_CAP_SPIRAM);
    uint32_t out_len = PCM_CHUNK;
    uint8_t *out = heap_caps_malloc(out_len, MALLOC_CAP_SPIRAM);
    job_t job;
    for (;;) {
        if (!xQueueReceive(s_q, &job, portMAX_DELAY)) {
            continue;
        }
        if (s_pm) {
            esp_pm_lock_acquire(s_pm);
        }
        for (int i = 0; i < job.n; i++) {
            ESP_LOGI(TAG, "play %s", job.paths[i]);
            play_file(job.paths[i], in, &out, &out_len);
        }
        // let the I2S DMA drain before the mouth closes
        vTaskDelay(pdMS_TO_TICKS(120));
        if (uxQueueMessagesWaiting(s_q) == 0 && s_open_rate) {
            // battery: closing powers down the ES8311 and its speaker amp (PA pin) until the next
            // clip; esp_codec_dev_open re-applies the volume
            esp_codec_dev_close(s_spk);
            s_open_rate = 0;
        }
        atomic_store(&s_level, 0.0f);
        atomic_store(&s_busy, false);
        if (s_pm) {
            esp_pm_lock_release(s_pm);
        }
    }
}

void audio_init(int volume_percent)
{
    esp_audio_dec_register_default();         // the MP3 decoder itself
    esp_audio_simple_dec_register_default();  // the stream parsers on top of it
    s_spk = bsp_audio_codec_speaker_init();
    if (!s_spk) {
        ESP_LOGE(TAG, "speaker init failed");
        return;
    }
    audio_set_volume(volume_percent);
    esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "audio", &s_pm);
    s_q = xQueueCreate(2, sizeof(job_t));
    xTaskCreatePinnedToCore(audio_task, "audio", 6144, NULL, 6, NULL, 1);
}

void audio_set_volume(int volume_percent)
{
    s_volume = volume_percent < 0 ? 0 : (volume_percent > 100 ? 100 : volume_percent);
    if (s_spk && s_open_rate) {
        esp_codec_dev_set_out_vol(s_spk, s_volume);
    }
}

bool audio_play(const char *const *paths, int n)
{
    if (!s_q || n <= 0) {
        return false;
    }
    bool expected = false;
    if (!atomic_compare_exchange_strong(&s_busy, &expected, true)) {
        return false;  // ignore new taps while speaking
    }
    job_t job = {.n = n > AUDIO_MAX_SEQ ? AUDIO_MAX_SEQ : n};
    for (int i = 0; i < job.n; i++) {
        strlcpy(job.paths[i], paths[i], sizeof job.paths[i]);
    }
    if (xQueueSend(s_q, &job, 0) != pdTRUE) {
        atomic_store(&s_busy, false);
        return false;
    }
    return true;
}

bool audio_busy(void)
{
    return atomic_load(&s_busy);
}

float audio_level(void)
{
    return atomic_load(&s_level);
}
