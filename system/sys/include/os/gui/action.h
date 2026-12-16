/*  libos - os::Action: one thing a window can do
 *  Copyright (C) 2026 The Pyro developers
 *  (from Rick Caudill's dialog::Action in libdialog)
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_ACTION_H__
#define __F_GUI_ACTION_H__

#include <util/string.h>
#include <functional>

namespace os
{

class Image;
class Message;
class Handler;
class MenuItem;
class Button;

/** One thing a window can do: Save, Copy, Show Toolbar.
 * \ingroup gui
 * \par Description:
 *	An Action holds what a command is (a category, which becomes its menu,
 *	and a name unique in its window), how it is shown (a label, a short
 *	label for a toolbar, a tooltip, a shortcut, an icon), its state
 *	(enabled, visible, checked) and what it does (a message, a function,
 *	or both).  Menus and toolbars are made from actions
 *	(Window::BuildMenuBar(), ActionList::AsMenu(), AsToolBar()), and the
 *	items made from one follow it: disable the action and its menu item and
 *	toolbar button are disabled.  Hiding one, or adding and removing
 *	actions, rebuilds a window's bars.
 *
 *	Actions are also what the window tells others it can do (the
 *	accessibility interface, the Assistant).
 *
 *	A label may mark a letter with '_' ("_Save"); the underscore isn't
 *	shown.
 * \par Example:
 * \code
 *	AddAction( Action( "File", "save", "_Save", M_SAVE )
 *		.SetShortcut( "CTRL+S" ).SetIcon( "document-save" ).SetTip( "Save the document" ) );
 *	AddAction( Action( "View", "wrap", "Word wrap", 0 ).SetCheckable( true )
 *		.SetHandler( [this]( Action& a ) { m_pcText->SetWrap( a.IsChecked() ); } ) );
 *	BuildMenuBar();
 *	...
 *	FindAction( "save" )->SetEnable( bModified );
 * \endcode
 * \sa os::ActionList, os::Window::AddAction()
 *****************************************************************************/
class Action
{
public:
	/** What changed, for SetChangeHandler() */
	enum Change {
		CHANGED_LABEL		= 0x0001,	///< Label or short label
		CHANGED_TIP			= 0x0002,
		CHANGED_SHORTCUT	= 0x0004,
		CHANGED_ICON		= 0x0008,
		CHANGED_ENABLED		= 0x0010,
		CHANGED_VISIBLE		= 0x0020,
		CHANGED_CHECKED		= 0x0040,
		CHANGED_OTHER		= 0x0080,	///< Category, name, message, checkable, group
		CHANGED_DESTROYED	= 0x8000	///< The action is being deleted
	};

	typedef std::function<void( Action& )> TriggerHandler;
	typedef std::function<void( Action&, uint32 nChanged )> ChangeHandler;

public:
	/** nCode: the message code sent when it is triggered (0 for none: use
	 *  SetHandler()).  pcImage is owned. */
	Action( const String& cCategory, const String& cName, const String& cLabel, int nCode,
			const String& cTip = "", const String& cShortcut = "", const String& cShortLabel = "", Image* pcImage = NULL );
	/** The label is the name. */
	Action( const String& cCategory, const String& cName, int nCode );
	/** pcMessage (owned) is sent when it is triggered. */
	Action( const String& cCategory, const String& cName, const String& cLabel, Message* pcMessage );
	/** A copy has everything but the change handlers. */
	Action( const Action& cOther );
	Action& operator=( const Action& cOther );
	~Action();

	// --- What it is -------------------------------------------------------

	String GetCategory() const;
	Action& SetCategory( const String& cCategory );
	/** Unique in its window: what FindAction() looks for. */
	String GetName() const;
	Action& SetName( const String& cName );

	// --- How it is shown --------------------------------------------------

	/** As given, with any '_' */
	String GetLabel() const;
	Action& SetLabel( const String& cLabel );
	/** The label without the '_' */
	String GetPlainLabel() const;
	/** For a toolbar button; "" for the label */
	String GetShortLabel() const;
	Action& SetShortLabel( const String& cLabel );
	String GetTip() const;
	Action& SetTip( const String& cTip );
	/** As a menu shows it: "CTRL+S" */
	String GetShortcut() const;
	Action& SetShortcut( const String& cShortcut );
	/** An icon: a theme icon name ("document-save") or an SVG file's path. */
	String GetIcon() const;
	Action& SetIcon( const String& cIcon );
	/** An icon as an image (owned); SetIcon( String ) comes first. */
	Image* GetImage() const;
	Action& SetImage( Image* pcImage );
	/** A copy of the icon for a menu item or button (theirs to delete);
	 *  NULL if none. */
	Image* MakeImage() const;

	// --- State --------------------------------------------------------------

	bool IsEnabled() const;
	Action& SetEnable( bool bEnabled );
	/** Hidden actions are left out of menus and toolbars. */
	bool IsVisible() const;
	Action& SetVisible( bool bVisible );
	/** On or off: triggering it flips it (a check mark in a menu, a
	 *  toggle button in a toolbar). */
	bool IsCheckable() const;
	Action& SetCheckable( bool bCheckable );
	bool IsChecked() const;
	Action& SetChecked( bool bChecked );
	/** Checkable actions with the same group are radio items: triggering
	 *  one checks it and unchecks the others.  Group names are shared by
	 *  the whole application: make them unique ("editor/align"). */
	String GetRadioGroup() const;
	Action& SetRadioGroup( const String& cGroup );
	/** libdialog's name: the group is the category. */
	Action& SetMutuallyExclusive( bool bExclusive );
	bool IsMutuallyExclusive() const;

	// --- What it does -------------------------------------------------------

	int GetCode() const;
	Action& SetCode( int nCode );
	/** The message sent when triggered (NULL for none); a copy goes out
	 *  each time, with "action" (the name) and, for a checkable one,
	 *  "checked" added. */
	Message* GetMessage() const;
	Action& SetMessage( Message* pcMessage );
	/** Where the message goes; NULL (the default) for the window. */
	Handler* GetTarget() const;
	Action& SetTarget( Handler* pcTarget );
	/** Called when triggered, on the window's thread, before the message
	 *  is sent. */
	Action& SetHandler( TriggerHandler fnHandler );

	/** As a click on it: nothing if disabled; else flips a checkable one,
	 *  calls the handler and sends the message (to the target, else
	 *  pcDefaultTarget). */
	void Trigger( Handler* pcDefaultTarget = NULL );

	/** The action a WM_ACTION message (from an item, button or shortcut
	 *  made from it) is for, if it still exists; else NULL.  Windows do
	 *  these themselves; a looper that isn't a window can call this and
	 *  Trigger(). */
	static Action* FromMessage( const Message* pcMessage );

	// --- Followers ----------------------------------------------------------

	/** Called with the Change bits after each change.
	 * \return an id for RemoveChangeHandler() */
	int AddChangeHandler( ChangeHandler fnHandler );
	void RemoveChangeHandler( int nId );

	// --- Widgets ------------------------------------------------------------

	/** A menu item that follows the action (a check item if it is
	 *  checkable).  It sends WM_ACTION to its menu's target, a window or
	 *  a view in one, and the window triggers the action. */
	MenuItem* AsMenuItem( bool bShowImage = true );
	/** A flat toolbar button that follows the action, with its icon over
	 *  the short label (or the label), and its tip as the tooltip. */
	Button* AsButton( bool bShowImage = true, bool bShortLabel = true );

private:
	void _Changed( uint32 nChanged );

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_ACTION_H__
