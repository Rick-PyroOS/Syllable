/*
 *  libserver: dbprintf() for the system servers: their debug output goes to
 *  their own log (/var/log/services/NAME.log, through os::ServerLog), not
 *  the kernel's.
 *
 *  libc's dbprintf() is a system call (45, DebugPrint): the kernel formats
 *  the line, puts "CPU:PROCESS::THREAD : " in front, and writes it to the
 *  kernel log (serial port, and debug port 8, which syslogserver files as
 *  kernel.log).  libc defines it as a weak symbol, and the ELF loader
 *  (kernel/elf.c find_symbol()) takes a strong definition over a weak one
 *  in whatever image it is.  So this strong dbprintf() in the server's
 *  executable is the one every call in the process gets: the server's own,
 *  libsyllable's, libmedia's, and those of add-ons loaded later (video
 *  drivers, decorators, media plugins).  The executable exports it because
 *  libsyllable uses it; the link has -u dbprintf so the linker takes it
 *  from libserver_dbprintf.a even when the server itself never calls it.
 *  Kernel code (drivers, printk()) is untouched: it stays in kernel.log.
 *
 *  dbprintf() never waits and never allocates, so it's safe from any
 *  thread, a signal handler, a crash path or a static constructor: it
 *  formats the line on the stack (vsnprintf), puts it in a ring (LogRing,
 *  logring.h) and wakes a sender thread, which passes the lines to
 *  ServerLog::Write() in order.  ServerLog never waits either: without
 *  syslogserver (not up yet, restarting) the line goes to the service's
 *  stderr, which is init's pipe, and init keeps it and sends it on when
 *  syslogserver is back.  The kernel's own dbprintf (the system call) is
 *  used instead when:
 *    - the ring is full (a burst faster than the sender);
 *    - dbprintf is called from the sender thread itself (something in
 *      ServerLog's path printing): no recursion;
 *    - the process isn't one of init's services (INIT_SERVICE not set, or
 *      set for another process: a program the service started, which got
 *      the variable), or the sender thread can't be started.
 *
 *  The level: "<N>" at the start (0-7) as on the pipes, else "Error:" err,
 *  "Warning:" warning, "Debug:" debug, "Panic" crit (as kernel lines are
 *  levelled), else info.
 *
 *  A copy for the serial port: a service file with debug_to_kernel = true
 *  (init sets INIT_DEBUG_TO_KERNEL=1 for it) also writes each line to the
 *  kernel log as "NAME[PID]: text", the form init copies its pipes' lines
 *  in, which syslogserver leaves out of kernel.log (it has the record
 *  already).  Default false: the line is only in the service's file.  A
 *  crash is printed by the kernel (Invalid pagefault, the registers, the
 *  stack): that always goes to the serial port and kernel.log.
 *
 *  A fork()ed child (before its exec) isn't the process the sender thread
 *  is in: dbprintf sees the process id change, empties the ring, and from
 *  then on prints to the kernel (the child isn't the service init knows).
 *
 *  Nothing on dbprintf's path allocates (no std::string, no new): the
 *  first call, which starts the sender, only formats into static buffers
 *  and makes a semaphore and a thread (system calls).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <atheos/types.h>
#include <atheos/threads.h>
#include <atheos/semaphore.h>
#include <atheos/time.h>
#include <atheos/kdebug.h>

#include <servers/libserver/protocol.h>
#include <servers/libserver/log.h>
#include <servers/libserver/logring.h>
#include <servers/libserver/serverlog.h>

using namespace os;

#define INIT_DEBUG_TO_KERNEL_ENV "INIT_DEBUG_TO_KERNEL"

enum { NOT_STARTED, STARTING, RUNNING, KERNEL_ONLY };

static LogRing g_cRing;
static volatile int g_nState = NOT_STARTED;
static volatile thread_id g_hSender = -1;
static sem_id g_hWake = -1;
static proc_id g_hProcess = -1;			/* the process the sender is in */
static bool g_bToKernel = false;		/* debug_to_kernel = true */
static char g_zEcho[SYSLOG_MAX_TAG + 24];	/* "NAME[PID]: ", for the copy */
/* getpid() of the main thread (static constructors run there), the pid
   init knows: on another thread getpid() gives another number on
   Syllable.  0 until this file's constructors have run: a dbprintf() from
   an earlier constructor is on the main thread, so getpid() is right then */
static pid_t g_nMainPid = getpid();
/* The process the static constructors ran in: a fork()ed child (same
   memory, another process) isn't the service, even before the parent ever
   called dbprintf() */
static proc_id g_hMainProcess = get_process_id( NULL );

static pid_t main_pid()
{
	return g_nMainPid != 0 ? g_nMainPid : getpid();
}

/* The kernel's dbprintf: system call 45, DebugPrint( format, arguments ).
   The kernel reads up to 13 arguments from the array. */
static void kernel_print( const char *pzText )
{
	const char *apzArgs[13] = { pzText };
	int nResult;
	/* %ebx is the PIC register: the format goes in through %edx and is
	   swapped in for the call, as libc's stub does */
	__asm__ __volatile__( "xchgl %%edx, %%ebx\n\t"
						  "int $0x80\n\t"
						  "xchgl %%edx, %%ebx"
						  : "=a"( nResult )
						  : "0"( 45 ), "d"( "%s" ), "c"( apzArgs )
						  : "memory" );
	(void)nResult;
}

