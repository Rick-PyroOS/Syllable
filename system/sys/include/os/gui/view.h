/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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

#ifndef	__F_GUI_VIEW_H__
#define	__F_GUI_VIEW_H__

/** \file gui/view.h
 * \par Description:
 *	Declaration of the os::View class
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

#include <atheos/types.h>
#include <util/string.h>
#include <util/handler.h>
#include <util/shortcutkey.h>
#include <gui/guidefines.h>
#include <gui/gfxtypes.h>
#include <gui/geometry.h>
#include <gui/region.h>
#include <gui/colors.h>		// the palette, here before it had its own header
#include <gui/viewflags.h>
#include <gui/viewstyle.h>
#include <gui/viewevents.h>
#include <gui/layout.h>
#include <graphics/graphics.h>

namespace os
{

class Bitmap;
class Font;
class Message;
class ScrollBar;
class View;
class Window;
struct font_height;

/** Makes the content of a view's tooltip each time it is shown (it is
 *  deleted when the tip hides).  See View::SetToolTip(). */
typedef std::function<View*()> ToolTipFactory;

/** \brief Tab order allocation
 * \ingroup gui
 * \sa os::View::SetTabOrder
 *****************************************************************************/
enum tab_order
{
	NO_TAB_ORDER = -1,
	NEXT_TAB_ORDER = -2
};

/** The Edit menu's commands, for the focused view (View::DoEditCommand()). */
enum edit_command
{
	EDIT_UNDO,
	EDIT_REDO,
	EDIT_CUT,
	EDIT_COPY,
	EDIT_PASTE,
	EDIT_DELETE,
	EDIT_SELECT_ALL
};

/** Base class for all GUI components.
 * \ingroup gui
 *
 * A View is a rectangle of a window that draws itself and takes input.
 * Views are added to a window, or to another view, to make a tree; each
 * lives in its parent's coordinate system, and is clipped to it.
 *
 * To draw, subclass View and override Paint( const Rect&, graphics::Graphics& ):
 * it is called with the area to redraw and a Graphics to draw with (pens,
 * fills, gradients, text layouts, bitmaps and SVG, drawn by cairo in the
 * appserver).  Controls draw through graphics::ControlLook so they follow
 * the theme.  The default Paint() fills the area with the theme's window
 * background (ControlLook::DrawBackground()), unless the view has
 * WID_TRANSPARENT and so shows its parent through.
 *
 * Input comes to the view under the mouse, and keys to the focused view in
 * the active window: override MouseDown(), KeyDown() and the rest, or add
 * handlers with on_mouse_down(), on_key_down() and the other on_*() calls.
 *
 *  \sa os::Window, os::Handler, \ref os::view_flags
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

class View : public Handler
{
public:
    View( const Rect& cFrame, const String& cTitle,
	  uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
	  uint32 nFlags = WID_WILL_DRAW | WID_CLEAR_BACKGROUND );
	
    virtual ~View();


      // Hook functions
    virtual void	AttachedToWindow();
    virtual void	AllAttached();
    virtual void	DetachedFromWindow();
    virtual void	AllDetached();
    virtual void	Activated( bool bIsActive );
    virtual void	WindowActivated( bool bIsActive );

    virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void	MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
    virtual void	KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void	KeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers );

    virtual void	FrameMoved( const Point& cDelta );
    virtual void	FrameSized( const Point& cDelta );
    virtual void	FontChanged( Font* pcNewFont );
  
    virtual Point	GetPreferredSize( bool bLargest ) const;

      // Layout (gui/layout.h).  What a layout may make this view: the
      // defaults are its own layout's sizes if it has one (SetLayout()),
      // else GetPreferredSize( false ) as the minimum and
      // GetPreferredSize( true ) as the maximum.  A control whose maximum is
      // its preferred size (a button) overrides GetMaxSize().
    virtual Point	GetMinSize() const;
    virtual Point	GetMaxSize() const;
      // How it sits in more space than its maximum: left, centred down by default
    virtual LayoutAlignment GetDefaultAlignment() const;
      // Wrapping text: its height depends on its width
    virtual bool	HasHeightForWidth() const;
    virtual void	GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred ) const;

    virtual void	WheelMoved( const Point& cDelta );

    /** Do an Edit menu command (the window's standard Edit menu sends
     *  them to the focused view, then to its parents until one does it).
     * \return true if the view did it; the default does nothing. */
    virtual bool	DoEditCommand( edit_command eCommand );
