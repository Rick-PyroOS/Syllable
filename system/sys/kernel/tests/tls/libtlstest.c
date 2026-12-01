/* The shared half of tls_shared_test: TLS used from a -fPIC library with
   the general-dynamic (DTPMOD32 + DTPOFF32), local-dynamic (DTPMOD32 against
   the library itself) and initial-exec (TPOFF) models. */

__thread int lib_gd = 7;
static __thread int lib_ld = 9;
__thread int lib_ie __attribute__(( tls_model( "initial-exec" ) )) = 11;
__thread int lib_bss[4];

int *lib_gd_addr( void ) { return &lib_gd; }
int *lib_ld_addr( void ) { return &lib_ld; }
int *lib_ie_addr( void ) { return &lib_ie; }
int *lib_bss_addr( void ) { return lib_bss; }

int lib_sum( void )
{
	return lib_gd + lib_ld + lib_ie + lib_bss[0] + lib_bss[3];
}

void lib_bump( void )
{
	lib_gd++;
	lib_ld++;
	lib_ie++;
	lib_bss[3]++;
}
