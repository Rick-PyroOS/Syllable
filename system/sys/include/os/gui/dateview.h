#ifndef DATE_VIEW_H
#define DATE_VIEW_H

#include <gui/view.h>
#include <gui/layoutview.h>
#include <util/datetime.h>
#include <util/callbacklist.h>
#include <gui/button.h>
#include <util/message.h>
#include <gui/stringview.h>

#include <functional>

namespace os
{

/** A month and year with buttons to step through them.
 * \ingroup gui
 * \par Description:
 *	The month and year ("December 2026") as a heading, with buttons for
 *	the previous and next month and, further out, the previous and next
 *	year.  Stepping past December or January changes the year too.
 *
 *	Each change sends M_MONTH_CHANGED or M_YEAR_CHANGED to the message
 *	target, with the first of the month as "date", and calls the
 *	on_changed() handlers.
 *****************************************************************************/
class DateView : public os::LayoutView
{
public:
	typedef std::function<void( int nYear, int nMonth )> ChangeHandler;

	DateView(const os::DateTime&,os::Messenger* pcTarget=NULL);
	~DateView();
public:
	void AllAttached();
	void HandleMessage(os::Message*);

	int GetMonth() const;
	int GetYear() const;
	/** Show the month and year of cDate, without telling anyone. */
	void SetDate( const os::DateTime& cDate );
	void SetMessageTarget(os::Messenger*);

	/** Call fnHandler when the user steps to another month or year. */
	HandlerId on_changed( ChangeHandler fnHandler );
	/** Remove a handler added with on_changed() or one of View's on_*(). */
	bool remove_handler( HandlerId nId );

private:
	enum
	{
		M_MONTH_NEXT,
		M_MONTH_PREV,
		M_YEAR_NEXT,
		M_YEAR_PREV
	};	
private:
	class NavButton;
private:	
	class Private;
	Private* m;
	
private:	
	void _Layout();
	void _Step( int nMonths );
};
}

#endif
