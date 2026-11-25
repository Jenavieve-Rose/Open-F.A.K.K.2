// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 (chunk 6.4, audit A6.4): the string pass openmohaa's
// interface calls on what it shows (Sys_LV_*). FAKK2 has no string tables, so
// it returns its argument (cl_localization.c); the interface code keeps the
// calls as written.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void        Sys_InitLocalization(void);
void        Sys_ShutLocalization(void);
const char *Sys_LV_ConvertString(const char *var);
const char *Sys_LV_CL_ConvertString(const char *var);

#ifdef __cplusplus
}
#endif
