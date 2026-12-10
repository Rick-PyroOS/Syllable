/*  Splitter class
 *  Copyright (C) 2002  Sebastien Keim
 *  Copyright (C) 2003 - 2005  Syllable Team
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

#ifndef	__F_GUI_SPLITTER_H__
#define	__F_GUI_SPLITTER_H__

/** \file gui/splitter.h
 * \par Description:
 *	Declaration of the os::Splitter class
 * \author Sebastien Keim (s.keim@laposte.net)
 *****************************************************************************/

#include <gui/guidefines.h>
#include <gui/view.h>
#include <util/callbacklist.h>

#include <functional>

namespace os_priv{
   class SplitterSeparator;
};

namespace os
{
/** Splitter View.
 * \ingroup gui
 *
 * Two views with a bar between them that the user drags to share the room.
 * HORIZONTAL puts the views side by side with an upright bar; VERTICAL
 * stacks them with a level bar.  The first view is at the left (or top).
 *
 * \par The bar
 *	Drawn by graphics::ControlLook::DrawSplitter(), as thick as
 *	ControlLook::GetSplitterThickness() says (SetSeparatorWidth() to
 *	change it), with the hover, drag and focus states.  Over the bar the
 *	pointer is a two-way arrow.
 *
 * \par Sizes
 *	The split is kept as a ratio of the free room: 0 gives the first view
 *	its smallest size, 1 the second.  Each view is no smaller than its
 *	preferred size or the limit SetSplitLimits() gives it.
 *
 * \par The user
 *	- Drags the bar.
 *	- Double-clicks it to collapse the collapsible view (the first, unless
 *	  SetCollapsible() names another or none) and again to bring it back.
 *	- With the bar focused (clicked, or tabbed to): the arrow keys nudge it
 *	  by 10 pixels (with Ctrl by 1), Home and End take it to the ends, and
 *	  Return or Space collapses and restores.
 *	Each change calls on_moved( ratio ) and SplitChanged().
 *	Alt with the arrow keys and the page keys is passed to the views.
 *
 * \author Sebastien Keim (s.keim@laposte.net)
 */
class Splitter : public View
{
public:
	typedef std::function<void( float )> MovedHandler;

	Splitter( const Rect &cFrame, const String &cTitle, View* pView1,
		View* pView2, orientation eOrientation = HORIZONTAL,
		uint32 nResizeMask = CF_FOLLOW_LEFT|CF_FOLLOW_TOP,
		uint32 nFlags = WID_WILL_DRAW|WID_CLEAR_BACKGROUND );
	virtual ~Splitter();

	/** Called after each change the user makes, not after SetSplitRatio() */
	virtual void SplitChanged();

	/** Where the bar goes: 0 to 1 of the free room */
	void SetSplitRatio( float vRatio );
	float GetSplitRatio() const;
	/** The smallest size of each view, along the split */
	void SetSplitLimits( float fMinSize1 = 0, float fMinSize2 = 0 );
	void SetOrientation( os::orientation eOrientation );
	os::orientation GetOrientation() const;
	View* SeparatorView() const;
	/** The first view's size along the split, in pixels */
	float GetSplitPosition() const;
	float GetSeparatorWidth() const;
	void  SetSeparatorWidth( float fWidth );
	void AdjustLayout();
	/** Move the bar by fValue pixels, within the limits */
	void SplitBy( float fValue );
	/** Make the first view fValue pixels, within the limits */
	void SplitTo( float fValue );

	/** Which view a double-click collapses: 1 the first, 2 the second,
	 *  0 neither */
	void SetCollapsible( int nView );
	int GetCollapsible() const;
	/** Collapse view nView (1 or 2) to nothing; Restore() brings it back
	 *  to where it was */
	void Collapse( int nView );
	void Restore();
	/** The collapsed view, or 0 */
	int GetCollapsed() const;
	/** What a double-click on the bar does: collapse the collapsible view,
	 *  or restore it; calls the handlers */
	void ToggleCollapse();

	/** Called with the new ratio after each change the user makes */
	HandlerId on_moved( MovedHandler fnHandler );
	bool remove_handler( HandlerId nId );

	// From View:
	virtual void MouseMove( const Point &cNewPos, int nCode, uint32 nButtons, Message *pcData );
	virtual void MouseUp( const Point &cPosition, uint32 nButtons, Message *pcData );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void FrameSized( const Point& cDelta );
	virtual os::Point GetPreferredSize( bool bLargest ) const;

private:
	virtual void	__SS_reserved1__();
	virtual void	__SS_reserved2__();
	virtual void	__SS_reserved3__();
	virtual void	__SS_reserved4__();
	virtual void	__SS_reserved5__();

private:
	Splitter& operator=( const Splitter& );
	Splitter( const Splitter& );

	void StartTracking( Point position );
	void _Track( const Point& cNewPos );
	void _UserMoved();

	friend class os_priv::SplitterSeparator;
	class Private;
	Private* m;
};

} //namespace os

#endif //ndef __F_GUI_SPLITTER_H__
