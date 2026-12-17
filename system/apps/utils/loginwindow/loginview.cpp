#include "loginview.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>

#include <atheos/msgport.h>
#include <gui/window.h>
#include <gui/textfield.h>
#include <gui/button.h>
#include <gui/dropdownmenu.h>
#include <gui/menu.h>
#include <gui/image.h>
#include <gui/guidefines.h>
#include <storage/file.h>
#include <util/application.h>
#include <util/messenger.h>
#include <util/message.h>
#include <util/keymap.h>
#include <util/servicemanager.h>
#include <graphics/graphics.h>
#include <graphics/colour.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <graphics/gfont.h>
#include <servers/libserver/protocol.h>

using namespace graphics;

enum
{
	M_POWER_OFF = 1,
	M_RESTART
};

/* Pyro's colours (the website's and the Pyro theme's) */
static const Colour BG_TOP( 0.106, 0.106, 0.122 );			/* #1b1b1f */
static const Colour BG_BOTTOM( 0.055, 0.055, 0.063 );		/* #0e0e10 */
static const Colour FLAME_RED( 0.910, 0.263, 0.180 );		/* #e8432e */
static const Colour FLAME_ORANGE( 1.000, 0.541, 0.239 );	/* #ff8a3d */
static const Colour FLAME_AMBER( 1.000, 0.690, 0.180 );	/* #ffb02e */
static const Colour TEXT( 0.906, 0.902, 0.890 );			/* #e7e6e3 */
static const Colour TEXT_QUIET( 0.906, 0.902, 0.890, 0.62 );
static const Colour ERROR_TEXT( 1.000, 0.478, 0.420 );

static const float CARD_WIDTH = 380.0f;
static const float CARD_HEIGHT = 256.0f;
static const float AVATAR = 96.0f;
static const float ROW_AVATAR = 40.0f;
static const float ROW_STEP = 56.0f;
static const float BAR_HEIGHT = 48.0f;

static Colour with_alpha( const Colour &cColour, double vAlpha )
{
	return Colour( cColour.m_nRed, cColour.m_nGreen, cColour.m_nBlue, vAlpha );
}

/* The default font, vScale times as big */
static GFont scaled_font( double vScale, eFontWeight eWeight = FONT_WEIGHT_NORMAL )
{
	GFont cFont;
	if( cFont.IsAbsoluteSize() )
		cFont.SetAbsoluteSize( cFont.GetSize() * vScale );
	else
		cFont.SetSize( int( cFont.GetSize() * vScale + 0.5 ) );
	cFont.SetWeight( eWeight );
	return cFont;
}

static void draw_text( Graphics &cGraphics, const os::Rect &cRect, const std::string &cText, const GFont &cFont,
					   const Colour &cColour, eAlignmentMode eAlign = TEXTLAYOUT_ALIGN_CENTER )
{
	cGraphics.SetFont( cFont );
	PenStyle cPen( cColour );
	cGraphics.SetPen( cPen );
	cGraphics.DrawText( cRect, cText.c_str(), eAlign, false, TEXTLAYOUT_ALIGN_MIDDLE );
}

static Shape circle( const os::Rect &cRect )
{
	Shape cShape;
	cShape.Arc( os::Point( ( cRect.left + cRect.right + 1 ) / 2, ( cRect.top + cRect.bottom + 1 ) / 2 ),
				( cRect.Width() + 1 ) / 2, 0.0, 2.0 * M_PI );
	cShape.CloseShape();
	return cShape;
}

static os::Rect centred( float vCentreX, float vTop, float vWidth, float vHeight )
{
	float vLeft = floor( vCentreX - vWidth / 2 );
	return os::Rect( vLeft, vTop, vLeft + vWidth - 1, vTop + vHeight - 1 );
}

/* The password field: Enter logs in (not on_commit(), which also fires
   when the field loses the focus after an edit, e.g. a click on Power).
   Up and Down (and Alt+Left/Right) choose the user, the keys a one-line
   password field has no use for. */
