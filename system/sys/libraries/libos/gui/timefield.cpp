/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <gui/timefield.h>
#include <gui/window.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/fillstyle.h>
#include <graphics/textmetrics.h>

#include <algorithm>
#include <math.h>

using namespace os;
using graphics::ControlLook;

// The stepper's width, a segment's padding either side of its digits, and
// the gap the colon sits in
static const float STEPPER_WIDTH = 14.0f;
static const float SEGMENT_PADDING = 3.0f;
static const float STEPPER_GAP = 4.0f;

// Handler ids for on_time_changed(), above View's own
static const HandlerId FIRST_TIMEFIELD_HANDLER = 0x50000000;

static int wrap( int nValue, int nRange )
{
	nValue %= nRange;
	return nValue < 0 ? nValue + nRange : nValue;
}

class TimeField::Private
{
public:
	Private()
	{
		m_nHour = 0;
		m_nMinute = 0;
		m_nSecond = 0;
		m_bSeconds = false;
		m_b24Hour = true;
		m_nMinuteStep = 1;
		m_bEnabled = true;
		m_eSegment = SEGMENT_HOUR;
		m_nPending = -1;
		m_bHover = false;
		m_nPressed = 0;
		m_nNextId = FIRST_TIMEFIELD_HANDLER;
	}

	bool Shows( Segment eSegment ) const
	{
		if( eSegment == SEGMENT_SECOND )
			return m_bSeconds;
		if( eSegment == SEGMENT_AMPM )
			return !m_b24Hour;
		return true;
	}

	// The segments that show, in order
	std::vector<Segment> Segments() const
	{
		std::vector<Segment> cList;
		for( int i = SEGMENT_HOUR; i <= SEGMENT_AMPM; ++i )
			if( Shows( Segment( i ) ) )
				cList.push_back( Segment( i ) );
		return cList;
	}

	String Text( Segment eSegment ) const
	{
		switch( eSegment )
		{
		case SEGMENT_HOUR:
			if( m_b24Hour )
				return String().Format( "%02d", m_nHour );
			return String().Format( "%d", m_nHour % 12 == 0 ? 12 : m_nHour % 12 );
		case SEGMENT_MINUTE:
			return String().Format( "%02d", m_nMinute );
		case SEGMENT_SECOND:
			return String().Format( "%02d", m_nSecond );
		case SEGMENT_AMPM:
		default:
			return m_nHour < 12 ? "AM" : "PM";
		}
	}

	// The widest a segment's text gets, so the field doesn't change width
	static float SegmentWidth( Segment eSegment )
	{
		const char* pzWidest = eSegment == SEGMENT_AMPM ? "PM" : "00";
		return ceil( graphics::MeasureText( pzWidest, false ).x ) + SEGMENT_PADDING * 2.0f;
	}

	static float ColonWidth()
	{
		return ceil( graphics::MeasureText( ":", false ).x ) + 2.0f;
	}

	Rect Content( const TimeField* pcView ) const
	{
		return ControlLook::Get()->GetTextFieldContentRect( const_cast<TimeField*>( pcView ), pcView->GetBounds(), 0 );
	}

	Rect Stepper( const TimeField* pcView ) const
	{
		const Rect cContent = Content( pcView );
		return Rect( cContent.right - STEPPER_WIDTH + 1.0f, cContent.top, cContent.right, cContent.bottom );
	}

	Rect Frame( const TimeField* pcView, Segment eSegment ) const
	{
		if( !Shows( eSegment ) )
			return Rect();
		const Rect cContent = Content( pcView );
		float x = cContent.left;
		const std::vector<Segment> cList = Segments();
		for( uint i = 0; i < cList.size(); ++i )
		{
			if( i > 0 )
				x += cList[i] == SEGMENT_AMPM ? SEGMENT_PADDING : ColonWidth();
			const float w = SegmentWidth( cList[i] );
			if( cList[i] == eSegment )
				return Rect( x, cContent.top, x + w - 1.0f, cContent.bottom );
			x += w;
		}
		return Rect();
	}

	// Set one segment's value, keeping the others
	void SetValue( Segment eSegment, int nValue )
	{
		switch( eSegment )
		{
		case SEGMENT_HOUR:
			m_nHour = wrap( nValue, 24 );
			break;
		case SEGMENT_MINUTE:
			m_nMinute = wrap( nValue, 60 );
			break;
		case SEGMENT_SECOND:
			m_nSecond = wrap( nValue, 60 );
			break;
		case SEGMENT_AMPM:
			m_nHour = m_nHour % 12 + ( nValue ? 12 : 0 );
			break;
		}
	}

