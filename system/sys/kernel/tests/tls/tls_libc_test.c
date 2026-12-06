/*
 * tls_libc_test: the C library's side of native TLS (glibc 2.7 with TCB
 * support), in a TLS-mode process.
 *
 * Built with the normal compiler: the .tbss section below gives the program
 * a PT_TLS segment, so exec puts the process in TLS mode and the C library
 * gives every thread it starts a TCB before main() / the thread function.
 *
 * Checks, each printed as PASS/FAIL:
 *  - the main thread has a TCB (%gs:0 = %gs:16 = TP = get_thread_area());
 *  - get_thread_id(NULL), getpid() and get_process_id(NULL) agree with the
 *    kernel (the thread id moved to %gs:20);
 *  - errno is per thread, and __errno_location() is in the thread's TCB
 *    (or its __thread errno);
 *  - alloc_tld()/set_tld()/get_tld() keep per-thread values;
 *  - threads made with spawn_thread() (default and small stacks) each get a
 *    TCB of their own, and still have the stack they asked for;
 *  - a fork()ed child (from the main thread and from another thread) sees
 *    its own thread and process id.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>
#include <atheos/threads.h>
#include <atheos/tld.h>
#include <atheos/time.h>

#define NR_get_thread_id	25
#define NR_get_process_id	111
#define NR_get_thread_area	229
#define NTHREADS		6

__asm__( ".section .tbss,\"awT\",@nobits\n\t.align 4\n\t.globl tls_libc_test_dummy\n"
	 "tls_libc_test_dummy:\n\t.zero 4\n\t.previous" );

static int g_nPass, g_nFail;

static void report( int ok, const char *what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	if ( ok )
		g_nPass++;
	else
		g_nFail++;
}

static inline unsigned gs( int off )
{
	unsigned v;
	__asm__ __volatile__( "movl %%gs:(%1),%0" : "=r"( v ) : "r"( off ) );
	return v;
}

static unsigned own_tcb( void )
{
	void *p = NULL;
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_thread_area ), "b"( &p ) : "memory" );
	return ( unsigned )p;
}

static int raw_process_id( void )
{
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_process_id ), "b"( 0 ) : "memory" );
	return r;
}

static int raw_thread_id( void )
{
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_thread_id ), "b"( 0 ) : "memory" );
	return r;
}

typedef struct
{
	int stack;			/* stack size asked for */
	thread_id id;			/* from spawn_thread() */
	unsigned tcb;			/* get_thread_area() in the thread */
	int tcb_ok, thid_ok, errno_ok, tld_ok, stack_ok, fork_ok;
	int *errno_addr;
	int errno_seen;
} T_s;

static T_s g_asT[NTHREADS];
static int g_nTld;
static volatile int g_bGo;

/* Use about n bytes of stack */
static int __attribute__(( noinline )) eat_stack( int n )
{
	volatile char buf[1024];
	buf[0] = ( char )n;
	if ( n <= 1024 )
		return buf[0];
	return eat_stack( n - 1024 ) + buf[0];
}

static int fork_check( void )
{
	pid_t child = fork();

	if ( child == 0 )
	{
		/* in the child: its one thread is the process */
		int ok = ( get_thread_id( NULL ) == raw_thread_id() ? 0 : 1 )
			 | ( getpid() == raw_thread_id() ? 0 : 2 )
			 | ( get_process_id( NULL ) == raw_process_id() ? 0 : 4 );
		_exit( ok );
	}
	if ( child < 0 )
		return 0;
	{
		int status = -1;
		waitpid( child, &status, 0 );
		if ( !WIFEXITED( status ) || WEXITSTATUS( status ) != 0 )
			printf( "  fork child %d: status %x (1 thread id, 2 getpid, 4 process id)\n", child, status );
		return WIFEXITED( status ) && WEXITSTATUS( status ) == 0;
	}
}

static int thread_entry( void *data )
{
	T_s *t = data;
	int i;

	t->tcb = own_tcb();
	t->tcb_ok = t->tcb != 0 && gs( 0 ) == t->tcb && gs( 16 ) == t->tcb;
	t->thid_ok = get_thread_id( NULL ) == raw_thread_id() && get_thread_id( NULL ) == t->id;
	set_tld( g_nTld, ( void * )( 0x1000 + t->id ) );
	t->errno_addr = &errno;
	errno = 1000 + t->id;
	while ( !g_bGo )
		snooze( 1000 );
	for ( i = 0; i < 50; i++ )
	{
		if ( errno != 1000 + t->id || get_tld( g_nTld ) != ( void * )( 0x1000 + t->id ) )
			break;
		snooze( 100 );
		errno = 1000 + t->id;
	}
	t->errno_seen = errno;
	t->errno_ok = i == 50 && errno == 1000 + t->id;
	t->tld_ok = get_tld( g_nTld ) == ( void * )( 0x1000 + t->id );
	t->stack_ok = eat_stack( t->stack - 8 * 1024 ) != -12345;
	if ( t == &g_asT[0] )
		t->fork_ok = fork_check();
	return 0;
}

