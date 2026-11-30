/*
 *  libsyslog: openlog(), syslog(), vsyslog(), closelog() and setlogmask()
 *  for Syllable, sending each message to syslogserver (l:syslog_server) as
 *  SYSLOG_WRITE (<servers/libserver/log.h>).
 *
 *  glibc's own syslog() writes to the /dev/log socket, and Syllable has no
 *  AF_UNIX sockets, so its messages go nowhere.  glibc is built with the
 *  toolchain (into its sysroot), not with this tree, so instead of changing
 *  it this is a static library a program links before libc (-lsyslog): its
 *  definitions are the program's, and the program's calls come here.  Ported
 *  daemons need no source changes, only -lsyslog on the link line.  When
 *  glibc is next rebuilt, this file can go into it as
 *  sysdeps/unix/sysv/syllable/syslog.c.
 *
 *  C, no libsyllable: the message is flattened here in os::Message's own
 *  layout (libsyllable/util/message.cpp, Flatten()), which os::Looper reads.
 *  init_test checks that os::Message reads it back
 *  (syllable_syslog_flatten()).
 *
 *  Never blocks: a full port, or no syslogserver, and the line goes to
 *  stderr instead when the program runs under init (its stderr is init's
 *  log pipe; "<N>" gives the level) or asked for LOG_CONS or LOG_PERROR;
 *  otherwise it is dropped, as glibc drops it with no syslogd.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <syslog.h>
#include <atheos/types.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/time.h>

/* The same numbers as <servers/libserver/log.h> and <util/typecodes.h>
   (C can't include those) */
#define SYSLOG_PORT_NAME	"l:syslog_server"
#define SYSLOG_WRITE_CODE	2000000400
#define SYSLOG_MAX_TEXT		2048
#define MSG_T_INT32			4
#define MSG_T_INT64			5
#define MSG_T_STRING		9
#define MSG_WAS_DELIVERED	0x04

/* os::Message::DataArray_s and Chunk_s, as GCC lays them out for i586 */
struct msg_array
{
	void *psNext;
	int nMaxSize;
	int nCurSize;
	int nChunkSize;			/* fixed size elements: their size; 0: each has a Chunk_s */
	int nCount;
	int nTypeCode;
	uint8 nNameLength;
};
typedef char msg_array_is_28_bytes[ sizeof( struct msg_array ) == 28 ? 1 : -1 ];

static char g_zIdent[64];
static int g_nOptions = 0;
static int g_nFacility = LOG_USER;
static int g_nMask = 0xff;
static port_id g_hPort = -1;
/* The pid init and kill() know the program by: getpid() on its main
   thread, taken when the library is loaded (getpid() on another thread
   gives another number on Syllable) */
static int g_nPid = -1;
static void take_pid( void ) __attribute__ ((constructor));
static void take_pid( void )
{
	g_nPid = getpid();
}

static int add_field( uint8 *pBuffer, int nPos, int nMax, const char *pzName, int nType, const void *pData, int nSize,
					  int bVariable )
{
	struct msg_array sArray;
	int nNameLen = strlen( pzName );
	int nTotal = sizeof( sArray ) + nNameLen + ( bVariable ? 4 : 0 ) + nSize;
	if( nPos < 0 || nPos + nTotal > nMax )
		return -1;
	memset( &sArray, 0, sizeof( sArray ) );
	sArray.nMaxSize = nTotal;
	sArray.nCurSize = nTotal;
	sArray.nChunkSize = bVariable ? 0 : nSize;
	sArray.nCount = 1;
	sArray.nTypeCode = nType;
	sArray.nNameLength = nNameLen;
	memcpy( pBuffer + nPos, &sArray, sizeof( sArray ) );
	nPos += sizeof( sArray );
	memcpy( pBuffer + nPos, pzName, nNameLen );
	nPos += nNameLen;
	if( bVariable )
	{
		memcpy( pBuffer + nPos, &nSize, 4 );
		nPos += 4;
	}
	memcpy( pBuffer + nPos, pData, nSize );
	return nPos + nSize;
}

