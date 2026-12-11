#ifndef __F_GUI_IMAGEBUTTON_H__
#define __F_GUI_IMAGEBUTTON_H__

#include <gui/button.h>
#include <gui/window.h>
#include <gui/bitmap.h>
#include <gui/image.h>
#include <gui/font.h>
#include <storage/file.h>
#include <util/resources.h>
#include <storage/memfile.h>

namespace os
{

/** A Button with an image: kept for the code that uses it.
 * \ingroup gui
 * \par Description:
 *	Button draws icons itself now (Button::SetIcon()); ImageButton maps
 *	its old options onto that.  The text position says where the label
 *	goes relative to the image; without frames (bShowFrames false) or
 *	with bMouse (frames only on hover) it is a flat button; bShowText
 *	false hides the label.  New code should use Button.
 * \author	Rick Caudill
 *****************************************************************************/
class ImageButton : public Button
{
public:
    /** Where the label goes, relative to the image. */
    enum ImageButton_Position{
        IB_TEXT_RIGHT = 0x0001,		///< The label to the right of the image
        IB_TEXT_LEFT = 0x0002,		///< The label to the left of the image
        IB_TEXT_TOP  = 0x0003,		///< The label above the image
        IB_TEXT_BOTTOM = 0x0004		///< The label below the image
    };

public:
    ImageButton( Rect cFrame, const String& cName, const String& cLabel, Message *pcMessage, Image *pcBitmap, uint32 nTextPosition = ImageButton::IB_TEXT_BOTTOM, bool bShowFrames=false,bool bShowText=false, bool bMouse=false, uint32 nResizeMask = CF_FOLLOW_LEFT|CF_FOLLOW_TOP, uint32 nFlags=WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
    virtual ~ImageButton( );

    uint32 GetTextPosition( void ) const;
    void SetTextPosition( uint32 nTextPosition );

	void SetImage( StreamableIO* pcStream );
    void SetImage( Image* pcImage );

	Image *GetImage( void ) const;
    void ClearImage();

private:
    ImageButton( const ImageButton& );
    ImageButton& operator=( const ImageButton& );

    uint32 m_nTextPosition;
};

}

#endif // __F_GUI_IMAGEBUTTON_H__