class PasswordField : public os::TextField
{
public:
	PasswordField( LoginView *pcLogin )
		: os::TextField( os::Rect(), "password", "", NULL, os::CF_FOLLOW_NONE,
						 os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE | os::WID_TRANSPARENT )
	{
		m_pcLogin = pcLogin;
	}

protected:
	virtual bool PreKeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
	{
		const bool bAlt = ( nQualifiers & os::QUAL_ALT ) != 0;
		switch( pzString[0] )
		{
			case os::VK_ENTER:
				m_pcLogin->LogIn();
				return true;
			case os::VK_UP_ARROW:
				m_pcLogin->SelectNextUser( -1 );
				return true;
			case os::VK_DOWN_ARROW:
				m_pcLogin->SelectNextUser( 1 );
				return true;
			case os::VK_LEFT_ARROW:
				if( !bAlt )
					break;
				m_pcLogin->SelectNextUser( -1 );
				return true;
			case os::VK_RIGHT_ARROW:
				if( !bAlt )
					break;
				m_pcLogin->SelectNextUser( 1 );
				return true;
		}
		return os::TextField::PreKeyDown( pzString, pzRawString, nQualifiers );
	}

private:
	LoginView *m_pcLogin;
};

LoginView::LoginView( const os::Rect &cFrame )
	: os::View( cFrame, "login_view", os::CF_FOLLOW_ALL, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE )
{
	m_cUsers = load_login_users();
	for( size_t i = 0; i < m_cUsers.size(); i++ )
	{
		os::BitmapImage *pcPicture = NULL;
		if( !m_cUsers[i].cPicture.empty() )
		{
			try
			{
				os::File cFile( m_cUsers[i].cPicture );
				pcPicture = new os::BitmapImage( &cFile );
			}
			catch( ... )
			{
				pcPicture = NULL;
			}
		}
		m_cPictures.push_back( pcPicture );
	}
	m_nUser = m_cUsers.empty() ? -1 : 0;

	char zHost[256];
	if( gethostname( zHost, sizeof( zHost ) ) == 0 )
	{
		zHost[sizeof( zHost ) - 1] = '\0';
		m_cHost = zHost;
	}

	m_pcPassword = new PasswordField( this );
	m_pcPassword->SetPasswordMode( true );
	m_pcPassword->SetPlaceholder( "Password" );
	m_pcPassword->on_changed( [this]( const os::String & ) { ClearError(); } );
	AddChild( m_pcPassword );

	m_pcLogIn = new os::Button( os::Rect(), "log_in", "Log in", NULL, os::CF_FOLLOW_NONE );
	m_pcLogIn->on_click( [this]() { LogIn(); } );
	AddChild( m_pcLogIn );

	m_pcKeymap = new os::DropdownMenu( os::Rect(), "keymap", os::CF_FOLLOW_NONE );
	m_pcKeymap->SetReadOnly( true );
	os::String cCurrent;
	os::Application::GetInstance()->GetKeyboardConfig( &cCurrent, NULL, NULL );
	std::vector<os::String> cNames = os::Keymap::GetKeymapNames();
	for( size_t i = 0; i < cNames.size(); i++ )
	{
		m_pcKeymap->AppendItem( cNames[i] );
		if( cCurrent == os::Keymap::GetKeymapDirectory() + cNames[i] )
			m_pcKeymap->SetSelection( i, false );
	}
	m_pcKeymap->on_selection_changed( [this]( int, bool ) { KeymapChosen(); } );
	AddChild( m_pcKeymap );

	m_pcPower = new os::Button( os::Rect(), "power", "Power\xe2\x80\xa6", NULL, os::CF_FOLLOW_NONE );
	m_pcPower->on_click( [this]() { OpenPowerMenu(); } );
	AddChild( m_pcPower );

	m_pcPassword->SetTabOrder( os::NEXT_TAB_ORDER );
	m_pcLogIn->SetTabOrder( os::NEXT_TAB_ORDER );
	m_pcKeymap->SetTabOrder( os::NEXT_TAB_ORDER );
	m_pcPower->SetTabOrder( os::NEXT_TAB_ORDER );

	m_pcPowerMenu = NULL;
	Layout();
}

LoginView::~LoginView()
{
	for( size_t i = 0; i < m_cPictures.size(); i++ )
		delete m_cPictures[i];
}

