/*  libos - TextField, SearchField and NumberField
 *  Copyright (C) 2026 The Pyro developers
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
 */

#include <string.h>
#include <gui/textfield.h>
#include <gui/bitmap.h>
#include <gui/menu.h>
#include <gui/scrollbar.h>
#include <gui/window.h>
#include <util/clipboard.h>
#include <util/looper.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/colour.h>
#include <graphics/textengine.h>
#include <graphics/textlayout.h>

#include <pango/pangocairo.h>

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <memory>
#include <string>

using namespace os;
using graphics::ControlLook;
using graphics::TextEngine;
using graphics::TextPos;
using graphics::TextRange;
using graphics::TextRect;

// The right-click menu's messages
enum
{
	M_TF_UNDO = 0x54460001,
	M_TF_REDO,
	M_TF_CUT,
	M_TF_COPY,
	M_TF_PASTE,
	M_TF_DELETE,
	M_TF_SELECT_ALL,
	M_TF_SCROLLED
};

// Where the mouse is
enum Part
{
	PART_NONE,
	PART_TEXT,
	PART_LEADING,
	PART_TRAILING,
	PART_CLEAR,
	PART_EXTRA
};

static const float GLYPH_SIZE = 16.0f;
static const float GLYPH_GAP = 4.0f;
static const bigtime_t CARET_BLINK = 530000;	// TODO: the appserver's setting
static const HandlerId FIRST_FIELD_HANDLER = 0x40000000;

static uint32 pack_colour( const graphics::Colour& c )
{
	return ( uint32( c.m_nRed * 255.0 + 0.5 ) << 24 ) | ( uint32( c.m_nGreen * 255.0 + 0.5 ) << 16 ) |
	       ( uint32( c.m_nBlue * 255.0 + 0.5 ) << 8 ) | uint32( c.m_nAlpha * 255.0 + 0.5 );
}

static graphics::TextColour to_text_colour( const graphics::Colour& c )
{
	return graphics::TextColour( c.m_nRed, c.m_nGreen, c.m_nBlue, c.m_nAlpha );
}

// a faded towards b
static graphics::Colour mix( const graphics::Colour& a, const graphics::Colour& b, double vFade )
{
	return graphics::Colour( a.m_nRed * ( 1.0 - vFade ) + b.m_nRed * vFade, a.m_nGreen * ( 1.0 - vFade ) + b.m_nGreen * vFade,
				 a.m_nBlue * ( 1.0 - vFade ) + b.m_nBlue * vFade, 1.0 );
}

class TextField::Private
{
public:
	TextEngine cEngine;
	std::unique_ptr<TextEngine> pcPlaceholder;
	String cPlaceholder;

	// The back buffer the text is drawn into, then blitted
	Bitmap* pcBuffer;
	cairo_surface_t* psSurface;
	int nBufWidth, nBufHeight;
	// What the buffer shows; redrawn when any of it changes
	struct Key
	{
		uint64 nGen;
		TextPos cAnchor, cCaret;
		double vX, vY;
		uint32 nState;
		bool bPlaceholder;
		uint32 anColours[4];	// text, background, selection back and text: a theme switch redraws
		bool operator==( const Key& k ) const
		{
			return nGen == k.nGen && cAnchor == k.cAnchor && cCaret == k.cCaret && vX == k.vX && vY == k.vY &&
			       nState == k.nState && bPlaceholder == k.bPlaceholder &&
			       memcmp( anColours, k.anColours, sizeof( anColours ) ) == 0;
		}
	} sDrawn;
	bool bDrawnValid;

	double vScrollX;
	double vScrollY;	// multi-line
	bool bMultiLine, bWrap, bTabInserts;
	int nPrefLines;
	ScrollBar* pcScrollBar;	// multi-line; a child, made on first use
	bool bScrollBarShown;	// counts in the geometry
	bool bBarVisible;	// pcScrollBar->Show()n
	int nAlign;
	bool bReadOnly, bPassword, bFrameless, bSelectAllOnFocus, bClearButton;
	int nPrefChars, nMaxLength;
	String cFontDescription;

	Icon aeIcon[2];
	Menu* apcIconMenu[2];
	Message* apcIconMessage[2];
	Menu* pcContextMenu;	// the app's, not owned
	Menu* pcDefaultMenu;	// ours, rebuilt each time

	Validation eValidation;
	String cValidationMessage;
	String cSavedToolTip;
	Validator fnValidator;
	InputFilter fnFilter;

	CallbackList<const String&> cChanged, cCommit;
	CallbackList<> cCancel, cSelection, cLeadingClick, cTrailingClick;
	CallbackList<Menu&> cContextMenu;
	HandlerId nNextId;
	Message* pcChangedMessage;
	Message* pcCancelMessage;

	bool bCaretOn;
	TimerId nBlinkTimer;
	bool bWindowActive;

	bool bSelecting;
	Part ePressed;
	Part eHover;
	bool bHover;

	bool bEdited;		// since the last commit
	uint64 nLastGen;
	TextRange cLastSelection;
	std::shared_ptr<bool> pbAlive;

	Private()
	{
		cEngine.SetSingleLine( true );
		pcBuffer = NULL;
		psSurface = NULL;
		nBufWidth = nBufHeight = 0;
		bDrawnValid = false;
		vScrollX = 0.0;
		vScrollY = 0.0;
		bMultiLine = false;
		bWrap = true;
		bTabInserts = false;
		nPrefLines = 5;
		pcScrollBar = NULL;
		bScrollBarShown = false;
		bBarVisible = false;
		nAlign = graphics::TEXTLAYOUT_ALIGN_LEFT;
		bReadOnly = bPassword = bFrameless = bSelectAllOnFocus = bClearButton = false;
		nPrefChars = 20;
		nMaxLength = 0;
		aeIcon[0] = aeIcon[1] = ICON_NONE;
		apcIconMenu[0] = apcIconMenu[1] = NULL;
		apcIconMessage[0] = apcIconMessage[1] = NULL;
		pcContextMenu = NULL;
		pcDefaultMenu = NULL;
		eValidation = VALID;
		nNextId = FIRST_FIELD_HANDLER;
		pcChangedMessage = NULL;
		pcCancelMessage = NULL;
		bCaretOn = true;
		nBlinkTimer = -1;
		bWindowActive = true;
		bSelecting = false;
		ePressed = eHover = PART_NONE;
		bHover = false;
		bEdited = false;
		nLastGen = cEngine.GetGeneration();
		pbAlive = std::make_shared<bool>( true );
	}

	~Private()
	{
		*pbAlive = false;
		_FreeBuffer();
		for( int i = 0; i < 2; ++i )
			delete apcIconMessage[i];
		delete pcChangedMessage;
		delete pcCancelMessage;
		delete pcDefaultMenu;
	}

	void _FreeBuffer()
	{
		if( psSurface != NULL )
			cairo_surface_destroy( psSurface );
		psSurface = NULL;
		delete pcBuffer;
		pcBuffer = NULL;
		nBufWidth = nBufHeight = 0;
		bDrawnValid = false;
	}

	HandlerId NextId() { return nNextId++; }

	// Byte offsets in GetText() (one '\n' between paragraphs) and positions
	int PosToOffset( const TextPos& cPos ) const
	{
		int n = 0;
		for( int i = 0; i < cPos.nParagraph && i < cEngine.GetParagraphCount(); ++i )
			n += cEngine.GetParagraph( i ).size() + 1;
		return n + cPos.nOffset;
	}

	TextPos OffsetToPos( int nOffset ) const
	{
		int nCount = cEngine.GetParagraphCount();
		if( nOffset < 0 )
			nOffset = 0;
		for( int i = 0; i < nCount; ++i )
		{
			int nLen = cEngine.GetParagraph( i ).size();
			if( nOffset <= nLen || i == nCount - 1 )
				return cEngine.ClampPos( TextPos( i, std::min( nOffset, nLen ) ) );
			nOffset -= nLen + 1;
		}
		return TextPos( 0, 0 );
	}

	int CharCount() const
	{
		std::string c = cEngine.GetText();
		return g_utf8_strlen( c.c_str(), c.size() );
	}
};

// The parts of the field, from its bounds
struct TextField::Geometry
{
	Rect cContent;		// inside the frame
	Rect cText;		// where the text goes
	Rect cLeading, cTrailing, cClear, cExtra;	// invalid if not shown
	double vTextX, vTextY;	// the engine's (0,0) in the view
	double vLineHeight;
};

