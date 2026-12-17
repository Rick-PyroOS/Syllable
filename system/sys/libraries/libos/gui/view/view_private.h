/*  libos - os::View internals shared by the files in gui/view/
 *  (split out of view.cpp; see view.cpp for the copyright notice).
 */

#ifndef __F_LIBOS_GUI_VIEW_PRIVATE_H__
#define __F_LIBOS_GUI_VIEW_PRIVATE_H__

#include <memory>
#include <gui/view.h>
#include <gui/font.h>
#include <gui/tooltip.h>
#include <util/string.h>
#include <util/shortcutkey.h>

using namespace os;




class View::Private
{
public:
	int m_hViewHandle;	// Our bridge to the server

	View *m_pcTopChild;
	View *m_pcBottomChild;

	View *m_pcLowerSibling;
	View *m_pcHigherSibling;

	View *m_pcParent;

	ScrollBar *m_pcHScrollBar;
	ScrollBar *m_pcVScrollBar;
	// The tooltip: its text (for GetToolTip()), what makes its content, and
	// how it shows (in the application's one tip window, see ToolTip)
	String m_cToolTipText;
	ToolTipFactory m_fnToolTip;
	tooltip_placement m_eToolTipPlacement;
	tooltip_style m_eToolTipStyle;
	int32 m_nToolTipTimer;	// Shows the tip after the pointer rests on us; -1 for none
	Point m_cToolTipPointer;	// Where the pointer is, on the screen
	Rect m_cFrame;
	Point m_cScrollOffset;
	String m_cTitle;

	Color32_s m_sFgColor;
	Color32_s m_sBgColor;
	Color32_s m_sEraseColor;

	Font *m_pcFont;

	// Per-view style, made on first use (most views have none)
	struct Style
	{
		Style() : nSet( 0 ), cClass()
		{
			for( int i = 0; i < 4; ++i )
				avRadius[i] = RADIUS_THEME;
		}
		uint64 nSet;	// bit role * STYLE_STATE_COUNT + state: asColours[] holds a colour
		Color32_s asColours[STYLE_ROLE_COUNT * STYLE_STATE_COUNT];
		float avRadius[4];
		String cClass;
	};
	Style* m_pcStyle;

	int m_nBeginPaintCount;
	int __unused;

	uint32 m_nResizeMask;
	uint32 m_nFlags;
	int m_nHideCount;
	int m_nOwnHides;	// Show( false ) calls on this view not yet undone

	// Layout (view_layout.cpp)
	Layout* m_pcLayout;		// SetLayout(): lays out the children
	Point m_cExplicitMin, m_cExplicitMax, m_cExplicitPreferred;
	LayoutAlignment m_cExplicitAlignment;
	bool m_bExplicitAlignment;
	bool m_bLayoutValid;	// The children are where m_pcLayout puts them
	bool m_bInLayout;		// m_pcLayout is placing them
	int m_nMouseMoveRun;
	int m_nMouseMode;	/* Record wether the mouse was inside or outside
				 * the bounding box during the last mouse event */
	int m_nTabOrder;	// Sorting order for keyboard manouvering

	ShortcutKey	m_cKey;	// Keyboard shortcut

	// Lambda handlers (on_mouse_down() and the rest).  To add an event:
	// a CallbackList here, an on_*() that adds to it with _NextHandlerId(),
	// a line in remove_handler() and remove_all_handlers(), and a
	// _Deliver*() that Window calls instead of the virtual.
	CallbackList<const MouseEvent&> m_cMouseDownHandlers;
	CallbackList<const MouseEvent&> m_cClickHandlers;
	CallbackList<const MouseEvent&> m_cDoubleClickHandlers;
	CallbackList<const MouseEvent&> m_cRightClickHandlers;
	CallbackList<const MouseEvent&> m_cMouseUpHandlers;
	CallbackList<const MouseEvent&> m_cMouseMoveHandlers;
	CallbackList<const MouseEvent&> m_cMouseEnterHandlers;
	CallbackList<const MouseEvent&> m_cMouseExitHandlers;

	CallbackList<const MouseEvent&> m_cWheelHandlers;
	CallbackList<const KeyEvent&> m_cKeyDownHandlers;
	CallbackList<const KeyEvent&> m_cKeyUpHandlers;
	CallbackList<const FocusEvent&> m_cFocusHandlers;
	HandlerId m_nNextHandlerId;	// Unique across all the lists, so remove_handler() needs only the id
	std::shared_ptr<bool> m_pbAlive;	// False once ~View has started: a handler deleted the view

	HandlerId _NextHandlerId()
	{
		HandlerId nId = m_nNextHandlerId++;
		if( m_nNextHandlerId <= 0 )
			m_nNextHandlerId = 1;
		return nId;
	}
};
#endif // __F_LIBOS_GUI_VIEW_PRIVATE_H__
