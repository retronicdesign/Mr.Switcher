/* Name: test_mrswitcher.c
 * Project: MrSwitcher
 * Description: Unit tests for the portable core (src/mrswitcher.c).
 *              hidapi is replaced by a simulated adapter and HIDBoot
 *              bootloader, so no hardware is needed. Run with "make test".
 * Copyright (C) 2021-2026 Retronic Design
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

/* Use the simulated hidapi below on every platform, including Windows. */
#define MSW_FAKE_HID

/* Wait at most 12 x 100 ms for HIDBoot instead of 20 s (long enough for one
 * "Requesting HIDboot... 1 s" status). */
#define BOOT_WAIT_TRIES 12

/* Include the core itself, so its internal (static) functions can be tested. */
#include "mrswitcher.c"

/* ========================================================================= */
/* Minimal test framework                                                    */

static int  tests_run, tests_failed, checks_failed;

#define CHECK(cond) do{ \
    if(!(cond)){ \
        printf("    check failed (line %d): %s\n", __LINE__, #cond); \
        checks_failed++; \
    } \
}while(0)

#define RUN(test) do{ \
    int before = checks_failed; \
    test(); \
    tests_run++; \
    if(checks_failed != before) tests_failed++; \
    printf("  [%s] %s\n", checks_failed == before ? " ok " : "FAIL", #test); \
}while(0)

/* ========================================================================= */
/* Simulated hidapi: one adapter, one HIDBoot bootloader, other devices      */

#define MAX_FAKE    8
#define TEST_HEX    "mrswitcher_test.hex"

enum { ROLE_ADAPTER, ROLE_BOOT, ROLE_OTHER };

typedef struct {
    const char     *path;
    unsigned short  vid, pid;
    const wchar_t  *vendor, *product;
    int             role, present;
} fake_dev;

struct hid_device_ { int idx; };

static struct {
    fake_dev        dev[MAX_FAKE];
    int             ndev;
    /* behaviour */
    int             enter_boot;     /* adapter restarts as HIDBoot on 0x5A */
    int             fail_open;      /* hid_open_path always fails */
    int             page_size, flash_size, info_len;
    int             fail_block;     /* data block number that fails, -1 = none */
    /* what the core did */
    unsigned char   flash[IMAGE_SIZE];
    int             blocks, lowest, highest;
    int             switch_cmds, left_boot, open_handles;
} F;

static int fake_add(const char *path, unsigned short vid, unsigned short pid,
                    const wchar_t *vendor, const wchar_t *product, int role, int present)
{
    fake_dev *d = &F.dev[F.ndev];

    d->path = path; d->vid = vid; d->pid = pid;
    d->vendor = vendor; d->product = product;
    d->role = role; d->present = present;
    return F.ndev++;
}

static void fake_set_role_present(int role, int present)
{
    int i;

    for(i = 0; i < F.ndev; i++)
        if(F.dev[i].role == role)
            F.dev[i].present = present;
}

/* Standard setup: a joystick adapter in normal mode, HIDBoot not present. */
static void fake_reset(void)
{
    memset(&F, 0, sizeof(F));
    memset(F.flash, 0xee, sizeof(F.flash));     /* "never written" marker */
    F.enter_boot = 1;
    F.page_size = 128;
    F.flash_size = 32768;
    F.info_len = INFO_LEN;
    F.fail_block = -1;
    F.lowest = IMAGE_SIZE;
    fake_add("adapter", 0x16c0, 0x27dc, L"retronicdesign.com", L"Sega Genesis Joypad v3.2",
             ROLE_ADAPTER, 1);
    fake_add("boot", BOOT_VID, BOOT_PID, L"obdev.at", L"HIDBoot", ROLE_BOOT, 0);
}

int HID_API_EXPORT HID_API_CALL hid_init(void) { return 0; }
int HID_API_EXPORT HID_API_CALL hid_exit(void) { return 0; }

