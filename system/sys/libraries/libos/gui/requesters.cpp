/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 Syllable Team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */
#include <gui/requesters.h>
#include <gui/desktop.h>
#include <gui/font.h>
#include <util/invoker.h>
#include <util/shortcutkey.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

#include <math.h>
#include <algorithm>

using namespace os;


// The alert's spacing, in pixels
static const float ALERT_PADDING = 20.0f;
static const float ALERT_ICON_SIZE = 40.0f;
static const float ALERT_ICON_GAP = 14.0f;
static const float ALERT_TEXT_WIDTH = 340.0f;
static const float ALERT_LINE_GAP = 6.0f;
static const float ALERT_BUTTON_GAP = 8.0f;
static const float ALERT_BUTTON_MIN_WIDTH = 84.0f;
static const float ALERT_MIN_WIDTH = 300.0f;

// Handler ids for on_button(), above View's own
static const HandlerId FIRST_ALERT_HANDLER = 0x50000000;

class AlertView::Private
{
	public:
	Private() {
		m_pcBitmap = NULL;
		m_nIcon = -1;
		m_pcHeading = NULL;
		m_pcBody = NULL;
		m_nDefault = -1;
	}
	
	~Private() {
	}

	// Place the heading, text and buttons, and work out the view's size
	void Layout()
	{
		Rect cIcon = IconFrame();
		const float vTextLeft = cIcon.IsValid() ? cIcon.right + 1.0f + ALERT_ICON_GAP : ALERT_PADDING;

		// The text's natural size, wrapped at ALERT_TEXT_WIDTH
		Point cHeading( 0.0f, 0.0f );
		if( m_pcHeading->GetString().size() > 0 )
			cHeading = m_pcHeading->GetPreferredSize( false );
		Point cBody( 0.0f, 0.0f );
		if( m_pcBody->GetString().size() > 0 )
			cBody = m_pcBody->GetPreferredSize( false );
		float vTextWidth = std::max( cHeading.x, cBody.x );

		// The buttons share one width
		Point cButton( ALERT_BUTTON_MIN_WIDTH, 0.0f );
		for( uint i = 0; i < m_cButtons.size(); ++i )
		{
			Point cSize = m_cButtons[i]->GetPreferredSize( false );
			cButton.x = std::max( cButton.x, ceilf( cSize.x ) );
			cButton.y = std::max( cButton.y, ceilf( cSize.y ) );
		}
		const float vRow = m_cButtons.empty() ? 0.0f : m_cButtons.size() * cButton.x + ( m_cButtons.size() - 1 ) * ALERT_BUTTON_GAP;

		float vWidth = std::max( vTextLeft + vTextWidth + ALERT_PADDING, vRow + ALERT_PADDING * 2.0f );
		vWidth = ceilf( std::max( vWidth, ALERT_MIN_WIDTH ) );
		vTextWidth = vWidth - vTextLeft - ALERT_PADDING;

		// The text column
		float y = ALERT_PADDING;
		if( cHeading.y > 0.0f )
		{
			m_pcHeading->SetFrame( Rect( vTextLeft, y, vTextLeft + vTextWidth - 1.0f, y + cHeading.y - 1.0f ) );
			m_pcHeading->Show( true );
			y += cHeading.y + ( cBody.y > 0.0f ? ALERT_LINE_GAP : 0.0f );
		}
		else
			m_pcHeading->Show( false );
		if( cBody.y > 0.0f )
		{
			m_pcBody->SetFrame( Rect( vTextLeft, y, vTextLeft + vTextWidth - 1.0f, y + cBody.y - 1.0f ) );
			m_pcBody->Show( true );
			y += cBody.y;
		}
		else
			m_pcBody->Show( false );
		if( cIcon.IsValid() )
			y = std::max( y, cIcon.bottom + 1.0f );

		// The buttons, along the bottom right
		y += ALERT_PADDING;
		float x = vWidth - ALERT_PADDING - vRow;
		for( uint i = 0; i < m_cButtons.size(); ++i )
		{
			m_cButtons[i]->SetFrame( Rect( x, y, x + cButton.x - 1.0f, y + cButton.y - 1.0f ) );
			x += cButton.x + ALERT_BUTTON_GAP;
		}
		if( !m_cButtons.empty() )
			y += cButton.y;

		m_cMinSize = Point( vWidth, ceilf( y + ALERT_PADDING ) );
	}

