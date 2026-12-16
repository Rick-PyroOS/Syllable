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

#include <graphics/graphics.h>
#include <gui/folderview.h>
#include <gui/bitmap.h>
#include <gui/image.h>
#include <gui/window.h>
#include <storage/directory.h>
#include <storage/nodemonitor.h>
#include <storage/path.h>
#include <storage/registrar.h>
#include <util/message.h>
#include <util/messenger.h>
#include <atheos/filesystem.h>

#include "itemlistcore.h"
#include "folderfileops.h"

#include <algorithm>
#include <map>
#include <memory>
#include <stdio.h>
#include <string.h>
#include <time.h>

using namespace os;

// ===========================================================================
// FolderModel

namespace
{
	struct Entry
	{
		String cName;
		struct stat sStat;
		bool bDirectory;
		// Loaded for the rows drawn, at the model's icon size
		mutable bool bTypeLoaded;
		mutable String cKind;
		mutable Image* pcImage;		// the registrar's, owned
		mutable Bitmap* pcIcon;		// pcImage's bitmap, or one drawn from it (owned then)
		mutable bool bOwnsIcon;

		Entry() : bDirectory( false ), bTypeLoaded( false ), pcImage( NULL ), pcIcon( NULL ), bOwnsIcon( false )
		{
			memset( &sStat, 0, sizeof( sStat ) );
		}
		void DropIcon() const
		{
			if( bOwnsIcon )
				delete pcIcon;
			delete pcImage;
			pcImage = NULL;
			pcIcon = NULL;
			bOwnsIcon = false;
			bTypeLoaded = false;
		}
	};

	String join( const String& cDir, const String& cName )
	{
		if( cDir.empty() || cDir[cDir.size() - 1] != '/' )
			return cDir + "/" + cName;
		return cDir + cName;
	}

	String format_size( off_t nSize )
	{
		char z[64];
		if( nSize < 1024 )
			snprintf( z, sizeof( z ), "%d bytes", ( int )nSize );
		else if( nSize < 1024 * 1024 )
			snprintf( z, sizeof( z ), "%.1f KB", nSize / 1024.0 );
		else if( nSize < 1024LL * 1024 * 1024 )
			snprintf( z, sizeof( z ), "%.1f MB", nSize / ( 1024.0 * 1024.0 ) );
		else
			snprintf( z, sizeof( z ), "%.1f GB", nSize / ( 1024.0 * 1024.0 * 1024.0 ) );
		return z;
	}

	String format_time( time_t nTime )
	{
		char z[64];
		struct tm sTm;
		localtime_r( &nTime, &sTm );
		strftime( z, sizeof( z ), "%Y-%m-%d %H:%M", &sTm );
		return z;
	}

	// A bitmap of an Image: a BitmapImage's own, else the image drawn into
	// a new one
	Bitmap* image_bitmap( Image* pcImage, int nSize, bool* pbOwned )
	{
		*pbOwned = false;
		if( pcImage == NULL )
			return NULL;
		BitmapImage* pcBitmapImage = dynamic_cast<BitmapImage*>( pcImage );
		if( pcBitmapImage != NULL )
			return pcBitmapImage->LockBitmap();
		Bitmap* pcBitmap = new Bitmap( nSize, nSize, CS_RGBA32, Bitmap::ACCEPT_VIEWS | Bitmap::SHARE_FRAMEBUFFER );
		memset( pcBitmap->LockRaster(), 0, pcBitmap->GetBytesPerRow() * nSize );
		View* pcView = new View( Rect( 0, 0, nSize - 1, nSize - 1 ), "icon" );
		pcBitmap->AddChild( pcView );
		{
			graphics::GraphicsView cGraphics( pcView );
			cGraphics.BeginUpdate();
			pcImage->Draw( Rect( Point( 0, 0 ), pcImage->GetSize() - Point( 1, 1 ) ), Rect( 0, 0, nSize - 1, nSize - 1 ), cGraphics );
			cGraphics.EndUpdate();
		}
		pcBitmap->Sync();
		pcBitmap->RemoveChild( pcView );
		delete pcView;
		*pbOwned = true;
		return pcBitmap;
	}
}

