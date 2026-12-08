// Board services: shared I2C bus, AXP2101 battery, QMI8658 motion, PWR / BOOT buttons.
// Pins (1.75C schematic): BOOT = GPIO0 (low = pressed), PWR state SYS_OUT = GPIO3 (high = pressed),
// QMI8658 INT1 = GPIO21, I2C SCL/SDA = GPIO14/15.
#pragma once
#include <stdbool.h>

#include "drivers/axp2101.h"

typedef enum { BTN_NONE = 0, BTN_PWR_SHORT, BTN_PWR_DOUBLE, BTN_BOOT_LONG } board_button_t;

void board_init(void);
bool board_battery(axp2101_status_t *out);

// Poll every ~50 ms from one task. Returns a button gesture when one completes.
board_button_t board_poll_buttons(void);

// Poll every ~100 ms. True when the watch was lifted / moved noticeably.
bool board_poll_motion(void);