struct hid_device_info HID_API_EXPORT * HID_API_CALL hid_enumerate(unsigned short vendor_id,
                                                                    unsigned short product_id)
{
    struct hid_device_info *head = NULL, **tail = &head;
    int i;

    for(i = 0; i < F.ndev; i++){
        fake_dev *d = &F.dev[i];
        struct hid_device_info *info;

        if(!d->present || d->vid != vendor_id || d->pid != product_id)
            continue;
        info = calloc(1, sizeof(*info));
        info->path = (char *)d->path;
        info->vendor_id = d->vid;
        info->product_id = d->pid;
        info->manufacturer_string = (wchar_t *)d->vendor;
        info->product_string = (wchar_t *)d->product;
        *tail = info;
        tail = &info->next;
    }
    return head;
}

void HID_API_EXPORT HID_API_CALL hid_free_enumeration(struct hid_device_info *devs)
{
    while(devs != NULL){
        struct hid_device_info *next = devs->next;
        free(devs);
        devs = next;
    }
}

HID_API_EXPORT hid_device * HID_API_CALL hid_open_path(const char *path)
{
    int i;

    if(F.fail_open)
        return NULL;
    for(i = 0; i < F.ndev; i++){
        if(F.dev[i].present && strcmp(F.dev[i].path, path) == 0){
            hid_device *h = malloc(sizeof(*h));
            h->idx = i;
            F.open_handles++;
            return h;
        }
    }
    return NULL;
}

void HID_API_EXPORT HID_API_CALL hid_close(hid_device *dev)
{
    free(dev);
    F.open_handles--;
}

int HID_API_EXPORT HID_API_CALL hid_send_feature_report(hid_device *dev, const unsigned char *data,
                                                        size_t length)
{
    int role = F.dev[dev->idx].role;

    if(role == ROLE_ADAPTER && length >= 2 && data[0] == 0x00 && data[1] == SWITCH_COMMAND){
        F.switch_cmds++;
        if(F.enter_boot){                       /* adapter restarts as HIDBoot */
            fake_set_role_present(ROLE_ADAPTER, 0);
            fake_set_role_present(ROLE_BOOT, 1);
        }
        return (int)length;
    }
    if(role == ROLE_BOOT && data[0] == REPORT_DATA && length >= DATA_LEN){
        int addr = data[1] | (data[2] << 8) | (data[3] << 16);

        if(F.blocks == F.fail_block)
            return -1;
        memcpy(F.flash + addr, data + 4, DATA_CHUNK);
        if(addr < F.lowest)
            F.lowest = addr;
        if(addr > F.highest)
            F.highest = addr;
        F.blocks++;
        return (int)length;
    }
    if(role == ROLE_BOOT && data[0] == REPORT_INFO){   /* leave the boot loader */
        F.left_boot++;
        fake_set_role_present(ROLE_BOOT, 0);
        fake_set_role_present(ROLE_ADAPTER, 1);
        return (int)length;
    }
    return -1;
}

int HID_API_EXPORT HID_API_CALL hid_get_feature_report(hid_device *dev, unsigned char *data,
                                                       size_t length)
{
    if(F.dev[dev->idx].role != ROLE_BOOT || data[0] != REPORT_INFO || length < INFO_LEN)
        return -1;
    data[1] = (unsigned char)F.page_size;
    data[2] = (unsigned char)(F.page_size >> 8);
    data[3] = (unsigned char)F.flash_size;
    data[4] = (unsigned char)(F.flash_size >> 8);
    data[5] = (unsigned char)(F.flash_size >> 16);
    data[6] = (unsigned char)(F.flash_size >> 24);
    return F.info_len;
}

HID_API_EXPORT const wchar_t * HID_API_CALL hid_error(hid_device *dev)
{
    (void)dev;
    return L"simulated error";
}

#ifdef __APPLE__
void HID_API_EXPORT_CALL hid_darwin_set_open_exclusive(int open_exclusive)
{
    (void)open_exclusive;
}
#endif

/* ========================================================================= */
/* Helpers                                                                   */

/* Records what the core reports through its callbacks. */
typedef struct {
    char    status[8][64];
    int     nstatus;
    int     progress_calls, last_done, last_total, monotonic;
    int     warnings;
} recorder;

static void rec_status(void *ctx, const char *msg)
{
    recorder *r = ctx;

    if(r->nstatus < 8)
        snprintf(r->status[r->nstatus++], sizeof(r->status[0]), "%s", msg);
}

