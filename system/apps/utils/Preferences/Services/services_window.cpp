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
#include <servers/libserver/protocol.h>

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
	std::string cText = init_state_name( cInfo.nState );
	if( cInfo.nState == INIT_STATE_STOPPED && !cInfo.bEnabled )
		cText += " (disabled)";
	else if( !cInfo.cReason.empty() && cInfo.nState != INIT_STATE_READY && cInfo.nState != INIT_STATE_STARTING )
		cText += " (" + cInfo.cReason + ")";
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
	  m_hInit( -1 ), m_bWatching( false ), m_nLogSize( -1 ), m_nLogTime( 0 )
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
}

bool ServicesWindow::OkToQuit()
{
	if( m_bWatching && find_port( INIT_SERVER_PORT ) == m_hInit )
	{
		Message cUnwatch( INIT_UNWATCH );
		cUnwatch.AddInt32( "port", GetMsgPort() );
		Messenger( m_hInit ).SendMessage( &cUnwatch, this );
	}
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
	m_hInit = find_port( INIT_SERVER_PORT );
	if( m_hInit < 0 )
	{
		m_pcStart->SetEnable( false );
		m_pcStop->SetEnable( false );
		m_pcRestart->SetEnable( false );
		m_pcLogFile->SetString( "" );
		m_pcLog->Set( "init_server isn't running (there is no " INIT_SERVER_PORT " port).\n\n"
					  "This system was started by the old boot (init --legacy), which\n"
					  "doesn't manage services, so there is nothing to show here." );
		SetStatus( "init_server isn't running: services can't be managed" );
		return;
	}
	Message cWatch( INIT_WATCH );
	cWatch.AddInt32( "port", GetMsgPort() );
	if( Messenger( m_hInit ).SendMessage( &cWatch, this ) < 0 )
	{
		SetStatus( "Can't send to init_server" );
		return;
	}
	m_bWatching = true;
}

/* A request to init, waiting for the answer.  Returns 0 or init's (negative)
   error, with its reason in *pcReason. */
int ServicesWindow::Request( Message *pcRequest, Message *pcReply, std::string *pcReason )
{
	*pcReason = "";
	if( m_hInit < 0 || Messenger( m_hInit ).SendMessage( pcRequest, pcReply, 2000000, 5000000 ) < 0 )
	{
		*pcReason = "init_server didn't answer";
		return -EIO;
	}
	int32 nError = 0;
	pcReply->FindInt32( "error", &nError );
	if( nError < 0 )
	{
		std::string cReason;
		pcReply->FindString( "reason", &cReason );
		*pcReason = cReason.empty() ? strerror( -nError ) : cReason;
	}
	return nError;
}

void ServicesWindow::ServicesChanged( Message *pcMessage )
{
	std::string cName;
	for( int i = 0; pcMessage->FindString( "name", &cName, i ) == 0; i++ )
	{
		ServiceInfo &cInfo = m_cServices[cName];
		int32 nValue;
		cInfo.cName = cName;
		pcMessage->FindString( "description", &cInfo.cDescription, i );
		pcMessage->FindString( "type", &cInfo.cType, i );
		pcMessage->FindString( "control", &cInfo.cControl, i );
		pcMessage->FindString( "restart", &cInfo.cRestart, i );
		pcMessage->FindString( "log", &cInfo.cLog, i );
		pcMessage->FindString( "requires", &cInfo.cRequires, i );
		pcMessage->FindString( "wants", &cInfo.cWants, i );
		pcMessage->FindString( "reason", &cInfo.cReason, i );
		if( pcMessage->FindInt32( "state", &nValue, i ) == 0 )
			cInfo.nState = nValue;
		if( pcMessage->FindInt32( "pid", &nValue, i ) == 0 )
			cInfo.nPid = nValue;
		if( pcMessage->FindInt32( "restarts", &nValue, i ) == 0 )
			cInfo.nRestarts = nValue;
		if( pcMessage->FindInt32( "last_exit", &nValue, i ) == 0 )
			cInfo.nLastExit = nValue;
		pcMessage->FindBool( "enabled", &cInfo.bEnabled, i );
		pcMessage->FindBool( "wanted", &cInfo.bWanted, i );
		pcMessage->FindBool( "override", &cInfo.bOverride, i );
		UpdateRow( cInfo );
	}
	if( m_cSelected.empty() && m_pcList->GetRowCount() > 0 )
		m_pcList->Select( 0 );		/* ShowSelection() follows from M_SELECTION */
	else
		ShowSelection();
}

