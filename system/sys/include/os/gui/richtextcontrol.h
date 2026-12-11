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

#ifndef __F_GUI_RICHTEXTCONTROL_H__
#define __F_GUI_RICHTEXTCONTROL_H__

#include <gui/textfield.h>
#include <graphics/colour.h>
#include <graphics/textengine.h>

namespace os
{

/** \brief A multi-line editor with character and paragraph formatting.
 * \ingroup gui
 * \par Description:
 *	A TextArea whose text carries formatting: bold, italic, underline,
 *	strikethrough, inline code, colours, highlights, sizes and links per
 *	character, and headings, bulleted and numbered lists, quotes, indent
 *	and alignment per paragraph.  graphics::TextEngine holds the styles
 *	beside the text, so undo, redo, scrolling and the caret work as in
 *	any TextField.
 * \par
 *	Formatting applies to the selection.  With no selection it sets the
 *	style the next typed text gets, as in a word processor.
 * \par Keys
 *	Ctrl+B, Ctrl+I, Ctrl+U bold, italic, underline; Ctrl+Shift+S
 *	strikethrough; Ctrl+E inline code; Ctrl+1 to Ctrl+6 a heading,
 *	Ctrl+0 body text; Ctrl+Shift+8 a bulleted list, Ctrl+Shift+7 a
 *	numbered one; Tab and Shift+Tab indent and outdent a list item; Enter
 *	in an empty list item ends the list.
 * \par Markdown
 *	GetMarkdown() and SetMarkdown() read and write the Markdown subset in
 *	graphics/textmarkdown.h, and copy puts Markdown on the clipboard
 *	beside the plain text, so formatting survives copy and paste.  Typing
 *	"# ", "- ", "1. " or "> " at a paragraph's start makes a heading, a
 *	list or a quote (SetMarkdownShortcuts()).
 *
 * \sa TextArea, graphics::TextEngine, graphics::TextStyle
 *****************************************************************************/
class RichTextControl : public TextArea
{
public:
	RichTextControl( const Rect& cFrame, const String& cName, Message* pcMessage = NULL,
			 uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~RichTextControl();

	// --- Markdown -----------------------------------------------------------

	/** Replaces everything; undo is cleared.  bNotify: send the changed events. */
	void SetMarkdown( const String& cMarkdown, bool bNotify = false );
	String GetMarkdown() const;
	/** The selection as Markdown */
	String GetSelectedMarkdown() const;
	void SetMarkdownShortcuts( bool bEnable );

	// --- Character formatting -------------------------------------------------

	/** One of graphics::TextStyle's flags (BOLD, ITALIC ...): on for the
	 *  whole selection, unless all of it has it already, then off */
	void ToggleStyle( uint32 nFlag );
	void ToggleBold();
	void ToggleItalic();
	void ToggleUnderline();
	void ToggleStrikethrough();
	void ToggleCode();
	void SetTextColour( const graphics::Colour& cColour );
	void ClearTextColour();
	void SetHighlight( const graphics::Colour& cColour );
	void ClearHighlight();
	/** Relative to the field's font: 1.0 is the same size */
	void SetFontScale( double vScale );
	/** Empty: no link */
	void SetLink( const String& cURL );
	/** Back to plain text (paragraph styles stay) */
	void ClearFormatting();
	/** The style at the selection's start, or the one typing would use */
	graphics::TextStyle GetCurrentStyle() const;

	// --- Paragraph formatting -------------------------------------------------
	// Each applies to every paragraph the selection touches

	/** 0: body text, 1 to 6: a heading */
	void SetHeading( int nLevel );
	/** graphics::ParagraphStyle::LIST_NONE, LIST_BULLET or LIST_NUMBER */
	void SetList( int nList );
	void ToggleList( int nList );
	void SetQuote( bool bQuote );
	void Indent();
	void Outdent();
	/** PANGO_ALIGN_LEFT, _CENTER, _RIGHT, or -1 for the field's */
	void SetParagraphAlignment( int nPangoAlignment, bool bJustify = false );
	graphics::ParagraphStyle GetCurrentParagraphStyle() const;

	// --- Events -----------------------------------------------------------------

	/** The style at the caret, or of the current paragraph, changed: for
	 *  toolbar buttons that show it */
	HandlerId on_style_changed( VoidHandler fnHandler );
	/** Removes a RichTextControl, TextField or View handler */
	virtual bool remove_handler( HandlerId nId );

	// --- From TextField ---------------------------------------------------------

	virtual void Cut();
	virtual void Copy();
	virtual void Paste();
	virtual void BuildContextMenu( Menu* pcMenu );
	virtual void HandleMessage( Message* pcMessage );

protected:
	virtual bool PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void TextChanged();

private:
	RichTextControl( const RichTextControl& );
	RichTextControl& operator=( const RichTextControl& );

	void _ChangeStyle( graphics::TextEngine::StyleChange fnChange, const void* pData );
	void _ChangeParagraphs( graphics::TextEngine::ParagraphStyleChange fnChange, const void* pData );
	void _CheckStyle();
	bool _BlockShortcut();
	void _InsertMarkdown( const String& cMarkdown );

	class Private;
	Private* m;
	uint32 __reserved[4];
};

}

#endif	// __F_GUI_RICHTEXTCONTROL_H__
