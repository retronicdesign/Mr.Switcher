/* Name: mrswitcher.h
 * Project: MrSwitcher
 * Description: Portable core: find adapters, load Intel HEX files, switch
 *              adapters to HIDBoot and flash them. No user interface code.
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

#ifndef MRSWITCHER_H
#define MRSWITCHER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "version.h"   /* MSW_VERSION, MSW_RELEASE_DATE, MSW_COPYRIGHT */

#define MSW_OK              0
#define MSW_ERR_USB         1   /* HID library or communication error */
#define MSW_ERR_NOTFOUND    2   /* device not found */
#define MSW_ERR_FILE        3   /* cannot read / parse the HEX file */
#define MSW_ERR_TOOBIG      4   /* firmware does not fit in the device */
#define MSW_ERR_TIMEOUT     5   /* adapter did not enter HIDBoot mode */
#define MSW_ERR_UNSUPPORTED 6   /* selected device cannot be switched */

typedef enum {
    MSW_KIND_ADAPTER,       /* Retronic Design adapter in normal mode */
    MSW_KIND_BOOTLOADER,    /* adapter already in HIDBoot mode */
    MSW_KIND_OTHER          /* matching VID/PID, unknown manufacturer */
} msw_kind;

typedef struct {
    char            path[512];      /* HID path, passed back to the core */
    unsigned short  vid, pid;
    char            vendor[128];    /* manufacturer string, UTF-8 */
    char            product[128];   /* product string, UTF-8 */
    msw_kind        kind;
} msw_device;

/* Optional callbacks for progress reporting. Any member may be NULL. */
typedef struct {
    void   *ctx;
    void  (*status)(void *ctx, const char *message);          /* e.g. "Switching..." */
    void  (*progress)(void *ctx, int done, int total);        /* bytes flashed */
    void  (*warning)(void *ctx, const char *message);         /* non-fatal problem */
} msw_callbacks;

/* Call once before and after using the functions below. */
int  msw_init(void);
void msw_exit(void);

/* Lists supported adapters and HIDBoot devices into 'out' (at most 'max').
 * Returns the number of devices found (which may exceed 'max'), or -1. */
int  msw_list(msw_device *out, int max);

/* Switches 'dev' to the firmware in 'hexfile': loads and checks the file,
 * puts an adapter into HIDBoot mode if needed, flashes it and restarts it.
 * On error, returns an MSW_ERR_* code and writes a message into 'err'. */
int  msw_switch(const msw_device *dev, const char *hexfile,
                const msw_callbacks *cb, char *err, size_t errlen);

const char *msw_kind_name(msw_kind kind);
void msw_sleep_ms(int ms);

#ifdef __cplusplus
}
#endif

#endif /* MRSWITCHER_H */
