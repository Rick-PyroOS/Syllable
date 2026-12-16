#ifndef __NOTIFICATION__H__
#define __NOTIFICATION__H__

#include <atheos/types.h>
#include <syllable/inttypes.h>
#include <util/string.h>

namespace os
{
class Notification
{
public:
	enum Urgency {
		INFO,		///< Something to know
		SUCCESS,	///< Something finished well
		WARNING,	///< Something may go wrong
		ERROR		///< Something went wrong
	};


	struct ActivityInfo{
		os::String name;
		os::String image;
		os::String summary;
		os::String body;
		Urgency urgency;
		int32 timeout;
	};

	/** \brief What a toast shows: a plain struct, copied by ToastStack::Show().
	 * \ingroup gui
	 *****************************************************************************/
	struct ToastInfo
	{

		/** The icon, at most one of the three (the first set is used).  An
		 *  SVG is drawn in the text colour; it is reference counted, so hold it
		 *  with a deleter that releases it:
		 *  std::shared_ptr<graphics::SVGImage>( p, []( graphics::SVGImage* p ) { p->Release(); } ).
		 *  None: the look's icon for eKind */
		std::shared_ptr<Image> pcImage;
		std::shared_ptr<Bitmap> pcBitmap;
		std::shared_ptr<graphics::SVGImage> pcSVG;
		String cTitle;
		/** Wraps, at most MAX_BODY_LINES lines, then an ellipsis */
		String cBody;
		/** Shown beside the title ("now", "2 min ago", "12:40"); empty: none */
		String cTimestamp;
		/** Buttons along the bottom, at most MAX_ACTIONS: on_action() says
		 *  which (0 is the first) */
		std::vector<String> cActions;
		/** A progress bar under the body, 0 to 1; below 0: none */
		float vProgress;
		/** Milliseconds before it goes by itself (the time stops while the
		 *  pointer is on it); 0: it stays until closed */
		int nTimeout;
		/** Has a close button */
		bool bClosable;

		ToastInfo() : eKind( os::Notification::Urgency::INFO ), vProgress( -1.0f ), nTimeout( 5000 ), bClosable( true ) {}

		static const int MAX_ACTIONS = 2;
		static const int MAX_BODY_LINES = 3;
	};

	struct OSDInterface{

	};
public:
	Notification();


	class Toast
	{
	public:
		static status_t error(const ToastInfo&);
		static status_t warning(const ToastInfo&);
		static status_t info(const ToastInfo&);
		static status_t notify(const ToastInfo&, Urgency eUrgency );
	};

	class OSD
	{
	public:
		static status_t post(const OSDInterface&);
	};

	class Activity
	{
	public:
		static status_t message(const ActivityInterface&);
	};

private:
	class Private;
	Private* m;
};
}

#endif
