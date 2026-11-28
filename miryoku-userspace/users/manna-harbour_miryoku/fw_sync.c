// Firmware update of the peripheral (left) half over the TRRS cable.
//
// Both halves run the same image (handedness is decided at runtime), so the
// master just streams its *own* flash contents to the peripheral through a
// user split RPC (FW_SYNC, custom_config.h). Only the half plugged into USB
// ever needs flashing; the other one catches up on the next boot.
//
//   1. Both halves CRC32 their running image at boot.
//   2. The master QUERYs the peripheral; if size/CRC differ it sends the
//      image in 64-byte DATA chunks (each with its own CRC — the split
//      transport doesn't checksum RPC payloads). Every reply carries the
//      peripheral's next expected offset, so retries are idempotent.
//   3. The peripheral erases a staging area in flash once, then programs it
//      a 256-byte page at a time (from housekeeping, not the RPC handler, so
//      IRQs are only off for ~1 ms per page). The old firmware stays
//      untouched until the whole image is staged and verified.
//   4. On COMMIT the peripheral checks the staged CRC, then a RAM-resident
//      routine copies staging over offset 0 with IRQs off and resets the
//      whole chip.
//
// The RP2040's ROM USB bootloader can't be overwritten, so a power cut during
// the (sub-second) commit copy is always recoverable with a USB flash.
//
// The peripheral must already run firmware containing this file, with the
// same split transaction table (see FW_SYNC in custom_config.h).

#include QMK_KEYBOARD_H
#include <string.h>
#include "transactions.h"
#include "split_util.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/regs/addressmap.h"
#include "hardware/structs/psm.h"
#include "hardware/structs/watchdog.h"
#include "wear_leveling_rp2040_flash_config.h"
#include "fw_sync.h"

#ifndef OLED_ENABLE
#    error "fw_sync.c is driven from oled.c's hooks, which need OLED_ENABLE"
#endif

#define FW_MAGIC 0xF55Cu
#define FW_CHUNK 64
#define FW_STAGING (256 * 1024) // flash offset of the staged image; also the max image size
#define FW_BLOCK (64 * 1024)    // erase unit: one block-erase is much faster than 16 sector erases
#define FW_MAX_ATTEMPTS 3       // full transfers per boot before giving up

enum { FW_QUERY, FW_DATA, FW_COMMIT };
enum { FW_ST_NOT_READY, FW_ST_IDLE, FW_ST_BUSY, FW_ST_COMMITTING };

typedef struct __attribute__((packed)) {
    uint8_t  cmd;
    uint8_t  len;    // DATA: payload bytes
    uint32_t offset; // DATA: where the payload goes
    uint32_t total;  // DATA/COMMIT: image size
    uint32_t crc;    // DATA: CRC of the fields above + payload; COMMIT: image CRC
    uint8_t  data[FW_CHUNK];
} fw_req_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint8_t  state; // FW_ST_*
    uint32_t size;  // running image
    uint32_t crc;
    uint32_t next;  // bytes received so far
} fw_resp_t;

_Static_assert(sizeof(fw_req_t) <= RPC_M2S_BUFFER_SIZE, "fw_req_t too big for the split RPC buffer");
_Static_assert(sizeof(fw_resp_t) <= RPC_S2M_BUFFER_SIZE, "fw_resp_t too big for the split RPC buffer");
_Static_assert(FLASH_PAGE_SIZE % FW_CHUNK == 0, "chunks must tile a page");
_Static_assert(FW_STAGING % FW_BLOCK == 0, "staging must be block-aligned");
_Static_assert(2 * FW_STAGING <= WEAR_LEVELING_RP2040_FLASH_BASE, "staging area overlaps the EEPROM");

extern char __flash_binary_end[]; // ChibiOS-Contrib RP2040_FLASH.ld

static uint32_t image_size, image_crc;
static bool     ready;