class FolderModel::Private
{
public:
	String cPath;
	std::vector<Entry> cEntries;
	bool bShowHidden;
	int nIconSize;
	Column eSortColumn;
	bool bSortAscending;
	RegistrarManager* pcRegistrar;
	bool bAskedRegistrar;

	Private() : bShowHidden( false ), nIconSize( 24 ), eSortColumn( COLUMN_NAME ), bSortAscending( true ), pcRegistrar( NULL ),
		    bAskedRegistrar( false )
	{
	}
	~Private()
	{
		Clear();
		if( pcRegistrar != NULL )
			pcRegistrar->Put();
	}
	void Clear()
	{
		for( size_t i = 0; i < cEntries.size(); ++i )
			cEntries[i].DropIcon();
		cEntries.clear();
	}
	RegistrarManager* Registrar()
	{
		if( !bAskedRegistrar )
		{
			bAskedRegistrar = true;
			try
			{
				pcRegistrar = RegistrarManager::Get();
			}
			catch( ... )
			{
				pcRegistrar = NULL;
			}
		}
		return pcRegistrar;
	}
	bool Read( const String& cName, Entry* psEntry ) const
	{
		String cFull = join( cPath, cName );
		psEntry->cName = cName;
		// Follow links, so a link to a folder opens as one; a broken
		// link is shown as a file
		if( stat( cFull.c_str(), &psEntry->sStat ) < 0 && lstat( cFull.c_str(), &psEntry->sStat ) < 0 )
			return false;
		psEntry->bDirectory = S_ISDIR( psEntry->sStat.st_mode );
		return true;
	}
	bool Shown( const String& cName ) const
	{
		if( cName == "." || cName == ".." )
			return false;
		return bShowHidden || cName.empty() || cName[0] != '.';
	}
	void LoadType( const Entry& sEntry )
	{
		if( sEntry.bTypeLoaded )
			return;
		sEntry.bTypeLoaded = true;
		RegistrarManager* pcManager = Registrar();
		String cType;
		Image* pcImage = NULL;
		if( pcManager != NULL &&
		    pcManager->GetTypeAndIcon( join( cPath, sEntry.cName ), Point( nIconSize, nIconSize ), &cType, &pcImage ) == 0 )
		{
			sEntry.cKind = cType;
			sEntry.pcImage = pcImage;
			sEntry.pcIcon = image_bitmap( pcImage, nIconSize, &sEntry.bOwnsIcon );
		}
		if( sEntry.cKind.empty() )
			sEntry.cKind = sEntry.bDirectory ? "Folder" : "File";
	}
	// Folders first, then the sort column, then the name
	bool Less( const Entry& a, const Entry& b )
	{
		if( a.bDirectory != b.bDirectory )
			return a.bDirectory;
		int n = 0;
		switch( eSortColumn )
		{
			case COLUMN_SIZE:
				n = a.sStat.st_size < b.sStat.st_size ? -1 : ( a.sStat.st_size > b.sStat.st_size ? 1 : 0 );
				break;
			case COLUMN_KIND:
				LoadType( a );
				LoadType( b );
				n = itemlist::natural_compare( a.cKind.c_str(), b.cKind.c_str() );
				break;
			case COLUMN_MODIFIED:
				n = a.sStat.st_mtime < b.sStat.st_mtime ? -1 : ( a.sStat.st_mtime > b.sStat.st_mtime ? 1 : 0 );
				break;
			default:
				break;
		}
		if( n == 0 )
			n = itemlist::natural_compare( a.cName.c_str(), b.cName.c_str() );
		return bSortAscending ? n < 0 : n > 0;
	}
	void SortEntries()
	{
		std::stable_sort( cEntries.begin(), cEntries.end(), [this]( const Entry& a, const Entry& b ) { return Less( a, b ); } );
	}
};

FolderModel::FolderModel()
{
	m = new Private;
}

FolderModel::~FolderModel()
{
	delete m;
}