void ServicesWindow::UpdateRow( const ServiceInfo &cInfo )
{
	std::string cPid = cInfo.nPid >= 0 ? to_string( cInfo.nPid ) : "-";
	std::map<std::string, int>::iterator i = m_cRows.find( cInfo.cName );
	if( i == m_cRows.end() )
	{
		ListViewStringRow *pcRow = new ListViewStringRow();
		pcRow->AppendString( cInfo.cName );
		pcRow->AppendString( state_text( cInfo ) );
		pcRow->AppendString( cPid );
		pcRow->AppendString( to_string( cInfo.nRestarts ) );
		m_cRows[cInfo.cName] = m_pcList->GetRowCount();
		m_pcList->InsertRow( pcRow );
		return;
	}
	ListViewStringRow *pcRow = static_cast<ListViewStringRow *>( m_pcList->GetRow( i->second ) );
	pcRow->SetString( 1, state_text( cInfo ) );
	pcRow->SetString( 2, cPid );
	pcRow->SetString( 3, to_string( cInfo.nRestarts ) );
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
		m_pcDescription->SetString( m_hInit < 0 ? "" : "Select a service" );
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
	bool bSystem = pcInfo->cControl == "system";
	bool bRunning = pcInfo->nPid >= 0;
	m_pcName->SetString( pcInfo->cName + "  (" + state_text( *pcInfo ) + ")" );
	m_pcDescription->SetString( pcInfo->cDescription );
	m_pcType->SetString( pcInfo->cType );
	m_pcControl->SetString( pcInfo->cControl + ( bSystem ? ": can't be stopped or changed here" : "" ) +
							( pcInfo->bOverride ? "  (has a local override)" : "" ) );
	m_pcRequires->SetString( pcInfo->cRequires.empty() ? "-" : pcInfo->cRequires );
	m_pcWants->SetString( pcInfo->cWants.empty() ? "-" : pcInfo->cWants );
	m_pcLastExit->SetString( pcInfo->nRestarts == 0 && pcInfo->nLastExit == 0 && bRunning ? "-" : exit_text( pcInfo->nLastExit ) );

	/* control = system: init refuses stop and option changes.  Start is for
	   a stopped service; restart is allowed (it asks first). */
	m_pcStart->SetEnable( !bSystem && !bRunning );
	m_pcStop->SetEnable( !bSystem && ( bRunning || pcInfo->bWanted ) );
	m_pcRestart->SetEnable( true );

	m_pcEnabled->SetValue( pcInfo->bEnabled, false );
	int nPolicy = 1;
	for( int i = 0; i < 3; i++ )
		if( pcInfo->cRestart == g_apzRestart[i] )
			nPolicy = i;
	m_pcRestartPolicy->SetSelection( nPolicy, false );
	m_pcEnabled->SetEnable( !bSystem );
	m_pcRestartPolicy->SetEnable( !bSystem );
	ShowLog( false );
}

/* The log pane: the tail of the selected service's log file, read again when
   its size or time changes (checked once a second) */
