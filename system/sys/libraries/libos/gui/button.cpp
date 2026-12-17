/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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

#include <atheos/types.h>

#include <util/looper.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <gui/vectorimage.h>
#include <string.h>
#include <gui/button.h>
#include <gui/image.h>
#include <gui/window.h>
#include <gui/font.h>
#include <gui/statefader.h>
#include <gui/animate.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

#include <macros.h>
#include <math.h>
#include <typeinfo>

using namespace os;

// Handler ids for on_click() and on_toggled(), above View's own
static const HandlerId FIRST_BUTTON_HANDLER = 0x50000000;

// The gap between an icon and the label
static const float ICON_GAP = 6.0f;

// The spinner's timer: 30 steps a second, a turn a second (at the look's
// pulse speed); the result mark's, once after a second
static const int BUSY_TIMER = 0x42550001;
static const int RESULT_TIMER = 0x42550002;
static const bigtime_t BUSY_PERIOD = 33333;
static const bigtime_t RESULT_TIME = 1000000;

class Button::Private {
	public:
	StateFader* m_pcFader = nullptr;	// Hover, press, focus and enable fades
	Private()
	{
		m_bClicked = m_bMouseOver = false;
		m_eInputMode = InputModeNormal;
		m_eStyle = STYLE_NORMAL;
		m_eFrame = FRAME_ROUNDED;
		m_pcIcon = NULL;
		m_pcGrayIcon = NULL;
		m_eIconPosition = ICON_LEFT;
		m_cIconSize = Point( 0.0f, 0.0f );
		m_nNextId = FIRST_BUTTON_HANDLER;
		m_bLabelShown = true;
		m_eHoverShape = HOVER_FRAME;
		m_pcHoverSVG = NULL;
		m_vHoverPadding = 4.0f;
		m_bBusy = false;
		m_vProgress = -1.0f;
		m_eProgressStyle = PROGRESS_FILL;
		m_nResult = -1;
		m_vPhase = 0.0f;
		m_bBusyTimer = false;
	}

	// Busy, showing progress or a result: clicks are ignored
	bool IsWorking() const
	{
		return m_bBusy || m_vProgress >= 0.0f || m_nResult >= 0;
	}
	~Private()
	{
		delete m_pcIcon;
		delete m_pcGrayIcon;
		delete m_pcHoverSVG;
	}

	HandlerId NextId()
	{
		HandlerId nId = m_nNextId++;
		if( m_nNextId <= FIRST_BUTTON_HANDLER )
			m_nNextId = FIRST_BUTTON_HANDLER;
		return nId;
	}

	// The icon greyed for a disabled button; made the first time it's needed
	Image* GetGrayIcon()
	{
		if( m_pcGrayIcon == NULL && m_pcIcon != NULL && typeid( *m_pcIcon ) == typeid( BitmapImage ) )
		{
			BitmapImage* pcGray = new BitmapImage( *static_cast<BitmapImage*>( m_pcIcon ) );
			pcGray->GrayFilter();
			m_pcGrayIcon = pcGray;
		}
		return m_pcGrayIcon != NULL ? m_pcGrayIcon : m_pcIcon;
	}

	bool m_bClicked;
	bool m_bMouseOver;
	InputMode m_eInputMode;
	Style m_eStyle;
	FrameStyle m_eFrame;
	Image* m_pcIcon;
	Image* m_pcGrayIcon;
	IconPosition m_eIconPosition;
	Point m_cIconSize;
	HandlerId m_nNextId;
	bool m_bLabelShown;
	HoverShape m_eHoverShape;
	VectorImage* m_pcHoverSVG;	// HOVER_SVG's outline, owned
	float m_vHoverPadding;
	bool m_bBusy;
	String m_cBusyLabel;
	float m_vProgress;			// < 0: none
	ProgressStyle m_eProgressStyle;
	int m_nResult;				// -1 none, 0 failed, 1 done (FinishBusy())
	float m_vPhase;				// the spinner's turn, 0 to 1
	bool m_bBusyTimer;
	CallbackList<> m_cClickHandlers;
	CallbackList<bool> m_cToggleHandlers;
};