bool FolderModel::SetPath( const String& cPath )
{
	std::vector<Entry> cEntries;
	try
	{
		Directory cDir( cPath );
		String cName;
		String cOld = m->cPath;
		m->cPath = cPath;
		while( cDir.GetNextEntry( &cName ) == 1 )
		{
			if( !m->Shown( cName ) )
				continue;
			Entry sEntry;
			if( m->Read( cName, &sEntry ) )
				cEntries.push_back( sEntry );
		}
	}
	catch( ... )
	{
		return false;
	}
	m->Clear();
	m->cEntries.swap( cEntries );
	m->SortEntries();
	NotifyReset();
	return true;
}

String FolderModel::GetPath() const
{
	return m->cPath;
}

bool FolderModel::Reload()
{
	return SetPath( m->cPath );
}

void FolderModel::SetShowHidden( bool bShow )
{
	if( bShow == m->bShowHidden )
		return;
	m->bShowHidden = bShow;
	Reload();
}

bool FolderModel::IsShowHidden() const
{
	return m->bShowHidden;
}

void FolderModel::SetIconSize( int nSize )
{
	if( nSize == m->nIconSize )
		return;
	m->nIconSize = nSize;
	for( size_t i = 0; i < m->cEntries.size(); ++i )
		m->cEntries[i].DropIcon();
	if( !m->cEntries.empty() )
		NotifyChanged( 0, m->cEntries.size() );
}

int FolderModel::GetIconSize() const
{
	return m->nIconSize;
}

void FolderModel::Sort( Column eColumn, bool bAscending )
{
	m->eSortColumn = eColumn;
	m->bSortAscending = bAscending;
	m->SortEntries();
	NotifyReset();
}

FolderModel::Column FolderModel::GetSortColumn() const
{
	return m->eSortColumn;
}

bool FolderModel::IsSortAscending() const
{
	return m->bSortAscending;
}

String FolderModel::GetName( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= ( int )m->cEntries.size() )
		return String();
	return m->cEntries[nIndex].cName;
}

String FolderModel::GetEntryPath( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= ( int )m->cEntries.size() )
		return String();
	return join( m->cPath, m->cEntries[nIndex].cName );
}

bool FolderModel::IsDirectory( ItemIndex nIndex ) const
{
	return nIndex >= 0 && nIndex < ( int )m->cEntries.size() && m->cEntries[nIndex].bDirectory;
}

const struct stat& FolderModel::GetStat( ItemIndex nIndex ) const
{
	return m->cEntries[nIndex].sStat;
}

String FolderModel::GetKind( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= ( int )m->cEntries.size() )
		return String();
	m->LoadType( m->cEntries[nIndex] );
	return m->cEntries[nIndex].cKind;
}

ItemIndex FolderModel::IndexOf( const String& cName ) const
{
	for( size_t i = 0; i < m->cEntries.size(); ++i )
		if( m->cEntries[i].cName == cName )
			return i;
	return -1;
}

ItemIndex FolderModel::EntryCreated( const String& cName )
{
	if( !m->Shown( cName ) || IndexOf( cName ) >= 0 )
		return -1;
	Entry sEntry;
	if( !m->Read( cName, &sEntry ) )
		return -1;
	std::vector<Entry>::iterator it = std::upper_bound( m->cEntries.begin(), m->cEntries.end(), sEntry,
							    [this]( const Entry& a, const Entry& b ) { return m->Less( a, b ); } );
	ItemIndex nIndex = it - m->cEntries.begin();
	m->cEntries.insert( it, sEntry );
	NotifyInserted( nIndex, 1 );
	return nIndex;
}

ItemIndex FolderModel::EntryRemoved( const String& cName )
{
	ItemIndex nIndex = IndexOf( cName );
	if( nIndex < 0 )
		return -1;
	m->cEntries[nIndex].DropIcon();
	m->cEntries.erase( m->cEntries.begin() + nIndex );
	NotifyRemoved( nIndex, 1 );
	return nIndex;
}

ItemIndex FolderModel::EntryChanged( const String& cName )
{
	ItemIndex nIndex = IndexOf( cName );
	if( nIndex < 0 )
		return EntryCreated( cName );
	Entry& sEntry = m->cEntries[nIndex];
	if( !m->Read( cName, &sEntry ) )
		return EntryRemoved( cName );
	sEntry.DropIcon();
	NotifyChanged( nIndex, 1 );
	return nIndex;
}

