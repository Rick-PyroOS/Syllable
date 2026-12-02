/*
 *  Services: start, stop and configure the services init_server runs
 *  (see services_window.h)
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <vector>
#include <atheos/msgport.h>
#include <gui/layoutview.h>
#include <gui/frameview.h>
#include <gui/requesters.h>
#include <util/application.h>
#include <util/messenger.h>
#include <util/invoker.h>

#include <servers/libserver/log.h>

#include "services_window.h"

using namespace os;

enum
{
	M_SELECTION = 1,
	M_START,
	M_STOP,
	M_RESTART,
	M_ENABLED,
	M_RESTART_POLICY,
	M_STOP_ANSWER,			/* the "stop its dependents too?" alert */
	M_RESTART_ANSWER,		/* the "restart a system service?" alert */
	M_ALERT_CLOSED			/* an error alert's OK */
};

enum { LOG_TIMER = 1 };
static const bigtime_t LOG_INTERVAL = 1000000;		/* how often the log file is checked */
static const off_t LOG_TAIL_BYTES = 16384;			/* how much of the log is shown */
static const int LOG_TAIL_LINES = 200;				/* ... of init's, at first */

static const char *g_apzRestart[] = { "always", "on-failure", "never" };

static std::string to_string( int nValue )
{
	char zBuffer[16];
	sprintf( zBuffer, "%d", nValue );
	return zBuffer;
}

/* A "Label:  value" line for the details pane; returns the value */
static StringView *add_field( VLayoutNode *pcParent, const char *pzLabel )
{
	HLayoutNode *pcLine = new HLayoutNode( std::string( "line_" ) + pzLabel );		/* weight 1: a VLayoutNode whose children all weigh 0 lays them out at no size */
	StringView *pcLabel = new StringView( Rect(), std::string( "label_" ) + pzLabel, pzLabel );
	pcLabel->SetMinPreferredSize( 11 );
	pcLabel->SetMaxPreferredSize( 11 );
	StringView *pcValue = new StringView( Rect(), std::string( "value_" ) + pzLabel, "" );
	pcValue->SetMinPreferredSize( 48 );
	pcValue->SetMaxPreferredSize( 200 );
	pcLine->AddChild( pcLabel, 0.0f );
	pcLine->AddChild( pcValue, 1.0f );
	pcParent->AddChild( pcLine );
	return pcValue;
}

static std::string state_text( const ServiceInfo &cInfo )
{
	std::string cText = cInfo.GetStateName();
	if( cInfo.m_nState == ServiceInfo::STOPPED && !cInfo.m_bEnabled )
		cText += " (disabled)";
	else if( !cInfo.m_cReason.empty() && cInfo.m_nState != ServiceInfo::READY && cInfo.m_nState != ServiceInfo::STARTING )
		cText += " (" + cInfo.m_cReason + ")";
	return cText;
}

static std::string exit_text( int nLastExit )
{
	if( nLastExit < 0 )
		return "signal " + to_string( -nLastExit );
	return "status " + to_string( nLastExit );
}

