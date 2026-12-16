/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 Syllable Team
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


#include <algorithm>
#include <stdio.h>
#include <assert.h>
#include <gui/desktop.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/action.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/graphics_image.h>
#include <graphics/fillstyle.h>
#include <graphics/shape.h>
#include <graphics/textmetrics.h>
#include <math.h>
#include <util/message.h>
#include <atheos/kernel.h>
#include <typeinfo>
#include <iostream>

#define MIN_ICON_MARGIN			16		// Always leave 16 pixels, even if there are no icons
#define ICON_TO_TEXT_SPACE		6		// Space between icon and text
#define TITLE_TO_SHORTCUT_SPACE	24		// Space between text and shortcut
#define H_ROW_SPACE				4		// Space to the left/right of text in a menu bar
#define STICKY_THRESHOLD		5.0f	// If mouse button is released outside a STICKY_THRESHOLD
										// pixels radius from where it was pressed, the menu enters
										// "sticky mode".

enum {
	IMG_STATE_NORMAL = 0,
	IMG_STATE_GRAY = 1,
	IMG_STATE_HIGHLIGHT = 2
};

namespace os
{
	class MenuWindow :public Window
	{
	   public:
		MenuWindow( const Rect& cFrame, Menu* pcMenu );
		 ~MenuWindow();

		void ShutDown()
		{
			if( m_pcMenu != NULL )
			{
				
				RemoveChild( m_pcMenu );
				m_pcMenu = NULL;
			}
			PostMessage( M_TERMINATE );
		}
	      private:
		  Menu* m_pcMenu;
	};
}

using namespace os;

Locker Menu::s_cMutex( "menu_mutex" );

/************************beginning of private classes************************/
class Menu::Private
{
public:
	Private():m_cMutex( "menu_mutex" )
	{
			m_bIsTracking = false;
			m_cItemBorders = Rect( 3, 2, 3, 2 );	// a bar's; a column menu sets its own below
			m_eLayout = os::ITEMS_IN_COLUMN;
			m_pcWindow = NULL;
			m_pcFirstItem = NULL;
			m_nItemCount = 0;
			m_bHasOpenChilds = false;
			m_bCloseOnMouseUp = false;
			m_hTrackPort = -1;
			m_bEnabled = true;
			m_bIsRootMenu = true;
	}
	
	~Private()
	{
		for( size_t i = 0; i < m_cOwnedActions.size(); ++i )
			delete m_cOwnedActions[i];
	}
	std::vector<Action*> m_cOwnedActions;	// AddAction( label, ... )'s
	
	String 			m_cTitle;
	Message 		m_cCloseMsg;
	Messenger 		m_cCloseMsgTarget;
	Locker 			m_cMutex;
    port_id	  		m_hTrackPort;
    MenuWindow*	  	m_pcWindow;
    bool			m_bIsRootMenu;
    Menu*	  		m_pcRoot;
    MenuItem*	  	m_pcFirstItem;
    int		  		m_nItemCount;
    MenuLayout_e  	m_eLayout;
    Point	  		m_cSize;
	Rect	  		m_cItemBorders;
	Point			m_cMouseHitPos;
    
    bool	  		m_bIsTracking;
    bool	  		m_bHasOpenChilds;
    bool	  		m_bCloseOnMouseUp;
    bool			m_bEnabled;

	
	float			m_vColumnWidths[5];	// with std::vector we could have many more columns
};

class MenuItem::Private
{
public:
	Private()
	{
		m_pcNext = NULL;
		m_pcSuperMenu = NULL;
		m_pcSubMenu = NULL;
		m_bIsHighlighted = false;
		m_bIsEnabled = true;
		m_pcMenuWindow = NULL;
		m_pcImage[ 0 ] = NULL;
		m_pcImage[ 1 ] = NULL;
		m_pcImage[ 2 ] = NULL;
		m_bIsSelectable = true;
		m_pcAction = NULL;
	}
	
	~Private()
	{
		if( m_pcSubMenu )
			delete m_pcSubMenu;
		FreeImages();
	}

	void FreeImages()
	{
		int i;
		for( i = 0; i < 3; i++ ) {
			if( m_pcImage[ i ] ) {
				delete m_pcImage[ i ];
				m_pcImage[ i ] = NULL;
			}
		}
	}

	Image* GetImage( int nState )
	{
		if( !m_pcImage[ nState ] && nState > 0 ) {		
			/* Note: This is not a good method, since it will only work on Bitmaps. */
			/* We have to add some method to Image for copying Images of unknown type! */
			if( m_pcImage[ 0 ] && ( typeid( *m_pcImage[ 0 ] ) == typeid( BitmapImage ) ) )
			{
				m_pcImage[ nState ] = new BitmapImage( *( dynamic_cast < BitmapImage * >( m_pcImage[ 0 ] ) ) );
				
				if( m_pcImage[ nState ] ) {
					switch( nState )
					{
						case IMG_STATE_GRAY:
							m_pcImage[ nState ]->ApplyFilter( Image::F_GRAY );
							break;
						case IMG_STATE_HIGHLIGHT:		
							m_pcImage[ nState ]->ApplyFilter( Image::F_HIGHLIGHT );
							break;
					}
				}
			}
		}
		return m_pcImage[ nState ] ? m_pcImage[ nState ] : m_pcImage[ 0 ];
	}
	
	MenuItem *m_pcNext;
	Menu *m_pcSuperMenu;
	Menu *m_pcSubMenu;
	Rect m_cFrame;

	String m_cLabel;
	String m_cShortcut;

	bool m_bIsHighlighted;
	bool m_bIsEnabled;
	bool m_bIsSelectable;
	
	Image* m_pcImage[ 3 ];
	ShortcutKey m_cKey;
	Window* m_pcMenuWindow;
	Message* m_pcMessage;
	Action* m_pcAction;
};
/************************end of private classes*********************************/


/***********************beginning of menuitem***********************************/

/** Constructor.
 * \par Description:
 * 	This MenuItem constructor will create a menu item that holds a sub menu and attaches an image to the menuitem.
 * \param pcMenu	- The menu that will be a sub menu.
 * \param pcMsg		- The message that will be passed when invoked.
 * \param cShortcut	- Keyboard shortcut.
 * \param pcImage	- The image that will be attached to this menu item.
 * \par Example:
 * \code
 *	Menu* pcMenu = new Menu(Rect(),"main_menu",os::ITEMS_IN_ROW, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates the main menu
 	Menu* pcSubMenu = new Menu(Rect(),"File", ITEMS_IN_COLUMN, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates the file menu
 	Menu* pcOptionsMenu = new Menu(Rect(),"Options", ITEMS_IN_COLUMN, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates the option menu
 	File cFile = File("./options.png"); //not the best way to do this, because then options.png will need to be in the same directory as the application at all times.
 	Image* pcImage = new BitmapImage(&cFile);
 	MenuItem* pcItem(pcMenu,NULL,pcImage) // creates the menu item with the sub menu and image.
 	pcSubMenu->AddItem(pcItem); //attaches the item to the file menu
 	pcMenu->AddItem(pcSubMenu) //attaches the file menu to the main menu
 * \endcode
 *
 * \sa os::Menu, os::MenuSeparator
 * \author Kurt Skauen(with modifications by the Syllable Team).
  *****************************************************************************/ 	
MenuItem::MenuItem(Menu* pcMenu, Message* pcMsg, const String& cShortcut, Image* pcImage) : Invoker(pcMsg, NULL,NULL)
{
	m = new Private;
	m->m_pcSubMenu = pcMenu;
	m->m_pcMessage = pcMsg;
	pcMenu->m_pcSuperItem = this;
	m->m_cLabel = pcMenu->GetLabel();
	m->m_cShortcut = cShortcut;

	SetImage( pcImage );
}

/** Constructor.
 * \par Description:
 * 	This MenuItem constructor will create a MenuItem with and Image attached to it.
 * \param cLabel	- The label that will be displayed.
 * \param pcMsg		- The message that will be passed when invoked.
 * \param cShortcut	- Keyboard shortcut.
 * \param pcImage	- The image that will be attached to the MenuItem.
 * \par Example:
 * \code
 *	Menu* pcMenu = new Menu(Rect(),"main_menu",os::ITEMS_IN_ROW, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates the main menu
 	Menu* pcSubMenu = new Menu(Rect(),"File", ITEMS_IN_COLUMN, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates the file menu
 	File cFile = File("./options.png"); //not the best way to do this, because then options.png will need to be in the same directory as the application at all times.
 	Image* pcImage = new BitmapImage(&cFile);
 	MenuItem* pcItem("Options",NULL,pcImage) // creates the menu item with the sub menu and image.
 	pcSubMenu->AddItem(pcItem); //attaches the item to the file menu
 	pcMenu->AddItem(pcSubMenu) //attaches the file menu to the main menu
 * \endcode
 *
 * \sa os::Menu, os::MenuSeparator
 * \author Kurt Skauen(with modifications by the Syllable Team).
  *****************************************************************************/ 	
MenuItem::MenuItem( const String& cLabel, Message* pcMsg, const String& cShortcut, Image* pcImage ):Invoker( pcMsg, NULL, NULL )
{
	m = new Private;
	m->m_cLabel = cLabel;
	m->m_pcMessage = pcMsg;
	m->m_cShortcut = cShortcut;
	
	SetImage( pcImage );
}

