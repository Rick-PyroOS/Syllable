/*  libos - os::ActionList: a window's actions, in categories
 *  Copyright (C) 2026 The Pyro developers
 *  (from Rick Caudill's dialog::ActionList in libdialog)
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_ACTIONLIST_H__
#define __F_GUI_ACTIONLIST_H__

#include <gui/action.h>
#include <util/string.h>
#include <list>
#include <vector>

namespace os
{

class Menu;
class ToolBar;

/** Actions in categories, made into menus and toolbars.
 * \ingroup gui
 * \par Description:
 *	The categories become menus, in the order the first action of each was
 *	added unless SetCategoryDisplayOrder() says otherwise, under their
 *	display names (SetCategoryDisplayName(), else the category).  Actions
 *	keep the order they were added in.
 *
 *	A list owns its actions; a copy, and FilterTo() and FilterOut(),
 *	share them (changing an action in one changes it in all), so a
 *	toolbar can be made from some of a window's actions:
 * \code
 *	BuildToolBar( GetActionList().FilterTo( "File", "Edit", NULL ) );
 * \endcode
 * \sa os::Action, os::Window::GetActionList()
 *****************************************************************************/
class ActionList
{
public:
	ActionList();
	/** Shares the actions */
	ActionList( const ActionList& cOther );
	ActionList& operator=( const ActionList& cOther );
	~ActionList();

	// --- The actions -------------------------------------------------------

	/** A copy of cAction (Action( ... ).SetLabel( ... ) style) */
	Action& AddAction( const Action& cAction );
	/** pcAction, owned */
	Action& AddAction( Action* pcAction );
	Action& AddAction( const String& cCategory, const String& cName, const String& cLabel, int nCode,
					   const String& cTip = "", const String& cShortcut = "", const String& cShortLabel = "", Image* pcImage = NULL );
	bool RemoveAction( const String& cName );
	void Clear();

	/** \return NULL if there is none */
	Action* FindAction( const String& cName ) const;
	Action* FindAction( const String& cCategory, const String& cName ) const;
	bool Contains( const Action* pcAction ) const;
	int GetCount() const;
	Action* GetActionAt( int nIndex ) const;
	/** In the order they were added */
	std::vector<Action*> GetActions( const String& cCategory ) const;

	// --- Categories ----------------------------------------------------------

	/** In display order */
	std::list<String> GetCategories() const;
	ActionList& SetCategoryDisplayName( const String& cCategory, const String& cName );
	String GetCategoryDisplayName( const String& cCategory ) const;
	/** Categories not named go where "*" is, else after these. */
	ActionList& SetCategoryDisplayOrder( const std::list<String>& cCategories );
	/** NULL-terminated */
	ActionList& SetCategoryDisplayOrder( const char* pzCategory, ... );
	std::list<String> GetCategoryDisplayOrder() const;

	/** A separator before (or after) these actions in their menu */
	ActionList& SetSeparatorBefore( const String& cCategory, const std::list<String>& cNames );
	ActionList& SetSeparatorBefore( const String& cCategory, const char* pzName, ... );
	bool HasSeparatorBefore( const String& cCategory, const String& cName ) const;
	ActionList& SetSeparatorAfter( const String& cCategory, const std::list<String>& cNames );
	ActionList& SetSeparatorAfter( const String& cCategory, const char* pzName, ... );
	bool HasSeparatorAfter( const String& cCategory, const String& cName ) const;

	// --- Parts ---------------------------------------------------------------

	/** Only these categories (NULL-terminated), sharing the actions */
	ActionList FilterTo( const char* pzCategory, ... ) const;
	ActionList FilterTo( const std::list<String>& cCategories ) const;
	/** All but these categories */
	ActionList FilterOut( const char* pzCategory, ... ) const;
	ActionList FilterOut( const std::list<String>& cCategories ) const;

	// --- Widgets -------------------------------------------------------------

	/** A menu per category, in pcBar (or a new ITEMS_IN_ROW menu); with
	 *  one category and no pcBar, that category's menu alone.  Hidden
	 *  actions are left out.  The items send Window's WM_ACTION: set the
	 *  target to the window that has the actions (Window::BuildMenuBar()
	 *  does). */
	Menu* AsMenu( Menu* pcBar = NULL, bool bShowImages = true ) const;
	/** One column menu, the categories separated (a context menu). */
	Menu* AsPopupMenu( bool bShowImages = true ) const;
	/** A button per action into pcBar (or a new ToolBar), with a
	 *  separator between categories. */
	ToolBar* AsToolBar( ToolBar* pcBar = NULL, bool bSeparators = true, bool bShortLabels = true, bool bShowImages = true ) const;

private:
	void _AddItems( Menu* pcMenu, const String& cCategory, bool bShowImages ) const;

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_ACTIONLIST_H__
