/* Name: mrswitcher.c
 * Project: MrSwitcher
 * Description: Portable core, built on hidapi (Windows, Linux, macOS).
 * Copyright (C) 2021-2026 Retronic Design
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * The Intel HEX parser and the HIDBoot upload protocol are derived from the
 * bootloadHID command line tool by Christian Starkjohann,
 * Copyright (C) OBJECTIVE DEVELOPMENT Software GmbH, distributed under the
 * GNU GPL version 2 or version 3 and used here under version 3.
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

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "hidapi.h"
#ifdef __APPLE__
#include "hidapi_darwin.h"
#endif

#include "mrswitcher.h"

/* ------------------------------------------------------------------------- */
/* Device identification                                                     */

#define BOOT_VID            0x16c0
#define BOOT_PID            0x05df
#define BOOT_VENDOR         "obdev.at"
#define BOOT_PRODUCT        "HIDBoot"
#define ADAPTER_VENDOR      "retronicdesign.com"

static const struct { unsigned short vid, pid; } known_ids[] = {
    { BOOT_VID, BOOT_PID },     /* HIDBoot bootloader */
    { 0x16c0,   0x27dc   },     /* joystick adapter */
    { 0x0810,   0xe501   },     /* joystick adapter (2) */
    { 0x16c0,   0x27da   },     /* mouse adapter */
};

#define SWITCH_COMMAND      0x5A    /* feature report that requests HIDBoot */
#ifndef BOOT_WAIT_TRIES                 /* overridable for the unit tests */
#define BOOT_WAIT_TRIES     50      /* x 100 ms */
#endif
#define BOOTLOADER_SIZE     2048    /* flash reserved for HIDBoot itself */

/* HIDBoot feature reports */
#define REPORT_INFO         1       /* get: page/flash size; set: leave boot loader */
#define REPORT_DATA         2       /* set: 128 bytes of flash data */
#define INFO_LEN            7       /* id + pageSize[2] + flashSize[4] */
#define DATA_CHUNK          128
#define DATA_LEN            (1 + 3 + DATA_CHUNK)   /* id + address[3] + data */

#define IMAGE_SIZE          (65536 + 256)

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */

