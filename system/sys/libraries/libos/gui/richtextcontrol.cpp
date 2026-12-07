/*  libos - RichTextControl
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

#include <gui/richtextcontrol.h>
#include <gui/menu.h>
#include <gui/window.h>
#include <util/clipboard.h>
#include <util/message.h>
#include <graphics/textmarkdown.h>

#include <pango/pango.h>

#include <algorithm>
#include <ctype.h>
#include <utility>
#include <string.h>
#include <string>
#include <vector>

using namespace os;
using graphics::TextEngine;
using graphics::TextPos;
using graphics::TextRange;
using graphics::TextStyle;
using graphics::ParagraphStyle;

static const HandlerId FIRST_RICH_HANDLER = 0x58000000;

enum
{
	M_RT_BOLD = 0x52540001,
	M_RT_ITALIC,
	M_RT_UNDERLINE,
	M_RT_STRIKE,
	M_RT_CODE,
	M_RT_CLEAR,
	M_RT_BODY,
	M_RT_HEADING1,
	M_RT_HEADING2,
	M_RT_HEADING3,
	M_RT_BULLETS,
	M_RT_NUMBERS,
	M_RT_QUOTE
};

static const char* const MARKDOWN_MIME = "text/markdown";

class RichTextControl::Private
{
public:
	CallbackList<> cStyleChanged;
	HandlerId nNextId;
	bool bShortcuts;
	TextStyle sLastStyle;
	ParagraphStyle sLastPara;

	Private() : nNextId( FIRST_RICH_HANDLER ), bShortcuts( true ) {}
};

// --- Style changes, as plain functions for TextEngine::ChangeStyle() -------------

namespace
{
	struct FlagChange
	{
		uint32 nFlag;
		bool bOn;
	};

	TextStyle change_flag( const TextStyle& c, const void* pData )
	{
		const FlagChange* p = ( const FlagChange* )pData;
		TextStyle s = c;
		if( p->bOn )
		{
			s.nFlags |= p->nFlag;
			// Superscript and subscript exclude each other
			if( p->nFlag == TextStyle::SUPERSCRIPT )
				s.nFlags &= ~TextStyle::SUBSCRIPT;
			else if( p->nFlag == TextStyle::SUBSCRIPT )
				s.nFlags &= ~TextStyle::SUPERSCRIPT;
		}
		else
			s.nFlags &= ~p->nFlag;
		return s;
	}

	struct ColourChange
	{
		bool bBackground;
		bool bSet;
		graphics::TextColour sColour;
	};

	TextStyle change_colour( const TextStyle& c, const void* pData )
	{
		const ColourChange* p = ( const ColourChange* )pData;
		TextStyle s = c;
		if( p->bBackground )
		{
			s.bBackground = p->bSet;
			s.sBackground = p->bSet ? p->sColour : graphics::TextColour();
		}
		else
		{
			s.bForeground = p->bSet;
			s.sForeground = p->bSet ? p->sColour : graphics::TextColour();
		}
		return s;
	}

	TextStyle change_scale( const TextStyle& c, const void* pData )
	{
		TextStyle s = c;
		s.vScale = *( const double* )pData;
		return s;
	}

	TextStyle change_link( const TextStyle& c, const void* pData )
	{
		TextStyle s = c;
		s.cLink = *( const std::string* )pData;
		return s;
	}

	TextStyle clear_style( const TextStyle&, const void* )
	{
		return TextStyle();
	}

	ParagraphStyle para_heading( const ParagraphStyle& c, const void* pData )
	{
		ParagraphStyle s = c;
		s.nHeading = *( const int* )pData;
		if( s.nHeading != 0 )
			s.nList = ParagraphStyle::LIST_NONE;
		return s;
	}

	ParagraphStyle para_list( const ParagraphStyle& c, const void* pData )
	{
		ParagraphStyle s = c;
		s.nList = *( const int* )pData;
		if( s.nList != ParagraphStyle::LIST_NONE )
			s.nHeading = 0;
		else
			s.nIndent = 0;
		return s;
	}

	ParagraphStyle para_quote( const ParagraphStyle& c, const void* pData )
	{
		ParagraphStyle s = c;
		s.bQuote = *( const bool* )pData;
		return s;
	}

	ParagraphStyle para_indent( const ParagraphStyle& c, const void* pData )
	{
		ParagraphStyle s = c;
		s.nIndent = std::max( 0, std::min( 8, s.nIndent + *( const int* )pData ) );
		return s;
	}

	struct Alignment
	{
		int nAlign;
		bool bJustify;
	};

	ParagraphStyle para_align( const ParagraphStyle& c, const void* pData )
	{
		const Alignment* p = ( const Alignment* )pData;
		ParagraphStyle s = c;
		s.nAlignment = p->nAlign;
		s.bJustify = p->bJustify;
		return s;
	}

	graphics::TextColour to_text_colour( const graphics::Colour& c )
	{
		return graphics::TextColour( c.m_nRed, c.m_nGreen, c.m_nBlue, c.m_nAlpha );
	}
}

// ===========================================================================

/** Make an empty rich text editor.
 * \param pcMessage Sent on commit (Ctrl+Enter, or losing the focus after an edit).
 *****************************************************************************/
