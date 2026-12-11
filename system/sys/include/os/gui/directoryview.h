/*  libos - DirectoryView: a folder's files in a table
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 Syllable Team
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#ifndef __F_GUI_DIRECTORYVIEW_H__
#define __F_GUI_DIRECTORYVIEW_H__

#include <sys/stat.h>
#include <gui/folderview.h>
#include <util/string.h>

namespace os
{

class Message;

/** \brief One file of a DirectoryView: its name and stat() data.
 * \sa DirectoryView::GetFile()
 *****************************************************************************/
class FileRow
{
public:
	FileRow() : m_sStat() {}
	FileRow( const String& cName, const struct stat& sStat ) : m_cName( cName ), m_sStat( sStat ) {}

	const String GetName() const { return( m_cName ); }
	struct stat GetFileStat() const { return( m_sStat ); }

private:
	friend class DirectoryView;

	String		m_cName;
	struct stat	m_sStat;
};

/** \brief A folder's files in a table, that you can move around in.
 * \ingroup gui
 * \par Description:
 *	The files of one folder, a row each, with their size, kind and date,
 *	sorted by any column.  Double-click (or Enter) on a folder opens it;
 *	on a file it calls Invoked() and sends the list's message.  Backspace
 *	goes to the parent folder.  Rows are added and removed as files come
 *	and go.
 * \par
 *	DirectoryView is a FolderView in its details view (an ItemList over a
 *	FolderModel); the ItemList calls (GetSelection(), Select(), on_*()
 *	handlers...) work on it.  It used to be a ListView; the ListView
 *	calls it inherited (GetRow(), GetRowCount(), GetFirstSelected()...)
 *	are gone: use GetFileCount(), GetFile() and the ItemList selection.
 * \sa FolderView, FolderModel
 *****************************************************************************/
class DirectoryView : public FolderView
{
public:
	/** The mode flags (the ListView ones it took before).  F_MULTI_SELECT
	 *  and F_NO_HEADER work; the others are taken and do nothing (the
	 *  list has no border of its own, and always sorts by the column
	 *  title clicked) */
	enum { F_MULTI_SELECT = 0x0001,
	       F_NO_AUTO_SORT = 0x0002,
	       F_RENDER_BORDER = 0x0004,
	       F_DONT_SCROLL = 0x0008,
	       F_NO_HEADER = 0x0010,
	       F_NO_COL_REMAP = 0x0020,
	       F_NO_SORT = 0x0040 };

	DirectoryView( const Rect& cFrame, const String& cPath,
		       uint32 nModeFlags = F_MULTI_SELECT | F_RENDER_BORDER,
		       uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		       uint32 nViewFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~DirectoryView();

	/** Read the folder again */
	void ReRead();
	void SetPath( const String& cPath );
	String GetPath() const;

	/** The number of files shown */
	int GetFileCount() const;
	/** A row's file.  The FileRow is the view's own and changes on the
	 *  next call; NULL for a row that isn't there */
	FileRow* GetFile( int nRow ) const;

	/** The folder changed (opened, gone up, SetPath()).  Does nothing;
	 *  the message from SetDirChangeMsg() is sent as well */
	virtual void DirChanged( const String& cNewPath );
	/** Rows were invoked (double-click, Enter) that are files, not folders
	 *  (those open in the view).  Does nothing; the list's message is
	 *  sent as well */
	virtual void Invoked( int nFirstRow, int nLastRow );
	/** The selection is being dragged from cPos: the default drags the
	 *  selected files' paths ("file/path") */
	virtual bool DragSelection( const Point& cPos );

	virtual void HandleMessage( Message* pcMessage );
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();
	virtual void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );

private:
	DirectoryView& operator=( const DirectoryView& );
	DirectoryView( const DirectoryView& );

	class Private;
	Private* m;
};

} // End of namespace

#endif // __F_GUI_DIRECTORYVIEW_H__