ServicesWindow::ServicesWindow( const Rect &cFrame )
	: Window( cFrame, "services_window", "Services" ),
	  m_pcManager( ServiceManager::Get() ), m_bInit( false ), m_bWatching( false ), m_nLogSize( -1 ), m_nLogTime( 0 ), m_nLogSeq( 0 )
{
	LayoutView *pcLayout = new LayoutView( GetBounds(), "layout", NULL, CF_FOLLOW_ALL );
	VLayoutNode *pcRoot = new VLayoutNode( "root" );
	pcRoot->SetBorders( Rect( 8, 8, 8, 8 ) );

	/* The list */
	m_pcList = new ListView( Rect(), "services", ListView::F_RENDER_BORDER | ListView::F_NO_AUTO_SORT, CF_FOLLOW_ALL );
	m_pcList->InsertColumn( "Service", 130 );
	m_pcList->InsertColumn( "State", 250 );
	m_pcList->InsertColumn( "PID", 60 );
	m_pcList->InsertColumn( "Restarts", 70 );
	m_pcList->SetSelChangeMsg( new Message( M_SELECTION ) );
	m_pcList->SetTarget( this );
	pcRoot->AddChild( m_pcList, 1.0f );

	/* Start, Stop, Restart */
	HLayoutNode *pcButtons = new HLayoutNode( "buttons", 0.0f );
	pcButtons->SetBorders( Rect( 0, 6, 0, 6 ) );
	m_pcStart = new Button( Rect(), "start", "Start", new Message( M_START ) );
	m_pcStop = new Button( Rect(), "stop", "Stop", new Message( M_STOP ) );
	m_pcRestart = new Button( Rect(), "restart", "Restart", new Message( M_RESTART ) );
	pcButtons->AddChild( m_pcStart, 0.0f );
	pcButtons->AddChild( new HLayoutSpacer( "s1", 6.0f, 6.0f ) );
	pcButtons->AddChild( m_pcStop, 0.0f );
	pcButtons->AddChild( new HLayoutSpacer( "s2", 6.0f, 6.0f ) );
	pcButtons->AddChild( m_pcRestart, 0.0f );
	pcButtons->AddChild( new HLayoutSpacer( "s3" ) );
	pcButtons->SameWidth( "start", "stop", "restart", NULL );
	pcRoot->AddChild( pcButtons );

	/* Details */
	FrameView *pcDetailsFrame = new FrameView( GetBounds(), "details_frame", "Details", CF_FOLLOW_ALL );
	VLayoutNode *pcDetails = new VLayoutNode( "details" );
	pcDetails->SetBorders( Rect( 6, 4, 6, 4 ) );
	m_pcName = add_field( pcDetails, "Service:" );
	m_pcDescription = add_field( pcDetails, "Description:" );
	m_pcType = add_field( pcDetails, "Type:" );
	m_pcControl = add_field( pcDetails, "Control:" );
	m_pcRequires = add_field( pcDetails, "Requires:" );
	m_pcWants = add_field( pcDetails, "Wants:" );
	m_pcLastExit = add_field( pcDetails, "Last exit:" );
	HLayoutNode *pcOptions = new HLayoutNode( "options" );
	pcOptions->SetBorders( Rect( 0, 4, 0, 0 ) );
	m_pcEnabled = new CheckBox( Rect(), "enabled", "Start at boot (enabled)", new Message( M_ENABLED ) );
	m_pcRestartPolicy = new DropdownMenu( Rect(), "restart_policy" );
	for( int i = 0; i < 3; i++ )
		m_pcRestartPolicy->AppendItem( g_apzRestart[i] );
	m_pcRestartPolicy->SetReadOnly( true );
	m_pcRestartPolicy->SetMinPreferredSize( 10 );
	m_pcRestartPolicy->SetSelectionMessage( new Message( M_RESTART_POLICY ) );
	m_pcRestartPolicy->SetTarget( this );
	pcOptions->AddChild( m_pcEnabled, 0.0f );
	pcOptions->AddChild( new HLayoutSpacer( "s4", 16.0f, 16.0f ) );
	pcOptions->AddChild( new StringView( Rect(), "restart_label", "Restart:" ), 0.0f );
	pcOptions->AddChild( new HLayoutSpacer( "s5", 6.0f, 6.0f ) );
	pcOptions->AddChild( m_pcRestartPolicy, 0.0f );
	pcOptions->AddChild( new HLayoutSpacer( "s6" ) );
	pcDetails->AddChild( pcOptions );
	pcDetailsFrame->SetRoot( pcDetails );
	pcRoot->AddChild( pcDetailsFrame, 0.0f );

	/* Log */
	FrameView *pcLogFrame = new FrameView( GetBounds(), "log_frame", "Log", CF_FOLLOW_ALL );
	VLayoutNode *pcLogNode = new VLayoutNode( "log" );
	pcLogNode->SetBorders( Rect( 6, 4, 6, 4 ) );
	m_pcLogFile = new StringView( Rect(), "log_file", "" );
	m_pcLogFile->SetMinPreferredSize( 60 );
	m_pcLogFile->SetMaxPreferredSize( 200 );
	pcLogNode->AddChild( m_pcLogFile, 0.0f );
	m_pcLog = new TextView( Rect(), "log_text", "", CF_FOLLOW_ALL );
	m_pcLog->SetMultiLine( true );
	m_pcLog->SetReadOnly( true );
	m_pcLog->SetMinPreferredSize( 60, 8 );
	pcLogNode->AddChild( m_pcLog, 1.0f );
	pcLogFrame->SetRoot( pcLogNode );
	pcRoot->AddChild( pcLogFrame, 1.0f );

	/* What happened last */
	m_pcStatus = new StringView( Rect(), "status", "" );
	m_pcStatus->SetMinPreferredSize( 60 );
	m_pcStatus->SetMaxPreferredSize( 200 );
	pcRoot->AddChild( new VLayoutSpacer( "s7", 4.0f, 4.0f ) );
	pcRoot->AddChild( m_pcStatus, 0.0f );

	pcLayout->SetRoot( pcRoot );
	AddChild( pcLayout );

	ShowSelection();
	Connect();
}