void ServicesWindow::ShowLog( bool bForce )
{
	ServiceInfo *pcInfo = Selected();
	std::string cPath;
	if( pcInfo != NULL && pcInfo->cLog.compare( 0, 5, "file:" ) == 0 )
		cPath = pcInfo->cLog.substr( 5 );

	std::string cFor = pcInfo == NULL ? "" : pcInfo->cName;
	if( cPath != m_cLogPath || cFor != m_cLogFor )
	{
		m_cLogPath = cPath;
		m_cLogFor = cFor;
		m_nLogSize = -1;
		m_nLogTime = 0;
		bForce = true;
		RemoveTimer( this, LOG_TIMER );
		if( !cPath.empty() )
			AddTimer( this, LOG_TIMER, LOG_INTERVAL, false );
	}
	if( cPath.empty() )
	{
		if( bForce && m_hInit >= 0 )
		{
			m_pcLogFile->SetString( "" );
			m_pcLog->Set( pcInfo == NULL ? "" : "This service has no log file" );
		}
		return;
	}

	struct stat sStat;
	if( stat( cPath.c_str(), &sStat ) < 0 )
	{
		if( bForce || m_nLogSize != -2 )
		{
			m_pcLogFile->SetString( cPath );
			m_pcLog->Set( ( "Can't read " + cPath + ": " + strerror( errno ) ).c_str() );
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
	m_pcLogFile->SetString( cPath + "  (" + to_string( (int)sStat.st_size ) + " bytes; the last lines)" );
	if( cText.empty() )
		cText = "(empty)";
	m_pcLog->Set( cText.c_str() );
	int nLines = m_pcLog->GetBuffer().size();
	m_pcLog->SetCursor( 0, nLines > 0 ? nLines - 1 : 0, false, false );
	m_pcLog->MakeCsrVisible();
}

void ServicesWindow::TimerTick( int nID )
{
	if( nID == LOG_TIMER )
		ShowLog( false );
}

/* Start, stop or restart the selected service */
void ServicesWindow::Act( int nCode, bool bWithDependents )
{
	ServiceInfo *pcInfo = Selected();
	if( pcInfo == NULL )
		return;
	std::string cName = pcInfo->cName;
	Message cRequest( nCode ), cReply;
	cRequest.AddString( "name", cName );
	if( bWithDependents )
		cRequest.AddBool( "with_dependents", true );
	std::string cReason;
	int nError = Request( &cRequest, &cReply, &cReason );

	const char *pzVerb = nCode == INIT_START_SERVICE ? "start" : nCode == INIT_STOP_SERVICE ? "stop" : "restart";
	if( nError == -EBUSY && nCode == INIT_STOP_SERVICE )
	{
		/* Others require it: ask before stopping them too */
		std::string cDependents;
		cReply.FindString( "dependents", &cDependents );
		std::string cText = "These services require " + cName + " and will stop with it:\n\n    " + cDependents +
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
	Message cRequest( INIT_SET_SERVICE_OPTION ), cReply;
	cRequest.AddString( "name", pcInfo->cName );
	if( bSetEnabled )
		cRequest.AddBool( "enabled", bEnabled );
	if( !cRestart.empty() )
		cRequest.AddString( "restart", cRestart );
	std::string cReason;
	if( Request( &cRequest, &cReply, &cReason ) < 0 )
	{
		SetStatus( "Can't change " + pcInfo->cName + ": " + cReason );
		ShowSelection();		/* put the controls back as init has them */
		return;
	}
	std::string cNote, cFile;
	cReply.FindString( "note", &cNote );
	cReply.FindString( "file", &cFile );
	SetStatus( pcInfo->cName + ": " + cNote + " (saved in " + cFile + ")" );
}

void ServicesWindow::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case INIT_SERVICE_CHANGED:
			ServicesChanged( pcMessage );
			break;

		case INIT_WATCH:		/* init's answer to the watch request */
		case INIT_UNWATCH:
		{
			int32 nError = 0;
			pcMessage->FindInt32( "error", &nError );
			if( nError < 0 )
				SetStatus( std::string( "init_server refused live updates: " ) + strerror( -nError ) );
			break;
		}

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
			Act( INIT_START_SERVICE );
			break;
		case M_STOP:
			Act( INIT_STOP_SERVICE );
			break;
		case M_RESTART:
		{
			ServiceInfo *pcInfo = Selected();
			if( pcInfo != NULL && pcInfo->cControl == "system" )
			{
				std::string cText = pcInfo->cName + " is a system service. Restarting it stops everything that requires it";
				cText += pcInfo->cName == "appserver" ? ", including this desktop session" : "";
				cText += ", and starts it all again.";
				Alert *pcAlert = new Alert( "Restart " + pcInfo->cName + "?", cText, Alert::ALERT_QUESTION, 0, "Restart", "Cancel", NULL );
				pcAlert->CenterInWindow( this );
				pcAlert->Go( new Invoker( new Message( M_RESTART_ANSWER ), this ) );
				break;
			}
			Act( INIT_RESTART_SERVICE );
			break;
		}

		case M_STOP_ANSWER:
		{
			int32 nWhich = 1;
			std::string cName;
			pcMessage->FindInt32( "which", &nWhich );
			pcMessage->FindString( "name", &cName );
			if( nWhich == 0 && cName == m_cSelected )
				Act( INIT_STOP_SERVICE, true );
			break;
		}
		case M_RESTART_ANSWER:
		{
			int32 nWhich = 1;
			pcMessage->FindInt32( "which", &nWhich );
			if( nWhich == 0 )
				Act( INIT_RESTART_SERVICE );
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