/**internal*/
MenuItem::~MenuItem()
{
	delete m;
}


 /** Gets the Sub Menu(Menu that is inside the MenuItem)...
 * \par Description:
 *	Gets the Sub Menu(Menu that is inside the MenuItem)...
 * \return This method returns NULL if there is no Sub Menu and returns the Sub Menu(os::Menu) if there is a Sub Menu.
 * \sa SetSubMenu()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
Menu *MenuItem::GetSubMenu() const
{
	return ( m->m_pcSubMenu );
}

/** Gets the Super Menu(Menu that holds the MenuItem)...
 * \par Description:
 *	Gets the Super Menu(Menu that holds the MenuItem)...
 * \return This method returns NULL if there is no Super Menu and retuns the Super Menu(os::Menu) if there is a Super Menu.
 * \sa SetSuperMenu()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
Menu *MenuItem::GetSuperMenu() const
{
	return ( m->m_pcSuperMenu );
}

/** Gets the frame of the MenuItem...
 * \par Description:
 *	Gets the frame of the MenuItem.  
 * \return The frame as an os::Rect
 * \sa SetFrame()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
Rect MenuItem::GetFrame() const
{
	return ( m->m_cFrame );
}


/** Gets the size of the MenuItem...
 * \par Description:
 *	Gets the size of the MenuItem.  
 * \return The size of the MenuItem as an os::Point
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
// The size of a menu item's text, as Pango lays it out (the look draws it)
static Point menu_text_size( const String& cText )
{
	if( cText.size() == 0 )
		return Point( 0.0f, 0.0f );
	return graphics::MeasureText( cText );
}

static float menu_line_height()
{
	os::font_height sHeight;
	graphics::GetFontHeight( &sHeight );
	return ceil( sHeight.ascender + sHeight.descender + sHeight.line_gap );
}

Point MenuItem::GetContentSize()
{
	Menu *pcMenu = GetSuperMenu();
	if( pcMenu == NULL )
		return Point( 0.0f, 0.0f );

	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cPad = pcLook->GetMenuItemPadding( pcMenu );
	Point cContentSize = menu_text_size( GetLabel() );
	cContentSize.y = std::max( cContentSize.y, menu_line_height() );
	if( m->m_cShortcut.size() > 0 )
		cContentSize.y = std::max( cContentSize.y, pcLook->GetKeyCapSize( pcMenu, m->m_cShortcut ).y );

	if( m->m_pcSuperMenu->GetLayout() != ITEMS_IN_ROW )
	{
		// A row of a vertical menu: the gutter, the label and the
		// shortcut columns (as wide as the widest of the menu), and room
		// for a sub-menu's arrow
		if( m->GetImage( 0 ) )
			cContentSize.y = std::max( cContentSize.y, m->GetImage( 0 )->GetSize().y );
		cContentSize.x = cPad.left + pcMenu->_GetColumnWidth(0) + pcMenu->_GetColumnWidth(1) + pcMenu->_GetColumnWidth(2) + cPad.right;
		if( GetSubMenu() )
			cContentSize.x += 20.0f;
		cContentSize.y += cPad.top + cPad.bottom;
		return Point( ceil( cContentSize.x ), ceil( cContentSize.y ) );
	}

	// A menu bar's item: no gutter and no sub-menu arrow
	if( m->GetImage( 0 ) )
	{
		cContentSize.y = std::max( cContentSize.y, m->GetImage( 0 )->GetSize().y );
		cContentSize.x += m->GetImage( 0 )->GetSize().x + ICON_TO_TEXT_SPACE;
	}
	cContentSize.x += H_ROW_SPACE * 2 + cPad.left + cPad.right;
	cContentSize.y += cPad.top + cPad.bottom;
	return Point( ceil( cContentSize.x ), ceil( cContentSize.y ) );
}

/** Gets the size of a column
 * \par Description:
 *	Gets the size of a column. Column 0 is the space used for icons, 1 is the
 *	space for text and 2 is the space normally used for shortcuts.
 * \return The width of the column
 * \author	Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
float MenuItem::GetColumnWidth( int nColumn ) const
{
	float width;
	Menu *pcMenu = GetSuperMenu();
	
	switch( nColumn ) {
		case 0:
			width = MIN_ICON_MARGIN + ICON_TO_TEXT_SPACE;
			if( m->GetImage( 0 ) ) {
				width = std::max( m->GetImage( 0 )->GetSize().x + ICON_TO_TEXT_SPACE, width );
			}
			break;
		case 1:
			{
				Point cContentSize = menu_text_size( GetLabel() );
				if( !(m->m_cShortcut == "") ) {
					cContentSize.x += TITLE_TO_SHORTCUT_SPACE;
				}
				width = cContentSize.x;
			}
			break;
		case 2:
			{
				width = m->m_cShortcut.size() > 0 ? graphics::ControlLook::Get()->GetKeyCapSize( pcMenu, m->m_cShortcut ).x : 0.0f;
			}
			break;
	}
	return width;
}

/** Get number of columns
 * \par Description:
 *	Returns the number of columns. Normally there are three columns.
 *	Column 0 is the space used for icons, 1 is the
 *	space for text and 2 is the space normally used for shortcuts.
 * \return Number of columns
 * \author	Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
int MenuItem::GetNumColumns( ) const
{
	return 3;
}

/** Gets the label of the MenuItem...
 * \par Description:
 *	Gets the label of the MenuItem.  
 * \return The label of the MenuItem as an os::String
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
const String& MenuItem::GetLabel() const
{
	return ( m->m_cLabel );
}


/** Sets the label of the MenuItem...
 * \par Description:
 *	Sets the label of the MenuItem.  
 * \par cLabel - The label of the MenuItem as an os::String
 * \author	Arno Klenke
 *****************************************************************************/
void MenuItem::SetLabel( const os::String& cLabel )
{
	m->m_cLabel = cLabel;
}

/** Returns the current location of this item...
 * \par Description:
 *	Returns the current location of this item.  It returns it as a os::Point
 * \sa
 * \author	Kurt Shauen (with modifications from the Syllable team)
 *****************************************************************************/
Point MenuItem::GetContentLocation() const
{
	return ( Point( m->m_cFrame.left, m->m_cFrame.top ) );
}

/** Gets the image that is attached to the MenuItem...
 * \par Description:
 *	Gets the image that is attached to the MenuItem.
 * \return This method will return an image pointer that is attached to the MenuItem.  It will return a null Image if the Image is not set. 
 * \sa SetImage()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
Image* MenuItem::GetImage() const
{
	return m->GetImage( 0 );
}

/** Gets the shortcut for the menu item...
 * \par Description:
 *	Gets the shortcut for the menu item... 
 * \return Right now this will return a default shortcut(until we implement shortcuts)
 * \sa SetShortcut()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
const String& MenuItem::GetShortcut() const
{
	return ( m->m_cShortcut );
}

/** Tells the programmer whether this element is highlighted or not highlighted...
 * \par Description:
 *	This method will tell programmer whether this element is highlighted or not highlighted.
 * \return This method returns true if the MenuItem is highlighted and false if it is not.
 * \sa SetHighlighed()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
bool MenuItem::IsHighlighted() const
{
	return m->m_bIsHighlighted;
}

/** Tells the programmer whether this element is enabled or disabled...
 * \par Description:
 *	This method will tell programmer whether or not this element is enabled.
 * \return This method returns true if this MenuItem is enabled and false if it is not.
 * \sa SetEnable()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
bool MenuItem::IsEnabled() const
{
	return m->m_bIsEnabled;
}

/** Tells the system to disable or enable this element...
 * \par Description:
 *	This method will tell the system to disable or enable this element.
 * \param bEnabled - To enable this element set this to true(default) and to disable set this to false.
 * \sa IsEnabled()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
void MenuItem::SetEnable( bool bEnabled )
{
	m->m_bIsEnabled = bEnabled;
	if (bEnabled)
		m->m_bIsSelectable = true;
	else
		m->m_bIsSelectable = false; 
	Draw();
}

/** Tells the system to highlight or unhighlight this element...
 * \par Description:
 *	This method will tell the system to highlight or unhighlight this element.
 * \param bHighlighted - To highlight this element set this to true(default) and to unhighlight set this to false.
 * \sa IsHighlighted()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
void MenuItem::SetHighlighted( bool bHighlighted )
{
	m->m_bIsHighlighted = bHighlighted;
	Draw();
}

/** Sets the image that you want to attach to the MenuItem...
 * \par Description:
 *	Sets the image that you want to attach to the MenuItem...
 * \param pcImage  - the image to be placed on the MenuItem.
 * \param bRefresh - tell the system whether to or not to redraw the MenuItem
 * \sa GetImage()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
void MenuItem::SetImage( Image* pcImage, bool bRefresh )
{
	m->FreeImages();
	m->m_pcImage[ 0 ] = pcImage;
	if (bRefresh)
		Draw();
}

/** Sets the shortcut for the MenuItem
 * \par Description:
 *	Sets the shortcut for the MenuItem.
 * \sa GetShortcut()
 * \param cShortcut - The shortcut key that will invoke with this menuitem.
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
void MenuItem::SetShortcut( const String& cShortcut )
{
	m->m_cShortcut = cShortcut;
}

/** Tells the system whether or not this item can be selected.
 * \par Description:
 *  Tells the system whether or not this item can be selected.
 * \author Rick Caudill(syllable@syllable-desk.tk)
 *****************************************************************************/
 bool MenuItem::IsSelectable() const
 {
 	return m->m_bIsSelectable;
 }
 
 
/*****************************inherited members*****************************/

/** Draws the os::MenuItem
 * \par Description:
 * This method draws the MenuItem, make sure you call Flush() before calling this method.
 * \sa os::View::Draw()
 * \author Kurt Skauen with modifications by the Syllable Team.
 **************************************************************************/
void MenuItem::Draw()
{
	Menu *pcMenu = GetSuperMenu();
	if( pcMenu == NULL )
		return;
	pcMenu->Invalidate( GetFrame() );
	pcMenu->Flush();
}

Rect MenuItem::GetGutterFrame() const
{
	Menu *pcMenu = GetSuperMenu();
	Rect cFrame = GetFrame();
	if( pcMenu == NULL )
		return cFrame;
	const Rect cPad = graphics::ControlLook::Get()->GetMenuItemPadding( pcMenu );
	const float vLeft = cFrame.left + cPad.left;
	return Rect( vLeft, cFrame.top, vLeft + pcMenu->_GetColumnWidth( 0 ) - ICON_TO_TEXT_SPACE - 1.0f, cFrame.bottom );
}

/** Draws the os::MenuItem with the graphics::ControlLook.
 * \par Description:
 *	The highlight (DrawMenuItem()), the icon in the gutter, the label, the
 *	shortcut as a key cap at the right, and an arrow for a sub-menu.  An
 *	item of a menu bar is drawn without the gutter and gets a quieter
 *	highlight while its menu is open.
 **************************************************************************/