private:
    // The pre-cairo Paint( const Rect& ) is gone; override
    // Paint( const Rect&, graphics::Graphics& ).  Declared final so an old
    // override fails to compile rather than silently never being called.
    virtual void	Paint( const Rect& cUpdateRect ) final;

    virtual void	__VW_reserved2__();
    virtual void	__VW_reserved3__();
public:
      // End of hook functions

    virtual void	AddChild( View* pcView, bool bAssignTabOrder = false );
    void 		RemoveChild( View* pcChild );
    void		RemoveThis();
    View*		GetChildAt( const Point& cPos ) const;
    View*		GetChildAt( int nIndex ) const;
    View*		GetParent() const;
    ScrollBar*		GetVScrollBar() const;
    ScrollBar*		GetHScrollBar() const;
	void			SetToolTip(const os::String& t);
	void			SetToolTip(const os::String& cText, tooltip_placement ePlacement);
	void			SetToolTip(ToolTipFactory fnContent, tooltip_placement ePlacement = TIP_AT_POINTER);
	os::String 		GetToolTip() const;
	void			SetToolTipPlacement( tooltip_placement ePlacement );
	tooltip_placement	GetToolTipPlacement() const;
	void			SetToolTipStyle( tooltip_style eStyle );
	tooltip_style	GetToolTipStyle() const;

    Window*		GetWindow() const { return( (Window*)GetLooper() ); }
    String		GetTitle() const;

    virtual int		GetTabOrder() const;
    virtual void	SetTabOrder( int nOrder = NEXT_TAB_ORDER );

	virtual const ShortcutKey& GetShortcut() const;
	virtual void SetShortcut( const ShortcutKey& cShortcut );
	virtual void SetShortcutFromLabel( const String& cLabel );

    uint32		GetQualifiers() const;
    void		GetMouse( Point* pcPosition, uint32* pnButtons ) const;
    void		SetMousePos( const Point& cPosition );

    void		BeginDrag( Message* pcData, const Point& cOffset, const Bitmap* pcBitmap,
				   Handler* pcReplyTarget = NULL );
    void		BeginDrag( Message* pcData, const Point& cOffset, const Rect& cBounds,
				   Handler* pcReplyTarget = NULL );
  
    void		SetFlags( uint32 nFlags );
    uint32		GetFlags( uint32 nMask = ~0L )	const;

    void		SetResizeMask( uint32 nFlags );
    uint32		GetResizeMask()	const;

      // Layout: sizes and alignment that win over the view's own (in a
      // Layout or a LayoutNode); SIZE_UNSET in x or y leaves that one
    void		SetExplicitMinSize( const Point& cSize );
    void		SetExplicitMaxSize( const Point& cSize );
    void		SetExplicitPreferredSize( const Point& cSize );
    void		SetExplicitAlignment( const LayoutAlignment& cAlignment );
      // The sizes a layout uses: the explicit ones, else the view's,
      // min <= preferred <= max
    Point		GetLayoutMinSize() const;
    Point		GetLayoutMaxSize() const;
    Point		GetLayoutPreferredSize() const;
    LayoutAlignment	GetLayoutAlignment() const;
      // The layout of the children (owned; the old one is deleted).  It
      // lays them out in the bounds whenever the view is sized.
    void		SetLayout( Layout* pcLayout );
    Layout*		GetLayout() const;
      // The view's sizes have changed (its label, its font): the layout it
      // is in, and its own, lay out again.  Controls call it themselves.
    void		InvalidateLayout();

      // Per-view style (gui/viewstyle.h): this view's colours and corner
      // radius in place of the theme's.  Each setter repaints the view.
    void		SetStyleColour( style_role eRole, const Color32_s& sColour, style_state eState = STYLE_NORMAL );
    void		ClearStyleColour( style_role eRole, style_state eState = STYLE_NORMAL );
    bool		GetStyleColour( style_role eRole, style_state eState, Color32_s* psColour ) const;
    void		ClearStyle();	///< Every colour, the radius and the class
    void		SetCornerRadius( float vRadius );	///< All four; RADIUS_THEME or RADIUS_PILL too
    void		SetCornerRadii( float vTopLeft, float vTopRight, float vBottomRight, float vBottomLeft );
    float		GetCornerRadius( view_corner eCorner = CORNER_TOP_LEFT ) const;	///< RADIUS_THEME if not set
    void		SetStyleClass( const String& cClass );	///< A class in the theme or the application's style file
    String		GetStyleClass() const;
    bool		HasStyle() const;	///< Anything set at all
    
    void		Show( bool bVisible = true );
    void		Hide() { Show( false ); }
    bool		IsVisible() const;
    virtual void	MakeFocus( bool bFocus = true );
    virtual bool	HasFocus() const;

    Rect		GetFrame() const;
    Rect		GetBounds() const;
    Rect		GetNormalizedBounds() const;
    float		Width() const;
    float		Height() const;
    Point		GetLeftTop() const;

    virtual void	SetFrame( const Rect& cRect, bool bNotifyServer = true );
    virtual void	MoveBy( const Point& cDelta );
    virtual void	MoveBy( float vDeltaX, float vDeltaY );
    virtual void	MoveTo( const Point& cPos );
    virtual void	MoveTo( float x, float y );
    void		CenterInParent();

    virtual void	ResizeBy( const Point& cDelta );
    virtual void	ResizeBy( float vDeltaW, float vDeltaH );
    virtual void	ResizeTo( const Point& cSize );
    virtual void	ResizeTo( float W, float H );

    void 		SetShapeRegion( const Region& cReg );
    void		ClearShapeRegion();
    
    virtual int		ToggleDepth();
      // Coordinates: from this view to its parent, its window (the top
      // view) or the screen, and back; or straight to another view of the
      // same window.  Each space takes a Point or a Rect.
    Point		ConvertTo( coord_space eSpace, const Point& cPoint ) const;
    Rect		ConvertTo( coord_space eSpace, const Rect& cRect ) const;
    Point		ConvertFrom( coord_space eSpace, const Point& cPoint ) const;
    Rect		ConvertFrom( coord_space eSpace, const Rect& cRect ) const;
    Point		ConvertTo( const View* pcOther, const Point& cPoint ) const;
    Rect		ConvertTo( const View* pcOther, const Rect& cRect ) const;

      // The older names: each is ConvertTo() or ConvertFrom() with its space.
    Point		ConvertToParent( const Point& cPoint ) const	{ return ConvertTo( COORD_PARENT, cPoint ); }
    Rect		ConvertToParent( const Rect& cRect ) const	{ return ConvertTo( COORD_PARENT, cRect ); }
    Point		ConvertFromParent( const Point& cPoint ) const	{ return ConvertFrom( COORD_PARENT, cPoint ); }
    Rect		ConvertFromParent( const Rect& cRect ) const	{ return ConvertFrom( COORD_PARENT, cRect ); }
    Point		ConvertToWindow( const Point& cPoint ) const	{ return ConvertTo( COORD_WINDOW, cPoint ); }
    Rect		ConvertToWindow( const Rect& cRect ) const	{ return ConvertTo( COORD_WINDOW, cRect ); }
    Point		ConvertFromWindow( const Point& cPoint ) const	{ return ConvertFrom( COORD_WINDOW, cPoint ); }
    Rect		ConvertFromWindow( const Rect& cRect ) const	{ return ConvertFrom( COORD_WINDOW, cRect ); }
    Point		ConvertToScreen( const Point& cPoint ) const	{ return ConvertTo( COORD_SCREEN, cPoint ); }
    Rect		ConvertToScreen( const Rect& cRect ) const	{ return ConvertTo( COORD_SCREEN, cRect ); }
    Point		ConvertFromScreen( const Point& cPoint ) const	{ return ConvertFrom( COORD_SCREEN, cPoint ); }
    Rect		ConvertFromScreen( const Rect& cRect ) const	{ return ConvertFrom( COORD_SCREEN, cRect ); }
    void		ConvertToParent( Point* pcPoint ) const		{ *pcPoint = ConvertTo( COORD_PARENT, *pcPoint ); }
    void		ConvertToParent( Rect* pcRect ) const		{ *pcRect = ConvertTo( COORD_PARENT, *pcRect ); }
    void		ConvertFromParent( Point* pcPoint ) const	{ *pcPoint = ConvertFrom( COORD_PARENT, *pcPoint ); }
    void		ConvertFromParent( Rect* pcRect ) const		{ *pcRect = ConvertFrom( COORD_PARENT, *pcRect ); }
    void		ConvertToWindow( Point* pcPoint ) const		{ *pcPoint = ConvertTo( COORD_WINDOW, *pcPoint ); }
    void		ConvertToWindow( Rect* pcRect ) const		{ *pcRect = ConvertTo( COORD_WINDOW, *pcRect ); }
    void		ConvertFromWindow( Point* pcPoint ) const	{ *pcPoint = ConvertFrom( COORD_WINDOW, *pcPoint ); }
    void		ConvertFromWindow( Rect* pcRect ) const		{ *pcRect = ConvertFrom( COORD_WINDOW, *pcRect ); }
    void		ConvertToScreen( Point* pcPoint ) const		{ *pcPoint = ConvertTo( COORD_SCREEN, *pcPoint ); }
    void		ConvertToScreen( Rect* pcRect ) const		{ *pcRect = ConvertTo( COORD_SCREEN, *pcRect ); }
    void		ConvertFromScreen( Point* pcPoint ) const	{ *pcPoint = ConvertFrom( COORD_SCREEN, *pcPoint ); }
    void		ConvertFromScreen( Rect* pcRect ) const		{ *pcRect = ConvertFrom( COORD_SCREEN, *pcRect ); }

    void		Invalidate( const Rect&	cRect, bool bRecurse = false );
    void		Invalidate( bool bRecurse = false );

    void		Flush();
    void		Sync();

    void		SetFont( Font* pcFont );
    Font*		GetFont() const;

    void		SetFgColor( int nRed, int nGreen, int nBlue, int nAlpha = 255 );
    void		SetFgColor( Color32_s sColor );
    Color32_s		GetFgColor() const;

    void		SetBgColor( int nRed, int nGreen, int nBlue, int nAlpha = 255 );
    void		SetBgColor( Color32_s sColor );
    Color32_s		GetBgColor() const;

    void		SetEraseColor( int nRed, int nGreen, int nBlue, int nAlpha = 255 );
    void		SetEraseColor( Color32_s sColor );
    Color32_s		GetEraseColor() const;

    virtual void	ScrollBy( const Point& cDelta );
    virtual void	ScrollBy( float vDeltaX, float vDeltaY ) { ScrollBy( Point( vDeltaX, vDeltaY ) );	}
    virtual void	ScrollTo( Point cTopLeft );
    virtual void	ScrollTo( float x, float y )		 { ScrollTo( Point( x, y ) );	}
    Point		GetScrollOffset() const;
    void		ScrollRect( const Rect& cSrcRect, const Rect& cDstRect );

      // Text as Paint( const Rect&, graphics::Graphics& ) draws it: laid out
      // by Pango in the UI font, or in cFont.  bAccel reads "_" as the
      // keyboard accelerator mark, as labels do; vWidth >= 0 wraps at that
      // width.  The same arguments as graphics::MeasureText().
    Point		MeasureText( const String& cText, bool bAccel = true, double vWidth = -1.0 ) const;
    Point		MeasureText( const String& cText, const graphics::GFont& cFont, bool bAccel = true, double vWidth = -1.0 ) const;
    void		GetFontMetrics( font_height* psHeight ) const;
    void		GetFontMetrics( const graphics::GFont& cFont, font_height* psHeight ) const;
  

      // Lambda event handlers (gui/viewevents.h).  Each runs before the
      // matching virtual; a handler that calls Accept() on the event stops
      // the virtual, and so the bubbling to the parent.  Register with the
      // window locked (or before the view is attached).
    HandlerId		on_mouse_down( MouseHandler cHandler );
    HandlerId		on_mouse_up( MouseHandler cHandler );
    HandlerId		on_mouse_move( MouseHandler cHandler );
    HandlerId       on_mouse_enter(MouseHandler cHandler);
    HandlerId       on_mouse_exit(MouseHandler cHandler);
    HandlerId       on_mouse_click(MouseHandler cHandler);
    HandlerId       on_mouse_double_click(MouseHandler cHandler);
    HandlerId       on_right_click(MouseHandler cHandler);

    HandlerId		on_wheel( MouseHandler cHandler );
    HandlerId		on_key_down( KeyHandler cHandler );
    HandlerId		on_key_up( KeyHandler cHandler );
    HandlerId		on_focus_changed( FocusHandler cHandler );
    bool		remove_handler( HandlerId nId );
    void		remove_all_handlers();
