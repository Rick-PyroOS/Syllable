/*  libos - os::ActionList: a window's actions, in categories
 *  Copyright (C) 2026 The Pyro developers
 *  (from Rick Caudill's dialog::ActionList in libdialog)
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <stdarg.h>
#include <algorithm>
#include <map>
#include <memory>

#include <gui/actionlist.h>
#include <gui/menu.h>
#include <gui/toolbar.h>
#include <gui/button.h>

using namespace os;

class ActionList::Private
{
public:
	std::vector< std::shared_ptr<Action> > cActions;
	std::map<String, String> cDisplayNames;
	std::list<String> cDisplayOrder;
	std::map<String, std::list<String> > cSeparatorsBefore;
	std::map<String, std::list<String> > cSeparatorsAfter;

	void CopyAllButActions( const Private& c )
	{
		cDisplayNames = c.cDisplayNames;
		cDisplayOrder = c.cDisplayOrder;
		cSeparatorsBefore = c.cSeparatorsBefore;
		cSeparatorsAfter = c.cSeparatorsAfter;
	}
};

namespace {

std::list<String> va_names( const char* pzFirst, va_list hArgs )
{
	std::list<String> cNames;
	for( const char* pz = pzFirst; pz != NULL; pz = va_arg( hArgs, const char* ) )
	{
		if( std::find( cNames.begin(), cNames.end(), String( pz ) ) == cNames.end() )
			cNames.push_back( pz );
	}
	return( cNames );
}

bool has( const std::list<String>& cList, const String& cName )
{
	return( std::find( cList.begin(), cList.end(), cName ) != cList.end() );
}

String plain( const String& cLabel )
{
	Action cTmp( "", "", cLabel, 0 );
	return( cTmp.GetPlainLabel() );
}

}

ActionList::ActionList()
{
	m = new Private;
}

ActionList::ActionList( const ActionList& cOther )
{
	m = new Private( *cOther.m );
}

ActionList& ActionList::operator=( const ActionList& cOther )
{
	if( this != &cOther )
		*m = *cOther.m;
	return( *this );
}

ActionList::~ActionList()
{
	delete m;
}

Action& ActionList::AddAction( const Action& cAction )
{
	return( AddAction( new Action( cAction ) ) );
}

Action& ActionList::AddAction( Action* pcAction )
{
	m->cActions.push_back( std::shared_ptr<Action>( pcAction ) );
	return( *pcAction );
}

Action& ActionList::AddAction( const String& cCategory, const String& cName, const String& cLabel, int nCode,
							   const String& cTip, const String& cShortcut, const String& cShortLabel, Image* pcImage )
{
	return( AddAction( new Action( cCategory, cName, cLabel, nCode, cTip, cShortcut, cShortLabel, pcImage ) ) );
}

bool ActionList::RemoveAction( const String& cName )
{
	for( size_t i = 0; i < m->cActions.size(); ++i )
	{
		if( m->cActions[i]->GetName() == cName )
		{
			m->cActions.erase( m->cActions.begin() + i );
			return( true );
		}
	}
	return( false );
}

void ActionList::Clear()
{
	m->cActions.clear();
}

Action* ActionList::FindAction( const String& cName ) const
{
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( m->cActions[i]->GetName() == cName )
			return( m->cActions[i].get() );
	return( NULL );
}

Action* ActionList::FindAction( const String& cCategory, const String& cName ) const
{
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( m->cActions[i]->GetCategory() == cCategory && m->cActions[i]->GetName() == cName )
			return( m->cActions[i].get() );
	return( NULL );
}

bool ActionList::Contains( const Action* pcAction ) const
{
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( m->cActions[i].get() == pcAction )
			return( true );
	return( false );
}

int ActionList::GetCount() const
{
	return( m->cActions.size() );
}

Action* ActionList::GetActionAt( int nIndex ) const
{
	if( nIndex < 0 || nIndex >= int( m->cActions.size() ) )
		return( NULL );
	return( m->cActions[nIndex].get() );
}

std::vector<Action*> ActionList::GetActions( const String& cCategory ) const
{
	std::vector<Action*> cList;
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( m->cActions[i]->GetCategory() == cCategory )
			cList.push_back( m->cActions[i].get() );
	return( cList );
}

std::list<String> ActionList::GetCategories() const
{
	// In the order first added
	std::list<String> cAdded;
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( !has( cAdded, m->cActions[i]->GetCategory() ) )
			cAdded.push_back( m->cActions[i]->GetCategory() );
	if( m->cDisplayOrder.empty() )
		return( cAdded );

	std::list<String> cRest;
	for( std::list<String>::iterator i = cAdded.begin(); i != cAdded.end(); ++i )
		if( !has( m->cDisplayOrder, *i ) )
			cRest.push_back( *i );

	std::list<String> cOrder;
	bool bRestPlaced = false;
	for( std::list<String>::const_iterator i = m->cDisplayOrder.begin(); i != m->cDisplayOrder.end(); ++i )
	{
		if( *i == "*" )
		{
			cOrder.insert( cOrder.end(), cRest.begin(), cRest.end() );
			bRestPlaced = true;
		}
		else if( has( cAdded, *i ) )
			cOrder.push_back( *i );
	}
	if( !bRestPlaced )
		cOrder.insert( cOrder.end(), cRest.begin(), cRest.end() );
	return( cOrder );
}

ActionList& ActionList::SetCategoryDisplayName( const String& cCategory, const String& cName )
{
	m->cDisplayNames[cCategory] = cName;
	return( *this );
}

String ActionList::GetCategoryDisplayName( const String& cCategory ) const
{
	std::map<String, String>::const_iterator i = m->cDisplayNames.find( cCategory );
	return( i != m->cDisplayNames.end() ? i->second : cCategory );
}

ActionList& ActionList::SetCategoryDisplayOrder( const std::list<String>& cCategories )
{
	m->cDisplayOrder = cCategories;
	return( *this );
}

ActionList& ActionList::SetCategoryDisplayOrder( const char* pzCategory, ... )
{
	va_list hArgs;
	va_start( hArgs, pzCategory );
	m->cDisplayOrder = va_names( pzCategory, hArgs );
	va_end( hArgs );
	return( *this );
}

std::list<String> ActionList::GetCategoryDisplayOrder() const
{
	return( m->cDisplayOrder );
}

ActionList& ActionList::SetSeparatorBefore( const String& cCategory, const std::list<String>& cNames )
{
	m->cSeparatorsBefore[cCategory] = cNames;
	return( *this );
}

ActionList& ActionList::SetSeparatorBefore( const String& cCategory, const char* pzName, ... )
{
	va_list hArgs;
	va_start( hArgs, pzName );
	m->cSeparatorsBefore[cCategory] = va_names( pzName, hArgs );
	va_end( hArgs );
	return( *this );
}

bool ActionList::HasSeparatorBefore( const String& cCategory, const String& cName ) const
{
	std::map<String, std::list<String> >::const_iterator i = m->cSeparatorsBefore.find( cCategory );
	return( i != m->cSeparatorsBefore.end() && has( i->second, cName ) );
}

ActionList& ActionList::SetSeparatorAfter( const String& cCategory, const std::list<String>& cNames )
{
	m->cSeparatorsAfter[cCategory] = cNames;
	return( *this );
}

ActionList& ActionList::SetSeparatorAfter( const String& cCategory, const char* pzName, ... )
{
	va_list hArgs;
	va_start( hArgs, pzName );
	m->cSeparatorsAfter[cCategory] = va_names( pzName, hArgs );
	va_end( hArgs );
	return( *this );
}

bool ActionList::HasSeparatorAfter( const String& cCategory, const String& cName ) const
{
	std::map<String, std::list<String> >::const_iterator i = m->cSeparatorsAfter.find( cCategory );
	return( i != m->cSeparatorsAfter.end() && has( i->second, cName ) );
}

ActionList ActionList::FilterTo( const std::list<String>& cCategories ) const
{
	ActionList cList;
	cList.m->CopyAllButActions( *m );
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( has( cCategories, m->cActions[i]->GetCategory() ) )
			cList.m->cActions.push_back( m->cActions[i] );
	return( cList );
}

ActionList ActionList::FilterTo( const char* pzCategory, ... ) const
{
	va_list hArgs;
	va_start( hArgs, pzCategory );
	std::list<String> cCategories = va_names( pzCategory, hArgs );
	va_end( hArgs );
	return( FilterTo( cCategories ) );
}

ActionList ActionList::FilterOut( const std::list<String>& cCategories ) const
{
	ActionList cList;
	cList.m->CopyAllButActions( *m );
	for( size_t i = 0; i < m->cActions.size(); ++i )
		if( !has( cCategories, m->cActions[i]->GetCategory() ) )
			cList.m->cActions.push_back( m->cActions[i] );
	return( cList );
}

ActionList ActionList::FilterOut( const char* pzCategory, ... ) const
{
	va_list hArgs;
	va_start( hArgs, pzCategory );
	std::list<String> cCategories = va_names( pzCategory, hArgs );
	va_end( hArgs );
	return( FilterOut( cCategories ) );
}

void ActionList::_AddItems( Menu* pcMenu, const String& cCategory, bool bShowImages ) const
{
	for( size_t i = 0; i < m->cActions.size(); ++i )
	{
		Action* pcAction = m->cActions[i].get();
		if( pcAction->GetCategory() != cCategory || !pcAction->IsVisible() )
			continue;
		// No separator first, or two in a row
		if( HasSeparatorBefore( cCategory, pcAction->GetName() ) && pcMenu->GetItemCount() > 0 &&
		    dynamic_cast<MenuSeparator*>( pcMenu->GetItemAt( pcMenu->GetItemCount() - 1 ) ) == NULL )
			pcMenu->AddItem( new MenuSeparator() );
		pcMenu->AddItem( pcAction->AsMenuItem( bShowImages ) );
		if( HasSeparatorAfter( cCategory, pcAction->GetName() ) )
			pcMenu->AddItem( new MenuSeparator() );
	}
	// Nor last
	int nLast = pcMenu->GetItemCount() - 1;
	if( nLast >= 0 && dynamic_cast<MenuSeparator*>( pcMenu->GetItemAt( nLast ) ) != NULL )
		delete pcMenu->RemoveItem( nLast );
}

Menu* ActionList::AsMenu( Menu* pcBar, bool bShowImages ) const
{
	std::list<String> cCategories = GetCategories();
	if( pcBar == NULL && cCategories.size() == 1 )
	{
		Menu* pcMenu = new Menu( Rect(), plain( GetCategoryDisplayName( cCategories.front() ) ), ITEMS_IN_COLUMN );
		_AddItems( pcMenu, cCategories.front(), bShowImages );
		return( pcMenu );
	}
	if( pcBar == NULL )
		pcBar = new Menu( Rect(), "action_menu", ITEMS_IN_ROW, CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT );
	for( std::list<String>::iterator i = cCategories.begin(); i != cCategories.end(); ++i )
	{
		Menu* pcMenu = new Menu( Rect(), plain( GetCategoryDisplayName( *i ) ), ITEMS_IN_COLUMN );
		_AddItems( pcMenu, *i, bShowImages );
		if( pcMenu->GetItemCount() > 0 )
			pcBar->AddItem( pcMenu );
		else
			delete pcMenu;
	}
	return( pcBar );
}

Menu* ActionList::AsPopupMenu( bool bShowImages ) const
{
	Menu* pcMenu = new Menu( Rect(), "action_popup", ITEMS_IN_COLUMN );
	std::list<String> cCategories = GetCategories();
	for( std::list<String>::iterator i = cCategories.begin(); i != cCategories.end(); ++i )
	{
		int nBefore = pcMenu->GetItemCount();
		if( nBefore > 0 )
			pcMenu->AddItem( new MenuSeparator() );
		_AddItems( pcMenu, *i, bShowImages );
		if( pcMenu->GetItemCount() == nBefore + 1 && nBefore > 0 )	// nothing but the separator
			delete pcMenu->RemoveItem( nBefore );
	}
	return( pcMenu );
}

ToolBar* ActionList::AsToolBar( ToolBar* pcBar, bool bSeparators, bool bShortLabels, bool bShowImages ) const
{
	if( pcBar == NULL )
		pcBar = new ToolBar( Rect(), "action_toolbar", CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT );
	std::list<String> cCategories = GetCategories();
	bool bAny = false;
	int nSeparator = 0;
	for( std::list<String>::iterator i = cCategories.begin(); i != cCategories.end(); ++i )
	{
		bool bFirst = true;
		for( size_t j = 0; j < m->cActions.size(); ++j )
		{
			Action* pcAction = m->cActions[j].get();
			if( pcAction->GetCategory() != *i || !pcAction->IsVisible() )
				continue;
			if( bFirst && bAny && bSeparators )
				pcBar->AddSeparator( String( "separator" ) + String().Format( "%d", nSeparator++ ) );
			bFirst = false;
			bAny = true;
			pcBar->AddChild( pcAction->AsButton( bShowImages, bShortLabels ), ToolBar::TB_FIXED_WIDTH );
		}
	}
	return( pcBar );
}
