/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 Syllable Team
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

#ifndef	__F_GUI_BUTTON_H__
#define	__F_GUI_BUTTON_H__

#include <atheos/types.h>

#include <gui/control.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0 // Fool Emacs auto-indent
}
#endif

class Image;
class VectorImage;

/** A push button, toggle button or radio-style button, with a label, an
 *  icon or both.
 * \ingroup gui
 * \par Description:
 *	Drawn by the graphics::ControlLook.  A button has a style: STYLE_NORMAL
 *	(raised), STYLE_FLAT (no frame until the mouse is over it: toolbars
 *	and icon buttons), STYLE_ACCENT (filled with the accent colour: the
 *	main action of a dialog) or STYLE_DESTRUCTIVE (filled in the error
 *	colour: delete, erase).
 * \par
 *	An icon (SetIcon()) goes to the left of the label by default, or
 *	right, above or below it (SetIconPosition()); a button with an icon
 *	and no label is an icon button.
 * \par
 *	Clicks arrive as the button's message (as always) and as on_click()
 *	lambdas; a toggle or radio button also calls on_toggled( bool ).
 * \code
 *	Button* pcSave = new Button( Rect(), "save", "Save", NULL );
 *	pcSave->SetStyle( Button::STYLE_ACCENT );
 *	pcSave->on_click( [this]() { Save(); } );
 * \endcode
 *****************************************************************************/
class Button : public Control
{
public:
	enum InputMode {
		InputModeNormal,	///< A push button: clicks
		InputModeToggle,	///< On and off: each click flips it
		InputModeRadio		///< On when clicked; something else turns it off
	};

	enum Style {
		STYLE_NORMAL,		///< Raised
		STYLE_FLAT,			///< No frame until hovered
		STYLE_ACCENT,		///< Filled with the accent colour
		STYLE_DESTRUCTIVE	///< Filled with the error colour
	};

	/** The button's frame, whatever its Style. */
	enum FrameStyle {
		FRAME_ROUNDED,		///< Rounded and raised, with a soft gradient (the default)
		FRAME_RECESSED,		///< Sunk into the parent: a darker fill with a shadow inside the edge
		FRAME_FLAT,			///< A plain fill and a border: no gradient or highlight
		FRAME_NONE			///< No frame or background: only the label and icon (a wash while pressed or on)
	};

	/** What lights up under the mouse (SetHoverShape()). */
	enum HoverShape {
		HOVER_FRAME,		///< The frame, as FrameStyle and Style draw it (the default)
		HOVER_CIRCLE,		///< A circle round the icon (or the content), and no frame
		HOVER_PILL,			///< A pill round the icon and label, and no frame
		HOVER_SVG,			///< An SVG's outline, fitted to the button, and no frame
		HOVER_NONE			///< Nothing: only the colours change (STYLE_ICON, STYLE_TEXT)
	};

	/** How SetProgress() shows: a fill sweeping under the label, or a ring
	 *  round the icon (for icon-only buttons). */
	enum ProgressStyle { PROGRESS_FILL, PROGRESS_RING };

	enum IconPosition {
		ICON_LEFT,			///< Icon, then label (the default)
		ICON_RIGHT,			///< Label, then icon
		ICON_TOP,			///< Icon above the label
		ICON_BOTTOM			///< Icon below the label
	};

	typedef std::function<void()> ClickHandler;
	typedef std::function<void( bool )> ToggleHandler;

public:
    Button( Rect cFrame, const String& cName, const String& cLabel, Message* pcMessage,
	    uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP, uint32 nFlags  = WID_WILL_DRAW | WID_CLEAR_BACKGROUND | WID_FULL_UPDATE_ON_RESIZE );
    ~Button();

    virtual Point GetPreferredSize( bool bLargest ) const;
	/** Its preferred size: a layout doesn't stretch it */
	virtual Point GetMaxSize() const;
    virtual void  MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void  MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void  MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
    virtual void  KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void  KeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void  Activated( bool bIsActive );
    virtual void  AttachedToWindow();
    virtual void  DetachedFromWindow();
    virtual void  TimerTick( int nID );
    virtual void  Paint(const Rect& cUpdateRect, graphics::Graphics& cGraphics);

    virtual void PostValueChange( const Variant& cNewValue );
    virtual void LabelChanged( const String& cNewLabel );
    virtual void EnableStatusChanged( bool bIsEnabled );
    virtual bool Invoked( Message* pcMessage );

	void SetInputMode( InputMode eInputMode );
	InputMode GetInputMode() const;

	/** How the button is drawn (STYLE_NORMAL by default). */
	void SetStyle( Style eStyle );
	Style GetStyle() const;