RichTextControl::RichTextControl( const Rect& cFrame, const String& cName, Message* pcMessage, uint32 nResizeMask, uint32 nFlags )
	: TextArea( cFrame, cName, "", pcMessage, nResizeMask, nFlags )
{
	m = new Private();
	on_selection_changed( [this]() { _CheckStyle(); } );
}

RichTextControl::~RichTextControl()
{
	delete m;
}

// --- Markdown ------------------------------------------------------------------------

void RichTextControl::SetMarkdown( const String& cMarkdown, bool bNotify )
{
	TextEngine& e = GetEngine();
	std::string cText;
	std::vector<int> cStyles;
	std::vector<ParagraphStyle> cParas;
	ParagraphStyle sFirst;
	graphics::MarkdownToRich( cMarkdown.c_str(), e, &cText, &cStyles, &cParas, &sFirst );
	SetText( "" );
	e.SetParagraphStyle( 0, 0, sFirst );
	e.InsertRich( cText, cStyles, cParas );
	e.ClearUndo();
	e.SetCaret( TextPos( 0, 0 ) );
	SetScrollOffset( 0 );
	EngineChanged( bNotify );
	_CheckStyle();
}

String RichTextControl::GetMarkdown() const
{
	TextEngine& e = GetEngine();
	return String( graphics::TextToMarkdown( e, TextRange( TextPos( 0, 0 ), e.EndPos() ) ) );
}

String RichTextControl::GetSelectedMarkdown() const
{
	TextEngine& e = GetEngine();
	return String( graphics::TextToMarkdown( e, e.GetSelection() ) );
}

void RichTextControl::SetMarkdownShortcuts( bool bEnable )
{
	m->bShortcuts = bEnable;
}

// --- Character formatting ---------------------------------------------------------

void RichTextControl::_ChangeStyle( TextEngine::StyleChange fnChange, const void* pData )
{
	if( IsReadOnly() )
		return;
	TextEngine& e = GetEngine();
	if( e.HasSelection() )
	{
		e.ChangeStyle( e.GetSelection(), fnChange, pData );
		EngineChanged();
	}
	else
	{
		// No selection: what typing will use next
		e.SetTypingStyle( e.InternStyle( fnChange( e.GetStyle( e.GetInsertStyle() ), pData ) ) );
		Invalidate();
	}
	_CheckStyle();
}