// ===========================================================================

/** Make a field.
 * \param cText The text it starts with.
 * \param pcMessage Sent on commit (Enter, or losing the focus after an edit).
 *****************************************************************************/
TextField::TextField( const Rect& cFrame, const String& cName, const String& cText, Message* pcMessage,
		      uint32 nResizeMask, uint32 nFlags )
	: Control( cFrame, cName, "", pcMessage, nResizeMask, nFlags )
{
	m = new Private();
	m->cEngine.SetText( cText.c_str() );
	m->cEngine.ClearUndo();
	m->nLastGen = m->cEngine.GetGeneration();
}

TextField::~TextField()
{
	if( m->nBlinkTimer > 0 )
		remove_timer( m->nBlinkTimer );
	delete m;
}

// --- Geometry --------------------------------------------------------------

void TextField::_GetGeometry( Geometry* psGeo ) const
{
	ControlLook* pcLook = ControlLook::Get();
	Rect cBounds = GetBounds();
	float vExtraWidth = GetExtraTrailingWidth();
	// The clear button shows while there is text to clear
	bool bShowClear = m->bClearButton && IsEnabled() && !m->bReadOnly && !m->cEngine.IsEmpty();
	psGeo->cContent = pcLook->GetTextFieldContentRect( const_cast<TextField*>( this ), cBounds, GetLookState() );
	Rect r = psGeo->cContent;
	float vGlyphTop = floor( r.top + ( r.Height() + 1.0f - GLYPH_SIZE ) / 2.0f );
	if( m->bMultiLine )
	{
		// The icons sit on the first line; the scroll bar takes the right edge
		m->cEngine.GetLayout( 0 );
		double vFirst = m->cEngine.GetCaretRect( TextPos( 0, 0 ) ).h;
		vGlyphTop = floor( r.top + std::max( 0.0, ( vFirst - GLYPH_SIZE ) / 2.0 ) );
		if( m->bScrollBarShown )
			r.right -= ControlLook::Get()->GetScrollBarSize( const_cast<TextField*>( this ) ) + 2.0f;
	}
	Rect cInvalid( 0, 0, -1, -1 );
	psGeo->cLeading = psGeo->cTrailing = psGeo->cClear = psGeo->cExtra = cInvalid;

	if( m->aeIcon[0] != TextField::ICON_NONE )
	{
		psGeo->cLeading = Rect( r.left, vGlyphTop, r.left + GLYPH_SIZE - 1, vGlyphTop + GLYPH_SIZE - 1 );
		r.left += GLYPH_SIZE + GLYPH_GAP;
	}
	if( vExtraWidth > 0.0f )
	{
		psGeo->cExtra = Rect( r.right - vExtraWidth + 1, r.top, r.right, r.bottom );
		r.right -= vExtraWidth + GLYPH_GAP;
	}
	if( m->aeIcon[1] != TextField::ICON_NONE )
	{
		psGeo->cTrailing = Rect( r.right - GLYPH_SIZE + 1, vGlyphTop, r.right, vGlyphTop + GLYPH_SIZE - 1 );
		r.right -= GLYPH_SIZE + GLYPH_GAP;
	}
	if( bShowClear )
	{
		psGeo->cClear = Rect( r.right - GLYPH_SIZE + 1, vGlyphTop, r.right, vGlyphTop + GLYPH_SIZE - 1 );
		r.right -= GLYPH_SIZE + GLYPH_GAP;
	}
	psGeo->cText = r;

	m->cEngine.GetLayout( 0 );
	if( m->bMultiLine )
	{
		psGeo->vLineHeight = m->cEngine.GetCaretRect( TextPos( 0, 0 ) ).h;
		psGeo->vTextX = r.left - m->vScrollX;
		psGeo->vTextY = r.top - m->vScrollY;
		return;
	}
	psGeo->vLineHeight = m->cEngine.GetParagraphHeight( 0 );
	double vWidth = m->cEngine.GetMaxLineWidth();
	double vAvail = r.Width() + 1.0;
	double vAlign = 0.0;
	if( vWidth < vAvail )
	{
		if( m->nAlign == graphics::TEXTLAYOUT_ALIGN_CENTER )
			vAlign = floor( ( vAvail - vWidth ) / 2.0 );
		else if( m->nAlign == graphics::TEXTLAYOUT_ALIGN_RIGHT )
			vAlign = floor( vAvail - vWidth - 1.0 );
	}
	psGeo->vTextX = r.left + vAlign - m->vScrollX;
	psGeo->vTextY = floor( r.top + ( r.Height() + 1.0 - psGeo->vLineHeight ) / 2.0 );
}

// --- Text ------------------------------------------------------------------

/** Replace the text.  It is not an undo step: undo is cleared.  The caret
 * goes to the end of a single-line field and the start of a multi-line one.
 * \param bNotify Run the changed handlers and send the changed message.
 *****************************************************************************/
void TextField::SetText( const String& cText, bool bNotify )
{
	m->cEngine.SetText( cText.c_str() );
	m->cEngine.ClearUndo();
	// A multi-line field shows new text from its top: the caret goes to the
	// start (the engine leaves it at the end, and _Update() scrolls to it)
	if( m->bMultiLine )
		m->cEngine.SetCaret( TextPos() );
	m->vScrollX = 0.0;
	m->vScrollY = 0.0;
	_Relayout();
	if( !bNotify )
		m->nLastGen = m->cEngine.GetGeneration();
	_Update();
}

String TextField::GetText() const
{
	return String( m->cEngine.GetText() );
}

bool TextField::IsEmpty() const
{
	return m->cEngine.IsEmpty();
}

/** Faded text shown while the field is empty */
void TextField::SetPlaceholder( const String& cText )
{
	m->cPlaceholder = cText;
	if( m->pcPlaceholder == NULL )
	{
		m->pcPlaceholder.reset( new TextEngine() );
		m->pcPlaceholder->SetSingleLine( true );
		if( !m->cFontDescription.empty() )
		{
			PangoFontDescription* psFont = pango_font_description_from_string( m->cFontDescription.c_str() );
			m->pcPlaceholder->SetFont( psFont );
			pango_font_description_free( psFont );
		}
	}
	m->pcPlaceholder->SetText( cText.c_str() );
	m->bDrawnValid = false;
	Invalidate();
	Flush();
}

String TextField::GetPlaceholder() const
{
	return m->cPlaceholder;
}

void TextField::SetMaxLength( int nChars )
{
	m->nMaxLength = nChars > 0 ? nChars : 0;
}

int TextField::GetMaxLength() const
{
	return m->nMaxLength;
}

void TextField::SetFontDescription( const String& cDescription )
{
	m->cFontDescription = cDescription;
	PangoFontDescription* psFont = cDescription.empty() ? NULL : pango_font_description_from_string( cDescription.c_str() );
	m->cEngine.SetFont( psFont );
	if( m->pcPlaceholder != NULL )
		m->pcPlaceholder->SetFont( psFont );
	if( psFont != NULL )
		pango_font_description_free( psFont );
	m->bDrawnValid = false;
	_Relayout();
	_Update();
}

void TextField::SetAlignment( int nAlignment )
{
	m->nAlign = nAlignment;
	m->bDrawnValid = false;
	Invalidate();
	Flush();
}

/** Read-only: the text can be selected and copied, not changed */
void TextField::SetReadOnly( bool bReadOnly )
{
	m->bReadOnly = bReadOnly;
	Invalidate();
	Flush();
}

bool TextField::IsReadOnly() const
{
	return m->bReadOnly;
}

void TextField::SetPasswordMode( bool bPassword )
{
	m->bPassword = bPassword;
	m->cEngine.SetMaskChar( bPassword ? 0x2022 : 0 );	// a bullet
	m->bDrawnValid = false;
	_Update();
}

bool TextField::IsPasswordMode() const
{
	return m->bPassword;
}

void TextField::SetFrameless( bool bFrameless )
{
	m->bFrameless = bFrameless;
	Invalidate();
	Flush();
}

void TextField::SetSelectAllOnFocus( bool bSelectAll )
{
	m->bSelectAllOnFocus = bSelectAll;
}

void TextField::SetPreferredWidthInChars( int nChars )
{
	m->nPrefChars = nChars;
}

// --- Multi-line ----------------------------------------------------------------

