/*  libos - os::StackView, pages shown one at a time
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_STACKVIEW_H__
#define __F_GUI_STACKVIEW_H__

#include <gui/view.h>
#include <util/callbacklist.h>

namespace os
{

/** Pages, one shown at a time
 * \ingroup gui
 * \par Description:
 *	Holds views as pages, each the size of the stack, and shows one:
 *	the steps of a wizard, the panes of a preferences window.  A change
 *	of page can slide (the way nDirection says) or fade, with
 *	os::animate(), as the motion setting allows.
 * \par Example:
 * \code
 *	StackView* pcStack = new StackView( cFrame, "panes" );
 *	pcStack->AddPage( pcGeneral );
 *	pcStack->AddPage( pcAppearance );
 *	pcStack->ShowPage( 1, StackView::TRANSITION_SLIDE );
 * \endcode
 * \sa os::Wizard, os::TabView
 *****************************************************************************/
class StackView : public View
{
public:
	enum Transition { TRANSITION_NONE, TRANSITION_SLIDE, TRANSITION_FADE };

	StackView( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_ALL,
			   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	virtual ~StackView();

	/** Adds pcPage (owned) at the end; the first page is shown.
	 *  \return its index */
	int AddPage( View* pcPage );
	/** Takes page nIndex out (not deleted) */
	View* RemovePage( int nIndex );
	int GetPageCount() const;
	View* GetPage( int nIndex ) const;
	int IndexOf( const View* pcPage ) const;

	/** Shows page nIndex.  nDirection: 1 slides the new page in from the
	 *  right (forward), -1 from the left (back). */
	void ShowPage( int nIndex, Transition eTransition = TRANSITION_NONE, int nDirection = 1 );
	int GetCurrentPage() const;
	View* GetCurrentView() const;

	/** Called after the page changes: the old index (-1 for none) and the new */
	HandlerId on_page_changed( std::function<void( int nFrom, int nTo )> fnHandler );
	bool remove_handler( HandlerId nId );

	/** The largest page's */
	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void FrameSized( const Point& cDelta );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

private:
	StackView( const StackView& );
	StackView& operator=( const StackView& );
	void _FinishTransition();

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_STACKVIEW_H__