void RichTextControl::ToggleStyle( uint32 nFlag )
{
	TextEngine& e = GetEngine();
	FlagChange s;
	s.nFlag = nFlag;
	s.bOn = true;
	if( e.HasSelection() )
	{
		// Off only if every selected character has it
		std::string cText;
		std::vector<int> cStyles;
		std::vector<ParagraphStyle> cParas;
		e.GetRich( e.GetSelection(), &cText, &cStyles, &cParas );
		bool bAll = true;
		for( size_t i = 0; i < cText.size() && bAll; ++i )
			if( cText[i] != '\n' && !e.GetStyle( cStyles[i] ).Has( nFlag ) )
				bAll = false;
		s.bOn = !bAll;
	}
	else
		s.bOn = !e.GetStyle( e.GetInsertStyle() ).Has( nFlag );
	_ChangeStyle( change_flag, &s );
}

void RichTextControl::ToggleBold() { ToggleStyle( TextStyle::BOLD ); }
void RichTextControl::ToggleItalic() { ToggleStyle( TextStyle::ITALIC ); }
void RichTextControl::ToggleUnderline() { ToggleStyle( TextStyle::UNDERLINE ); }
void RichTextControl::ToggleStrikethrough() { ToggleStyle( TextStyle::STRIKETHROUGH ); }
void RichTextControl::ToggleCode() { ToggleStyle( TextStyle::MONOSPACE ); }

void RichTextControl::SetTextColour( const graphics::Colour& cColour )
{
	ColourChange s;
	s.bBackground = false;
	s.bSet = true;
	s.sColour = to_text_colour( cColour );
	_ChangeStyle( change_colour, &s );
}

void RichTextControl::ClearTextColour()
{
	ColourChange s;
	s.bBackground = false;
	s.bSet = false;
	_ChangeStyle( change_colour, &s );
}

void RichTextControl::SetHighlight( const graphics::Colour& cColour )
{
	ColourChange s;
	s.bBackground = true;
	s.bSet = true;
	s.sColour = to_text_colour( cColour );
	_ChangeStyle( change_colour, &s );
}

void RichTextControl::ClearHighlight()
{
	ColourChange s;
	s.bBackground = true;
	s.bSet = false;
	_ChangeStyle( change_colour, &s );
}

void RichTextControl::SetFontScale( double vScale )
{
	_ChangeStyle( change_scale, &vScale );
}

void RichTextControl::SetLink( const String& cURL )
{
	std::string c = cURL.c_str();
	_ChangeStyle( change_link, &c );
}

void RichTextControl::ClearFormatting()
{
	_ChangeStyle( clear_style, NULL );
}

TextStyle RichTextControl::GetCurrentStyle() const
{
	TextEngine& e = GetEngine();
	if( !e.HasSelection() )
		return e.GetStyle( e.GetInsertStyle() );
	// The first selected character's
	TextPos s = e.GetSelection().cStart;
	TextPos n = e.NextCursorPos( s );
	return e.GetStyle( n.nParagraph == s.nParagraph ? e.GetStyleAt( n ) : e.GetStyleAt( s ) );
}

// --- Paragraph formatting -----------------------------------------------------------

void RichTextControl::_ChangeParagraphs( TextEngine::ParagraphStyleChange fnChange, const void* pData )
{
	if( IsReadOnly() )
		return;
	TextEngine& e = GetEngine();
	TextRange r = e.GetSelection();
	e.ChangeParagraphStyle( r.cStart.nParagraph, r.cEnd.nParagraph, fnChange, pData );
	EngineChanged();
	_CheckStyle();
}

void RichTextControl::SetHeading( int nLevel )
{
	nLevel = std::max( 0, std::min( 6, nLevel ) );
	_ChangeParagraphs( para_heading, &nLevel );
}

void RichTextControl::SetList( int nList )
{
	_ChangeParagraphs( para_list, &nList );
}

void RichTextControl::ToggleList( int nList )
{
	SetList( GetCurrentParagraphStyle().nList == nList ? ( int )ParagraphStyle::LIST_NONE : nList );
}