int FolderModel::GetCount() const
{
	return m->cEntries.size();
}

void FolderModel::GetItem( ItemIndex nIndex, ItemData* psItem ) const
{
	const Entry& sEntry = m->cEntries[nIndex];
	m->LoadType( sEntry );
	psItem->cTitle = sEntry.cName;
	psItem->cSubtitle = sEntry.cKind;
	psItem->pcIcon = sEntry.pcIcon;
	String cSize = sEntry.bDirectory ? String() : format_size( sEntry.sStat.st_size );
	psItem->cAccessory = cSize;
	psItem->cCells.clear();
	psItem->cCells.push_back( cSize );
	psItem->cCells.push_back( sEntry.cKind );
	psItem->cCells.push_back( format_time( sEntry.sStat.st_mtime ) );
}

String FolderModel::GetSearchText( ItemIndex nIndex ) const
{
	return m->cEntries[nIndex].cName;
}

// ===========================================================================
// FolderView

static const HandlerId FIRST_FOLDER_HANDLER = 0x50000000;

class FolderView::Private
{
public:
	FolderModel cModel;
	ViewMode eMode;
	bool bAutoLaunch;
	bool bOpenFolders;
	NodeMonitor cMonitor;
	CallbackList<const String&> cPathHandlers, cFileHandlers;
	HandlerId nNextId;
	Message* pcDirChangeMsg;
	FolderFileOps* pcFileOps;	// SetFileOperations()
	HandlerId nDragHandler;

	Private() : eMode( VIEW_ICONS ), bAutoLaunch( true ), bOpenFolders( true ), nNextId( FIRST_FOLDER_HANDLER ), pcDirChangeMsg( NULL ),
		    pcFileOps( NULL ), nDragHandler( 0 ) {}
	~Private() { delete pcDirChangeMsg; delete pcFileOps; }
};

FolderView::FolderView( const Rect& cFrame, const String& cName, const String& cPath, uint32 nResizeMask )
	: ItemList( cFrame, cName, NULL, nResizeMask )
{
	m = new Private;
	SetMultiSelect( true );
	m->cModel.SetPath( cPath );
	SetModel( &m->cModel );
	SetViewMode( VIEW_ICONS );
	SelectFirst();
	on_invoke( [this]( ItemIndex n ) { _Invoked( n ); } );
	on_sort( [this]( int nColumn, bool bAscending ) {
		std::vector<String> cNames;
		std::vector<ItemIndex> cSelected;
		GetSelection( &cSelected );
		for( size_t i = 0; i < cSelected.size(); ++i )
			cNames.push_back( m->cModel.GetName( cSelected[i] ) );
		String cCurrent = m->cModel.GetName( GetSelected() );
		m->cModel.Sort( ( FolderModel::Column )nColumn, bAscending );
		_Reselect( cNames, cCurrent );
	} );
}

FolderView::~FolderView()
{
	m->cMonitor.Unset();
	SetModel( NULL );
	delete m;
}

bool FolderView::SetPath( const String& cPath )
{
	String cOld = m->cModel.GetPath();
	if( !m->cModel.SetPath( cPath ) )
	{
		m->cModel.SetPath( cOld );
		return false;
	}
	SelectFirst();
	_Watch();
	m->cPathHandlers( cPath );
	if( m->pcDirChangeMsg != NULL )
	{
		Message cMsg( *m->pcDirChangeMsg );
		cMsg.AddString( "path", cPath );
		Invoke( &cMsg );
	}
	return true;
}

String FolderView::GetPath() const
{
	return m->cModel.GetPath();
}

bool FolderView::GoUp()
{
	String cPath = GetPath();
	if( cPath == "/" || cPath.empty() )
		return false;
	Path cParent( cPath );
	String cChild = cParent.GetLeaf();
	String cUp = cParent.GetDir().GetPath();
	if( cUp.empty() )
		cUp = "/";
	if( !SetPath( cUp ) )
		return false;
	// Select the folder we came out of
	ItemIndex n = m->cModel.IndexOf( cChild );
	if( n >= 0 )
		Select( n );
	return true;
}