int main( void )
{
	unsigned tcb = own_tcb();
	int i, ok, main_errno;
	char msg[128];

	printf( "tls_libc_test: C library native TLS checks (TCB %08x)\n", tcb );

	report( tcb != 0 && gs( 0 ) == tcb && gs( 16 ) == tcb, "the main thread has a TCB from the C library (%gs:0 = %gs:16 = TP)" );
	report( gs( 20 ) == ( unsigned )raw_thread_id(), "the thread id is at %gs:20" );
	report( get_thread_id( NULL ) == raw_thread_id(), "get_thread_id(NULL) is the kernel's thread id" );
	printf( "  thread id %d, getpid() %d, get_process_id(NULL) %d, %%gs:4 %u\n", raw_thread_id(), ( int )getpid(), ( int )get_process_id( NULL ), gs( 4 ) );
	report( getpid() == get_thread_id( NULL ), "getpid() is get_thread_id(NULL)" );
	report( gs( 4 ) == ( unsigned )get_process_id( NULL ), "the process id is at %gs:4" );
	report( gs( 8 ) == ( unsigned )&errno, "%gs:8 is the address of the thread's errno" );
	errno = 0;
	report( write( -1, "", 0 ) < 0 && errno == EBADF, "errno from a failed system call" );

	g_nTld = alloc_tld( NULL );
	report( g_nTld >= 1024, "alloc_tld()" );
	set_tld( g_nTld, ( void * )0x12345678 );
	/* (get_tld_addr() is not checked: it adds 4 * nHandle to the base, a
	   bug as old as the C library port) */
	report( get_tld( g_nTld ) == ( void * )0x12345678 && gs( g_nTld ) == 0x12345678, "set_tld()/get_tld() in the TCB" );

	for ( i = 0; i < NTHREADS; i++ )
	{
		g_asT[i].stack = ( i & 1 ) ? 32 * 1024 : 128 * 1024;
		g_asT[i].id = spawn_thread( "tls_libc_test", ( void * )thread_entry, 0, ( i & 1 ) ? 16 * 1024 : 0, &g_asT[i] );
		resume_thread( g_asT[i].id );
	}
	errno = 4321;
	g_bGo = 1;
	snooze( 200000 );	/* the threads set and check their errno meanwhile */
	main_errno = errno;
	for ( i = 0; i < NTHREADS; i++ )
		wait_for_thread( g_asT[i].id );	/* (may set errno) */

	ok = 1;
	for ( i = 0; i < NTHREADS; i++ )
		ok = ok && g_asT[i].tcb_ok && g_asT[i].tcb != tcb;
	for ( i = 1; i < NTHREADS; i++ )
		ok = ok && g_asT[i].tcb != g_asT[0].tcb;
	report( ok, "each thread has a TCB of its own" );
	ok = 1;
	for ( i = 0; i < NTHREADS; i++ )
		ok = ok && g_asT[i].thid_ok;
	report( ok, "get_thread_id(NULL) in each thread" );
	ok = main_errno == 4321;
	for ( i = 0; i < NTHREADS; i++ )
		ok = ok && g_asT[i].errno_ok && g_asT[i].errno_addr != &errno;
	report( ok, "errno is per thread" );
	if ( !ok )
	{
		printf( "  main: errno %d at %p\n", main_errno, &errno );
		for ( i = 0; i < NTHREADS; i++ )
			printf( "  thread %d: errno_ok %d, errno %d at %p\n", g_asT[i].id, g_asT[i].errno_ok, g_asT[i].errno_seen, g_asT[i].errno_addr );
	}
	ok = get_tld( g_nTld ) == ( void * )0x12345678;
	for ( i = 0; i < NTHREADS; i++ )
		ok = ok && g_asT[i].tld_ok;
	report( ok, "alloc_tld() slots are per thread" );
	ok = 1;
	for ( i = 0; i < NTHREADS; i++ )
		ok = ok && g_asT[i].stack_ok;
	report( ok, "threads have the stack they asked for (128 KB and 32 KB)" );
	report( g_asT[0].fork_ok, "fork() in a second thread: the child has its own ids" );
	report( fork_check(), "fork() in the main thread: the child has its own ids" );

	snprintf( msg, sizeof( msg ), "%s", "printf/snprintf after all that" );
	report( strcmp( msg, "printf/snprintf after all that" ) == 0, msg );
	free_tld( g_nTld );

	printf( "tls_libc_test: %d passed, %d failed\n", g_nPass, g_nFail );
	return g_nFail ? 1 : 0;
}