void TextField::SetMultiLine( bool bMultiLine )
{
	if( bMultiLine == m->bMultiLine )
		return;
	m->bMultiLine = bMultiLine;
	m->cEngine.SetSingleLine( !bMultiLine );
	m->vScrollX = m->vScrollY = 0.0;
	if( bMultiLine )
	{
		if( m->pcScrollBar == NULL )
		{
			m->pcScrollBar = new ScrollBar( Rect( 0, 0, 15, 15 ), "scroll", new Message( M_TF_SCROLLED ), 0, 0, VERTICAL,
							CF_FOLLOW_RIGHT | CF_FOLLOW_TOP | CF_FOLLOW_BOTTOM );
			m->pcScrollBar->Hide();
			AddChild( m->pcScrollBar );
			if( GetWindow() != NULL )
				m->pcScrollBar->SetTarget( this );
		}
		m->cEngine.SetWidth( -1 );	// _Relayout() sets the wrap width
		_Relayout();
	}
	else
	{
		m->cEngine.SetWidth( -1 );
		m->cEngine.SetViewport( 0, 0 );
		if( m->pcScrollBar != NULL && m->bBarVisible )
			m->pcScrollBar->Hide();
		m->bScrollBarShown = m->bBarVisible = false;
	}
	m->bDrawnValid = false;
	_Update();
}

bool TextField::IsMultiLine() const
{
	return m->bMultiLine;
}

void TextField::SetWordWrap( bool bWrap )
{
	if( bWrap == m->bWrap )
		return;
	m->bWrap = bWrap;
	if( !bWrap )
		m->cEngine.SetWidth( -1 );
	m->vScrollX = 0.0;
	m->bDrawnValid = false;
	_Relayout();
	_EnsureCaretVisible();
	Invalidate();
}

bool TextField::IsWordWrap() const
{
	return m->bWrap;
}

void TextField::SetTabInserts( bool bInserts )
{
	m->bTabInserts = bInserts;
}

bool TextField::GetTabInserts() const
{
	return m->bTabInserts;
}

void TextField::SetPreferredHeightInLines( int nLines )
{
	m->nPrefLines = nLines;
}

int TextField::GetLineCount() const
{
	return m->cEngine.GetParagraphCount();
}

void TextField::SetScrollOffset( float vOffset )
{
	if( m->bMultiLine )
		_SetScrollY( vOffset );
}

float TextField::GetScrollOffset() const
{
	return m->vScrollY;
}

void TextField::ScrollToCaret()
{
	_EnsureCaretVisible();
	Invalidate();
}

// --- Selection and editing -----------------------------------------------

void TextField::Select( int nStart, int nEnd )
{
	m->cEngine.Select( TextRange( m->OffsetToPos( nStart ), m->OffsetToPos( nEnd ) ) );
	_Update();
}

void TextField::SelectAll()
{
	m->cEngine.SelectAll();
	_Update();
}

void TextField::GetSelection( int* pnStart, int* pnEnd ) const
{
	TextRange r = m->cEngine.GetSelection();
	if( pnStart != NULL )
		*pnStart = m->PosToOffset( r.cStart );
	if( pnEnd != NULL )
		*pnEnd = m->PosToOffset( r.cEnd );
}

String TextField::GetSelectedText() const
{
	return String( m->cEngine.GetSelectedText() );
}

void TextField::SetCaretPos( int nOffset )
{
	m->cEngine.SetCaret( m->OffsetToPos( nOffset ) );
	_Update();
}

int TextField::GetCaretPos() const
{
	return m->PosToOffset( m->cEngine.GetCaret() );
}

/** Insert as if typed: through the input filter and the maximum length */
void TextField::Insert( const String& cText )
{
	if( m->bReadOnly )
		return;
	std::string c = cText.c_str();
	if( m->bMultiLine )
	{
		// \r\n and \r become \n
		std::string n;
		n.reserve( c.size() );
		for( size_t i = 0; i < c.size(); ++i )
		{
			if( c[i] == '\r' )
			{
				n += '\n';
				if( i + 1 < c.size() && c[i + 1] == '\n' )
					++i;
			}
			else
				n += c[i];
		}
		c.swap( n );
	}
	else
	{
		for( size_t i = 0; i < c.size(); ++i )
			if( c[i] == '\n' || c[i] == '\r' )
				c[i] = ' ';
	}
	if( m->fnFilter )
		c = m->fnFilter( String( c ) ).c_str();
	if( m->nMaxLength > 0 )
	{
		std::string cSel = m->cEngine.GetSelectedText();
		int nRoom = m->nMaxLength - ( m->CharCount() - ( int )g_utf8_strlen( cSel.c_str(), cSel.size() ) );
		if( nRoom <= 0 )
			return;
		if( ( int )g_utf8_strlen( c.c_str(), c.size() ) > nRoom )
			c.erase( g_utf8_offset_to_pointer( c.c_str(), nRoom ) - c.c_str() );
	}
	if( c.empty() )
		return;
	m->cEngine.InsertText( c );
	_Update();
}

void TextField::Cut()
{
	if( m->bPassword || m->bReadOnly || !m->cEngine.HasSelection() )
		return;
	Copy();
	m->cEngine.DeleteBackward();
	m->cEngine.BreakUndoCoalescing();
	_Update();
}

void TextField::Copy()
{
	if( m->bPassword || !m->cEngine.HasSelection() )
		return;
	Clipboard cClipboard;
	cClipboard.Lock();
	cClipboard.Clear();
	cClipboard.GetData()->AddString( "text/plain", String( m->cEngine.GetSelectedText() ) );
	cClipboard.Commit();
	cClipboard.Unlock();
}

void TextField::Paste()
{
	if( m->bReadOnly )
		return;
	Clipboard cClipboard;
	String cText;
	cClipboard.Lock();
	Message* pcData = cClipboard.GetData();
	bool bFound = ( pcData != NULL && pcData->FindString( "text/plain", &cText ) == 0 );
	cClipboard.Unlock();
	if( bFound )
	{
		m->cEngine.BreakUndoCoalescing();
		Insert( cText );
		m->cEngine.BreakUndoCoalescing();
	}
}

void TextField::Clear()
{
	if( m->cEngine.IsEmpty() )
		return;
	m->cEngine.SelectAll();
	m->cEngine.DeleteBackward();
	m->cEngine.BreakUndoCoalescing();
	_Update();
}

bool TextField::Undo()
{
	bool b = m->cEngine.Undo();
	_Update();
	return b;
}

bool TextField::Redo()
{
	bool b = m->cEngine.Redo();
	_Update();
	return b;
}

bool TextField::CanUndo() const
{
	return m->cEngine.CanUndo();
}

bool TextField::CanRedo() const
{
	return m->cEngine.CanRedo();
}

// --- Icons and menus ---------------------------------------------------------

void TextField::SetIcon( Side eSide, Icon eIcon )
{
	m->aeIcon[eSide] = eIcon;
	m->bDrawnValid = false;
	Invalidate();
	Flush();
}

void TextField::SetIconMenu( Side eSide, Menu* pcMenu )
{
	m->apcIconMenu[eSide] = pcMenu;
}

void TextField::SetIconMessage( Side eSide, Message* pcMessage )
{
	delete m->apcIconMessage[eSide];
	m->apcIconMessage[eSide] = pcMessage;
}

void TextField::SetClearButton( bool bShow )
{
	m->bClearButton = bShow;
	m->bDrawnValid = false;
	Invalidate();
	Flush();
}

void TextField::SetContextMenu( Menu* pcMenu )
{
	m->pcContextMenu = pcMenu;
}

/** Add items to the right-click menu.  The default does nothing; the
 *  on_context_menu() handlers run after it. */
void TextField::BuildContextMenu( Menu* pcMenu )
{
}

// --- Validation and filtering ----------------------------------------------

void TextField::SetValidationState( Validation eState, const String& cMessage )
{
	if( eState == m->eValidation && cMessage == m->cValidationMessage )
		return;
	if( m->eValidation == VALID && eState != VALID )
		m->cSavedToolTip = GetToolTip();
	m->eValidation = eState;
	m->cValidationMessage = cMessage;
	/* SetToolTip makes a new tooltip window each time: only when the tip changes */
	const String cTip = eState == VALID ? m->cSavedToolTip : cMessage;
	if( cTip != GetToolTip() )
		SetToolTip( cTip );
	Invalidate();
	Flush();
}

