#include "settings.h"

#include <string.h>

#include "nvs.h"

#define NS "watch"

void settings_load(settings_t *s)
{
    *s = (settings_t){.pin = "", .volume = 70, .brightness = 90, .dim_delay_s = 20, .night_start = 20 * 60 + 30,
                      .night_end = 7 * 60};
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t len = sizeof s->pin;
    nvs_get_str(h, "pin", s->pin, &len);
    nvs_get_u8(h, "vol", &s->volume);
    nvs_get_u8(h, "bright", &s->brightness);
    nvs_get_u8(h, "dim", &s->dim_delay_s);
    nvs_get_u16(h, "n_start", &s->night_start);
    nvs_get_u16(h, "n_end", &s->night_end);
    nvs_close(h);
}

bool settings_save(const settings_t *s)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    bool ok = nvs_set_str(h, "pin", s->pin) == ESP_OK && nvs_set_u8(h, "vol", s->volume) == ESP_OK &&
              nvs_set_u8(h, "bright", s->brightness) == ESP_OK && nvs_set_u8(h, "dim", s->dim_delay_s) == ESP_OK &&
              nvs_set_u16(h, "n_start", s->night_start) == ESP_OK && nvs_set_u16(h, "n_end", s->night_end) == ESP_OK &&
              nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}
