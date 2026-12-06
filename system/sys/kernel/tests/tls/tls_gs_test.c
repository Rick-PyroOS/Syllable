/*
 * tls_gs_test: phase 1 gate for native TLS in the kernel.
 *
 * Built with the normal compiler (no --enable-tls needed): the .tbss section
 * below gives the program a PT_TLS segment, which makes exec put the process
 * in TLS mode (flat 4 GB %gs, set_thread_area() allowed).
 *
 * Checks, each printed as PASS/FAIL:
 *  - before any set_thread_area(), %gs still reaches the old TLD (%gs:0 is the
 *    thread id), so the old C library keeps working in a TLS-mode process;
 *  - two threads each set their own TCB and read %gs:0 (the TCB's self
 *    pointer) and %gs:-4 (a word just below it, which needs the flat limit)
 *    many times over, yielding in between, and never see the other's;
 *  - a signal handler sees the thread's TCB;
 *  - a fork()ed child sees the same TCB;
 *  - set_thread_area( NULL ) goes back to the TLD.
 *
 * Between set_thread_area( TCB ) and putting the thread's own TCB back,
 * nothing from the C library is called: it finds errno and the thread id
 * through %gs.  The TCB here is a copy of the thread's TLD with the self
 * pointer at 0, so errno (%gs:8) still works even so.
 *
 * A C library with native TLS gives every thread of a TLS-mode process a TCB
 * of its own before main() (%gs:0 = %gs:16 = the TP, the thread id at
 * %gs:20); then "own TCB" is that one, and the test checks it too.  With
 * the older C library there is none, and "own TCB" is NULL (the TLD).
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <atheos/threads.h>
#include <atheos/tld.h>

#define NR_Fork			5
#define NR_exit			6
#define NR_do_schedule		218
#define NR_set_thread_area	228
#define NR_get_thread_area	229

#define LOOPS	20000

/* A PT_TLS segment, so that exec chooses TLS mode for this process */
__asm__( ".section .tbss,\"awT\",@nobits\n\t.align 4\n\t.globl tls_gs_test_dummy\n"
	 "tls_gs_test_dummy:\n\t.zero 4\n\t.previous" );

static inline int sc1( int nr, unsigned a )
{
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( nr ), "b"( a ) : "memory" );
	return r;
}

static inline unsigned gs0( void )
{
	unsigned v;
	__asm__ __volatile__( "movl %%gs:0,%0" : "=r"( v ) );
	return v;
}

static inline unsigned gs16( void )
{
	unsigned v;
	__asm__ __volatile__( "movl %%gs:16,%0" : "=r"( v ) );
	return v;
}

static inline unsigned gs20( void )
{
	unsigned v;
	__asm__ __volatile__( "movl %%gs:20,%0" : "=r"( v ) );
	return v;
}

static inline unsigned own_tcb( void )
{
	void *p = NULL;
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_thread_area ), "b"( &p ) : "memory" );
	return ( unsigned )p;
}

static inline unsigned gsm4( void )
{
	unsigned v;
	__asm__ __volatile__( "movl %%gs:-4,%0" : "=r"( v ) );
	return v;
}

/* Variant II TCB: [... words below the TP ...][self][TLD copy past word 0] */
typedef struct
{
	unsigned below[4];		/* below[3] is %gs:-4 */
	unsigned char tld[TLD_SIZE];	/* tld[0..3] = self pointer: %gs:0 */
} Tcb_s;

typedef struct
{
	Tcb_s tcb;
	unsigned magic;
	int set_err;
	int bad0, badm4, loops;
	unsigned seen0, seenm4;
	int sig_ok;
	unsigned sig0;
	unsigned libc_tcb;		/* the TCB the C library gave the thread, or 0 */
} ThreadTest_s;

static ThreadTest_s g_asT[2];
static volatile int g_nSigThread = -1;
static volatile int g_bGo = 0;

static int g_nPass, g_nFail;

static void report( int ok, const char *what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	if ( ok )
		g_nPass++;
	else
		g_nFail++;
}

static void setup_tcb( ThreadTest_s *t, unsigned magic )
{
	unsigned self = ( unsigned )t->tcb.tld;
	unsigned tld_base;

	/* %gs:16 is TLD_BASE, the TLD's own address */
	__asm__ __volatile__( "movl %%gs:16,%0" : "=r"( tld_base ) );
	memcpy( t->tcb.tld, ( void * )tld_base, TLD_SIZE );
	memcpy( t->tcb.tld, &self, 4 );
	t->tcb.below[3] = magic;
	t->magic = magic;
}

static void sig_handler( int sig )
{
	int i = g_nSigThread;

	if ( i >= 0 )
	{
		g_asT[i].sig0 = gs0();
		g_asT[i].sig_ok = ( g_asT[i].sig0 == ( unsigned )g_asT[i].tcb.tld && gsm4() == g_asT[i].magic );
	}
}

/* No C library calls between the two set_thread_area()s */
static void run_loops( int i )
{
	ThreadTest_s *t = &g_asT[i];
	unsigned self = ( unsigned )t->tcb.tld;
	int n;

	t->libc_tcb = own_tcb();
	t->set_err = sc1( NR_set_thread_area, self );
	if ( t->set_err != 0 )
		return;
	for ( n = 0; n < LOOPS; n++ )
	{
		unsigned a = gs0(), b = gsm4();

		if ( a != self )
		{
			t->bad0++;
			t->seen0 = a;
		}
		if ( b != t->magic )
		{
			t->badm4++;
			t->seenm4 = b;
		}
		if ( ( n & 63 ) == 0 )
			sc1( NR_do_schedule, 0 );	/* yield: force switches */
		t->loops++;
	}
	sc1( NR_set_thread_area, t->libc_tcb );
}