TextField::Validation TextField::GetValidationState() const
{
	return m->eValidation;
}

void TextField::set_validator( Validator fnValidator )
{
	m->fnValidator = fnValidator;
	if( fnValidator )
	{
		ValidationResult r = fnValidator( GetText() );
		SetValidationState( r.eState, r.cMessage );
	}
}

void TextField::set_input_filter( InputFilter fnFilter )
{
	m->fnFilter = fnFilter;
}

// --- Events ------------------------------------------------------------------

/** Every edit, with the new text */
HandlerId TextField::on_changed( TextHandler fnHandler )
{
	return m->cChanged.Add( std::move( fnHandler ), m->NextId() );
}

/** Enter, or the focus lost after an edit */
HandlerId TextField::on_commit( TextHandler fnHandler )
{
	return m->cCommit.Add( std::move( fnHandler ), m->NextId() );
}

/** Escape */
HandlerId TextField::on_cancel( VoidHandler fnHandler )
{
	return m->cCancel.Add( std::move( fnHandler ), m->NextId() );
}

HandlerId TextField::on_selection_changed( VoidHandler fnHandler )
{
	return m->cSelection.Add( std::move( fnHandler ), m->NextId() );
}

/** Before the right-click menu opens: add items to it */
HandlerId TextField::on_context_menu( MenuHandler fnHandler )
{
	return m->cContextMenu.Add( std::move( fnHandler ), m->NextId() );
}

HandlerId TextField::on_leading_icon_click( VoidHandler fnHandler )
{
	return m->cLeadingClick.Add( std::move( fnHandler ), m->NextId() );
}

HandlerId TextField::on_trailing_icon_click( VoidHandler fnHandler )
{
	return m->cTrailingClick.Add( std::move( fnHandler ), m->NextId() );
}