void MenuItem::DrawItem( graphics::Graphics& cGraphics )
{
	Menu *pcMenu = GetSuperMenu();
	if( pcMenu == NULL )
		return;

	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const bool bRow = m->m_pcSuperMenu->GetLayout() == ITEMS_IN_ROW;
	const Rect cFrame = GetFrame();
	const Rect cPad = pcLook->GetMenuItemPadding( pcMenu );
	const bool bEnabled = IsEnabled();
	const bool bHighlighted = m->m_bIsHighlighted && bEnabled;

	uint32 nState = 0;
	if( !bEnabled )
		nState |= graphics::ControlLook::STATE_DISABLED;
	if( bHighlighted )
		nState |= bRow ? graphics::ControlLook::STATE_CHECKED : graphics::ControlLook::STATE_SELECTED;
	pcLook->DrawMenuItem( cGraphics, pcMenu, cFrame, nState );

	// Text on the accent highlight is drawn in the selection's text colour
	uint32 nTextState = nState & graphics::ControlLook::STATE_DISABLED;
	if( bHighlighted && !bRow )
		nTextState |= graphics::ControlLook::STATE_ON_ACCENT;

	Image* pcImage = m->GetImage( bEnabled ? ( m->m_bIsHighlighted ? IMG_STATE_HIGHLIGHT : IMG_STATE_NORMAL ) : IMG_STATE_GRAY );
	float x;
	if( bRow )
	{
		x = cFrame.left + cPad.left + H_ROW_SPACE;
		if( pcImage != NULL )
		{
			const Point cSize = pcImage->GetSize();
			const float y = floor( cFrame.top + ( cFrame.Height() + 1.0f - cSize.y ) / 2.0f );
			pcLook->DrawIcon( cGraphics, pcMenu, pcImage, Rect( x, y, x + cSize.x - 1.0f, y + cSize.y - 1.0f ), nTextState );
			x += cSize.x + ICON_TO_TEXT_SPACE;
		}
		pcLook->DrawLabel( cGraphics, pcMenu, Rect( x, cFrame.top, cFrame.right - cPad.right, cFrame.bottom ), GetLabel(), nTextState,
						   graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		return;
	}

	const Rect cGutter = GetGutterFrame();
	if( pcImage != NULL )
	{
		const Point cSize = pcImage->GetSize();
		const float y = floor( cFrame.top + ( cFrame.Height() + 1.0f - cSize.y ) / 2.0f );
		pcLook->DrawIcon( cGraphics, pcMenu, pcImage, Rect( cGutter.left, y, cGutter.left + cSize.x - 1.0f, y + cSize.y - 1.0f ), nTextState );
	}
	x = cGutter.right + 1.0f + ICON_TO_TEXT_SPACE;
	float vRight = cFrame.right - cPad.right;
	if( GetSubMenu() != NULL )
	{
		// The arrow, on the accent when highlighted
		const Rect cArrow( vRight - 9.0f, cFrame.top, vRight, cFrame.bottom );
		pcLook->DrawMenuArrow( cGraphics, pcMenu, cArrow, nState & ( graphics::ControlLook::STATE_SELECTED | graphics::ControlLook::STATE_DISABLED ) );
		vRight -= 20.0f;
	}
	if( m->m_cShortcut.size() > 0 )
	{
		const Point cCap = pcLook->GetKeyCapSize( pcMenu, m->m_cShortcut );
		const float y = floor( cFrame.top + ( cFrame.Height() + 1.0f - cCap.y ) / 2.0f );
		uint32 nCapState = nState & graphics::ControlLook::STATE_DISABLED;
		if( bHighlighted )
			nCapState |= graphics::ControlLook::STATE_SELECTED | graphics::ControlLook::STATE_FOCUSED;
		pcLook->DrawKeyCap( cGraphics, pcMenu, Rect( vRight - cCap.x + 1.0f, y, vRight, y + cCap.y - 1.0f ), m->m_cShortcut, nCapState );
		vRight -= cCap.x + 8.0f;
	}
	pcLook->DrawLabel( cGraphics, pcMenu, Rect( x, cFrame.top, vRight, cFrame.bottom ), GetLabel(), nTextState,
					   graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
}

/***************************************************************************
 * NAME: Invoked()
 * DESC: Inherited from os::Invoker::Invoked().
 * NOTE: 
 * SEE ALSO: 
 **************************************************************************/
bool MenuItem::Invoked( Message * pcMessage )
{
	return ( true );
}

/***************************private members********************************/

/***************************************************************************
 * NAME: _SetNext()
 * DESC: Sets the next menuitem down the menu.
 * NOTE: Private
 * SEE ALSO: _GetNext()
 **************************************************************************/
void MenuItem::_SetNext( MenuItem* pcItem )
{
	m->m_pcNext = pcItem;
}

/***************************************************************************
 * NAME: _GetNext()
 * DESC: gets the next menuitem down the menu.
 * NOTE: Private
 * SEE ALSO: _SetNext()
 **************************************************************************/
MenuItem *MenuItem::_GetNext()
{
	return m->m_pcNext;
}

/** Sets the frame of the MenuItem...
 * \par Description:
 *	Sets the frame of the MenuItem.
 * \param cFrame - The os::Rect that will become the frame of this object.
 * \sa GetFrame()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
void MenuItem::_SetFrame( const Rect & cFrame )
{
	m->m_cFrame = cFrame;
}

/** Sets the Super Menu (Menu that holds this MenuItem)...
 * \par Description:
 *	Sets the Super Menu(Menu that holds this MenuItem)...
 * \param pcMenu - The Menu that will become the Super Menu.
 * \sa GetSuperMenu()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
void MenuItem::_SetSuperMenu( Menu * pcMenu )
{
	m->m_pcSuperMenu = pcMenu;
}

/** Sets the Sub Menu(Menu that is inside the MenuItem)...
 * \par Description:
 *	Sets the Sub Menu(Menu that is inside the MenuItem)...
 * \sa GetSubMenu()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
void MenuItem::_SetSubMenu( Menu* pcMenu )
{
	m->m_pcSubMenu = pcMenu;
}

/************************end of os::MenuItem***********************************/


/************************beginning of os::MenuSeparator************************/


MenuSeparator::MenuSeparator():MenuItem("", NULL )
{
}

/**internal*/
MenuSeparator::~MenuSeparator()
{
}

/** Gets the size of the separator...
 * \par Description:
 *	Gets the size of the separator.
 * \return This method returns the size as an os::Point.
 * \sa
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
Point MenuSeparator::GetContentSize()
{
	Menu *pcMenu = GetSuperMenu();

	if( pcMenu != NULL )
	{
		font_height sHeight;

		pcMenu->GetFontMetrics( &sHeight );

		if( pcMenu->GetLayout() == ITEMS_IN_ROW )
		{
			return ( Point( 9.0f, 0.0f ) );
		}
		else
		{
			return ( Point( 0.0f, 7.0f ) );
		}
	}
	return ( Point( 0.0f, 0.0f ) );
}
/******************************end specific members********************************/


/******************************inherited members***********************************/

/** Draws the os::MenuSeparator
 * \par Description:
 * This method draws the Separator, make sure you call Flush() before calling this method.
 * \sa os::View::Draw()
 * \author Kurt Skauen with modifications by the Syllable Team.
 **************************************************************************/
void MenuSeparator::Draw()
{
	MenuItem::Draw();
}

void MenuSeparator::DrawItem( graphics::Graphics& cGraphics )
{
	Menu *pcMenu = GetSuperMenu();
	if( pcMenu == NULL )
		return;
	Rect cFrame = GetFrame();
	const Rect cMFrame = pcMenu->GetBounds();
	if( pcMenu->GetLayout() == ITEMS_IN_ROW )
	{
		cFrame.top = cMFrame.top + 4.0f;
		cFrame.bottom = cMFrame.bottom - 4.0f;
		graphics::ControlLook::Get()->DrawSeparator( cGraphics, pcMenu, cFrame, VERTICAL, 0 );
	}
	else
	{
		cFrame.left = cMFrame.left;
		cFrame.right = cMFrame.right;
		graphics::ControlLook::Get()->DrawMenuSeparator( cGraphics, pcMenu, cFrame, 0 );
	}
}

/***************************************************************************
 * NAME: DrawContent()
 * DESC: Doesn't do anything, but had to be inherited
 * NOTE: 
 * SEE ALSO:
 **************************************************************************/
void MenuSeparator::DrawContent()
{
}

/***************************************************************************
 * NAME: SetHighlighted()
 * DESC: Doesn't do anything, but had to be inherited
 * NOTE: 
 * SEE ALSO:
 **************************************************************************/
void MenuSeparator::SetHighlighted( bool bHighlighted )
{
}
/************************end of os::MenuSeparator*******************************/

/************************beginning of os::Menu**********************************/

/** Constructor.
 * \par Description:
 * 	The Menu constructor initializes the local object.
 * \param cFrame		-	The frame that holds the size of the Menu.
 * \param cTitle		-	The label that will be displayed.
 * \param eLayout		-	The layout of the Menu.  OS::ITEMS_IN_ROW for displaying items horizontally and OS::ITEMS_IN_COLUMN for displaying items vertically.
 * \param nResizeMask 	-   The parameters of how you want the Menu to resize when resizing the Application it is attached to.  Look at os::View for more documentatinon. 
 * \param nFlags		-	The view flags that will be passed to the Menu.
 * \par Example:
 * \code
 *	Menu* pcMenu = new Menu(Rect(),"main_menu",os::ITEMS_IN_ROW, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP ); //creates a menu and this menu would be attached to another menu(main menu)
 	Menu* pcFileMenu = new Menu(Rect(),"File",os::ITEMS_IN_COLUMN,CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP);
 	pcFileMenu->AddItem("Open",new Message());
 	pcMenu->AddItem(pcFileMenu); //add the file menu to the main_menu
 	
 	//this code will create a new frame for the menu so that the Menu will fit the Application better
 	Rect cMenuFrame;
 	cMenuFrame.left = 0;
	cMenuFrame.top = 0;
	cMenuFrame.right = GetBounds().Width();
	cMenuFrame.bottom = m_pcMenu->GetPreferredSize(true).y;
 	pcMenu->SetFrame(cMenuFrame);
 * \endcode
 *
 * \sa os::Menu, os::MenuSeparator
 * \author Kurt Skauen(with modifications by Rick Caudill).
  *****************************************************************************/
Menu::Menu( Rect cFrame, const String& cTitle, MenuLayout_e eLayout, uint32 nResizeMask, uint32 nFlags ):View( cFrame, "_menu_", nResizeMask, nFlags & ~WID_FULL_UPDATE_ON_RESIZE )
{
	m = new Private;
	
	m->m_cTitle = cTitle;
	m->m_pcRoot = this;
	m->m_eLayout = eLayout;
	m_pcSuperItem = NULL;
}

/**internal*/
Menu::~Menu()
{
	while( m->m_pcFirstItem != NULL )
	{
		MenuItem *pcItem = m->m_pcFirstItem;
		m->m_pcFirstItem = pcItem->_GetNext();
		delete pcItem;
	}
	delete m;
}

/** Locks the Menu...
 * \par Description:
 *	Locks the Menu and all of it items so that the user/programmer cannot modify them.  
 * \note If you call the method make sure you unlock it before you try and modify the Menu or any of the items in the Menu.
 * \sa Unlock
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
int Menu::Lock() const
{
	return ( m->m_pcRoot->m->m_cMutex.Lock() );
}

/** Unlocks the Menu...
 * \par Description:
 *	Unlocks the Menu.  Call this is you called Lock() so that you can modify the Menu again.
 * \sa Lock()
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
void Menu::Unlock() const
{
	m->m_pcRoot->m->m_cMutex.Unlock();
}

/** Gets the label of the Menu...
 * \par Description:
 *	Gets the label that the Menu displays on the Appliction.  
 * \return The label as an os::String
 * \sa
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
String Menu::GetLabel() const
{
	return ( m->m_cTitle );
}

/** Sets the label of the Menu...
 * \par Description:
 *	Sets the label that the Menu displays on the Appliction.  
 * \par cLabel - The Label.
 * \sa
 * \author	Arno Klenke
 *****************************************************************************/
void Menu::SetLabel( const os::String& cTitle )
{
	m->m_cTitle = cTitle;
}


/** Gets the layout of the Menu...
 * \par Description:
 *	Gets the layout of the Menu.
 * \return It will return it as a MenuLayout_e.
 * \sa
 * \author	Kurt Skauen(with modifications from the Syllable team)
 *****************************************************************************/
MenuLayout_e Menu::GetLayout() const
{
	return ( m->m_eLayout );
}

/** Opens the Menu at a specific position.
 * \par Description:
 *  Opens the Menu at a specific position.
 * \param cScrPos - The Point on the screen where you want the Menu to open 
 * \note This method is mainly used for when you want to add a context menu to you application.
 * \sa 
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
void Menu::Open( Point cScrPos )
{
	//now the menu will not open if there is no menuitems
	if (GetItemCount() == 0)
		return;
		
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );

	if( m->m_pcWindow != NULL )
	{
		return;
	}

	InvalidateLayout();

	Point cSize = GetPreferredSize( false );
	Rect cBounds( 0, 0, cSize.x - 1, cSize.y - 1 );

	Desktop cDesktop;
	IPoint cRes = cDesktop.GetResolution();

	if( cBounds.bottom + cScrPos.y > cRes.y )
		cScrPos.y = cRes.y - cSize.y;
	if( cBounds.top + cScrPos.y < 0 )
		cScrPos.y = 0;
	if( cBounds.right + cScrPos.x > cRes.x )
		cScrPos.x = cRes.x - cSize.x;
	if( cBounds.left + cScrPos.x < 0 )
		cScrPos.x = 0;

	m->m_bIsRootMenu = false;	// To avoid adding shortcuts to the MenuWindow.
								// (It doesn't hurt if we do, but it's a waste of time)
	m->m_pcWindow = new MenuWindow( cBounds + cScrPos, this );
	m->m_pcRoot->m->m_cMutex.Lock();
	m->m_pcWindow->SetMutex( &m->m_pcRoot->m->m_cMutex );
	SetFrame( cBounds );

	m->m_bIsTracking = true;
	MakeFocus( true );

	_SelectItem( m->m_pcFirstItem );
	m->m_pcWindow->Show();

	Flush();
}


Action* Menu::AddAction( Action* pcAction )
{
	AddItem( pcAction->AsMenuItem() );
	return( pcAction );
}

Action* Menu::AddAction( Action* pcAction, int nIndex )
{
	AddItem( pcAction->AsMenuItem(), nIndex );
	return( pcAction );
}

/** A new action, owned by the menu, for an item that sends pcMessage to the
 *  menu's target (as AddItem( label, message ) did). */
Action* Menu::AddAction( const String& cLabel, Message* pcMessage, const String& cShortcut, Image* pcImage )
{
	Action* pcAction = new Action( GetLabel(), cLabel, cLabel, pcMessage );
	pcAction->SetShortcut( cShortcut ).SetImage( pcImage );
	m->m_cOwnedActions.push_back( pcAction );
	return( AddAction( pcAction ) );
}

Action* Menu::AddAction( const String& cLabel, std::function<void( Action& )> fnHandler, const String& cShortcut )
{
	Action* pcAction = new Action( GetLabel(), cLabel, cLabel, ( Message* )NULL );
	pcAction->SetShortcut( cShortcut ).SetHandler( fnHandler );
	m->m_cOwnedActions.push_back( pcAction );
	return( AddAction( pcAction ) );
}

Action* Menu::AddAction( const String& cLabel )
{
	return( AddAction( cLabel, ( Message* )NULL ) );
}

void Menu::AddSeparator()
{
	AddItem( new MenuSeparator() );
}

void Menu::AddMenu( Menu* pcMenu )
{
	AddItem( pcMenu );
}

std::vector<Action*> Menu::GetActions() const
{
	std::vector<Action*> cActions;
	for( MenuItem* pcItem = m->m_pcFirstItem; pcItem != NULL; pcItem = pcItem->_GetNext() )
		if( pcItem->GetAction() != NULL )
			cActions.push_back( pcItem->GetAction() );
	return( cActions );
}

Action* MenuItem::GetAction() const
{
	return( m->m_pcAction );
}

void MenuItem::SetAction( Action* pcAction )
{
	m->m_pcAction = pcAction;
}

/** Adds a MenuItem.
 * \par Description:
 *  Adds a MenuItem to the Menu.
 * \param pcItem - the MenuItem to add
 * \return It returns true if MenuItem was added and false if it could not add the MenuItem.
 * \sa AddItem(MenuItem* pcItem, int nIndex)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::AddItem( MenuItem* pcItem )
{
	return ( AddItem( pcItem, m->m_nItemCount ) );
}

/** Adds a MenuItem.
 * \par Description:
 *  Adds a MenuItem to the Menu.
 * \param pcItem - the MenuItem to add
 * \param nIndex - the place where the MenuItem will be put.
 * \return It returns true if MenuItem was added and false if it could not add the MenuItem.
 * \sa AddItem(MenuItem* pcItem)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::AddItem( MenuItem* pcItem, int nIndex )
{
	bool bResult = false;

	pcItem->_SetSuperMenu( this );

	if( nIndex == 0 )
	{
		pcItem->_SetNext( m->m_pcFirstItem );
		m->m_pcFirstItem = pcItem;
		bResult = true;
	}
	else
	{
		MenuItem *pcPrev;
		int i;

		for( i = 1, pcPrev = m->m_pcFirstItem; i < nIndex && NULL != pcPrev; ++i )
		{
			pcPrev = pcPrev->_GetNext();
		}
		if( pcPrev )
		{
			pcItem->_SetNext( pcPrev->_GetNext() );
			pcPrev->_SetNext( pcItem );
			bResult = true;
		}
	}

	if( bResult )
	{
		if( pcItem->GetSubMenu() != NULL )
		{
			pcItem->GetSubMenu()->_SetRoot( m->m_pcRoot );
		}
		m->m_nItemCount++;
		InvalidateLayout();
	}
	return ( bResult );
}

/** Adds a MenuItem.
 * \par Description:
 *  Adds a MenuItem with the passing Menu* as its SubMenu.
 * \param pcMenu - the SubMenu that will be added to the Menu.
 * \return It returns true if MenuItem was added and false if it could not add the MenuItem.
 * \sa AddItem(Menu* pcMenu, int nIndex)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::AddItem( Menu* pcMenu )
{
	pcMenu->_SetRoot( m->m_pcRoot );
	return ( AddItem( pcMenu, m->m_nItemCount ) );
}

/** Adds a MenuItem.
 * \par Description:
 *  Adds a MenuItem with the passing Menu* as its SubMenu.
 * \param pcMenu - the SubMenu that will be added to the Menu.
 * \param nIndex - the place where the MenuItem will be put.
 * \return It returns true if MenuItem was added and false if it could not add the MenuItem.
 * \sa AddItem(Menu* pcMenu)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::AddItem( Menu* pcMenu, int nIndex )
{
	pcMenu->_SetRoot( m->m_pcRoot );
	MenuItem* pcItem = new MenuItem( pcMenu, NULL );
	// A sub-menu disabled before it was added: its item is disabled too
	if( !pcMenu->IsEnabled() )
		pcItem->SetEnable( false );
	return ( AddItem( pcItem, nIndex ) );
}

/** Removes an MenuItem.
 * \par Description:
 *  Removes an MenuItem that is at the passed index.
 * \param nIndex - the index number of the MenuItem you wish to remove.
 * \return It returns true if the MenuItem was found and removed and false if the MenuItem was not found and not removed.
 * \sa RemoveItem(MenuItem* pcItem). RemoveItem(Menu* pcMenu)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::RemoveItem( int nIndex )
{
	MenuItem *pcTmp;
	MenuItem *pcPrev = NULL;
	MenuItem *pcItem = NULL;

	for( pcTmp = m->m_pcFirstItem; pcTmp != NULL; pcPrev = pcTmp, pcTmp = pcTmp->_GetNext() )
	{
		if( nIndex == 0 )
		{
			pcItem = pcTmp;
			pcTmp = pcItem->_GetNext();

			if( pcPrev )
				pcPrev->_SetNext( pcTmp );
			else
				m->m_pcFirstItem = pcTmp;

			if( pcItem->GetSubMenu() != NULL )
			{
				pcItem->GetSubMenu()->_SetRoot( pcItem->GetSubMenu(  ) );
			}

			m->m_nItemCount--;
			InvalidateLayout();
			break;
		}
		nIndex--;
	}
	return ( pcItem );
}

/** Removes an MenuItem.
 * \par Description:
 *  Removes the MenuItem that is passed to the method.
 * \param pcItem - the MenuItem to remove.
 * \return It returns true if the MenuItem was found and removed and false if the MenuItem was not found and not removed.
 * \sa RemoveItem(Menu* pcMenu). RemoveItem(int nIndex)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::RemoveItem( MenuItem* pcItem )
{
	MenuItem *pcTmp;
	MenuItem *pcPrev = NULL;

	for( pcTmp = m->m_pcFirstItem; pcTmp != NULL; pcPrev = pcTmp, pcTmp = pcTmp->_GetNext() )
	{
		if( pcItem == pcTmp )
		{
			pcItem = pcTmp;
			pcTmp = pcItem->_GetNext();

			if( pcPrev )
				pcPrev->_SetNext( pcTmp );
			else
				m->m_pcFirstItem = pcTmp;

			if( pcItem->GetSubMenu() != NULL )
			{
				pcItem->GetSubMenu()->_SetRoot( pcItem->GetSubMenu(  ) );
			}

			delete pcItem;

			m->m_nItemCount--;
			InvalidateLayout();
			return true;
		}
	}
	return false;
}

/** Removes an MenuItem.
 * \par Description:
 *  Removes an MenuItem with the passing Menu* as its SubMenu.
 * \param pcMenu - the SubMenu that will be used to remove a certain item.
 * \return It returns true if the MenuItem was found and removed and false if the MenuItem was not found and not removed.
 * \sa RemoveItem(MenuItem* pcItem). RemoveItem(int nIndex)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
bool Menu::RemoveItem( Menu* pcMenu )
{
	MenuItem *pcTmp;
	MenuItem *pcPrev = NULL;
	MenuItem *pcItem = NULL;

	for( pcTmp = m->m_pcFirstItem; pcTmp != NULL; pcPrev = pcTmp, pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp->GetSubMenu() == pcMenu )
		{
			pcItem = pcTmp;
			pcTmp = pcItem->_GetNext();

			if( pcPrev )
				pcPrev->_SetNext( pcTmp );
			else
				m->m_pcFirstItem = pcTmp;

			pcMenu->_SetRoot( pcMenu );

			delete pcItem;

			m->m_nItemCount--;
			InvalidateLayout();
			return true;
		}
	}
	return false;
}

/** Gets the MenuItem at a certain point.
 * \par Description:
 *	Gets the MenuItem at a certain point.
 * \param cPosition - The position that you want get the MenuItem from
 * \return The MenuItem that is at the certain point.  If there is no MenuItem at that Point then it will return a Null MenuItem.
 * \sa GetItemAt(int nIndex)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::GetItemAt( Point cPosition ) const
{
	MenuItem *pcItem=NULL;

	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->GetFrame().DoIntersect( cPosition ) )
		{
			break;
		}
	}
	return ( pcItem );
}

/** Gets the MenuItem at a certain index number.
 * \par Description:
 *	Gets the MenuItem at a certain index number.
 * \param nIndex - The index number you want to get the MenuItem from.
 * \return The MenuItem that is at the certain index number.  If there is no MenuItem at that number then it will return a Null MenuItem.
 * \sa GetItemAt(Point cPosition)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::GetItemAt( int nIndex ) const
{
	MenuItem *pcItem = NULL;

	if( nIndex >= 0 && nIndex < m->m_nItemCount )
	{
		for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
		{
			if( 0 == nIndex )
			{
				return ( pcItem );
			}
			nIndex--;
		}
	}
	return ( NULL );
}

/** Gets the SubMenu determined by the passing index number.
 * \par Description:
 *	Gets the SubMenu that is at the index(how many MenuItems down) number
 * \param nIndex - The index number you want to get the SubMenu from
 * \return The SubMenu.  If there is no SubMenu, it will return NULL
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
Menu *Menu::GetSubMenuAt( int nIndex ) const
{
	MenuItem *pcItem = GetItemAt( nIndex );

	if( NULL != pcItem )
	{
		return ( pcItem->GetSubMenu() );
	}
	else
	{
		return ( NULL );
	}
}

/** Returns the number of items in the Menu.
 * \par Description:
 *	Returns the number of items in the Menu.
 * \return An interger giving the number of MenuItems there are attached.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
int Menu::GetItemCount() const
{
	return ( m->m_nItemCount );
}

/** Returns the number of the MenuItem's position.
 * \par Description:
 *	Returns the number of the MenuItems's position
 * \param pcItem - The MenuItem that you w you want to get the index of.
 * \return An interger giving the number of places down the line that this MenuItem is attached.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
int Menu::GetIndexOf(MenuItem* pcItem ) const
{
	MenuItem *pcPtr;
	int nIndex = 0;

	for( pcPtr = m->m_pcFirstItem; NULL != pcPtr; pcPtr = pcPtr->_GetNext() )
	{
		if( pcPtr == pcItem )
		{
			return ( nIndex );
		}
		nIndex++;
	}
	return ( -1 );
}

/** Returns the number of the Menu's position.
 * \par Description:
 *	Returns the number of the Menu's position
 * \param pcMenu - The Menu you want to get the index of.
 * \return An interger giving the number of places down the line that this menu is attached.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
int Menu::GetIndexOf( Menu* pcMenu ) const
{
	MenuItem *pcPtr;
	int nIndex = 0;

	for( pcPtr = m->m_pcFirstItem; NULL != pcPtr; pcPtr = pcPtr->_GetNext() )
	{
		if( pcPtr->GetSubMenu() == pcMenu )
		{
			return ( nIndex );
		}
		nIndex++;
	}
	return ( -1 );
}

/** Method that finds an item by a certain Message code.
 * \par Description:
 *	This method will find a MenuItem by a certain Message code.
 * \param nCode - Code of the MenuItem you wish to find.
 * \sa FindItem(const String& cName)
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::FindItem( int nCode ) const
{
	MenuItem *pcItem = NULL;

	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->GetSubMenu() != NULL )
		{
			MenuItem *pcTmp = pcItem->GetSubMenu()->FindItem( nCode );

			if( pcTmp != NULL )
			{
				return ( pcTmp );
			}
		}
		else
		{
			Message *pcMsg = pcItem->GetMessage();

			if( pcMsg != NULL && pcMsg->GetCode() == nCode )
			{
				return ( pcItem );
			}
		}
	}
	return ( NULL );
}

/** Method that finds an item by a certain name.
 * \par Description:
 *	This method will find a MenuItem by a certain name.
 * \param cName - Name of the MenuItem you wish to find.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::FindItem( const String& cName ) const
{
	MenuItem *pcItem;

	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->GetSubMenu() != NULL )
		{
			MenuItem *pcTmp = pcItem->GetSubMenu()->FindItem( cName );

			if( pcTmp != NULL )
			{
				return ( pcTmp );
			}
		}
		else
		{
			if( pcItem->GetLabel() == cName )
			{
				break;
			}
		}
	}
	return ( pcItem );
}

/** Sets the object that the MenuItems will send messages to.
 * \par Description:
 *	This method will set the place of where your MenuItems will pass there message to.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
status_t Menu::SetTargetForItems( Handler* pcTarget )
{
	MenuItem *pcItem;
	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( NULL == pcItem->GetSubMenu() )
		{
			pcItem->SetTarget( pcTarget );
		}
		else
		{
			pcItem->GetSubMenu()->SetTargetForItems( pcTarget );
		}
	}
	return ( 0 );
}

/** Sets the object that the MenuItems will send messages to.
 * \par Description:
 *	This method will set the place of where your MenuItems will pass there message to.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
status_t Menu::SetTargetForItems( Messenger cMessenger )
{
	MenuItem *pcItem;
	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( NULL == pcItem->GetSubMenu() )
		{
			pcItem->SetTarget( cMessenger );
		}
		else
		{
			pcItem->GetSubMenu()->SetTargetForItems( cMessenger );
		}
	}
	return ( 0 );
}

/** Sets the message.
 * \par Description:
 *	This method will set the message that will be passed to the target
 * \sa SetCloseMsgTarget()
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
void Menu::SetCloseMessage( const Message& cMsg )
{
	m->m_cCloseMsg = cMsg;
}

/** Sets Target for Menu.
 * \par Description:
 *	This method will set target of where the message will be pushed to when you close the Menu.
 * \sa SetCloseMessage()
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
void Menu::SetCloseMsgTarget(const Messenger& cTarget )
{
	m->m_cCloseMsgTarget = cTarget;
}


/** Gets the MenuItem that is Hightlighted.
 * \par Description:
 *	This method will give you the MenuItem is highlighted.
 * \return This will return NULL if there is no item highlighted and if there is item then it will return that MenuItem.
 * \sa FindItem()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
MenuItem *Menu::FindMarked() const
{
	MenuItem *pcItem;

	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->IsHighlighted() )
		{
			break;
		}
	}
	return ( pcItem );
}

/** Gets the Menu that the Menu is attached to.
 * \par Description:
 *	This method will give you the Menu that the Menu is attached to.
 * \return This will return NULL if there is not any Super Menu and if there is an Super Menu then it will return that Menu.
 * \sa GetSuperItem()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
Menu *Menu::GetSuperMenu() const
{
	if( NULL != m_pcSuperItem )
	{
		return ( m_pcSuperItem->GetSuperMenu() );
	}
	else
	{
		return ( NULL );
	}
}

/** Gets the MenuItem that the Menu is attached to.
 * \par Description:
 *	This method will give you the MenuItem that the Menu is attached to.
 * \return This will return NULL if there is not any Super MenuItem and if there is an Super MenuItem then it will return that MenuItem.
 * \sa GetSuperMenu()
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
MenuItem *Menu::GetSuperItem()
{
	return (m_pcSuperItem );
}

/** Returns the exact size of the Menu
 * \par Description:
 * This method returns the exact size of the menu
 * \return Based on bLargest.  If bLargest is true then it will return the maximum size of the Menu, otherwise it will return the size of the Menu plus two more pixels high and two more pixels wide.
 * \author Kurt Skauen with modifications by the Syllable team.
 **************************************************************************/
Point Menu::GetPreferredSize( bool bLargest ) const
{
	if( !bLargest ) {
		return ( m->m_cSize + Point( 2.0f, 1.0f ) );
	} else {
		return Point( COORD_MAX, m->m_cSize.y + 1.0f );
	}
}

/** Refreshes the layout of the Menu...
 * \par Description:
 *	This method will reset the layout of the Menu.
 * \sa
 * \author	Kurt Skauen with modifications by the Syllable team.
 *****************************************************************************/
void Menu::InvalidateLayout()
{
	MenuItem *pcItem;

	m->m_cSize = Point( 0.0f, 1.0f );
	m->m_vColumnWidths[ 0 ] = 0.0f;
	m->m_vColumnWidths[ 1 ] = 0.0f;
	m->m_vColumnWidths[ 2 ] = 0.0f;

	switch ( m->m_eLayout )
	{
		case ITEMS_IN_ROW:
			for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
			{
				Point cSize = pcItem->GetContentSize();
	
				pcItem->_SetFrame( Rect( m->m_cSize.x + m->m_cItemBorders.left, m->m_cItemBorders.top, m->m_cSize.x + cSize.x + m->m_cItemBorders.left, cSize.y + m->m_cItemBorders.bottom ) );
	
				m->m_cSize.x += cSize.x + m->m_cItemBorders.left + m->m_cItemBorders.right;
	
				if( cSize.y > m->m_cSize.y )
					m->m_cSize.y = cSize.y;
			}
			m->m_cSize.y += m->m_cItemBorders.top + m->m_cItemBorders.bottom - 1.0f;
	
			break;
	
		case ITEMS_IN_COLUMN:
			for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
			{
				for( int i = 0; i < pcItem->GetNumColumns(); i++ )
				{

					m->m_vColumnWidths[ i ] = std::max( pcItem->GetColumnWidth(i), m->m_vColumnWidths[ i ] );
				}
			}

			for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
			{
				Point cSize = pcItem->GetContentSize();
	
				pcItem->_SetFrame( Rect( m->m_cItemBorders.left, m->m_cSize.y + m->m_cItemBorders.top, cSize.x + m->m_cItemBorders.right - 1, m->m_cSize.y + cSize.y + m->m_cItemBorders.top - 1 ) );
	
				m->m_cSize.y += cSize.y + m->m_cItemBorders.top + m->m_cItemBorders.bottom;
	
				if( cSize.x + m->m_cItemBorders.left + m->m_cItemBorders.right > m->m_cSize.x )
					m->m_cSize.x = cSize.x + m->m_cItemBorders.left + m->m_cItemBorders.right;
			}
	
			for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
			{
				Rect frame = pcItem->GetFrame();
	
				frame.right = m->m_cSize.x - 2;
				pcItem->_SetFrame( frame );
			}
			break;
	
		case ITEMS_CUSTOM_LAYOUT:
			dbprintf( "Error: ITEMS_CUSTOM_LAYOUT not supported\n" );
			break;
	}
}

/** Go to a certain MenuItem by screen position...
 * \par Description:
 *	This method will open a menu by it's position.
 * \param cScreenPos - The screen position.
 * \note   This method is not to be used outside this class and it will probably freeze the system if used.
 * \sa
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
MenuItem *Menu::Track( const Point & cScreenPos )
{
	m->m_hTrackPort = create_port( "menu_track_port", 1 );
	if( m->m_hTrackPort < 0 )
	{
		return ( NULL );
	}
	Point cSize = GetPreferredSize( false );
	Rect cBounds( 0, 0, cSize.x - 1, cSize.y - 1 );

	m->m_pcWindow = new MenuWindow( cBounds + cScreenPos, this );
	m->m_pcRoot->m->m_cMutex.Lock();
	m->m_pcWindow->SetMutex( &m->m_pcRoot->m->m_cMutex );

	SetFrame( cBounds );

	m->m_pcWindow->Show();
	MakeFocus( true );

	m->m_bIsTracking = true;

	uint32 nCode;
	MenuItem *pcSelItem;

	get_msg( m->m_hTrackPort, &nCode, &pcSelItem, sizeof( &pcSelItem ) );

	assert( m->m_pcWindow == NULL );
	delete_port( m->m_hTrackPort );
	m->m_hTrackPort = -1;
	return ( pcSelItem );
}

/** Tells the system to disable or enable this element...
 * \par Description:
 *	This method will tell the system to disable or enable this element.
 * \param bEnabled - To enable this element set this to true(default) and to disable set this to false.
 * \sa IsEnabled()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
void Menu::SetEnable( bool bEnabled )
{
	Menu* pcSubMenu;
	MenuItem* pcSubItem;
	m->m_bEnabled = bEnabled;

	for( int i = 0; i < GetItemCount(); i++ )
	{
		pcSubItem = GetItemAt(i);
		
		/*added submenu enabling*/
		if (pcSubItem->GetSubMenu())
		{
			pcSubMenu = pcSubItem->GetSubMenu();
			pcSubMenu->SetEnable(bEnabled);
		}
		GetItemAt( i )->SetEnable( bEnabled );
	}
	// The item that opens this menu follows it
	if( m_pcSuperItem != NULL && m_pcSuperItem->IsEnabled() != bEnabled )
		m_pcSuperItem->SetEnable( bEnabled );
	Flush();
}