ServicesWindow::~ServicesWindow()
{
	m_pcManager->Put();
}

bool ServicesWindow::OkToQuit()
{
	if( m_bWatching )
		m_pcManager->Unwatch( this );
	Application::GetInstance()->PostMessage( M_QUIT );
	return true;
}

void ServicesWindow::SetStatus( const std::string &cText )
{
	m_pcStatus->SetString( cText );
}

/* Finds init and asks it for live updates */
void ServicesWindow::Connect()
{
	std::string cReason;
	m_bInit = m_pcManager->Connect( &cReason ) == 0;
	if( !m_bInit )
	{
		m_pcStart->SetEnable( false );
		m_pcStop->SetEnable( false );
		m_pcRestart->SetEnable( false );
		m_pcLogFile->SetString( "" );
		SetLogText( "init_server isn't running (there is no l:init_server port).\n\n"
					"This system was started by the old boot (init --legacy), which\n"
					"doesn't manage services, so there is nothing to show here." );
		SetStatus( "init_server isn't running: services can't be managed" );
		return;
	}
	if( m_pcManager->Watch( this, "", &cReason ) < 0 )
	{
		SetStatus( "init_server refused live updates: " + cReason );
		return;
	}
	m_bWatching = true;
}

void ServicesWindow::ServicesChanged( Message *pcMessage )
{
	std::string cName;
	for( int i = 0; pcMessage->FindString( "name", &cName, i ) == 0; i++ )
	{
		ServiceInfo &cInfo = m_cServices[cName];
		cInfo.FromMessage( *pcMessage, i );		/* the fields that came; the rest stay */
		UpdateRow( cInfo );
	}
	std::map<std::string, int>::iterator iWanted = m_cRows.find( m_cWantSelected );
	if( !m_cWantSelected.empty() && iWanted != m_cRows.end() && m_cSelected != m_cWantSelected )
	{
		m_pcList->Select( iWanted->second );		/* Services --select NAME */
		m_cWantSelected = "";
	}
	else if( m_cSelected.empty() && m_pcList->GetRowCount() > 0 )
		m_pcList->Select( 0 );		/* ShowSelection() follows from M_SELECTION */
	else
		ShowSelection();
}

void ServicesWindow::UpdateRow( const ServiceInfo &cInfo )
{
	std::string cPid = cInfo.m_nPid >= 0 ? to_string( cInfo.m_nPid ) : "-";
	std::map<std::string, int>::iterator i = m_cRows.find( cInfo.m_cName );
	if( i == m_cRows.end() )
	{
		ListViewStringRow *pcRow = new ListViewStringRow();
		pcRow->AppendString( cInfo.m_cName );
		pcRow->AppendString( state_text( cInfo ) );
		pcRow->AppendString( cPid );
		pcRow->AppendString( to_string( cInfo.m_nRestarts ) );
		m_cRows[cInfo.m_cName] = m_pcList->GetRowCount();
		m_pcList->InsertRow( pcRow );
		return;
	}
	ListViewStringRow *pcRow = static_cast<ListViewStringRow *>( m_pcList->GetRow( i->second ) );
	pcRow->SetString( 1, state_text( cInfo ) );
	pcRow->SetString( 2, cPid );
	pcRow->SetString( 3, to_string( cInfo.m_nRestarts ) );
	m_pcList->InvalidateRow( i->second, ListView::INV_VISUAL );
}

ServiceInfo *ServicesWindow::Selected()
{
	if( m_cSelected.empty() )
		return NULL;
	std::map<std::string, ServiceInfo>::iterator i = m_cServices.find( m_cSelected );
	return i == m_cServices.end() ? NULL : &i->second;
}

