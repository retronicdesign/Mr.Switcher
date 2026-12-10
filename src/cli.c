/* Name: cli.c
 * Project: MrSwitcher
 * Description: Command line interface (Windows, Linux, macOS).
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mrswitcher.h"

#define MAX_DEVICES 32

static void usage(FILE *out)
{
    fprintf(out,
        "Usage:\n"
        "  mrswitcher-cli list                       List connected adapters\n"
        "  mrswitcher-cli switch FILE.hex [-d N]     Flash FILE.hex to adapter N\n"
        "                                            (N from 'list'; optional if only\n"
        "                                            one adapter is connected)\n"
        "  mrswitcher-cli version                    Show version and license\n"
        "\n"
        "If an adapter is not listed or not responding, disconnect it and reconnect\n"
        "it while holding button 1: it will then be shown as \"HIDboot\".\n");
}

static void print_version(void)
{
    printf("Mr.Switcher %s (%s) - %s\n"
           "This program comes with ABSOLUTELY NO WARRANTY.\n"
           "It is free software, licensed under the GNU GPL v3.\n",
           MSW_VERSION, MSW_RELEASE_DATE, MSW_COPYRIGHT);
}

static void on_status(void *ctx, const char *message)
{
    (void)ctx;
    printf("%s\n", message);
    fflush(stdout);
}

static void on_progress(void *ctx, int done, int total)
{
    (void)ctx;
    printf("\r  %3d%%  %d / %d bytes", total > 0 ? done * 100 / total : 100, done, total);
    if(done >= total)
        printf("\n");
    fflush(stdout);
}

static void on_warning(void *ctx, const char *message)
{
    (void)ctx;
    fprintf(stderr, "Warning: %s\n", message);
}

static int cmd_list(void)
{
    msw_device  devs[MAX_DEVICES];
    int         n, i;

    n = msw_list(devs, MAX_DEVICES);
    if(n < 0){
        fprintf(stderr, "Error: cannot enumerate HID devices\n");
        return 1;
    }
    if(n == 0){
        printf("No adapter found.\n");
        return 0;
    }
    if(n > MAX_DEVICES)
        n = MAX_DEVICES;
    printf("  #  VID:PID    Mode     Product (Manufacturer)\n");
    for(i = 0; i < n; i++)
        printf("%3d  %04x:%04x  %-7s  %s (%s)\n", i + 1, devs[i].vid, devs[i].pid,
               msw_kind_name(devs[i].kind), devs[i].product, devs[i].vendor);
    return 0;
}

static int cmd_switch(const char *hexfile, int index)
{
    msw_device      devs[MAX_DEVICES];
    msw_callbacks   cb = { NULL, on_status, on_progress, on_warning };
    char            err[512];
    int             n, i, rc, candidates = 0;

    n = msw_list(devs, MAX_DEVICES);
    if(n > MAX_DEVICES)
        n = MAX_DEVICES;
    if(n <= 0){
        fprintf(stderr, "Error: no adapter found.\n");
        return 1;
    }
    if(index == 0){
        /* No -d: only allowed when there is a single switchable device. */
        for(i = 0; i < n; i++){
            if(devs[i].kind != MSW_KIND_OTHER){
                candidates++;
                index = i + 1;
            }
        }
        if(candidates != 1){
            fprintf(stderr, "Error: %s; choose one with -d N:\n\n",
                    candidates == 0 ? "no Retronic Design adapter found"
                                    : "several adapters found");
            cmd_list();
            return 1;
        }
    }
    if(index < 1 || index > n){
        fprintf(stderr, "Error: no device #%d (see 'mrswitcher-cli list').\n", index);
        return 1;
    }

    printf("Device:   %s (%04x:%04x, %s)\nFirmware: %s\n", devs[index - 1].product,
           devs[index - 1].vid, devs[index - 1].pid,
           msw_kind_name(devs[index - 1].kind), hexfile);
    rc = msw_switch(&devs[index - 1], hexfile, &cb, err, sizeof(err));
    if(rc != MSW_OK){
        fprintf(stderr, "Error: %s\n", err);
        return 1;
    }
    printf("Done!\n");
    return 0;
}

int main(int argc, char **argv)
{
    int rc;

    if(argc < 2 || strcmp(argv[1], "help") == 0 || strcmp(argv[1], "-h") == 0
       || strcmp(argv[1], "--help") == 0){
        usage(argc < 2 ? stderr : stdout);
        return argc < 2 ? 2 : 0;
    }
    if(strcmp(argv[1], "version") == 0 || strcmp(argv[1], "--version") == 0){
        print_version();
        return 0;
    }

    if(msw_init() != MSW_OK){
        fprintf(stderr, "Error: cannot initialize the HID library.\n");
        return 1;
    }
    if(strcmp(argv[1], "list") == 0 && argc == 2){
        rc = cmd_list();
    }else if(strcmp(argv[1], "switch") == 0 && (argc == 3 || argc == 5)){
        int index = 0;

        if(argc == 5){
            char *end;

            if(strcmp(argv[3], "-d") != 0
               || (index = (int)strtol(argv[4], &end, 10), *end != 0) || index < 1){
                usage(stderr);
                msw_exit();
                return 2;
            }
        }
        rc = cmd_switch(argv[2], index);
    }else{
        usage(stderr);
        rc = 2;
    }
    msw_exit();
    return rc;
}