void LoginView::AttachedToWindow()
{
	os::View::AttachedToWindow();
	/* No default button: the password field takes Enter itself
	   (PasswordField), and a default button would log in a second time */

	/* The last user to log in, else the first */
	std::string cLast = m_cSettings.GetLastUser();
	int nUser = m_cUsers.empty() ? -1 : 0;
	for( size_t i = 0; i < m_cUsers.size(); i++ )
	{
		if( m_cUsers[i].cName == cLast )
			nUser = i;
	}
	SelectUser( nUser );
	m_pcPassword->MakeFocus( true );
}

void LoginView::FrameSized( const os::Point &cDelta )
{
	Layout();
	Invalidate();
}

void LoginView::Layout()
{
	const os::Rect cBounds = GetBounds();
	const float vWidth = cBounds.Width() + 1;
	const float vHeight = cBounds.Height() + 1;
	const float vCentre = floor( vWidth / 2 );

	m_cClockRect = centred( vCentre, floor( vHeight * 0.08f ), 600, 72 );
	m_cDateRect = centred( vCentre, m_cClockRect.bottom + 1, 600, 28 );

	float vCardTop = floor( vHeight * 0.40f );
	m_cCardRect = centred( vCentre, vCardTop, CARD_WIDTH, CARD_HEIGHT );
	m_cAvatarRect = centred( vCentre, vCardTop + 24, AVATAR, AVATAR );
	m_cNameRect = centred( vCentre, vCardTop + 128, CARD_WIDTH - 32, 30 );

	const float vFieldWidth = 230, vButtonWidth = 86, vGap = 8, vRowHeight = 30;
	const float vRowLeft = floor( vCentre - ( vFieldWidth + vGap + vButtonWidth ) / 2 );
	const float vRowTop = vCardTop + 176;
	m_pcPassword->SetFrame( os::Rect( vRowLeft, vRowTop, vRowLeft + vFieldWidth - 1, vRowTop + vRowHeight - 1 ) );
	m_pcLogIn->SetFrame( os::Rect( vRowLeft + vFieldWidth + vGap, vRowTop, vRowLeft + vFieldWidth + vGap + vButtonWidth - 1, vRowTop + vRowHeight - 1 ) );
	m_cErrorRect = centred( vCentre, vRowTop + vRowHeight + 6, CARD_WIDTH - 32, 24 );

	/* The other users: a row above the card (only when there's a choice) */
	m_cUserRects.clear();
	if( m_cUsers.size() > 1 )
	{
		const float vRowWidth = ( m_cUsers.size() - 1 ) * ROW_STEP + ROW_AVATAR;
		float vLeft = floor( vCentre - vRowWidth / 2 );
		const float vTop = vCardTop - ROW_AVATAR - 20;
		for( size_t i = 0; i < m_cUsers.size(); i++ )
			m_cUserRects.push_back( os::Rect( vLeft + i * ROW_STEP, vTop, vLeft + i * ROW_STEP + ROW_AVATAR - 1, vTop + ROW_AVATAR - 1 ) );
	}

	m_cBarRect = os::Rect( 0, vHeight - BAR_HEIGHT, vWidth - 1, vHeight - 1 );
	const float vBarMiddle = m_cBarRect.top + BAR_HEIGHT / 2;
	m_pcKeymap->SetFrame( os::Rect( 96, floor( vBarMiddle - 13 ), 96 + 160 - 1, floor( vBarMiddle - 13 ) + 26 - 1 ) );
	m_pcPower->SetFrame( os::Rect( vWidth - 16 - 110, floor( vBarMiddle - 14 ), vWidth - 16 - 1, floor( vBarMiddle - 14 ) + 28 - 1 ) );
}

void LoginView::Tick()
{
	char zClock[16];
	time_t nNow = time( NULL );
	struct tm sNow;
	localtime_r( &nNow, &sNow );
	strftime( zClock, sizeof( zClock ), "%H:%M", &sNow );
	if( m_cClockText != zClock )
	{
		m_cClockText = zClock;
		Invalidate( m_cClockRect | m_cDateRect );
		Flush();
	}
}

void LoginView::SelectUser( int nUser )
{
	if( nUser < 0 || nUser >= int( m_cUsers.size() ) )
		return;
	m_nUser = nUser;
	std::string cKeymap = m_cSettings.GetKeymapFor( m_cUsers[nUser].cName );
	if( !cKeymap.empty() )
		SelectKeymap( cKeymap );
	m_pcPassword->SetText( "" );
	ClearError();
	Invalidate();
	Flush();
}