/* Fills the details and the buttons from the selected service */
void ServicesWindow::ShowSelection()
{
	ServiceInfo *pcInfo = Selected();
	if( pcInfo == NULL )
	{
		m_pcName->SetString( "" );
		m_pcDescription->SetString( m_bInit ? "Select a service" : "" );
		m_pcType->SetString( "" );
		m_pcControl->SetString( "" );
		m_pcRequires->SetString( "" );
		m_pcWants->SetString( "" );
		m_pcLastExit->SetString( "" );
		m_pcStart->SetEnable( false );
		m_pcStop->SetEnable( false );
		m_pcRestart->SetEnable( false );
		m_pcEnabled->SetEnable( false );
		m_pcRestartPolicy->SetEnable( false );
		ShowLog( false );
		return;
	}
	bool bSystem = pcInfo->m_cControl == "system";
	bool bRunning = pcInfo->m_nPid >= 0;
	m_pcName->SetString( pcInfo->m_cName + "  (" + state_text( *pcInfo ) + ")" );
	m_pcDescription->SetString( pcInfo->m_cDescription );
	m_pcType->SetString( pcInfo->m_cType );
	m_pcControl->SetString( pcInfo->m_cControl + ( bSystem ? ": can't be stopped or changed here" : "" ) +
							( pcInfo->m_bOverride ? "  (has a local override)" : "" ) );
	m_pcRequires->SetString( pcInfo->m_cRequires.empty() ? "-" : pcInfo->m_cRequires );
	m_pcWants->SetString( pcInfo->m_cWants.empty() ? "-" : pcInfo->m_cWants );
	m_pcLastExit->SetString( pcInfo->m_nRestarts == 0 && pcInfo->m_nLastExit == 0 && bRunning ? "-" : exit_text( pcInfo->m_nLastExit ) );

	/* control = system: init refuses stop and option changes.  Start is for
	   a stopped service; restart is allowed (it asks first). */
	m_pcStart->SetEnable( !bSystem && !bRunning );
	m_pcStop->SetEnable( !bSystem && ( bRunning || pcInfo->m_bWanted ) );
	m_pcRestart->SetEnable( true );

	m_pcEnabled->SetValue( pcInfo->m_bEnabled, false );
	int nPolicy = 1;
	for( int i = 0; i < 3; i++ )
		if( pcInfo->m_cRestart == g_apzRestart[i] )
			nPolicy = i;
	m_pcRestartPolicy->SetSelection( nPolicy, false );
	m_pcEnabled->SetEnable( !bSystem );
	m_pcRestartPolicy->SetEnable( !bSystem );
	ShowLog( false );
}

/* The log pane, live (read again once a second): the tail of a file, read
   again when its size or time changes:
     - log = file:PATH: that file;
     - while syslogserver runs: the service's file of the system log,
       /var/log/services/NAME.log, which has everything it logged: its
       output (init's pipes), os::ServerLog, syslog() and dbprintf()
       (libserver's, for the servers);
   otherwise (syslogserver not running, or no file yet) init's own buffer
   of the service's output (ServiceManager::GetLog(): the last 64 KB, there
   with or without syslogserver; dbprintf() and ServerLog lines are in it
   too then, through the service's stderr), only what is new each time */