static int thread_entry( void *data )
{
	while ( !g_bGo )
		sc1( NR_do_schedule, 0 );
	run_loops( 1 );
	return 0;
}

int main( void )
{
	thread_id hThread;
	unsigned libc_tcb = own_tcb();
	unsigned thid = libc_tcb ? gs20() : gs0();
	void *area = ( void * )1;
	pid_t pid = getpid();
	int r;

	printf( "tls_gs_test: native TLS kernel checks (pid %d, C library TCB %08x)\n", ( int )pid, libc_tcb );

	if ( libc_tcb != 0 )
	{
		report( gs0() == libc_tcb && gs16() == libc_tcb, "the C library gave the main thread a TCB (%gs:0 = %gs:16 = TP)" );
		report( thid == ( unsigned )get_thread_id( NULL ), "the thread id is at %gs:20 in the C library's TCB" );
	}
	else
	{
		report( thid == ( unsigned )get_thread_id( NULL ) || thid == ( unsigned )pid, "%gs:0 is the TLD thread id before set_thread_area()" );
		__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_thread_area ), "b"( &area ) : "memory" );
		report( r == 0 && area == NULL, "get_thread_area() is NULL before set_thread_area()" );
	}

	setup_tcb( &g_asT[0], 0xa0a0a0a0 );
	setup_tcb( &g_asT[1], 0xb1b1b1b1 );

	hThread = spawn_thread( "tls_gs_test_2", ( void * )thread_entry, 0, 0, NULL );
	resume_thread( hThread );
	g_bGo = 1;
	run_loops( 0 );
	wait_for_thread( hThread );

	report( g_asT[0].set_err == 0 && g_asT[1].set_err == 0, "set_thread_area() accepted in both threads" );
	printf( "  thread 0: %d loops, %d bad %%gs:0 (last %08x), %d bad %%gs:-4 (last %08x)\n", g_asT[0].loops, g_asT[0].bad0, g_asT[0].seen0, g_asT[0].badm4, g_asT[0].seenm4 );
	printf( "  thread 1: %d loops, %d bad %%gs:0 (last %08x), %d bad %%gs:-4 (last %08x)\n", g_asT[1].loops, g_asT[1].bad0, g_asT[1].seen0, g_asT[1].badm4, g_asT[1].seenm4 );
	report( g_asT[0].loops == LOOPS && g_asT[0].bad0 == 0 && g_asT[0].badm4 == 0, "thread 0 always saw its own %gs:0 and %gs:-4" );
	report( g_asT[1].loops == LOOPS && g_asT[1].bad0 == 0 && g_asT[1].badm4 == 0, "thread 1 always saw its own %gs:0 and %gs:-4" );
	report( g_asT[0].libc_tcb == libc_tcb && gs0() == ( libc_tcb ? libc_tcb : thid ), "each thread got its own TCB back" );
	if ( libc_tcb != 0 )
	{
		unsigned v;

		report( g_asT[1].libc_tcb != 0 && g_asT[1].libc_tcb != libc_tcb, "the C library gave the second thread a TCB of its own" );
		sc1( NR_set_thread_area, 0 );
		v = gs0();
		sc1( NR_set_thread_area, libc_tcb );
		report( v == thid, "set_thread_area(NULL) restores the TLD (%gs:0 = thread id)" );
	}
	else
		report( gs0() == thid, "set_thread_area(NULL) restores the TLD (%gs:0 = thread id)" );

	/* Signal handler sees the TCB */
	signal( SIGUSR1, sig_handler );
	g_nSigThread = 0;
	sc1( NR_set_thread_area, ( unsigned )g_asT[0].tcb.tld );
	{
		int rr;
		__asm__ __volatile__( "int $0x80" : "=a"( rr ) : "0"( 92 ), "b"( pid ), "c"( SIGUSR1 ) : "memory" );	/* kill */
		sc1( NR_do_schedule, 0 );
	}
	area = NULL;
	{
		int rr;
		__asm__ __volatile__( "int $0x80" : "=a"( rr ) : "0"( NR_get_thread_area ), "b"( &area ) : "memory" );
	}
	sc1( NR_set_thread_area, libc_tcb );
	report( g_asT[0].sig_ok, "signal handler sees the thread's TCB" );
	report( area == ( void * )g_asT[0].tcb.tld, "get_thread_area() returns the TCB" );

	/* fork() keeps the TCB */
	{
		unsigned self = ( unsigned )g_asT[0].tcb.tld;
		int child;

		sc1( NR_set_thread_area, self );
		child = sc1( NR_Fork, 0 );
		if ( child == 0 )
		{
			int ok = ( gs0() == self && gsm4() == g_asT[0].magic );
			sc1( NR_exit, ok ? 0 : 1 );
		}
		sc1( NR_set_thread_area, libc_tcb );
		if ( child < 0 )
			report( 0, "fork() child sees the same TCB (fork failed)" );
		else
		{
			int status = -1;
			waitpid( child, &status, 0 );
			report( WIFEXITED( status ) && WEXITSTATUS( status ) == 0, "fork() child sees the same TCB" );
		}
	}

	report( sc1( NR_set_thread_area, 0x1000 ) < 0, "set_thread_area() refuses a kernel address" );

	printf( "tls_gs_test: %d passed, %d failed\n", g_nPass, g_nFail );
	return g_nFail ? 1 : 0;
}