void LoginView::SelectNextUser( int nStep )
{
	if( m_cUsers.size() < 2 )
		return;
	int nCount = m_cUsers.size();
	SelectUser( ( m_nUser + nStep + nCount ) % nCount );
}

void LoginView::FocusPassword()
{
	m_pcPassword->MakeFocus( true );
}

bool LoginView::PasswordHasFocus() const
{
	return GetWindow() != NULL && GetWindow()->GetFocusChild() == m_pcPassword;
}

void LoginView::SelectKeymap( const std::string &cKeymap )
{
	for( int i = 0; i < m_pcKeymap->GetItemCount(); i++ )
	{
		if( m_pcKeymap->GetItem( i ) == cKeymap.c_str() )
		{
			m_pcKeymap->SetSelection( i, false );
			KeymapChosen();
			return;
		}
	}
}

void LoginView::KeymapChosen()
{
	const os::String &cKeymap = m_pcKeymap->GetCurrentString();
	if( cKeymap != "" )
		os::Application::GetInstance()->SetKeymap( cKeymap.c_str() );
}

/* The password to loginserver.  When it accepts, the session is starting
   and this window's work is done: loginserver starts it again after the
   logout. */
void LoginView::LogIn()
{
	if( m_nUser < 0 )
		return;
	const LoginUser_s &sUser = m_cUsers[m_nUser];

	port_id hLogin = find_port( LOGIN_SERVER_PORT );
	if( hLogin < 0 )
	{
		ShowError( "The login service isn't running" );
		return;
	}

	os::Message cRequest( LOGIN_AUTHENTICATE ), cReply;
	cRequest.AddString( "user", sUser.cName );
	cRequest.AddString( "password", std::string( m_pcPassword->GetText().c_str() ) );
	int32 nError = -EIO;
	std::string cReason = "loginserver didn't answer";
	if( os::Messenger( hLogin ).SendMessage( &cRequest, &cReply ) >= 0 )
	{
		cReply.FindInt32( "error", &nError );
		cReply.FindString( "reason", &cReason );
	}

	if( nError == 0 )
	{
		m_cSettings.Remember( sUser.cName, m_pcKeymap->GetCurrentString().c_str() );
		GetWindow()->Hide();
		GetWindow()->Sync();
		fflush( stdout );
		_exit( 0 );
	}

	m_pcPassword->SetText( "" );
	if( nError == -EACCES )
		ShowError( "Wrong password. Try again." );
	else if( nError == -ENOENT )
		ShowError( "There is no user " + sUser.cName );
	else if( nError == -EBUSY )
		ShowError( "The last session is still ending. Try again in a moment." );
	else
		ShowError( "Can't log in: " + cReason );
	m_pcPassword->MakeFocus( true );
}

void LoginView::ShowError( const std::string &cText )
{
	m_cError = cText;
	m_pcPassword->SetValidationState( os::TextField::VALID_ERROR, cText.c_str() );
	Invalidate( m_cErrorRect );
	Flush();
}

void LoginView::ClearError()
{
	if( m_cError.empty() )
		return;
	m_cError.clear();
	m_pcPassword->SetValidationState( os::TextField::VALID );
	Invalidate( m_cErrorRect );
	Flush();
}

void LoginView::OpenPowerMenu()
{
	if( m_pcPowerMenu == NULL )
	{
		m_pcPowerMenu = new os::Menu( os::Rect( 0, 0, 1, 1 ), "power_menu", os::ITEMS_IN_COLUMN );
		m_pcPowerMenu->AddAction( "Restart", new os::Message( M_RESTART ) );
		m_pcPowerMenu->AddAction( "Power off", new os::Message( M_POWER_OFF ) );
		m_pcPowerMenu->SetTargetForItems( this );
	}
	/* Above the button, its right edge on the button's */
	os::Point cSize = m_pcPowerMenu->GetPreferredSize( false );
	os::Rect cButton = m_pcPower->GetFrame();
	os::Point cAt = ConvertToScreen( os::Point( cButton.right - cSize.x, cButton.top - cSize.y - 4 ) );
	m_pcPowerMenu->Open( cAt );
}

