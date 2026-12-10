/*  libos - FolderFileOps: FolderView's file operations
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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

#ifndef __F_GUI_FOLDERFILEOPS_H__
#define __F_GUI_FOLDERFILEOPS_H__

#include <gui/folderview.h>
#include <storage/path.h>

namespace os
{

class Menu;
class Catalog;
class RegistrarManager;

/** \internal What FolderView::SetFileOperations() turns on (what
 *  IconDirectoryView did): the context menus and what they do, Delete and
 *  F5, and dragging files out of the view and dropping them in.  Each
 *  call returns true when it handled the event, else the view goes on
 *  as usual */
class FolderFileOps
{
public:
	FolderFileOps();
	~FolderFileOps();

	bool MouseDown( FolderView* pcView, const Point& cPosition, uint32 nButtons );
	bool MouseMove( FolderView* pcView, const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	bool MouseUp( FolderView* pcView, const Point& cPosition, uint32 nButtons, Message* pcData );
	bool KeyDown( FolderView* pcView, const char* pzString );
	bool HandleMessage( FolderView* pcView, Message* pcMessage );
	/** The selected files' paths ("file/path"), dragged from cStartPoint */
	void DragSelection( FolderView* pcView, const Point& cStartPoint );
	bool JobsPending() const { return m_nJobsPending > 0; }

private:
	enum FileOp { FILE_OP_MOVE, FILE_OP_COPY, FILE_OP_LINK };
	enum { M_REREAD = 100, M_MOUNT, M_UNMOUNT, M_NEW_DIR, M_DELETE, M_RENAME, M_OPEN_WITH, M_INFO,
	       M_MOVE_TO_TRASH, M_EMPTY_TRASH, M_JOB_END, M_JOB_END_REREAD, M_PASTE_COPY, M_PASTE_MOVE,
	       M_PASTE_LINK, M_COPY };

	void OpenContextMenu( FolderView* pcView, const Point& cPosition, bool bMouseOverIcon );
	void FileOps( Message* pcData, const Path& cDstDir, FileOp eOp, View* pcTarget );

	Menu* m_pcDirMenu;
	Menu* m_pcRootMenu;
	Menu* m_pcDiskMenu;
	Menu* m_pcFileMenu;
	Menu* m_pcTrashMenu;
	RegistrarManager* m_pcManager;
	Catalog* m_pcCatalog;
	int m_nJobsPending;
	ItemIndex m_nDropTarget;	// the folder a drag is over
};

}

#endif	// __F_GUI_FOLDERFILEOPS_H__
