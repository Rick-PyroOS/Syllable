/*
 *  InputAddons: turn the input server's add-ons on or off
 *  (see addons_window.h)
 */
#include <stdio.h>
#include <string.h>
#include <gui/layoutview.h>
#include <gui/frameview.h>
#include <gui/requesters.h>
#include <util/application.h>
#include <util/invoker.h>

#include "addons_window.h"

using namespace os;

enum
{
	M_SELECTION = 1,
	M_INVOKED,				/* double-click: toggle */
	M_ENABLED,				/* the check box */
	M_REFRESH,
	M_DISABLE_ANSWER,		/* the "disable a device?" alert */
	M_ALERT_CLOSED
};

static String type_text( InputAddonType eType )
{
	switch( eType )
	{
		case INPUT_ADDON_DEVICE:	return "Device";
		case INPUT_ADDON_METHOD:	return "Input method";
		case INPUT_ADDON_FILTER:	return "Filter";
		default:					return "?";
	}
}

static String status_text( const InputAddonInfo &cInfo, bool bServer )
{
	if( !bServer )
		return "-";
	if( cInfo.m_bLoaded )
		return "Running";
	return cInfo.m_bEnabled ? "Not running" : "Off";
}

static String error_text( status_t nError )
{
	if( nError >= 0 )
		return "";
	const char *pzError = strerror( -nError );
	if( pzError == NULL || pzError[0] == '\0' )
	{
		char zBuffer[32];
		sprintf( zBuffer, "error %d", ( int )nError );
		return zBuffer;
	}
	return pzError;
}

AddonsWindow::AddonsWindow( const Rect &cFrame )
	: Window( cFrame, "inputaddons_window", "Input Add-ons" ),
	  m_pcManager( NULL ), m_ePendingType( INPUT_ADDON_DEVICE )
{
	LayoutView *pcLayout = new LayoutView( GetBounds(), "layout", NULL, CF_FOLLOW_ALL );
	VLayoutNode *pcRoot = new VLayoutNode( "root" );
	pcRoot->SetBorders( Rect( 8, 8, 8, 8 ) );

	/* The list */
	m_pcList = new ListView( Rect(), "addons", ListView::F_RENDER_BORDER | ListView::F_NO_AUTO_SORT, CF_FOLLOW_ALL );
	m_pcList->InsertColumn( "Add-on", 150 );
	m_pcList->InsertColumn( "Type", 110 );
	m_pcList->InsertColumn( "Enabled", 70 );
	m_pcList->InsertColumn( "Status", 120 );
	m_pcList->SetSelChangeMsg( new Message( M_SELECTION ) );
	m_pcList->SetInvokeMsg( new Message( M_INVOKED ) );
	m_pcList->SetTarget( this );
	pcRoot->AddChild( m_pcList, 1.0f );

	/* The selected one */
	FrameView *pcFrame = new FrameView( GetBounds(), "selected_frame", "Selected add-on", CF_FOLLOW_ALL );
	VLayoutNode *pcSelected = new VLayoutNode( "selected" );
	pcSelected->SetBorders( Rect( 6, 4, 6, 4 ) );
	m_pcPath = new StringView( Rect(), "path", "" );
	m_pcPath->SetMinPreferredSize( 48 );
	m_pcPath->SetMaxPreferredSize( 200 );
	pcSelected->AddChild( m_pcPath, 0.0f );
	HLayoutNode *pcOptions = new HLayoutNode( "options" );
	pcOptions->SetBorders( Rect( 0, 4, 0, 0 ) );
	m_pcEnabled = new CheckBox( Rect(), "enabled", "Enabled (load it)", new Message( M_ENABLED ) );
	m_pcRefresh = new Button( Rect(), "refresh", "Refresh", new Message( M_REFRESH ) );
	pcOptions->AddChild( m_pcEnabled, 0.0f );
	pcOptions->AddChild( new HLayoutSpacer( "s1" ) );
	pcOptions->AddChild( m_pcRefresh, 0.0f );
	pcSelected->AddChild( pcOptions );
	pcFrame->SetRoot( pcSelected );
	pcRoot->AddChild( pcFrame, 0.0f );

	/* What happened last */
	m_pcStatus = new StringView( Rect(), "status", "" );
	m_pcStatus->SetMinPreferredSize( 60 );
	m_pcStatus->SetMaxPreferredSize( 200 );
	pcRoot->AddChild( new VLayoutSpacer( "s2", 4.0f, 4.0f ) );
	pcRoot->AddChild( m_pcStatus, 0.0f );

	pcLayout->SetRoot( pcRoot );
	AddChild( pcLayout );

	m_pcManager = new AddonManager();	/* reads the list */
	Refresh();
}

