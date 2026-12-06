/*
 * tls_shared_test: phase 2 gate, __thread across a program and a shared
 * library (libtlstest.so), built with the --enable-tls GCC: the library's
 * general-dynamic, local-dynamic and initial-exec accesses (DTPMOD32,
 * DTPOFF32, TPOFF relocations), and the program's initial-exec access to the
 * library's variable (a TPOFF relocation in the program).  Two threads.
 */
#include <stdio.h>
#include <atheos/threads.h>
#include "tls_rt.h"

__thread int exe_le = 3;
extern __thread int lib_ie;
extern __thread int lib_gd;

int *lib_gd_addr( void );
int *lib_ld_addr( void );
int *lib_ie_addr( void );
int *lib_bss_addr( void );
int lib_sum( void );
void lib_bump( void );

typedef struct
{
	int set, exe_le, sum0, sum1, ie_same, gd_same, exe_ie, exe_ie_after, gd_in_block, ld_in_block, bss0;
	void *tp, *gd, *ld;
} Result_s;

static Result_s g_asR[2];
static int g_nPass, g_nFail;

static void report( int ok, const char *what, int i )
{
	printf( "%s: thread %d: %s\n", ok ? "PASS" : "FAIL", i, what );
	ok ? g_nPass++ : g_nFail++;
}

static int in_block( void *p, void *tp )
{
	return ( char * )p < ( char * )tp && ( char * )p >= ( char * )tp - tls_rt_static_size();
}

/* No C library calls while our TCB is installed */
static void run( int i )
{
	Result_s *r = &g_asR[i];
	TlsThread_s t;

	if ( tls_rt_alloc( &t ) < 0 )
		return;
	r->set = tls_rt_set( t.tcb ) == 0;
	if ( !r->set )
		return;
	r->tp = tls_rt_tp();
	r->exe_le = exe_le;
	r->sum0 = lib_sum();			/* 7 + 9 + 11 + 0 + 0 */
	r->bss0 = lib_bss_addr()[3];
	r->ie_same = &lib_ie == lib_ie_addr();	/* program IE == library IE */
	r->gd_same = &lib_gd == lib_gd_addr();	/* program IE == library GD */
	r->gd = lib_gd_addr();
	r->ld = lib_ld_addr();
	r->gd_in_block = in_block( r->gd, r->tp );
	r->ld_in_block = in_block( r->ld, r->tp );
	r->exe_ie = lib_ie;
	lib_bump();
	r->exe_ie_after = lib_ie;
	r->sum1 = lib_sum();			/* 8 + 10 + 12 + 0 + 1 */
	tls_rt_set( NULL );
}

static void check( int i )
{
	Result_s *r = &g_asR[i];

	report( r->set, "set_thread_area() accepted", i );
	printf( "  tp %p, lib_gd %p, lib_ld %p, static size %d\n", r->tp, r->gd, r->ld, tls_rt_static_size() );
	report( r->exe_le == 3, "program's own __thread (local-exec)", i );
	report( r->sum0 == 27, "library's initial values through GD/LD/IE", i );
	report( r->bss0 == 0, "library's .tbss is zeroed", i );
	report( r->ie_same, "program and library agree on &lib_ie (TPOFF in both)", i );
	report( r->gd_same, "program IE and library GD agree on &lib_gd (DTPMOD32/DTPOFF32)", i );
	report( r->gd_in_block && r->ld_in_block, "library variables are in the static block", i );
	report( r->exe_ie == 11 && r->exe_ie_after == 12, "program sees the library's write to lib_ie", i );
	report( r->sum1 == 31, "library reads back its writes", i );
}

static int thread_entry( void *p )
{
	run( 1 );
	return 0;
}

int main( void )
{
	thread_id h;
	int n = tls_rt_init();

	printf( "tls_shared_test: %d TLS module(s); offsets: program %d, library %d\n", n, tls_rt_module_offset( 1 ), tls_rt_module_offset( 2 ) );
	/* (3 with a C library that has __thread variables of its own) */
	report( n >= 2 && tls_rt_module_offset( 1 ) > 0, "two TLS modules (program + libtlstest.so)", 0 );
	run( 0 );
	h = spawn_thread( "tls_shared_2", ( void * )thread_entry, 0, 0, NULL );
	resume_thread( h );
	wait_for_thread( h );
	check( 0 );
	check( 1 );
	report( g_asR[0].gd != g_asR[1].gd, "the two threads have different blocks", 1 );
	printf( "tls_shared_test: %d passed, %d failed\n", g_nPass, g_nFail );
	return g_nFail != 0;
}
