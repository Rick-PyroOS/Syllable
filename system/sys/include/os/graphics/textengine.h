// Graphics (C)opyright 2026 The Pyro developers
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU General Public License for more details.

#ifndef __F_GRAPHICS_TEXTENGINE_H__
#define __F_GRAPHICS_TEXTENGINE_H__

// The text engine under TextField, TextEditor and the TextView wrapper.  It
// is not a View: it holds the text, the caret and selection, undo and redo,
// and the Pango layouts, and draws into any cairo_t.  It uses only the C++
// library, Pango and cairo, so it also builds and is tested on the host
// (libraries/libos/graphics/tests/host).
//
// Text is UTF-8, held as paragraphs (split at '\n'); a position is a
// paragraph and a byte offset in it.  Every method keeps positions on
// character boundaries, and caret movement on grapheme boundaries.
//
// Caches (docs: "Pyro list widget design", Text editing):
// - one PangoLayout per paragraph, made when first needed and kept until
//   the text, font, width or wrap changes;
// - paragraph heights in an offset table, so the paragraph at a y position
//   is a binary search, and an edit updates one height;
// - each paragraph's text drawn once into a 32-bit strip; a caret blink, a
//   selection change or a scroll blits the strip;
// - layouts and strips kept for the viewport plus one screen either side,
//   oldest first out (an LRU); further paragraphs keep only their height.
//
// Not thread-safe: use one engine from one thread (the window's).  Pango
// calls are made under libos's process-wide Pango lock.

#include <string>
#include <vector>
#include <stdint.h>

// Pango's and cairo's types, declared here so this header doesn't bring in
// their headers to every program that includes it
typedef struct _PangoContext PangoContext;
typedef struct _PangoFontDescription PangoFontDescription;
typedef struct _PangoLayout PangoLayout;
typedef struct _cairo cairo_t;

namespace graphics
{

struct TextHighlightTheme;

// A position: paragraph index and a byte offset into the paragraph's UTF-8
struct TextPos
{
	int nParagraph;
	int nOffset;

	TextPos() : nParagraph( 0 ), nOffset( 0 ) {}
	TextPos( int nPara, int nOff ) : nParagraph( nPara ), nOffset( nOff ) {}

	bool operator==( const TextPos& c ) const { return nParagraph == c.nParagraph && nOffset == c.nOffset; }
	bool operator!=( const TextPos& c ) const { return !( *this == c ); }
	bool operator<( const TextPos& c ) const { return nParagraph < c.nParagraph || ( nParagraph == c.nParagraph && nOffset < c.nOffset ); }
	bool operator>( const TextPos& c ) const { return c < *this; }
	bool operator<=( const TextPos& c ) const { return !( c < *this ); }
	bool operator>=( const TextPos& c ) const { return !( *this < c ); }
};

// From cStart to cEnd; either can be first (Normalized() orders them)
struct TextRange
{
	TextPos cStart;
	TextPos cEnd;

	TextRange() {}
	TextRange( const TextPos& a, const TextPos& b ) : cStart( a ), cEnd( b ) {}
	bool IsEmpty() const { return cStart == cEnd; }
	TextRange Normalized() const { return cEnd < cStart ? TextRange( cEnd, cStart ) : *this; }
};

// In engine coordinates: pixels, (0,0) at the top left of the first paragraph
struct TextRect
{
	double x, y, w, h;
	TextRect() : x( 0 ), y( 0 ), w( 0 ), h( 0 ) {}
	TextRect( double x_, double y_, double w_, double h_ ) : x( x_ ), y( y_ ), w( w_ ), h( h_ ) {}
};

// 0.0 to 1.0
struct TextColour
{
	double r, g, b, a;
	TextColour() : r( 0 ), g( 0 ), b( 0 ), a( 1 ) {}
	TextColour( double r_, double g_, double b_, double a_ = 1.0 ) : r( r_ ), g( g_ ), b( b_ ), a( a_ ) {}
};

struct TextDrawStyle
{
	TextColour sText;
	TextColour sSelectionBackground;
	TextColour sSelectionText;
	bool bDrawSelection;	// false: no selection drawn (unfocused, say)