/* A flattened SYSLOG_WRITE message in pBuffer (nMax bytes).  Returns its
   size, or -1 if it doesn't fit.  Not static: init_test reads it back with
   os::Message. */
int syllable_syslog_flatten( uint8 *pBuffer, int nMax, int nLevel, const char *pzTag, const char *pzText, int nPid,
							 int nUid, bigtime_t nTime )
{
	int32 anHeader[7];
	int nPos = sizeof( anHeader );
	if( nMax < nPos )
		return -1;
	nPos = add_field( pBuffer, nPos, nMax, "level", MSG_T_INT32, &nLevel, 4, 0 );
	nPos = add_field( pBuffer, nPos, nMax, "tag", MSG_T_STRING, pzTag, strlen( pzTag ) + 1, 1 );
	nPos = add_field( pBuffer, nPos, nMax, "text", MSG_T_STRING, pzText, strlen( pzText ) + 1, 1 );
	nPos = add_field( pBuffer, nPos, nMax, "pid", MSG_T_INT32, &nPid, 4, 0 );
	nPos = add_field( pBuffer, nPos, nMax, "uid", MSG_T_INT32, &nUid, 4, 0 );
	nPos = add_field( pBuffer, nPos, nMax, "time", MSG_T_INT64, &nTime, 8, 0 );
	if( nPos < 0 )
		return -1;
	anHeader[0] = nPos;					/* size */
	anHeader[1] = SYSLOG_WRITE_CODE;	/* code */
	anHeader[2] = -1;					/* target: the looper's default handler */
	anHeader[3] = -1;					/* reply token */
	anHeader[4] = -1;					/* reply port: none */
	anHeader[5] = get_process_id( NULL );
	anHeader[6] = MSG_WAS_DELIVERED;
	memcpy( pBuffer, anHeader, sizeof( anHeader ) );
	return nPos;
}

/* 0: sent; -1: no syslogserver, or its port is full */
static int send_record( int nLevel, const char *pzTag, const char *pzText )
{
	uint8 anBuffer[sizeof( int32 ) * 7 + 6 * ( sizeof( struct msg_array ) + 8 ) + 128 + SYSLOG_MAX_TEXT + 64];
	port_info sInfo;
	int nSize;

	if( g_hPort < 0 || get_port_info( g_hPort, &sInfo ) < 0 )
	{
		g_hPort = find_port( SYSLOG_PORT_NAME );
		if( g_hPort < 0 || get_port_info( g_hPort, &sInfo ) < 0 )
		{
			g_hPort = -1;
			return -1;
		}
	}
	if( sInfo.pi_cur_count >= sInfo.pi_max_count )
		return -1;
	nSize = syllable_syslog_flatten( anBuffer, sizeof( anBuffer ), nLevel, pzTag, pzText, g_nPid >= 0 ? g_nPid : getpid(), getuid(),
									 get_real_time() );
	if( nSize < 0 )
		return -1;
	if( send_msg( g_hPort, SYSLOG_WRITE_CODE, anBuffer, nSize ) < 0 )
	{
		g_hPort = -1;
		return -1;
	}
	return 0;
}

/* The tag: openlog()'s ident, else the program's name */
static const char *tag( void )
{
	extern char *program_invocation_short_name;
	if( g_zIdent[0] != '\0' )
		return g_zIdent;
	if( program_invocation_short_name != NULL && program_invocation_short_name[0] != '\0' )
		return program_invocation_short_name;
	return "syslog";
}

void openlog( const char *pzIdent, int nOptions, int nFacility )
{
	g_zIdent[0] = '\0';
	if( pzIdent != NULL )
	{
		strncpy( g_zIdent, pzIdent, sizeof( g_zIdent ) - 1 );
		g_zIdent[sizeof( g_zIdent ) - 1] = '\0';
	}
	g_nOptions = nOptions;
	if( nFacility != 0 )
		g_nFacility = nFacility & LOG_FACMASK;
	if( nOptions & LOG_NDELAY )
		g_hPort = find_port( SYSLOG_PORT_NAME );
}

