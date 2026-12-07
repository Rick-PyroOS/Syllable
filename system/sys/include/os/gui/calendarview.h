#ifndef CALENDAR_VIEW_H
#define CALENDAR_VIEW_H

#include <gui/view.h>
#include <gui/tableview.h>
#include <gui/stringview.h>
#include <util/datetime.h>
#include <util/handler.h>
#include <util/message.h>
#include <gui/control.h>
#include <gui/layoutview.h>
#include <gui/dateview.h>
#include <gui/font.h>
#include <gui/guidefines.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
/** A month of days to pick a date from.
 * \ingroup gui
 * \par Description:
 *	A DateView to step through months and years, the days of the week,
 *	and the days of the month in a grid.  The chosen day is an accent
 *	circle, today has an accent ring.  Clicking a day chooses it: the
 *	target gets M_CALENDAR_DATE_INVOKED with the date as "date", and the
 *	on_date_invoked() handlers run.
 *****************************************************************************/
class CalendarView : public os::LayoutView
{
public:
	typedef std::function<void( const os::DateTime& )> DateHandler;

	CalendarView(const os::Rect&,const os::String& cName,os::Messenger* parent=NULL,const os::DateTime& cDate=os::DateTime::Now(), bool bShowDateView=false,uint32 nResizeMask = os::CF_FOLLOW_ALL, uint32 nFlags  = os::WID_WILL_DRAW | os::WID_CLEAR_BACKGROUND | os::WID_FULL_UPDATE_ON_RESIZE );
	~CalendarView();
	
	/** Fill in the days again (after the date or today changes). */
	void Update();
	
	/** Choose cDate and show its month, without telling anyone. */
	void SetDate(const os::DateTime& cDate);	
	/** The chosen date. */
	os::DateTime GetDate() const;
	
	/** Kept for older code: the look draws the frame now. */
	void _DrawRoundedFrame( View* view );

	/** Call fnHandler with the date when the user clicks a day. */
	HandlerId on_date_invoked( DateHandler fnHandler );
	/** Remove a handler added with on_date_invoked() or one of View's on_*(). */
	bool remove_handler( HandlerId nId );
	
	//LibSyllable functions
	void Paint(const os::Rect&);
	void Paint(const os::Rect&, graphics::Graphics& cGraphics);
	void HandleMessage(os::Message* pcMessage);
	void AllAttached();	

protected:
	class DayView;
	class DOWView;
	

private:
	void _Layout();
	void _Chosen( int nDay );

private:
	class Private;
	Private* m;
};
}

#endif