void RichTextControl::SetQuote( bool bQuote )
{
	_ChangeParagraphs( para_quote, &bQuote );
}

void RichTextControl::Indent()
{
	int n = 1;
	_ChangeParagraphs( para_indent, &n );
}

void RichTextControl::Outdent()
{
	int n = -1;
	_ChangeParagraphs( para_indent, &n );
}

void RichTextControl::SetParagraphAlignment( int nPangoAlignment, bool bJustify )
{
	Alignment s;
	s.nAlign = nPangoAlignment;
	s.bJustify = bJustify;
	_ChangeParagraphs( para_align, &s );
}

ParagraphStyle RichTextControl::GetCurrentParagraphStyle() const
{
	TextEngine& e = GetEngine();
	return e.GetParagraphStyle( e.GetCaret().nParagraph );
}

// --- Events -------------------------------------------------------------------------

HandlerId RichTextControl::on_style_changed( VoidHandler fnHandler )
{
	return m->cStyleChanged.Add( std::move( fnHandler ), m->nNextId++ );
}

bool RichTextControl::remove_handler( HandlerId nId )
{
	if( m->cStyleChanged.Remove( nId ) )
		return true;
	return TextArea::remove_handler( nId );
}

void RichTextControl::_CheckStyle()
{
	TextStyle s = GetCurrentStyle();
	ParagraphStyle p = GetCurrentParagraphStyle();
	if( s == m->sLastStyle && p == m->sLastPara )
		return;
	m->sLastStyle = s;
	m->sLastPara = p;
	m->cStyleChanged();
}

void RichTextControl::TextChanged()
{
	TextArea::TextChanged();
	_CheckStyle();
}

// --- Clipboard ----------------------------------------------------------------------

void RichTextControl::Copy()
{
	TextEngine& e = GetEngine();
	if( IsPasswordMode() || !e.HasSelection() )
		return;
	Clipboard cClipboard;
	cClipboard.Lock();
	cClipboard.Clear();
	// GetData() once: after the first call it fetches the old contents again
	Message* pcData = cClipboard.GetData();
	pcData->AddString( "text/plain", String( e.GetSelectedText() ) );
	pcData->AddString( MARKDOWN_MIME, GetSelectedMarkdown() );
	cClipboard.Commit();
	cClipboard.Unlock();
}

void RichTextControl::Cut()
{
	TextEngine& e = GetEngine();
	if( IsReadOnly() || !e.HasSelection() )
		return;
	Copy();
	e.DeleteBackward();
	e.BreakUndoCoalescing();
	EngineChanged();
}

void RichTextControl::_InsertMarkdown( const String& cMarkdown )
{
	TextEngine& e = GetEngine();
	std::string cText;
	std::vector<int> cStyles;
	std::vector<ParagraphStyle> cParas;
	ParagraphStyle sFirst;
	graphics::MarkdownToRich( cMarkdown.c_str(), e, &cText, &cStyles, &cParas, &sFirst );
	// The first paragraph's style only when the text starts a paragraph:
	// the caret's paragraph is empty, or all of it is selected
	TextRange r = e.GetSelection();
	int nFirst = r.cStart.nParagraph;
	bool bWhole = r.cStart.nOffset == 0 && ( e.GetParagraph( nFirst ).empty() || r.cEnd.nParagraph > nFirst ||
						 r.cEnd.nOffset == ( int )e.GetParagraph( nFirst ).size() );
	e.BreakUndoCoalescing();
	e.InsertRich( cText, cStyles, cParas );
	if( bWhole && sFirst != ParagraphStyle() )
		e.SetParagraphStyle( nFirst, nFirst, sFirst );
	e.BreakUndoCoalescing();
	EngineChanged();
}

