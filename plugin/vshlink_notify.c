/*
 * vshlink: NOTIFY through the XMB's vshtask_notify (libvsh).  A separate
 * object, so a plugin that does not allow NOTIFY does not need vshtask.
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#include "vshlink_plugin.h"

int32_t vshtask_notify(int32_t zero, const char *text);   /* libvsh: vshtask */

int32_t vshlink_notify_vshtask(const char *text)
{
	return vshtask_notify(0, text);
}
