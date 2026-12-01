/*
 * tls_gs_old_test: a program without PT_TLS stays in the old TLD mode:
 * set_thread_area() is refused, and %gs:0 is still the thread id.
 */

#include <stdio.h>
#include <atheos/threads.h>

#define NR_set_thread_area	228

int main( void )
{
	int r, nFail = 0;
	unsigned v;

	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_set_thread_area ), "b"( 0x90000000 ) : "memory" );
	printf( "%s: set_thread_area() refused in a non-TLS process (%d)\n", r < 0 ? "PASS" : "FAIL", r );
	nFail += r >= 0;

	__asm__ __volatile__( "movl %%gs:0,%0" : "=r"( v ) );
	printf( "%s: %%gs:0 is the thread id (%u)\n", v == ( unsigned )get_thread_id( NULL ) ? "PASS" : "FAIL", v );
	nFail += v != ( unsigned )get_thread_id( NULL );

	printf( "tls_gs_old_test: %d failed\n", nFail );
	return nFail != 0;
}