void LoginView::PowerOff( bool bRestart )
{
	/* init stops the services in order, then powers off or reboots */
	os::ServiceManager *pcInit = os::ServiceManager::Get();
	std::string cReason;
	status_t nError = pcInit->Shutdown( bRestart ? os::ServiceManager::REBOOT : os::ServiceManager::POWEROFF, &cReason );
	pcInit->Put();
	if( nError < 0 )
		ShowError( std::string( bRestart ? "Can't restart: " : "Can't power off: " ) + ( cReason.empty() ? strerror( -nError ) : cReason ) );
}

void LoginView::HandleMessage( os::Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_POWER_OFF:
			PowerOff( false );
			break;
		case M_RESTART:
			PowerOff( true );
			break;
		default:
			os::View::HandleMessage( pcMessage );
	}
}

void LoginView::MouseDown( const os::Point &cPosition, uint32 nButtons )
{
	for( size_t i = 0; i < m_cUserRects.size(); i++ )
	{
		if( m_cUserRects[i].DoIntersect( cPosition ) )
		{
			SelectUser( i );
			break;
		}
	}
	m_pcPassword->MakeFocus( true );
}

void LoginView::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	/* A key the password field didn't take comes up here (View::KeyDown()
	   passes it to the parent): it stops here.  Handing it back to the
	   field would send it round again until the stack ran out (this
	   happened when the inputserver restarted). */
	if( GetWindow() != NULL && GetWindow()->GetFocusChild() == m_pcPassword )
		return;
	/* Typing anywhere else goes to the password */
	m_pcPassword->MakeFocus( true );
	m_pcPassword->KeyDown( pzString, pzRawString, nQualifiers );
}

void LoginView::Paint( const os::Rect &cUpdateRect )
{
	/* All of it is drawn with cairo, below: no erase first */
}

void LoginView::Paint( const os::Rect &cUpdateRect, Graphics &cGraphics )
{
	DrawBackground( cGraphics );
	DrawClock( cGraphics );
	DrawUserRow( cGraphics );
	DrawCard( cGraphics );
	DrawBottomBar( cGraphics );
}

void LoginView::DrawBackground( Graphics &cGraphics )
{
	const os::Rect cBounds = GetBounds();
	const float vWidth = cBounds.Width() + 1;
	const float vHeight = cBounds.Height() + 1;

	FillStyleLinear cBase( os::Point( 0, 0 ), os::Point( 0, vHeight ) );
	cBase.AddColourStop( 0.0, BG_TOP );
	cBase.AddColourStop( 1.0, BG_BOTTOM );
	cGraphics.SetFillStyle( cBase );
	cGraphics.FillRectangle( cBounds );

	/* The flame: a warm glow rising from below the bottom edge */
	const os::Point cGlow( vWidth / 2, vHeight * 1.12 );
	FillStyleRadial cFlame( cGlow, 0, cGlow, vHeight * 0.95 );
	cFlame.AddColourStop( 0.0, with_alpha( FLAME_AMBER, 0.95 ) );
	cFlame.AddColourStop( 0.35, with_alpha( FLAME_ORANGE, 0.66 ) );
	cFlame.AddColourStop( 0.7, with_alpha( FLAME_RED, 0.26 ) );
	cFlame.AddColourStop( 1.0, with_alpha( FLAME_RED, 0.0 ) );
	cGraphics.SetFillStyle( cFlame );
	cGraphics.FillRectangle( cBounds );
}

void LoginView::DrawClock( Graphics &cGraphics )
{
	time_t nNow = time( NULL );
	struct tm sNow;
	localtime_r( &nNow, &sNow );
	char zClock[16], zDate[64];
	strftime( zClock, sizeof( zClock ), "%H:%M", &sNow );
	strftime( zDate, sizeof( zDate ), "%A %e %B", &sNow );
	m_cClockText = zClock;

	draw_text( cGraphics, m_cClockRect, zClock, scaled_font( 5.0, FONT_WEIGHT_LIGHT ), TEXT );
	/* %e pads the day with a space */
	std::string cDate = zDate;
	size_t nDouble = cDate.find( "  " );
	if( nDouble != std::string::npos )
		cDate.erase( nDouble, 1 );
	draw_text( cGraphics, m_cDateRect, cDate, scaled_font( 1.4 ), TEXT_QUIET );
}

