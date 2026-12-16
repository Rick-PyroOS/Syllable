#ifndef __NOTIFICATION__H__
#define __NOTIFICATION__H__

#include <atheos/types.h>
#include <syllable/inttypes.h>
#include <util/string.h>
#include <gui/image.h>
#include <gui/bitmap.h>
#include <graphics/svgimage.h>
#include <util/string.h>

namespace notification
{
    class Notification{
    public:

        enum Urgency {
            INFO,		///< Something to know
            SUCCESS,	///< Something finished well
            WARNING,	///< Something may go wrong
            ERROR		///< Something went wrong
        };


        /** \brief What the on-screen display shows: a plain struct.
         * \ingroup gui
         *****************************************************************************/
        struct OSDInfo
        {
            /** What it is about ("volume", "brightness", "capslock"): showing
             *  the same kind again while it is up updates it in place.  Empty:
             *  every Show() replaces */
            os::String cKind;
            /** The large icon, at most one of the three (the first set is used);
             *  an SVG is drawn in the text colour (held as in ToastInfo, with a
             *  deleter that Release()s it).  None: no icon */
            std::shared_ptr<graphics::SVGImage> pcSVG;
            std::shared_ptr<os::Bitmap> pcBitmap;
            std::shared_ptr<os::Image> pcImage;
            /** Under the icon; empty: none */
            os::String cTitle;
            /** A level bar, 0 to 1 (clamped); below 0: none */
            float vLevel;
            /** The bar in this many blocks; 0: a smooth bar.  At most 50 */
            int nSegments;
            /** In place of the bar when there is no level ("Caps Lock on", "75%") */
            os::String cText;
            /** Milliseconds before it fades; 0: the OSD's default (1.5 s) */
            int nTimeout;

            OSDInfo() : vLevel( -1.0f ), nSegments( 0 ), nTimeout( 0 ) {}
        };

        struct ActivityInfo{
            os::String name;
            os::String image;
            os::String summary;
            os::String body;
            Urgency urgency;
            int32 timeout;
            std::shared_ptr<graphics::SVGImage> pcSVG;
            std::shared_ptr<os::Bitmap> pcBitmap;
            std::shared_ptr<os::Image> pcImage;
            ActivityInfo() {}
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
            std::shared_ptr<os::Image> pcImage;
            std::shared_ptr<os::Bitmap> pcBitmap;
            std::shared_ptr<graphics::SVGImage> pcSVG;
            os::String cTitle;
            /** Wraps, at most MAX_BODY_LINES lines, then an ellipsis */
            os::String cBody;
            /** Shown beside the title ("now", "2 min ago", "12:40"); empty: none */
            os::String cTimestamp;
            /** Buttons along the bottom, at most MAX_ACTIONS: on_action() says
         *  which (0 is the first) */
            std::vector<os::String> cActions;
            /** A progress bar under the body, 0 to 1; below 0: none */
            float vProgress;
            /** Milliseconds before it goes by itself (the time stops while the
         *  pointer is on it); 0: it stays until closed */
            int nTimeout;
            /** Has a close button */
            bool bClosable;

            ToastInfo() : vProgress( -1.0f ), nTimeout( 5000 ), bClosable( true ) {}

            static const int MAX_ACTIONS = 2;
            static const int MAX_BODY_LINES = 3;
        };

        public:
            Notification();
            static Notification* GetInstance();
            bool IsConnected();
        public:
            class Toast
            {
                public:
                    static status_t error(const ToastInfo&);
                    static status_t warning(const ToastInfo&);
                    static status_t info(const ToastInfo&);
                    static status_t success(const ToastInfo&);
                    static status_t notify(const ToastInfo&, Urgency eUrgency );
            };

            class OSD
            {
                public:
                    static status_t post(const OSDInfo&);
            };

            class Activity
            {
                public:
                    static status_t message(const ActivityInfo&);
            };

        private:
            status_t SendMessage(os::Message* );

        private:
            class Private;
            Private* m;
        private:
            static notification::Notification* m_pcInstance;
        private:
            friend class Toast;
            friend class OSD;
            friend class Activity;
    };
}

#endif
