#include <stdlib.h>
#include <string.h>
#include <atheos/tld.h>
#include <atheos/image.h>
#include "tls_rt.h"

#define NR_set_thread_area	228
#define NR_get_image_tls_info	230
#define MAX_IMAGES		256

static int g_anModOffset[MAX_IMAGES + 1];
static void *g_apInit[MAX_IMAGES + 1];
static unsigned g_anInitSize[MAX_IMAGES + 1];
static unsigned g_anBlockSize[MAX_IMAGES + 1];
static unsigned g_nStaticSize, g_nStaticAlign;

static inline int sc2( int nr, unsigned a, unsigned b )
{
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( nr ), "b"( a ), "c"( b ) : "memory" );
	return r;
}

int tls_rt_init( void )
{
	image_tls_info sInfo;
	int i, n = 0;

	for ( i = 0; i < MAX_IMAGES; i++ )
	{
		if ( sc2( NR_get_image_tls_info, i, ( unsigned )&sInfo ) < 0 )
			continue;
		g_nStaticSize = sInfo.ti_static_size;
		g_nStaticAlign = sInfo.ti_static_align;
		if ( sInfo.ti_module_id <= 0 || sInfo.ti_module_id > MAX_IMAGES )
			continue;
		g_anModOffset[sInfo.ti_module_id] = sInfo.ti_static_offset;
		g_apInit[sInfo.ti_module_id] = sInfo.ti_init_image;
		g_anInitSize[sInfo.ti_module_id] = sInfo.ti_init_size;
		g_anBlockSize[sInfo.ti_module_id] = sInfo.ti_block_size;
		n++;
	}
	if ( g_nStaticAlign < 16 )
		g_nStaticAlign = 16;
	return n;
}

int tls_rt_alloc( TlsThread_s *t )
{
	unsigned nBelow = ( g_nStaticSize + g_nStaticAlign - 1 ) & ~( g_nStaticAlign - 1 );
	unsigned char *mem = malloc( nBelow + TLD_SIZE + g_nStaticAlign );
	unsigned char *tp;
	unsigned tld_base, self;
	int m;

	if ( mem == NULL )
		return -1;
	tp = ( unsigned char * )( ( ( unsigned )mem + nBelow + g_nStaticAlign - 1 ) & ~( g_nStaticAlign - 1 ) );
	memset( mem, 0, tp - mem );
	for ( m = 1; m <= MAX_IMAGES; m++ )
	{
		if ( g_anModOffset[m] == 0 )
			continue;
		memcpy( tp - g_anModOffset[m], g_apInit[m], g_anInitSize[m] );
		memset( tp - g_anModOffset[m] + g_anInitSize[m], 0, g_anBlockSize[m] - g_anInitSize[m] );
	}
	/* The TCB: a copy of this thread's old TLD (so that the C library's
	   %gs:TLD_ERRNO_ADDR etc. keep working), with the self pointer at 0 */
	__asm__ __volatile__( "movl %%gs:16,%0" : "=r"( tld_base ) );
	memcpy( tp, ( void * )tld_base, TLD_SIZE );
	self = ( unsigned )tp;
	memcpy( tp, &self, 4 );
	t->tcb = tp;
	t->mem = mem;
	return 0;
}

int tls_rt_set( void *tcb )
{
	int r;
	__asm__ __volatile__( "int $0x80" : "=a"( r ) : "0"( NR_set_thread_area ), "b"( tcb ) : "memory" );
	return r;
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

/* The dynamic-model entry points (GNU i386 ABI); static modules only */
typedef struct
{
	unsigned long ti_module;
	unsigned long ti_offset;
} tls_index;

void *__tls_get_addr( tls_index *ti )
{
	return ( char * )tls_rt_tp() - g_anModOffset[ti->ti_module] + ti->ti_offset;
}

__attribute__(( regparm( 1 ) )) void *___tls_get_addr( tls_index *ti )
{
	return ( char * )tls_rt_tp() - g_anModOffset[ti->ti_module] + ti->ti_offset;
}