	void StepSegment( int nSteps )
	{
		switch( m_eSegment )
		{
		case SEGMENT_HOUR:
			SetValue( SEGMENT_HOUR, m_nHour + nSteps );
			break;
		case SEGMENT_MINUTE:
		{
			// Steps land on multiples of the step
			const int nStep = std::max( 1, m_nMinuteStep );
			int nMinute = m_nMinute;
			if( nSteps > 0 )
				nMinute = ( nMinute / nStep + nSteps ) * nStep;
			else
				nMinute = ( ( nMinute + nStep - 1 ) / nStep + nSteps ) * nStep;
			SetValue( SEGMENT_MINUTE, nMinute );
			break;
		}
		case SEGMENT_SECOND:
			SetValue( SEGMENT_SECOND, m_nSecond + nSteps );
			break;
		case SEGMENT_AMPM:
			if( nSteps % 2 != 0 )
				SetValue( SEGMENT_AMPM, m_nHour < 12 ? 1 : 0 );
			break;
		}
	}

	// A digit typed into the current segment.  Returns true when the
	// segment is complete, so the caller moves on.
	bool TypeDigit( int nDigit )
	{
		if( m_eSegment == SEGMENT_AMPM )
			return false;
		const int nMax = m_eSegment == SEGMENT_HOUR ? ( m_b24Hour ? 23 : 12 ) : 59;
		if( m_nPending >= 0 && m_nPending * 10 + nDigit <= nMax )
		{
			SetTyped( m_nPending * 10 + nDigit );
			m_nPending = -1;
			return true;
		}
		m_nPending = -1;
		SetTyped( nDigit );
		if( nDigit * 10 > nMax )
			return true;	// No second digit could follow
		m_nPending = nDigit;
		return false;
	}

	void SetTyped( int nValue )
	{
		if( m_eSegment == SEGMENT_HOUR && !m_b24Hour )
		{
			// 1 to 12 on the clock face, keeping AM or PM; 0 stays for now
			if( nValue == 0 )
				nValue = 12;
			SetValue( SEGMENT_HOUR, nValue % 12 + ( m_nHour >= 12 ? 12 : 0 ) );
		}
		else
			SetValue( m_eSegment, nValue );
	}

	void Move( int nDirection )
	{
		const std::vector<Segment> cList = Segments();
		int nIndex = 0;
		for( uint i = 0; i < cList.size(); ++i )
			if( cList[i] == m_eSegment )
				nIndex = i;
		nIndex = std::max( 0, std::min( int( cList.size() ) - 1, nIndex + nDirection ) );
		m_eSegment = cList[nIndex];
		m_nPending = -1;
	}

	int m_nHour;
	int m_nMinute;
	int m_nSecond;
	bool m_bSeconds;
	bool m_b24Hour;
	int m_nMinuteStep;
	bool m_bEnabled;
	Segment m_eSegment;
	int m_nPending;		// A first digit typed, waiting for a second
	bool m_bHover;
	int m_nPressed;		// The stepper half held down: 1 up, -1 down
	HandlerId m_nNextId;
	CallbackList<int, int, int> m_cHandlers;
};

TimeField::TimeField( const Rect& cFrame, const String& cName, Message* pcMessage, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND ),
	  Invoker( pcMessage, NULL, NULL )
{
	m = new Private;
}

TimeField::~TimeField()
{
	delete m;
}

static void notify( TimeField* pcView, Invoker* pcInvoker, CallbackList<int, int, int>& cHandlers, int nHour, int nMinute, int nSecond )
{
	Message* pcMsg = pcInvoker->GetMessage();
	if( pcMsg != NULL )
	{
		Message cMsg( *pcMsg );
		cMsg.AddInt32( "hour", nHour );
		cMsg.AddInt32( "minute", nMinute );
		cMsg.AddInt32( "second", nSecond );
		pcInvoker->Invoke( &cMsg );
	}
	cHandlers( nHour, nMinute, nSecond );
}

void TimeField::SetTime( int nHour, int nMinute, int nSecond, bool bNotify )
{
	m->m_nHour = wrap( nHour, 24 );
	m->m_nMinute = wrap( nMinute, 60 );
	m->m_nSecond = wrap( nSecond, 60 );
	m->m_nPending = -1;
	Invalidate();
	Flush();
	if( bNotify )
		notify( this, this, m->m_cHandlers, m->m_nHour, m->m_nMinute, m->m_nSecond );
}

int TimeField::GetHour() const
{
	return m->m_nHour;
}

int TimeField::GetMinute() const
{
	return m->m_nMinute;
}

int TimeField::GetSecond() const
{
	return m->m_nSecond;
}

void TimeField::SetShowSeconds( bool bShow )
{
	m->m_bSeconds = bShow;
	if( !m->Shows( m->m_eSegment ) )
		m->m_eSegment = SEGMENT_MINUTE;
	Invalidate();
	Flush();
}

bool TimeField::GetShowSeconds() const
{
	return m->m_bSeconds;
}