	// Where the icon goes; invalid without one
	Rect IconFrame() const
	{
		if( m_pcBitmap != NULL )
		{
			Rect cBounds = m_pcBitmap->GetBounds();
			return Rect( ALERT_PADDING, ALERT_PADDING, ALERT_PADDING + cBounds.Width(), ALERT_PADDING + cBounds.Height() );
		}
		if( m_nIcon >= 0 )
			return Rect( ALERT_PADDING, ALERT_PADDING, ALERT_PADDING + ALERT_ICON_SIZE - 1.0f, ALERT_PADDING + ALERT_ICON_SIZE - 1.0f );
		return Rect( 0.0f, 0.0f, -1.0f, -1.0f );
	}
	
	public:
    std::vector<Button*> m_cButtons;
    StringView*    m_pcHeading;
    StringView*    m_pcBody;
    Point		   m_cMinSize;
    Bitmap*        m_pcBitmap;
	int            m_nIcon;		// A graphics::ControlLook::AlertIcon, or -1
	int            m_nDefault;
};

class Alert::Private
{
	public:
	Private() {
		m_pcView = NULL;
		m_hMsgPort = -1;
		m_pcInvoker = NULL;
		m_nCancel = -1;
		m_nNextId = FIRST_ALERT_HANDLER;
	}

	~Private() {
		if( m_hMsgPort != -1 )
		{
			delete_port( m_hMsgPort );
		}
		if( m_pcInvoker )
		{
			delete m_pcInvoker;
		}	
	}

	// The parts the constructors share
	void Init( Alert* pcAlert, const String& cText, va_list pArgs, Bitmap* pcBitmap, int nIcon, int nFlags )
	{
		if( nFlags > 0 )
			pcAlert->SetFlags( nFlags | WND_MODAL );

		m_pcView = new AlertView( cText, pArgs, pcBitmap );
		m_pcView->m->m_nIcon = nIcon;
		pcAlert->AddChild( m_pcView );

		const int nCount = m_pcView->m->m_cButtons.size();
		pcAlert->SetDefaultButton( nCount - 1 );
		pcAlert->SetCancelButton( nCount > 0 ? 0 : -1 );
		Relayout( pcAlert, true );
	}

	// Size the window to the view, and centre it on the screen if bCentre
	void Relayout( Alert* pcAlert, bool bCentre )
	{
		m_pcView->m->Layout();
		Point cSize = m_pcView->GetPreferredSize( false );
		m_pcView->ResizeTo( cSize - Point( 1.0f, 1.0f ) );
		pcAlert->ResizeTo( cSize - Point( 1.0f, 1.0f ) );
		if( bCentre )
		{
			Desktop cDesktop;
			pcAlert->MoveTo( floorf( cDesktop.GetResolution().x / 2 - cSize.x / 2 ), floorf( cDesktop.GetResolution().y / 2 - cSize.y / 2 ) );
		}
		m_pcView->Invalidate( true );
		pcAlert->Flush();
	}

	HandlerId NextId()
	{
		return m_nNextId++;
	}
	
	public:
    AlertView* m_pcView;
    Invoker*   m_pcInvoker;
    port_id    m_hMsgPort;
    int        m_nCancel;
    String     m_cHeading;
    HandlerId  m_nNextId;
    CallbackList<int> m_cButtonHandlers;
};

class ProgressView::Private
{
	public:
	Private() {
	}
	
	~Private() {
	}
	
	public:
    StringView* m_pcPathName;
    StringView* m_pcFileName;
    Button*     m_pcCancel;
    Button*     m_pcSkip;
};

class ProgressRequester::Private
{
	public:
	Private() {
	}
	
