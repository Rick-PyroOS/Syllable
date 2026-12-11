/*  libos - CodeEditor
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

#include <gui/codeeditor.h>
#include <graphics/textengine.h>
#include <graphics/texthighlight.h>

#include <pango/pango.h>

#include <algorithm>
#include <ctype.h>
#include <string.h>

using namespace os;
using graphics::TextEngine;
using graphics::TextHighlighter;
using graphics::TextPos;
using graphics::TextRange;

namespace
{
	// The leading spaces and tabs of a line
	std::string leading_blanks( const std::string& c )
	{
		size_t n = c.find_first_not_of( " \t" );
		return c.substr( 0, n == std::string::npos ? c.size() : n );
	}

	char last_non_blank( const std::string& c )
	{
		size_t n = c.find_last_not_of( " \t" );
		return n == std::string::npos ? '\0' : c[n];
	}
}

/** A code editor: monospace, line numbers, no wrap, Tab inserts.
 * \param cText The text it starts with.
 * \param pcMessage Sent on commit (Ctrl+Enter, or losing the focus after an edit).
 *****************************************************************************/
CodeEditor::CodeEditor( const Rect& cFrame, const String& cName, const String& cText, Message* pcMessage,
			uint32 nResizeMask, uint32 nFlags )
	: TextField( cFrame, cName, "", pcMessage, nResizeMask, nFlags )
{
	m_nTabWidth = 4;
	m_bInsertSpaces = false;
	m_bAutoIndent = true;
	SetMultiLine( true );
	SetWordWrap( false );
	SetTabInserts( true );
	SetLineNumbers( true );
	SetFontDescription( "Monospace 10" );
	SetPreferredWidthInChars( 80 );
	SetPreferredHeightInLines( 20 );
	GetEngine().SetTabWidth( m_nTabWidth );
	GetEngine().SetLigatures( false );	// "->" stays two characters
	SetText( cText );
}

CodeEditor::~CodeEditor()
{
}

// --- Language --------------------------------------------------------------

bool CodeEditor::SetLanguage( const String& cLanguage )
{
	bool bKnown = GetEngine().SetHighlightLanguage( cLanguage.c_str() );
	EngineChanged( false );
	return bKnown;
}

String CodeEditor::GetLanguage() const
{
	return String( GetEngine().GetHighlightLanguage() );
}

bool CodeEditor::SetLanguageFromFileName( const String& cFileName )
{
	std::string c = cFileName.c_str();
	size_t nSlash = c.find_last_of( '/' );
	if( nSlash != std::string::npos )
		c.erase( 0, nSlash + 1 );
	// "Makefile", "makefile", "GNUmakefile"; else the extension
	std::string cLower = c;
	std::transform( cLower.begin(), cLower.end(), cLower.begin(), ::tolower );
	if( cLower.size() >= 8 && cLower.compare( cLower.size() - 8, 8, "makefile" ) == 0 )
		return SetLanguage( "make" );
	size_t nDot = c.find_last_of( '.' );
	if( nDot == std::string::npos || nDot + 1 >= c.size() )
	{
		SetLanguage( "" );
		return false;
	}
	return SetLanguage( c.substr( nDot + 1 ) );
}

void CodeEditor::SetHighlightTheme( const graphics::TextHighlightTheme* psTheme )
{
	GetEngine().SetHighlightTheme( psTheme );
	EngineChanged( false );
}

// --- Indenting ---------------------------------------------------------------

void CodeEditor::SetTabWidth( int nColumns )
{
	m_nTabWidth = std::max( 1, nColumns );
	GetEngine().SetTabWidth( m_nTabWidth );
	EngineChanged( false );
}

int CodeEditor::GetTabWidth() const
{
	return m_nTabWidth;
}

void CodeEditor::SetInsertSpaces( bool bSpaces )
{
	m_bInsertSpaces = bSpaces;
}

