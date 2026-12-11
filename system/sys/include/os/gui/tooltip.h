#ifndef _F_GUI_TOOLTIP_H__
#define _F_GUI_TOOLTIP_H__

#include <gui/view.h>
#include <gui/window.h>
#include <util/string.h>
#include <gui/guidefines.h>

namespace os
{

/** A text tooltip's content: the text, wrapped, on the tip's card.
 *  View::SetToolTip( const String& ) shows one of these. */
class ToolTipView : public os::View
{
	public:
		ToolTipView(const os::Rect& cRect,const os::String& cName, const os::String& cText);

		void Paint(const os::Rect& cRect);
		void Paint(const os::Rect& cRect, graphics::Graphics& cGraphics);

		void SetToolTipBgColor(const Color32_s& sBgColor);
		void SetToolTipFgColor(const Color32_s& sFgColor);
		void SetText(const os::String& cText);
		os::String GetText() const;
		os::Point GetPreferredSize(bool b) const;
private:
	os::String m_cText;
	os::Color32_s m_sToolTipBgColor;
	os::Color32_s m_sToolTipFgColor;
	bool m_bCustomBg;	// SetToolTipBgColor() was called: fill with it, not the look's card
	bool m_bCustomFg;	// SetToolTipFgColor() was called
};

/** The application's tooltip window, shared by all its views.
 * \par Description:
 *	There is one tooltip window per application, made the first time a
 *	tip shows; os::View::SetToolTip() is how a view gets a tip.  These are
 *	the calls the views use, and the placement rules, which are public so
 *	they can be tested without a window.
 * \sa os::View::SetToolTip(), os::View::SetToolTipStyle()
 *****************************************************************************/
class ToolTip
{
public:
	/** Where a tip goes (see Place()). */
	struct Placement
	{
		Rect cFrame;			/**< The tip's frame on the screen, arrow included */
		tooltip_placement eSide;	/**< The side it went to (never TIP_AT_POINTER) */
		float vArrowPos;		/**< The arrow's point along that side, from cFrame's left (or top) */
	};

	static Placement Place( const Rect& cAnchor, const Point& cPointer, const Point& cSize,
				tooltip_placement eWanted, tooltip_style eStyle, const Rect& cScreen,
				float vGap = GAP, float vArrowMargin = 0.0f );

	static void Show( const View* pcOwner, const ToolTipFactory& fnContent, tooltip_placement ePlacement,
			  tooltip_style eStyle, const Rect& cAnchor, const Point& cPointer );
	static void Hide( const View* pcOwner = NULL );
	static void HideForWindow( const Window* pcWindow );
	static bool IsShown( const View* pcOwner = NULL );
	static Window* GetWindow();

	static const float GAP;		/**< Between a tip and the view (or pointer) it points at */
	static const float MAX_WIDTH;	/**< The widest a tip's content is made */
	static const float POINTER_HEIGHT;	/**< A TIP_AT_POINTER tip goes this far below the pointer */
	static const bigtime_t SHOW_DELAY;	/**< How long the pointer rests on a view before its tip shows */
	static const bigtime_t HIDE_DELAY;	/**< How long a tip stays */
private:
	ToolTip();
};
}
#endif
