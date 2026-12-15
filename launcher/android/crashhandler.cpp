/*
Copyright (C) 2022 nillerusr

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of 
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <unwind.h>
#include <android/log.h>
#include "tier0/dbg.h"
#include <stdlib.h>
#include <inttypes.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include "libunwind/libunwind.h"

// SIGRTMAX is 64 on Linux/Android; keep one extra slot for the bound check.
static const int kMaxSignal = 65;
struct sigaction g_OldActions[ kMaxSignal ];

// Alternate signal stack. Without it a stack overflow kills the crash handler
// itself and Android reports only "failed to write crash info: Bad address".
static char g_AltStack[ 64 * 1024 ] __attribute__(( aligned( 16 ) ));

// Plain fd kept open for the whole process. write() is async-signal-safe, so
// the report reaches the game files even when the C++ runtime is unusable.
static int g_CrashLogFd = -1;

#define IN_LIBGCC2 1 // means we want to define __cxxabiv1::__cxa_demangle
namespace __cxxabiv1
{
	extern "C"
	{
		#include "demangle/cp-demangle.c"
	}
}

#define MAX_FRAMES 2048

struct backtrace_t
{
	int count;
	uintptr_t frames[MAX_FRAMES];
};

static void CrashLogPrint( const char *msg )
{
	if ( g_CrashLogFd >= 0 )
	{
		ssize_t ignored = write( g_CrashLogFd, msg, strlen( msg ) );
		(void)ignored;
	}
	__android_log_print( ANDROID_LOG_DEBUG, "SRCENG", "%s", msg );
}

#define Log(msg) CrashLogPrint(msg)

void printPC(void *pc)
{
	char message[4096];

	const char* symbol = "unknown";

	Dl_info info = { 0 };
	const char *fname = "unknown";

	if( dladdr(pc, &info) <= 0 )
	{
		snprintf( message, sizeof(message), "0x%" PRIXPTR "\n", (uintptr_t)pc );
		Log(message);
		return;
	}

	if( info.dli_fname )
		fname = info.dli_fname;

	if( info.dli_sname )
		symbol = info.dli_sname;

	int status = 0;
	char *demangled = __cxxabiv1::__cxa_demangle(symbol, 0, 0, &status);

	if( NULL != demangled && 0 == status )
		symbol = demangled;

	uintptr_t relative_addr = (uintptr_t)pc - (uintptr_t)info.dli_fbase;

	snprintf( message, sizeof(message), "0x%" PRIXPTR ":\t%s (base=0x%" PRIXPTR ", %s)\n", relative_addr, symbol, (uintptr_t)info.dli_fbase, fname );
	Log(message);
}

_Unwind_Reason_Code UnwindBacktraceCallback(struct _Unwind_Context* unwind_context, void* state_voidp)
{
	uintptr_t pc = _Unwind_GetIP(unwind_context);
	backtrace_t *bt = (backtrace_t*)state_voidp;

	if( bt->count < MAX_FRAMES )
		bt->frames[bt->count++] = pc;
	else
		return _URC_END_OF_STACK;

	return _URC_NO_REASON;
}

static void CrashHandler( int sig, siginfo_t *si, void *uc)
{
	char message[1024];

	// Report the signal before unwinding: _Unwind_Backtrace() can fault on a
	// corrupted stack and then we would lose the only useful information.
	CrashLogPrint( "\n>>> crash report begin\n" );

	uintptr_t faultAddr = 0;
	int signalCode = 0, signalErrno = 0;
	if ( si )
	{
		faultAddr = (uintptr_t)si->si_addr;
		signalCode = si->si_code;
		signalErrno = si->si_errno;
	}

	snprintf( message, sizeof(message), "Signal=%d, errno=%d, code=%d, addr=0x%" PRIXPTR "\n",
	          sig, signalErrno, signalCode, faultAddr );
	CrashLogPrint( message );

#if defined( __aarch64__ ) || defined( __arm__ )
	const ucontext_t* signal_ucontext = (const ucontext_t*)uc;
	if ( signal_ucontext )
	{
		const mcontext_t* mctx = &(signal_ucontext->uc_mcontext);
#if defined( __aarch64__ )
		snprintf( message, sizeof(message), "pc=0x%" PRIXPTR " lr=0x%" PRIXPTR " sp=0x%" PRIXPTR "\n",
		          (uintptr_t)mctx->pc, (uintptr_t)mctx->regs[30], (uintptr_t)mctx->sp );
#else
		snprintf( message, sizeof(message), "pc=0x%" PRIXPTR " lr=0x%" PRIXPTR " sp=0x%" PRIXPTR "\n",
		          (uintptr_t)mctx->arm_pc, (uintptr_t)mctx->arm_lr, (uintptr_t)mctx->arm_sp );
#endif
		CrashLogPrint( message );
	}
#endif

#if defined( __aarch64__ )
	// Doesn't work good on armv7a
	static backtrace_t bt;
	bt.count = 0;

	_Unwind_Backtrace(UnwindBacktraceCallback, &bt);

	for( int i = 0; i < bt.count; i++ )
	{
		printPC( (void*)bt.frames[i] );
	}
#else
	// Initialize unw_context and unw_cursor.
	unw_context_t unw_context = {};
	unw_getcontext(&unw_context);
	unw_cursor_t  unw_cursor = {};
	unw_init_local(&unw_cursor, &unw_context);

	while (unw_step(&unw_cursor) > 0) {
		unw_word_t ip = 0;
		unw_get_reg(&unw_cursor, UNW_REG_IP, &ip);
		printPC( (void*)ip );
	}
#endif

	CrashLogPrint( ">>> crash report end\n" );
	if ( g_CrashLogFd >= 0 )
		fsync( g_CrashLogFd );

	// Chain to the handler that was installed for this specific signal
	// (normally libc's debuggerd handler) so a tombstone can still be written.
	if ( sig > 0 && sig < kMaxSignal )
	{
		struct sigaction* old = &g_OldActions[ sig ];
		if ( ( old->sa_flags & SA_SIGINFO ) && old->sa_sigaction )
		{
			old->sa_sigaction( sig, si, uc );
			return;
		}
		if ( old->sa_handler && old->sa_handler != SIG_DFL && old->sa_handler != SIG_IGN )
		{
			old->sa_handler( sig );
			return;
		}
	}

	signal( sig, SIG_DFL );
	raise( sig );
}

void InitCrashHandler()
{
	stack_t ss;
	memset( &ss, 0, sizeof( ss ) );
	ss.ss_sp = g_AltStack;
	ss.ss_size = sizeof( g_AltStack );
	ss.ss_flags = 0;
	if ( sigaltstack( &ss, NULL ) != 0 )
		Log( "sigaltstack failed\n" );

	const char* gamePath = getenv( "VALVE_GAME_PATH" );
	char crashPath[1024];
	snprintf( crashPath, sizeof(crashPath), "%s/engine_crash.log",
	          ( gamePath && gamePath[0] ) ? gamePath : "/sdcard" );
	g_CrashLogFd = open( crashPath, O_CREAT | O_WRONLY | O_APPEND, 0666 );

	char message[1200];
	snprintf( message, sizeof(message), "crash log: %s (fd=%d)\n", crashPath, g_CrashLogFd );
	Log( message );

	struct sigaction act;
	memset( &act, 0, sizeof( act ) );
	act.sa_sigaction = CrashHandler;
	act.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset( &act.sa_mask );
	sigaction(SIGSEGV, &act, &g_OldActions[SIGSEGV]);
	sigaction(SIGABRT, &act, &g_OldActions[SIGABRT]);
	sigaction(SIGBUS, &act, &g_OldActions[SIGBUS]);
	sigaction(SIGFPE, &act, &g_OldActions[SIGFPE]);
	sigaction(SIGTRAP, &act, &g_OldActions[SIGTRAP]);
}
