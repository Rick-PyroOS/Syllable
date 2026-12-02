/*
 *  libserver: a server's debug switch, and the debug lines it turns on.
 *
 *      SERVER_CALLED();                      "CALLED <function>"
 *      SERVER_TRACE( "got %d events\n", n );
 *
 *  Each is a test of one int while debugging is off, and with it on a
 *  dbprintf() at level debug ("<7>"), which libserver's dbprintf() puts in
 *  the service's log (/var/log/services/NAME.log; log --level debug --tag
 *  NAME).  Including this header also makes <atheos/kdebug.h>'s CALLED()
 *  SERVER_CALLED(), so a server's old CALLED() lines can stay in the code.
 *
 *  The switch is one per process, shared by the server and every add-on it
 *  loads (the word is in libsyllable, which they all link).  It starts on
 *  when either says so:
 *
 *    - the kernel command line has debug=LIST, LIST the service names
 *      separated by commas, or "all": debug=inputserver,appserver
 *    - the service file has "debug = true" (init then starts the service
 *      with SERVER_DEBUG=1 in its environment, and only that service)
 *
 *  and M_SERVER_SET_DEBUG turns it on or off while the server runs
 *  (service debug NAME on|off, os::ServiceManager::SetDebug()); that lasts
 *  until the process exits.  The service's name is INIT_SERVICE (init sets
 *  it): a server started by hand only matches debug=all.
 */
#ifndef __F_SERVERS_LIBSERVER_DEBUG_H__
#define __F_SERVERS_LIBSERVER_DEBUG_H__

#include <string.h>

/* What init sets for a service whose file has debug = true */
#define SERVER_DEBUG_ENV	"SERVER_DEBUG"
/* The kernel argument */
#define SERVER_DEBUG_ARG	"debug"

#ifdef __cplusplus
namespace os
{

/* The process's switch: 1 on, 0 off.  libsyllable (util/serverdebug.cpp)
   has it; its first call decides the start value (SERVER_DEBUG, then the
   kernel's debug= list against INIT_SERVICE).  The pointer never changes. */
volatile int *server_debug_word();

class Message;

/* M_SERVER_SET_DEBUG, for any server whatever its base class (libserver;
   os::ServerCore and server_handle_control() call it): sets the switch if
   the message has "debug" (bool) and replies "error" 0 and "debug" (the
   switch now).  Returns false for any other message.  *pbChanged (may be
   NULL): the message set it. */
bool server_handle_debug( Message *pcMessage, bool *pbChanged = 0 );

/* Per source file: the word's address, once known */
static volatile int *s_pnServerDebugWord = NULL;

inline bool server_debug_enabled()
{
	if( s_pnServerDebugWord == NULL )
		s_pnServerDebugWord = server_debug_word();
	return *s_pnServerDebugWord != 0;
}

inline void server_set_debug( bool bOn )
{
	if( s_pnServerDebugWord == NULL )
		s_pnServerDebugWord = server_debug_word();
	*s_pnServerDebugWord = bOn ? 1 : 0;
}

/* SERVER_DEBUG's value: 1, true, yes, on (any case) turn it on */
inline bool server_debug_value_on( const char *pzValue )
{
	if( pzValue == NULL )
		return false;
	static const char *const apzOn[] = { "1", "true", "yes", "on" };
	for( unsigned i = 0; i < sizeof( apzOn ) / sizeof( apzOn[0] ); i++ )
	{
		const char *a = pzValue, *b = apzOn[i];
		while( *a != '\0' && *b != '\0' && ( *a | 0x20 ) == *b )
			a++, b++;
		if( *a == '\0' && *b == '\0' )
			return true;
	}
	return false;
}

/* True if the kernel arguments pzArgs (space separated name=value, as
   get_system_info()'s zKernelBootParams has them) have debug=LIST and LIST
   (comma separated) names pzName or "all".  Every debug= counts. */
inline bool server_debug_arg_matches( const char *pzArgs, const char *pzName )
{
	if( pzArgs == NULL )
		return false;
	if( pzName == NULL )
		pzName = "";
	const size_t nArgLen = strlen( SERVER_DEBUG_ARG );
	const size_t nNameLen = strlen( pzName );
	const char *p = pzArgs;
	while( *p != '\0' )
	{
		while( *p == ' ' || *p == '\t' || *p == '\n' )
			p++;
		const char *pzEnd = p;
		while( *pzEnd != '\0' && *pzEnd != ' ' && *pzEnd != '\t' && *pzEnd != '\n' )
			pzEnd++;
		if( (size_t)( pzEnd - p ) > nArgLen && strncmp( p, SERVER_DEBUG_ARG, nArgLen ) == 0 && p[nArgLen] == '=' )
		{
			const char *q = p + nArgLen + 1;
			while( q < pzEnd )
			{
				const char *pzComma = q;
				while( pzComma < pzEnd && *pzComma != ',' )
					pzComma++;
				size_t nLen = pzComma - q;
				if( ( nLen == 3 && strncmp( q, "all", 3 ) == 0 ) ||
					( nLen == nNameLen && nLen > 0 && strncmp( q, pzName, nLen ) == 0 ) )
					return true;
				q = pzComma + 1;
			}
		}
		p = pzEnd;
	}
	return false;
}

}
#endif

#ifndef __SERVER_DEBUG_NO_KDEBUG
#include <atheos/kdebug.h>

#define SERVER_CALLED() \
	do { if( os::server_debug_enabled() ) dbprintf( "<7>CALLED %s\n", __PRETTY_FUNCTION__ ); } while( 0 )
/* fmt: a string literal */
#define SERVER_TRACE( fmt, ... ) \
	do { if( os::server_debug_enabled() ) dbprintf( "<7>" fmt, ##__VA_ARGS__ ); } while( 0 )

/* <atheos/kdebug.h>'s CALLED() always prints; this one only when debugging */
#undef CALLED
#define CALLED() SERVER_CALLED()
#endif

#endif /* __F_SERVERS_LIBSERVER_DEBUG_H__ */