	~Private() {
	}
	
	public:
    ProgressView*	m_pcProgView;
    volatile bool m_bDoCancel;
    volatile bool m_bDoSkip;
};

/** Initialize the Alert.
 * \par Description:
 *	The Alert is like a Messagebox in windows.  It provides a way to show errors,
 *  About boxes or even tips without having to create your own Window. 
 * \param cTitle - The title of the window.
 * \param cText  - The text that will be shown in the Alert.  It wraps; '\\n' starts a new line.
   \param nFlags - The flags that will be passed to the appserver to tell the appserver what options
   				   when creating this Alert. The Alert is always modal (WND_MODAL): it blocks the other windows of its application until it closes.
 * \param ...    - The name of buttons to create(IE: would be like "ok" or "cancel").  You can create 
 					more than one button(IE: new Alert("Title","Text",WND_NOT_RESIZABLE,"OK", "CANCEL",NULL);).  Caveat: Make sure to add "NULL" to the end of the of the constructor.
 * \sa Go() 
 * \author	Kurt Skauen (kurt@atheos.cx) with modifications by Rick Caudill
 *****************************************************************************/
Alert::Alert( const String & cTitle, const String & cText, int nFlags, ... ):Window( Rect( 100, 50, 100, 50 ), "alert_window", cTitle.c_str(), WND_NOT_RESIZABLE | WND_NO_ZOOM_BUT | WND_NO_DEPTH_BUT | WND_MODAL )
{
	m = new Private;

	va_list pArgs;
	va_start( pArgs, nFlags );
	m->Init( this, cText, pArgs, NULL, -1, nFlags );
	va_end( pArgs );
}

/** Initialize the Alert.
 * \par Description:
 *	Like the constructor above, with your own picture in place of an icon.
 * \param cTitle   - The title of the window.
 * \param cText    - The text that will be shown in the Alert.
 * \param pcBitmap - Bitmap that will show up in the Alert Window.  The caller keeps it,
 *                   and it must outlive the Alert.
 * \param nFlags   - The flags that will be passed to the appserver to tell the appserver what options
   				     when creating this. The Alert is always modal (WND_MODAL): it blocks the other windows of its application until it closes.
 * \param ...      - The name of buttons to create, then NULL.
 * \sa Go() 
 * \author	Kurt Skauen (kurt@atheos.cx) with modifications by Rick Caudill
 *****************************************************************************/
Alert::Alert( const String & cTitle, const String & cText, Bitmap * pcBitmap, int nFlags, ... ):Window( Rect( 100, 50, 100, 50 ), "alert_window", cTitle.c_str(), WND_NOT_RESIZABLE | WND_NO_ZOOM_BUT | WND_NO_DEPTH_BUT | WND_MODAL )
{
	m = new Private;

	va_list pArgs;
	va_start( pArgs, nFlags );
	m->Init( this, cText, pArgs, pcBitmap, -1, nFlags );
	va_end( pArgs );
}


/** Initialize the Alert.
 * \par Description:
 *	Like the first constructor, with one of the look's icons.
 * \param cTitle    - The title of the window.
 * \param cText     - The text that will be shown in the Alert.
 * \param nAlertNum - The icon: new Alert( "Title", "Text", Alert::ALERT_WARNING, 0, "OK", NULL );
 * \param nFlags    - The flags that will be passed to the appserver to tell the appserver what options
   				       when creating this. The Alert is always modal (WND_MODAL): it blocks the other windows of its application until it closes.
 * \param ...       - The name of buttons to create, then NULL.
 * \sa Go() 
 * \author	Kurt Skauen (kurt@atheos.cx) with modifications by Rick Caudill
 *****************************************************************************/