void closelog( void )
{
	g_hPort = -1;
	g_zIdent[0] = '\0';
	g_nOptions = 0;
	g_nFacility = LOG_USER;
}

int setlogmask( int nMask )
{
	int nOld = g_nMask;
	if( nMask != 0 )
		g_nMask = nMask;
	return nOld;
}

void vsyslog( int nPriority, const char *pzFormat, va_list hArgs )
{
	int nSaved = errno;
	int nLevel = LOG_PRI( nPriority );
	char zFormat[512], zText[SYSLOG_MAX_TEXT];
	const char *s;
	size_t n = 0;
	const char *pzService, *pzServicePid;
	int bUnderInit, bService;

	if( ( LOG_MASK( nLevel ) & g_nMask ) == 0 || pzFormat == NULL )
		return;

	/* %m: strerror( errno ) */
	for( s = pzFormat; *s != '\0' && n < sizeof( zFormat ) - 1; s++ )
	{
		if( s[0] == '%' && s[1] == 'm' )
		{
			const char *pzError = strerror( nSaved );
			for( ; *pzError != '\0' && n < sizeof( zFormat ) - 1; pzError++ )
				zFormat[n++] = *pzError == '%' ? ' ' : *pzError;
			s++;
		}
		else if( s[0] == '%' && s[1] == '%' )
		{
			if( n < sizeof( zFormat ) - 2 )
			{
				zFormat[n++] = '%';
				zFormat[n++] = '%';
			}
			s++;
		}
		else
			zFormat[n++] = *s;
	}
	zFormat[n] = '\0';
	vsnprintf( zText, sizeof( zText ), zFormat, hArgs );
	n = strlen( zText );
	while( n > 0 && zText[n - 1] == '\n' )
		zText[--n] = '\0';

	/* Under init: INIT_SERVICE is set, for the service and for whatever
	   it starts (they inherit it).  Their stderr is most likely the
	   service's log pipe, where "<N>" gives the level; a program that
	   isn't the service itself (INIT_SERVICE_PID isn't its pid) puts its
	   ident in the text, as the line goes in under the service's tag. */
	pzService = getenv( "INIT_SERVICE" );
	pzServicePid = getenv( "INIT_SERVICE_PID" );
	bUnderInit = pzService != NULL && pzService[0] != '\0' && !isatty( 2 );
	bService = bUnderInit && ( pzServicePid == NULL || pzServicePid[0] == '\0' || atoi( pzServicePid ) == g_nPid );
	if( send_record( nLevel, tag(), zText ) < 0 && ( bUnderInit || ( g_nOptions & LOG_CONS ) ) &&
		!( g_nOptions & LOG_PERROR ) )
	{
		if( bService )
			fprintf( stderr, "<%d>%s\n", nLevel, zText );
		else if( bUnderInit )
			fprintf( stderr, "<%d>%s: %s\n", nLevel, tag(), zText );
		else
			fprintf( stderr, "%s: %s\n", tag(), zText );
	}
	if( g_nOptions & LOG_PERROR )
		fprintf( stderr, "%s: %s\n", tag(), zText );
	errno = nSaved;
}

void syslog( int nPriority, const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsyslog( nPriority, pzFormat, hArgs );
	va_end( hArgs );
}

/* What -D_FORTIFY_SOURCE builds call */
void __vsyslog_chk( int nPriority, int nFlag, const char *pzFormat, va_list hArgs )
{
	(void)nFlag;
	vsyslog( nPriority, pzFormat, hArgs );
}

void __syslog_chk( int nPriority, int nFlag, const char *pzFormat, ... )
{
	va_list hArgs;
	(void)nFlag;
	va_start( hArgs, pzFormat );
	vsyslog( nPriority, pzFormat, hArgs );
	va_end( hArgs );
}
