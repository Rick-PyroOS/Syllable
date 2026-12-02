/*
 *  SyslogDemo's window (demo_window.h).  The logging itself is in
 *  LogWithServerLog() and LogWithSyslog(); the rest is an ordinary
 *  os::Window with a layout.
 */
#include <stdio.h>
#include <atheos/msgport.h>
#include <gui/layoutview.h>
#include <util/application.h>
#include <util/message.h>
#include <servers/libserver/log.h>
#include <servers/libserver/serverlog.h>

#include "demo_window.h"
#include "syslog_c.h"

using namespace os;

/* syslog's eight levels, in their order: the index is the level
   (SYSLOG_EMERG 0 ... SYSLOG_DEBUG 7 in <servers/libserver/log.h>, the
   same numbers as LOG_EMERG ... LOG_DEBUG in <syslog.h>) */
static const char *g_apzLevels[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };

DemoWindow::DemoWindow( const Rect &cFrame )
	: Window( cFrame, "syslog_demo", "Syslog Demo" ), m_nSent( 0 )
{
	LayoutView *pcLayout = new LayoutView( GetBounds(), "layout", NULL, CF_FOLLOW_ALL );
	VLayoutNode *pcRoot = new VLayoutNode( "root" );
	pcRoot->SetBorders( Rect( 8, 8, 8, 8 ) );

	/* Level: [notice v] */
	HLayoutNode *pcLevelLine = new HLayoutNode( "level_line", 0.0f );
	m_pcLevel = new DropdownMenu( Rect(), "level" );
	for( int i = SYSLOG_EMERG; i <= SYSLOG_DEBUG; i++ )
		m_pcLevel->AppendItem( g_apzLevels[i] );
	m_pcLevel->SetReadOnly( true );
	m_pcLevel->SetSelection( SYSLOG_NOTICE, false );
	m_pcLevel->SetMinPreferredSize( 10 );
	pcLevelLine->AddChild( new StringView( Rect(), "level_label", "Level:" ), 0.0f );
	pcLevelLine->AddChild( new HLayoutSpacer( "s1", 6.0f, 6.0f ) );
	pcLevelLine->AddChild( m_pcLevel, 0.0f );
	pcLevelLine->AddChild( new HLayoutSpacer( "s2" ) );
	pcRoot->AddChild( pcLevelLine );
	pcRoot->AddChild( new VLayoutSpacer( "s3", 6.0f, 6.0f ) );

	/* Message: [Hello from SyslogDemo         ] */
	HLayoutNode *pcTextLine = new HLayoutNode( "text_line", 0.0f );
	m_pcText = new TextView( Rect(), "text", "Hello from SyslogDemo" );
	m_pcText->SetMinPreferredSize( 36, 1 );
	pcTextLine->AddChild( new StringView( Rect(), "text_label", "Message:" ), 0.0f );
	pcTextLine->AddChild( new HLayoutSpacer( "s4", 6.0f, 6.0f ) );
	pcTextLine->AddChild( m_pcText, 1.0f );
	pcRoot->AddChild( pcTextLine );
	pcRoot->AddChild( new VLayoutSpacer( "s5", 8.0f, 8.0f ) );

	/* [Log with ServerLog] [Log with syslog()] */
	HLayoutNode *pcButtons = new HLayoutNode( "buttons", 0.0f );
	m_pcServerLog = new Button( Rect(), "serverlog", "Log with ServerLog", new Message( M_LOG_SERVERLOG ) );
	m_pcSyslog = new Button( Rect(), "syslog", "Log with syslog()", new Message( M_LOG_SYSLOG ) );
	pcButtons->AddChild( m_pcServerLog, 0.0f );
	pcButtons->AddChild( new HLayoutSpacer( "s6", 6.0f, 6.0f ) );
	pcButtons->AddChild( m_pcSyslog, 0.0f );
	pcButtons->AddChild( new HLayoutSpacer( "s7" ) );
	pcButtons->SameWidth( "serverlog", "syslog", NULL );
	pcRoot->AddChild( pcButtons );
	pcRoot->AddChild( new VLayoutSpacer( "s8", 8.0f, 8.0f ) );

	/* Where the last line went, its file, and how to read it */
	m_pcStatus = new StringView( Rect(), "status", "Pick a level, type a line, and press a button." );
	m_pcFile = new StringView( Rect(), "file", "" );
	m_pcCommand = new StringView( Rect(), "command", "" );
	m_pcStatus->SetMinPreferredSize( 60 );
	m_pcFile->SetMinPreferredSize( 60 );
	m_pcCommand->SetMinPreferredSize( 60 );
	pcRoot->AddChild( m_pcStatus, 0.0f );
	pcRoot->AddChild( m_pcFile, 0.0f );
	pcRoot->AddChild( m_pcCommand, 0.0f );
	pcRoot->AddChild( new VLayoutSpacer( "s9" ) );

	pcLayout->SetRoot( pcRoot );
	AddChild( pcLayout );
	SetDefaultButton( m_pcServerLog );
	SetFocusChild( m_pcText );
}