Alert::Alert( const String & cTitle, const String & cText, alert_icon nAlertNum, int nFlags, ... ):Window( Rect( 100, 50, 100, 50 ), "alert_window", cTitle.c_str(), WND_NOT_RESIZABLE | WND_NO_ZOOM_BUT | WND_NO_DEPTH_BUT | WND_MODAL )
{
	m = new Private;

	int nIcon = -1;
	switch ( nAlertNum )
	{
	case ALERT_WARNING:
		nIcon = graphics::ControlLook::ALERT_ICON_WARNING;
		break;
	case ALERT_INFO:
		nIcon = graphics::ControlLook::ALERT_ICON_INFO;
		break;
	case ALERT_QUESTION:
		nIcon = graphics::ControlLook::ALERT_ICON_QUESTION;
		break;
	case ALERT_TIP:
		nIcon = graphics::ControlLook::ALERT_ICON_TIP;
		break;
	case ALERT_ERROR:
		nIcon = graphics::ControlLook::ALERT_ICON_ERROR;
		break;
	default:
		break;
	}

	va_list pArgs;
	va_start( pArgs, nFlags );
	m->Init( this, cText, pArgs, NULL, nIcon, nFlags );
	va_end( pArgs );
}

/** Initialize the Alert.
 * \par Description:
 *	The Alert is like a Messagebox in windows.  It provides a way to show errors,
 *  About boxes or even tips without having to create your own Window.    When you 
 *  invoke this constructor, you will be able to add a view to the Alert.  This way you can 
 *  create your own specialized Alert.  Such an Alert has no buttons of its own, so
 *  SetHeading(), SetButtonStyle() and the like do nothing.
 * \param cTitle    - The title of the window.
 * \param pcView -  The view that will be added to the Alert   
 * \par Example:  If the View that is added to the Alert has another control
 *                on it, you must invoke Control::SetTarget(Messenger*)
 * \code
 *  Window* pcWindow = new Window(Rect(100,100,500,500),"","Alert test")
 *  View* pcView = new View(Rect(),"");
 *  Button* pcButton  = new Button(Rect(),"","Ok", new Message(NULL));
 *  pcButton->SetTarget(pcWindow) //bad example, but it shows how to do it
 *  Alert * pcAlert("Test",pcView);
 * \endcode
 * \sa Go() 
 * \author	Rick Caudill(cau0730@cup.edu)
 *****************************************************************************/
Alert::Alert( const String & cTitle, os::View * pcView ):Window( Rect( 100, 50, pcView->GetBounds().Width(  ) + 100, pcView->GetBounds(  ).Height(  ) + 50 ), "alert_window", cTitle.c_str(  ), WND_NOT_RESIZABLE | WND_NO_ZOOM_BUT | WND_NO_DEPTH_BUT | WND_MODAL )
{
	m = new Private;

	AddChild( pcView );
}

Alert::~Alert()
{
	delete m;
}

/** Show cHeading in bold above the text.
 * \par Description:
 *	A short summary, such as "Delete notes.txt?".  The text below it then
 *	says the rest.  An empty heading (the default) shows none.
 *****************************************************************************/
void Alert::SetHeading( const String& cHeading )
{
	m->m_cHeading = cHeading;
	if( m->m_pcView == NULL )
		return;
	m->m_pcView->m->m_pcHeading->SetString( cHeading );
	m->Relayout( this, !IsVisible() );
}

const String& Alert::GetHeading() const
{
	return m->m_cHeading;
}

int Alert::GetButtonCount() const
{
	return m->m_pcView != NULL ? int( m->m_pcView->m->m_cButtons.size() ) : 0;
}

Button* Alert::GetButton( int nIndex ) const
{
	if( nIndex < 0 || nIndex >= GetButtonCount() )
		return NULL;
	return m->m_pcView->m->m_cButtons[nIndex];
}

/** Give button nIndex another style.
 * \par Description:
 *	Use Button::STYLE_DESTRUCTIVE for a button that deletes or throws work
 *	away.  The default button gets Button::STYLE_ACCENT unless you change it
 *	here (call this after SetDefaultButton()).
 *****************************************************************************/
void Alert::SetButtonStyle( int nIndex, Button::Style eStyle )
{
	Button* pcButton = GetButton( nIndex );
	if( pcButton == NULL )
		return;
	pcButton->SetStyle( eStyle );
	m->Relayout( this, !IsVisible() );
}