	TextDrawStyle() : sSelectionBackground( 0.2, 0.4, 0.9 ), sSelectionText( 1, 1, 1 ), bDrawSelection( true ) {}
};

// Character formatting for rich text (RichTextControl).  The engine keeps
// one style id per byte of text; id 0 is plain text in the engine's font.
// Styles are interned: equal styles share one id.
struct TextStyle
{
	enum
	{
		BOLD = 0x01,
		ITALIC = 0x02,
		UNDERLINE = 0x04,
		STRIKETHROUGH = 0x08,
		MONOSPACE = 0x10,	// inline code
		SUPERSCRIPT = 0x20,
		SUBSCRIPT = 0x40
	};
	uint32_t nFlags;
	double vScale;		// of the engine's font size; 1.0: the same
	bool bForeground;
	TextColour sForeground;
	bool bBackground;
	TextColour sBackground;	// a highlight behind the text
	std::string cFamily;	// empty: the engine's font
	std::string cLink;	// a URL; drawn underlined in the link colour

	TextStyle() : nFlags( 0 ), vScale( 1.0 ), bForeground( false ), bBackground( false ) {}
	bool Has( uint32_t nFlag ) const { return ( nFlags & nFlag ) != 0; }
	bool operator==( const TextStyle& c ) const;
	bool operator!=( const TextStyle& c ) const { return !( *this == c ); }
};

// Paragraph formatting for rich text
struct ParagraphStyle
{
	enum List { LIST_NONE, LIST_BULLET, LIST_NUMBER };

	int nAlignment;		// PANGO_ALIGN_*, or -1: the engine's
	bool bJustify;
	int nHeading;		// 0: body text, 1 to 6: a heading (larger and bold)
	int nList;		// List
	int nIndent;		// levels, each INDENT_STEP pixels
	bool bQuote;		// a block quote: indented, with a bar on the left
	// A line of a code block: monospace on a shaded block, highlighted as
	// cLanguage (TextHighlighter::Find(); empty or unknown: not coloured).
	// Consecutive code paragraphs are one block.
	bool bCode;
	std::string cLanguage;

	ParagraphStyle() : nAlignment( -1 ), bJustify( false ), nHeading( 0 ), nList( LIST_NONE ), nIndent( 0 ), bQuote( false ), bCode( false ) {}
	bool operator==( const ParagraphStyle& c ) const
	{
		return nAlignment == c.nAlignment && bJustify == c.bJustify && nHeading == c.nHeading && nList == c.nList &&
		       nIndent == c.nIndent && bQuote == c.bQuote && bCode == c.bCode && cLanguage == c.cLanguage;
	}
	bool operator!=( const ParagraphStyle& c ) const { return !( *this == c ); }
};

// A run of one character style in a paragraph: [nStart, nEnd) in bytes
struct TextStyleRun
{
	int nStart, nEnd;
	int nStyle;
	TextStyleRun( int s = 0, int e = 0, int n = 0 ) : nStart( s ), nEnd( e ), nStyle( n ) {}
};

// Counted from the engine's creation or the last ResetStats()
struct TextEngineStats
{
	uint64_t nLayoutHits;		// a paragraph's layout was reused
	uint64_t nLayoutMisses;		// laid out (again)
	uint64_t nLayoutMicros;		// time spent laying out
	uint64_t nStripHits;		// a paragraph was drawn from its strip
	uint64_t nStripMisses;		// a strip was drawn (again)
	uint64_t nStripMicros;		// time spent drawing strips
	uint64_t nDirectDraws;		// drawn without a strip (too big to cache)
	uint64_t nEvictions;		// layouts dropped by the LRU
	size_t nLayoutsCached;		// now
	size_t nStripsCached;		// now
	size_t nStripBytes;		// now

	TextEngineStats() { Reset(); }
	void Reset()
	{
		nLayoutHits = nLayoutMisses = nLayoutMicros = 0;
		nStripHits = nStripMisses = nStripMicros = nDirectDraws = nEvictions = 0;
		nLayoutsCached = nStripsCached = nStripBytes = 0;
	}
};

class TextEngine
{
public:
	enum Movement
	{
		MOVE_GRAPHEME,		// left/right by one cluster, in visual order (bidi aware)
		MOVE_WORD,		// back to a word start, forward to a word end
		MOVE_LINE,		// up/down a displayed line, keeping the x position
		MOVE_LINE_END,		// start or end of the displayed line (Home, End)
		MOVE_PARAGRAPH_END,	// start or end of the paragraph
		MOVE_DOCUMENT_END,	// start or end of the text (Ctrl+Home, Ctrl+End)
		MOVE_PAGE		// up/down one viewport height
	};

	// psContext: the Pango context to lay out with; NULL makes one on
	// libos's shared font map (on the host, Pango's default one).
	explicit TextEngine( PangoContext* psContext = NULL );
	~TextEngine();

	// --- Text -----------------------------------------------------------