/* A Button is a transparent view: the appserver draws its parent first and
   the button over it, so the rounded corners and antialiased edges of the
   control look show what is behind it (a gradient, an image, a toolbar), not
   a rectangle of COL_NORMAL.  Nothing to clear, then: Paint() covers what it
   draws. */
static uint32 button_flags( uint32 nFlags )
{
	return ( ( nFlags | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND );
}

Button::Button( Rect cFrame, const String& cName, const String& cLabel, Message * pcMessage, uint32 nResizeMask, uint32 nFlags )
 : Control( cFrame, cName, cLabel, pcMessage, nResizeMask, button_flags( nFlags ) )
{
	m = new Private;
	m->m_pcFader = new StateFader( this );
}

Button::~Button()
{
	delete m->m_pcFader;
	delete m;
}

// The size the icon is drawn at
static Point icon_size( Image* pcIcon, const Point& cWanted )
{
	if( pcIcon == NULL )
		return Point( 0.0f, 0.0f );
	if( cWanted.x > 0.0f && cWanted.y > 0.0f )
		return cWanted;
	return pcIcon->GetSize();
}

Point Button::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );

	font_height sHeight;
	GetFontMetrics( &sHeight );
	Rect cPadding = graphics::ControlLook::Get()->GetButtonPadding( const_cast<Button*>( this ) );
	const String cLabel = m->m_bLabelShown ? GetLabel() : String();
	const Point cIcon = icon_size( m->m_pcIcon, m->m_cIconSize );
	const bool bHasLabel = cLabel.size() > 0;
	const float vTextHeight = sHeight.ascender + sHeight.descender + 2 + sHeight.line_gap;
	Point cText( 0.0f, 0.0f );
	if( bHasLabel )
	{
		cText = MeasureText( cLabel );
		cText.y = std::max( cText.y, vTextHeight );
	}

	if( m->m_pcIcon != NULL && !bHasLabel )
	{
		// An icon button: as much room round the icon each way
		const float vPad = cPadding.top + 2.0f;
		return Point( ceil( cIcon.x + vPad * 2.0f ), ceil( cIcon.y + vPad * 2.0f ) );
	}

	Point cContent = cText;
	if( m->m_pcIcon != NULL )
	{
		if( m->m_eIconPosition == ICON_TOP || m->m_eIconPosition == ICON_BOTTOM )
			cContent = Point( std::max( cIcon.x, cText.x ), cIcon.y + ICON_GAP / 2.0f + cText.y );
		else
			cContent = Point( cIcon.x + ICON_GAP + cText.x, std::max( cIcon.y, cText.y ) );
	}
	else
		cContent.y = vTextHeight;
	return Point( ceil( cContent.x + cPadding.left + cPadding.right ),
				  ceil( cContent.y + cPadding.top + cPadding.bottom ) );
}

void Button::PostValueChange( const Variant & cNewValue )
{
	Invalidate();
	Flush();
	if( m->m_eInputMode != InputModeNormal )
		m->m_cToggleHandlers( cNewValue.AsBool() );
}

void Button::LabelChanged( const String & cNewLabel )
{
	Invalidate();
	Flush();
}

void Button::EnableStatusChanged( bool bIsEnabled )
{
	if( !bIsEnabled )
		m->m_bMouseOver = false;
	Invalidate();
	Flush();
}

bool Button::Invoked( Message * pcMessage )
{
	Control::Invoked( pcMessage );
	return ( true );
}

void Button::Clicked()
{
	m->m_cClickHandlers();
}

static bool is_press_key( const char* pzString )
{
	return pzString[0] != '\0' && pzString[1] == '\0' && ( pzString[0] == VK_ENTER || pzString[0] == ' ' );
}