void FolderView::Reload()
{
	std::vector<String> cNames;
	std::vector<ItemIndex> cSelected;
	GetSelection( &cSelected );
	for( size_t i = 0; i < cSelected.size(); ++i )
		cNames.push_back( m->cModel.GetName( cSelected[i] ) );
	String cCurrent = m->cModel.GetName( GetSelected() );
	m->cModel.Reload();
	_Reselect( cNames, cCurrent );
}

void FolderView::_Reselect( const std::vector<String>& cNames, const String& cCurrent )
{
	for( size_t i = 0; i < cNames.size(); ++i )
	{
		ItemIndex n = m->cModel.IndexOf( cNames[i] );
		if( n >= 0 && cNames[i] != cCurrent && !IsSelected( n ) )
			Select( n, false ), Select( n, true );
	}
	ItemIndex nCurrent = m->cModel.IndexOf( cCurrent );
	if( nCurrent >= 0 )
	{
		if( cNames.size() > 1 )
		{
			// Keep the others: Ctrl-toggle the current one on
			std::vector<ItemIndex> cNow;
			GetSelection( &cNow );
			if( std::find( cNow.begin(), cNow.end(), nCurrent ) == cNow.end() )
				Select( nCurrent, true );
		}
		else
			Select( nCurrent );
		ScrollToItem( nCurrent );
	}
}

void FolderView::SetViewMode( ViewMode eMode )
{
	m->eMode = eMode;
	switch( eMode )
	{
		case VIEW_ICONS:
			ClearColumns();
			SetGridStyle( GRID_ICONS );
			m->cModel.SetIconSize( 48 );
			SetIconSize( 48 );
			SetTileSize( Point( 104, 96 ) );
			SetGridMode( true );
			break;
		case VIEW_LIST:
			SetGridMode( false );
			ClearColumns();
			m->cModel.SetIconSize( 24 );
			SetIconSize( 24 );
			break;
		case VIEW_DETAILS:
			SetGridMode( false );
			m->cModel.SetIconSize( 16 );
			SetIconSize( 16 );
			if( GetColumnCount() == 0 )
			{
				AddColumn( "Name", 260 );
				AddColumn( "Size", 90, graphics::TEXTLAYOUT_ALIGN_RIGHT );
				AddColumn( "Kind", 150 );
				AddColumn( "Modified", 140 );
			}
			// Show the model's order without sorting again
			break;
	}
	RowHeightsChanged();
	ScrollToItem( GetSelected() );
}

FolderView::ViewMode FolderView::GetViewMode() const
{
	return m->eMode;
}

void FolderView::SetShowHidden( bool bShow )
{
	std::vector<String> cNames;
	String cCurrent = m->cModel.GetName( GetSelected() );
	m->cModel.SetShowHidden( bShow );
	_Reselect( cNames, cCurrent );
}

bool FolderView::IsShowHidden() const
{
	return m->cModel.IsShowHidden();
}

void FolderView::SetOpenFolders( bool bOpen )
{
	m->bOpenFolders = bOpen;
}

void FolderView::SetAutoLaunch( bool bAutoLaunch )
{
	m->bAutoLaunch = bAutoLaunch;
}

void FolderView::SetFileOperations( bool bEnable )
{
	if( bEnable == ( m->pcFileOps != NULL ) )
		return;
	if( bEnable )
	{
		m->pcFileOps = new FolderFileOps();
		m->nDragHandler = on_drag( [this]( const Point& cPos ) {
			m->pcFileOps->DragSelection( this, cPos );
			return true;
		} );
	}
	else
	{
		ItemList::remove_handler( m->nDragHandler );
		delete m->pcFileOps;
		m->pcFileOps = NULL;
	}
}

bool FolderView::HasFileOperations() const
{
	return m->pcFileOps != NULL;
}

bool FolderView::JobsPending() const
{
	return m->pcFileOps != NULL && m->pcFileOps->JobsPending();
}

FolderModel* FolderView::GetFolderModel() const
{
	return &m->cModel;
}

void FolderView::GetSelectedPaths( std::vector<String>* pcPaths ) const
{
	pcPaths->clear();
	std::vector<ItemIndex> cSelected;
	GetSelection( &cSelected );
	for( size_t i = 0; i < cSelected.size(); ++i )
		pcPaths->push_back( m->cModel.GetEntryPath( cSelected[i] ) );
}

