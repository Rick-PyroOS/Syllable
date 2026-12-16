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

#ifndef __F_GUI_TEXTFIELD_H__
#define __F_GUI_TEXTFIELD_H__

#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace graphics
{
class TextEngine;
}
typedef struct _cairo cairo_t;

namespace os
{

class Menu;

/** \brief A text field, single-line or multi-line.
 * \ingroup gui
 * \par Description:
 *	The editor that replaces TextView.  It is single-line by default;
 *	SetMultiLine() (or TextArea) makes it a multi-line editor with word
 *	wrap and a vertical scroll bar.  Text is
 *	laid out and drawn in the application by graphics::TextEngine
 *	(Pango), into a 32-bit buffer, and ControlLook draws the frame, the
 *	caret, the selection colours and the glyphs.
 * \par
 *	It has a blinking caret, a placeholder, leading and trailing icons
 *	(a glyph, a click handler or message, or a popup menu), a clear
 *	button, a right-click menu (Undo, Redo, Cut, Copy, Paste, Delete,
 *	Select All, plus your items), word movement and deletion, double-
 *	and triple-click selection, undo and redo, a password mode, a
 *	maximum length, an input filter, a validator with a warning or
 *	error ring, and horizontal scrolling to keep the caret in view.
 * \par Events
 *	Each event is a lambda (on_*()) and, for code that uses messages, a
 *	Message sent to the control's target.  Lambdas run first.
 *	- changed: every edit (SetChangedMessage())
 *	- commit: Enter, or losing the focus after an edit (SetMessage(), the
 *	  control's own message, so old code keeps working)
 *	- cancel: Escape (SetCancelMessage())
 *
 * \sa SearchField, NumberField, graphics::TextEngine, graphics::ControlLook
 *****************************************************************************/
class TextField : public Control
{
public:
	/** What an icon slot shows */
	enum Icon
	{
		ICON_NONE,
		ICON_SEARCH,	///< graphics::ControlLook::FIELD_GLYPH_SEARCH
		ICON_CLEAR,	///< FIELD_GLYPH_CLEAR, clicking it clears the field
		ICON_IMAGE	///< an image of the app's (SetIcon( Side, Image* ))
	};

	/** A side of the field, for the icon slots */
	enum Side
	{
		SIDE_LEADING,
		SIDE_TRAILING
	};

	/** The validation state; ControlLook draws the ring */
	enum Validation
	{
		VALID,
		VALID_WARNING,
		VALID_ERROR
	};

	/** What a validator returns */
	struct ValidationResult
	{
		Validation eState;
		String cMessage;	///< shown as the tooltip while not VALID
		ValidationResult( Validation e = VALID, const String& c = String() ) : eState( e ), cMessage( c ) {}
	};

	typedef std::function<void( const String& )> TextHandler;
	typedef std::function<void()> VoidHandler;
	typedef std::function<void( Menu& )> MenuHandler;
	typedef std::function<ValidationResult( const String& )> Validator;
	typedef std::function<String( const String& )> InputFilter;

