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

#ifndef __F_GUI_REQUESTERS_H__
#define __F_GUI_REQUESTERS_H__

#include <stdarg.h>

#include <vector>
#include <gui/image.h>
#include <util/string.h>
#include <gui/window.h>
#include <gui/bitmap.h>
#include <gui/stringview.h>
#include <gui/button.h>
#include <util/message.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0
} // Fool Emacs auto-indent
#endif



class Invoker;

/** The view inside an Alert: its icon, heading, text and buttons.
 * \ingroup gui
 * \par Description:
 *	Drawn by the control look.  The icon sits on the left, the heading
 *	and the wrapped text beside it, and the buttons in a row along the
 *	bottom right.  You rarely make one yourself: Alert does.
 *****************************************************************************/
class AlertView : public View
{
public:
    AlertView( const String& cText, va_list pButtons, Bitmap* pcBitmap = NULL );
    virtual ~AlertView();
    virtual Point GetPreferredSize( bool bLargest );
    virtual void	 Paint( const Rect& cUpdateRect );
    virtual void	 Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual void	 FrameSized( const Point& cDelta );
    virtual void	 AllAttached();
  
private:
    AlertView& operator=( const AlertView& );
    AlertView( const AlertView& );

    friend class Alert;
    class Private;
    Private *m; 
};

/** A short message with a few buttons, in a small modal window.
 * \ingroup gui
 * \par Description:
 *	The Alert shows an icon, an optional heading, a message and a row of
 *	buttons.  The last button is the default one: it has the accent colour
 *	and Enter presses it.  Escape presses the first button.
 *
 *	Go() waits for a button and returns its index; Go( Invoker* ) returns
 *	at once and tells the invoker later.  Either way, on_button() handlers
 *	run first, in the alert's own thread.
 *
 * \code
 *	Alert* pcAlert = new Alert( "Delete file", "This can't be undone.",
 *	                            Alert::ALERT_WARNING, 0, "Cancel", "Delete", NULL );
 *	pcAlert->SetHeading( "Delete \"notes.txt\"?" );
 *	pcAlert->SetButtonStyle( 1, Button::STYLE_DESTRUCTIVE );
 *	pcAlert->on_button( []( int nButton ) { ... } );
 *	pcAlert->Go( NULL );
 * \endcode
 * \author	Kurt Skauen (kurt@atheos.cx), with modifications by Rick Caudill ( cau0730@cup.edu)
 *****************************************************************************/

class Alert : public Window
{
public:
	/** Icons
	 *\par: Description:
	 *    	These values are used to specify different icons in the Alert. */
	enum alert_icon{
			/** Warning Icon:  Use this when something may go wrong. */ 
		ALERT_WARNING = 0,
			/** Info Icon:     Use this when you want to flag information to the user. */  
		ALERT_INFO = 1,
			/** Question Icon: Use this when you want to ask the user a question. */ 
		ALERT_QUESTION = 2,
			/** Tip Icon:      Use this when you want to give the user a tip for something. */ 
		ALERT_TIP = 3,
			/** Error Icon:    Use this when something went wrong. */
		ALERT_ERROR = 4
	}; 

	typedef std::function<void( int )> ButtonHandler;
 
public:
    Alert( const String& cTitle, const String& cText, int nFlags, ... );
    Alert( const String& cTitle, const String& cText, Bitmap* pcBitmap, int nFlags, ... ); 
    Alert( const String& cTitle, const String& cText, alert_icon nAlertNum, int nFlags, ...);
    Alert( const String& cTitle,View*);
   ~Alert();

	/** Bold text above the message.  Empty (the default) shows none. */
	void	SetHeading( const String& cHeading );
	const String& GetHeading() const;

	/** The number of buttons, and button nIndex (NULL past the end). */
	int		GetButtonCount() const;
	Button*	GetButton( int nIndex ) const;
	/** Button::STYLE_DESTRUCTIVE for a button that deletes, and so on. */
	void	SetButtonStyle( int nIndex, Button::Style eStyle );
	/** The button Enter presses, drawn with the accent.  The last one by default. */
	void	SetDefaultButton( int nIndex );
	using Window::SetDefaultButton;
	/** The button Escape presses.  The first one by default; -1 for none. */
	void	SetCancelButton( int nIndex );

	/** Call fnHandler with the index of the button that closes the alert. */
	HandlerId	on_button( ButtonHandler fnHandler );
	/** Remove a handler added with on_button(). */
	bool	remove_handler( HandlerId nId );

	virtual void	HandleMessage( Message* pcMessage );
	int  Go();
	void Go( Invoker* pcInvoker );
private:
    Alert& operator=( const Alert& );
    Alert( const Alert& );

	class Private;
	Private *m;
};


class ProgressView : public View
{
public:
    ProgressView( const Rect& cFrame, bool bCanSkip );
    virtual ~ProgressView();

    void	Layout( const Rect& cBounds );

    virtual void	Paint( const Rect& cUpdateRect );
    virtual void	FrameSized( const Point& cDelta );
  
private:
    ProgressView& operator=( const ProgressView& );
    ProgressView( const ProgressView& );

    friend class ProgressRequester;
	class Private;
	Private *m;
};

class ProgressRequester : public Window
{
public:
    enum { IDC_CANCEL = 1, IDC_SKIP };
  
    ProgressRequester( const Rect& cFrame, const String& cName, const String& cTitle, bool bCanSkip );
    virtual ~ProgressRequester();

    virtual void	HandleMessage( Message* pcMessage );
  
    void SetPathName( const String& cString );
    void SetFileName( const String& cString );

    bool DoCancel() const;
    bool DoSkip();

private:
    ProgressRequester& operator=( const ProgressRequester& );
    ProgressRequester( const ProgressRequester& );

	class Private;
	Private *m;
};

}
#endif // __F_GUI_REQUESTERS_H__
