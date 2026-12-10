#include <string.h>
#include <gui/radiomenu.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <math.h>

using namespace os;



RadioMenuItem::RadioMenuItem(const os::String& cLabel,os::Message* msg) : MenuItem(cLabel,msg)
{
	m_bRadio = false;
	m_Highlighted = false;
	m_Enabled = true;
	//m_bIsSelectable = true;

}

/** Draw the item, then its mark in the gutter, on or off
 *  (ControlLook::DrawMenuMark()) */
void RadioMenuItem::DrawItem( graphics::Graphics& cGraphics )
{
	MenuItem::DrawItem( cGraphics );
	if( GetSuperMenu() == NULL )
		return;
	const Rect cGutter = GetGutterFrame();
	const float s = 14.0f;
	const float x = floor( cGutter.left + ( cGutter.Width() + 1.0f - s ) / 2.0f );
	const float y = floor( cGutter.top + ( cGutter.Height() + 1.0f - s ) / 2.0f );
	uint32 nState = m_bRadio ? graphics::ControlLook::STATE_CHECKED : 0;
	if( !IsEnabled() )
		nState |= graphics::ControlLook::STATE_DISABLED;
	else if( IsHighlighted() )
		nState |= graphics::ControlLook::STATE_SELECTED;
	graphics::ControlLook::Get()->DrawMenuMark( cGraphics, GetSuperMenu(), Rect( x, y, x + s - 1.0f, y + s - 1.0f ), graphics::ControlLook::MENU_MARK_RADIO, nState );
}

Point RadioMenuItem::GetContentSize() const
{
	Menu *pcMenu = GetSuperMenu();

	if( pcMenu != NULL )
	{
		font_height sHeight;

		pcMenu->GetFontHeight( &sHeight );

		return ( Point( pcMenu->GetStringWidth( GetLabel() ) + 14, sHeight.ascender + sHeight.descender + sHeight.line_gap ) );
	}

	return ( Point( 0.0f, 0.0f ) );
}

bool RadioMenuItem::GetRadio()
{
	return m_bRadio;
}

void RadioMenuItem::SetRadio(bool b)
{
	m_bRadio = b;
	Draw();
}

void RadioMenuItem::SetHighlighted( bool bHighlighted )
{
	m_Highlighted = bHighlighted;
	MenuItem::SetHighlighted( bHighlighted );
}


RadioMenu::RadioMenu( Rect cFrame, const String& cName, MenuLayout_e eLayout,uint32 nResizeMask,uint32 nFlags) : os::Menu(cFrame,cName,eLayout,nResizeMask,nFlags)
{
}

void RadioMenu::MouseDown(const os::Point &cPosition, uint32 nButtons)
{
	if( GetBounds().DoIntersect( cPosition ) )
	{
		RadioMenuItem *pcItem = (RadioMenuItem*)FindMarked();
		for( int i = 0; i < GetItemCount(); i++ )
		{
			os::RadioMenuItem* pcSubItem = (RadioMenuItem*) GetItemAt(i);
			if (pcItem != pcSubItem)
				pcSubItem->SetRadio( false );
		}
		pcItem->SetRadio(true);
		Flush();
		Sync();
	}
	Menu::MouseDown(cPosition,nButtons);
}


bool RadioMenu::AddItem(os::RadioMenuItem* pcItem)
{
	return AddItem(pcItem,GetItemCount());
}

bool RadioMenu::AddItem(os::RadioMenuItem* pcItem, int nIndex)
{
	return Menu::AddItem(pcItem,nIndex);
}