AddonsWindow::~AddonsWindow()
{
	delete m_pcManager;
}

bool AddonsWindow::OkToQuit()
{
	Application::GetInstance()->PostMessage( M_QUIT );
	return true;
}

void AddonsWindow::SetStatus( const String &cText )
{
	m_pcStatus->SetString( cText );
}

/* Read the list again and fill the view, keeping the selection */
void AddonsWindow::Refresh()
{
	InputAddonType eType = INPUT_ADDON_DEVICE;
	String cName;
	const InputAddonInfo *pcOld = Selected();
	if( pcOld != NULL )
	{
		eType = pcOld->m_eType;
		cName = pcOld->m_cName;
	}

	m_pcManager->Refresh();
	const std::vector<InputAddonInfo> &cAddons = m_pcManager->GetAddons();
	bool bServer = m_pcManager->IsServerRunning();

	m_pcList->Clear();
	int nSelect = -1;
	for( uint i = 0; i < cAddons.size(); i++ )
	{
		const InputAddonInfo &cInfo = cAddons[i];
		ListViewStringRow *pcRow = new ListViewStringRow();
		pcRow->AppendString( cInfo.m_cName );
		pcRow->AppendString( type_text( cInfo.m_eType ) );
		pcRow->AppendString( cInfo.m_bEnabled ? "Yes" : "No" );
		pcRow->AppendString( status_text( cInfo, bServer ) );
		pcRow->SetCookie( Variant( ( int )i ) );
		m_pcList->InsertRow( pcRow );
		if( cInfo.m_eType == eType && cInfo.m_cName == cName )
			nSelect = i;
	}

	if( cAddons.empty() )
		SetStatus( "No input server add-ons are installed" );
	else if( bServer )
		SetStatus( "Changes take effect at once" );
	else
		SetStatus( "The input server is not running: changes apply when it next starts" );

	if( nSelect >= 0 )
		m_pcList->Select( nSelect );
	else if( m_pcList->GetRowCount() > 0 )
		m_pcList->Select( 0 );
	ShowSelection();
}

const InputAddonInfo *AddonsWindow::Selected() const
{
	if( m_pcManager == NULL )
		return NULL;
	int nRow = m_pcList->GetFirstSelected();
	if( nRow < 0 )
		return NULL;
	ListViewRow *pcRow = m_pcList->GetRow( nRow );
	if( pcRow == NULL )
		return NULL;
	int nIndex = pcRow->GetCookie().AsInt32();
	const std::vector<InputAddonInfo> &cAddons = m_pcManager->GetAddons();
	if( nIndex < 0 || nIndex >= ( int )cAddons.size() )
		return NULL;
	return &cAddons[nIndex];
}

void AddonsWindow::ShowSelection()
{
	const InputAddonInfo *pcInfo = Selected();
	if( pcInfo == NULL )
	{
		m_pcPath->SetString( "Select an add-on" );
		m_pcEnabled->SetValue( false, false );
		m_pcEnabled->SetEnable( false );
		return;
	}
	m_pcPath->SetString( pcInfo->m_cPath );
	m_pcEnabled->SetValue( pcInfo->m_bEnabled, false );
	m_pcEnabled->SetEnable( true );
}

void AddonsWindow::UpdateRow( int nRow )
{
	ListViewStringRow *pcRow = static_cast<ListViewStringRow *>( m_pcList->GetRow( nRow ) );
	if( pcRow == NULL )
		return;
	int nIndex = pcRow->GetCookie().AsInt32();
	const std::vector<InputAddonInfo> &cAddons = m_pcManager->GetAddons();
	if( nIndex < 0 || nIndex >= ( int )cAddons.size() )
		return;
	const InputAddonInfo &cInfo = cAddons[nIndex];
	pcRow->SetString( 2, cInfo.m_bEnabled ? "Yes" : "No" );
	pcRow->SetString( 3, status_text( cInfo, m_pcManager->IsServerRunning() ) );
	m_pcList->InvalidateRow( nRow, ListView::INV_VISUAL );
}