/** Make button nIndex the one Enter presses.
 * \par Description:
 *	It is drawn with the accent and has the focus when the alert opens.
 *	The last button is the default until you call this; -1 means none.
 *****************************************************************************/
void Alert::SetDefaultButton( int nIndex )
{
	if( m->m_pcView == NULL )
		return;
	AlertView::Private* v = m->m_pcView->m;
	Button* pcOld = GetButton( v->m_nDefault );
	if( pcOld != NULL && pcOld->GetStyle() == Button::STYLE_ACCENT )
		pcOld->SetStyle( Button::STYLE_NORMAL );

	Button* pcNew = GetButton( nIndex );
	v->m_nDefault = pcNew != NULL ? nIndex : -1;
	if( pcNew != NULL && pcNew->GetStyle() == Button::STYLE_NORMAL )
		pcNew->SetStyle( Button::STYLE_ACCENT );
	Window::SetDefaultButton( pcNew );
	if( pcNew != NULL && IsVisible() )
		pcNew->MakeFocus();
}

/** Make button nIndex the one Escape presses; -1 for none.
 *****************************************************************************/
void Alert::SetCancelButton( int nIndex )
{
	if( m->m_nCancel >= 0 )
		RemoveShortcut( ShortcutKey( VK_ESCAPE ) );
	m->m_nCancel = GetButton( nIndex ) != NULL ? nIndex : -1;
	if( m->m_nCancel >= 0 )
		AddShortcut( ShortcutKey( VK_ESCAPE ), new Message( m->m_nCancel ) );
}

/** Call fnHandler with the index of the button that closed the alert.
 * \par Description:
 *	It runs in the alert's thread, before Go() returns or the invoker is
 *	told.  Post a message to your own window to touch its views.
 * \return An id for remove_handler().
 *****************************************************************************/