/** Tells the programmer whether this element is enabled or disabled...
 * \par Description:
 *	This method will tell programmer whether or not this element is enabled.
 * \return This method returns true if this Menu is enabled and false if it is not.
 * \sa SetEnabled()
 * \author	Rick Caudill (syllable_desktop@hotpop.com)
 *****************************************************************************/
bool Menu::IsEnabled()
{
	return m->m_bEnabled;
}

/**************************inherited menbers*********************************/

/***************************************************************************
 * NAME: AttachedToWindow()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::AttachedToWindow()
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	InvalidateLayout();
	if( m->m_bIsRootMenu ) {
		_SetOrClearShortcut( m->m_pcFirstItem, true );
	}
}

/***************************************************************************
 * NAME: TimerTick()
 * DESC: Inherited/Reimplemented from os::Handler
 * NOTE: Look at os::Handler documentation
 * SEE ALSO:
 **************************************************************************/
void Menu::TimerTick( int nID )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	_OpenSelection();
}

/***************************************************************************
 * NAME: DetachedFromWindow()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::DetachedFromWindow()
{
	
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	_Close( true, false );
	if( m->m_bIsRootMenu ) {
		_SetOrClearShortcut( m->m_pcFirstItem, false );
	}
}

/***************************************************************************
 * NAME: WindowActivated()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::WindowActivated( bool bIsActive )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );

	if( false == bIsActive && m->m_bHasOpenChilds == false )
	{
		_Close( false, true );

		if( m->m_hTrackPort != -1 )
		{
			MenuItem *pcItem = NULL;

			if( send_msg( m->m_hTrackPort, 1, &pcItem, sizeof( pcItem ) ) < 0 )
			{
				dbprintf( "Error: Menu::WindowActivated() failed to send message to m_hTrackPort\n" );
			}
		}
	}
}

/***************************************************************************
 * NAME: MouseDown()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::MouseDown( const Point & cPosition, uint32 nButtons )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );

	m->m_cMouseHitPos = cPosition;

	if( GetBounds().DoIntersect( cPosition ) )
	{
		MenuItem *pcItem = GetItemAt( cPosition );

		_SetCloseOnMouseUp( false );

		if( pcItem != NULL )
		{
			if( m->m_eLayout == ITEMS_IN_ROW && m->m_pcWindow == NULL && GetWindow() != NULL )
				GetWindow()->_MenuBarOpened( this );
			MakeFocus( true );
			m->m_bIsTracking = true;
			_SelectItem( pcItem );

			if( m->m_eLayout == ITEMS_IN_ROW )
			{
				_OpenSelection();
			}
			else
			{
				_StartOpenTimer( 200000 );
			}
			Flush();
		}
		_OpenSelection();
	}
	else
	{
		if( m->m_bHasOpenChilds == false )
		{
			Menu *pcParent = GetSuperMenu();
			os::Point cParentPos;
			if( pcParent != NULL )
				cParentPos = pcParent->ConvertFromScreen( ConvertToScreen( cPosition ) );
			
			_Close( false, false );
			
			pcParent = GetSuperMenu();
			if( pcParent != NULL )
				pcParent->MouseDown( cParentPos, nButtons );

			if( m->m_hTrackPort != -1 )
			{
				MenuItem *pcItem = NULL;

				if( send_msg( m->m_hTrackPort, 1, &pcItem, sizeof( pcItem ) ) < 0 )
				{
					dbprintf( "Error: Menu::MouseDown() failed to send message to m_hTrackPort\n" );
				}
			}
		}
	}
}

/***************************************************************************
 * NAME: MouseUp()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );

	if( GetBounds().DoIntersect( cPosition ) )
	{
		MenuItem *pcItem = FindMarked();

		if( NULL != pcItem && pcItem == GetItemAt( cPosition ) && NULL == pcItem->GetSubMenu() )
		{
			if( pcItem->IsEnabled() )	//if enabled it will invoke the message and then close
			{	//else it will not do anything
				pcItem->Invoke();
				_Close( false, true );
			}
		}

	}

	else
	{
		if( m->m_bCloseOnMouseUp )
		{
			_Close( true, true );
			if( m->m_hTrackPort != -1 )
			{
				MenuItem *pcItem = NULL;

				if( send_msg( m->m_hTrackPort, 1, &pcItem, sizeof( pcItem ) ) < 0 )
				{
					dbprintf( "Error: Menu::WindowActivated() failed to send message to m_hTrackPort\n" );
				}
			}
		}
	}
	_SetCloseOnMouseUp( false );
}

/***************************************************************************
 * NAME: MouseMove()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::MouseMove( const Point & cPosition, int nCode, uint32 nButtons, Message * pcData )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	
	if( nButtons & 0x01 )
	{
		if( !m->m_bCloseOnMouseUp ) {
			Point cDistance;
			cDistance.x = cPosition.x - m->m_cMouseHitPos.x;
			cDistance.y = cPosition.y - m->m_cMouseHitPos.y;
			float vDist = sqrt( cDistance.x * cDistance.x + cDistance.y * cDistance.y );
			if( vDist > STICKY_THRESHOLD ) {
				_SetCloseOnMouseUp( true );
			}
		}
	}
	if( GetBounds().DoIntersect( cPosition ) == false )
	{
		Menu *pcParent = GetSuperMenu();

		if( pcParent != NULL )
		{
			pcParent->MouseMove( pcParent->ConvertFromScreen( ConvertToScreen( cPosition ) ), nCode, nButtons, pcData );
		}
	}
	else
	{
		if( m->m_bIsTracking )
		{
			MenuItem *pcItem = GetItemAt( cPosition );

			if( pcItem != NULL )
			{
				_SelectItem( pcItem );
				if( m->m_eLayout == ITEMS_IN_ROW )
				{
					_OpenSelection();
				}
				else
				{
					_StartOpenTimer( 200000 );
				}
				Flush();
			}
		}
	}
}

/***************************************************************************
 * NAME: KeyDown()
 * DESC: Inherited from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );

	switch ( pzString[0] )
	{
		case VK_UP_ARROW:
			if( m->m_eLayout == ITEMS_IN_ROW )
			{
			}
			else
			{
				_SelectPrev();
				_StartOpenTimer( 1000000 );
			}
			break;
		case VK_DOWN_ARROW:
			if( m->m_eLayout == ITEMS_IN_ROW )
			{
				_OpenSelection();
			}
			else
			{
				_SelectNext();
				_StartOpenTimer( 1000000 );
			}
			break;
		case VK_LEFT_ARROW:
			if( m->m_eLayout == ITEMS_IN_ROW )
			{
				_SelectPrev();
				_OpenSelection();
			}
			else
			{
				Menu *pcSuper = GetSuperMenu();
	
				if( pcSuper != NULL )
				{
					if( pcSuper->m->m_eLayout == ITEMS_IN_COLUMN )
					{
						_Close( false, false );
					}
					else
					{
						pcSuper->_SelectPrev();
						pcSuper->_OpenSelection();
					}
				}
			}
			break;
		case VK_RIGHT_ARROW:
			if( m->m_eLayout == ITEMS_IN_ROW )
			{
				_SelectNext();
				_OpenSelection();
			}
			else
			{
				Menu *pcSuper = GetSuperMenu();
	
				if( pcSuper != NULL )
				{
					MenuItem *pcItem = FindMarked();
	
					if( pcItem != NULL && pcItem->GetSubMenu() != NULL )
					{
						_OpenSelection();
					}
					else if( pcSuper->m->m_eLayout == ITEMS_IN_ROW )
					{
						pcSuper->_SelectNext();
						pcSuper->_OpenSelection();
					}
				}
			}
			break;
		case VK_ENTER:
			{
				MenuItem *pcItem = FindMarked();
	
				if( pcItem != NULL )
				{
					if( pcItem->GetSubMenu() != NULL )
					{
						_OpenSelection();
					}
					else
					{
						pcItem->Invoke();
						_Close( false, true );
					}
				}
				break;
			}
		case 27:		// ESC
		{
			// A menu opened from a menu bar ends the whole session: the bar
			// drops its highlight and stops tracking, as when an item is
			// chosen.  A submenu just closes, back to its parent menu.
			Menu *pcSuper = GetSuperMenu();
			_Close( false, pcSuper != NULL && pcSuper->m->m_eLayout == ITEMS_IN_ROW );
		}
			Flush();
			break;
		default:
			View::KeyDown( pzString, pzRawString, nQualifiers );
	}
}


/** Draw the menu with the graphics::ControlLook: a menu bar or a popup's
 *  background, then each item (MenuItem::DrawItem()) that needs it. */
