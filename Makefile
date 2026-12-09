# Name: Makefile
# Project: MrSwitcher
# Author Francis Gradel, B.Eng. (Retronic Design)
# Modified Date: 2021-01-04
# Tabsize: 4
# Copyright (C) 2021-2022 Retronic Design
# SPDX-License-Identifier: GPL-3.0-only
# Licensed under the GNU General Public License version 3. See LICENSE.txt.
#
# Builds, in bin/:
#   Windows (MinGW-w64, mingw32-make): MrSwitcher.exe (GUI), mrswitcher-cli.exe
#   Linux (gcc, make, libudev-dev):    mrswitcher-cli
#   macOS (Xcode command line tools):  mrswitcher-cli

SRCDIR=		src
RESDIR=		res
HIDAPI=		third_party/hidapi

ifeq ($(OS),Windows_NT)
PLATFORM:=	windows
else
PLATFORM:=	$(if $(filter Darwin,$(shell uname -s)),macos,linux)
endif

ifeq ($(PLATFORM),windows)
SHELL:=		cmd.exe
RM:=		del /Q /F
fixpath=	$(subst /,\,$1)
CC=			gcc
EXE=		.exe
HIDAPI_DIR=	$(HIDAPI)/windows
LIBS=
GUI=		bin/MrSwitcher.exe
else
RM:=		rm -f
fixpath=	$1
EXE=
GUI=
ifeq ($(PLATFORM),macos)
HIDAPI_DIR=	$(HIDAPI)/mac
LIBS=		-framework IOKit -framework CoreFoundation -framework AppKit
else
HIDAPI_DIR=	$(HIDAPI)/linux
LIBS=		-ludev
endif
endif

CFLAGS=		-O2 -Wall -Wextra -I$(SRCDIR) -I$(HIDAPI)/hidapi -I$(HIDAPI_DIR)
HIDAPI_CFLAGS=	-O2 -I$(HIDAPI)/hidapi -I$(HIDAPI_DIR)

CORE_OBJ=	$(SRCDIR)/mrswitcher.o $(HIDAPI_DIR)/hid.o
CLI=		bin/mrswitcher-cli$(EXE)
CLI_OBJ=	$(SRCDIR)/cli.o
GUI_OBJ=	$(SRCDIR)/main.o
RES=		$(RESDIR)/MrSwitcher.rc
RESO=		$(RES).res.o

.PHONY: all cli gui strip clean

all: $(CLI) $(GUI)

cli: $(CLI)

gui: $(GUI)

$(CLI): $(CLI_OBJ) $(CORE_OBJ)
	$(CC) -o $@ $^ $(LIBS)

$(GUI): $(GUI_OBJ) $(CORE_OBJ) $(RESO)
	$(CC) -mwindows -o $@ $^ $(LIBS) -lcomdlg32

$(SRCDIR)/%.o: $(SRCDIR)/%.c $(SRCDIR)/mrswitcher.h
	$(CC) $(CFLAGS) -I$(RESDIR) -c $< -o $@

$(HIDAPI_DIR)/hid.o: $(HIDAPI_DIR)/hid.c $(HIDAPI)/hidapi/hidapi.h
	$(CC) $(HIDAPI_CFLAGS) -c $< -o $@

$(RESO): $(RES) $(RESDIR)/resource.h
	windres --include-dir $(RESDIR) -o $@ -i $<

strip: all
	strip $(CLI) $(GUI)

clean:
	-$(RM) $(call fixpath,$(CLI_OBJ) $(GUI_OBJ) $(CORE_OBJ) $(CLI) $(GUI) $(if $(GUI),$(RESO)))