bool DemoWindow::OkToQuit()
{
	Application::GetInstance()->PostMessage( M_QUIT );
	return true;
}

void DemoWindow::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_LOG_SERVERLOG:
			LogWithServerLog();
			break;
		case M_LOG_SYSLOG:
			LogWithSyslog();
			break;
		default:
			Window::HandleMessage( pcMessage );
			break;
	}
}

void DemoWindow::SendNow( const std::string &cText )
{
	m_pcText->Set( cText.c_str() );
	PostMessage( M_LOG_SERVERLOG, this );
}

/*
 *  Way 1: os::ServerLog (C++, libserver).
 *
 *  ServerLog::LogFields( level, &fields, format, ... ) is printf() with a
 *  level and, optionally, extra named fields.  The line in
 *  /var/log/system.log and /var/log/services/app/syslogdemo.log looks like
 *
 *      2026-11-30 19:02:11.512 app/syslogdemo[312]? notice: Hello from SyslogDemo [uid=100 button=1]
 *
 *  - "app/syslogdemo": the tag (main.cpp sets it; it is also the default
 *    for a program called SyslogDemo)
 *  - "[312]?": the pid, and "?" because only this program vouches for the
 *    tag and pid (no service init runs is called app/syslogdemo)
 *  - "[uid=100 button=1]": the uid when it isn't root's, and the fields
 *
 *  ServerLog::Write() returns 1 when syslogserver couldn't take the line:
 *  it was written to stderr instead.
 */
void DemoWindow::LogWithServerLog()
{
	int nLevel = m_pcLevel->GetSelection();
	std::string cText = m_pcText->GetValue().AsString().c_str();

	m_nSent++;
	Message cFields;
	cFields.AddString( "button", "1" );		/* fields are strings: key=value in the line */

	/* The usual call: LogFields() (or Log() without fields), printf-style.
	   "%s", never the text itself as the format: a "%" in it would be read
	   as a conversion. */
	ServerLog::LogFields( nLevel, &cFields, "%s", cText.c_str() );

	/* Did it reach syslogserver?  LogFields() doesn't say; ask the way it
	   decides (its port is there).  A program that needs to know uses
	   ServerLog::Write( level, text, &fields ), which returns 0 or 1. */
	bool bDelivered = find_port( SYSLOG_SERVER_PORT ) >= 0;
	ShowResult( "ServerLog", ServerLog::GetTag(), nLevel, bDelivered );
}

/*
 *  Way 2: syslog() (plain C, libsyslog): syslog_c.c.  The same line, tag
 *  app/syslogdemo-c (openlog()'s ident), no fields (syslog() has none):
 *
 *      2026-11-30 19:02:14.020 app/syslogdemo-c[312]? notice: Hello from SyslogDemo [uid=100]
 */
void DemoWindow::LogWithSyslog()
{
	int nLevel = m_pcLevel->GetSelection();
	std::string cText = m_pcText->GetValue().AsString().c_str();

	m_nSent++;
	bool bDelivered = syslogdemo_c_send( nLevel, cText.c_str() ) != 0;
	ShowResult( "syslog()", SYSLOGDEMO_C_TAG, nLevel, bDelivered );
}

/* The status lines: where the line went, its file, the command to see it */
void DemoWindow::ShowResult( const char *pzHow, const std::string &cTag, int nLevel, bool bDelivered )
{
	char zStatus[256];
	const char *pzLevel = nLevel >= 0 && nLevel <= SYSLOG_DEBUG ? g_apzLevels[nLevel] : "info";
	if( bDelivered )
		snprintf( zStatus, sizeof( zStatus ), "Line %d: %s sent it to syslogserver at %s, tag %s.", m_nSent, pzHow, pzLevel,
				  cTag.c_str() );
	else
		snprintf( zStatus, sizeof( zStatus ), "Line %d: syslogserver isn't running: %s wrote it to stderr instead.", m_nSent,
				  pzHow );
	m_pcStatus->SetString( zStatus );

	/* log_tag_path(): where syslogserver keeps a tag's own file, under
	   /var/log ("app/syslogdemo" -> "services/app/syslogdemo.log") */
	m_pcFile->SetString( std::string( "File: " SYSLOG_DIR "/" ) + log_tag_path( cTag ) + " (and " SYSLOG_DIR "/system.log)" );
	m_pcCommand->SetString( "To read it: log --tag " + cTag );
}