void ServicesWindow::ShowLog( bool bForce )
{
	ServiceInfo *pcInfo = Selected();
	std::string cPath;
	bool bSyslog = false;
	if( pcInfo != NULL && pcInfo->m_cLog.compare( 0, 5, "file:" ) == 0 )
		cPath = pcInfo->m_cLog.substr( 5 );
	else if( pcInfo != NULL && pcInfo->m_cLog != "none" && m_bInit && find_port( SYSLOG_SERVER_PORT ) >= 0 )
	{
		std::string cFile = std::string( SYSLOG_DIR ) + "/" + log_tag_path( pcInfo->m_cName );
		if( access( cFile.c_str(), R_OK ) == 0 )
		{
			cPath = cFile;
			bSyslog = true;
		}
	}

	std::string cFor = pcInfo == NULL ? "" : pcInfo->m_cName;
	if( cPath != m_cLogPath || cFor != m_cLogFor )
	{
		m_cLogPath = cPath;
		m_cLogFor = cFor;
		m_nLogSize = -1;
		m_nLogTime = 0;
		m_nLogSeq = 0;
		m_cLogText = "";
		bForce = true;
		RemoveTimer( this, LOG_TIMER );
		if( !cFor.empty() && m_bInit )
			AddTimer( this, LOG_TIMER, LOG_INTERVAL, false );
	}
	if( pcInfo == NULL || !m_bInit )
	{
		if( bForce && m_bInit )
		{
			m_pcLogFile->SetString( "" );
			SetLogText( "" );
		}
		return;
	}
	if( cPath.empty() )
	{
		ShowInitLog( pcInfo, bForce );
		return;
	}

	struct stat sStat;
	if( stat( cPath.c_str(), &sStat ) < 0 )
	{
		if( bForce || m_nLogSize != -2 )
		{
			m_pcLogFile->SetString( cPath );
			SetLogText( "Can't read " + cPath + ": " + strerror( errno ) );
		}
		m_nLogSize = -2;
		return;
	}
	if( !bForce && sStat.st_size == m_nLogSize && sStat.st_mtime == m_nLogTime )
		return;
	m_nLogSize = sStat.st_size;
	m_nLogTime = sStat.st_mtime;

	std::string cText;
	int hFile = open( cPath.c_str(), O_RDONLY );
	if( hFile >= 0 )
	{
		off_t nStart = sStat.st_size > LOG_TAIL_BYTES ? sStat.st_size - LOG_TAIL_BYTES : 0;
		lseek( hFile, nStart, SEEK_SET );
		char zBuffer[4096];
		ssize_t nLen;
		while( ( nLen = read( hFile, zBuffer, sizeof( zBuffer ) ) ) > 0 )
			cText.append( zBuffer, nLen );
		close( hFile );
		if( nStart > 0 )
		{
			std::string::size_type nLine = cText.find( '\n' );		/* drop the cut-off first line */
			if( nLine != std::string::npos )
				cText.erase( 0, nLine + 1 );
		}
	}
	if( bSyslog )
	{
		/* the system log's lines without the date: "15:41:53.120 mediaserver[23] warning: ..." */
		std::string cShort;
		std::string::size_type nAt = 0, nEnd;
		while( nAt < cText.size() )
		{
			nEnd = cText.find( '\n', nAt );
			if( nEnd == std::string::npos )
				nEnd = cText.size();
			std::string cLine = cText.substr( nAt, nEnd - nAt );
			LogLine sLine;
			cShort += ( log_parse_line( cLine, &sLine ) ? cLine.substr( 11 ) : cLine ) + "\n";
			nAt = nEnd + 1;
		}
		cText = cShort;
		m_pcLogFile->SetString( cPath + "  (live; " + to_string( (int)sStat.st_size ) + " bytes; the last lines)" );
	}
	else
		m_pcLogFile->SetString( cPath + "  (" + to_string( (int)sStat.st_size ) + " bytes; the last lines)" );
	if( cText.empty() )
		cText = "(empty)";
	SetLogText( cText );
}

/* init's buffer of the selected service: the last lines the first time,
   then only the new ones */
void ServicesWindow::ShowInitLog( ServiceInfo *pcInfo, bool bForce )
{
	std::vector<ServiceManager::LogEntry> cEntries;
	std::string cReason, cLog;
	int64 nLast = m_nLogSeq;
	bool bFirst = m_nLogSeq == 0 && m_cLogText.empty();
	status_t nError = m_pcManager->GetLog( pcInfo->m_cName, &cEntries, bFirst ? LOG_TAIL_LINES : 0, m_nLogSeq, &nLast,
										   NULL, &cReason );
	if( nError < 0 )
	{
		if( bForce )
		{
			m_pcLogFile->SetString( "" );
			SetLogText( "Can't get the log from init_server: " + cReason );
		}
		return;
	}
	m_nLogSeq = nLast;
	if( cEntries.empty() && !bForce && !bFirst )
		return;
	for( size_t i = 0; i < cEntries.size(); i++ )
	{
		const ServiceManager::LogEntry &e = cEntries[i];
		LogRecord cRecord;
		cRecord.m_nTime = e.m_nTime;
		cRecord.m_nLevel = e.m_nLevel;
		cRecord.m_cTag = e.m_cTag;
		cRecord.m_nPid = e.m_nPid;
		cRecord.m_cText = e.m_cText;
		/* without the date: "15:41:53.120 mediaserver[23] warning: ..." */
		m_cLogText += log_format_line( cRecord ).substr( 11 );
	}
	if( m_cLogText.size() > (size_t)LOG_TAIL_BYTES )
	{
		std::string::size_type nCut = m_cLogText.find( '\n', m_cLogText.size() - LOG_TAIL_BYTES );
		m_cLogText.erase( 0, nCut == std::string::npos ? 0 : nCut + 1 );
	}
	m_pcLogFile->SetString( "init's log of " + pcInfo->m_cName + " (live; /var/log/" + log_tag_path( pcInfo->m_cName ) +
							" has more)" );
	if( pcInfo->m_cLog == "none" && m_cLogText.empty() )
		SetLogText( "This service has log = none: its output isn't kept" );
	else
		SetLogText( m_cLogText.empty() ? "(nothing yet)" : m_cLogText );
}

