#pragma once

#include <stdint.h>

void fw_sync_init(void); // keyboard_post_init_user
void fw_sync_task(void); // housekeeping_task_user, both halves

// Peripheral: percent of an incoming update received, or -1 if none running.
int8_t fw_sync_progress(void);
