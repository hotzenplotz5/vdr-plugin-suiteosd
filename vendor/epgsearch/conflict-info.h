/* Extracted without ABI changes from epgsearch services.h.
 * Copyright (C) 2004-2013 Christian Wieninger
 * SPDX-License-Identifier: GPL-2.0-or-later
 * Source: https://github.com/vdr-projects/vdr-plugin-epgsearch/blob/0118b4129c3601c04c7483f2fd04b604d4a2a980/services.h
 * Source blob: a658c64b1b8b39ee5f91ed708f96474ae9cae258.
 */
#ifndef SUITEOSD_EPGSEARCH_CONFLICT_INFO_H
#define SUITEOSD_EPGSEARCH_CONFLICT_INFO_H
#include <ctime>
class cOsdMenu;
// Data structure for service "EpgsearchMenu-v1.0"
struct EpgSearchMenu_v1_0 {
// in
// out
    cOsdMenu* Menu;             // pointer to the menu
};
// Data structure for service "Epgsearch-lastconflictinfo-v1.0"
struct Epgsearch_lastconflictinfo_v1_0 {
// in
// out
    time_t nextConflict;        // next conflict date, 0 if none
    int relevantConflicts;      // number of relevant conflicts
    int totalConflicts;         // total number of conflicts
};
#endif