static void rec_progress(void *ctx, int done, int total)
{
    recorder *r = ctx;

    if(r->progress_calls > 0 && done < r->last_done)
        r->monotonic = 0;
    r->progress_calls++;
    r->last_done = done;
    r->last_total = total;
}

static void rec_warning(void *ctx, const char *msg)
{
    (void)msg;
    ((recorder *)ctx)->warnings++;
}

static msw_callbacks callbacks_for(recorder *r)
{
    msw_callbacks cb;

    memset(r, 0, sizeof(*r));
    r->monotonic = 1;
    cb.ctx = r;
    cb.status = rec_status;
    cb.progress = rec_progress;
    cb.warning = rec_warning;
    return cb;
}

static void write_text(const char *name, const char *text)
{
    FILE *f = fopen(name, "w");
    fputs(text, f);
    fclose(f);
}

/* Writes 'n' bytes at 'addr' as an Intel HEX file (16-byte records). */
static void write_hex(const char *name, int addr, const unsigned char *data, int n)
{
    FILE   *f = fopen(name, "w");
    int     i, j;

    for(i = 0; i < n; i += 16){
        int len = n - i < 16 ? n - i : 16;
        int a = addr + i;
        int sum = len + (a >> 8) + (a & 0xff);

        fprintf(f, ":%02X%04X00", len, a & 0xffff);
        for(j = 0; j < len; j++){
            fprintf(f, "%02X", data[i + j]);
            sum += data[i + j];
        }
        fprintf(f, "%02X\n", (-sum) & 0xff);
    }
    fprintf(f, ":00000001FF\n");
    fclose(f);
}

/* Parses 'text' with the core's HEX parser. */
static int parse_text(const char *text, unsigned char *img, int *start, int *end,
                      recorder *r, char *err, size_t errlen)
{
    msw_callbacks cb = callbacks_for(r);
    int rc;

    write_text(TEST_HEX, text);
    memset(img, 0xff, IMAGE_SIZE);
    err[0] = 0;
    rc = parse_intel_hex(TEST_HEX, img, start, end, &cb, err, errlen);
    remove(TEST_HEX);
    return rc;
}

/* Returns the first listed device of the given kind (asserts it exists). */
static msw_device find_device(msw_kind kind)
{
    msw_device  devs[8], none;
    int         n = msw_list(devs, 8), i;

    for(i = 0; i < n && i < 8; i++)
        if(devs[i].kind == kind)
            return devs[i];
    memset(&none, 0, sizeof(none));
    none.kind = MSW_KIND_OTHER;
    return none;
}

static unsigned char pattern[300];

static void make_pattern(void)
{
    int i;

    for(i = 0; i < (int)sizeof(pattern); i++)
        pattern[i] = (unsigned char)(i * 7 + 1);
}

/* ========================================================================= */
/* Tests: helpers                                                            */

static void test_wide_to_utf8(void)
{
    char out[16];

    wide_to_utf8(L"HIDBoot", out, sizeof(out));
    CHECK(strcmp(out, "HIDBoot") == 0);
    wide_to_utf8(L"été", out, sizeof(out));           /* "été" */
    CHECK(strcmp(out, "\xc3\xa9t\xc3\xa9") == 0);
    wide_to_utf8(L"€", out, sizeof(out));                  /* euro sign, 3 bytes */
    CHECK(strcmp(out, "\xe2\x82\xac") == 0);
    wide_to_utf8(NULL, out, sizeof(out));
    CHECK(out[0] == 0);
    wide_to_utf8(L"abcdef", out, 4);                            /* truncated */
    CHECK(strcmp(out, "abc") == 0);
    wide_to_utf8(L"aé", out, 3);                           /* never splits a character */
    CHECK(strcmp(out, "a") == 0);
}