void LoginView::DrawAvatar( Graphics &cGraphics, const os::Rect &cRect, int nUser, bool bRing )
{
	os::BitmapImage *pcPicture = m_cPictures[nUser];
	const Shape cCircle = circle( cRect );
	if( pcPicture != NULL )
	{
		os::Point cSize = pcPicture->GetSize();
		cGraphics.PushState();
		cGraphics.SetClip( cCircle );
		cGraphics.DrawBitmap( pcPicture->LockBitmap(), os::Rect( 0, 0, cSize.x - 1, cSize.y - 1 ), cRect );
		pcPicture->UnlockBitmap();
		cGraphics.RemoveClip();
		cGraphics.PopState();
	}
	else
	{
		/* No picture: the initial on the flame gradient */
		FillStyleLinear cFill( os::Point( cRect.left, cRect.top ), os::Point( cRect.right, cRect.bottom ) );
		cFill.AddColourStop( 0.0, FLAME_ORANGE );
		cFill.AddColourStop( 1.0, FLAME_AMBER );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cCircle );
		std::string cInitial = m_cUsers[nUser].cFullName.substr( 0, 1 );
		if( cInitial[0] >= 'a' && cInitial[0] <= 'z' )
			cInitial[0] += 'A' - 'a';
		draw_text( cGraphics, cRect, cInitial, scaled_font( ( cRect.Width() + 1 ) / 24.0, FONT_WEIGHT_SEMIBOLD ), Colour( 1, 1, 1 ) );
	}
	if( bRing )
	{
		os::Rect cOuter( cRect.left - 4, cRect.top - 4, cRect.right + 4, cRect.bottom + 4 );
		PenStyle cPen( FLAME_ORANGE, 2.5 );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( circle( cOuter ) );
	}
}

void LoginView::DrawUserRow( Graphics &cGraphics )
{
	for( size_t i = 0; i < m_cUserRects.size(); i++ )
	{
		const bool bChosen = int( i ) == m_nUser;
		DrawAvatar( cGraphics, m_cUserRects[i], i, bChosen );
		if( !bChosen )
		{
			/* The others are dimmed */
			FillStyleSolid cDim( Colour( 0, 0, 0, 0.45 ) );
			cGraphics.SetFillStyle( cDim );
			cGraphics.FillShape( circle( m_cUserRects[i] ) );
		}
	}
}

void LoginView::DrawCard( Graphics &cGraphics )
{
	FillStyleSolid cFill( Colour( 1, 1, 1, 0.06 ) );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRoundRectangle( m_cCardRect, 18 );
	PenStyle cEdge( Colour( 1, 1, 1, 0.10 ), 1.0 );
	cGraphics.SetPen( cEdge );
	cGraphics.DrawRoundRectangle( m_cCardRect, 18 );

	if( m_nUser < 0 )
	{
		draw_text( cGraphics, m_cNameRect, "No users", scaled_font( 1.6, FONT_WEIGHT_SEMIBOLD ), TEXT );
		return;
	}
	DrawAvatar( cGraphics, m_cAvatarRect, m_nUser, false );
	draw_text( cGraphics, m_cNameRect, m_cUsers[m_nUser].cFullName, scaled_font( 1.6, FONT_WEIGHT_SEMIBOLD ), TEXT );
	if( !m_cError.empty() )
		draw_text( cGraphics, m_cErrorRect, m_cError, scaled_font( 1.0 ), ERROR_TEXT );
}

void LoginView::DrawBottomBar( Graphics &cGraphics )
{
	FillStyleSolid cFill( Colour( 0, 0, 0, 0.30 ) );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( m_cBarRect );
	PenStyle cEdge( Colour( 1, 1, 1, 0.06 ), 1.0 );
	cGraphics.SetPen( cEdge );
	cGraphics.DrawLine( os::Point( m_cBarRect.left, m_cBarRect.top ), os::Point( m_cBarRect.right, m_cBarRect.top ) );

	const GFont cFont = scaled_font( 1.0 );
	draw_text( cGraphics, os::Rect( 16, m_cBarRect.top, 90, m_cBarRect.bottom ), "Keyboard", cFont, TEXT_QUIET, TEXTLAYOUT_ALIGN_LEFT );
	std::string cMiddle = "Pyro";
	if( !m_cHost.empty() )
		cMiddle += "  \xc2\xb7  " + m_cHost;
	draw_text( cGraphics, m_cBarRect, cMiddle, cFont, TEXT_QUIET );
}
