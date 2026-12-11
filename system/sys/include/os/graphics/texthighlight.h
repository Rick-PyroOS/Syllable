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

#ifndef __F_GRAPHICS_TEXTHIGHLIGHT_H__
#define __F_GRAPHICS_TEXTHIGHLIGHT_H__

// Syntax highlighting for TextEngine: a highlighter splits one line of code
// into token kinds, and a theme gives each kind a colour.  TextEngine runs
// the highlighter over a whole text (CodeEditor, SetHighlightLanguage()) or
// over the code blocks of rich text (ParagraphStyle::bCode), line by line,
// carrying each line's end state into the next, so a comment or string
// that spans lines is coloured to its end.  Only the lines that changed,
// and those after them whose start state changed, are parsed again.
//
// The colours are a layer laid over the text when it is laid out; they are
// not character styles, are not undone and are not exported.
//
// The language rules follow CodeView's formats (C, C++, Java, HTML, Perl,
// Ruby) and add others; like CodeView, a line's state is one 32-bit value.

#include <graphics/textengine.h>

#include <string>
#include <vector>
#include <stdint.h>

namespace graphics
{

enum TextTokenKind
{
	TOKEN_TEXT = 0,		// everything else: drawn in the text colour
	TOKEN_COMMENT,
	TOKEN_STRING,
	TOKEN_NUMBER,
	TOKEN_KEYWORD,		// if, return, class
	TOKEN_TYPE,		// int, String, a capitalised name
	TOKEN_CONSTANT,		// true, nil, a Ruby :symbol, an HTML &entity;
	TOKEN_PREPROCESSOR,	// #include, @Override, #[derive]
	TOKEN_FUNCTION,		// a name before '('
	TOKEN_VARIABLE,		// $shell and Perl variables, Ruby @ivars
	TOKEN_TAG,		// HTML/XML tags, CSS selectors
	TOKEN_ATTRIBUTE,	// HTML/XML attributes, CSS properties, JSON keys
	TOKEN_INSERTED,		// diff
	TOKEN_DELETED,
	TOKEN_COUNT
};

class TextHighlighter
{
public:
	virtual ~TextHighlighter() {}

	// The language's main name ("cpp")
	virtual const char* GetName() const = 0;

	// Sets pnKinds[0..nLen) to a TextTokenKind for each byte of one line
	// (without its '\n').  nState is what the previous line returned; 0
	// for a first line.  Returns the state at the line's end.
	virtual uint32_t Parse( const char* pzLine, size_t nLen, uint8_t* pnKinds, uint32_t nState ) const = 0;

	// What starts a line comment ("//", "#"), for commenting lines out;
	// NULL if the language has none
	virtual const char* GetLineComment() const { return NULL; }

	// The highlighter for a language or a file extension, case ignored:
	// "c", "cpp", "c++", "h", "java", "js", "ts", "py", "sh", "rb", "pl",
	// "rs", "go", "sql", "json", "css", "html", "xml", "diff" and more.
	// NULL if unknown.  Highlighters are shared and never freed.
	static const TextHighlighter* Find( const std::string& cLanguage );
	// The main names, sorted
	static void GetLanguages( std::vector<std::string>* pcNames );
};

// How a token kind looks
struct TextTokenStyle
{
	TextColour sColour;
	bool bColour;		// false: the text colour
	bool bItalic;
	bool bBold;
	TextTokenStyle() : bColour( false ), bItalic( false ), bBold( false ) {}
	TextTokenStyle( const TextColour& c, bool bI = false, bool bB = false ) : sColour( c ), bColour( true ), bItalic( bI ), bBold( bB ) {}
};

struct TextHighlightTheme
{
	TextTokenStyle asTokens[TOKEN_COUNT];

	// Pyro's themes: for dark text on a light background, and light on dark
	static const TextHighlightTheme& Light();
	static const TextHighlightTheme& Dark();
};

} // End of namespace

#endif