void Button::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( m->IsWorking() && ( is_press_key( pzString ) || GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( IsEnabled() == false )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( is_press_key( pzString ) || ( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		if( m->m_eInputMode == InputModeToggle ) {
			SetValue( GetValue().AsBool() ? 0 : 1 );
			Clicked();
		} else if( m->m_eInputMode == InputModeRadio ) {
			if( !GetValue().AsBool() )
				SetValue( 1 );
			Clicked();
		} else {
			SetValue( 1, false );
		}
		MakeFocus();
	}
	else
	{
		if( m->m_eInputMode == InputModeNormal ) SetValue( 0, false );
		Control::KeyDown( pzString, pzRawString, nQualifiers );
	}
}

void Button::KeyUp( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyUp( pzString, pzRawString, nQualifiers );
		return;
	}
	if( is_press_key( pzString ) || ( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		if( m->m_eInputMode == InputModeNormal && GetValue().AsBool(  ) == true )
		{
			SetValue( false );
			Clicked();
		}
	}
	else
	{
		Control::KeyUp( pzString, pzRawString, nQualifiers );
	}
}

void Button::MouseDown( const Point & cPosition, uint32 nButton )
{
	if( nButton == 1 && IsEnabled() && m->IsWorking() )
	{
		MakeFocus( true );
		View::MouseDown( cPosition, nButton );
		return;
	}
	if( nButton != 1 || IsEnabled() == false )
	{
		View::MouseDown( cPosition, nButton );
		return;
	}

	MakeFocus( true );

	m->m_bClicked = GetBounds().DoIntersect( cPosition );
	if( m->m_eInputMode == InputModeNormal )
		SetValue( m->m_bClicked, false );
	else
	{
		// Toggle and radio buttons show pressed now and change on release
		Invalidate();
		Flush();
	}
}

void Button::MouseUp( const Point & cPosition, uint32 nButton, Message * pcData )
{
	if( nButton != 1 || IsEnabled() == false )
	{
		View::MouseUp( cPosition, nButton, pcData );
		return;
	}
	const bool bWasClicked = m->m_bClicked;
	const bool bInside = GetBounds().DoIntersect( cPosition );
	m->m_bClicked = false;
	if( m->m_eInputMode == InputModeNormal ) {
		if( GetValue().AsBool(  ) != false )
		{
			SetValue( false );
			if( bWasClicked && bInside )
				Clicked();
		}
	} else if( bWasClicked && bInside ) {
		if( m->m_eInputMode == InputModeToggle )
			SetValue( GetValue().AsBool() ? 0 : 1 );
		else if( !GetValue().AsBool() )
			SetValue( 1 );
		Clicked();
	} else {
		Invalidate();
		Flush();
	}
}

void Button::MouseMove( const Point & cPosition, int nCode, uint32 nButtons, Message * pcData )
{
	if( IsEnabled())
	{
		/* Repaint only when the hover state changes: a move inside the
		   button would otherwise redraw it (and, as it is transparent, its
		   parent behind it) on every pointer event */
		bool bOver = ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );

		if( m->m_bClicked && m->m_eInputMode == InputModeNormal )
		{
			uint32 nButtons;
			GetMouse( NULL, &nButtons );
			if( nButtons != 0 )
				SetValue( bOver, false );
		}
		if( bOver != m->m_bMouseOver )
		{
			m->m_bMouseOver = bOver;
			Invalidate();
			Flush();
		}
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void Button::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}


uint32 Button::GetLookState() const
{
	uint32 nState = graphics::ControlLook::STATE_NORMAL;

	if( !IsEnabled() )
		nState |= graphics::ControlLook::STATE_DISABLED;
	else
	{
		if( m->m_bMouseOver )
			nState |= graphics::ControlLook::STATE_HOVER;
		if( HasFocus() )
			nState |= graphics::ControlLook::STATE_FOCUSED;
	}

	// The value is true while a normal button is held down, and while a
	// toggle or radio button is on; a toggle or radio button held down
	// shows pressed too
	if( GetValue().AsBool() )
	{
		if( m->m_eInputMode == InputModeNormal )
			nState |= graphics::ControlLook::STATE_ACTIVE;
		else
			nState |= graphics::ControlLook::STATE_CHECKED;
	}
	if( m->m_bClicked && m->m_bMouseOver && IsEnabled() )
		nState |= graphics::ControlLook::STATE_ACTIVE;

	switch( m->m_eStyle )
	{
		case STYLE_FLAT:		nState |= graphics::ControlLook::STATE_FLAT; break;
		case STYLE_ACCENT:		nState |= graphics::ControlLook::STATE_ACCENT; break;
		case STYLE_DESTRUCTIVE:	nState |= graphics::ControlLook::STATE_DESTRUCTIVE; break;
		default: break;
	}
	switch( m->m_eFrame )
	{
		case FRAME_RECESSED:	nState |= graphics::ControlLook::STATE_FRAME_RECESSED; break;
		case FRAME_FLAT:		nState |= graphics::ControlLook::STATE_FRAME_FLAT; break;
		case FRAME_NONE:		nState |= graphics::ControlLook::STATE_NO_FRAME; break;
		default: break;
	}

	Window* pcWindow = GetWindow();
	if( pcWindow != NULL && pcWindow->GetDefaultButton() == this )
		nState |= graphics::ControlLook::STATE_DEFAULT;
	return nState;
}

// Where a hover shape goes: a circle round the icon (else the label), a
// pill round both, an SVG over the whole button; with the padding, and
// inside the bounds
static Rect hover_shape_rect( Button::HoverShape eShape, float vPadding, const Rect& cBounds, const Rect& cIcon, const Rect& cLabel )
{
	if( eShape == Button::HOVER_SVG )
		return cBounds;
	Rect cContent;
	if( eShape == Button::HOVER_CIRCLE && cIcon.IsValid() )
		cContent = cIcon;
	else if( cIcon.IsValid() && cLabel.IsValid() )
		cContent = cIcon | cLabel;
	else
		cContent = cIcon.IsValid() ? cIcon : cLabel;
	if( !cContent.IsValid() )
		cContent = cBounds;
	cContent.Resize( -vPadding, -vPadding, vPadding, vPadding );
	if( eShape == Button::HOVER_CIRCLE )
	{
		// Square, on the content's centre, as big as fits
		const float cx = ( cContent.left + cContent.right + 1.0f ) / 2.0f, cy = ( cContent.top + cContent.bottom + 1.0f ) / 2.0f;
		float d = std::max( cContent.Width(), cContent.Height() ) + 1.0f;
		d = std::min( d, std::min( cBounds.Width(), cBounds.Height() ) + 1.0f );
		Rect r( floor( cx - d / 2.0f ), floor( cy - d / 2.0f ), 0.0f, 0.0f );
		r.right = r.left + d - 1.0f;
		r.bottom = r.top + d - 1.0f;
		// Moved back in, if the centre is near an edge
		if( r.left < cBounds.left )
			r = r + Point( cBounds.left - r.left, 0.0f );
		if( r.right > cBounds.right )
			r = r - Point( r.right - cBounds.right, 0.0f );
		if( r.top < cBounds.top )
			r = r + Point( 0.0f, cBounds.top - r.top );
		if( r.bottom > cBounds.bottom )
			r = r - Point( 0.0f, r.bottom - cBounds.bottom );
		return r;
	}
	return cContent & cBounds;
}

/** Draw the button with the current graphics::ControlLook.
 * \par Description:
 *	Works out the button's state (disabled, hovered, pressed, toggled on,
 *	focused, default button, style) and has the look draw the button, then
 *	lays out the icon and the label in the padding and draws them, and the
 *	focus ring last.
 * \sa graphics::ControlLook::DrawButton()
 *****************************************************************************/
void Button::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	const uint32 nState = GetLookState();
	m->m_pcFader->Update( nState );

	Rect cPadding = pcLook->GetButtonPadding( this );
	Rect cContent = cBounds;
	cContent.Resize( cPadding.left, cPadding.top, -cPadding.right, -cPadding.bottom );

	// Text on an accent or destructive fill is drawn in the fill's text
	// colour; with no frame there is no fill, so it keeps the normal colour
	const bool bFrame = m->m_eHoverShape == HOVER_FRAME;
	uint32 nLabelState = nState;
	if( bFrame && ( nState & ( graphics::ControlLook::STATE_ACCENT | graphics::ControlLook::STATE_DESTRUCTIVE ) ) &&
		!( nState & graphics::ControlLook::STATE_NO_FRAME ) )
		nLabelState |= graphics::ControlLook::STATE_ON_ACCENT;

	// Lay the icon and the label out first: a hover shape goes round them
	const String cLabel = !m->m_bLabelShown ? String() :
			      ( m->m_bBusy && m->m_cBusyLabel.size() > 0 ) ? m->m_cBusyLabel : GetLabel();
	const bool bHasLabel = cLabel.size() > 0;
	const Point cText = bHasLabel ? MeasureText( cLabel ) : Point( 0.0f, 0.0f );
	// The icon's slot: the icon, a spinner or a result mark (as big as the
	// icon, else as the text)
	const bool bRing = m->m_vProgress >= 0.0f && m->m_eProgressStyle == PROGRESS_RING;
	const bool bSpinner = m->m_bBusy && !bRing && m->m_nResult < 0;
	const bool bGlyph = m->m_pcIcon != NULL || bSpinner || bRing || m->m_nResult >= 0;
	Rect cIconRect, cTextRect = cContent;
	if( bGlyph )
	{
		Point cIcon = icon_size( m->m_pcIcon, m->m_cIconSize );
		if( m->m_pcIcon == NULL )
		{
			font_height sHeight;
			GetFontMetrics( &sHeight );
			const float vSize = floor( sHeight.ascender + sHeight.descender );
			cIcon = Point( vSize, vSize );
		}
		const float vCx = cBounds.left + ( cBounds.Width() + 1.0f ) / 2.0f;
		const float vCy = cBounds.top + ( cBounds.Height() + 1.0f ) / 2.0f;
		if( !bHasLabel )
			cIconRect = Rect( floor( vCx - cIcon.x / 2.0f ), floor( vCy - cIcon.y / 2.0f ), 0.0f, 0.0f );
		else if( m->m_eIconPosition == ICON_TOP || m->m_eIconPosition == ICON_BOTTOM )
		{
			const float vTotal = cIcon.y + ICON_GAP / 2.0f + cText.y;
			const float vTop = floor( vCy - vTotal / 2.0f );
			if( m->m_eIconPosition == ICON_TOP )
			{
				cIconRect = Rect( floor( vCx - cIcon.x / 2.0f ), vTop, 0.0f, 0.0f );
				cTextRect = Rect( cContent.left, vTop + cIcon.y + ICON_GAP / 2.0f, cContent.right, vTop + vTotal );
			}
			else
			{
				cTextRect = Rect( cContent.left, vTop, cContent.right, vTop + cText.y );
				cIconRect = Rect( floor( vCx - cIcon.x / 2.0f ), vTop + cText.y + ICON_GAP / 2.0f, 0.0f, 0.0f );
			}
		}
		else
		{
			// Side by side, centred together; the label gets what's left
			// when the button is narrower than both
			float vTotal = cIcon.x + ICON_GAP + cText.x;
			float vLeft = std::max( cContent.left, floor( vCx - vTotal / 2.0f ) );
			if( m->m_eIconPosition == ICON_LEFT )
			{
				cIconRect = Rect( vLeft, floor( vCy - cIcon.y / 2.0f ), 0.0f, 0.0f );
				cTextRect = Rect( vLeft + cIcon.x + ICON_GAP, cContent.top, cContent.right, cContent.bottom );
			}
			else
			{
				const float vTextRight = std::min( cContent.right - cIcon.x - ICON_GAP, vLeft + cText.x );
				cTextRect = Rect( vLeft, cContent.top, vTextRight, cContent.bottom );
				cIconRect = Rect( vTextRight + ICON_GAP, floor( vCy - cIcon.y / 2.0f ), 0.0f, 0.0f );
			}
		}
		cIconRect.right = cIconRect.left + cIcon.x - 1.0f;
		cIconRect.bottom = cIconRect.top + cIcon.y - 1.0f;
	}

	// No DrawBackground(): the button is transparent (see the constructor),
	// so the parent's own drawing shows round the corners
	if( bFrame )
		pcLook->DrawButton( cGraphics, this, cBounds, nState );
	else if( m->m_eHoverShape != HOVER_NONE )
	{
		const Rect cShape = hover_shape_rect( m->m_eHoverShape, m->m_vHoverPadding, cBounds, bGlyph ? cIconRect : Rect(),
						      bHasLabel ? Rect( cTextRect.left, floor( cTextRect.top + ( cTextRect.Height() + 1.0f - cText.y ) / 2.0f ),
									std::min( cTextRect.right, cTextRect.left + cText.x - 1.0f ),
									floor( cTextRect.top + ( cTextRect.Height() + 1.0f - cText.y ) / 2.0f ) + cText.y - 1.0f ) : Rect() );
		graphics::ControlLook::HoverShapeKind eKind = graphics::ControlLook::HOVER_SHAPE_CIRCLE;
		if( m->m_eHoverShape == HOVER_PILL )
			eKind = graphics::ControlLook::HOVER_SHAPE_PILL;
		else if( m->m_eHoverShape == HOVER_SVG )
			eKind = graphics::ControlLook::HOVER_SHAPE_SVG;
		pcLook->DrawHoverShape( cGraphics, this, cShape, eKind,
					m->m_pcHoverSVG != NULL ? m->m_pcHoverSVG->GetSVG() : NULL, nState );
	}

	// The progress fill: over the frame, under the label
	if( m->m_vProgress >= 0.0f && !bRing )
		pcLook->DrawButtonProgress( cGraphics, this, cBounds, m->m_vProgress,
					    graphics::ControlLook::BUTTON_PROGRESS_FILL, nLabelState );

	if( !bGlyph )
	{
		pcLook->DrawLabel( cGraphics, this, cContent, cLabel, nLabelState,
						   graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	}
	else
	{
		// A pressed flat button nudges its icon, as a press would
		if( bFrame && ( nState & graphics::ControlLook::STATE_ACTIVE ) && ( nState & graphics::ControlLook::STATE_FLAT ) )
			cIconRect = cIconRect + Point( 0.0f, 1.0f );
		if( m->m_nResult >= 0 )
			pcLook->DrawResultMark( cGraphics, this, cIconRect, m->m_nResult == 1, nLabelState );
		else if( bSpinner )
			pcLook->DrawBusySpinner( cGraphics, this, cIconRect, m->m_vPhase, nLabelState );
		else if( m->m_pcIcon != NULL )
		{
			// A VectorImage takes the label's colour for the state; a
			// bitmap has a grey copy for disabled.  In a ring, a little
			// smaller
			Rect cDraw = cIconRect;
			if( bRing )
				cDraw.Resize( 3.0f, 3.0f, -3.0f, -3.0f );
			pcLook->DrawIcon( cGraphics, this, IsEnabled() ? m->m_pcIcon : m->GetGrayIcon(), cDraw, nLabelState );
		}
		if( bRing && m->m_nResult < 0 )
			pcLook->DrawButtonProgress( cGraphics, this, cIconRect, m->m_vProgress,
						    graphics::ControlLook::BUTTON_PROGRESS_RING, nLabelState );

		if( bHasLabel )
		{
			const bool bStacked = m->m_eIconPosition == ICON_TOP || m->m_eIconPosition == ICON_BOTTOM;
			pcLook->DrawLabel( cGraphics, this, cTextRect, cLabel, nLabelState,
							   bStacked ? graphics::TEXTLAYOUT_ALIGN_CENTER : graphics::TEXTLAYOUT_ALIGN_LEFT,
							   graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		}
	}

	// The ring over the button's own border: the bounds grown by the 1px
	// the look leaves outside its ring
	// (a circle or pill hover shape draws its own, round the shape)
	if( ( nState & graphics::ControlLook::STATE_FOCUSED ) && m->m_eHoverShape != HOVER_CIRCLE && m->m_eHoverShape != HOVER_PILL )
	{
		Rect cRing = cBounds;
		cRing.Resize( -1.0f, -1.0f, 1.0f, 1.0f );
		pcLook->DrawFocusRing( cGraphics, this, cRing, nState );
	}
}

void Button::SetInputMode( InputMode eInputMode )
{
	m->m_eInputMode = eInputMode;
	Invalidate();
	Flush();
}

Button::InputMode Button::GetInputMode() const
{
	return m->m_eInputMode;
}

void Button::SetStyle( Style eStyle )
{
	if( m->m_eStyle == eStyle )
		return;
	m->m_eStyle = eStyle;
	Invalidate();
	Flush();
}

Button::Style Button::GetStyle() const
{
	return m->m_eStyle;
}

/** Set the frame drawn round the button.
 * \par Description:
 *	FRAME_ROUNDED (the default) is raised with a soft gradient,
 *	FRAME_RECESSED is sunk into the parent, FRAME_FLAT is a plain fill and
 *	border, and FRAME_NONE draws no frame or background at all, only the
 *	label and icon (with a light wash while it is pressed or toggled on).
 *	The frame goes with any Style: an accent button can be flat or
 *	recessed.  With FRAME_NONE an accent or destructive button has no fill,
 *	so its label is drawn in the normal text colour.
 * \sa GetFrameStyle(), SetStyle()
 *****************************************************************************/
void Button::SetFrameStyle( FrameStyle eFrame )
{
	if( m->m_eFrame == eFrame )
		return;
	m->m_eFrame = eFrame;
	Invalidate();
	Flush();
}

Button::FrameStyle Button::GetFrameStyle() const
{
	return m->m_eFrame;
}

void Button::SetIcon( Image* pcIcon )
{
	if( pcIcon == m->m_pcIcon )
		return;
	delete m->m_pcIcon;
	delete m->m_pcGrayIcon;
	m->m_pcIcon = pcIcon;
	m->m_pcGrayIcon = NULL;
	Invalidate();
	Flush();
}

void Button::SetHoverShape( HoverShape eShape, VectorImage* pcShape )
{
	if( pcShape != m->m_pcHoverSVG )
		delete m->m_pcHoverSVG;
	m->m_pcHoverSVG = pcShape;
	m->m_eHoverShape = eShape;
	Invalidate();
	Flush();
}

Button::HoverShape Button::GetHoverShape() const
{
	return m->m_eHoverShape;
}

void Button::SetHoverPadding( float vPadding )
{
	m->m_vHoverPadding = std::max( 0.0f, vPadding );
	Invalidate();
	Flush();
}

float Button::GetHoverPadding() const
{
	return m->m_vHoverPadding;
}

void Button::_StartBusyTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bBusyTimer || pcLooper == NULL )
		return;
	pcLooper->AddTimer( this, BUSY_TIMER, BUSY_PERIOD, false );
	m->m_bBusyTimer = true;
}

void Button::_StopBusyTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bBusyTimer && pcLooper != NULL )
		pcLooper->RemoveTimer( this, BUSY_TIMER );
	m->m_bBusyTimer = false;
}