void Menu::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();

	if( m->m_eLayout == ITEMS_IN_ROW )
		pcLook->DrawMenuBar( cGraphics, this, GetBounds(), 0 );
	else
		pcLook->DrawMenuBackground( cGraphics, this, GetBounds(), 0 );

	for( MenuItem* pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->GetFrame().DoIntersect( cUpdateRect ) )
			pcItem->DrawItem( cGraphics );
	}
}

/***************************************************************************
 * NAME: FrameSized()
 * DESC: Inherited/Reimplemented from os::View 
 * NOTE: Look at os::View documentation for this function
 * SEE ALSO:
 **************************************************************************/
void Menu::FrameSized( const Point & cDelta )
{
	if( cDelta.x > 0.0f )
	{
		Rect cBounds = GetBounds();

		cBounds.left = cBounds.right - cDelta.x;
		Invalidate( cBounds );
		Flush();
	}
	else if( cDelta.x < 0.0f )
	{
		Rect cBounds = GetBounds();

		cBounds.left = cBounds.right - 2.0f;
		Invalidate( cBounds );
		Flush();
	}
}
/*******************************private members*****************************/

/***************************************************************************
 * NAME: _EndSession()
 * DESC: When a menuitem is clicked this function gets called to send information to the window
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
void Menu::_EndSession( MenuItem* pcSelItem )
{
	Menu *pcSuper = GetSuperMenu();

	if( NULL != pcSuper )
	{
		Window *pcWindow = pcSuper->GetWindow();

		if( NULL != pcWindow )
		{
			Message cMsg( M_MENU_EVENT );

			cMsg.AddPointer( "_item", pcSelItem /* GetSuperItem() */  );

			pcWindow->PostMessage( &cMsg, pcSuper );
		}
	}
	if( m->m_hTrackPort != -1 )
	{
		if( send_msg( m->m_hTrackPort, 1, &pcSelItem, sizeof( &pcSelItem ) ) < 0 )
		{
			dbprintf( "Error: Menu::EndSession() failed to send message to m_hTrackPort\n" );
		}
	}
}

