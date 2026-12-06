/*
 * tls_libc_dlopen_test: __thread in a library loaded with load_library()
 * after exec (libtlsdyn.so), through the C library's ___tls_get_addr and
 * per-thread DTV.  Built with the --enable-tls GCC, linked to libc only.
 *
 * Checks: initial values and zeroed .tbss in each thread's block, 64-byte
 * alignment, the blocks of two threads differ and keep their own values,
 * a thread started before the load gets its block on first use, and after
 * unload_library() + load_library() the library starts from its initial
 * values again.
 */
#include <stdio.h>
#include <atheos/threads.h>
#include <atheos/image.h>
#include <atheos/time.h>

/* A __thread of the program's own, so that the process is in TLS mode even
   with a C library that has no PT_TLS segment of its own (one built
   --without-__thread) */
__thread int dlopen_test_own = 1;

typedef int *addr_fn( void );
typedef int sum_fn( void );
typedef void bump_fn( int );
typedef void *vaddr_fn( void );

static addr_fn *p_gd, *p_ld;
static vaddr_fn *p_aligned;
static sum_fn *p_sum;
static bump_fn *p_bump;
static int g_nPass, g_nFail;
static volatile int g_bLoaded, g_bDone, g_nUsed;

/* 21 + 22 + 0 + 0 + 1 + 1 */
#define SUM0	45

typedef struct
{
	int sum0, sum1, aligned;
	int *gd, *ld;
} R_s;

static R_s g_sMain, g_sEarly, g_sLate;

static void report( int ok, const char *what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	ok ? g_nPass++ : g_nFail++;
}

static int load( int *lib )
{
	*lib = load_library( "libtlsdyn.so", 0 );
	if ( *lib < 0 )
		return 0;
	return get_symbol_address( *lib, "dyn_gd_addr", -1, ( void ** )&p_gd ) == 0
	    && get_symbol_address( *lib, "dyn_ld_addr", -1, ( void ** )&p_ld ) == 0
	    && get_symbol_address( *lib, "dyn_aligned_addr", -1, ( void ** )&p_aligned ) == 0
	    && get_symbol_address( *lib, "dyn_sum", -1, ( void ** )&p_sum ) == 0
	    && get_symbol_address( *lib, "dyn_bump", -1, ( void ** )&p_bump ) == 0;
}

static void use( R_s *r, int n )
{
	r->sum0 = p_sum();
	r->gd = p_gd();
	r->ld = p_ld();
	r->aligned = ( ( unsigned )p_aligned() & 63 ) == 0;
	p_bump( n );
	r->sum1 = p_sum();
}

static void atomic_inc_used( void )
{
	__asm__ __volatile__( "lock; incl %0" : "+m"( g_nUsed ) );
}

/* Started before the library is loaded */
static int early_entry( void *p )
{
	while ( !g_bLoaded )
		snooze( 1000 );
	use( &g_sEarly, 10 );
	atomic_inc_used();
	while ( !g_bDone )	/* keep the block until all threads have theirs */
		snooze( 1000 );
	return 0;
}

static int late_entry( void *p )
{
	use( &g_sLate, 20 );
	atomic_inc_used();
	while ( !g_bDone )
		snooze( 1000 );
	return 0;
}

int main( void )
{
	thread_id hEarly, hLate;
	int lib, ok;

	printf( "tls_libc_dlopen_test: __thread in a library loaded after exec\n" );
	report( dlopen_test_own == 1, "the program's own __thread" );
	hEarly = spawn_thread( "tls_dyn_early", ( void * )early_entry, 0, 0, NULL );
	resume_thread( hEarly );

	ok = load( &lib );
	report( ok, "load_library(libtlsdyn.so) and its symbols" );
	if ( !ok )
		return 1;
	g_bLoaded = 1;

	use( &g_sMain, 1 );
	hLate = spawn_thread( "tls_dyn_late", ( void * )late_entry, 0, 0, NULL );
	resume_thread( hLate );
	while ( g_nUsed < 2 )
		snooze( 1000 );
	g_bDone = 1;
	wait_for_thread( hEarly );
	wait_for_thread( hLate );

	printf( "  main  gd %p ld %p sums %d %d\n", g_sMain.gd, g_sMain.ld, g_sMain.sum0, g_sMain.sum1 );
	printf( "  early gd %p ld %p sums %d %d\n", g_sEarly.gd, g_sEarly.ld, g_sEarly.sum0, g_sEarly.sum1 );
	printf( "  late  gd %p ld %p sums %d %d\n", g_sLate.gd, g_sLate.ld, g_sLate.sum0, g_sLate.sum1 );
	report( g_sMain.sum0 == SUM0 && g_sEarly.sum0 == SUM0 && g_sLate.sum0 == SUM0, "initial values (.tdata) and zeroed .tbss in every thread" );
	report( g_sMain.aligned && g_sEarly.aligned && g_sLate.aligned, "64-byte aligned __thread double" );
	report( g_sMain.sum1 == SUM0 + 3 && g_sEarly.sum1 == SUM0 + 30 && g_sLate.sum1 == SUM0 + 60, "each thread writes and reads back its own copy" );
	report( g_sMain.gd != g_sEarly.gd && g_sMain.gd != g_sLate.gd && g_sEarly.gd != g_sLate.gd, "three threads, three blocks" );
	report( g_sMain.gd == p_gd() && p_sum() == SUM0 + 3, "the main thread's block survives the other threads" );
	report( ( char * )g_sMain.ld - ( char * )g_sMain.gd == ( char * )g_sEarly.ld - ( char * )g_sEarly.gd, "GD and LD agree on the block layout" );

	report( unload_library( lib ) == 0, "unload_library()" );
	ok = load( &lib );
	report( ok, "load_library() again" );
	if ( ok )
		report( p_sum() == SUM0, "after a reload the library starts from its initial values" );

	printf( "tls_libc_dlopen_test: %d passed, %d failed\n", g_nPass, g_nFail );
	return g_nFail != 0;
}
