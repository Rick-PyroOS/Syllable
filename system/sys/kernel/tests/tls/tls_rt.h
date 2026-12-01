/*
 * tls_rt: the minimal, test-only TLS runtime for the phase 2 tests: what the
 * C library will do once it supports native TLS.  It asks the kernel for the
 * static TLS layout (get_image_tls_info), builds one thread's static TLS
 * blocks and TCB (i386 variant II: blocks below the thread pointer), installs
 * it with set_thread_area(), and provides ___tls_get_addr/__tls_get_addr for
 * the dynamic models (static modules only).
 */
#ifndef TLS_RT_H
#define TLS_RT_H

typedef struct
{
	void *tcb;		/* the thread pointer (TCB address) */
	void *mem;		/* what was malloc()ed for it */
} TlsThread_s;

/* Read the layout (once per process); returns the number of TLS modules or < 0 */
int tls_rt_init( void );
/* Build this thread's blocks + TCB (does not install it) */
int tls_rt_alloc( TlsThread_s *t );
/* set_thread_area( t->tcb ), or NULL to go back to the old TLD */
int tls_rt_set( void *tcb );
void *tls_rt_tp( void );		/* %gs:0 */
int tls_rt_static_size( void );
int tls_rt_module_offset( int module );	/* static offset of module, 0 if none */

#endif