bool CodeEditor::GetInsertSpaces() const
{
	return m_bInsertSpaces;
}

void CodeEditor::SetAutoIndent( bool bAuto )
{
	m_bAutoIndent = bAuto;
}

bool CodeEditor::GetAutoIndent() const
{
	return m_bAutoIndent;
}

String CodeEditor::_IndentUnit() const
{
	return m_bInsertSpaces ? String( std::string( m_nTabWidth, ' ' ) ) : String( "\t" );
}

// The selected lines; a selection that ends at a line's start leaves that line out
void CodeEditor::_LineRange( int* pnFirst, int* pnLast ) const
{
	TextRange r = GetEngine().GetSelection();
	*pnFirst = r.cStart.nParagraph;
	*pnLast = r.cEnd.nParagraph;
	if( *pnLast > *pnFirst && r.cEnd.nOffset == 0 )
		( *pnLast )--;
}

// Replaces lines nFirst to nLast as one undo step.  cShift: how many bytes
// each line's start moved (added at its start, < 0 removed), so the
// selection stays on the same text.
void CodeEditor::_ReplaceLines( int nFirst, int nLast, const std::vector<std::string>& cLines, const std::vector<int>& cShift )
{
	TextEngine& e = GetEngine();
	TextPos cAnchor = e.GetAnchor(), cCaret = e.GetCaret();
	std::string cText;
	for( size_t i = 0; i < cLines.size(); ++i )
	{
		if( i > 0 )
			cText += '\n';
		cText += cLines[i];
	}
	e.BreakUndoCoalescing();
	e.Select( TextRange( TextPos( nFirst, 0 ), TextPos( nLast, e.GetParagraph( nLast ).size() ) ) );
	e.InsertText( cText );
	e.BreakUndoCoalescing();

	TextPos* apc[2] = { &cAnchor, &cCaret };
	for( int k = 0; k < 2; ++k )
	{
		TextPos& p = *apc[k];
		if( p.nParagraph < nFirst || p.nParagraph > nLast )
			continue;
		int nShift = cShift[p.nParagraph - nFirst];
		// A line's start stays its start (the selection keeps whole
		// lines); a position in a removed part goes to the line's start
		if( nShift > 0 && p.nOffset == 0 )
			continue;
		p.nOffset = std::max( 0, p.nOffset + nShift );
		p.nOffset = std::min( p.nOffset, ( int )cLines[p.nParagraph - nFirst].size() );
	}
	e.Select( TextRange( cAnchor, cCaret ) );
	EngineChanged();
}

void CodeEditor::IndentLines()
{
	if( IsReadOnly() )
		return;
	TextEngine& e = GetEngine();
	int nFirst, nLast;
	_LineRange( &nFirst, &nLast );
	std::string cUnit = _IndentUnit().c_str();
	std::vector<std::string> cLines;
	std::vector<int> cShift;
	for( int i = nFirst; i <= nLast; ++i )
	{
		const std::string& c = e.GetParagraph( i );
		// Blank lines in a block stay blank
		bool bBlank = c.find_first_not_of( " \t" ) == std::string::npos && nLast > nFirst;
		cLines.push_back( bBlank ? c : cUnit + c );
		cShift.push_back( bBlank ? 0 : cUnit.size() );
	}
	_ReplaceLines( nFirst, nLast, cLines, cShift );
}

void CodeEditor::OutdentLines()
{
	if( IsReadOnly() )
		return;
	TextEngine& e = GetEngine();
	int nFirst, nLast;
	_LineRange( &nFirst, &nLast );
	std::vector<std::string> cLines;
	std::vector<int> cShift;
	bool bChanged = false;
	for( int i = nFirst; i <= nLast; ++i )
	{
		std::string c = e.GetParagraph( i );
		// One tab, or up to a tab width of spaces
		size_t n = 0;
		if( !c.empty() && c[0] == '\t' )
			n = 1;
		else
			while( n < c.size() && n < ( size_t )m_nTabWidth && c[n] == ' ' )
				n++;
		if( n > 0 )
			bChanged = true;
		cLines.push_back( c.substr( n ) );
		cShift.push_back( -( int )n );
	}
	if( bChanged )
		_ReplaceLines( nFirst, nLast, cLines, cShift );
}

