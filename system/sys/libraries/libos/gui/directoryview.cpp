/*  libos - DirectoryView: a folder's files in a table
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

#include <gui/directoryview.h>
#include <util/message.h>
#include <string.h>

using namespace os;

class DirectoryView::Private
{
public:
	mutable FileRow cFile;	// what GetFile() returns
};

DirectoryView::DirectoryView( const Rect& cFrame, const String& cPath, uint32 nModeFlags, uint32 nResizeMask, uint32 nViewFlags )
	: FolderView( cFrame, "directory_view", cPath, nResizeMask )
{
	m = new Private;
	SetViewMode( VIEW_DETAILS );
	SetMultiSelect( ( nModeFlags & F_MULTI_SELECT ) != 0 );
	if( nModeFlags & F_NO_HEADER )
		SetHeaderVisible( false );
	// Files go to Invoked(), not to the registrar
	SetAutoLaunch( false );
	on_file_invoked( [this]( const String& cFilePath ) {
		std::vector<ItemIndex> cSelected;
		GetSelection( &cSelected );
		if( cSelected.empty() )
			return;
		Invoked( cSelected.front(), cSelected.back() );
	} );
	on_path_changed( [this]( const String& cNewPath ) { DirChanged( cNewPath ); } );
	on_drag( [this]( const Point& cPos ) { return DragSelection( cPos ); } );
}

DirectoryView::~DirectoryView()
{
	delete m;
}

void DirectoryView::ReRead()
{
	Reload();
}

void DirectoryView::SetPath( const String& cPath )
{
	FolderView::SetPath( cPath );
}

String DirectoryView::GetPath() const
{
	return FolderView::GetPath();
}

int DirectoryView::GetFileCount() const
{
	return GetFolderModel()->GetCount();
}

FileRow* DirectoryView::GetFile( int nRow ) const
{
	FolderModel* pcModel = GetFolderModel();
	if( nRow < 0 || nRow >= pcModel->GetCount() )
		return NULL;
	m->cFile.m_cName = pcModel->GetName( nRow );
	m->cFile.m_sStat = pcModel->GetStat( nRow );
	return &m->cFile;
}

void DirectoryView::DirChanged( const String& cNewPath )
{
}

void DirectoryView::Invoked( int nFirstRow, int nLastRow )
{
}

bool DirectoryView::DragSelection( const Point& cPos )
{
	std::vector<String> cPaths;
	GetSelectedPaths( &cPaths );
	if( cPaths.empty() )
		return false;
	Message cData( 1234 );
	for( size_t i = 0; i < cPaths.size(); ++i )
		cData.AddString( "file/path", cPaths[i] );

	// The outline of the selected rows (as many as are in view)
	std::vector<ItemIndex> cSelected;
	GetSelection( &cSelected );
	Rect cOutline = GetItemRect( cSelected.front() ) | GetItemRect( cSelected.back() );
	cOutline &= GetBounds();
	if( !cOutline.IsValid() )
		cOutline = GetItemRect( cSelected.front() );
	BeginDrag( &cData, cPos - cOutline.LeftTop(), cOutline.Bounds() );
	return true;
}

void DirectoryView::HandleMessage( Message* pcMessage )
{
	FolderView::HandleMessage( pcMessage );
}

void DirectoryView::AttachedToWindow()
{
	FolderView::AttachedToWindow();
}

void DirectoryView::DetachedFromWindow()
{
	FolderView::DetachedFromWindow();
}

void DirectoryView::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	FolderView::MouseUp( cPosition, nButtons, pcData );
}

void DirectoryView::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	FolderView::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void DirectoryView::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	FolderView::KeyDown( pzString, pzRawString, nQualifiers );
}