	// Replaces everything; clears undo and the selection (caret at the end)
	void SetText( const std::string& cText );
	std::string GetText() const;
	std::string GetText( const TextRange& cRange ) const;
	int GetParagraphCount() const;
	const std::string& GetParagraph( int nIndex ) const;
	size_t GetLength() const;	// bytes, with one '\n' between paragraphs
	bool IsEmpty() const;

	// Single line: '\n' and '\r' in inserted text become spaces
	void SetSingleLine( bool bSingle );
	bool IsSingleLine() const;

	// Changes on every edit (and SetText()); compare to see if the text changed
	uint64_t GetGeneration() const;

	// --- Editing; each is one undo step -----------------------------------

	// Inserts at cPos, returns the end of the inserted text
	TextPos Insert( const TextPos& cPos, const std::string& cText );
	void Delete( const TextRange& cRange );

	// Typing: replaces the selection with cText.  Consecutive calls
	// coalesce into one undo step, broken at word starts and by any other
	// edit or caret move.
	void InsertText( const std::string& cText );
	// Backspace and Delete: the selection, else one cluster (or word)
	void DeleteBackward( bool bWord = false );
	void DeleteForward( bool bWord = false );

	// --- Caret and selection ---------------------------------------------

	TextPos GetCaret() const;
	TextPos GetAnchor() const;	// the other end of the selection
	TextRange GetSelection() const;	// normalized
	bool HasSelection() const;
	std::string GetSelectedText() const;
	// bExtend keeps the anchor where it is (Shift)
	void SetCaret( const TextPos& cPos, bool bExtend = false );
	void Select( const TextRange& cRange );	// anchor at cStart, caret at cEnd
	void SelectAll();
	// nCount < 0 is left/up/back, > 0 right/down/forward
	void MoveCaret( Movement eMove, int nCount, bool bExtend = false );

	// Positions, without moving the caret
	TextPos ClampPos( const TextPos& cPos ) const;	// in range, on a character
	TextPos NextCursorPos( const TextPos& cPos ) const;	// next grapheme boundary
	TextPos PrevCursorPos( const TextPos& cPos ) const;
	TextPos NextWordEnd( const TextPos& cPos ) const;
	TextPos PrevWordStart( const TextPos& cPos ) const;
	TextRange WordAt( const TextPos& cPos ) const;	// for a double-click
	TextRange ParagraphAt( const TextPos& cPos ) const;	// for a triple-click
	TextPos EndPos() const;

	// --- Undo -------------------------------------------------------------

	bool CanUndo() const;
	bool CanRedo() const;
	bool Undo();
	bool Redo();
	void ClearUndo();
	void BreakUndoCoalescing();	// the next edit starts a new undo step
	void SetUndoLimit( int nSteps );	// 0: no limit (the default is 1000)

	// --- Layout -----------------------------------------------------------

	// Copied.  NULL: libos's default font.
	void SetFont( const PangoFontDescription* psFont );
	// The wrap width in pixels, or -1 for no wrapping (the default)
	void SetWidth( double vWidth );
	double GetWidth() const;
	void SetAlignment( int nPangoAlignment );	// PANGO_ALIGN_*
	// Tab stops every nSpaces average characters (a monospace font's
	// columns); 0: Pango's default
	void SetTabWidth( int nSpaces );
	int GetTabWidth() const;
	// Ligatures ("->" as an arrow, "!=" as a sign) on or off; on by
	// default.  Inline code and code blocks never have them.
	void SetLigatures( bool bLigatures );
	bool GetLigatures() const;
	// A character drawn in place of every character (password fields); 0 = off
	void SetMaskChar( uint32_t nUnicode );

	// The total height, exact for paragraphs that were laid out and
	// estimated for the rest
	double GetHeight();
	// The widest laid-out line (not counting paragraphs never laid out)
	double GetMaxLineWidth();
	double GetParagraphY( int nIndex );
	double GetParagraphHeight( int nIndex );
	int ParagraphAtY( double vY );

	// The position nearest to (x, y)
	TextPos HitTest( double vX, double vY );
	// The caret's rectangle at cPos (width 0; ControlLook draws the caret)
	TextRect GetCaretRect( const TextPos& cPos );
	// The selection's rectangles that meet [vTop, vBottom)
	void GetSelectionRects( double vTop, double vBottom, std::vector<TextRect>* pcRects );

	// --- Drawing and caches -----------------------------------------------

	// The visible area, in engine coordinates.  It decides which layouts
	// and strips are kept, and the page height for MOVE_PAGE.
	void SetViewport( double vTop, double vHeight );