static void test_classify(void)
{
    CHECK(classify(0x16c0, 0x05df, "obdev.at", "HIDBoot") == MSW_KIND_BOOTLOADER);
    CHECK(classify(0x16c0, 0x27dc, "retronicdesign.com", "Joypad") == MSW_KIND_ADAPTER);
    CHECK(classify(0x0810, 0xe501, "retronicdesign.com", "Joypad") == MSW_KIND_ADAPTER);
    CHECK(classify(0x16c0, 0x27da, "retronicdesign.com", "Mouse") == MSW_KIND_ADAPTER);
    CHECK(classify(0x16c0, 0x05df, "someone.else", "HIDBoot") == MSW_KIND_OTHER);
    CHECK(classify(0x16c0, 0x05df, "obdev.at", "Other") == MSW_KIND_OTHER);
    CHECK(classify(0x16c0, 0x27dc, "", "") == MSW_KIND_OTHER);
    CHECK(strcmp(msw_kind_name(MSW_KIND_ADAPTER), "adapter") == 0);
    CHECK(strcmp(msw_kind_name(MSW_KIND_BOOTLOADER), "HIDboot") == 0);
    CHECK(strcmp(msw_kind_name(MSW_KIND_OTHER), "unknown") == 0);
}

static void test_little_endian(void)
{
    unsigned char b[4] = { 0, 0, 0, 0x99 };
    unsigned char page[2] = { 0x80, 0x00 };

    set_le(b, 0x123456, 3);
    CHECK(b[0] == 0x56 && b[1] == 0x34 && b[2] == 0x12 && b[3] == 0x99);
    CHECK(get_le(b, 3) == 0x123456);
    CHECK(get_le(page, 2) == 128);
}

/* ========================================================================= */
/* Tests: Intel HEX parser                                                   */

static unsigned char img[IMAGE_SIZE];

static void test_hex_valid(void)
{
    recorder r; char err[256]; int start, end;
    int rc = parse_text(":10010000214601360121470136007EFE09D2190140\n"
                        ":100110002146017E17C20001FF5F16002148011928\n"
                        ":00000001FF\n", img, &start, &end, &r, err, sizeof(err));

    CHECK(rc == MSW_OK);
    CHECK(start == 0x100 && end == 0x120);
    CHECK(img[0x100] == 0x21 && img[0x11f] == 0x19);
    CHECK(img[0x0ff] == 0xff && img[0x120] == 0xff);           /* untouched */
    CHECK(r.warnings == 0);
}

static void test_hex_checksum_warning(void)
{
    recorder r; char err[256]; int start, end;
    int rc = parse_text(":0400000001020304F3\n:00000001FF\n",  /* checksum should be F2 */
                        img, &start, &end, &r, err, sizeof(err));

    CHECK(rc == MSW_OK);                                        /* warning only, as in 1.0 */
    CHECK(r.warnings == 1);
    CHECK(img[0] == 1 && img[3] == 4);
}

static void test_hex_ignores_other_records(void)
{
    recorder r; char err[256]; int start, end;
    int rc = parse_text(":020000021000EC\n"                    /* extended segment address */
                        ":0400000001020304F2\n"
                        ":00000001FF\n"
                        ":0400100005060708D2\n",               /* after end of file */
                        img, &start, &end, &r, err, sizeof(err));

    CHECK(rc == MSW_OK);
    CHECK(start == 0 && end == 4);
    CHECK(img[0x10] == 0xff);
}

static void test_hex_crlf_and_high_address(void)
{
    recorder r; char err[256]; int start, end;
    int rc = parse_text(":04FFFF0001020304F4\r\n:00000001FF\r\n",
                        img, &start, &end, &r, err, sizeof(err));

    CHECK(rc == MSW_OK);
    CHECK(start == 0xffff && end == 0x10003);                  /* stays inside the buffer */
    CHECK(r.warnings == 0);
}

static void test_hex_truncated(void)
{
    recorder r; char err[256]; int start, end;

    CHECK(parse_text(":0400000001", img, &start, &end, &r, err, sizeof(err)) == MSW_ERR_FILE);
    CHECK(strstr(err, "truncated") != NULL);
    CHECK(parse_text(":04", img, &start, &end, &r, err, sizeof(err)) == MSW_ERR_FILE);
}

static void test_hex_empty(void)
{
    recorder r; char err[256]; int start, end;

    CHECK(parse_text(":00000001FF\n", img, &start, &end, &r, err, sizeof(err)) == MSW_ERR_FILE);
    CHECK(strstr(err, "no data") != NULL);
    CHECK(parse_text("", img, &start, &end, &r, err, sizeof(err)) == MSW_ERR_FILE);
}