/* The pane's text, scrolled to its end (and copied to --log-dump FILE) */
void ServicesWindow::SetLogText( const std::string &cText )
{
	m_pcLog->Set( cText.c_str() );
	int nLines = m_pcLog->GetBuffer().size();
	m_pcLog->SetCursor( 0, nLines > 0 ? nLines - 1 : 0, false, false );
	m_pcLog->MakeCsrVisible();
	if( m_cLogDump.empty() )
		return;
	/* What the pane shows now, read back from it: for the tests (init_test) */
	std::string cShown = std::string( "service " ) + m_cLogFor + "\n";
	/* where the text is on screen, for the tests' screendump: "pane LEFT TOP RIGHT BOTTOM" */
	Rect cPane = m_pcLog->ConvertToScreen( m_pcLog->GetBounds() );
	char zPane[80];
	snprintf( zPane, sizeof( zPane ), "pane %d %d %d %d\n", (int)cPane.left, (int)cPane.top, (int)cPane.right, (int)cPane.bottom );
	cShown += zPane + std::string( m_pcLogFile->GetString().c_str() ) + "\n";
	const TextView::buffer_type &cBuffer = m_pcLog->GetBuffer();
	for( size_t i = 0; i < cBuffer.size(); i++ )
		cShown += std::string( cBuffer[i].c_str() ) + "\n";
	std::string cTemp = m_cLogDump + ".new";
	FILE *psFile = fopen( cTemp.c_str(), "w" );
	if( psFile != NULL )
	{
		fwrite( cShown.data(), 1, cShown.size(), psFile );
		fclose( psFile );
		rename( cTemp.c_str(), m_cLogDump.c_str() );
	}
}

void ServicesWindow::SetTestOptions( const std::string &cSelect, const std::string &cLogDump )
{
	m_cWantSelected = cSelect;
	m_cLogDump = cLogDump;
}

void ServicesWindow::TimerTick( int nID )
{
	if( nID == LOG_TIMER )
		ShowLog( false );
}

/* Start, stop or restart the selected service */
void ServicesWindow::Act( Action eAction, bool bWithDependents )
{
	ServiceInfo *pcInfo = Selected();
	if( pcInfo == NULL )
		return;
	std::string cName = pcInfo->m_cName;
	std::string cReason;
	std::vector<std::string> cDependents;
	int nError;
	if( eAction == START )
		nError = m_pcManager->Start( cName, &cReason );
	else if( eAction == STOP )
		nError = m_pcManager->Stop( cName, bWithDependents, &cReason, &cDependents );
	else
		nError = m_pcManager->Restart( cName, &cReason );

	const char *pzVerb = eAction == START ? "start" : eAction == STOP ? "stop" : "restart";
	if( nError == -EBUSY && eAction == STOP )
	{
		/* Others require it: ask before stopping them too */
		std::string cList;
		for( size_t i = 0; i < cDependents.size(); i++ )
			cList += ( i > 0 ? " " : "" ) + cDependents[i];
		std::string cText = "These services require " + cName + " and will stop with it:\n\n    " + cList +
							"\n\nThey start again when " + cName + " is started.";
		Alert *pcAlert = new Alert( "Stop " + cName + "?", cText, Alert::ALERT_QUESTION, 0, "Stop all", "Cancel", NULL );
		Message *pcAnswer = new Message( M_STOP_ANSWER );
		pcAnswer->AddString( "name", cName );
		pcAlert->CenterInWindow( this );
		pcAlert->Go( new Invoker( pcAnswer, this ) );
		return;
	}
	if( nError < 0 )
	{
		SetStatus( std::string( "Can't " ) + pzVerb + " " + cName + ": " + cReason );
		Alert *pcAlert = new Alert( "Services", std::string( "Can't " ) + pzVerb + " " + cName + ":\n\n" + cReason,
									Alert::ALERT_WARNING, 0, "OK", NULL );
		pcAlert->CenterInWindow( this );
		pcAlert->Go( new Invoker( new Message( M_ALERT_CLOSED ), this ) );
		return;
	}
	SetStatus( std::string( "Asked init_server to " ) + pzVerb + " " + cName + ( bWithDependents ? " and what requires it" : "" ) );
}

