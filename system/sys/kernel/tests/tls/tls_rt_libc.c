/*
 * tls_rt_libc: the tls_rt.h interface over the C library's native TLS, so
 * that the phase 2 tests run on libc alone (step 4 of phase 3).  The C
 * library has already given every thread its TCB and static blocks, and it
 * provides ___tls_get_addr; this only reports them.  tls_rt_alloc() returns
 * the thread's own TCB, and tls_rt_set() keeps it (NULL included).
 */
#include <string.h>
#include <atheos/tld.h>
#include <atheos/image.h>
#include "tls_rt.h"

#define MAX_IMAGES	256

static int g_anModOffset[MAX_IMAGES + 1];
static int g_nStaticSize;

int tls_rt_init( void )
{
	image_tls_info sInfo;
	int i, n = 0;

	for ( i = 0; i < MAX_IMAGES; i++ )
	{
		if ( get_image_tls_info( i, &sInfo ) < 0 )
			continue;
		g_nStaticSize = sInfo.ti_static_size;
		if ( sInfo.ti_module_id <= 0 || sInfo.ti_module_id > MAX_IMAGES )
			continue;
		g_anModOffset[sInfo.ti_module_id] = sInfo.ti_static_offset;
		n++;
	}
	return n;
}

int tls_rt_alloc( TlsThread_s *t )
{
	void *tcb = NULL;

	if ( get_thread_area( &tcb ) < 0 || tcb == NULL )
		return -1;
	t->tcb = tcb;
	t->mem = NULL;
	return 0;
}

int tls_rt_set( void *tcb )
{
	void *own = NULL;

	get_thread_area( &own );
	return ( tcb == NULL || tcb == own ) ? 0 : -1;
}

void *tls_rt_tp( void )
{
	void *p;
	__asm__ __volatile__( "movl %%gs:0,%0" : "=r"( p ) );
	return p;
}

int tls_rt_static_size( void )
{
	return g_nStaticSize;
}

int tls_rt_module_offset( int module )
{
	return ( module > 0 && module <= MAX_IMAGES ) ? g_anModOffset[module] : 0;
}
