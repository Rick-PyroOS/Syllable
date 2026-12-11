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

#ifndef __F_GUI_CODEEDITOR_H__
#define __F_GUI_CODEEDITOR_H__

#include <gui/textfield.h>

#include <string>
#include <vector>

namespace graphics
{
struct TextHighlightTheme;
}

namespace os
{

/** \brief A source code editor with syntax highlighting.
 * \ingroup gui
 * \par Description:
 *	A multi-line TextField for code: a monospace font, line numbers,
 *	no word wrap, Tab inserts, and syntax highlighting by
 *	graphics::TextHighlighter (C, C++, Java, JavaScript and TypeScript,
 *	Python, shell, make, Ruby, Perl, Rust, Go, SQL, JSON, CSS, HTML and
 *	XML, diff).  Colours follow the theme: Pyro's light or dark set,
 *	chosen by the text colour, or your own with SetHighlightTheme().
 *	Only the lines an edit changes, and those after them whose state
 *	changes (an opened comment), are highlighted again.
 * \par Keys
 *	Enter keeps the line's indent, and adds a level after '{', '(' or
 *	'[' (and ':' in Python); between "{}" it opens the block.  '}'
 *	first on a line takes a level back.  Tab and Shift+Tab indent and
 *	outdent the selected lines (Shift+Tab: the caret's line).  Home goes
 *	to the first non-blank character, then to the line's start.  Ctrl+/
 *	comments the selected lines out or back in.  Everything else, from
 *	undo to the right-click menu, is TextField's.
 *****************************************************************************/
class CodeEditor : public TextField
{
public:
	CodeEditor( const Rect& cFrame, const String& cName, const String& cText = "", Message* pcMessage = NULL,
		    uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~CodeEditor();

	/** A language or a file extension ("cpp", "py", "Makefile"); empty:
	 *  no highlighting.  Returns false for one it doesn't know (then
	 *  nothing is highlighted). */
	bool SetLanguage( const String& cLanguage );
	/** The language's main name ("cpp"), or empty */
	String GetLanguage() const;
	/** The language for a file: its extension, or its name for files
	 *  like "Makefile" */
	bool SetLanguageFromFileName( const String& cFileName );
	/** NULL: Pyro's light or dark colours, by the theme.  Not copied. */
	void SetHighlightTheme( const graphics::TextHighlightTheme* psTheme );

	/** Columns between tab stops (default 4) */
	void SetTabWidth( int nColumns );
	int GetTabWidth() const;
	/** Tab and indenting insert spaces instead of tabs (off by default) */
	void SetInsertSpaces( bool bSpaces );
	bool GetInsertSpaces() const;
	/** Enter keeps the indent (on by default) */
	void SetAutoIndent( bool bAuto );
	bool GetAutoIndent() const;

	/** The caret's line and column, from 1.  Columns are screen columns:
	 *  a tab reaches the next tab stop. */
	int GetCurrentLine() const;
	int GetCurrentColumn() const;
	/** Puts the caret at a line's start (from 1) and scrolls it into view */
	void GoToLine( int nLine );

	/** The selected lines (the caret's if none) one level in or out */
	void IndentLines();
	void OutdentLines();
	/** Comments the selected lines out with the language's line comment,
	 *  or back in if they all are.  False if the language has none. */
	bool ToggleComment();

protected:
	virtual bool PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );

private:
	CodeEditor( const CodeEditor& );
	CodeEditor& operator=( const CodeEditor& );

	String _IndentUnit() const;
	void _LineRange( int* pnFirst, int* pnLast ) const;
	void _ReplaceLines( int nFirst, int nLast, const std::vector<std::string>& cLines, const std::vector<int>& cShift );
	bool _Enter();
	bool _Home( bool bExtend );

	int m_nTabWidth;
	bool m_bInsertSpaces;
	bool m_bAutoIndent;
	uint32 __reserved[4];
};

}

#endif	// __F_GUI_CODEEDITOR_H__
