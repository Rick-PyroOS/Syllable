/*
 *  SyslogDemo: how an application logs to the system log (syslogserver).
 *  README.md explains the three ways to log and how to read the log; this
 *  program shows the first two:
 *
 *  1. os::ServerLog (C++; libserver, <servers/libserver/serverlog.h>):
 *     demo_window.cpp's LogWithServerLog(), and run_selftest() below
 *  2. syslog() (plain C; libsyslog, <syslog.h>): syslog_c.c
 *
 *  Run it from the Demos menu, or:
 *
 *      SyslogDemo                  the window
 *      SyslogDemo --send TEXT      the window, logging TEXT at once
 *      SyslogDemo --selftest [ID]  no window: one line per level each way,
 *                                  with ID in them, then exit (0: syslogserver
 *                                  took them; 1: it isn't running)
 *
 *  and look:
 *
 *      log --tag app/syslogdemo        ServerLog's lines
 *      log --tag app/syslogdemo-c      syslog()'s
 *      log --tag app/ -n 20            every application's, the last 20
 */
#include <stdio.h>
#include <string.h>
#include <string>
#include <atheos/msgport.h>
#include <atheos/time.h>
#include <util/application.h>
#include <util/message.h>
#include <servers/libserver/log.h>
#include <servers/libserver/serverlog.h>

#include "demo_window.h"
#include "syslog_c.h"

using namespace os;

/* The tag for ServerLog's lines.  "app/<name>" is the convention for
   applications ("session/<name>" will be for the user's session services,
   and a service init runs is tagged with its service name).  The "/" makes
   a folder in /var/log/services: this one's file is
   /var/log/services/app/syslogdemo.log. */
static const char *TAG = "app/syslogdemo";

class DemoApplication : public Application
{
public:
	DemoApplication( const std::string &cSend ) : Application( "application/x-vnd-Syllable-SyslogDemo" )
	{
		m_pcWindow = new DemoWindow( Rect( 0, 0, 499, 219 ) );
		m_pcWindow->CenterInScreen();
		m_pcWindow->Show();
		m_pcWindow->MakeFocus();
		if( !cSend.empty() )
		{
			m_pcWindow->Lock();
			m_pcWindow->SendNow( cSend );
			m_pcWindow->Unlock();
		}
	}

private:
	DemoWindow *m_pcWindow;
};

/*
 *  --selftest: the same calls as the window's buttons, without a window,
 *  so the tests (sb init-test) can check where each line lands.
 */
static int run_selftest( const char *pzId )
{
	static const char *apzLevel[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };
	bool bUp = find_port( SYSLOG_SERVER_PORT ) >= 0;
	int nToStderr = 0;

	printf( "selftest %s: tag %s, syslogserver %s\n", pzId, ServerLog::GetTag().c_str(), bUp ? "running" : "not running" );

	/* ServerLog::Write( level, text ): the text as it is (no format), and
	   where it went: 0 syslogserver, 1 stderr */
	for( int nLevel = SYSLOG_EMERG; nLevel <= SYSLOG_DEBUG; nLevel++ )
	{
		std::string cText = std::string( "selftest serverlog " ) + apzLevel[nLevel] + " " + pzId;
		nToStderr += ServerLog::Write( nLevel, cText );
	}

	/* ServerLog::Log( level, format, ... ): printf-style */
	ServerLog::Log( SYSLOG_INFO, "selftest serverlog format %d+%d=%d %s", 2, 2, 4, pzId );

	/* ServerLog::LogFields( level, &fields, format, ... ): with named
	   fields (strings), written after the text as [key=value ...] */
	Message cFields;
	cFields.AddString( "fruit", "apple" );
	cFields.AddString( "count", "3" );
	ServerLog::LogFields( SYSLOG_NOTICE, &cFields, "selftest serverlog fields %s", pzId );

	/* syslog(), from C (syslog_c.c) */
	int nSyslog = syslogdemo_c_selftest( pzId );

	printf( "selftest %s: serverlog 10 lines (%d to stderr), syslog %d lines\n", pzId, nToStderr, nSyslog );
	return bUp && nToStderr == 0 ? 0 : 1;
}

int main( int argc, char **argv )
{
	/* Without SetTag(), ServerLog's tag would be "app/" and the program's
	   name in lower case: "app/syslogdemo" for SyslogDemo too.  Setting it
	   keeps the tag the same if the program is renamed.  (A service init
	   runs always gets its service name, whatever SetTag() says.) */
	std::string cDefault = ServerLog::GetTag();
	ServerLog::SetTag( TAG );

	if( argc >= 2 && strcmp( argv[1], "--selftest" ) == 0 )
	{
		char zId[32];
		if( argc >= 3 )
			snprintf( zId, sizeof( zId ), "%s", argv[2] );
		else
			snprintf( zId, sizeof( zId ), "t%lld", (long long)( get_real_time() / 1000 ) );
		printf( "selftest %s: default tag %s\n", zId, cDefault.c_str() );
		syslogdemo_c_open();
		int nStatus = run_selftest( zId );
		syslogdemo_c_close();
		return nStatus;
	}

	std::string cSend;
	if( argc >= 3 && strcmp( argv[1], "--send" ) == 0 )
		cSend = argv[2];

	/* openlog() once for the whole program: the window's syslog() button
	   uses it */
	syslogdemo_c_open();
	DemoApplication *pcApp = new DemoApplication( cSend );
	pcApp->Run();
	syslogdemo_c_close();
	return 0;
}