void RichTextControl::Paste()
{
	if( IsReadOnly() )
		return;
	Clipboard cClipboard;
	String cMarkdown;
	cClipboard.Lock();
	Message* pcData = cClipboard.GetData();
	bool bFound = ( pcData != NULL && pcData->FindString( MARKDOWN_MIME, &cMarkdown ) == 0 );
	cClipboard.Unlock();
	if( bFound )
		_InsertMarkdown( cMarkdown );
	else
		TextArea::Paste();
}

// --- Menu ---------------------------------------------------------------------------

void RichTextControl::BuildContextMenu( Menu* pcMenu )
{
	TextArea::BuildContextMenu( pcMenu );
	bool bEditable = IsEnabled() && !IsReadOnly();
	struct
	{
		const char* pzLabel;
		int nCode;
	} asItems[] =
	{
		{ NULL, 0 },
		{ "Bold", M_RT_BOLD },
		{ "Italic", M_RT_ITALIC },
		{ "Underline", M_RT_UNDERLINE },
		{ "Strikethrough", M_RT_STRIKE },
		{ "Code", M_RT_CODE },
		{ "Clear Formatting", M_RT_CLEAR },
		{ NULL, 0 },
		{ "Body Text", M_RT_BODY },
		{ "Heading 1", M_RT_HEADING1 },
		{ "Heading 2", M_RT_HEADING2 },
		{ "Heading 3", M_RT_HEADING3 },
		{ "Bulleted List", M_RT_BULLETS },
		{ "Numbered List", M_RT_NUMBERS },
		{ "Quote", M_RT_QUOTE }
	};
	for( size_t i = 0; i < sizeof( asItems ) / sizeof( asItems[0] ); ++i )
	{
		if( asItems[i].pzLabel == NULL )
		{
			pcMenu->AddItem( new MenuSeparator() );
			continue;
		}
		MenuItem* pcItem = new MenuItem( asItems[i].pzLabel, new Message( asItems[i].nCode ) );
		pcItem->SetEnable( bEditable );
		pcMenu->AddItem( pcItem );
	}
}

void RichTextControl::HandleMessage( Message* pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_RT_BOLD: ToggleBold(); break;
		case M_RT_ITALIC: ToggleItalic(); break;
		case M_RT_UNDERLINE: ToggleUnderline(); break;
		case M_RT_STRIKE: ToggleStrikethrough(); break;
		case M_RT_CODE: ToggleCode(); break;
		case M_RT_CLEAR: ClearFormatting(); break;
		case M_RT_BODY: SetHeading( 0 ); SetList( ParagraphStyle::LIST_NONE ); SetQuote( false ); break;
		case M_RT_HEADING1: SetHeading( 1 ); break;
		case M_RT_HEADING2: SetHeading( 2 ); break;
		case M_RT_HEADING3: SetHeading( 3 ); break;
		case M_RT_BULLETS: ToggleList( ParagraphStyle::LIST_BULLET ); break;
		case M_RT_NUMBERS: ToggleList( ParagraphStyle::LIST_NUMBER ); break;
		case M_RT_QUOTE: SetQuote( !GetCurrentParagraphStyle().bQuote ); break;
		default:
			TextArea::HandleMessage( pcMessage );
			break;
	}
}

// --- Keys ---------------------------------------------------------------------------

// "# ", "- ", "1. ", "> " typed at a paragraph's start: its block style
bool RichTextControl::_BlockShortcut()
{
	TextEngine& e = GetEngine();
	if( !m->bShortcuts || e.HasSelection() )
		return false;
	TextPos c = e.GetCaret();
	std::string cBefore = e.GetParagraph( c.nParagraph ).substr( 0, c.nOffset );
	ParagraphStyle s = e.GetParagraphStyle( c.nParagraph );
	ParagraphStyle n = s;
	size_t nHashes = 0;
	while( nHashes < cBefore.size() && cBefore[nHashes] == '#' )
		nHashes++;
	if( nHashes >= 1 && nHashes <= 6 && nHashes == cBefore.size() )
	{
		n.nHeading = nHashes;
		n.nList = ParagraphStyle::LIST_NONE;
	}
	else if( cBefore == "-" || cBefore == "*" || cBefore == "+" )
	{
		n.nList = ParagraphStyle::LIST_BULLET;
		n.nHeading = 0;
	}
	else if( cBefore == "1." || cBefore == "1)" )
	{
		n.nList = ParagraphStyle::LIST_NUMBER;
		n.nHeading = 0;
	}
	else if( cBefore == ">" )
		n.bQuote = true;
	else
		return false;
	e.BreakUndoCoalescing();
	e.Delete( TextRange( TextPos( c.nParagraph, 0 ), c ) );
	e.SetParagraphStyle( c.nParagraph, c.nParagraph, n );
	EngineChanged();
	_CheckStyle();
	return true;
}

