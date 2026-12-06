/* The library tls_libc_dlopen_test loads with load_library() after exec: no
   static TLS block, so every access goes through ___tls_get_addr and the
   thread's DTV (general and local dynamic, -fPIC). */

__thread int dyn_gd = 21;
static __thread int dyn_ld = 22;
__thread char dyn_big[3000] = "dynamic";
__thread double dyn_aligned __attribute__(( aligned( 64 ) )) = 2.5;
__thread int dyn_bss[8];

int *dyn_gd_addr( void ) { return &dyn_gd; }
int *dyn_ld_addr( void ) { return &dyn_ld; }
void *dyn_aligned_addr( void ) { return &dyn_aligned; }

int dyn_sum( void )
{
	return dyn_gd + dyn_ld + dyn_bss[0] + dyn_bss[7] + ( dyn_big[0] == 'd' ) + ( dyn_aligned == 2.5 );
}

void dyn_bump( int n )
{
	dyn_gd += n;
	dyn_ld += n;
	dyn_bss[7] += n;
}
