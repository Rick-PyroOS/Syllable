#include <gui/imageview.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

using namespace os;

/** \internal */
class ImageView::Private
{
      public:

	Private()
	{
		m_pcImage = NULL;
	}

	~Private()
	{
		/* The user is responsible for deleting */
	}

	Image *m_pcImage;
	uint32 m_nMode;
};

/** Constructor
 * \par 	Description:
 * \param	cFrame The frame rectangle in the parents coordinate system.
 * \param	pzName The logical name of the view. This parameter is newer
 *	   	rendered anywhere, but is passed to the Handler::Handler()
 *		constructor to identify the view.
 * \param	pcImage The Image object to display.
 * \param	eMode Specifies how to render the Image (TILE, STRETCH, NORMAL).
 * \param	nResizeMask Flags defining how the views frame rectangle is
 *		affected if the parent view is resized.
 * \param	nFlags Various flags to control the views behavour.
 * \sa os::Image, os::View
 * \author Henrik Isaksson (henrik@boing.nu)
 *****************************************************************************/
ImageView::ImageView( Rect cFrame, const String& cName, Image * pcImage, ImageMode eMode, uint32 nResizeMask, uint32 nFlags )
:View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
	m->m_pcImage = pcImage;
	m->m_nMode = eMode;
}

ImageView::~ImageView()
{
	delete m;
}


// The image in the view's bounds, as the view's mode says
static void draw_image( Image* pcImage, uint32 nMode, const Rect& cBounds, graphics::Graphics& cGraphics )
{
	const Point cImgSize( pcImage->GetSize() );

	if( cImgSize.x < 1.0f || cImgSize.y < 1.0f )
		return;

	// The bitmap's alpha always blends (cairo's OVER); ALPHA no longer
	// changes how it is drawn
	if( nMode & ImageView::TILE )
	{
		for( float y = cBounds.top; y <= cBounds.bottom; y += cImgSize.y )
			for( float x = cBounds.left; x <= cBounds.right; x += cImgSize.x )
				pcImage->Draw( Point( x, y ), cGraphics );
	}
	else if( nMode & ImageView::STRETCH )
		pcImage->Draw( pcImage->GetBounds(), cBounds, cGraphics );
	else
		pcImage->Draw( Point( 0, 0 ), cGraphics );
}

void ImageView::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	// An opaque view fills its frame (View's Paint()); a WID_TRANSPARENT one
	// lets its parent show round (and through) the image
	View::Paint( cUpdateRect, cGraphics );

	if( m->m_pcImage )
		draw_image( m->m_pcImage, m->m_nMode, GetBounds(), cGraphics );
}

/** Returns size for automatic layout
 * \par 	Description:
 *		This method is used by LayoutNode classes to calculate the
 *		size of the object. You can override this method to get a
 *		fixed-size ImageView.
 * \param	bLargest Tells whether the smallest (normal) size is requested,
 *		or the largest possible size.
 * \retval	Returns the the Image size if bLargest is false, otherwise
 *		it returns Point( COORD_MAX, COORD_MAX ).
 * \sa os::View, os::LayoutNode, os::LayoutView
 * \author Henrik Isaksson (henrik@boing.nu)
 *****************************************************************************/
Point ImageView::GetPreferredSize( bool bLargest ) const
{
	if( !m->m_pcImage )
	{
		return Point( 1.0, 1.0 );
	}
	if( m->m_nMode & FIXED_SIZE )
	{
		return m->m_pcImage->GetSize();
	}
	else
	{
		if( bLargest )
			return Point( COORD_MAX, COORD_MAX );
		else
			return m->m_pcImage->GetSize();
	}
}

void ImageView::SetImage( Image * pcImage )
{
	m->m_pcImage = pcImage;
	Invalidate();
}

Image *ImageView::GetImage( void ) const
{
	return m->m_pcImage;
}

/** Refresh image
 * \par 	Description:
 *		This method is intended for use with double buffered animation. Call
 *		Refresh() after changing the attached image. The difference between
 *		this method and Invalidate(), is that this method will not clear the
 *		background.
 * \note Refresh() does not work with transparent bitmaps.
 * \sa os::Image, os::View
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
void ImageView::Refresh()
{
	if( !m->m_pcImage || GetWindow() == NULL )
		return;

	// Draw the image now, without clearing the background first
	graphics::GraphicsView cGraphics( this );
	cGraphics.BeginUpdate();
	draw_image( m->m_pcImage, m->m_nMode, GetBounds(), cGraphics );
	cGraphics.EndUpdate();
	Flush();
}

void ImageView::__IV_reserved1__() {}
void ImageView::__IV_reserved2__() {}
void ImageView::__IV_reserved3__() {}
void ImageView::__IV_reserved4__() {}
void ImageView::__IV_reserved5__() {}