bool TextField::remove_handler( HandlerId nId )
{
	if( m->cChanged.Remove( nId ) || m->cCommit.Remove( nId ) || m->cCancel.Remove( nId ) ||
	    m->cSelection.Remove( nId ) || m->cContextMenu.Remove( nId ) ||
	    m->cLeadingClick.Remove( nId ) || m->cTrailingClick.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void TextField::SetChangedMessage( Message* pcMessage )
{
	delete m->pcChangedMessage;
	m->pcChangedMessage = pcMessage;
}

void TextField::SetCancelMessage( Message* pcMessage )
{
	delete m->pcCancelMessage;
	m->pcCancelMessage = pcMessage;
}

// --- From Control ------------------------------------------------------------

void TextField::SetValue( Variant cValue, bool bInvoke )
{
	SetText( cValue.AsString(), bInvoke );
}

Variant TextField::GetValue() const
{
	return Variant( GetText() );
}

void TextField::EnableStatusChanged( bool bIsEnabled )
{
	m->bDrawnValid = false;
	Invalidate();
	Flush();
}

void TextField::AttachedToWindow()
{
	Control::AttachedToWindow();
	m->bWindowActive = GetWindow() != NULL ? GetWindow()->IsActive() : true;
	if( m->pcScrollBar != NULL )
		m->pcScrollBar->SetTarget( this );
	_Relayout();
}

void TextField::DetachedFromWindow()
{
	if( m->nBlinkTimer > 0 )
		remove_timer( m->nBlinkTimer );
	m->nBlinkTimer = -1;
	Control::DetachedFromWindow();
}

uint32 TextField::GetLookState() const
{
	uint32 nState = ControlLook::STATE_NORMAL;
	if( !IsEnabled() )
		nState |= ControlLook::STATE_DISABLED;
	if( HasFocus() && IsEnabled() )
		nState |= ControlLook::STATE_FOCUSED;
	if( m->bHover && IsEnabled() )
		nState |= ControlLook::STATE_HOVER;
	if( !m->bWindowActive )
		nState |= ControlLook::STATE_INACTIVE_WINDOW;
	if( m->eValidation == VALID_WARNING )
		nState |= ControlLook::STATE_WARNING;
	else if( m->eValidation == VALID_ERROR )
		nState |= ControlLook::STATE_ERROR;
	if( m->bFrameless )
		nState |= ControlLook::STATE_NO_FRAME;
	return nState;
}

Point TextField::GetPreferredSize( bool bLargest ) const
{
	ControlLook* pcLook = ControlLook::Get();
	Rect cInsets = pcLook->GetTextFieldInsets( const_cast<TextField*>( this ) );
	m->cEngine.GetLayout( 0 );
	float vLine = ceil( m->cEngine.GetParagraphHeight( 0 ) );
	float vHeight = std::max( vLine, GLYPH_SIZE ) + cInsets.top + cInsets.bottom + 6.0f;
	if( m->bMultiLine )
	{
		float vLineH = ceil( m->cEngine.GetCaretRect( TextPos( 0, 0 ) ).h );
		vHeight = std::max( 1, m->nPrefLines ) * vLineH + cInsets.top + cInsets.bottom + 6.0f;
		if( bLargest )
			return Point( COORD_MAX, COORD_MAX );
	}
	if( bLargest )
		return Point( COORD_MAX, vHeight );
	float vChar = vLine * 0.5f;
	float vWidth = m->nPrefChars * vChar + cInsets.left + cInsets.right + 8.0f;
	if( m->aeIcon[0] != ICON_NONE )
		vWidth += GLYPH_SIZE + GLYPH_GAP;
	if( m->aeIcon[1] != ICON_NONE || m->bClearButton )
		vWidth += GLYPH_SIZE + GLYPH_GAP;
	vWidth += GetExtraTrailingWidth();
	if( m->bMultiLine )
		vWidth += pcLook->GetScrollBarSize( const_cast<TextField*>( this ) ) + 2.0f;
	return Point( ceil( vWidth ), vHeight );
}

// --- Drawing -----------------------------------------------------------------

void TextField::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void TextField::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	ControlLook* pcLook = ControlLook::Get();
	uint32 nState = GetLookState();
	Geometry sGeo;
	_GetGeometry( &sGeo );

	pcLook->DrawBackground( cGraphics, this, GetBounds(), nState & ControlLook::STATE_DISABLED );
	pcLook->DrawTextField( cGraphics, this, GetBounds(), nState );

	// Icons
	for( int i = 0; i < 2; ++i )
	{
		Rect r = i == 0 ? sGeo.cLeading : sGeo.cTrailing;
		if( !r.IsValid() )
			continue;
		uint32 nGlyphState = nState & ~( ControlLook::STATE_HOVER | ControlLook::STATE_ACTIVE );
		Part ePart = i == 0 ? PART_LEADING : PART_TRAILING;
		if( m->eHover == ePart )
			nGlyphState |= ControlLook::STATE_HOVER;
		if( m->ePressed == ePart )
			nGlyphState |= ControlLook::STATE_ACTIVE;
		pcLook->DrawFieldGlyph( cGraphics, this, r, m->aeIcon[i] == ICON_SEARCH ? ControlLook::FIELD_GLYPH_SEARCH : ControlLook::FIELD_GLYPH_CLEAR, nGlyphState );
	}
	if( sGeo.cClear.IsValid() )
	{
		uint32 nGlyphState = nState & ~( ControlLook::STATE_HOVER | ControlLook::STATE_ACTIVE );
		if( m->eHover == PART_CLEAR )
			nGlyphState |= ControlLook::STATE_HOVER;
		if( m->ePressed == PART_CLEAR )
			nGlyphState |= ControlLook::STATE_ACTIVE;
		pcLook->DrawFieldGlyph( cGraphics, this, sGeo.cClear, ControlLook::FIELD_GLYPH_CLEAR, nGlyphState );
	}
	if( sGeo.cExtra.IsValid() )
		DrawExtraTrailing( cGraphics, sGeo.cExtra, nState );

	// The text, from the back buffer
	int nWidth = ( int )sGeo.cText.Width() + 2, nHeight = ( int )sGeo.cText.Height() + 2;
	if( nWidth > 1 && nHeight > 1 )
	{
		if( m->pcBuffer == NULL || nWidth != m->nBufWidth || nHeight != m->nBufHeight )
		{
			m->_FreeBuffer();
			m->pcBuffer = new Bitmap( nWidth, nHeight, CS_RGBA32, Bitmap::SHARE_FRAMEBUFFER );
			m->psSurface = cairo_image_surface_create_for_data( m->pcBuffer->LockRaster(), CAIRO_FORMAT_ARGB32,
									     nWidth, nHeight, m->pcBuffer->GetBytesPerRow() );
			m->nBufWidth = nWidth;
			m->nBufHeight = nHeight;
		}
		bool bPlaceholder = m->cEngine.IsEmpty() && m->pcPlaceholder != NULL && !m->cPlaceholder.empty();
		Private::Key sKey;
		sKey.nGen = m->cEngine.GetGeneration();
		sKey.cAnchor = m->cEngine.GetAnchor();
		sKey.cCaret = m->cEngine.GetCaret();
		sKey.vX = sGeo.vTextX - sGeo.cText.left;
		sKey.vY = sGeo.vTextY - sGeo.cText.top;
		sKey.nState = nState & ( ControlLook::STATE_DISABLED | ControlLook::STATE_FOCUSED | ControlLook::STATE_INACTIVE_WINDOW );
		sKey.bPlaceholder = bPlaceholder;
		graphics::Colour cText( graphics::Colour::COL_TEXT );
		graphics::Colour cBackground( graphics::Colour::COL_TEXT_BACKGROUND );
		graphics::Colour cSelBack, cSelText;
		pcLook->GetSelectionColours( this, nState, cSelBack, cSelText );
		sKey.anColours[0] = pack_colour( cText );
		sKey.anColours[1] = pack_colour( cBackground );
		sKey.anColours[2] = pack_colour( cSelBack );
		sKey.anColours[3] = pack_colour( cSelText );
		if( !m->bDrawnValid || !( sKey == m->sDrawn ) )
		{
			cairo_t* cr = cairo_create( m->psSurface );
			cairo_set_operator( cr, CAIRO_OPERATOR_CLEAR );
			cairo_paint( cr );
			cairo_set_operator( cr, CAIRO_OPERATOR_OVER );

			graphics::TextDrawStyle sStyle;
			double vY = sGeo.vTextY - sGeo.cText.top;
			if( bPlaceholder )
			{
				sStyle.sText = to_text_colour( mix( cText, cBackground, ( nState & ControlLook::STATE_DISABLED ) ? 0.7 : 0.5 ) );
				sStyle.bDrawSelection = false;
				m->pcPlaceholder->Draw( cr, sKey.vX, vY, 0, sGeo.vLineHeight, sStyle );
			}
			else
			{
				sStyle.sText = to_text_colour( ( nState & ControlLook::STATE_DISABLED ) ? mix( cText, cBackground, 0.55 ) : cText );
				sStyle.sSelectionBackground = to_text_colour( cSelBack );
				sStyle.sSelectionText = to_text_colour( cSelText );
				sStyle.bDrawSelection = ( nState & ControlLook::STATE_FOCUSED ) != 0;
				if( m->bMultiLine )
				{
					double vTop = -vY, vHeight = sGeo.cText.Height() + 1.0;
					m->cEngine.SetViewport( vTop, vHeight );
					m->cEngine.Draw( cr, sKey.vX, vY, vTop, vTop + vHeight + 1.0, sStyle );
				}
				else
				{
					m->cEngine.SetViewport( 0, sGeo.vLineHeight );
					m->cEngine.Draw( cr, sKey.vX, vY, 0, sGeo.vLineHeight, sStyle );
				}
			}
			cairo_destroy( cr );
			cairo_surface_flush( m->psSurface );
			m->sDrawn = sKey;
			m->bDrawnValid = true;
		}
		graphics::eOperator eOld = cGraphics.GetOperator();
		cGraphics.SetOperator( graphics::OPERATOR_OVER );
		cGraphics.DrawBitmap( m->pcBuffer, Point( sGeo.cText.left, sGeo.cText.top ) );
		cGraphics.SetOperator( eOld );
	}

	// The caret
	if( ( nState & ControlLook::STATE_FOCUSED ) && m->bCaretOn && !m->bReadOnly && m->bWindowActive &&
	    !m->cEngine.HasSelection() )
	{
		TextRect r = m->cEngine.GetCaretRect( m->cEngine.GetCaret() );
		float x = floor( sGeo.vTextX + r.x );
		float y = sGeo.vTextY + r.y;
		bool bVisible = !m->bMultiLine || ( y >= sGeo.cText.top - 1 && y + r.h - 1 <= sGeo.cText.bottom + 1 );
		if( bVisible && x >= sGeo.cText.left - 1 && x <= sGeo.cText.right + 1 )
		{
			Rect cCaret( x, sGeo.vTextY + r.y, x, sGeo.vTextY + r.y + r.h - 1 );
			pcLook->DrawCaret( cGraphics, this, cCaret, nState );
		}
	}
}

void TextField::FrameSized( const Point& cDelta )
{
	Control::FrameSized( cDelta );
	if( m->bMultiLine )
	{
		_Relayout();
		_SetScrollY( m->vScrollY );	// clamp
	}
	else
		_EnsureCaretVisible();
	Invalidate();
	Flush();
}

// --- Internals ---------------------------------------------------------------

// Keep the caret in the text area by scrolling sideways
void TextField::_EnsureCaretVisible()
{
	Geometry sGeo;
	_GetGeometry( &sGeo );
	double vAvail = sGeo.cText.Width() + 1.0 - ControlLook::Get()->GetCaretWidth( this );
	double vWidth = m->cEngine.GetMaxLineWidth();
	TextRect sCaret = m->cEngine.GetCaretRect( m->cEngine.GetCaret() );
	double vCaret = sCaret.x;
	if( m->bMultiLine )
	{
		double vHeight = sGeo.cText.Height() + 1.0;
		double vY = m->vScrollY;
		if( sCaret.y + sCaret.h > vY + vHeight )
			vY = sCaret.y + sCaret.h - vHeight;
		if( sCaret.y < vY )
			vY = sCaret.y;
		_SetScrollY( vY );
		if( m->bWrap )
		{
			m->vScrollX = 0.0;
			return;
		}
	}
	double vScroll = m->vScrollX;

	if( vWidth <= vAvail )
		vScroll = 0.0;
	else
	{
		if( vCaret - vScroll > vAvail )
			vScroll = vCaret - vAvail;
		if( vCaret - vScroll < 0.0 )
			vScroll = vCaret;
		// No empty space after the end of the text
		if( vWidth - vScroll < vAvail )
			vScroll = vWidth - vAvail;
		if( vScroll < 0.0 )
			vScroll = 0.0;
	}
	m->vScrollX = floor( vScroll );
}

// After anything that may change the text, the selection or the caret
void TextField::_Update()
{
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	bool bChanged = m->cEngine.GetGeneration() != m->nLastGen;
	TextRange cSel = m->cEngine.GetSelection();
	bool bSelection = !( cSel.cStart == m->cLastSelection.cStart && cSel.cEnd == m->cLastSelection.cEnd );

	m->nLastGen = m->cEngine.GetGeneration();
	m->cLastSelection = cSel;
	_RestartBlink();
	if( bChanged )
		_Relayout();
	_EnsureCaretVisible();
	Invalidate();
	Flush();

	if( bChanged )
	{
		m->bEdited = true;
		String cText = GetText();
		if( m->fnValidator )
		{
			ValidationResult r = m->fnValidator( cText );
			SetValidationState( r.eState, r.cMessage );
		}
		TextChanged();
		m->cChanged( cText );
		if( !*pbAlive )
			return;
		if( m->pcChangedMessage != NULL )
			Invoke( m->pcChangedMessage );
	}
	if( bSelection && *pbAlive )
		m->cSelection();
}

// Multi-line: the wrap width, the scroll bar and the viewport
void TextField::_Relayout()
{
	if( !m->bMultiLine )
		return;
	ControlLook* pcLook = ControlLook::Get();
	Geometry sGeo;
	double vTotal = 0.0, vAvail = 0.0;
	// Twice at most: showing the scroll bar narrows the text, which may
	// wrap it into more lines (or hiding it, fewer)
	for( int nPass = 0; nPass < 3; ++nPass )
	{
		_GetGeometry( &sGeo );
		if( m->bWrap )
		{
			double vWidth = std::max( 1.0, sGeo.cText.Width() + 1.0 - pcLook->GetCaretWidth( this ) );
			if( vWidth != m->cEngine.GetWidth() )
			{
				m->cEngine.SetWidth( vWidth );
				m->bDrawnValid = false;
			}
		}
		vTotal = m->cEngine.GetHeight();
		vAvail = sGeo.cText.Height() + 1.0;
		bool bShow = vTotal > vAvail + 0.5;
		if( bShow == m->bScrollBarShown || nPass == 2 )
			break;
		m->bScrollBarShown = bShow;
		m->bDrawnValid = false;
	}
	if( m->pcScrollBar == NULL )
		return;
	if( m->bScrollBarShown )
	{
		Rect cContent = pcLook->GetTextFieldContentRect( this, GetBounds(), GetLookState() );
		float vBar = pcLook->GetScrollBarSize( this );
		m->pcScrollBar->SetFrame( Rect( cContent.right - vBar + 1, cContent.top, cContent.right, cContent.bottom ) );
		m->pcScrollBar->SetMinMax( 0, vTotal - vAvail );
		m->pcScrollBar->SetProportion( vAvail / vTotal );
		m->pcScrollBar->SetSteps( sGeo.vLineHeight, std::max( vAvail - sGeo.vLineHeight, 1.0 ) );
		m->pcScrollBar->SetValue( m->vScrollY, false );
		if( !m->bBarVisible )
			m->pcScrollBar->Show();
		m->bBarVisible = true;
	}
	else if( m->bBarVisible )
	{
		m->pcScrollBar->Hide();
		m->bBarVisible = false;
	}
	m->cEngine.SetViewport( m->vScrollY, vAvail );
}

void TextField::_SetScrollY( double vScroll )
{
	Geometry sGeo;
	_GetGeometry( &sGeo );
	double vAvail = sGeo.cText.Height() + 1.0;
	double vMax = std::max( 0.0, m->cEngine.GetHeight() - vAvail );
	vScroll = floor( std::max( 0.0, std::min( vScroll, vMax ) ) );
	if( vScroll == m->vScrollY )
		return;
	m->vScrollY = vScroll;
	m->cEngine.SetViewport( vScroll, vAvail );
	if( m->pcScrollBar != NULL && m->bScrollBarShown )
		m->pcScrollBar->SetValue( vScroll, false );
	Invalidate();	Flush();
}

void TextField::_RestartBlink()
{
	m->bCaretOn = true;
	if( !HasFocus() || GetLooper() == NULL )
		return;
	if( m->nBlinkTimer > 0 )
		remove_timer( m->nBlinkTimer );
	m->nBlinkTimer = on_timer_tick( CARET_BLINK, [this]()
	{
		m->bCaretOn = !m->bCaretOn;
		_InvalidateCaret();
	} );
}

void TextField::_StopBlink()
{
	if( m->nBlinkTimer > 0 )
		remove_timer( m->nBlinkTimer );
	m->nBlinkTimer = -1;
	m->bCaretOn = true;
}

void TextField::_InvalidateCaret()
{
	Geometry sGeo;
	_GetGeometry( &sGeo );
	TextRect r = m->cEngine.GetCaretRect( m->cEngine.GetCaret() );
	float x = floor( sGeo.vTextX + r.x );
	float w = ControlLook::Get()->GetCaretWidth( this );
	Invalidate( Rect( x - 1, sGeo.vTextY + r.y - 1, x + w + 1, sGeo.vTextY + r.y + r.h + 1 ) );
	Flush();
}

void TextField::Commit()
{
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->bEdited = false;
	m->cEngine.BreakUndoCoalescing();
	m->cCommit( GetText() );
	if( *pbAlive && GetMessage() != NULL )
		Invoke();
}

void TextField::Cancel()
{
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->cCancel();
	if( *pbAlive && m->pcCancelMessage != NULL )
		Invoke( m->pcCancelMessage );
}

void TextField::TextChanged()
{
}

float TextField::GetExtraTrailingWidth() const
{
	return 0.0f;
}

void TextField::DrawExtraTrailing( graphics::Graphics& cGraphics, const Rect& cRect, uint32 nState )
{
}

bool TextField::ExtraTrailingClicked( const Point& cPosition, const Rect& cRect )
{
	return false;
}

bool TextField::PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	return false;
}

