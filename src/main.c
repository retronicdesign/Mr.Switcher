/* Name: main.c
 * Project: MrSwitcher
 * Description: Windows user interface (Win32 dialog), built on the portable
 *              core in mrswitcher.c.
 * Author: Francis Gradel, B.Eng. (Retronic Design)
 * Modified Date: 2022-01-01
 * Tabsize: 4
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
#include <windows.h>
#include <commctrl.h>
#include "resource.h"
#include "mrswitcher.h"

#define MAX_DEVICES 32

static OPENFILENAME ofn;                    // common dialog box structure
static TCHAR        szFile[260] = { 0 };    // selected HEX file
static msw_device   devices[MAX_DEVICES];   // devices shown in the USBDEVICE list
static int          nbDevices = 0;

static int CustomMessageBox(HWND hWnd, LPCTSTR lpText, LPCTSTR lpCaption,
                            UINT uType, UINT uIconResID)
{
    MSGBOXPARAMS mbp;
    mbp.cbSize = sizeof(MSGBOXPARAMS);
    mbp.hwndOwner = hWnd;
    mbp.hInstance = GetModuleHandle(NULL);
    mbp.lpszText = lpText;
    mbp.lpszCaption = lpCaption;
    mbp.dwStyle = uType | MB_USERICON;
    mbp.dwLanguageId = MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT);
    mbp.lpfnMsgBoxCallback = NULL;
    mbp.dwContextHelpId = 0;
    mbp.lpszIcon = MAKEINTRESOURCE(uIconResID);

    return MessageBoxIndirect(&mbp);
}

/* ------------------------------------------------------------------------- */
/* Callbacks from the core                                                   */

static void OnStatus(void *ctx, const char *message)
{
    HWND hwndDlg = (HWND)ctx;
    SetDlgItemText(hwndDlg, TXTPROGRESSION, message);
    UpdateWindow(GetDlgItem(hwndDlg, TXTPROGRESSION));
}

static void OnProgress(void *ctx, int done, int total)
{
    HWND hProgress = GetDlgItem((HWND)ctx, PROGRESSION);
    SendMessage(hProgress, PBM_SETRANGE32, 0, total);
    SendMessage(hProgress, PBM_SETPOS, (WPARAM)done, 0);
    UpdateWindow(hProgress);
}

static void OnWarning(void *ctx, const char *message)
{
    MessageBox((HWND)ctx, message, "Warning", MB_ICONEXCLAMATION);
}

/* ------------------------------------------------------------------------- */

/* After a switch, the list is scanned again every RESCAN_INTERVAL ms, at most
 * RESCAN_TRIES times, until the adapter is back. */
#define RESCAN_TIMER    1
#define RESCAN_INTERVAL 500
#define RESCAN_TRIES    30

static int rescanExpected = 0;      /* devices expected after a switch */
static int rescanBootMax = 0;       /* HIDBoot devices allowed after it */
static int rescanTriesLeft = 0;

static void ScanUSB(HWND hwndDlg)
{
    HWND hList = GetDlgItem(hwndDlg, USBDEVICE);
    int  i;

    //Vider la liste
    SendMessage(hList, LB_RESETCONTENT, 0, 0);
    nbDevices = msw_list(devices, MAX_DEVICES);
    if(nbDevices < 0)
        nbDevices = 0;
    if(nbDevices > MAX_DEVICES)
        nbDevices = MAX_DEVICES;
    for(i = 0; i < nbDevices; i++)
        SendMessage(hList, LB_ADDSTRING, 0, (LPARAM)devices[i].product);
    //Sélectionner le premier device détecté
    if(nbDevices != 0)
        SendMessage(hList, LB_SETCURSEL, 0, 0);
}

static int CountBootloaders(void)
{
    int i, n = 0;

    for(i = 0; i < nbDevices; i++)
        if(devices[i].kind == MSW_KIND_BOOTLOADER)
            n++;
    return n;
}

/* L'adaptateur reprogrammé est revenu quand son périphérique HIDBoot a disparu
 * et que la liste est de nouveau complète. */
static BOOL AdapterIsBack(void)
{
    return CountBootloaders() <= rescanBootMax && nbDevices >= rescanExpected;
}

static void StopWaiting(HWND hwndDlg)
{
    KillTimer(hwndDlg, RESCAN_TIMER);
    EnableWindow(GetDlgItem(hwndDlg, IDSWITCH), TRUE);
    SetDlgItemText(hwndDlg, TXTPROGRESSION, "Done!");
}

static void EnableControls(HWND hwndDlg, BOOL enable)
{
    static const int ids[] = { IDSWITCH, IDRESCAN, IDHELP, IDOPEN, USBDEVICE, FILENAME };
    int i;

    for(i = 0; i < (int)(sizeof(ids) / sizeof(ids[0])); i++)
        EnableWindow(GetDlgItem(hwndDlg, ids[i]), enable);
}

