// Menus: a disabled sub-menu's item, shortcuts lined up in their own column,
// check and radio items, and the look's menu shapes

#include <gtest/gtest.h>

#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/radiomenu.h>
#include <graphics/controllook.h>
#include <graphics/defaultcontrollook.h>

using namespace os;

TEST( Menu, DisabledSubMenuDisablesItsItem )
{
	Menu* pcMenu = new Menu( Rect(), "menu", ITEMS_IN_COLUMN );
	// Disabled before it is added
	Menu* pcEarly = new Menu( Rect(), "Early", ITEMS_IN_COLUMN );
	pcEarly->AddAction("Inside", new Message() );
	pcEarly->SetEnable( false );
	pcMenu->AddItem( pcEarly );
	EXPECT_FALSE( pcMenu->GetItemAt( 0 )->IsEnabled() );

	// Disabled after
	Menu* pcLate = new Menu( Rect(), "Late", ITEMS_IN_COLUMN );
	pcLate->AddAction("Inside", new Message() );
	pcMenu->AddItem( pcLate );
	EXPECT_TRUE( pcMenu->GetItemAt( 1 )->IsEnabled() );
	pcLate->SetEnable( false );
	EXPECT_FALSE( pcMenu->GetItemAt( 1 )->IsEnabled() );
	EXPECT_FALSE( pcLate->GetItemAt( 0 )->IsEnabled() );

	// And back
	pcEarly->SetEnable( true );
	EXPECT_TRUE( pcMenu->GetItemAt( 0 )->IsEnabled() );
	EXPECT_TRUE( pcEarly->GetItemAt( 0 )->IsEnabled() );
	delete pcMenu;
}

TEST( Menu, ShortcutsShareAColumn )
{
	Menu* pcMenu = new Menu( Rect(), "menu", ITEMS_IN_COLUMN );
	pcMenu->AddAction("New", new Message(), "CTRL+N" );
	pcMenu->AddAction("A much longer label", new Message(), "CTRL+SHIFT+O" );
	pcMenu->AddAction("Plain", new Message() );
	pcMenu->InvalidateLayout();

	// Every row is as wide as the widest, and the widest has room for the
	// longest label and the widest shortcut side by side
	const Rect cFirst = pcMenu->GetItemAt( 0 )->GetFrame();
	for( int i = 1; i < pcMenu->GetItemCount(); ++i )
	{
		EXPECT_FLOAT_EQ( cFirst.left, pcMenu->GetItemAt( i )->GetFrame().left );
		EXPECT_FLOAT_EQ( cFirst.right, pcMenu->GetItemAt( i )->GetFrame().right );
		EXPECT_GT( pcMenu->GetItemAt( i )->GetFrame().top, pcMenu->GetItemAt( i - 1 )->GetFrame().bottom );
	}
	MenuItem* pcLong = pcMenu->GetItemAt( 1 );
	EXPECT_GT( cFirst.Width(), pcLong->GetColumnWidth( 1 ) + pcLong->GetColumnWidth( 2 ) );
	// The shortcut column is the widest shortcut's
	EXPECT_GT( pcLong->GetColumnWidth( 2 ), pcMenu->GetItemAt( 0 )->GetColumnWidth( 2 ) );
	EXPECT_FLOAT_EQ( 0.0f, pcMenu->GetItemAt( 2 )->GetColumnWidth( 2 ) );
	EXPECT_GE( pcMenu->GetPreferredSize( false ).x, cFirst.Width() );
	delete pcMenu;
}

TEST( Menu, CheckAndRadioItems )
{
	Menu* pcMenu = new Menu( Rect(), "menu", ITEMS_IN_COLUMN );
	CheckMenu* pcCheck = new CheckMenu( "Wrap", new Message(), true );
	pcMenu->AddItem( pcCheck );
	EXPECT_TRUE( pcCheck->IsChecked() );
	pcCheck->SetChecked( false );
	EXPECT_FALSE( pcCheck->IsChecked() );

	RadioMenu* pcSizes = new RadioMenu( Rect(), "Size", ITEMS_IN_COLUMN );
	RadioMenuItem* pcSmall = new RadioMenuItem( "Small", new Message() );
	RadioMenuItem* pcLarge = new RadioMenuItem( "Large", new Message() );
	pcSizes->AddItem( pcSmall );
	pcSizes->AddItem( pcLarge );
	pcLarge->SetRadio( true );
	EXPECT_FALSE( pcSmall->GetRadio() );
	EXPECT_TRUE( pcLarge->GetRadio() );
	pcMenu->AddItem( pcSizes );
	EXPECT_EQ( 2, pcMenu->GetItemCount() );
	EXPECT_EQ( pcSizes, pcMenu->GetItemAt( 1 )->GetSubMenu() );
	delete pcMenu;
}

TEST( Menu, LookRoundsPopups )
{
	// The Pyro look rounds a popup's corners a little more than a button's
	graphics::DefaultControlLook cLook;
	EXPECT_GT( cLook.GetMenuCornerRadius( NULL ), 0.0f );
}