	// Draws the paragraphs that meet [vTop, vBottom), with the engine's
	// (0,0) at (vOriginX, vOriginY) in cr's user space.  The caret is the
	// caller's (GetCaretRect()).
	void Draw( cairo_t* psCairo, double vOriginX, double vOriginY, double vTop, double vBottom, const TextDrawStyle& sStyle );

	// Layouts beyond the viewport and its margin are dropped above this
	// many (default 256), strips above this many bytes (default 32 MB)
	void SetCacheLimits( size_t nMaxLayouts, size_t nMaxStripBytes );
	void FlushCaches();
	TextEngineStats GetStats() const;
	void ResetStats();

	// The layout of a paragraph, laid out if needed.  Owned by the engine,
	// valid until the next call that edits or relays out.
	PangoLayout* GetLayout( int nIndex );

	// --- Rich text ----------------------------------------------------------
	//
	// Plain-text users never call these and pay nothing for them: a
	// paragraph keeps its per-byte style ids only once one is set.

	static const int INDENT_STEP = 24;	// pixels per ParagraphStyle::nIndent level

	// The id of a style (made if new); 0 is the default TextStyle()
	int InternStyle( const TextStyle& cStyle );
	const TextStyle& GetStyle( int nId ) const;
	// The style of the character before cPos (after it at a paragraph's start)
	int GetStyleAt( const TextPos& cPos ) const;
	// The paragraph's runs, in order, covering all of it (one run if empty)
	void GetStyleRuns( int nParagraph, std::vector<TextStyleRun>* pcRuns ) const;
	// Changes every character in cRange with fnChange (one undo step).
	// Returns false if the range was empty.
	typedef TextStyle ( *StyleChange )( const TextStyle& cOld, const void* pData );
	bool ChangeStyle( const TextRange& cRange, StyleChange fnChange, const void* pData );
	// Sets one style on cRange (one undo step)
	bool SetStyle( const TextRange& cRange, int nStyle );

	// The style typed text gets; -1: the style at the caret.  Any caret
	// move or edit resets it to -1.
	void SetTypingStyle( int nStyle );
	int GetTypingStyle() const;
	// The style the next typed character gets
	int GetInsertStyle() const;

	const ParagraphStyle& GetParagraphStyle( int nParagraph ) const;
	// Paragraphs nFirst to nLast (one undo step)
	void SetParagraphStyle( int nFirst, int nLast, const ParagraphStyle& cStyle );
	typedef ParagraphStyle ( *ParagraphStyleChange )( const ParagraphStyle& cOld, const void* pData );
	void ChangeParagraphStyle( int nFirst, int nLast, ParagraphStyleChange fnChange, const void* pData );
	// The x where a paragraph's text starts (indent, quote, list marker)
	double GetParagraphIndent( int nParagraph ) const;
	// The list marker ("•", "3.") of a paragraph, or empty
	std::string GetListMarker( int nParagraph ) const;
	// True once any style or paragraph style was set (since SetText())
	bool IsRich() const;

	// Inserts text with styles: one id per byte of cText ('\n' bytes are
	// ignored) and one ParagraphStyle per '\n' for the paragraphs it starts.
	// Replaces the selection, like InsertText(), as one undo step.
	void InsertRich( const std::string& cText, const std::vector<int>& cStyles, const std::vector<ParagraphStyle>& cParaStyles );
	// The styles of a range, in the form InsertRich() takes
	void GetRich( const TextRange& cRange, std::string* pcText, std::vector<int>* pcStyles, std::vector<ParagraphStyle>* pcParaStyles ) const;

	// --- Syntax highlighting (graphics/texthighlight.h) -----------------------
	//
	// Code blocks in rich text (ParagraphStyle::bCode) are highlighted by
	// their language.  A code editor highlights the whole text instead:

	// Highlights every paragraph as cLanguage; empty turns it off.  Returns
	// false (and turns it off) for a language TextHighlighter doesn't know.
	bool SetHighlightLanguage( const std::string& cLanguage );
	std::string GetHighlightLanguage() const;
	// The colours; NULL (the default): TextHighlightTheme::Light() or
	// Dark(), whichever reads on the background the text colour implies.
	// Not copied: keep it while the engine uses it.
	void SetHighlightTheme( const TextHighlightTheme* psTheme );
	// A paragraph's token kinds (TextTokenKind), one per byte; empty if
	// the paragraph isn't highlighted
	void GetTokens( int nParagraph, std::vector<uint8_t>* pcKinds );

private:
	TextEngine( const TextEngine& );
	TextEngine& operator=( const TextEngine& );

	class Private;
	Private* m;
};

} // End of namespace

#endif