// Which part of the field a point is in
int TextField::_HitPart( const Geometry& sGeo, const Point& cPos )
{
	if( sGeo.cLeading.IsValid() && sGeo.cLeading.DoIntersect( cPos ) )
		return PART_LEADING;
	if( sGeo.cTrailing.IsValid() && sGeo.cTrailing.DoIntersect( cPos ) )
		return PART_TRAILING;
	if( sGeo.cClear.IsValid() && sGeo.cClear.DoIntersect( cPos ) )
		return PART_CLEAR;
	if( sGeo.cExtra.IsValid() && sGeo.cExtra.DoIntersect( cPos ) )
		return PART_EXTRA;
	return PART_TEXT;
}

void TextField::_IconClicked( int nSide )
{
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	if( m->apcIconMenu[nSide] != NULL )
	{
		m->apcIconMenu[nSide]->Open( ConvertToScreen( Point( GetBounds().left, GetBounds().bottom + 1 ) ) );
		return;
	}
	if( m->aeIcon[nSide] == ICON_CLEAR )
	{
		Clear();
		if( !*pbAlive )
			return;
	}
	if( nSide == 0 )
		m->cLeadingClick();
	else
		m->cTrailingClick();
	if( *pbAlive && m->apcIconMessage[nSide] != NULL )
		Invoke( m->apcIconMessage[nSide] );
}

void TextField::_OpenContextMenu( const Point& cScreenPos )
{
	if( m->pcContextMenu != NULL )
	{
		m->pcContextMenu->Open( cScreenPos );
		return;
	}
	delete m->pcDefaultMenu;
	Menu* pcMenu = new Menu( Rect( 0, 0, 0, 0 ), "text_field_menu", ITEMS_IN_COLUMN );
	m->pcDefaultMenu = pcMenu;
	bool bEditable = IsEnabled() && !m->bReadOnly;
	bool bSel = m->cEngine.HasSelection();
	struct
	{
		const char* pzLabel;
		int nCode;
		bool bEnabled;
	} asItems[] =
	{
		{ "Undo", M_TF_UNDO, bEditable && m->cEngine.CanUndo() },
		{ "Redo", M_TF_REDO, bEditable && m->cEngine.CanRedo() },
		{ NULL, 0, false },
		{ "Cut", M_TF_CUT, bEditable && bSel && !m->bPassword },
		{ "Copy", M_TF_COPY, bSel && !m->bPassword },
		{ "Paste", M_TF_PASTE, bEditable },
		{ "Delete", M_TF_DELETE, bEditable && bSel },
		{ NULL, 0, false },
		{ "Select All", M_TF_SELECT_ALL, !m->cEngine.IsEmpty() }
	};
	for( size_t i = 0; i < sizeof( asItems ) / sizeof( asItems[0] ); ++i )
	{
		if( asItems[i].pzLabel == NULL )
		{
			pcMenu->AddItem( new MenuSeparator() );
			continue;
		}
		MenuItem* pcItem = new MenuItem( asItems[i].pzLabel, new Message( asItems[i].nCode ) );
		pcItem->SetEnable( asItems[i].bEnabled );
		pcMenu->AddItem( pcItem );
	}
	BuildContextMenu( pcMenu );
	std::shared_ptr<bool> pbAlive = m->pbAlive;
	m->cContextMenu( *pcMenu );
	if( !*pbAlive )
		return;
	pcMenu->SetTargetForItems( this );
	pcMenu->Open( cScreenPos );
}

// --- Input -------------------------------------------------------------------

