/*  libos - FolderView: a folder's files as icons, a list or a table
 *  Copyright (C) 2026 The Pyro developers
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
 */

#ifndef __F_GUI_FOLDERVIEW_H__
#define __F_GUI_FOLDERVIEW_H__

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <util/string.h>

#include <sys/stat.h>
#include <functional>
#include <vector>

namespace os
{

class Message;

/** \brief The files in one folder, for an ItemList.
 * \par Description:
 *	Reads the folder's names and stat() data when the path is set (that is
 *	fast even for thousands of files); the type names and icons come from
 *	the registrar only for the rows the list draws, and are kept.  Folders
 *	come first, then names in the order people read them ("file9" before
 *	"file10").  Hidden files (names starting with ".") are left out unless
 *	SetShowHidden().
 * \par
 *	The model doesn't watch the folder itself; FolderView does, and calls
 *	EntryCreated() and EntryRemoved().
 * \sa FolderView
 *****************************************************************************/
class FolderModel : public ItemModel
{
public:
	/** The table columns (FolderView's details view) */
	enum Column { COLUMN_NAME, COLUMN_SIZE, COLUMN_KIND, COLUMN_MODIFIED };

	FolderModel();
	~FolderModel();

	/** Read a folder.  Returns false (and is empty) if it can't be read */
	bool SetPath( const String& cPath );
	String GetPath() const;
	/** Read the folder again */
	bool Reload();

	void SetShowHidden( bool bShow );
	bool IsShowHidden() const;
	/** The icon size asked from the registrar (16, 24, 48...); changing it
	 *  drops the icons loaded so far */
	void SetIconSize( int nSize );
	int GetIconSize() const;

	/** Sort by a column; folders stay first.  Sends ModelReset() */
	void Sort( Column eColumn, bool bAscending );
	Column GetSortColumn() const;
	bool IsSortAscending() const;

	String GetName( ItemIndex nIndex ) const;
	/** The full path of a row */
	String GetEntryPath( ItemIndex nIndex ) const;
	bool IsDirectory( ItemIndex nIndex ) const;
	const struct stat& GetStat( ItemIndex nIndex ) const;
	/** The registrar's type name ("Text", "Folder"...), loaded on first use */
	String GetKind( ItemIndex nIndex ) const;
	/** The row with this name, or -1 */
	ItemIndex IndexOf( const String& cName ) const;

	/** A file appeared in the folder: insert it in its sorted place.
	 *  Returns its row, or -1 (hidden, or it is already there) */
	ItemIndex EntryCreated( const String& cName );
	/** A file went: remove its row.  Returns the row it had, or -1 */
	ItemIndex EntryRemoved( const String& cName );
	/** A file changed (size, date): read its stat() again */
	ItemIndex EntryChanged( const String& cName );

	// From ItemModel
	virtual int GetCount() const;
	virtual void GetItem( ItemIndex nIndex, ItemData* psItem ) const;
	virtual String GetSearchText( ItemIndex nIndex ) const;

private:
	FolderModel( const FolderModel& );
	FolderModel& operator=( const FolderModel& );

	class Private;
	Private* m;
};

/** \brief A folder's files, as icons, a list or a table, that keeps up
 *  with changes on disk.
 * \ingroup gui
 * \par Description:
 *	An ItemList over a FolderModel.  Double-click (or Enter) on a folder
 *	opens it in the view; on a file it calls on_file_invoked(), or, when
 *	nothing handles that, launches the file through the registrar.
 *	Backspace or Alt+Up goes to the parent folder.  A NodeMonitor on the folder adds and removes rows as files
 *	come and go, keeping the selection.
 * \par
 *	VIEW_ICONS is a grid of 48 point icons; VIEW_LIST rows with a 24 point
 *	icon, the name and the kind; VIEW_DETAILS a table of name, size, kind
 *	and date that sorts by any column.
 * \par
 *	This takes over from IconDirectoryView; the file operations (new
 *	folder, rename, delete, copy and paste, drag and drop) are not here yet.
 *****************************************************************************/
class FolderView : public ItemList
{
public:
	enum ViewMode { VIEW_ICONS, VIEW_LIST, VIEW_DETAILS };

	FolderView( const Rect& cFrame, const String& cName, const String& cPath, uint32 nResizeMask = CF_FOLLOW_ALL );
	~FolderView();

	/** Show a folder; false (and the old one stays) if it can't be read */
	bool SetPath( const String& cPath );
	String GetPath() const;
	/** Go to the parent folder; false at "/" */
	bool GoUp();
	void Reload();

	void SetViewMode( ViewMode eMode );
	ViewMode GetViewMode() const;
	void SetShowHidden( bool bShow );
	bool IsShowHidden() const;
	/** Launch files through the registrar on invoke when nothing handles
	 *  on_file_invoked() (default true) */
	void SetAutoLaunch( bool bAutoLaunch );

	FolderModel* GetFolderModel() const;
	/** The full paths of the selected rows */
	void GetSelectedPaths( std::vector<String>* pcPaths ) const;

	/** The folder changed (SetPath(), opening a folder, GoUp()) */
	HandlerId on_path_changed( std::function<void( const String& cPath )> fnHandler );
	/** A file (not a folder) was invoked */
	HandlerId on_file_invoked( std::function<void( const String& cPath )> fnHandler );
	bool remove_handler( HandlerId nId );
	/** Sent, with a "path", when the folder changes (as IconDirectoryView's) */
	void SetDirChangeMsg( Message* pcMessage );

	// From View
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void HandleMessage( Message* pcMessage );

private:
	FolderView( const FolderView& );
	FolderView& operator=( const FolderView& );

	void _Invoked( ItemIndex nIndex );
	void _Watch();
	void _Reselect( const std::vector<String>& cNames, const String& cCurrent );

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_FOLDERVIEW_H__
