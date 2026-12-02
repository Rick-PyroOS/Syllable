/*
 *  dbprintf_test: the test-dbprintf and test-dbprintf-copy services, for
 *  init_test's dbprintf tests (test images only).  A server linked with
 *  libserver_dbprintf (syllable_server()): its dbprintf() calls go to its
 *  own log, /var/log/services/<service>.log (libserver/dbprintf.cpp).
 *
 *  It prints, each line ending in the token init_test wrote to
 *  /tmp/init_test_dbprintf_token:
 *    "dbprintf-test early"       from a static constructor, before main()
 *    "dbprintf-test main"        from main()
 *    "<3>dbprintf-test level"    a level (err)
 *    "Warning: dbprintf-test warn"
 *    "dbprintf-test thread"      from a thread of its own
 *    libsyllable's "Error: Messenger::SendMessage..." (a message to a port
 *                                 that isn't there): a shared library's call
 *    "dbprintf-test child"       from a fork()ed child (not the service:
 *                                 the kernel log)
 *    "dbprintf-test burst N"     300 lines at once, 000-299 (faster than the
 *                                 ring empties: some go to the kernel log)
 *    "dbprintf-test done"
 *  then each line init_test writes to /tmp/init_test_dbprintf_say.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string>
#include <atheos/kdebug.h>
#include <atheos/threads.h>
#include <atheos/time.h>
#include <util/message.h>
#include <util/messenger.h>

static const char *TOKEN_FILE = "/tmp/init_test_dbprintf_token";
static const char *SAY_FILE = "/tmp/init_test_dbprintf_say";

static std::string read_file( const char *pzPath )
{
	std::string cText;
	FILE *psFile = fopen( pzPath, "r" );
	if( psFile == NULL )
		return cText;
	char zBuffer[512];
	size_t n;
	while( ( n = fread( zBuffer, 1, sizeof( zBuffer ), psFile ) ) > 0 )
		cText.append( zBuffer, n );
	fclose( psFile );
	while( !cText.empty() && ( cText[cText.size() - 1] == '\n' || cText[cText.size() - 1] == '\r' ) )
		cText.erase( cText.size() - 1 );
	return cText;
}

static char g_zToken[64];

/* Before main(): dbprintf() starts its sender from here */
struct Early
{
	Early()
	{
		std::string cToken = read_file( TOKEN_FILE );
		strncpy( g_zToken, cToken.c_str(), sizeof( g_zToken ) - 1 );
		dbprintf( "dbprintf-test early %s\n", g_zToken );
	}
};
static Early g_cEarly;

static int32 thread_entry( void * )
{
	dbprintf( "dbprintf-test thread %s\n", g_zToken );
	return 0;
}

int main()
{
	dbprintf( "dbprintf-test main %s\n", g_zToken );
	dbprintf( "<3>dbprintf-test level %s\n", g_zToken );
	dbprintf( "Warning: dbprintf-test warn %s\n", g_zToken );

	thread_id hThread = spawn_thread( "dbprintf_test_thread", (void *)thread_entry, NORMAL_PRIORITY, 0, NULL );
	resume_thread( hThread );
	wait_for_thread( hThread );

	/* libsyllable prints this one: no such port */
	os::Message cMsg( 1234 );
	os::Messenger( 1999999 ).SendMessage( &cMsg );

	pid_t nChild = fork();
	if( nChild == 0 )
	{
		dbprintf( "dbprintf-test child %s\n", g_zToken );
		_exit( 0 );
	}
	int nStatus;
	if( nChild > 0 )
		waitpid( nChild, &nStatus, 0 );

	for( int i = 0; i < 300; i++ )
		dbprintf( "dbprintf-test burst %s %03d\n", g_zToken, i );
	dbprintf( "dbprintf-test done %s\n", g_zToken );

	for( ;; )
	{
		std::string cSay = read_file( SAY_FILE );
		if( !cSay.empty() )
		{
			unlink( SAY_FILE );
			dbprintf( "%s\n", cSay.c_str() );
		}
		snooze( 100000 );
	}
	return 0;
}