	TextField( const Rect& cFrame, const String& cName, const String& cText = "", Message* pcMessage = NULL,
		   uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~TextField();

	// --- Text ---------------------------------------------------------------

	void SetText( const String& cText, bool bNotify = false );
	String GetText() const;
	bool IsEmpty() const;
	void SetPlaceholder( const String& cText );
	String GetPlaceholder() const;
	/** 0: no limit.  In characters. */
	void SetMaxLength( int nChars );
	int GetMaxLength() const;
	/** Pango font description ("Sans Bold 12"); empty: the system font */
	void SetFontDescription( const String& cDescription );
	/** TEXTLAYOUT_ALIGN_LEFT, _CENTER or _RIGHT (graphics/textlayout.h) */
	void SetAlignment( int nAlignment );
	void SetReadOnly( bool bReadOnly );
	bool IsReadOnly() const;
	/** Masked characters; copy, cut and drag are off */
	void SetPasswordMode( bool bPassword );
	bool IsPasswordMode() const;
	/** No frame or background: STATE_NO_FRAME */
	void SetFrameless( bool bFrameless );
	void SetSelectAllOnFocus( bool bSelectAll );
	/** The width GetPreferredSize() asks for, in average characters */
	void SetPreferredWidthInChars( int nChars );

	// --- Multi-line -------------------------------------------------------

	/** Several paragraphs.  Enter starts a new one and Ctrl+Enter commits;
	 *  Up, Down, Page Up and Page Down move by lines, Home and End go to
	 *  the start and end of the displayed line (with Ctrl, of the text);
	 *  a scroll bar shows when the text is taller than the field.  The
	 *  icons sit on the first line.  Alignment is left only. */
	void SetMultiLine( bool bMultiLine );
	bool IsMultiLine() const;
	/** Wrap long lines at the field's width (multi-line; on by default).
	 *  Off: the field scrolls sideways to keep the caret in view. */
	void SetWordWrap( bool bWrap );
	bool IsWordWrap() const;
	/** Tab inserts a tab instead of moving the focus (multi-line; off by
	 *  default).  Ctrl+Tab still moves the focus. */
	void SetTabInserts( bool bInserts );
	bool GetTabInserts() const;
	/** A gutter at the left with each paragraph's number, the caret's
	 *  brighter (multi-line; off by default) */
	void SetLineNumbers( bool bShow );
	bool GetLineNumbers() const;
	/** The height GetPreferredSize() asks for, in lines (multi-line) */
	void SetPreferredHeightInLines( int nLines );
	/** Paragraphs ('\n'-separated); 1 for a single-line field */
	int GetLineCount() const;
	/** The vertical scroll position in pixels (multi-line) */
	void SetScrollOffset( float vOffset );
	float GetScrollOffset() const;
	/** Scroll the caret into view */
	void ScrollToCaret();

	// --- Selection and editing --------------------------------------------

	/** Byte offsets into GetText(); in a multi-line field each paragraph
	 *  break counts as one byte ('\n') */
	void Select( int nStart, int nEnd );
	void SelectAll();
	void GetSelection( int* pnStart, int* pnEnd ) const;
	String GetSelectedText() const;
	void SetCaretPos( int nOffset );
	int GetCaretPos() const;
	/** Replaces the selection, as typing does (one undo step) */
	void Insert( const String& cText );
	virtual void Cut();
	virtual void Copy();
	virtual void Paste();
	void Clear();	///< everything, as one undo step
	bool Undo();
	bool Redo();
	bool CanUndo() const;
	bool CanRedo() const;

	// --- Icons and menus -----------------------------------------------------

	void SetIcon( Side eSide, Icon eIcon );
	/** An icon of the app's on eSide, owned (NULL removes it): a password
	 *  eye, a copy button, a dropdown.  An os::VectorImage is drawn in the
	 *  field's glyph colour, stronger under the mouse when the icon does
	 *  something (SetIconMessage(), SetIconMenu()). */
	void SetIcon( Side eSide, Image* pcImage );
	/** An SVG path (with a '/') or a theme icon name, as SetIcon( Side,
	 *  Image* ) with an os::VectorImage. */
	void SetIcon( Side eSide, const String& cIcon );
	/** A menu that opens under the field when the icon is clicked.  Not
	 *  owned: keep it alive while it's set. */
	void SetIconMenu( Side eSide, Menu* pcMenu );
	/** Sent when the icon is clicked; owned */
	void SetIconMessage( Side eSide, Message* pcMessage );
	/** A clear button at the end while there is text */
	void SetClearButton( bool bShow );
	/** Replaces the right-click menu; not owned.  NULL: the default one */
	void SetContextMenu( Menu* pcMenu );
	/** Adds items to the default right-click menu before it opens */
	virtual void BuildContextMenu( Menu* pcMenu );

	// --- Validation and filtering -------------------------------------------

	/** VALID_ERROR draws the error ring, and Enter shakes the field
	 *  (os::animate's shake(), as the motion setting allows) */
	void SetValidationState( Validation eState, const String& cMessage = String() );
	Validation GetValidationState() const;
	/** Runs on every change and sets the validation state */
	void set_validator( Validator fnValidator );
	/** Rewrites text before it is inserted (typed or pasted) */
	void set_input_filter( InputFilter fnFilter );

	// --- Events --------------------------------------------------------------

	HandlerId on_changed( TextHandler fnHandler );
	HandlerId on_commit( TextHandler fnHandler );
	HandlerId on_cancel( VoidHandler fnHandler );
	HandlerId on_selection_changed( VoidHandler fnHandler );
	HandlerId on_context_menu( MenuHandler fnHandler );
	HandlerId on_leading_icon_click( VoidHandler fnHandler );
	HandlerId on_trailing_icon_click( VoidHandler fnHandler );
	/** Removes a TextField handler or a View one */
	virtual bool remove_handler( HandlerId nId );

	void SetChangedMessage( Message* pcMessage );
	void SetCancelMessage( Message* pcMessage );

	// --- From Control and View ----------------------------------------------

	virtual void SetValue( Variant cValue, bool bInvoke = true );
	virtual Variant GetValue() const;
	virtual void EnableStatusChanged( bool bIsEnabled );
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );
	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void MouseDown( const Point& cPosition, uint32 nButton );
	virtual void MouseUp( const Point& cPosition, uint32 nButton, Message* pcData );
	virtual void MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void WheelMoved( const Point& cDelta );
	virtual void Activated( bool bIsActive );
	virtual void WindowActivated( bool bIsActive );
	virtual void HandleMessage( Message* pcMessage );
	/** Undo, Redo, Cut, Copy, Paste, Delete (the selection) and Select All */
	virtual bool DoEditCommand( edit_command eCommand );

protected:
	/** For SearchField and NumberField: a key before the field handles it.
	 *  Return true if handled. */
	virtual bool PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	/** After every change to the text */
	virtual void TextChanged();
	/** The trailing area SearchField/NumberField draw in (0 wide if none) */
	virtual float GetExtraTrailingWidth() const;
	virtual void DrawExtraTrailing( graphics::Graphics& cGraphics, const Rect& cRect, uint32 nState );
	virtual bool ExtraTrailingClicked( const Point& cPosition, const Rect& cRect );
	/** The ControlLook state flags for the field now */
	uint32 GetLookState() const;
	void Commit();
	/** The engine that holds the text, for subclasses that edit it
	 *  directly (RichTextControl).  Call EngineChanged() after. */
	graphics::TextEngine& GetEngine() const;
	/** After an edit through GetEngine(): scrolls, redraws and sends the
	 *  changed and selection events */
	void EngineChanged( bool bNotify = true );
	void Cancel();

private:
	TextField( const TextField& );
	TextField& operator=( const TextField& );

