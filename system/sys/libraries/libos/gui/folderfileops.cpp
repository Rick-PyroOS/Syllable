/*  libos - FolderFileOps: FolderView's file operations (what
 *  IconDirectoryView had)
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>

#include <gui/window.h>
#include <gui/menu.h>
#include <util/application.h>
#include <util/looper.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/clipboard.h>
#include <storage/registrar.h>
#include <storage/directory.h>
#include <storage/filereference.h>
#include <storage/operations.h>
#include <storage/volumes.h>

#include "folderfileops.h"
#include "catalogs/libsyllable.h"

using namespace os;

FolderFileOps::FolderFileOps()
	: m_pcDirMenu( NULL ), m_pcRootMenu( NULL ), m_pcDiskMenu( NULL ), m_pcFileMenu( NULL ), m_pcTrashMenu( NULL ),
	  m_pcManager( NULL ), m_pcCatalog( NULL ), m_nJobsPending( 0 ), m_nDropTarget( -1 )
{
	m_pcCatalog = Application::GetInstance()->GetApplicationLocale()->GetLocalizedSystemCatalog( "libsyllable.catalog" );
	if( m_pcCatalog == NULL )
		m_pcCatalog = new Catalog();
	try
	{
		m_pcManager = RegistrarManager::Get();
	}
	catch( ... )
	{
	}
}

FolderFileOps::~FolderFileOps()
{
	delete m_pcDirMenu;
	delete m_pcFileMenu;
	delete m_pcRootMenu;
	delete m_pcDiskMenu;
	delete m_pcTrashMenu;
	if( m_pcManager )
		m_pcManager->Put();
	if( m_pcCatalog )
		m_pcCatalog->Release();
}

bool FolderFileOps::KeyDown( FolderView* pcView, const char* pzString )
{
	if( pzString[0] == VK_DELETE && pzString[1] == '\0' )
	{
		if( pcView->GetWindow() )
			pcView->GetWindow()->PostMessage( M_DELETE, pcView );
		return true;
	}
	if( pzString[0] == VK_FUNCTION_KEY && pcView->GetLooper() != NULL && pcView->GetLooper()->GetCurrentMessage() != NULL )
	{
		int32 nKeyCode;
		if( pcView->GetLooper()->GetCurrentMessage()->FindInt32( "_raw_key", &nKeyCode ) == 0 && nKeyCode == 6 )	// F5
		{
			pcView->Reload();
			return true;
		}
	}
	return false;
}

// Copy, move or link the dragged or pasted "file/path"s into cDstDir
void FolderFileOps::FileOps( Message* pcData, const Path& cDstDir, FileOp eOp, View* pcTarget )
{
	std::vector<String> cSrcPaths;
	std::vector<String> cDstPaths;
	const char* pzPath;
	for( int i = 0; pcData->FindString( "file/path", &pzPath, i ) == 0; ++i )
	{
		// Not into itself
		if( String( pzPath ) == cDstDir.GetPath() )
			return;
		Path cSrc( pzPath );
		Path cDst = cDstDir;
		cDst.Append( cSrc.GetLeaf() );
		cSrcPaths.push_back( pzPath );
		cDstPaths.push_back( cDst.GetPath() );
	}
	if( cSrcPaths.empty() )
		return;
	if( eOp == FILE_OP_LINK )
	{
		for( size_t i = 0; i < cSrcPaths.size(); i++ )
			symlink( cSrcPaths[i].c_str(), cDstPaths[i].c_str() );
	}
	else if( eOp == FILE_OP_COPY )
	{
		m_nJobsPending++;
		copy_files( cDstPaths, cSrcPaths, Messenger( pcTarget ), new Message( M_JOB_END ) );
	}
	else
	{
		m_nJobsPending++;
		move_files( cDstPaths, cSrcPaths, Messenger( pcTarget ), new Message( M_JOB_END ) );
	}
}

// --- Drag and drop -----------------------------------------------------------

void FolderFileOps::DragSelection( FolderView* pcView, const Point& cStartPoint )
{
	std::vector<String> cPaths;
	pcView->GetSelectedPaths( &cPaths );
	if( cPaths.empty() )
		return;
	Message cData( 1234 );
	for( size_t i = 0; i < cPaths.size(); ++i )
		cData.AddString( "file/path", cPaths[i] );
	cData.AddPoint( "drag/start", cStartPoint );

	// The outline of the item pressed on
	ItemIndex nIndex = pcView->IndexAt( cStartPoint );
	if( nIndex < 0 )
		nIndex = pcView->GetSelected();
	Rect cOutline = pcView->GetItemRect( nIndex );
	pcView->BeginDrag( &cData, cStartPoint - cOutline.LeftTop(), cOutline.Bounds() );
}

bool FolderFileOps::MouseDown( FolderView* pcView, const Point& cPosition, uint32 nButtons )
{
	if( nButtons == 2 && pcView->IsEnabled() )
	{
		pcView->MakeFocus( true );
		ItemIndex nIndex = pcView->IndexAt( cPosition );
		if( nIndex >= 0 && !pcView->IsSelected( nIndex ) )
			pcView->Select( nIndex );
		OpenContextMenu( pcView, cPosition, nIndex >= 0 );
		return true;
	}
	return false;
}

// The folder under cPos that dragged files would go into, or -1
static ItemIndex drop_folder( FolderView* pcView, const Point& cPos, Message* pcData )
{
	ItemIndex nIndex = pcView->IndexAt( cPos );
	if( nIndex < 0 || !pcView->GetFolderModel()->IsDirectory( nIndex ) )
		return -1;
	// Not into one of the folders being dragged
	String cFolder = pcView->GetFolderModel()->GetEntryPath( nIndex );
	const char* pzPath;
	for( int i = 0; pcData->FindString( "file/path", &pzPath, i ) == 0; ++i )
		if( cFolder == pzPath )
			return -1;
	return nIndex;
}

bool FolderFileOps::MouseMove( FolderView* pcView, const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	const char* pzPath;
	if( pcData == NULL || pcData->FindString( "file/path", &pzPath ) != 0 )
		return false;
	// Files dragged over the view: show the folder they would go into,
	// and scroll near the top and the bottom
	ItemIndex nTarget = ( nCode == MOUSE_EXITED || nCode == MOUSE_OUTSIDE ) ? -1 : drop_folder( pcView, cNewPos, pcData );
	if( nTarget != m_nDropTarget )
	{
		if( m_nDropTarget >= 0 )
			pcView->InvalidateItem( m_nDropTarget );
		m_nDropTarget = nTarget;
		if( nTarget >= 0 )
			pcView->Select( nTarget );
	}
	if( nCode != MOUSE_EXITED && nCode != MOUSE_OUTSIDE )
	{
		Rect cBounds = pcView->GetBounds();
		float vTop = cBounds.top + pcView->GetHeaderHeight();
		ItemIndex nEdge = -1;
		if( cNewPos.y < vTop + 20.0f )
			nEdge = pcView->IndexAt( Point( cNewPos.x, vTop + 1.0f ) ) - pcView->GetGridColumns();
		else if( cNewPos.y > cBounds.bottom - 20.0f )
			nEdge = pcView->IndexAt( Point( cNewPos.x, cBounds.bottom - 1.0f ) ) + pcView->GetGridColumns();
		if( nEdge >= 0 && nEdge < pcView->GetFolderModel()->GetCount() )
			pcView->ScrollToItem( nEdge );
	}
	return true;
}

bool FolderFileOps::MouseUp( FolderView* pcView, const Point& cPosition, uint32 nButtons, Message* pcData )
{
	const char* pzPath;
	if( pcData == NULL || pcData->FindString( "file/path", &pzPath ) != 0 )
		return false;
	m_nDropTarget = -1;

	// Into the folder under the pointer, or this one
	Path cDstDir( pcView->GetPath() );
	ItemIndex nTarget = drop_folder( pcView, cPosition, pcData );
	if( nTarget >= 0 )
		cDstDir = Path( pcView->GetFolderModel()->GetEntryPath( nTarget ) );
	// Dropped where they came from: nothing to do (the grid places the
	// icons; they can't be moved by hand)
	if( Path( pzPath ).GetDir() == cDstDir )
		return true;

	uint32 nQualifiers = Application::GetInstance()->GetQualifiers();
	FileOp eOp = FILE_OP_MOVE;
	if( nQualifiers & QUAL_ALT )
		eOp = FILE_OP_LINK;
	else if( nQualifiers & QUAL_CTRL )
		eOp = FILE_OP_COPY;
	FileOps( pcData, cDstDir, eOp, pcView );
	return true;
}

// --- The context menu and the file operations ---------------------------------

void FolderFileOps::OpenContextMenu( FolderView* pcView, const Point& cPosition, bool bMouseOverIcon )
{
	// Can file paths be pasted?
	bool bPastable = false;
	{
		Clipboard cClipboard;
		cClipboard.Lock();
		Message* pcData = cClipboard.GetData();
		const char* pzTmp = NULL;
		if( pcData && pcData->FindString( "file/path", &pzTmp ) == 0 )
			bPastable = true;
		cClipboard.Unlock();
	}
	const bool bRoot = pcView->GetPath() == "/";

	if( !bMouseOverIcon )
	{
		if( bRoot )
		{
			if( !m_pcRootMenu )
			{
				m_pcRootMenu = new Menu( Rect(), "rootmenu", ITEMS_IN_COLUMN );
				m_pcRootMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_MOUNT, "Mount..." ), new Message( M_MOUNT ) );
				m_pcRootMenu->SetTargetForItems( pcView );
			}
			m_pcRootMenu->Open( pcView->ConvertToScreen( cPosition ) );
			return;
		}
		if( !m_pcDirMenu )
		{
			m_pcDirMenu = new Menu( Rect(), "dirmenu", ITEMS_IN_COLUMN );
			m_pcDirMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_NEW_DIRECTORY, "New directory..." ), new Message( M_NEW_DIR ) );
			Menu* pcPasteMenu = new Menu( Rect(), m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_PASTE, "Paste" ), ITEMS_IN_COLUMN );
			pcPasteMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_PASTE_COPY, "Copy items here" ), new Message( M_PASTE_COPY ) );
			pcPasteMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_PASTE_MOVE, "Move items here" ), new Message( M_PASTE_MOVE ) );
			pcPasteMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_PASTE_LINK, "Create links to items here" ), new Message( M_PASTE_LINK ) );
			m_pcDirMenu->AddItem( pcPasteMenu );
			m_pcDirMenu->SetTargetForItems( pcView );
			pcPasteMenu->SetTargetForItems( pcView );
		}
		m_pcDirMenu->GetItemAt( 1 )->SetEnable( bPastable );
		m_pcDirMenu->Open( pcView->ConvertToScreen( cPosition ) );
		return;
	}

	if( bRoot )
	{
		// A volume
		if( !m_pcDiskMenu )
		{
			m_pcDiskMenu = new Menu( Rect(), "diskmenu", ITEMS_IN_COLUMN );
			m_pcDiskMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_UNMOUNT, "Unmount" ), new Message( M_UNMOUNT ) );
			m_pcDiskMenu->SetTargetForItems( pcView );
		}
		m_pcDiskMenu->Open( pcView->ConvertToScreen( cPosition ) );
		return;
	}

	// A file, or the Trash
	struct stat sTrashStat;
	Path cTrash( getenv( "HOME" ) );
	cTrash.Append( "Trash" );
	const bool bHaveTrash = lstat( cTrash.GetPath().c_str(), &sTrashStat ) >= 0;
	std::vector<ItemIndex> cSelected;
	pcView->GetSelection( &cSelected );
	for( size_t i = 0; i < cSelected.size() && bHaveTrash; ++i )
	{
		const struct stat& sStat = pcView->GetFolderModel()->GetStat( cSelected[i] );
		if( sStat.st_dev == sTrashStat.st_dev && sStat.st_ino == sTrashStat.st_ino )
		{
			if( !m_pcTrashMenu )
			{
				m_pcTrashMenu = new Menu( Rect(), "trashmenu", ITEMS_IN_COLUMN );
				m_pcTrashMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_EMPTY_TRASH, "Empty" ), new Message( M_EMPTY_TRASH ) );
				m_pcTrashMenu->SetTargetForItems( pcView );
			}
			m_pcTrashMenu->Open( pcView->ConvertToScreen( cPosition ) );
			return;
		}
	}
	if( !m_pcFileMenu )
	{
		m_pcFileMenu = new Menu( Rect(), "filemenu", ITEMS_IN_COLUMN );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_OPEN_WITH, "Open with..." ), new Message( M_OPEN_WITH ) );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_INFO, "Info..." ), new Message( M_INFO ) );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_RENAME, "Rename..." ), new Message( M_RENAME ) );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_MOVE_TO_TRASH, "Move to Trash" ), new Message( M_MOVE_TO_TRASH ) );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_DELETE, "Delete..." ), new Message( M_DELETE ) );
		m_pcFileMenu->AddAction(m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_MENU_COPY, "Copy to clipboard" ), new Message( M_COPY ) );
		m_pcFileMenu->SetTargetForItems( pcView );
	}
	const bool bOne = cSelected.size() == 1;
	m_pcFileMenu->GetItemAt( 0 )->SetEnable( bOne );
	m_pcFileMenu->GetItemAt( 1 )->SetEnable( bOne && m_pcManager );
	m_pcFileMenu->GetItemAt( 2 )->SetEnable( bOne );
	m_pcFileMenu->GetItemAt( 3 )->SetEnable( bHaveTrash );
	m_pcFileMenu->Open( pcView->ConvertToScreen( cPosition ) );
}

static void centre_and_show( Window* pcDialog, Window* pcParent )
{
	if( pcDialog == NULL )
		return;
	if( pcParent != NULL )
		pcDialog->CenterInWindow( pcParent );
	pcDialog->Show();
	pcDialog->MakeFocus();
}

bool FolderFileOps::HandleMessage( FolderView* pcView, Message* pcMessage )
{
	const bool bRoot = pcView->GetPath() == "/";
	std::vector<String> cPaths;
	pcView->GetSelectedPaths( &cPaths );

	switch( pcMessage->GetCode() )
	{
		case M_MOUNT:
		{
			Volumes cVolumes;
			centre_and_show( cVolumes.MountDialog( pcView, new Message( M_REREAD ) ), pcView->GetWindow() );
			break;
		}
		case M_UNMOUNT:
			for( size_t i = 0; i < cPaths.size(); ++i )
			{
				m_nJobsPending++;
				Volumes cVolumes;
				cVolumes.Unmount( cPaths[i], pcView, new Message( M_JOB_END_REREAD ) );
			}
			break;
		case M_NEW_DIR:
			if( !bRoot )
			{
				try
				{
					Directory cDir( pcView->GetPath() );
					centre_and_show( cDir.CreateDirectoryDialog( pcView, NULL, "Directory name" ), pcView->GetWindow() );
				}
				catch( ... )
				{
				}
			}
			break;
		case M_DELETE:
			if( !bRoot && !cPaths.empty() )
			{
				m_nJobsPending++;
				delete_files( cPaths, Messenger( pcView ), new Message( M_JOB_END ) );
			}
			break;
		case M_RENAME:
		case M_INFO:
			if( !bRoot && !cPaths.empty() )
			{
				try
				{
					FileReference cRef( cPaths[0] );
					if( pcMessage->GetCode() == M_RENAME )
						centre_and_show( cRef.RenameDialog( pcView, NULL ), pcView->GetWindow() );
					else if( m_pcManager )
						centre_and_show( cRef.InfoDialog( pcView, new Message( M_REREAD ) ), pcView->GetWindow() );
				}
				catch( ... )
				{
				}
			}
			break;
		case M_OPEN_WITH:
			if( !bRoot && !cPaths.empty() && m_pcManager )
				m_pcManager->Launch( pcView->GetWindow(), cPaths[0], true,
						      m_pcCatalog->GetString( ID_MSG_ICONDIRVIEW_WINDOW_OPEN_WITH, "Open with..." ), false );
			break;
		case M_MOVE_TO_TRASH:
			if( !bRoot && !cPaths.empty() )
			{
				std::vector<String> cDstPaths;
				for( size_t i = 0; i < cPaths.size(); ++i )
				{
					Path cDst( getenv( "HOME" ) );
					cDst.Append( "Trash" );
					cDst.Append( Path( cPaths[i] ).GetLeaf() );
					cDstPaths.push_back( cDst.GetPath() );
				}
				m_nJobsPending++;
				move_files( cDstPaths, cPaths, Messenger( pcView ), new Message( M_JOB_END ) );
			}
			break;
		case M_EMPTY_TRASH:
		{
			std::vector<String> cTrashPaths;
			Path cTrashPath( getenv( "HOME" ) );
			cTrashPath.Append( "Trash" );
			try
			{
				Directory cTrash( cTrashPath );
				String cEntry;
				cTrash.Rewind();
				while( cTrash.GetNextEntry( &cEntry ) == 1 )
				{
					if( cEntry == "." || cEntry == ".." )
						continue;
					Path cPath( cTrashPath );
					cPath.Append( cEntry );
					cTrashPaths.push_back( cPath.GetPath() );
				}
			}
			catch( ... )
			{
			}
			if( !cTrashPaths.empty() )
			{
				m_nJobsPending++;
				delete_files( cTrashPaths, Messenger( pcView ), new Message( M_JOB_END ) );
			}
			break;
		}
		case M_COPY:
		{
			Clipboard cClipboard;
			cClipboard.Lock();
			cClipboard.Clear();
			Message* pcData = cClipboard.GetData();
			for( size_t i = 0; i < cPaths.size(); ++i )
				pcData->AddString( "file/path", cPaths[i] );
			cClipboard.Commit();
			cClipboard.Unlock();
			break;
		}
		case M_PASTE_COPY:
		case M_PASTE_MOVE:
		case M_PASTE_LINK:
		{
			Clipboard cClipboard;
			cClipboard.Lock();
			Message* pcData = cClipboard.GetData();
			if( pcData == NULL )
			{
				cClipboard.Unlock();
				break;
			}
			Message cData = *pcData;	// a copy, so the clipboard can be unlocked
			FileOp eOp = FILE_OP_COPY;
			if( pcMessage->GetCode() == M_PASTE_MOVE )
				eOp = FILE_OP_MOVE;
			else if( pcMessage->GetCode() == M_PASTE_LINK )
				eOp = FILE_OP_LINK;
			if( eOp == FILE_OP_MOVE )
			{
				// Cut and paste empties the clipboard (copy doesn't)
				cClipboard.Clear();
				cClipboard.GetData();
				cClipboard.Commit();
			}
			cClipboard.Unlock();
			FileOps( &cData, Path( pcView->GetPath() ), eOp, pcView );
			break;
		}
		case M_JOB_END:
			m_nJobsPending--;
			break;
		case M_JOB_END_REREAD:
			m_nJobsPending--;
			pcView->Reload();
			break;
		case M_REREAD:
			pcView->Reload();
			break;
		default:
			return false;
	}
	return true;
}