/* Is this process the service init started (not a program it started)? */
static bool is_service()
{
	const char *pzName = getenv( INIT_SERVICE_ENV );
	const char *pzPid = getenv( INIT_SERVICE_PID_ENV );
	if( pzName == NULL || pzName[0] == '\0' )
		return false;
	return pzPid == NULL || pzPid[0] == '\0' || atoi( pzPid ) == main_pid();
}

/* What's in the ring, to ServerLog.  One reader at a time (the ring has
   one): the sender thread, or exit()'s drain() */
static volatile int g_nReading = 0;

static void send_ring()
{
	if( !__sync_bool_compare_and_swap( &g_nReading, 0, 1 ) )
		return;
	char zText[LogRing::TEXT_SIZE];
	int nLevel;
	while( g_cRing.Get( &nLevel, zText ) )
	{
		size_t nLen = strlen( zText );
		while( nLen > 0 && ( zText[nLen - 1] == '\n' || zText[nLen - 1] == '\r' ) )
			zText[--nLen] = '\0';
		if( nLen > 0 )
			ServerLog::Write( nLevel, zText );
	}
	__sync_synchronize();
	g_nReading = 0;
}

static int32 sender( void * )
{
	for( ;; )
	{
		lock_semaphore_x( g_hWake, 1, 0, 1000000 );		/* woken, or once a second */
		send_ring();
	}
	return 0;
}

/* At exit(): the last lines out before the process goes (the sender may be
   in the middle of them: it's given 100 ms) */
static void drain()
{
	if( g_nState != RUNNING || get_process_id( NULL ) != g_hProcess )
		return;
	for( int i = 0; i < 10 && g_nReading != 0; i++ )
		snooze( 10000 );
	send_ring();
}

/* Starts the sender (once per process; the first caller does it, the
   others print to the kernel meanwhile).  On the main thread at the first
   call, normally: a static constructor's or main()'s. */
static bool start()
{
	if( !__sync_bool_compare_and_swap( &g_nState, NOT_STARTED, STARTING ) )
		return g_nState == RUNNING;
	if( !is_service() || ( g_hMainProcess > 0 && get_process_id( NULL ) != g_hMainProcess ) )
	{
		g_nState = KERNEL_ONLY;
		return false;
	}
	const char *pzCopy = getenv( INIT_DEBUG_TO_KERNEL_ENV );
	g_bToKernel = pzCopy != NULL && strcmp( pzCopy, "1" ) == 0;
	/* the service name as log_clean_tag() has it (no spaces, brackets or
	   control characters), by hand: nothing here allocates */
	const char *pzName = getenv( INIT_SERVICE_ENV );
	size_t n = 0;
	for( ; pzName[n] != '\0' && n < SYSLOG_MAX_TAG; n++ )
	{
		unsigned char c = pzName[n];
		g_zEcho[n] = c <= ' ' || c == '[' || c == ']' || c == 127 ? '_' : (char)c;
	}
	snprintf( g_zEcho + n, sizeof( g_zEcho ) - n, "[%d]: ", (int)main_pid() );
	g_hProcess = get_process_id( NULL );
	g_hWake = create_semaphore( "dbprintf_wake", 0, 0 );
	thread_id hThread = g_hWake < 0 ? -1 : spawn_thread( "dbprintf_log", (void *)sender, DISPLAY_PRIORITY, 0, NULL );
	if( hThread < 0 )
	{
		g_nState = KERNEL_ONLY;
		return false;
	}
	g_hSender = hThread;
	__sync_synchronize();
	g_nState = RUNNING;
	resume_thread( hThread );
	atexit( drain );
	return true;
}

/* The level from the text, and the text without "<N>" (in place) */
static int line_level( char *pzText )
{
	if( pzText[0] == '<' && pzText[1] >= '0' && pzText[1] <= '7' && pzText[2] == '>' )
	{
		int nLevel = pzText[1] - '0';
		memmove( pzText, pzText + 3, strlen( pzText + 3 ) + 1 );
		return nLevel;
	}
	return log_text_level( pzText );
}

extern "C" int dbprintf( const char *pzFormat, ... )
{
	char zText[LogRing::TEXT_SIZE];
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsnprintf( zText, sizeof( zText ), pzFormat, hArgs );
	va_end( hArgs );

	if( g_nState == RUNNING && get_process_id( NULL ) != g_hProcess )
	{
		/* a fork()'s child: no sender here, and it isn't the service (it
		   has the parent's memory, so is_service() would say it is):
		   the kernel from now on.  It may _exit() any moment, which
		   wouldn't wait for a sender of its own. */
		g_cRing.Reset();
		g_hSender = -1;
		g_nState = KERNEL_ONLY;
	}
	if( g_nState != RUNNING && !start() )
	{
		kernel_print( zText );
		return 0;
	}
	if( get_thread_id( NULL ) == g_hSender )
	{
		kernel_print( zText );		/* from ServerLog's own path */
		return 0;
	}
	if( g_bToKernel )
	{
		char zCopy[sizeof( g_zEcho ) + LogRing::TEXT_SIZE + 1];
		size_t nEcho = strlen( g_zEcho ), nText = strlen( zText );
		memcpy( zCopy, g_zEcho, nEcho );
		memcpy( zCopy + nEcho, zText, nText );
		if( nText == 0 || zText[nText - 1] != '\n' )
			zCopy[nEcho + nText++] = '\n';
		debug_write( 0, zCopy, nEcho + nText );
	}
	int nLevel = line_level( zText );
	if( !g_cRing.Put( nLevel, zText ) )
	{
		kernel_print( zText );		/* full */
		return 0;
	}
	unlock_semaphore( g_hWake );
	return 0;
}