static uint32_t crc32(uint32_t crc, const void *data, uint32_t len) {
    const uint8_t *p = data;
    crc              = ~crc;
    while (len--) {
        crc ^= *p++;
        for (uint8_t i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

static uint32_t chunk_crc(const fw_req_t *r) {
    return crc32(0, r, offsetof(fw_req_t, crc)) ^ crc32(0, r->data, r->len);
}

static uint32_t block_align(uint32_t n) {
    return (n + FW_BLOCK - 1) / FW_BLOCK * FW_BLOCK;
}

// ---------------------------------------------------------------------------
// Peripheral
// ---------------------------------------------------------------------------

static uint8_t           page[FLASH_PAGE_SIZE] __attribute__((aligned(4)));
static volatile uint32_t rx_next, rx_total, rx_time, commit_crc;
static volatile bool     erase_pending, page_pending, commit_pending;

static bool busy(void) {
    return erase_pending || page_pending || commit_pending;
}

static void flash_op(bool erase, uint32_t offset, uint32_t size) {
    uint32_t ints = save_and_disable_interrupts();
    if (erase) {
        flash_range_erase(offset, size);
    } else {
        flash_range_program(offset, page, size);
    }
    restore_interrupts(ints);
}

// Runs from RAM with IRQs off: nothing here may touch flash-resident code,
// since flash is being rewritten underneath. The copy goes through a volatile
// pointer so the compiler can't turn it into a (flash-resident) memcpy call.
static void __no_inline_not_in_flash_func(commit_image)(uint32_t size) {
    save_and_disable_interrupts();
    flash_range_erase(0, block_align(size));
    for (uint32_t off = 0; off < size; off += FLASH_PAGE_SIZE) {
        const volatile uint32_t *src = (const volatile uint32_t *)(XIP_BASE + FW_STAGING + off);
        uint32_t                *dst = (uint32_t *)page;
        for (uint32_t i = 0; i < FLASH_PAGE_SIZE / 4; i++) dst[i] = src[i];
        flash_range_program(off, page, FLASH_PAGE_SIZE);
    }
    // Full-chip reset via the watchdog, like the ROM does after a USB flash.
    // NVIC_SystemReset() only resets the cores on RP2040, and ChibiOS doesn't
    // reset peripherals at boot, so the new firmware would start on top of
    // the old one's PIO/DMA/I2C/GPIO state (flickering OLED and LEDs).
    watchdog_hw->scratch[4] = 0; // no "boot to vector" magic: boot from flash
    psm_hw->wdsel           = PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS);
    watchdog_hw->ctrl       = WATCHDOG_CTRL_TRIGGER_BITS;
    for (;;) {
    }
}

// Accepts one QUERY/DATA/COMMIT request. Runs in the split transport thread, so
// only bookkeeping and memcpy here; the flash work happens in
// peripheral_task(). Anything refused is simply resent by the master.
static void accept(const fw_req_t *req, uint8_t in_len) {
    if (!ready || busy() || in_len < offsetof(fw_req_t, data)) return;

    if (req->cmd == FW_QUERY) { // the master queries before every transfer
        rx_next = rx_total = 0;
        return;
    }

    if (req->cmd == FW_COMMIT) {
        if (req->total != rx_next || !rx_next) return;
        commit_crc     = req->crc;
        commit_pending = true;
        return;
    }

    if (req->cmd != FW_DATA || !req->len || req->len > FW_CHUNK || in_len < offsetof(fw_req_t, data) + req->len) return;
    if (req->crc != chunk_crc(req) || req->total > FW_STAGING) return;
    if (req->offset == 0 && rx_next == 0) { // not on a resend: the erase is slow
        rx_total      = req->total;
        erase_pending = true;
    }
    if (req->offset != rx_next || rx_next + req->len > req->total) return;

    memcpy(page + rx_next % FLASH_PAGE_SIZE, req->data, req->len);
    rx_next += req->len;
    rx_time = timer_read32();
    if (rx_next % FLASH_PAGE_SIZE == 0) page_pending = true;
}

static void fw_sync_handler(uint8_t in_len, const void *in_data, uint8_t out_len, void *out_data) {
    accept(in_data, in_len);
    fw_resp_t resp = {
        .magic = FW_MAGIC,
        .state = !ready ? FW_ST_NOT_READY : commit_pending ? FW_ST_COMMITTING : busy() ? FW_ST_BUSY : FW_ST_IDLE,
        .size  = image_size,
        .crc   = image_crc,
        .next  = rx_next,
    };
    memcpy(out_data, &resp, MIN(out_len, sizeof(resp)));
}

static void peripheral_task(void) {
    if (erase_pending) {
        flash_op(true, FW_STAGING, block_align(rx_total));
        erase_pending = false;
    }
    if (page_pending) {
        flash_op(false, FW_STAGING + rx_next - FLASH_PAGE_SIZE, FLASH_PAGE_SIZE);
        page_pending = false;
    }
    if (commit_pending) {
        uint32_t size = rx_next, tail = size % FLASH_PAGE_SIZE;
        if (tail) {
            memset(page + tail, 0xFF, FLASH_PAGE_SIZE - tail);
            flash_op(false, FW_STAGING + size - tail, FLASH_PAGE_SIZE);
        }
        if (crc32(0, (const void *)(XIP_BASE + FW_STAGING), size) == commit_crc) commit_image(size);
        rx_next        = 0; // didn't verify: the master sees next != size and starts over
        commit_pending = false;
    }
}

int8_t fw_sync_progress(void) {
    if (!rx_total || timer_elapsed32(rx_time) > 3000) return -1;
    return rx_next * 100 / rx_total;
}

// ---------------------------------------------------------------------------
// Master
// ---------------------------------------------------------------------------

static uint32_t wait_until;

static void retry(uint32_t ms) {
    wait_until = timer_read32() + ms;
}

static bool rpc(const fw_req_t *req, uint8_t len, fw_resp_t *resp) {
    return transaction_rpc_exec(FW_SYNC, len, req, sizeof(*resp), resp) && resp->magic == FW_MAGIC;
}

static void master_task(void) {
    static enum { M_CHECK, M_SEND, M_COMMIT, M_DONE } state;
    static uint32_t offset;
    static uint8_t  attempts, silent;

    // QMK pings the peripheral's split watchdog once, and again only after
    // 10 failed transactions in a row. A peripheral that reboots faster than
    // that would reset every SPLIT_WATCHDOG_TIMEOUT forever, so keep pinging.
    static uint32_t pinged;
    if (timer_elapsed32(pinged) > 1000) {
        pinged = timer_read32();
        split_watchdog_update(false);
    }

    if (state == M_DONE || !timer_expired32(timer_read32(), wait_until)) return;
    if (!is_transport_connected()) return retry(1000);

    fw_req_t  req = {0};
    fw_resp_t resp;
    switch (state) {
        case M_CHECK:
            req.cmd = FW_QUERY;
            if (!rpc(&req, offsetof(fw_req_t, data), &resp) || resp.state == FW_ST_NOT_READY) {
                // Firmware without FW_SYNC never answers with the magic.
                retry(1000);
                if (++silent > 10) state = M_DONE;
            } else if (resp.size == image_size && resp.crc == image_crc) {
                state = M_DONE;
            } else if (attempts++ >= FW_MAX_ATTEMPTS) {
                state = M_DONE; // keeps failing: leave it to a USB flash
            } else {
                offset = 0;
                state  = M_SEND;
            }
            return;

        case M_SEND:
            req.cmd    = FW_DATA;
            req.offset = offset;
            req.total  = image_size;
            req.len    = MIN(FW_CHUNK, image_size - offset);
            memcpy(req.data, (const uint8_t *)XIP_BASE + offset, req.len);
            req.crc = chunk_crc(&req);
            if (!rpc(&req, offsetof(fw_req_t, data) + req.len, &resp)) return retry(20); // peripheral has IRQs off
            if (resp.state == FW_ST_BUSY) retry(2);
            offset = resp.next;
            if (offset >= image_size) state = M_COMMIT;
            return;

        case M_COMMIT:
            req.cmd   = FW_COMMIT;
            req.total = image_size;
            req.crc   = image_crc;
            if (!rpc(&req, offsetof(fw_req_t, data), &resp)) return retry(20);
            if (resp.state == FW_ST_COMMITTING) {
                state  = M_CHECK; // re-check once it has rebooted
                silent = 0;
                retry(5000);
            } else if (resp.next != image_size) {
                state = M_CHECK; // staged image didn't verify, or it rebooted: counts as an attempt
            } else {
                retry(2); // last page still being written
            }
            return;

        case M_DONE:
            return;
    }
}

// ---------------------------------------------------------------------------

void fw_sync_init(void) {
    image_size = (uint32_t)__flash_binary_end - XIP_BASE;
    image_crc  = crc32(0, (const void *)XIP_BASE, image_size);
    ready      = image_size <= FW_STAGING;
    transaction_register_rpc(FW_SYNC, fw_sync_handler);
}

void fw_sync_task(void) {
    if (!ready) return;
    if (is_keyboard_master()) {
        master_task();
    } else {
        peripheral_task();
    }
}