private:
    friend class Window;
    friend class Layout;
    friend class ScrollBar;
    void		_DoLayout();
    void		_LeaveParentLayout();
    friend class Font;

    View& operator=( const View& );
    View( const View& );

    static int	s_nNextTabOrder;
  
    void	_LinkChild( View* pcChild, bool bTopmost );  // Add a view to the child list
    void	_UnlinkChild( View* pcChild );		   // Remove a view from the child list
    void	_Attached( Window* pcFrame, View* pcParent, int hHandle, int nHideCount );
    void	_Detached( bool bFirst, int nHideCount );
    void 	_IncHideCount( bool bVisible );
    int		_GetHandle() const;

    void	_SetMouseMoveRun( int nValue );
    int		_GetMouseMoveRun() const;

    void	_SetMouseMode( int nMode );
    int		_GetMouseMode() const;

    void	_SetHScrollBar( ScrollBar* pcScrollBar );
    void	_SetVScrollBar( ScrollBar* pcScrollBar );

    void	_BeginUpdate();
    void	_EndUpdate();
    
    void	_ParentSized( const Point& cDelta );
    void	_WindowActivated( bool bIsActive );

      // Run the lambda handlers, then the virtual unless one accepted it
    void	_DeliverMouseDown( const Point& cPosition, uint32 nButton );
    void	_DeliverMouseUp( const Point& cPosition, uint32 nButton, Message* pcData );
    void	_DeliverMouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData );
    void	_ToolTipMouse( const Point& cPosition, int nCode );
    void	_CancelToolTip();
    void	_DeliverWheel( const Point& cDelta );
    void	_DeliverKeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    void	_DeliverKeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    void	_DeliverFocusChanged( bool bFocused );
    void	_FillEvent( ViewEvent* psEvent ) const;
    void	_ReleaseFont();
    void	_ConstrictRectangle( Rect* pcRect, const Point& cOffset );

    class Private;
    Private* m;
};

} // end of namespace

#endif	// __F_GUI_VIEW_H__