void Button::SetBusy( bool bBusy, const String& cBusyLabel )
{
	if( bBusy == m->m_bBusy && cBusyLabel == m->m_cBusyLabel )
		return;
	m->m_bBusy = bBusy;
	m->m_cBusyLabel = bBusy ? cBusyLabel : String();
	if( bBusy )
	{
		m->m_nResult = -1;
		_StartBusyTimer();
	}
	else
		_StopBusyTimer();
	m->m_bClicked = false;
	if( m->m_eInputMode == InputModeNormal && GetValue().AsBool() )
		SetValue( 0, false );
	Invalidate();
	Flush();
}

bool Button::IsBusy() const
{
	return m->m_bBusy;
}

void Button::SetProgress( float vProgress )
{
	vProgress = vProgress < 0.0f ? -1.0f : std::min( 1.0f, vProgress );
	if( vProgress == m->m_vProgress )
		return;
	if( vProgress >= 0.0f )
		m->m_nResult = -1;
	m->m_vProgress = vProgress;
	Invalidate();
	Flush();
}

float Button::GetProgress() const
{
	return m->m_vProgress;
}

void Button::SetProgressStyle( ProgressStyle eStyle )
{
	m->m_eProgressStyle = eStyle;
	Invalidate();
	Flush();
}

Button::ProgressStyle Button::GetProgressStyle() const
{
	return m->m_eProgressStyle;
}

