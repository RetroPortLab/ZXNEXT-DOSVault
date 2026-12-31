/** @file src/os/error.c System dependant error messages. */

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "types.h"
#include "strings.h"

#include "error.h"
#ifdef NEXTDOSVAULT
#include "../../next_dune.h"
#endif

#if defined(TOS) || defined(DOS)
bool g_consoleActive = true;
FILE * g_errlog = NULL;
#ifdef _DEBUG
FILE * g_outlog = NULL;
#endif
#endif

void Error(const char *format, ...) {
	va_list ap;

	va_start(ap, format);
#if defined(TOS) || defined(DOS)
	if(g_errlog) vfprintf(g_errlog, format, ap);
	if(g_consoleActive) vfprintf(stderr, format, ap);
#else
	vfprintf(stderr, format, ap);
#endif
	va_end(ap);
}

void Warning(const char *format, ...) {
	va_list ap;

#ifdef NEXTDOSVAULT
	/* the last line of the log shows in the core's menu: only what matters goes there */
	if (next_option("log") == NULL) return;
#endif
	va_start(ap, format);
#if defined(TOS) || defined(DOS)
	if(g_errlog) vfprintf(g_errlog, format, ap);
	if(g_consoleActive) vfprintf(stderr, format, ap);
#else
	vfprintf(stderr, format, ap);
#endif
	va_end(ap);
}

#ifdef _DEBUG
void Debug(const char *format, ...) {
	va_list ap;

	va_start(ap, format);
#if defined(TOS) || defined(DOS)
	if(g_outlog) vfprintf(g_outlog, format, ap);
	if(g_consoleActive) vfprintf(stdout, format, ap);
#else
	vfprintf(stdout, format, ap);
#endif
	va_end(ap);
}
#endif