	/** The frame drawn round the button (FRAME_ROUNDED by default). */
	void SetFrameStyle( FrameStyle eFrame );
	FrameStyle GetFrameStyle() const;

	/** The icon; the button takes ownership (deletes it), NULL for none.
	 *  It is drawn at its own size unless SetIconSize() says otherwise,
	 *  and greyed when the button is disabled.  An os::VectorImage is
	 *  drawn as vectors in the label's colour (if it is one-colour), so it
	 *  follows hover, accent and disabled with no second image. */
	void SetIcon( Image* pcIcon );
	/** An SVG icon: a path (with a '/') to an SVG file, else a theme icon
	 *  name such as "document-save" (os::VectorImage::FromTheme()). */
	void SetIcon( const String& cIcon );
	Image* GetIcon() const;
	/** Take the icon back without deleting it. */
	Image* ReleaseIcon();
	void SetIconPosition( IconPosition ePosition );
	IconPosition GetIconPosition() const;
	/** The size to draw the icon at; ( 0, 0 ), the default, for its own. */
	/** The shape that lights up under the mouse in place of the frame.
	 * \par Description:
	 *	For icon buttons in title bars, tabs and toolbars: with anything
	 *	but HOVER_FRAME the button draws no frame, and the shape fades in
	 *	on hover, deeper when pressed or on (and gives a little when
	 *	pressed), in the view's STYLE_HOVER_BACKGROUND colour or a wash of
	 *	the text colour.  The focus ring follows a circle or pill.
	 *	pcShape is HOVER_SVG's outline (owned; only its shape counts).
	 * \par Example:
	 * \code
	 *	pcClose->SetLabelShown( false );
	 *	pcClose->SetIcon( "close" );
	 *	pcClose->SetHoverShape( Button::HOVER_CIRCLE );
	 *	pcClose->SetStyleColour( STYLE_HOVER_BACKGROUND, Color32_s( 232, 67, 46 ) );
	 *	pcClose->SetStyleColour( STYLE_ICON, Color32_s( 255, 255, 255 ), STYLE_HOVER );
	 * \endcode
	 *****************************************************************************/
	void SetHoverShape( HoverShape eShape, VectorImage* pcShape = NULL );

	/** Show that the button's task is running.
	 * \par Description:
	 *	A spinner takes the icon's place (or comes before the label when
	 *	there is no icon), and cBusyLabel, if given ("Saving..."), the
	 *	label's.  The button keeps its size, so the layout doesn't jump,
	 *	ignores clicks, and stays focusable.  Clear it with SetBusy( false )
	 *	or, to say how it went, FinishBusy().
	 *****************************************************************************/
	void SetBusy( bool bBusy, const String& cBusyLabel = "" );
	bool IsBusy() const;
	/** How far the task is, 0 to 1, shown as SetProgressStyle() says; a
	 *  value below 0 clears it.  The button ignores clicks while it shows
	 *  progress. */
	void SetProgress( float vProgress );
	/** The progress, or -1 when there is none. */
	float GetProgress() const;
	void SetProgressStyle( ProgressStyle eStyle );
	ProgressStyle GetProgressStyle() const;
	/** The task is done: clears busy and progress, and shows a check
	 *  (bSuccess) or a cross for about a second in the icon's place. */
	void FinishBusy( bool bSuccess );
	HoverShape GetHoverShape() const;
	/** Room between the icon (or content) and the hover shape's edge, in
	 *  points; the default is 4.  The shape stays inside the button. */
	void SetHoverPadding( float vPadding );
	float GetHoverPadding() const;
	void SetIconSize( const Point& cSize );
	Point GetIconSize() const;

	/** Whether the label is drawn (true by default).  Hidden, the label
	 *  still names the button (tooltips, accessibility): an icon button
	 *  with a name. */
	void SetLabelShown( bool bShown );
	bool IsLabelShown() const;

	/** Called on each click (the mouse released over the button, Enter,
	 *  Space or the shortcut), after the message is sent. */
	HandlerId on_click( ClickHandler fnHandler );
	/** Called when a toggle or radio button turns on or off. */
	HandlerId on_toggled( ToggleHandler fnHandler );
	/** Remove a handler added with on_click(), on_toggled() or one of
	 *  View's on_*(). */
	bool remove_handler( HandlerId nId );

	/** The state the control look draws the button with (hover, pressed,
	 *  checked, focused, default, the style); for subclasses and tests. */
	uint32 GetLookState() const;

protected:
	/** Fire on_click().  Subclasses that click in their own way call it. */
	void Clicked();

private:
    Button& operator=( const Button& );
    Button( const Button& );
	void _StartBusyTimer();
	void _StopBusyTimer();

	class Private;
	Private *m;
};

}

#endif	//	__F_GUI_BUTTON_H__