	struct Geometry;
	void _GetGeometry( Geometry* psGeo ) const;
	static int _HitPart( const Geometry& sGeo, const Point& cPos );
	void _Update();
	void _EnsureCaretVisible();
	void _Relayout( bool bKeepBar = false );
	void _SetScrollY( double vScroll );
	void _SetScrollX( double vScroll );
	void _RestartBlink();
	void _StopBlink();
	void _InvalidateCaret();
	void _IconClicked( int nSide );
	void _DrawLineNumbers( cairo_t* cr, const Geometry& sGeo, double vY, uint32 nState );
	void _OpenContextMenu( const Point& cScreenPos );

	class Private;
	Private* m;
	uint32 __reserved[4];
};

/** \brief A multi-line TextField.
 * \ingroup gui
 * \par Description:
 *	A TextField with SetMultiLine( true ) and word wrap: Enter starts a
 *	new paragraph, Ctrl+Enter (or losing the focus after an edit)
 *	commits, and a scroll bar shows when the text is taller than the
 *	field.  Everything else, from undo to the right-click menu and the
 *	validator, is TextField's.
 *****************************************************************************/
class TextArea : public TextField
{
public:
	TextArea( const Rect& cFrame, const String& cName, const String& cText = "", Message* pcMessage = NULL,
		  uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~TextArea();

private:
	uint32 __reserved[4];
};

/** \brief A TextField for searching.
 * \ingroup gui
 * \par Description:
 *	A search glyph at the start, a clear button at the end, "Search" as
 *	the placeholder.  Escape clears the text, or cancels if it is empty.
 *	Up, Down, Page Up, Page Down and Enter can be forwarded to another
 *	view (a result list) with SetKeyTarget().
 *****************************************************************************/
class SearchField : public TextField
{
public:
	SearchField( const Rect& cFrame, const String& cName, Message* pcMessage = NULL,
		     uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~SearchField();

	/** Not owned.  NULL: no forwarding. */
	void SetKeyTarget( View* pcTarget );
	View* GetKeyTarget() const;

protected:
	virtual bool PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );

private:
	View* m_pcKeyTarget;
	uint32 __reserved[4];
};

/** \brief A TextField for numbers.
 * \ingroup gui
 * \par Description:
 *	Accepts digits, a sign and (with decimals) a point.  Up and Down, the
 *	mouse wheel and the arrow buttons at the end step the value; Enter
 *	or losing the focus clamps it to the range.
 *****************************************************************************/
class NumberField : public TextField
{
public:
	typedef std::function<void( double )> ValueHandler;

	NumberField( const Rect& cFrame, const String& cName, double vValue = 0.0, Message* pcMessage = NULL,
		     uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~NumberField();

	void SetRange( double vMin, double vMax );
	void SetStep( double vStep );
	void SetDecimals( int nDecimals );
	void SetNumber( double vValue, bool bNotify = false );
	double GetNumber() const;
	double GetMinimum() const;
	double GetMaximum() const;
	double GetStepSize() const;
	int GetDecimals() const;
	/** Step the value by nSteps steps (negative: down), as the arrow
	 *  buttons do. */
	void Step( int nSteps );
	HandlerId on_value_changed( ValueHandler fnHandler );

	virtual void WheelMoved( const Point& cDelta );
	virtual void Activated( bool bIsActive );

protected:
	virtual bool PreKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual float GetExtraTrailingWidth() const;
	virtual void DrawExtraTrailing( graphics::Graphics& cGraphics, const Rect& cRect, uint32 nState );
	virtual bool ExtraTrailingClicked( const Point& cPosition, const Rect& cRect );

private:
	void _Step( int nSteps );
	void _Normalize( bool bNotify );
	String _Format( double vValue ) const;

	double m_vMin, m_vMax, m_vStep, m_vValue;
	int m_nDecimals;
	CallbackList<double> m_cValueHandlers;
	uint32 __reserved[4];
};

}

#endif	// __F_GUI_TEXTFIELD_H__
