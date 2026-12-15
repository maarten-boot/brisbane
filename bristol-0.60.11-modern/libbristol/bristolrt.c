/*
 *  Brisbane / Bristol: realtime scheduling helper.
 *
 *  Copyright (c) 2026 Brisbane contributors (modernisation of Bristol 0.60.11
 *  by Nick Copeland).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  The original code requested SCHED_FIFO with pthread_setschedparam() and
 *  the glibc-internal field __sched_priority, and only printed "could not
 *  reschedule thread" when that failed. On current desktops an unprivileged
 *  user usually has RLIMIT_RTPRIO 0, and realtime is handed out by rtkit
 *  (org.freedesktop.RealtimeKit1) instead. This helper tries both.
 */

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/syscall.h>
#endif

#include "bristolrt.h"

#ifdef BRISTOL_HAS_RTKIT
#include <dbus/dbus.h>

#define RTKIT_SERVICE "org.freedesktop.RealtimeKit1"
#define RTKIT_PATH    "/org/freedesktop/RealtimeKit1"

/* Read an integer property of the rtkit object (they are int32 or int64). */
static long long
rtkitProperty(DBusConnection *bus, const char *property, long long dflt)
{
	DBusMessage *m, *r;
	DBusMessageIter it, sub;
	const char *iface = RTKIT_SERVICE;
	long long value = dflt;

	if ((m = dbus_message_new_method_call(RTKIT_SERVICE, RTKIT_PATH, "org.freedesktop.DBus.Properties", "Get")) == NULL)
	{
		return (dflt);
	}
	dbus_message_append_args(m, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID);
	r = dbus_connection_send_with_reply_and_block(bus, m, 1000, NULL);
	dbus_message_unref(m);
	if (r == NULL)
	{
		return (dflt);
	}
	if (dbus_message_iter_init(r, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT)
	{
		dbus_message_iter_recurse(&it, &sub);
		switch (dbus_message_iter_get_arg_type(&sub))
		{
			case DBUS_TYPE_INT32:
			{
				dbus_int32_t v;
				dbus_message_iter_get_basic(&sub, &v);
				value = v;
				break;
			}
			case DBUS_TYPE_INT64:
			{
				dbus_int64_t v;
				dbus_message_iter_get_basic(&sub, &v);
				value = v;
				break;
			}
		}
	}
	dbus_message_unref(r);
	return (value);
}

/*
 * Ask rtkit for SCHED_RR on this thread. Returns the granted priority, or 0.
 * *why gets a short reason on failure.
 */
static int
rtkitMakeRealtime(int priority, const char **why)
{
	static char reason[160];
	DBusConnection *bus;
	DBusMessage *m, *r;
	DBusError err;
	dbus_uint64_t tid;
	dbus_uint32_t prio;
	long long maxprio, rttime;
	struct rlimit rl;

#if defined(__linux__)
	tid = (dbus_uint64_t) syscall(SYS_gettid);
#else
	*why = "rtkit needs Linux thread ids";
	return (0);
#endif

	dbus_error_init(&err);
	if ((bus = dbus_bus_get_private(DBUS_BUS_SYSTEM, &err)) == NULL)
	{
		snprintf(reason, sizeof(reason), "no system bus (%s)", err.message ? err.message : "?");
		dbus_error_free(&err);
		*why = reason;
		return (0);
	}
	dbus_connection_set_exit_on_disconnect(bus, FALSE);

	maxprio = rtkitProperty(bus, "MaxRealtimePriority", 20);
	rttime = rtkitProperty(bus, "RTTimeUSecMax", 200000);
	prio = priority > maxprio ? (dbus_uint32_t) maxprio : (dbus_uint32_t) priority;

	/* rtkit only grants realtime to processes with RLIMIT_RTTIME set */
	rl.rlim_cur = rl.rlim_max = (rlim_t) rttime;
	(void) setrlimit(RLIMIT_RTTIME, &rl);

	if ((m = dbus_message_new_method_call(RTKIT_SERVICE, RTKIT_PATH, RTKIT_SERVICE, "MakeThreadRealtime")) == NULL)
	{
		dbus_connection_close(bus);
		dbus_connection_unref(bus);
		*why = "out of memory";
		return (0);
	}
	dbus_message_append_args(m, DBUS_TYPE_UINT64, &tid, DBUS_TYPE_UINT32, &prio, DBUS_TYPE_INVALID);
	r = dbus_connection_send_with_reply_and_block(bus, m, 1000, &err);
	dbus_message_unref(m);

	if (r == NULL)
	{
		snprintf(reason, sizeof(reason), "rtkit refused (%s)", err.message ? err.message : "?");
		dbus_error_free(&err);
		prio = 0;
		*why = reason;
	}
	else
	{
		dbus_message_unref(r);
	}

	dbus_connection_close(bus);
	dbus_connection_unref(bus);
	return ((int) prio);
}
#endif /* BRISTOL_HAS_RTKIT */

int
bristolRealtimeSelf(int priority, const char *name)
{
	struct sched_param sp;
	int rc;
	const char *why = "built without rtkit support";

	if (name == NULL)
	{
		name = "thread";
	}

	if (priority <= 0)
	{
		printf("realtime: %s: no realtime priority requested\n", name);
		return (BRISTOL_RT_NONE);
	}
	if (priority > 99)
	{
		priority = 99;
	}

	memset(&sp, 0, sizeof(sp));
	sp.sched_priority = priority;
	if ((rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp)) == 0)
	{
		printf("realtime: %s: SCHED_FIFO priority %i\n", name, priority);
		return (BRISTOL_RT_FIFO);
	}

#ifdef BRISTOL_HAS_RTKIT
	{
		int granted = rtkitMakeRealtime(priority, &why);

		if (granted > 0)
		{
			printf("realtime: %s: SCHED_RR priority %i via rtkit "
				   "(requested %i)\n",
				name, granted, priority);
			return (BRISTOL_RT_RTKIT);
		}
	}
#endif

	printf("realtime: %s: refused (%s; %s), running with normal scheduling. "
		   "Allow realtime with an rtprio limit for your user (e.g. @audio "
		   "rtprio 95 in /etc/security/limits.d) or run under JACK/PipeWire\n",
		name, strerror(rc), why);
	return (BRISTOL_RT_REFUSED);
}