void ServicesWindow::SetOption( bool bEnabled, bool bSetEnabled, const std::string &cRestart )
{
	ServiceInfo *pcInfo = Selected();
	if( pcInfo == NULL )
		return;
	std::string cReason, cNote, cFile;
	int nError;
	if( bSetEnabled )
		nError = m_pcManager->SetOption( pcInfo->m_cName, "enabled", bEnabled ? "yes" : "no", &cNote, &cFile, &cReason );
	else
		nError = m_pcManager->SetOption( pcInfo->m_cName, "restart", cRestart, &cNote, &cFile, &cReason );
	if( nError < 0 )
	{
		SetStatus( "Can't change " + pcInfo->m_cName + ": " + cReason );
		ShowSelection();		/* put the controls back as init has them */
		return;
	}
	SetStatus( pcInfo->m_cName + ": " + cNote + " (saved in " + cFile + ")" );
}

void ServicesWindow::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case ServiceManager::M_SERVICES_CHANGED:
			ServicesChanged( pcMessage );
			break;

		case M_SELECTION:
		{
			int nRow = m_pcList->GetFirstSelected();
			m_cSelected = "";
			if( nRow >= 0 )
			{
				ListViewStringRow *pcRow = static_cast<ListViewStringRow *>( m_pcList->GetRow( nRow ) );
				if( pcRow != NULL )
					m_cSelected = pcRow->GetString( 0 ).c_str();
			}
			ShowSelection();
			break;
		}

		case M_START:
			Act( START );
			break;
		case M_STOP:
			Act( STOP );
			break;
		case M_RESTART:
		{
			ServiceInfo *pcInfo = Selected();
			if( pcInfo != NULL && pcInfo->m_cControl == "system" )
			{
				std::string cText = pcInfo->m_cName + " is a system service. Restarting it stops everything that requires it";
				cText += pcInfo->m_cName == "appserver" ? ", including this desktop session" : "";
				cText += ", and starts it all again.";
				Alert *pcAlert = new Alert( "Restart " + pcInfo->m_cName + "?", cText, Alert::ALERT_QUESTION, 0, "Restart", "Cancel", NULL );
				pcAlert->CenterInWindow( this );
				pcAlert->Go( new Invoker( new Message( M_RESTART_ANSWER ), this ) );
				break;
			}
			Act( RESTART );
			break;
		}

		case M_STOP_ANSWER:
		{
			int32 nWhich = 1;
			std::string cName;
			pcMessage->FindInt32( "which", &nWhich );
			pcMessage->FindString( "name", &cName );
			if( nWhich == 0 && cName == m_cSelected )
				Act( STOP, true );
			break;
		}
		case M_RESTART_ANSWER:
		{
			int32 nWhich = 1;
			pcMessage->FindInt32( "which", &nWhich );
			if( nWhich == 0 )
				Act( RESTART );
			break;
		}

		case M_ALERT_CLOSED:
			break;

		case M_ENABLED:
			SetOption( m_pcEnabled->GetValue().AsBool(), true, "" );
			break;
		case M_RESTART_POLICY:
		{
			int nItem = m_pcRestartPolicy->GetSelection();
			if( nItem >= 0 && nItem < 3 )
				SetOption( false, false, g_apzRestart[nItem] );
			break;
		}

		default:
			Window::HandleMessage( pcMessage );
			break;
	}
}