void TimeField::Set24Hour( bool b24Hour )
{
	m->m_b24Hour = b24Hour;
	if( !m->Shows( m->m_eSegment ) )
		m->m_eSegment = SEGMENT_HOUR;
	Invalidate();
	Flush();
}

bool TimeField::Is24Hour() const
{
	return m->m_b24Hour;
}

void TimeField::SetMinuteStep( int nStep )
{
	m->m_nMinuteStep = std::max( 1, std::min( 30, nStep ) );
}

int TimeField::GetMinuteStep() const
{
	return m->m_nMinuteStep;
}

void TimeField::SetEnable( bool bEnable )
{
	m->m_bEnabled = bEnable;
	m->m_nPressed = 0;
	Invalidate();
	Flush();
}

bool TimeField::IsEnabled() const
{
	return m->m_bEnabled;
}

void TimeField::SetSegment( Segment eSegment )
{
	if( m->Shows( eSegment ) )
		m->m_eSegment = eSegment;
	m->m_nPending = -1;
	Invalidate();
	Flush();
}

TimeField::Segment TimeField::GetSegment() const
{
	return m->m_eSegment;
}

Rect TimeField::GetSegmentFrame( Segment eSegment ) const
{
	return m->Frame( this, eSegment );
}

void TimeField::Step( int nSteps )
{
	m->m_nPending = -1;
	m->StepSegment( nSteps );
	Invalidate();
	Flush();
	notify( this, this, m->m_cHandlers, m->m_nHour, m->m_nMinute, m->m_nSecond );
}