bool CodeEditor::ToggleComment()
{
	TextEngine& e = GetEngine();
	const TextHighlighter* h = TextHighlighter::Find( e.GetHighlightLanguage() );
	const char* pzComment = h != NULL ? h->GetLineComment() : NULL;
	if( pzComment == NULL || IsReadOnly() )
		return false;
	std::string cMark = pzComment;
	int nFirst, nLast;
	_LineRange( &nFirst, &nLast );

	// Out if every non-blank line is commented already; the marker goes
	// at the block's least indent, so the block's shape stays
	bool bAll = true;
	size_t nIndent = std::string::npos;
	for( int i = nFirst; i <= nLast; ++i )
	{
		const std::string& c = e.GetParagraph( i );
		size_t n = c.find_first_not_of( " \t" );
		if( n == std::string::npos )
			continue;
		nIndent = std::min( nIndent, n );
		if( c.compare( n, cMark.size(), cMark ) != 0 )
			bAll = false;
	}
	if( nIndent == std::string::npos )
		return true;	// only blank lines
	std::vector<std::string> cLines;
	std::vector<int> cShift;
	for( int i = nFirst; i <= nLast; ++i )
	{
		std::string c = e.GetParagraph( i );
		size_t n = c.find_first_not_of( " \t" );
		int nShift = 0;
		if( n != std::string::npos )
		{
			if( bAll )
			{
				size_t nLen = cMark.size() + ( n + cMark.size() < c.size() && c[n + cMark.size()] == ' ' ? 1 : 0 );
				c.erase( n, nLen );
				nShift = -( int )nLen;
			}
			else
			{
				c.insert( nIndent, cMark + " " );
				nShift = cMark.size() + 1;
			}
		}
		cLines.push_back( c );
		cShift.push_back( nShift );
	}
	_ReplaceLines( nFirst, nLast, cLines, cShift );
	return true;
}

// --- Caret ---------------------------------------------------------------------

int CodeEditor::GetCurrentLine() const
{
	return GetEngine().GetCaret().nParagraph + 1;
}

int CodeEditor::GetCurrentColumn() const
{
	// Screen columns: a tab goes to the next tab stop
	TextPos p = GetEngine().GetCaret();
	const std::string& c = GetEngine().GetParagraph( p.nParagraph );
	int nColumn = 0;
	for( const char* pz = c.c_str(); pz < c.c_str() + p.nOffset; pz = g_utf8_next_char( pz ) )
		nColumn = *pz == '\t' ? ( nColumn / m_nTabWidth + 1 ) * m_nTabWidth : nColumn + 1;
	return nColumn + 1;
}

void CodeEditor::GoToLine( int nLine )
{
	TextEngine& e = GetEngine();
	int n = std::max( 0, std::min( nLine - 1, e.GetParagraphCount() - 1 ) );
	e.SetCaret( TextPos( n, 0 ) );
	EngineChanged();
	ScrollToCaret();
}

// --- Keys ------------------------------------------------------------------------