HandlerId Alert::on_button( ButtonHandler fnHandler )
{
	return m->m_cButtonHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

bool Alert::remove_handler( HandlerId nId )
{
	return m->m_cButtonHandlers.Remove( nId );
}

void Alert::HandleMessage( Message * pcMessage )
{
	if( m->m_pcView != NULL && pcMessage->GetCode() >= 0 && pcMessage->GetCode() < int32 ( m->m_pcView->m->m_cButtons.size(  ) ) )
	{
		const int nButton = pcMessage->GetCode();
		m->m_cButtonHandlers( nButton );

		if( m->m_hMsgPort >= 0 )
		{
			send_msg( m->m_hMsgPort, nButton, NULL, 0 );
		}
		else
		{
			if( m->m_pcInvoker != NULL )
			{
				Message *pcMsg = m->m_pcInvoker->GetMessage();

				if( pcMsg == NULL )
				{
					dbprintf( "Error: Invoker registered with this Alert requester does not have a message!\n" );
				}
				else
				{
					pcMsg->AddInt32( "which", nButton );
					m->m_pcInvoker->Invoke();
				}
			}
			PostMessage( M_QUIT );
		}
	}
	else
	{
		Window::HandleMessage( pcMessage );
	}
}

/** Show the alert and wait for a button.
 * \return The index of the button, or -1 on an error.
 *****************************************************************************/
int Alert::Go()
{
	uint32 nCode;
	int nError;

	m->m_hMsgPort = create_port( "alert_port", DEFAULT_PORT_SIZE );

	Show();
	MakeFocus();
	if( m->m_hMsgPort < 0 )
	{
		dbprintf( "Alert::WaitForSelection() failed to create message port\n" );
		PostMessage( M_QUIT );
		return ( -1 );
	}
	nError = get_msg( m->m_hMsgPort, &nCode, NULL, 0 );
	if( nError < 0 )
	{
		PostMessage( M_QUIT );
		return ( -1 );
	}
	else
	{
		PostMessage( M_QUIT );
		return ( nCode );
	}
}

/** Show the alert and return at once.
 * \par Description:
 *	When a button closes the alert, pcInvoker's message is sent with the
 *	button's index as "which".  pcInvoker may be NULL when on_button() is
 *	all you need.  The alert takes ownership of pcInvoker.
 *****************************************************************************/
void Alert::Go( Invoker * pcInvoker )
{
	m->m_pcInvoker = pcInvoker;
	Show();
	MakeFocus();
}

AlertView::AlertView( const String & cText, va_list pButtons, Bitmap * pcBitmap ):View( Rect( 0, 0, 1, 1 ), "alert", CF_FOLLOW_ALL, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	m->m_pcBitmap = pcBitmap;

	m->m_pcHeading = new StringView( Rect( 0, 0, 1, 1 ), "heading", "", DTF_ALIGN_LEFT | DTF_ALIGN_TOP );
	m->m_pcHeading->SetStyle( StringView::STYLE_HEADING );
	m->m_pcHeading->SetWrap( true );
	m->m_pcHeading->SetWrapWidth( ALERT_TEXT_WIDTH );
	m->m_pcHeading->SetAccelShown( false );
	AddChild( m->m_pcHeading );

	m->m_pcBody = new StringView( Rect( 0, 0, 1, 1 ), "text", cText, DTF_ALIGN_LEFT | DTF_ALIGN_TOP );
	m->m_pcBody->SetWrap( true );
	m->m_pcBody->SetWrapWidth( ALERT_TEXT_WIDTH );
	m->m_pcBody->SetAccelShown( false );
	AddChild( m->m_pcBody );

	const char *pzButName;
	uint i = 0;
	while( ( pzButName = va_arg( pButtons, const char * ) ) != NULL )
	{
		Button *pcButton = new Button( Rect( 0, 0, 1, 1 ), pzButName, pzButName, new Message( i++ ) );

		m->m_cButtons.push_back( pcButton );
		AddChild( pcButton );
		pcButton->SetTabOrder();
	}

	m->Layout();
}

AlertView::~AlertView()
{
	delete m;
}

void AlertView::AllAttached()
{
	View::AllAttached();
	if( m->m_cButtons.empty() )
		return;
	if( m->m_nDefault >= 0 && m->m_nDefault < int( m->m_cButtons.size() ) )
		m->m_cButtons[m->m_nDefault]->MakeFocus();
	else
		m->m_cButtons[0]->MakeFocus();
}

Point AlertView::GetPreferredSize( bool bLargest )
{
	return ( m->m_cMinSize );
}

void AlertView::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}

void AlertView::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void AlertView::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	pcLook->DrawBackground( cGraphics, this, GetBounds(), 0 );

	const Rect cIcon = m->IconFrame();
	if( !cIcon.IsValid() )
		return;
	if( m->m_pcBitmap != NULL )
		cGraphics.DrawBitmap( m->m_pcBitmap, m->m_pcBitmap->GetBounds(), cIcon );
	else
		pcLook->DrawAlertIcon( cGraphics, this, cIcon, graphics::ControlLook::AlertIcon( m->m_nIcon ), 0 );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

ProgressRequester::ProgressRequester( const Rect & cFrame, const String& cName, const String& cTitle, bool bCanSkip ):Window( cFrame, cName, cTitle )
{
	m = new Private;

	Lock();
	m->m_bDoCancel = false;
	m->m_bDoSkip = false;

	m->m_pcProgView = new ProgressView( GetBounds(), bCanSkip );
	AddChild( m->m_pcProgView );
	Unlock();
}