static void DoSwitch(HWND hwndDlg)
{
    char            filename[260];
    char            err[512];
    msw_callbacks   cb = { hwndDlg, OnStatus, OnProgress, OnWarning };
    int             itemIndex, rc;

    //Nom du fichier à programmer
    GetDlgItemText(hwndDlg, FILENAME, filename, sizeof(filename));
    //Information du device à programmer
    itemIndex = (int)SendMessage(GetDlgItem(hwndDlg, USBDEVICE), LB_GETCURSEL, 0, 0);
    //Si nous n'avons pas de device sélectionné, erreur!
    if(itemIndex == LB_ERR || itemIndex >= nbDevices){
        MessageBox(hwndDlg, "No connected device selected!", "Error", MB_ICONEXCLAMATION);
        return;
    }
    //Si nous n'avons pas de fichier sélectionné, erreur!
    if(filename[0] == 0){
        MessageBox(hwndDlg, "No new functionality selected!", "Error", MB_ICONEXCLAMATION);
        return;
    }

    //Si device et fichier ok, on procède...
    KillTimer(hwndDlg, RESCAN_TIMER);
    //Après: autant de périphériques, avec un HIDBoot de moins si le périphérique
    //reprogrammé était en HIDBoot (il quitte HIDBoot une fois programmé)
    rescanExpected = nbDevices;
    rescanBootMax = CountBootloaders() - (devices[itemIndex].kind == MSW_KIND_BOOTLOADER ? 1 : 0);
    SendMessage(GetDlgItem(hwndDlg, PROGRESSION), PBM_SETPOS, 0, 0);
    EnableControls(hwndDlg, FALSE);
    ShowWindow(GetDlgItem(hwndDlg, TXTPROGRESSION), SW_SHOW);

    rc = msw_switch(&devices[itemIndex], filename, &cb, err, sizeof(err));
    if(rc != MSW_OK)
        MessageBox(hwndDlg, err, "Error", MB_ICONEXCLAMATION);

    //Scan USB devices and populate list object
    ScanUSB(hwndDlg);
    EnableControls(hwndDlg, TRUE);
    if(rc != MSW_OK){
        SetDlgItemText(hwndDlg, TXTPROGRESSION, "Failed!");
    }else if(AdapterIsBack()){
        SetDlgItemText(hwndDlg, TXTPROGRESSION, "Done!");
    }else{
        //L'adaptateur redémarre avec sa nouvelle fonction: re-scanner jusqu'à son retour.
        //SWITCH! reste désactivé: il pourrait viser un périphérique sur le point de disparaître.
        EnableWindow(GetDlgItem(hwndDlg, IDSWITCH), FALSE);
        SetDlgItemText(hwndDlg, TXTPROGRESSION, "Done! Waiting for the adapter...");
        rescanTriesLeft = RESCAN_TRIES;
        SetTimer(hwndDlg, RESCAN_TIMER, RESCAN_INTERVAL, NULL);
    }
}

static INT_PTR CALLBACK DialogProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    switch(uMsg)
    {
        // Re-scan après un switch, jusqu'au retour de l'adaptateur
        case WM_TIMER:
            if(wParam == RESCAN_TIMER){
                ScanUSB(hwndDlg);
                if(AdapterIsBack() || --rescanTriesLeft <= 0)
                    StopWaiting(hwndDlg);
                return TRUE;
            }
            break;
        // S'exécute à l'initiation du dialogue
        case WM_INITDIALOG:
            //Change l'icône de la barre de titre
            SendMessage(hwndDlg, WM_SETICON, ICON_SMALL, (LPARAM)LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_MAINICON)));
            //Scan USB devices and populate list object
            ScanUSB(hwndDlg);
            return TRUE;
        // Bouton CANCLOSE
        case WM_CLOSE:
            EndDialog(hwndDlg, 0);
            return TRUE;
        // Action de l'utilisateur détectée...
        case WM_COMMAND:
            switch(LOWORD(wParam))
            {
                //Bouton CANCEL
                case IDCANCEL:
                    EndDialog(hwndDlg, 0);
                    return TRUE;
                // Bouton SELECT/OPEN
                case IDOPEN:
                    // Ouverture du dialogue de sélection de fichier HEX
                    ZeroMemory(&ofn, sizeof(ofn));
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwndDlg;
                    ofn.lpstrFile = szFile;
                    ofn.nMaxFile = sizeof(szFile);
                    ofn.lpstrFilter = "Intel HEX files\0*.hex\0";
                    ofn.nFilterIndex = 1;
                    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
                    if(GetOpenFileName(&ofn) == TRUE)
                    {
                        //Assignation du nom de fichier et chemin à la case de texte.
                        SetDlgItemText(hwndDlg, FILENAME, ofn.lpstrFile);
                    }
                    return TRUE;
                // Bouton ReScan
                case IDRESCAN:
                    if(KillTimer(hwndDlg, RESCAN_TIMER))    // arrêter d'attendre l'adaptateur
                        StopWaiting(hwndDlg);
                    ScanUSB(hwndDlg);
                    return TRUE;
                // Bouton SWITCH
                case IDSWITCH:
                    DoSwitch(hwndDlg);
                    return TRUE;
                // Bouton HELP / ABOUT
                case IDHELP:
                    CustomMessageBox(hwndDlg, MSW_COPYRIGHT "\nVersion " MSW_VERSION " (" MSW_RELEASE_DATE ")\n\nThis program comes with ABSOLUTELY NO WARRANTY.\nIt is free software, licensed under the GNU GPL v3.\n\n**Note:**\nIf your controller is not listed or not responding, disconnect the USB adapter and reconnect it while holding button 1.\nIt will then be shown as \"HIDboot\".", "About Mr.Switcher", MB_OK, IDI_MAINICON);
                    return TRUE;
            }
    }

    return FALSE;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
    int rc;

    (void)hPrevInstance; (void)lpCmdLine; (void)nShowCmd;
    if(msw_init() != MSW_OK){
        MessageBox(NULL, "Cannot initialize the HID library.", "Error", MB_ICONEXCLAMATION);
        return 1;
    }
    rc = (int)DialogBox(hInstance, MAKEINTRESOURCE(IDD_DIALOG1), NULL, DialogProc);
    msw_exit();
    return rc;
}
