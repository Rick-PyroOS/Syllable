/*
 * tls_gs_old_test: a program without PT_TLS stays in the old TLD mode:
 * set_thread_area() is refused, and %gs:0 is still the thread id.
 *
 * With a C library built with __thread variables (errno) every process that
 * uses it is in TLS mode, and the C library has already given this thread a
 * TCB: then there is nothing to check, and the test says so.
 */

#include <stdio.h>
#include <atheos/threads.h>

#define NR_set_thread_area	228
#define NR_get_thread_area	229

int main( void )
{
	int r, nFail = 0;
	unsigned v;
	void *tcb = NULL;

	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_get_thread_area ), "b"( &tcb ) : "memory" );
	if ( tcb != NULL )
	{
		printf( "SKIP: the C library has PT_TLS (TCB %p): no process is in the old mode\n", tcb );
		printf( "tls_gs_old_test: 0 failed\n" );
		return 0;
	}

	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_set_thread_area ), "b"( 0x90000000 ) : "memory" );
	printf( "%s: set_thread_area() refused in a non-TLS process (%d)\n", r < 0 ? "PASS" : "FAIL", r );
	nFail += r >= 0;

	__asm__ __volatile__( "movl %%gs:0,%0" : "=r"( v ) );
	printf( "%s: %%gs:0 is the thread id (%u)\n", v == ( unsigned )get_thread_id( NULL ) ? "PASS" : "FAIL", v );
	nFail += v != ( unsigned )get_thread_id( NULL );

	printf( "tls_gs_old_test: %d failed\n", nFail );
	return nFail != 0;
}