ProgressRequester::~ProgressRequester()
{
	delete m;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressRequester::HandleMessage( Message * pcMessage )
{
	switch ( pcMessage->GetCode() )
	{
	case IDC_CANCEL:
		m->m_bDoCancel = true;
		break;
	case IDC_SKIP:
		m->m_bDoSkip = true;
		break;
	default:
		Handler::HandleMessage( pcMessage );
		break;
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

bool ProgressRequester::DoCancel() const
{
	return ( m->m_bDoCancel );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

bool ProgressRequester::DoSkip()
{
	bool bSkip = m->m_bDoSkip;

	m->m_bDoSkip = false;
	return ( bSkip );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressRequester::SetPathName( const String& cString )
{
	m->m_pcProgView->m->m_pcPathName->SetString( cString );
	m->m_bDoSkip = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressRequester::SetFileName( const String& cString )
{
	m->m_pcProgView->m->m_pcFileName->SetString( cString );
	m->m_bDoSkip = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

ProgressView::ProgressView( const Rect & cFrame, bool bCanSkip ):View( cFrame, "progress_view", CF_FOLLOW_ALL )
{
	m = new Private;

	m->m_pcFileName = new StringView( Rect( 0, 0, 1, 1 ), "file_name", "" );
	m->m_pcPathName = new StringView( Rect( 0, 0, 1, 1 ), "path_name", "" );
	m->m_pcCancel = new Button( Rect( 0, 0, 1, 1 ), "cancel", "Cancel", new Message( ProgressRequester::IDC_CANCEL ) );
	if( bCanSkip )
	{
		m->m_pcSkip = new Button( Rect( 0, 0, 1, 1 ), "skip", "Skip", new Message( ProgressRequester::IDC_SKIP ) );
	}
	else
	{
		m->m_pcSkip = NULL;
	}

	AddChild( m->m_pcPathName );
	AddChild( m->m_pcFileName );
	AddChild( m->m_pcCancel );

	if( m->m_pcSkip != NULL )
	{
		AddChild( m->m_pcSkip );
	}

	m->m_pcPathName->SetBgColor( 220, 220, 220 );
	m->m_pcPathName->SetFgColor( get_default_color( COL_TEXT ) );

	m->m_pcFileName->SetBgColor( 220, 220, 220 );
	m->m_pcFileName->SetFgColor( get_default_color( COL_TEXT ) );

	Layout( GetBounds() );
}

ProgressView::~ProgressView()
{
	delete m;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressView::Paint( const Rect & cUpdateRect )
{
	SetFgColor( 220, 220, 220 );
	FillRect( cUpdateRect );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressView::FrameSized( const Point & cDelta )
{
	Layout( GetBounds() );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void ProgressView::Layout( const Rect & cBounds )
{
	Point cSize1 = m->m_pcCancel->GetPreferredSize( false );
	Point cSize2;

	if( m->m_pcSkip != NULL )
	{
		cSize2 = m->m_pcSkip->GetPreferredSize( false );
	}
	else
	{
		cSize2 = cSize1;
	}

	Point cStrSize = m->m_pcFileName->GetPreferredSize( false );

	cStrSize.x = cBounds.Width() - 9.0f;

	if( cSize2.x > cSize1.x )
	{
		cSize1.x = cSize2.x;
	}
	if( cSize2.y > cSize1.y )
	{
		cSize1.y = cSize2.y;
	}

	if( m->m_pcSkip != NULL )
	{
		m->m_pcSkip->ResizeTo( cSize1 );
	}
	m->m_pcCancel->ResizeTo( cSize1 );

	Point cPos1 = cBounds.RightBottom() - cSize1 - Point( 5, 5 );
	Point cPos2 = cPos1;

	cPos2.x -= cSize1.x + 5;

	float nCenter = ( ( cBounds.Height() + 1.0f ) - cSize1.y - 5.0f ) / 2.0f;

	m->m_pcPathName->ResizeTo( cStrSize );
	m->m_pcPathName->MoveTo( 5, nCenter - cStrSize.y / 2 - cStrSize.y );

	m->m_pcFileName->ResizeTo( cStrSize );
	m->m_pcFileName->MoveTo( 5, nCenter - cStrSize.y / 2 + cStrSize.y );

	if( m->m_pcSkip != NULL )
	{
		m->m_pcSkip->MoveTo( cPos1 );
		m->m_pcCancel->MoveTo( cPos2 );
	}
	else
	{
		m->m_pcCancel->MoveTo( cPos1 );
	}
	Flush();
}