// Enter: the line's indent, a level more after an opener, and "{|}" opened
// into three lines
bool CodeEditor::_Enter()
{
	TextEngine& e = GetEngine();
	TextPos p = e.GetSelection().cStart;
	const std::string& cLine = e.GetParagraph( p.nParagraph );
	std::string cBefore = cLine.substr( 0, p.nOffset );
	std::string cIndent = leading_blanks( cBefore );
	if( cIndent.size() > cBefore.size() )
		cIndent = cBefore;
	char chOpen = last_non_blank( cBefore );
	bool bPython = e.GetHighlightLanguage() == "python";
	bool bOpens = chOpen == '{' || chOpen == '(' || chOpen == '[' || ( bPython && chOpen == ':' );
	std::string cUnit = _IndentUnit().c_str();

	TextPos q = e.GetSelection().cEnd;
	const std::string& cEndLine = e.GetParagraph( q.nParagraph );
	size_t nNext = cEndLine.find_first_not_of( " \t", q.nOffset );
	char chClose = nNext == std::string::npos ? '\0' : cEndLine[nNext];
	bool bCloses = ( chOpen == '{' && chClose == '}' ) || ( chOpen == '(' && chClose == ')' ) || ( chOpen == '[' && chClose == ']' );

	e.BreakUndoCoalescing();
	if( bCloses )
	{
		// The closer goes to its own line at the opener's indent
		Insert( String( "\n" + cIndent + cUnit + "\n" + cIndent ) );
		TextPos c = e.GetCaret();
		e.SetCaret( TextPos( c.nParagraph - 1, cIndent.size() + cUnit.size() ) );
		EngineChanged();
		return true;
	}
	Insert( String( "\n" + cIndent + ( bOpens ? cUnit : std::string() ) ) );
	return true;
}

// Home: the first non-blank character, or the line's start if already there
bool CodeEditor::_Home( bool bExtend )
{
	TextEngine& e = GetEngine();
	TextPos p = e.GetCaret();
	const std::string& c = e.GetParagraph( p.nParagraph );
	int nFirst = leading_blanks( c ).size();
	e.SetCaret( TextPos( p.nParagraph, p.nOffset == nFirst ? 0 : nFirst ), bExtend );
	EngineChanged();
	return true;
}

bool CodeEditor::PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() )
		return false;
	TextEngine& e = GetEngine();
	bool bCtrl = ( nQualifiers & QUAL_CTRL ) != 0;
	bool bShift = ( nQualifiers & QUAL_SHIFT ) != 0;
	bool bEditable = !IsReadOnly();

	if( bCtrl && pzRawString != NULL && pzRawString[0] == '/' && pzRawString[1] == '\0' )
		return ToggleComment() || true;
	if( pzString[0] == '\0' || pzString[1] != '\0' )
		return false;

	switch( pzString[0] )
	{
		case VK_HOME:
			if( bCtrl )
				return false;
			return _Home( bShift );
		case VK_TAB:
			if( bCtrl || !bEditable )
				return false;
			if( bShift )
			{
				OutdentLines();
				return true;
			}
			if( e.GetSelection().cStart.nParagraph != e.GetSelection().cEnd.nParagraph )
			{
				IndentLines();
				return true;
			}
			if( m_bInsertSpaces )
			{
				// To the next tab stop
				TextPos p = e.GetSelection().cStart;
				int nColumn = 0;
				const std::string& c = e.GetParagraph( p.nParagraph );
				for( int i = 0; i < p.nOffset; ++i )
					nColumn = c[i] == '\t' ? ( nColumn / m_nTabWidth + 1 ) * m_nTabWidth : nColumn + 1;
				Insert( String( std::string( m_nTabWidth - nColumn % m_nTabWidth, ' ' ) ) );
				return true;
			}
			return false;	// TextField inserts the tab
		case VK_ENTER:
			if( bCtrl || !bEditable || !m_bAutoIndent )
				return false;
			return _Enter();
		case '}':
		case ')':
		case ']':
		{
			// First on a blank line: a level back, then typed
			if( !bEditable || !m_bAutoIndent || e.HasSelection() )
				return false;
			TextPos p = e.GetCaret();
			const std::string& c = e.GetParagraph( p.nParagraph );
			if( p.nOffset == 0 || c.find_first_not_of( " \t" ) != std::string::npos )
				return false;
			OutdentLines();
			Insert( String( std::string( 1, pzString[0] ) ) );
			return true;
		}
		default:
			return false;
	}
}
