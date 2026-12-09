# Name: Makefile
# Project: MrSwitcher
# Author Francis Gradel, B.Eng. (Retronic Design)
# Modified Date: 2021-01-04
# Tabsize: 4
# Copyright (C) 2021-2022 Retronic Design
# SPDX-License-Identifier: GPL-3.0-only
# Licensed under the GNU General Public License version 3. See LICENSE.txt.
# Modern MinGW-w64 has the HID headers in include/ instead of include/ddk/;
# src/compat forwards the old <ddk/...> paths used by the usbcalls library.
USBFLAGS=   -Isrc/compat
USBLIBS=    -lhid -lsetupapi
EXE_SUFFIX= .exe

ifeq ($(OS),Windows_NT)
SHELL:=		cmd.exe
RM:=		del /Q /F
fixpath=	$(subst /,\,$1)
else
RM:=		rm -f
fixpath=	$1
endif

CC=				gcc
CXX=			g++
CFLAGS=			-O2 -Wall $(USBFLAGS) -I$(RESDIR) -mwindows -lcomdlg32
LIBS=			$(USBLIBS)
ARCH_COMPILE=	
ARCH_LINK=		

SRCDIR=		src
RESDIR=		res
OBJ=		$(SRCDIR)/main.o $(SRCDIR)/usbcalls.o
RES=		$(RESDIR)/MrSwitcher.rc
RESO=		$(RES).res.o
PROGRAM=	bin/MrSwitcher$(EXE_SUFFIX)

all: $(PROGRAM)

$(PROGRAM): $(OBJ) $(RESO)
	$(CC) $(ARCH_LINK) $(CFLAGS) -o $(PROGRAM) $(OBJ) $(LIBS) $(RESO)


strip: $(PROGRAM)
	strip $(PROGRAM)

clean:
	-$(RM) $(call fixpath,$(OBJ) $(PROGRAM) $(RESO))

.c.o:
	$(CC) $(ARCH_COMPILE) $(CFLAGS) -c $*.c -o $*.o

$(RESO):
	windres --include-dir $(RESDIR) -o $(RESO) -i $(RES)