static void test_hex_missing_file(void)
{
    msw_callbacks cb; recorder r; char err[256]; int start, end;

    cb = callbacks_for(&r);
    remove(TEST_HEX);
    CHECK(parse_intel_hex(TEST_HEX, img, &start, &end, &cb, err, sizeof(err)) == MSW_ERR_FILE);
    CHECK(strstr(err, "Cannot open") != NULL);
}

/* ========================================================================= */
/* Tests: device listing                                                     */

static void test_list(void)
{
    msw_device devs[8];
    int n;

    fake_reset();
    fake_add("other", 0x16c0, 0x27da, L"acme.example", L"Mouse", ROLE_OTHER, 1);
    fake_add("keyboard", 0x046d, 0xc31c, L"Logitech", L"Keyboard", ROLE_OTHER, 1);

    n = msw_list(devs, 8);
    CHECK(n == 2);                                  /* the keyboard is not listed */
    CHECK(strcmp(devs[0].product, "Sega Genesis Joypad v3.2") == 0);
    CHECK(strcmp(devs[0].vendor, "retronicdesign.com") == 0);
    CHECK(devs[0].vid == 0x16c0 && devs[0].pid == 0x27dc);
    CHECK(devs[0].kind == MSW_KIND_ADAPTER);
    CHECK(strcmp(devs[0].path, "adapter") == 0);
    CHECK(devs[1].kind == MSW_KIND_OTHER);

    CHECK(msw_list(devs, 1) == 2);                  /* returns the total, fills 1 */
    CHECK(msw_list(NULL, 0) == 2);

    fake_set_role_present(ROLE_ADAPTER, 0);
    fake_set_role_present(ROLE_BOOT, 1);
    n = msw_list(devs, 8);
    CHECK(n == 2 && devs[0].kind == MSW_KIND_BOOTLOADER);
}

/* ========================================================================= */
/* Tests: switching and flashing                                             */

static void test_switch_adapter(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev; int i, ok = 1;

    fake_reset();
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_OK);
    CHECK(F.switch_cmds == 1);                      /* 00 5A sent to the adapter */
    CHECK(F.blocks == 3);                           /* 300 bytes -> 3 x 128 */
    CHECK(F.lowest == 0 && F.highest == 256);
    CHECK(memcmp(F.flash, pattern, sizeof(pattern)) == 0);
    for(i = (int)sizeof(pattern); i < 384; i++)
        ok &= F.flash[i] == 0xff;                   /* padding is erased flash */
    CHECK(ok);
    CHECK(F.flash[384] == 0xee);                    /* nothing written past the end */
    CHECK(F.left_boot == 1);                        /* adapter restarted */
    CHECK(F.open_handles == 0);                     /* no handle left open */
    CHECK(r.nstatus == 2);
    CHECK(strcmp(r.status[0], "Requesting HIDboot...") == 0);
    CHECK(strcmp(r.status[1], "Switching...") == 0);
    CHECK(r.last_total == 384 && r.last_done == 384 && r.monotonic);
    CHECK(r.progress_calls == 4);                   /* 0, then one per block */
    remove(TEST_HEX);
}

static void test_switch_bootloader(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    fake_set_role_present(ROLE_ADAPTER, 0);
    fake_set_role_present(ROLE_BOOT, 1);
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_BOOTLOADER);

    CHECK(dev.kind == MSW_KIND_BOOTLOADER);
    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_OK);
    CHECK(F.switch_cmds == 0);                      /* already in HIDBoot */
    CHECK(F.blocks == 3 && F.left_boot == 1);
    CHECK(r.nstatus == 1 && strcmp(r.status[0], "Switching...") == 0);
    remove(TEST_HEX);
}

static void test_switch_page_rounding(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    F.page_size = 256;
    make_pattern();
    write_hex(TEST_HEX, 0x150, pattern, 16);        /* 0x150..0x160 */
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_OK);
    CHECK(F.lowest == 0x100 && F.highest == 0x180); /* rounded to the 256-byte page */
    CHECK(F.blocks == 2);
    CHECK(memcmp(F.flash + 0x150, pattern, 16) == 0);
    CHECK(F.flash[0x100] == 0xff && F.flash[0x1ff] == 0xff);
    remove(TEST_HEX);
}

