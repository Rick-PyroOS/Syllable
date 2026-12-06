/*
 * tls_static_test: phase 2 gate, the program's own __thread variables
 * (local-exec: %gs:-N, no relocations), built with the --enable-tls GCC.
 * Two threads, each with its own static TLS block from tls_rt.
 */
#include <stdio.h>
#include <atheos/threads.h>
#include "tls_rt.h"

__thread int s_init = 42;
__thread int s_bss;
__thread double s_aligned __attribute__(( aligned( 32 ) )) = 1.5;
__thread char s_str[16] = "thread-local";

typedef struct
{
	int set, init, bss, aligned_ok, str_ok, in_block, after_bump;
	void *tp, *addr;
} Result_s;

static Result_s g_asR[2];
static int g_nPass, g_nFail;

static void report( int ok, const char *what, int i )
{
	printf( "%s: thread %d: %s\n", ok ? "PASS" : "FAIL", i, what );
	ok ? g_nPass++ : g_nFail++;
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
	r->addr = &s_init;
	r->init = s_init;
	r->bss = s_bss;
	r->aligned_ok = s_aligned == 1.5 && ( ( unsigned )&s_aligned & 31 ) == 0;
	r->str_ok = s_str[0] == 't' && s_str[11] == 'l' && s_str[12] == 0;
	r->in_block = ( char * )&s_init < ( char * )r->tp && ( char * )&s_init >= ( char * )r->tp - tls_rt_static_size();
	s_init += 100 + i;
	s_bss = 5;
	r->after_bump = s_init;
	tls_rt_set( NULL );
}

static void check( int i )
{
	Result_s *r = &g_asR[i];

	report( r->set, "set_thread_area() accepted", i );
	printf( "  tp %p, &s_init %p, static size %d\n", r->tp, r->addr, tls_rt_static_size() );
	report( r->init == 42, "initialised __thread int (.tdata)", i );
	report( r->bss == 0, "zeroed __thread int (.tbss)", i );
	report( r->aligned_ok, "32-byte aligned __thread double", i );
	report( r->str_ok, "initialised __thread char array", i );
	report( r->in_block, "&s_init is in the static block below the TP", i );
	report( r->after_bump == 142 + i, "write and read back", i );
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

	printf( "tls_static_test: %d TLS module(s), module 1 static offset %d\n", n, tls_rt_module_offset( 1 ) );
	/* (n is 2 with a C library that has __thread variables of its own) */
	report( n >= 1 && tls_rt_module_offset( 1 ) > 0, "the program is TLS module 1 with a static block", 0 );
	run( 0 );
	h = spawn_thread( "tls_static_2", ( void * )thread_entry, 0, 0, NULL );
	resume_thread( h );
	wait_for_thread( h );
	check( 0 );
	check( 1 );
	report( g_asR[0].addr != g_asR[1].addr, "the two threads have different blocks", 1 );
	printf( "tls_static_test: %d passed, %d failed\n", g_nPass, g_nFail );
	return g_nFail != 0;
}