void TextField::MouseDown( const Point& cPosition, uint32 nButton )
{
	if( !IsEnabled() )
	{
		Control::MouseDown( cPosition, nButton );
		return;
	}
	MakeFocus( true );
	Geometry sGeo;
	_GetGeometry( &sGeo );
	Part ePart = ( Part )_HitPart( sGeo, cPosition );

	Message* pcMsg = GetLooper() != NULL ? GetLooper()->GetCurrentMessage() : NULL;
	int32 nClicks = 1, nQualifiers = 0;
	if( pcMsg != NULL )
	{
		pcMsg->FindInt32( "_clicks", &nClicks );
		pcMsg->FindInt32( "_qualifiers", &nQualifiers );
	}

	if( nButton == 2 )
	{
		if( ePart == PART_TEXT )
		{
			// Keep a selection the click is in; otherwise move the caret there
			TextPos p = m->cEngine.HitTest( cPosition.x - sGeo.vTextX, m->bMultiLine ? cPosition.y - sGeo.vTextY : sGeo.vLineHeight / 2 );
			TextRange r = m->cEngine.GetSelection();
			if( !( m->cEngine.HasSelection() && p >= r.cStart && p <= r.cEnd ) )
				m->cEngine.SetCaret( p );
			_Update();
			_OpenContextMenu( ConvertToScreen( cPosition ) );
		}
		return;
	}
	if( nButton != 1 )
		return;

	m->ePressed = ePart;
	switch( ePart )
	{
		case PART_LEADING:
		case PART_TRAILING:
		case PART_CLEAR:
			Invalidate();
			Flush();
			return;
		case PART_EXTRA:
			m->ePressed = PART_NONE;
			ExtraTrailingClicked( cPosition, sGeo.cExtra );
			return;
		default:
			break;
	}
	TextPos p = m->cEngine.HitTest( cPosition.x - sGeo.vTextX, m->bMultiLine ? cPosition.y - sGeo.vTextY : sGeo.vLineHeight / 2 );
	if( nClicks == 2 )
		m->cEngine.Select( m->cEngine.WordAt( p ) );
	else if( nClicks >= 3 && m->bMultiLine )
		m->cEngine.Select( m->cEngine.ParagraphAt( p ) );
	else if( nClicks >= 3 )
		m->cEngine.SelectAll();
	else
		m->cEngine.SetCaret( p, ( nQualifiers & QUAL_SHIFT ) != 0 );
	m->bSelecting = ( nClicks == 1 );
	_Update();
}

void TextField::MouseUp( const Point& cPosition, uint32 nButton, Message* pcData )
{
	m->bSelecting = false;
	Part ePressed = m->ePressed;
	m->ePressed = PART_NONE;
	if( ePressed == PART_NONE || ePressed == PART_TEXT )
	{
		if( pcData != NULL )
			Control::MouseUp( cPosition, nButton, pcData );
		return;
	}
	Geometry sGeo;
	_GetGeometry( &sGeo );
	Invalidate();
	Flush();
	if( ( Part )_HitPart( sGeo, cPosition ) != ePressed )
		return;
	if( ePressed == PART_CLEAR )
	{
		Clear();
		MakeFocus( true );
	}
	else
		_IconClicked( ePressed == PART_LEADING ? 0 : 1 );
}

void TextField::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	Geometry sGeo;
	_GetGeometry( &sGeo );

	bool bInside = ( nCode != MOUSE_EXITED && nCode != MOUSE_OUTSIDE );
	Part eHover = bInside ? ( Part )_HitPart( sGeo, cPosition ) : PART_NONE;
	if( eHover == PART_TEXT )
		eHover = PART_NONE;
	if( bInside != m->bHover || eHover != m->eHover )
	{
		m->bHover = bInside;
		m->eHover = eHover;
		Invalidate();
		Flush();
	}
	if( m->bSelecting && ( nButtons & 1 ) )
	{
		TextPos p = m->cEngine.HitTest( cPosition.x - sGeo.vTextX, m->bMultiLine ? cPosition.y - sGeo.vTextY : sGeo.vLineHeight / 2 );
		if( p != m->cEngine.GetCaret() )
		{
			m->cEngine.SetCaret( p, true );
			_Update();
		}
	}
	else if( !( nButtons & 1 ) )
		m->bSelecting = false;
}

void TextField::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() || PreKeyDown( pzString, pzRawString, nQualifiers ) )
	{
		if( !IsEnabled() )
			Control::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	bool bShift = ( nQualifiers & QUAL_SHIFT ) != 0;
	bool bCtrl = ( nQualifiers & QUAL_CTRL ) != 0;
	bool bEditable = !m->bReadOnly;

	// Ctrl+letter shortcuts, by the raw key
	if( bCtrl && pzRawString != NULL && pzRawString[0] != '\0' && pzRawString[1] == '\0' )
	{
		switch( tolower( ( unsigned char )pzRawString[0] ) )
		{
			case 'a': SelectAll(); return;
			case 'c': Copy(); return;
			case 'x': Cut(); return;
			case 'v': Paste(); return;
			case 'z': if( bShift ) Redo(); else Undo(); return;
			case 'y': Redo(); return;
			default: break;
		}
	}

	if( pzString[0] != '\0' && pzString[1] == '\0' )
	{
		switch( pzString[0] )
		{
			case VK_LEFT_ARROW:
			case VK_RIGHT_ARROW:
				m->cEngine.MoveCaret( bCtrl ? TextEngine::MOVE_WORD : TextEngine::MOVE_GRAPHEME,
						      pzString[0] == VK_LEFT_ARROW ? -1 : 1, bShift );
				_Update();
				return;
			case VK_HOME:
			case VK_END:
				m->cEngine.MoveCaret( m->bMultiLine && !bCtrl ? TextEngine::MOVE_LINE_END : TextEngine::MOVE_DOCUMENT_END,
						      pzString[0] == VK_HOME ? -1 : 1, bShift );
				_Update();
				return;
			case VK_BACKSPACE:
				if( bEditable )
				{
					m->cEngine.DeleteBackward( bCtrl );
					_Update();
				}
				return;
			case VK_DELETE:
				if( bShift )
					Cut();
				else if( bEditable )
				{
					m->cEngine.DeleteForward( bCtrl );
					_Update();
				}
				return;
			case VK_INSERT:
				if( bCtrl )
					Copy();
				else if( bShift )
					Paste();
				return;
			case VK_ENTER:
				if( m->bMultiLine && !bCtrl )
				{
					if( bEditable )
					{
						m->cEngine.BreakUndoCoalescing();
						Insert( "\n" );
					}
					return;
				}
				Commit();
				return;
			case VK_ESCAPE:
				Cancel();
				return;
			case VK_UP_ARROW:
			case VK_DOWN_ARROW:
			case VK_PAGE_UP:
			case VK_PAGE_DOWN:
				if( m->bMultiLine )
				{
					bool bUp = pzString[0] == VK_UP_ARROW || pzString[0] == VK_PAGE_UP;
					bool bPage = pzString[0] == VK_PAGE_UP || pzString[0] == VK_PAGE_DOWN;
					m->cEngine.MoveCaret( bPage ? TextEngine::MOVE_PAGE : TextEngine::MOVE_LINE, bUp ? -1 : 1, bShift );
					_Update();
					return;
				}
				Control::KeyDown( pzString, pzRawString, nQualifiers );
				return;
			case VK_TAB:
				if( m->bMultiLine && m->bTabInserts && !bCtrl && !bShift )
				{
					if( bEditable )
						Insert( "\t" );
					return;
				}
				Control::KeyDown( pzString, pzRawString, nQualifiers );
				return;
			case VK_FUNCTION_KEY:
				Control::KeyDown( pzString, pzRawString, nQualifiers );
				return;
			default:
				break;
		}
	}

	// Typed text
	if( !bCtrl && ( unsigned char )pzString[0] >= 0x20 && pzString[0] != 0x7f )
	{
		if( bEditable )
			Insert( pzString );
		return;
	}
	Control::KeyDown( pzString, pzRawString, nQualifiers );
}

void TextField::WheelMoved( const Point& cDelta )
{
	if( m->bMultiLine && m->bScrollBarShown && cDelta.y != 0.0f )
	{
		Geometry sGeo;
		_GetGeometry( &sGeo );
		_SetScrollY( m->vScrollY + cDelta.y * 3.0 * sGeo.vLineHeight );
		return;
	}
	Control::WheelMoved( cDelta );
}

void TextField::Activated( bool bIsActive )
{
	if( bIsActive )
	{
		_RestartBlink();
		if( m->bSelectAllOnFocus )
		{
			m->cEngine.SelectAll();
			_Update();
		}
		else
		{
			// Not _Update(): it scrolls to the caret, and the focus comes
			// back here after a click on the scroll bar
			m->bDrawnValid = false;
			Invalidate();
			Flush();
		}
	}
	else
	{
		_StopBlink();
		m->cEngine.BreakUndoCoalescing();
		m->bDrawnValid = false;
		Invalidate();
		Flush();
		// The scroll bar takes the focus while it is clicked, then gives it
		// back: that is no commit
		Window* pcWindow = GetWindow();
		bool bToScrollBar = m->pcScrollBar != NULL && pcWindow != NULL &&
				    pcWindow->GetFocusChild() == m->pcScrollBar;
		if( m->bEdited && !bToScrollBar )
			Commit();
	}
	Control::Activated( bIsActive );
}