/***************************************************************************
 * NAME: _SetCloseOnMouseUp()
 * DESC: Called from MouseUp().
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
void Menu::_SetCloseOnMouseUp( bool bFlag )
{
	MenuItem *pcItem;

	m->m_bCloseOnMouseUp = bFlag;

	for( pcItem = m->m_pcFirstItem; NULL != pcItem; pcItem = pcItem->_GetNext() )
	{
		if( pcItem->GetSubMenu() != NULL )
		{
			pcItem->GetSubMenu()->_SetCloseOnMouseUp( bFlag );
		}
	}
}

/***************************************************************************
 * NAME: _SetRoot()
 * DESC: Sets the root Menu fot this menu
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
void Menu::_SetRoot( Menu* pcRoot )
{
	m->m_pcRoot = pcRoot;

	MenuItem *pcTmp;

	for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp->GetSubMenu() != NULL )
		{
			pcTmp->GetSubMenu()->_SetRoot( pcRoot );
		}
	}
}

/***************************************************************************
 * NAME: _StartOpenTimer()
 * DESC: Starts the timer if set by TimerTick()
 * NOTE: Private
 * SEE ALSO: _TimerTick()
 **************************************************************************/
void Menu::_StartOpenTimer( bigtime_t nDelay )
{
	Looper *pcLooper = GetLooper();

	if( pcLooper != NULL )
	{
		pcLooper->Lock();
		pcLooper->AddTimer( this, 123, nDelay, true );
		pcLooper->Unlock();
	}
}