static void set_err(char *err, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if(err == NULL || errlen == 0)
        return;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static void report_status(const msw_callbacks *cb, const char *msg)
{
    if(cb != NULL && cb->status != NULL)
        cb->status(cb->ctx, msg);
}

static void report_progress(const msw_callbacks *cb, int done, int total)
{
    if(cb != NULL && cb->progress != NULL)
        cb->progress(cb->ctx, done, total);
}

static void report_warning(const msw_callbacks *cb, const char *msg)
{
    if(cb != NULL && cb->warning != NULL)
        cb->warning(cb->ctx, msg);
}

/* Converts a hidapi wide string to UTF-8 ("" for NULL). */
static void wide_to_utf8(const wchar_t *in, char *out, size_t outlen)
{
    size_t  n = 0;

    if(outlen == 0)
        return;
    for(; in != NULL && *in != 0; in++){
        unsigned long   c = (unsigned long)*in;
        char            enc[4];
        size_t          len, i;

        if(c < 0x80){
            enc[0] = (char)c; len = 1;
        }else if(c < 0x800){
            enc[0] = (char)(0xc0 | (c >> 6));
            enc[1] = (char)(0x80 | (c & 0x3f)); len = 2;
        }else if(c < 0x10000){
            enc[0] = (char)(0xe0 | (c >> 12));
            enc[1] = (char)(0x80 | ((c >> 6) & 0x3f));
            enc[2] = (char)(0x80 | (c & 0x3f)); len = 3;
        }else{
            enc[0] = (char)(0xf0 | (c >> 18));
            enc[1] = (char)(0x80 | ((c >> 12) & 0x3f));
            enc[2] = (char)(0x80 | ((c >> 6) & 0x3f));
            enc[3] = (char)(0x80 | (c & 0x3f)); len = 4;
        }
        if(n + len >= outlen)
            break;
        for(i = 0; i < len; i++)
            out[n++] = enc[i];
    }
    out[n] = 0;
}

static const char *hid_err_text(hid_device *h, char *buf, size_t buflen)
{
    wide_to_utf8(hid_error(h), buf, buflen);
    return buf[0] != 0 ? buf : "unknown error";
}

static msw_kind classify(unsigned short vid, unsigned short pid,
                         const char *vendor, const char *product)
{
    if(vid == BOOT_VID && pid == BOOT_PID
       && strcmp(vendor, BOOT_VENDOR) == 0 && strcmp(product, BOOT_PRODUCT) == 0)
        return MSW_KIND_BOOTLOADER;
    if(strcmp(vendor, ADAPTER_VENDOR) == 0)
        return MSW_KIND_ADAPTER;
    return MSW_KIND_OTHER;
}

void msw_sleep_ms(int ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec ts;

    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

const char *msw_kind_name(msw_kind kind)
{
    switch(kind){
    case MSW_KIND_ADAPTER:      return "adapter";
    case MSW_KIND_BOOTLOADER:   return "HIDboot";
    default:                    return "unknown";
    }
}

/* ------------------------------------------------------------------------- */
/* Init / listing                                                            */

int msw_init(void)
{
    if(hid_init() != 0)
        return MSW_ERR_USB;
#ifdef __APPLE__
    /* Do not seize the device: adapters may be in use as mouse/joystick. */
    hid_darwin_set_open_exclusive(0);
#endif
    return MSW_OK;
}

void msw_exit(void)
{
    hid_exit();
}

int msw_list(msw_device *out, int max)
{
    size_t  i;
    int     count = 0;

    for(i = 0; i < sizeof(known_ids) / sizeof(known_ids[0]); i++){
        struct hid_device_info *list, *d;

        list = hid_enumerate(known_ids[i].vid, known_ids[i].pid);
        for(d = list; d != NULL; d = d->next){
            if(count < max && out != NULL){
                msw_device *m = &out[count];

                memset(m, 0, sizeof(*m));
                snprintf(m->path, sizeof(m->path), "%s", d->path);
                m->vid = d->vendor_id;
                m->pid = d->product_id;
                wide_to_utf8(d->manufacturer_string, m->vendor, sizeof(m->vendor));
                wide_to_utf8(d->product_string, m->product, sizeof(m->product));
                m->kind = classify(m->vid, m->pid, m->vendor, m->product);
            }
            count++;
        }
        hid_free_enumeration(list);
    }
    return count;
}

/* ------------------------------------------------------------------------- */
/* Intel HEX parser (derived from bootloadHID)                               */

static int parse_until_colon(FILE *fp)
{
    int c;

    do{
        c = getc(fp);
    }while(c != ':' && c != EOF);
    return c;
}

static int parse_hex(FILE *fp, int num_digits)
{
    char    temp[9];
    int     i, c;

    for(i = 0; i < num_digits; i++){
        c = getc(fp);
        if(c == EOF)
            return -1;
        temp[i] = (char)c;
    }
    temp[i] = 0;
    return (int)strtol(temp, NULL, 16);
}

static int parse_intel_hex(const char *hexfile, unsigned char *buffer,
                           int *start_addr, int *end_addr,
                           const msw_callbacks *cb, char *err, size_t errlen)
{
    FILE    *input;
    int     address, base, d, type, i, line_len, sum;
    char    msg[128];

    input = fopen(hexfile, "r");
    if(input == NULL){
        set_err(err, errlen, "Cannot open %s: %s", hexfile, strerror(errno));
        return MSW_ERR_FILE;
    }
    *start_addr = IMAGE_SIZE;
    *end_addr = 0;
    while(parse_until_colon(input) == ':'){
        sum = 0;
        sum += line_len = parse_hex(input, 2);
        base = address = parse_hex(input, 4);
        sum += address >> 8;
        sum += address;
        sum += type = parse_hex(input, 2);
        if(line_len < 0 || address < 0 || type < 0){
            fclose(input);
            set_err(err, errlen, "%s: truncated HEX record", hexfile);
            return MSW_ERR_FILE;
        }
        if(type == 1)       /* end of file record */
            break;
        if(type != 0)       /* ignore everything but data records */
            continue;
        if(address + line_len > IMAGE_SIZE){
            fclose(input);
            set_err(err, errlen, "%s: data at 0x%x is outside the 64 KB address range",
                    hexfile, address);
            return MSW_ERR_FILE;
        }
        for(i = 0; i < line_len; i++){
            d = parse_hex(input, 2);
            if(d < 0){
                fclose(input);
                set_err(err, errlen, "%s: truncated HEX record", hexfile);
                return MSW_ERR_FILE;
            }
            buffer[address++] = (unsigned char)d;
            sum += d;
        }
        sum += parse_hex(input, 2);
        if((sum & 0xff) != 0){
            snprintf(msg, sizeof(msg), "Checksum error between address 0x%x and 0x%x",
                     base, address);
            report_warning(cb, msg);
        }
        if(*start_addr > base)
            *start_addr = base;
        if(*end_addr < address)
            *end_addr = address;
    }
    fclose(input);
    if(*end_addr <= *start_addr){
        set_err(err, errlen, "%s contains no data", hexfile);
        return MSW_ERR_FILE;
    }
    return MSW_OK;
}

/* ------------------------------------------------------------------------- */
/* Switching                                                                 */

/* Opens the HIDBoot device, or returns NULL if it is not (yet) present. */
static hid_device *open_bootloader(char *path, size_t pathlen)
{
    struct hid_device_info *list, *d;
    hid_device             *h = NULL;
    char                    vendor[128], product[128];

    list = hid_enumerate(BOOT_VID, BOOT_PID);
    for(d = list; d != NULL && h == NULL; d = d->next){
        wide_to_utf8(d->manufacturer_string, vendor, sizeof(vendor));
        wide_to_utf8(d->product_string, product, sizeof(product));
        if(classify(d->vendor_id, d->product_id, vendor, product) == MSW_KIND_BOOTLOADER)
            h = hid_open_path(d->path);
        if(h != NULL && path != NULL){
            strncpy(path, d->path, pathlen - 1);
            path[pathlen - 1] = '\0';
        }
    }
    hid_free_enumeration(list);
    return h;
}

/* Asks a running adapter to restart in HIDBoot mode and waits for it. */
static int request_bootloader(const msw_device *dev, const msw_callbacks *cb,
                              char *err, size_t errlen)
{
    unsigned char   cmd[2] = { 0x00, SWITCH_COMMAND };  /* no report ID, data */
    hid_device     *h;
    int             i;

    report_status(cb, "Requesting HIDboot...");
    h = hid_open_path(dev->path);
    if(h == NULL){
        set_err(err, errlen, "Cannot open %s (%04x:%04x). %s", dev->product,
                dev->vid, dev->pid,
#ifdef __linux__
                "Check the udev rule / permissions for hidraw devices."
#else
                "Is it used by another program?"
#endif
                );
        return MSW_ERR_NOTFOUND;
    }
    /* The adapter restarts as soon as it gets the command, so the request
     * itself may report an error: ignore it and wait for HIDBoot instead. */
    hid_send_feature_report(h, cmd, sizeof(cmd));
    hid_close(h);

    for(i = 0; i < BOOT_WAIT_TRIES; i++){
        msw_sleep_ms(100);
        h = open_bootloader(NULL, 0);
        if(h != NULL){
            hid_close(h);
            return MSW_OK;
        }
    }
    set_err(err, errlen, "Adapter did not respond to HIDboot request.\n"
            "Please invoke manual request by holding button 1 while connecting "
            "the USB adapter.");
    return MSW_ERR_TIMEOUT;
}

static unsigned int get_le(const unsigned char *p, int num_bytes)
{
    unsigned int    value = 0;
    int             i;

    for(i = num_bytes - 1; i >= 0; i--)
        value = (value << 8) | p[i];
    return value;
}

static void set_le(unsigned char *p, unsigned int value, int num_bytes)
{
    int i;

    for(i = 0; i < num_bytes; i++){
        p[i] = (unsigned char)value;
        value >>= 8;
    }
}

#if defined(_WIN32) && !defined(MSW_FAKE_HID)
typedef BOOLEAN (__stdcall *set_feature_fn)(HANDLE, PVOID, ULONG);

/* Sends a feature report with exactly len bytes through HidD_SetFeature,
 * as Mr.Switcher 1.0 did. hidapi pads short reports to the device's longest
 * feature report (132 bytes for HIDBoot); the adapters do not react to the
 * padded "leave the boot loader" request the way they did with 1.0. */
static void send_feature_exact(const char *path, unsigned char *buf, int len)
{
    HMODULE         lib = LoadLibraryA("hid.dll");
    set_feature_fn  set_feature;
    HANDLE          dev;

    if(lib == NULL)
        return;
    set_feature = (set_feature_fn)(void (*)(void))GetProcAddress(lib, "HidD_SetFeature");
    dev = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      NULL, OPEN_EXISTING, 0, NULL);
    if(dev != INVALID_HANDLE_VALUE){
        if(set_feature != NULL)
            set_feature(dev, buf, (ULONG)len);
        CloseHandle(dev);
    }
    FreeLibrary(lib);
}
#endif

/* Uploads image[start..end) to HIDBoot and restarts the device
 * (derived from bootloadHID). */
static int upload(const unsigned char *image, int start, int end,
                  const msw_callbacks *cb, char *err, size_t errlen)
{
    unsigned char   buf[DATA_LEN];
    hid_device     *h;
    char            herr[256], path[512];
    int             len, mask, page_size, device_size, total, rc = MSW_OK;

    h = open_bootloader(path, sizeof(path));
    if(h == NULL){
        set_err(err, errlen, "HIDboot device not found.");
        return MSW_ERR_NOTFOUND;
    }

    memset(buf, 0, sizeof(buf));
    buf[0] = REPORT_INFO;
    len = hid_get_feature_report(h, buf, sizeof(buf));
    if(len < 0){
        set_err(err, errlen, "Error reading page size: %s", hid_err_text(h, herr, sizeof(herr)));
        rc = MSW_ERR_USB;
        goto done;
    }
    if(len < INFO_LEN){
        set_err(err, errlen, "Not enough bytes in device info report (%d instead of %d)",
                len, INFO_LEN);
        rc = MSW_ERR_USB;
        goto done;
    }
    page_size = (int)get_le(buf + 1, 2);
    device_size = (int)get_le(buf + 3, 4);
    if(end > device_size - BOOTLOADER_SIZE){
        set_err(err, errlen, "Data (%d bytes) exceeds remaining flash size (%d bytes)!",
                end, device_size - BOOTLOADER_SIZE);
        rc = MSW_ERR_TOOBIG;
        goto done;
    }
    mask = page_size < DATA_CHUNK ? DATA_CHUNK - 1 : page_size - 1;
    start &= ~mask;                     /* round down */
    end = (end + mask) & ~mask;         /* round up */
    if(end > IMAGE_SIZE){
        set_err(err, errlen, "Unsupported page size %d", page_size);
        rc = MSW_ERR_USB;
        goto done;
    }
    total = end - start;

    report_progress(cb, 0, total);
    while(start < end){
        buf[0] = REPORT_DATA;
        set_le(buf + 1, (unsigned int)start, 3);
        memcpy(buf + 4, image + start, DATA_CHUNK);
        if(hid_send_feature_report(h, buf, DATA_LEN) < 0){
            set_err(err, errlen, "Error uploading data block at 0x%x: %s", start,
                    hid_err_text(h, herr, sizeof(herr)));
            rc = MSW_ERR_USB;
            goto done;
        }
        start += DATA_CHUNK;
        report_progress(cb, total - (end - start), total);
    }

    /* Leave the boot loader, exactly as 1.0 did: report 1 with its 7 bytes
     * (the other 6 bytes are left over from the last data block). The device
     * may restart before answering, so errors are ignored here. */
    buf[0] = REPORT_INFO;
#if defined(_WIN32) && !defined(MSW_FAKE_HID)
    send_feature_exact(path, buf, INFO_LEN);
#else
    hid_send_feature_report(h, buf, INFO_LEN);
#endif

done:
    hid_close(h);
    return rc;
}

int msw_switch(const msw_device *dev, const char *hexfile,
               const msw_callbacks *cb, char *err, size_t errlen)
{
    unsigned char  *image;
    int             start, end, rc;

    if(dev->kind == MSW_KIND_OTHER){
        set_err(err, errlen, "%s (%04x:%04x, \"%s\") is not a Retronic Design adapter.",
                dev->product, dev->vid, dev->pid, dev->vendor);
        return MSW_ERR_UNSUPPORTED;
    }

    /* Load the file first, so a bad file never leaves the adapter in HIDBoot. */
    image = malloc(IMAGE_SIZE);
    if(image == NULL){
        set_err(err, errlen, "Out of memory");
        return MSW_ERR_FILE;
    }
    memset(image, 0xff, IMAGE_SIZE);
    rc = parse_intel_hex(hexfile, image, &start, &end, cb, err, errlen);

    if(rc == MSW_OK && dev->kind == MSW_KIND_ADAPTER)
        rc = request_bootloader(dev, cb, err, errlen);

    if(rc == MSW_OK){
        report_status(cb, "Switching...");
        rc = upload(image, start, end, cb, err, errlen);
    }
    free(image);
    return rc;
}