void Button::FinishBusy( bool bSuccess )
{
	m->m_bBusy = false;
	m->m_cBusyLabel = String();
	m->m_vProgress = -1.0f;
	_StopBusyTimer();
	m->m_nResult = bSuccess ? 1 : 0;
	Looper* pcLooper = GetLooper();
	if( pcLooper != NULL )
	{
		pcLooper->RemoveTimer( this, RESULT_TIMER );
		pcLooper->AddTimer( this, RESULT_TIMER, RESULT_TIME, true );
	}
	else
		m->m_nResult = -1;
	Invalidate();
	Flush();
}

void Button::TimerTick( int nID )
{
	if( nID == BUSY_TIMER )
	{
		// A turn a second at the look's pulse speed; still without motion
		const int nPulse = graphics::ControlLook::Get()->GetAnimationDuration( ANIM_PULSE );
		if( nPulse <= 0 )
			return;
		m->m_vPhase += ( 1.0f / 30.0f ) * ( 600.0f / nPulse );
		m->m_vPhase -= floor( m->m_vPhase );
		Invalidate();
		Flush();
	}
	else if( nID == RESULT_TIMER )
	{
		m->m_nResult = -1;
		Invalidate();
		Flush();
	}
	else
		Control::TimerTick( nID );
}

void Button::AttachedToWindow()
{
	Control::AttachedToWindow();
	if( m->m_bBusy )
		_StartBusyTimer();
}