/***************************************************************************
 * NAME: _OpenSelection()
 * DESC: Opens selected item
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
void Menu::_OpenSelection()
{
	MenuItem *pcItem = FindMarked();

	if( pcItem == NULL )
	{
		return;
	}

	MenuItem *pcTmp;

	for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp == pcItem )
		{
			continue;
		}
		if( pcTmp->GetSubMenu() != NULL && pcTmp->GetSubMenu(  )->m->m_pcWindow != NULL )
		{
			pcTmp->GetSubMenu()->_Close( true, false );
			break;
		}
	}

	if( pcItem->GetSubMenu() == NULL || pcItem->GetSubMenu(  )->m->m_pcWindow != NULL )
	{
		return;
	}

	Rect cFrame = pcItem->GetFrame();
	Point cScrPos;

	Point cScreenRes( Desktop().GetResolution(  ) );

	Point cLeftTop( 0, 0 );

	ConvertToScreen( &cLeftTop );

	if( m->m_eLayout == ITEMS_IN_ROW )
	{
		cScrPos.x = cLeftTop.x + cFrame.left - m->m_cItemBorders.left;

		float nHeight = pcItem->GetSubMenu()->m->m_cSize.y;

		if( cLeftTop.y + GetBounds().Height(  ) + 1.0f + nHeight <= cScreenRes.y )
		{
			cScrPos.y = cLeftTop.y + GetBounds().Height(  ) + 1.0f;
		}
		else
		{
			cScrPos.y = cLeftTop.y - nHeight;
		}
	}
	else
	{
		float nHeight = pcItem->GetSubMenu()->m->m_cSize.y;

		cScrPos.x = cLeftTop.x + GetBounds().Width(  ) + 1.0f - 4.0f;
		if( cLeftTop.y + cFrame.top - m->m_cItemBorders.top + nHeight <= cScreenRes.y )
		{
			cScrPos.y = cLeftTop.y + cFrame.top - m->m_cItemBorders.top;
		}
		else
		{
			cScrPos.y = cLeftTop.y + cFrame.bottom - nHeight + m->m_cItemBorders.top + pcItem->GetSubMenu()->m->m_cItemBorders.bottom;
		}
	}
	m->m_bHasOpenChilds = true;

	pcItem->GetSubMenu()->Open( cScrPos );
}

/***************************************************************************
 * NAME: _Close()
 * DESC: Closes the menu based on what menu is highlighted
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
void Menu::_Close( bool bCloseChilds, bool bCloseParent )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	MenuItem *pcTmp;
	
	for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp->IsHighlighted() )
		{
			pcTmp->SetHighlighted( false );
		}
	}

	if( bCloseChilds )
	{
		for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
		{
			if( pcTmp->GetSubMenu() != NULL )
			{
				pcTmp->GetSubMenu()->_Close( bCloseChilds, bCloseParent );
			}
		}
	}
	
	if( m->m_pcWindow != NULL )
	{
		MenuWindow *pcWnd = m->m_pcWindow;

		m->m_pcWindow = NULL;	// Must clear this before we shutdown.
		pcWnd->ShutDown();

		Menu *pcParent = GetSuperMenu();

		if( pcParent != NULL )
		{
			Window *pcWnd = pcParent->m->m_pcWindow;
			
			if( pcWnd != NULL )
			{
				pcParent->MakeFocus( true );
			}
			pcParent->m->m_bHasOpenChilds = false;
			pcParent->m->m_bIsTracking = true;
		}
		
		if( m->m_cCloseMsgTarget.IsValid() )
		{
			m->m_cCloseMsgTarget.SendMessage( &m->m_cCloseMsg );
		}
	}
	#if 0
	/* This causes a freeze */
	if( m->m_bIsRootMenu && GetWindow() != NULL )
	{
		MakeFocus( false );
	}
	#endif


	

	if( bCloseParent )
	{
		Menu *pcParent = GetSuperMenu();

		if( pcParent != NULL )
		{
			pcParent->_Close( false, true );
		}
	}
	Flush();
	// A menu bar in a window: the focus goes back to the view that had it
	if( m->m_eLayout == ITEMS_IN_ROW && m->m_pcWindow == NULL && m->m_bIsTracking && GetWindow() != NULL )
		GetWindow()->_MenuBarClosed();
	m->m_bIsTracking = false;
}