HandlerId TimeField::on_time_changed( ChangeHandler fnHandler )
{
	return m->m_cHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool TimeField::remove_handler( HandlerId nId )
{
	if( m->m_cHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

uint32 TimeField::GetLookState() const
{
	uint32 nState = 0;
	if( !m->m_bEnabled )
		nState |= ControlLook::STATE_DISABLED;
	else
	{
		if( HasFocus() )
			nState |= ControlLook::STATE_FOCUSED;
		if( m->m_bHover )
			nState |= ControlLook::STATE_HOVER;
	}
	Window* pcWindow = GetWindow();
	if( pcWindow != NULL && !pcWindow->IsActive() )
		nState |= ControlLook::STATE_INACTIVE_WINDOW;
	return nState;
}

Point TimeField::GetPreferredSize( bool bLargest ) const
{
	ControlLook* pcLook = ControlLook::Get();
	const Rect cBox( 0.0f, 0.0f, 100.0f, 100.0f );
	const Rect cContent = pcLook->GetTextFieldContentRect( const_cast<TimeField*>( this ), cBox, 0 );
	const float vFrameX = cBox.Width() - cContent.Width();
	const float vFrameY = cBox.Height() - cContent.Height();

	float vWidth = 0.0f;
	const std::vector<Segment> cList = m->Segments();
	for( uint i = 0; i < cList.size(); ++i )
	{
		if( i > 0 )
			vWidth += cList[i] == SEGMENT_AMPM ? SEGMENT_PADDING : Private::ColonWidth();
		vWidth += Private::SegmentWidth( cList[i] );
	}
	vWidth += STEPPER_GAP + STEPPER_WIDTH + vFrameX;
	const float vHeight = std::max( 26.0f, graphics::MeasureText( "Ag", false ).y + vFrameY );
	return Point( ceil( vWidth ), ceil( vHeight ) );
}

void TimeField::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void TimeField::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	ControlLook* pcLook = ControlLook::Get();
	const uint32 nState = GetLookState();
	const uint32 nText = nState & ControlLook::STATE_DISABLED;
	pcLook->DrawTextField( cGraphics, this, GetBounds(), nState );

	const std::vector<Segment> cList = m->Segments();
	for( uint i = 0; i < cList.size(); ++i )
	{
		const Rect cFrame = m->Frame( this, cList[i] );
		if( i > 0 && cList[i] != SEGMENT_AMPM )
		{
			const float vColon = Private::ColonWidth();
			pcLook->DrawLabel( cGraphics, this, Rect( cFrame.left - vColon, cFrame.top, cFrame.left - 1.0f, cFrame.bottom ), ":", nText,
							   graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		}
		uint32 nLabel = nText;
		if( cList[i] == m->m_eSegment && ( nState & ControlLook::STATE_FOCUSED ) )
		{
			// The segment the keys change, filled like selected text
			graphics::Colour cBack, cText;
			pcLook->GetSelectionColours( this, nState, cBack, cText );
			graphics::FillStyleSolid cFill( cBack );
			cGraphics.SetFillStyle( cFill );
			Rect cHighlight = cFrame;
			const float vText = graphics::MeasureText( "Ag", false ).y;
			cHighlight.top = floor( ( cFrame.top + cFrame.bottom - vText ) / 2.0f );
			cHighlight.bottom = cHighlight.top + vText;
			cGraphics.FillRoundRectangle( cHighlight, 3 );
			nLabel |= ControlLook::STATE_ON_ACCENT;
		}
		pcLook->DrawLabel( cGraphics, this, cFrame, m->Text( cList[i] ), nLabel,
						   graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	}

	// The stepper
	const Rect cStepper = m->Stepper( this );
	const float vMid = floor( ( cStepper.top + cStepper.bottom ) / 2.0f );
	const uint32 n = nState & ( ControlLook::STATE_DISABLED | ControlLook::STATE_INACTIVE_WINDOW );
	pcLook->DrawSpinnerButton( cGraphics, this, Rect( cStepper.left, cStepper.top, cStepper.right, vMid ), ControlLook::ARROW_UP,
							   n | ( m->m_nPressed > 0 ? ControlLook::STATE_ACTIVE : 0 ) );
	pcLook->DrawSpinnerButton( cGraphics, this, Rect( cStepper.left, vMid + 1.0f, cStepper.right, cStepper.bottom ), ControlLook::ARROW_DOWN,
							   n | ( m->m_nPressed < 0 ? ControlLook::STATE_ACTIVE : 0 ) );
}

void TimeField::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bHover = m->m_bEnabled && ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );
	if( bHover != m->m_bHover )
	{
		m->m_bHover = bHover;
		Invalidate();
		Flush();
	}
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void TimeField::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( !m->m_bEnabled || nButtons != 1 )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus( true );
	const Rect cStepper = m->Stepper( this );
	if( cStepper.DoIntersect( cPosition ) )
	{
		m->m_nPressed = cPosition.y <= ( cStepper.top + cStepper.bottom ) / 2.0f ? 1 : -1;
		Step( m->m_nPressed );
		return;
	}
	// The segment under the mouse, or the nearest one
	const std::vector<Segment> cList = m->Segments();
	Segment eBest = m->m_eSegment;
	float vBest = 1e9f;
	for( uint i = 0; i < cList.size(); ++i )
	{
		const Rect cFrame = m->Frame( this, cList[i] );
		const float vCentre = ( cFrame.left + cFrame.right ) / 2.0f;
		if( fabs( cPosition.x - vCentre ) < vBest )
		{
			vBest = fabs( cPosition.x - vCentre );
			eBest = cList[i];
		}
	}
	SetSegment( eBest );
}

void TimeField::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( m->m_nPressed != 0 )
	{
		m->m_nPressed = 0;
		Invalidate();
		Flush();
	}
	View::MouseUp( cPosition, nButtons, pcData );
}

void TimeField::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !m->m_bEnabled || pzString[1] != '\0' )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	const char c = pzString[0];
	switch( c )
	{
	case VK_UP_ARROW:
		Step( 1 );
		return;
	case VK_DOWN_ARROW:
		Step( -1 );
		return;
	case VK_PAGE_UP:
		Step( m->m_eSegment == SEGMENT_HOUR ? 1 : 10 );
		return;
	case VK_PAGE_DOWN:
		Step( m->m_eSegment == SEGMENT_HOUR ? -1 : -10 );
		return;
	case VK_LEFT_ARROW:
		m->Move( -1 );
		Invalidate();
		Flush();
		return;
	case VK_RIGHT_ARROW:
	case ':':
		m->Move( 1 );
		Invalidate();
		Flush();
		return;
	default:
		break;
	}
	if( c >= '0' && c <= '9' )
	{
		const bool bComplete = m->TypeDigit( c - '0' );
		if( bComplete )
			m->Move( 1 );
		Invalidate();
		Flush();
		notify( this, this, m->m_cHandlers, m->m_nHour, m->m_nMinute, m->m_nSecond );
		return;
	}
	if( !m->m_b24Hour && ( c == 'a' || c == 'A' || c == 'p' || c == 'P' ) )
	{
		m->SetValue( SEGMENT_AMPM, ( c == 'p' || c == 'P' ) ? 1 : 0 );
		Invalidate();
		Flush();
		notify( this, this, m->m_cHandlers, m->m_nHour, m->m_nMinute, m->m_nSecond );
		return;
	}
	View::KeyDown( pzString, pzRawString, nQualifiers );
}

void TimeField::WheelMoved( const Point& cDelta )
{
	if( !m->m_bEnabled || cDelta.y == 0.0f )
	{
		View::WheelMoved( cDelta );
		return;
	}
	Step( cDelta.y < 0.0f ? 1 : -1 );
}

void TimeField::Activated( bool bIsActive )
{
	m->m_nPending = -1;
	Invalidate();
	Flush();
	View::Activated( bIsActive );
}

void TimeField::AllAttached()
{
	View::AllAttached();
	if( GetTarget() == NULL && GetWindow() != NULL )
		SetTarget( GetWindow() );
}