/* Turning a device off takes its keyboard or mouse away at once, so ask */
void AddonsWindow::RequestEnabled( bool bEnabled )
{
	const InputAddonInfo *pcInfo = Selected();
	if( pcInfo == NULL )
		return;
	if( pcInfo->m_bEnabled == bEnabled )
	{
		ShowSelection();
		return;
	}

	if( !bEnabled && pcInfo->m_eType == INPUT_ADDON_DEVICE && m_pcManager->IsServerRunning() )
	{
		m_ePendingType = pcInfo->m_eType;
		m_cPendingName = pcInfo->m_cName;
		String cText = String( "Disabling the device add-on \"" ) + pcInfo->m_cName +
			"\" stops its input devices now.\n\n"
			"If it drives your only keyboard or mouse you will have to turn it\n"
			"back on with another device, or by editing\n"
			"/system/config/inputserver/Settings.";
		Alert *pcAlert = new Alert( String( "Disable " ) + pcInfo->m_cName + "?", cText, Alert::ALERT_QUESTION, 0, "Disable", "Cancel", NULL );
		pcAlert->CenterInWindow( this );
		pcAlert->Go( new Invoker( new Message( M_DISABLE_ANSWER ), this ) );
		return;
	}

	Apply( pcInfo->m_eType, pcInfo->m_cName, bEnabled );
}

void AddonsWindow::Apply( InputAddonType eType, const String &cName, bool bEnabled )
{
	status_t nError = m_pcManager->SetEnabled( eType, cName, bEnabled );
	const InputAddonInfo *pcInfo = m_pcManager->FindAddon( eType, cName );

	int nRow = m_pcList->GetFirstSelected();
	if( nRow >= 0 )
		UpdateRow( nRow );
	ShowSelection();

	String cWhat = cName + " (" + type_text( eType ) + ")";
	if( nError < 0 )
	{
		/* The setting may still be saved (an add-on that fails to load stays
		 * enabled); say what happened */
		String cText = String( "Could not " ) + ( bEnabled ? "enable " : "disable " ) + cWhat + ":\n\n" + error_text( nError );
		if( bEnabled && pcInfo != NULL && pcInfo->m_bEnabled )
			cText += "\n\nIt stays enabled and will be tried again at the next start.";
		Alert *pcAlert = new Alert( "Input Add-ons", cText, Alert::ALERT_WARNING, 0, "OK", NULL );
		pcAlert->CenterInWindow( this );
		pcAlert->Go( new Invoker( new Message( M_ALERT_CLOSED ), this ) );
		SetStatus( String( "Could not change " ) + cWhat );
		return;
	}

	if( !m_pcManager->IsServerRunning() )
		SetStatus( cWhat + ( bEnabled ? " enabled" : " disabled" ) + " for the next start" );
	else if( bEnabled )
		SetStatus( cWhat + ( pcInfo != NULL && pcInfo->m_bLoaded ? " enabled and running" : " enabled" ) );
	else
		SetStatus( cWhat + " disabled and unloaded" );
}

void AddonsWindow::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_SELECTION:
			ShowSelection();
			break;
		case M_INVOKED:
		{
			const InputAddonInfo *pcInfo = Selected();
			if( pcInfo != NULL )
				RequestEnabled( !pcInfo->m_bEnabled );
			break;
		}
		case M_ENABLED:
			RequestEnabled( m_pcEnabled->GetValue().AsBool() );
			break;
		case M_REFRESH:
			Refresh();
			break;
		case M_DISABLE_ANSWER:
		{
			int32 nWhich = 1;
			pcMessage->FindInt32( "which", &nWhich );
			if( nWhich == 0 )
				Apply( m_ePendingType, m_cPendingName, false );
			else
				ShowSelection();	/* put the check box back */
			break;
		}
		case M_ALERT_CLOSED:
			break;
		default:
			Window::HandleMessage( pcMessage );
			break;
	}
}