/***************************************************************************
 * NAME: _SelectItem()
 * DESC: Selects the menuitem down the menu and then highlights it.
 * NOTE: Private
 * SEE ALSO: _SelectNext(), _SelectPrev()
 **************************************************************************/
void Menu::_SelectItem( MenuItem* pcItem)
{
	MenuItem *pcPrev = FindMarked();

	if( pcItem == pcPrev )
	{
		return;
	}
	
	if (pcPrev != NULL)
	{
		pcPrev->SetHighlighted( false );
	}

	if (pcItem != NULL && pcItem->IsSelectable())
	{
		pcItem->SetHighlighted( true );
	}
}

/***************************************************************************
 * NAME: _SelectPrev()
 * DESC: Selects the previous menuitem down the menu and then highlights it.
 * NOTE: Private
 * SEE ALSO: _SelectNext(), _SelectItem()
 **************************************************************************/
void Menu::_SelectPrev()
{
	MenuItem *pcTmp;
	MenuItem *pcPrev = NULL;

	for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp->IsHighlighted() )
		{
			if( pcPrev != NULL)
			{
				if (pcPrev->IsSelectable())
				{
					_SelectItem(pcPrev);
					Flush();
					return;
				}
				else  // now we are going to go up menuitems until we find a selectable item
				{
					int nIndex = GetIndexOf(pcPrev);  //get the index of previous
					do
					{
						pcPrev = GetItemAt(--nIndex); //get the item at next less index
					}	while (pcPrev != NULL && !pcPrev->IsSelectable());
					_SelectItem(pcPrev);
					Flush();
					return;
				}
			}
		}
		pcPrev = pcTmp;
	}

	if( m->m_eLayout == ITEMS_IN_COLUMN )
	{
		Menu *pcSuper = GetSuperMenu();

		if( pcSuper != NULL && pcSuper->m->m_eLayout == ITEMS_IN_ROW )
		{
			_Close( false, false );
		}
	}
	else
	{
		_SelectItem( m->m_pcFirstItem );
		Flush();
	}
}

/***************************************************************************
 * NAME: _SelectNext()
 * DESC: Selects the next menuitem down the menu and then highlights it.
 * NOTE: Private
 * SEE ALSO: _SelectPrev(), _SelectItem()
 **************************************************************************/
void Menu::_SelectNext()
{
	MenuItem *pcTmp;

	for( pcTmp = m->m_pcFirstItem; NULL != pcTmp; pcTmp = pcTmp->_GetNext() )
	{
		if( pcTmp->IsHighlighted()  || pcTmp->_GetNext(  ) == NULL )
		{
			if( pcTmp->_GetNext() != NULL)
			{
				if (pcTmp->_GetNext()->IsSelectable())  //so the next item is selectable
				{
					_SelectItem( pcTmp->_GetNext());
				}
				else  //we must traverse down until we find a selectable item
				{
					do
					{
						pcTmp = pcTmp->_GetNext();
					} while (pcTmp->_GetNext() != NULL && !pcTmp->IsSelectable());
					_SelectItem(pcTmp); //found the item now select it
				}
			}
			else
			{
				_SelectItem(pcTmp);
			}
			Flush();
			return;
		}
	}
}


void Menu::_SetOrClearShortcut( MenuItem* pcStart, bool bSet )
{
	Window* pcWnd = GetWindow();

	if( !pcWnd ) return;

	for( ; pcStart; pcStart = pcStart->_GetNext() )
	{
		if( pcStart->GetSubMenu() ) {
			_SetOrClearShortcut( pcStart->GetSubMenu()->m->m_pcFirstItem, bSet );
		}
		if( !( pcStart->GetShortcut() == "" ) ) {
			if( bSet ) {
				if( pcStart->m->m_pcMessage ) {
//					printf("SET   Shortcut( %s )\n",pcStart->GetShortcut().c_str() );
					pcWnd->AddShortcut( ShortcutKey( pcStart->GetShortcut() ), new Message( *pcStart->m->m_pcMessage ) );
				}
			} else {
				pcWnd->RemoveShortcut( ShortcutKey( pcStart->GetShortcut() ) );
//				printf("CLEAR Shortcut( %s )\n",pcStart->GetShortcut().c_str() );
			}
		}
	}
}

float Menu::_GetColumnWidth( int nColumn )
{
	return m->m_vColumnWidths[ nColumn ];
}

/***************************end of os::Menu*************************************/


/***************************beginning of MenuWindow*****************************/

/***************************************************************************
 * NAME: MenuWindow()
 * DESC: The window that is opened when you open a <enu.
 * NOTE: Private
 * SEE ALSO:
 **************************************************************************/
MenuWindow::MenuWindow( const Rect & cFrame, Menu * pcMenu ):Window( cFrame, "menu", "menu", WND_NO_BORDER | WND_SYSTEM )
{
	// If the machine is very loaded the previous window hosting the menu
	// might still own it, so we must wait til it terminates.
	while( pcMenu->GetWindow() != NULL )
	{
		snooze( 50000 );
	}
	m_pcMenu = pcMenu;
	AddChild( pcMenu );

	// Rounded corners, when the look has them: the window is cut to the
	// shape DrawMenuBackground() draws
	const float vRadius = graphics::ControlLook::Get()->GetMenuCornerRadius( pcMenu );
	const int nWidth = int( cFrame.Width() + 1.0f ), nHeight = int( cFrame.Height() + 1.0f );
	if( vRadius > 0.0f && nWidth > 0 && nHeight > 0 && nWidth <= 8192 && nHeight <= 8192 )
	{
		graphics::GraphicsImage cMask( IPoint( nWidth, nHeight ) );
		const Rect cBounds( 0, 0, nWidth - 1, nHeight - 1 );
		cMask.SetOperator( graphics::OPERATOR_CLEAR );
		cMask.FillRectangle( cBounds );
		cMask.SetOperator( graphics::OPERATOR_OVER );
		graphics::Shape cShape;
		cShape.RoundRectangle( cBounds, int( vRadius ) );
		graphics::Colour cSolid( 0.0, 0.0, 0.0, 1.0 );
		graphics::FillStyleSolid cFill( cSolid );
		cMask.SetFillStyle( cFill );
		cMask.FillShape( cShape );
		SetShapeMask( cMask.GetImage() );
	}
}

/**internal*/
MenuWindow::~MenuWindow()
{
	if( m_pcMenu != NULL )
	{
		RemoveChild( m_pcMenu );
	}
}
/************************end of MenuWindow**************************************/


void Menu::__ME_reserved_1__()
{
}

void Menu::__ME_reserved_2__()
{
}

void Menu::__ME_reserved_3__()
{
}

void Menu::__ME_reserved_4__()
{
}

void Menu::__ME_reserved_5__()
{
}

void MenuSeparator::__MS_reserved_1__()
{
}

void MenuSeparator::__MS_reserved_2__()
{
}

void MenuItem::__MI_reserved_1__()
{
}

void MenuItem::__MI_reserved_2__()
{
}

void MenuItem::__MI_reserved_3__()
{
}

void MenuItem::__MI_reserved_4__()
{
}

void MenuItem::__MI_reserved_5__()
{
}

void Menu::OpenItem( int nIndex )
{
	AutoLocker __lock__( &m->m_pcRoot->m->m_cMutex );
	MenuItem* pcItem = GetItemAt( nIndex );

	if( pcItem == NULL || !pcItem->IsEnabled() )
		return;
	if( m->m_eLayout == ITEMS_IN_ROW && m->m_pcWindow == NULL && GetWindow() != NULL )
		GetWindow()->_MenuBarOpened( this );
	MakeFocus( true );
	m->m_bIsTracking = true;
	_SelectItem( pcItem );
	if( pcItem->GetSubMenu() != NULL )
		_OpenSelection();
	Flush();
}