void Button::DetachedFromWindow()
{
	_StopBusyTimer();
	if( GetLooper() != NULL )
		GetLooper()->RemoveTimer( this, RESULT_TIMER );
	m->m_nResult = -1;
	Control::DetachedFromWindow();
}

void Button::SetIcon( const String& cIcon )
{
	// A path has a '/'; anything else is a theme icon's name
	if( strchr( cIcon.c_str(), '/' ) != NULL )
		SetIcon( VectorImage::Load( cIcon ) );
	else
		SetIcon( cIcon.empty() ? NULL : VectorImage::FromTheme( cIcon ) );
}

Image* Button::GetIcon() const
{
	return m->m_pcIcon;
}

Image* Button::ReleaseIcon()
{
	Image* pcIcon = m->m_pcIcon;
	delete m->m_pcGrayIcon;
	m->m_pcIcon = NULL;
	m->m_pcGrayIcon = NULL;
	Invalidate();
	Flush();
	return pcIcon;
}

void Button::SetIconPosition( IconPosition ePosition )
{
	m->m_eIconPosition = ePosition;
	Invalidate();
	Flush();
}

Button::IconPosition Button::GetIconPosition() const
{
	return m->m_eIconPosition;
}

void Button::SetIconSize( const Point& cSize )
{
	m->m_cIconSize = cSize;
	Invalidate();
	Flush();
}

Point Button::GetIconSize() const
{
	return m->m_cIconSize;
}

void Button::SetLabelShown( bool bShown )
{
	m->m_bLabelShown = bShown;
	Invalidate();
	Flush();
}

bool Button::IsLabelShown() const
{
	return m->m_bLabelShown;
}

HandlerId Button::on_click( ClickHandler fnHandler )
{
	return m->m_cClickHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

HandlerId Button::on_toggled( ToggleHandler fnHandler )
{
	return m->m_cToggleHandlers.Add( fnHandler, fnHandler ? m->NextId() : 0 );
}

bool Button::remove_handler( HandlerId nId )
{
	if( m->m_cClickHandlers.Remove( nId ) || m->m_cToggleHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

Point Button::GetMaxSize() const
{
	return GetPreferredSize( false );
}