HandlerId FolderView::on_path_changed( std::function<void( const String& cPath )> fnHandler )
{
	return m->cPathHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

HandlerId FolderView::on_file_invoked( std::function<void( const String& cPath )> fnHandler )
{
	return m->cFileHandlers.Add( std::move( fnHandler ), m->nNextId++ );
}

bool FolderView::remove_handler( HandlerId nId )
{
	if( m->cPathHandlers.Remove( nId ) || m->cFileHandlers.Remove( nId ) )
		return true;
	return ItemList::remove_handler( nId );
}

void FolderView::SetDirChangeMsg( Message* pcMessage )
{
	delete m->pcDirChangeMsg;
	m->pcDirChangeMsg = pcMessage;
}

void FolderView::_Invoked( ItemIndex nIndex )
{
	if( nIndex < 0 )
		return;
	String cPath = m->cModel.GetEntryPath( nIndex );
	if( m->cModel.IsDirectory( nIndex ) && m->bOpenFolders )
	{
		SetPath( cPath );
		return;
	}
	if( !m->cFileHandlers.IsEmpty() )
	{
		m->cFileHandlers( cPath );
		return;
	}
	if( m->bAutoLaunch )
	{
		try
		{
			RegistrarManager* pcManager = RegistrarManager::Get();
			pcManager->Launch( GetWindow(), cPath, true, "Open with..." );
			pcManager->Put();
		}
		catch( ... )
		{
		}
	}
}

void FolderView::_Watch()
{
	m->cMonitor.Unset();
	if( GetLooper() == NULL )
		return;
	m->cMonitor.SetTo( GetPath(), NWATCH_DIR | NWATCH_NAME, this, GetLooper() );
}

void FolderView::AttachedToWindow()
{
	ItemList::AttachedToWindow();
	_Watch();
}

void FolderView::DetachedFromWindow()
{
	m->cMonitor.Unset();
	ItemList::DetachedFromWindow();
}

void FolderView::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( m->pcFileOps != NULL && m->pcFileOps->KeyDown( this, pzString ) )
		return;
	if( pzString[0] == VK_BACKSPACE && pzString[1] == '\0' && m->bOpenFolders )
	{
		GoUp();
		return;
	}
	if( pzString[0] == VK_UP_ARROW && pzString[1] == '\0' && ( nQualifiers & QUAL_ALT ) && m->bOpenFolders )
	{
		GoUp();
		return;
	}
	ItemList::KeyDown( pzString, pzRawString, nQualifiers );
}

void FolderView::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() != M_NODE_MONITOR )
	{
		if( m->pcFileOps == NULL || !m->pcFileOps->HandleMessage( this, pcMessage ) )
			ItemList::HandleMessage( pcMessage );
		return;
	}
	int32 nEvent = -1;
	String cName;
	pcMessage->FindInt32( "event", &nEvent );
	pcMessage->FindString( "name", &cName );
	switch( nEvent )
	{
		case NWEVENT_CREATED:
			m->cModel.EntryCreated( cName );
			break;
		case NWEVENT_DELETED:
			m->cModel.EntryRemoved( cName );
			break;
		case NWEVENT_STAT_CHANGED:
		case NWEVENT_ATTR_WRITTEN:
		case NWEVENT_ATTR_DELETED:
			m->cModel.EntryChanged( cName );
			break;
		case NWEVENT_MOVED:
		default:
			// A rename or a move in or out: read the folder again
			Reload();
			break;
	}
}

void FolderView::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( m->pcFileOps == NULL || !m->pcFileOps->MouseDown( this, cPosition, nButtons ) )
		ItemList::MouseDown( cPosition, nButtons );
}

void FolderView::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( m->pcFileOps == NULL || !m->pcFileOps->MouseUp( this, cPosition, nButtons, pcData ) )
		ItemList::MouseUp( cPosition, nButtons, pcData );
}

void FolderView::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	if( m->pcFileOps == NULL || !m->pcFileOps->MouseMove( this, cPosition, nCode, nButtons, pcData ) )
		ItemList::MouseMove( cPosition, nCode, nButtons, pcData );
}