static void test_switch_unsupported_device(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    fake_add("other", 0x16c0, 0x27da, L"acme.example", L"Mouse", ROLE_OTHER, 1);
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_OTHER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_UNSUPPORTED);
    CHECK(strstr(err, "not a Retronic Design adapter") != NULL);
    CHECK(F.switch_cmds == 0 && F.blocks == 0);
    remove(TEST_HEX);
}

/* Regression: 1.0 entered HIDBoot before reading the file. */
static void test_switch_bad_file_keeps_adapter_running(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    write_text(TEST_HEX, ":00000001FF\n");          /* no data */
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_FILE);
    CHECK(F.switch_cmds == 0);                      /* adapter never left normal mode */
    CHECK(F.blocks == 0 && r.nstatus == 0);
    remove(TEST_HEX);
}

static void test_switch_timeout(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    F.enter_boot = 0;                               /* adapter ignores the request */
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_TIMEOUT);
    CHECK(strstr(err, "did not respond") != NULL);
    CHECK(r.nstatus == 2 && strcmp(r.status[1], "Requesting HIDboot... 1 s") == 0);
    CHECK(F.switch_cmds == 1 && F.blocks == 0);
    CHECK(F.open_handles == 0);
    remove(TEST_HEX);
}

static void test_switch_open_failure(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);
    F.fail_open = 1;

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_NOTFOUND);
    CHECK(strstr(err, "Cannot open") != NULL);
    CHECK(F.switch_cmds == 0);
    remove(TEST_HEX);
}

static void test_switch_firmware_too_big(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    F.flash_size = BOOTLOADER_SIZE + 256;           /* only 256 bytes available */
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_TOOBIG);
    CHECK(strstr(err, "exceeds") != NULL);
    CHECK(F.blocks == 0);                           /* nothing flashed */
    CHECK(F.open_handles == 0);
    remove(TEST_HEX);
}

static void test_switch_upload_error(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    F.fail_block = 1;                               /* second block fails */
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_USB);
    CHECK(strstr(err, "0x80") != NULL);             /* address of the failed block */
    CHECK(strstr(err, "simulated error") != NULL);  /* hidapi's message */
    CHECK(F.blocks == 1 && F.left_boot == 0);
    CHECK(F.open_handles == 0);
    remove(TEST_HEX);
}

static void test_switch_short_info_report(void)
{
    recorder r; msw_callbacks cb = callbacks_for(&r); char err[256];
    msw_device dev;

    fake_reset();
    F.info_len = 3;
    make_pattern();
    write_hex(TEST_HEX, 0, pattern, sizeof(pattern));
    dev = find_device(MSW_KIND_ADAPTER);

    CHECK(msw_switch(&dev, TEST_HEX, &cb, err, sizeof(err)) == MSW_ERR_USB);
    CHECK(strstr(err, "Not enough bytes") != NULL);
    CHECK(F.blocks == 0);
    remove(TEST_HEX);
}

/* ========================================================================= */

int main(void)
{
    printf("Mr.Switcher %s unit tests\n", MSW_VERSION);
    msw_init();

    printf("Helpers\n");
    RUN(test_wide_to_utf8);
    RUN(test_classify);
    RUN(test_little_endian);

    printf("Intel HEX parser\n");
    RUN(test_hex_valid);
    RUN(test_hex_checksum_warning);
    RUN(test_hex_ignores_other_records);
    RUN(test_hex_crlf_and_high_address);
    RUN(test_hex_truncated);
    RUN(test_hex_empty);
    RUN(test_hex_missing_file);

    printf("Device listing\n");
    RUN(test_list);

    printf("Switching and flashing\n");
    RUN(test_switch_adapter);
    RUN(test_switch_bootloader);
    RUN(test_switch_page_rounding);
    RUN(test_switch_unsupported_device);
    RUN(test_switch_bad_file_keeps_adapter_running);
    RUN(test_switch_timeout);
    RUN(test_switch_open_failure);
    RUN(test_switch_firmware_too_big);
    RUN(test_switch_upload_error);
    RUN(test_switch_short_info_report);

    msw_exit();
    printf("%d tests, %d failed\n", tests_run, tests_failed);
    return tests_failed == 0 ? 0 : 1;
}