bool RichTextControl::PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() )
		return false;
	TextEngine& e = GetEngine();
	bool bCtrl = ( nQualifiers & QUAL_CTRL ) != 0;
	bool bShift = ( nQualifiers & QUAL_SHIFT ) != 0;
	bool bEditable = !IsReadOnly();

	if( bCtrl && bEditable && pzRawString != NULL && pzRawString[0] != '\0' && pzRawString[1] == '\0' )
	{
		char ch = tolower( ( unsigned char )pzRawString[0] );
		switch( ch )
		{
			case 'b': ToggleBold(); return true;
			case 'i': ToggleItalic(); return true;
			case 'u': ToggleUnderline(); return true;
			case 'e': ToggleCode(); return true;
			case 's': if( bShift ) { ToggleStrikethrough(); return true; } break;
			case '7': if( bShift ) { ToggleList( ParagraphStyle::LIST_NUMBER ); return true; } break;
			case '8': if( bShift ) { ToggleList( ParagraphStyle::LIST_BULLET ); return true; } break;
			default:
				if( ch >= '0' && ch <= '6' && !bShift )
				{
					SetHeading( ch - '0' );
					return true;
				}
				break;
		}
	}
	if( pzString[0] == '\0' || pzString[1] != '\0' || !bEditable )
		return false;

	ParagraphStyle ps = e.GetParagraphStyle( e.GetCaret().nParagraph );
	bool bAtStart = !e.HasSelection() && e.GetCaret().nOffset == 0;
	switch( pzString[0] )
	{
		case VK_TAB:
			if( !bCtrl && ps.nList != ParagraphStyle::LIST_NONE )
			{
				if( bShift )
					Outdent();
				else
					Indent();
				return true;
			}
			return false;
		case VK_ENTER:
			// Enter in an empty list item or quote ends it
			if( !bCtrl && !e.HasSelection() && e.GetParagraph( e.GetCaret().nParagraph ).empty() &&
			    ( ps.nList != ParagraphStyle::LIST_NONE || ps.bQuote ) )
			{
				ParagraphStyle n;
				e.SetParagraphStyle( e.GetCaret().nParagraph, e.GetCaret().nParagraph, n );
				EngineChanged();
				_CheckStyle();
				return true;
			}
			return false;
		case VK_BACKSPACE:
			// At a list item's, quote's or heading's start: back to body text first
			if( bAtStart && !bCtrl && ( ps.nList != ParagraphStyle::LIST_NONE || ps.bQuote || ps.nHeading != 0 || ps.nIndent != 0 ) )
			{
				ParagraphStyle n = ps;
				if( n.nList != ParagraphStyle::LIST_NONE )
					n.nList = ParagraphStyle::LIST_NONE;
				else if( n.bQuote )
					n.bQuote = false;
				else if( n.nHeading != 0 )
					n.nHeading = 0;
				n.nIndent = 0;
				e.SetParagraphStyle( e.GetCaret().nParagraph, e.GetCaret().nParagraph, n );
				EngineChanged();
				_CheckStyle();
				return true;
			}
			return false;
		case ' ':
			return !bCtrl && _BlockShortcut();
		default:
			return false;
	}
}