void TextField::WindowActivated( bool bIsActive )
{
	m->bWindowActive = bIsActive;
	if( !bIsActive )
		_StopBlink();
	else if( HasFocus() )
		_RestartBlink();
	Invalidate();
	Flush();
	Control::WindowActivated( bIsActive );
}

void TextField::HandleMessage( Message* pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_TF_UNDO: Undo(); break;
		case M_TF_REDO: Redo(); break;
		case M_TF_CUT: Cut(); break;
		case M_TF_COPY: Copy(); break;
		case M_TF_PASTE: Paste(); break;
		case M_TF_DELETE:
			if( !m->bReadOnly && m->cEngine.HasSelection() )
			{
				m->cEngine.DeleteBackward();
				m->cEngine.BreakUndoCoalescing();
				_Update();
			}
			break;
		case M_TF_SELECT_ALL: SelectAll(); break;
		case M_TF_SCROLLED:
			if( m->pcScrollBar != NULL )
				_SetScrollY( m->pcScrollBar->GetValue().AsFloat() );
			break;
		default:
			Control::HandleMessage( pcMessage );
			break;
	}
}

// ===========================================================================
// TextArea

/** Make a multi-line field with word wrap.
 * \param pcMessage Sent on commit (Ctrl+Enter, or losing the focus after an edit).
 *****************************************************************************/
TextArea::TextArea( const Rect& cFrame, const String& cName, const String& cText, Message* pcMessage,
		    uint32 nResizeMask, uint32 nFlags )
	: TextField( cFrame, cName, cText, pcMessage, nResizeMask, nFlags )
{
	SetMultiLine( true );
	SetPreferredWidthInChars( 40 );
	// SetMultiLine() made the text one paragraph per line: set it again so
	// newlines in cText aren't spaces
	SetText( cText );
}

TextArea::~TextArea()
{
}

// ===========================================================================
// SearchField

SearchField::SearchField( const Rect& cFrame, const String& cName, Message* pcMessage, uint32 nResizeMask, uint32 nFlags )
	: TextField( cFrame, cName, "", pcMessage, nResizeMask, nFlags )
{
	m_pcKeyTarget = NULL;
	SetIcon( SIDE_LEADING, ICON_SEARCH );
	SetClearButton( true );
	SetPlaceholder( "Search" );
}

SearchField::~SearchField()
{
}

void SearchField::SetKeyTarget( View* pcTarget )
{
	m_pcKeyTarget = pcTarget;
}

View* SearchField::GetKeyTarget() const
{
	return m_pcKeyTarget;
}

bool SearchField::PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( pzString[0] == '\0' || pzString[1] != '\0' )
		return false;
	switch( pzString[0] )
	{
		case VK_ESCAPE:
			if( !IsEmpty() )
			{
				Clear();
				return true;
			}
			return false;	// empty: cancel
		case VK_UP_ARROW:
		case VK_DOWN_ARROW:
		case VK_PAGE_UP:
		case VK_PAGE_DOWN:
		case VK_ENTER:
			if( m_pcKeyTarget != NULL )
			{
				if( pzString[0] == VK_ENTER )
					Commit();
				m_pcKeyTarget->KeyDown( pzString, pzRawString, nQualifiers );
				return true;
			}
			return false;
		default:
			return false;
	}
}

// ===========================================================================
// NumberField

static const float SPINNER_WIDTH = 14.0f;

NumberField::NumberField( const Rect& cFrame, const String& cName, double vValue, Message* pcMessage,
			  uint32 nResizeMask, uint32 nFlags )
	: TextField( cFrame, cName, "", pcMessage, nResizeMask, nFlags )
{
	m_vMin = -1e300;
	m_vMax = 1e300;
	m_vStep = 1.0;
	m_nDecimals = 0;
	m_vValue = vValue;
	SetAlignment( graphics::TEXTLAYOUT_ALIGN_RIGHT );
	SetPreferredWidthInChars( 8 );
	set_input_filter( [this]( const String& cIn ) -> String
	{
		std::string c;
		for( const char* p = cIn.c_str(); *p != '\0'; ++p )
		{
			if( ( *p >= '0' && *p <= '9' ) || *p == '-' || *p == '+' || ( m_nDecimals > 0 && ( *p == '.' || *p == ',' ) ) )
				c += ( *p == ',' ) ? '.' : *p;
		}
		return String( c );
	} );
	SetText( _Format( vValue ) );
}

NumberField::~NumberField()
{
}

String NumberField::_Format( double vValue ) const
{
	char zBuf[64];
	snprintf( zBuf, sizeof( zBuf ), "%.*f", m_nDecimals, vValue );
	return String( zBuf );
}

void NumberField::SetRange( double vMin, double vMax )
{
	m_vMin = vMin;
	m_vMax = vMax;
	_Normalize( false );
}

void NumberField::SetStep( double vStep )
{
	m_vStep = vStep;
}

void NumberField::SetDecimals( int nDecimals )
{
	m_nDecimals = nDecimals < 0 ? 0 : nDecimals;
	SetText( _Format( m_vValue ) );
}

void NumberField::SetNumber( double vValue, bool bNotify )
{
	vValue = std::max( m_vMin, std::min( m_vMax, vValue ) );
	bool bChanged = vValue != m_vValue;
	m_vValue = vValue;
	SetText( _Format( vValue ), bNotify );
	if( bNotify && bChanged )
		m_cValueHandlers( m_vValue );
}

double NumberField::GetNumber() const
{
	return m_vValue;
}

HandlerId NumberField::on_value_changed( ValueHandler fnHandler )
{
	return m_cValueHandlers.Add( std::move( fnHandler ) );
}

// Parse what was typed, clamp it and write it back
void NumberField::_Normalize( bool bNotify )
{
	String cText = GetText();
	double v = cText.empty() ? m_vValue : strtod( cText.c_str(), NULL );
	SetNumber( v, bNotify );
}

void NumberField::_Step( int nSteps )
{
	_Normalize( false );
	SetNumber( m_vValue + nSteps * m_vStep, true );
	SelectAll();
}

bool NumberField::PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( pzString[0] == '\0' || pzString[1] != '\0' )
		return false;
	switch( pzString[0] )
	{
		case VK_UP_ARROW: _Step( 1 ); return true;
		case VK_DOWN_ARROW: _Step( -1 ); return true;
		case VK_PAGE_UP: _Step( 10 ); return true;
		case VK_PAGE_DOWN: _Step( -10 ); return true;
		case VK_ENTER: _Normalize( true ); return false;	// then commit
		default: return false;
	}
}

void NumberField::WheelMoved( const Point& cDelta )
{
	if( !IsEnabled() || IsReadOnly() || cDelta.y == 0.0f )
	{
		TextField::WheelMoved( cDelta );
		return;
	}
	_Step( cDelta.y < 0.0f ? 1 : -1 );
}

void NumberField::Activated( bool bIsActive )
{
	if( !bIsActive )
		_Normalize( true );
	TextField::Activated( bIsActive );
}

float NumberField::GetExtraTrailingWidth() const
{
	return SPINNER_WIDTH;
}

void NumberField::DrawExtraTrailing( graphics::Graphics& cGraphics, const Rect& cRect, uint32 nState )
{
	ControlLook* pcLook = ControlLook::Get();
	float vMid = floor( ( cRect.top + cRect.bottom ) / 2.0f );
	uint32 n = nState & ( ControlLook::STATE_DISABLED | ControlLook::STATE_INACTIVE_WINDOW );
	pcLook->DrawSpinnerButton( cGraphics, this, Rect( cRect.left, cRect.top, cRect.right, vMid ), ControlLook::ARROW_UP, n );
	pcLook->DrawSpinnerButton( cGraphics, this, Rect( cRect.left, vMid + 1, cRect.right, cRect.bottom ), ControlLook::ARROW_DOWN, n );
}

bool NumberField::ExtraTrailingClicked( const Point& cPosition, const Rect& cRect )
{
	if( IsReadOnly() )
		return false;
	_Step( cPosition.y <= ( cRect.top + cRect.bottom ) / 2.0f ? 1 : -1 );
	return true;
}
