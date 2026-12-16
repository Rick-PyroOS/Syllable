/*  libos - ItemList: a fast list of rows from an ItemModel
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

#ifndef __F_GUI_ITEMLIST_H__
#define __F_GUI_ITEMLIST_H__

#include <gui/view.h>
#include <gui/itemmodel.h>
#include <util/invoker.h>
#include <util/callbacklist.h>
#include <graphics/textlayout.h>

#include <functional>
#include <vector>

namespace graphics
{
class Graphics;
}

namespace os
{

class Menu;
class ItemList;
class ItemListHeader;

/** \brief Draws the rows of an ItemList.
 * \par Description:
 *	The default draws through graphics::ControlLook: DrawListRow() for
 *	the row's background and selection, then the icon, the title and
 *	subtitle, the accessory text and a key cap for the shortcut; and
 *	DrawSectionHeader() for sections.  Subclass it for custom rows (a
 *	colour swatch, a progress bar) without subclassing the list.
 *****************************************************************************/
class ItemDelegate
{
public:
	ItemDelegate();
	virtual ~ItemDelegate();

	/** Every row has the same height, and every section header; that is
	 *  what keeps the list's cost to the rows on screen */
	virtual float GetRowHeight( ItemList* pcList );
	virtual float GetSectionHeight( ItemList* pcList );
	/** nState: graphics::ControlLook's STATE_SELECTED, STATE_HOVER,
	 *  STATE_FOCUSED (the list has the focus), STATE_DISABLED,
	 *  STATE_INACTIVE_WINDOW */
	virtual void DrawItem( graphics::Graphics& cGraphics, ItemList* pcList, const Rect& cRect, ItemIndex nIndex,
			       const ItemData& sItem, uint32 nState );
	/** One tile of a list in grid mode (ItemList::SetGridMode()); section
	 *  headers still go to DrawItem().  The default draws the tile with
	 *  ControlLook::DrawGridTile(), the icon large and centred, and the
	 *  title (and subtitle) under it */
	virtual void DrawTile( graphics::Graphics& cGraphics, ItemList* pcList, const Rect& cRect, ItemIndex nIndex,
			       const ItemData& sItem, uint32 nState );

private:
	uint32 __reserved[4];
};

/** \brief A list of rows from an ItemModel, at a cost that depends on the
 *  rows on screen, not the rows in the list.
 * \ingroup gui
 * \par Description:
 *	One View: no child views per row or column, and no objects per row.
 *	It asks the model for the rows it paints, and an ItemDelegate draws
 *	them through ControlLook.  Rows have one height and section headers
 *	another, so the row at a y position is arithmetic (or a binary search
 *	with sections), and a model reset costs O(sections), not O(rows).
 * \par
 *	Keyboard: Up, Down, Page Up, Page Down, Home, End, Enter (invoke),
 *	Space and Ctrl+A (multi-select), and type-to-select.  Mouse: click,
 *	Ctrl+click and Shift+click (multi-select), double-click (invoke),
 *	right-click (on_context_menu()), the wheel and a scroll bar.
 * \par
 *	SelectNext() and SelectPrevious() let a SearchField keep the focus
 *	while its arrow keys move the list (SearchField::SetKeyTarget() does
 *	that for you).
 * \par Events
 *	on_selection_changed(), on_invoke(), on_hover() and on_context_menu()
 *	take lambdas.  For messages, SetSelectionMessage() and the invoke
 *	message (Invoker::SetMessage()) go to the target with an "index".
 * \par Tree
 *	With a model whose IsTree() is true (TreeItemModel), rows are indented
 *	by depth with an expander.  Click the expander, or press Right and
 *	Left, to open and close a row; Left on a closed row goes to its parent,
 *	Right on an open one to its first child.
 * \par Grid
 *	SetGridMode() lays the items out as tiles that wrap to the width (an
 *	emoji picker, a file or app grid).  Section headers still take a whole
 *	row.  The arrow keys move in two dimensions; Up and Down cross section
 *	headers to the nearest tile in the same column.
 * \par Columns
 *	AddColumn() turns the list into a table: a header across the top and
 *	one cell per column in each row.  Column 0 is the row's icon, title
 *	and subtitle; columns 1, 2, ... are ItemData::cCells.  The last column
 *	takes whatever width is left.  Drag a column's right edge to resize
 *	it; click its title to sort by it (on_sort(), or VectorItemModel::Sort()
 *	when nothing handles it, keeping the selection).
 *****************************************************************************/
class ItemList : public View, public Invoker
{
public:
	typedef std::function<void()> VoidHandler;
	typedef std::function<void( ItemIndex )> IndexHandler;
	typedef std::function<void( ItemIndex, Menu& )> MenuHandler;

	ItemList( const Rect& cFrame, const String& cName, ItemModel* pcModel = NULL,
		  uint32 nResizeMask = CF_FOLLOW_ALL, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~ItemList();

	/** Not owned; NULL for none.  The list listens to it until replaced. */
	void SetModel( ItemModel* pcModel );
	ItemModel* GetModel() const;
	/** Not owned; NULL for the default delegate */
	void SetDelegate( ItemDelegate* pcDelegate );
	ItemDelegate* GetDelegate() const;

	void SetMultiSelect( bool bMulti );
	bool IsMultiSelect() const;
	/** Enable or disable the list.  A disabled list is drawn dimmed and
	 *  takes no clicks or keys (it still scrolls) */
	void SetEnable( bool bEnabled );
	bool IsEnabled() const;
	/** The icon's size in rows (default 24) */
	void SetIconSize( float vSize );
	float GetIconSize() const;
	/** Call after the delegate's heights change */
	void RowHeightsChanged();

	// --- Selection ------------------------------------------------------------

	/** The current selected row (the keyboard's), or -1 */
	ItemIndex GetSelected() const;
	void GetSelection( std::vector<ItemIndex>* pcIndices ) const;
	bool IsSelected( ItemIndex nIndex ) const;
	/** bExtend: Shift (multi-select); else only this row */
	void Select( ItemIndex nIndex, bool bExtend = false );
	void ClearSelection();
	/** Add one row to the selection, or take one away, leaving the rest
	 *  (a single-select list selects just it, or clears) */
	void SetSelected( ItemIndex nIndex, bool bSelected );
	void SelectAll();
	/** The next/previous selectable row; false at the end */
	bool SelectNext();
	bool SelectPrevious();
	bool SelectFirst();
	/** on_invoke() and the invoke message for the selected row */
	void InvokeSelected();

	// --- Geometry ---------------------------------------------------------

	void ScrollToItem( ItemIndex nIndex );
	/** The row at a point in the view, or -1 */
	ItemIndex IndexAt( const Point& cPos ) const;
	/** The row's rectangle in the view (it may be outside the bounds) */
	Rect GetItemRect( ItemIndex nIndex ) const;
	/** The total height of the rows */
	float GetContentHeight() const;
	/** Repaint one row (after the app changed something the model
	 *  didn't report) */
	void InvalidateItem( ItemIndex nIndex );

	// --- Grid -----------------------------------------------------------------

	/** Tiles instead of rows */
	void SetGridMode( bool bGrid );
	bool IsGridMode() const;
	/** The smallest tile width and the tile height (default 96 x 96).
	 *  Tiles stretch to fill the width, as many to a row as fit */
	void SetTileSize( const Point& cSize );
	Point GetTileSize() const;
	/** The tiles in a row, at the current width (1 when not a grid) */
	int GetGridColumns() const;
	/** How a grid's items look: GRID_TILES (the default) a card for each
	 *  tile (ControlLook::DrawGridTile()); GRID_ICONS an icon view's, a
	 *  highlight round the icon and its label only when it is selected or
	 *  hovered, and the focus ring on the keyboard's item in a multi-select
	 *  list (ControlLook::DrawIconItem()) */
	enum GridStyle { GRID_TILES, GRID_ICONS };
	void SetGridStyle( GridStyle eStyle );
	GridStyle GetGridStyle() const;

	// --- Tree -----------------------------------------------------------------

	/** Open or close a tree row (a model whose IsTree() is true, such as
	 *  TreeItemModel); false if it has no children */
	bool Expand( ItemIndex nIndex );
	bool Collapse( ItemIndex nIndex );
	/** Where a tree row's expander is drawn (and clicked) */
	Rect GetExpanderRect( ItemIndex nIndex ) const;
	/** Where a row's check box is (ItemData::eCheck), or an invalid Rect */
	Rect GetCheckRect( ItemIndex nIndex ) const;

	// --- Columns ------------------------------------------------------------

	/** Add a column; the first one also shows the header.
	 * \return its index */
	int AddColumn( const String& cTitle, float vWidth, graphics::eAlignmentMode eAlign = graphics::TEXTLAYOUT_ALIGN_LEFT,
		       bool bSortable = true );
	void RemoveColumn( int nColumn );
	void ClearColumns();
	int GetColumnCount() const;
	void SetColumnTitle( int nColumn, const String& cTitle );
	String GetColumnTitle( int nColumn ) const;
	void SetColumnWidth( int nColumn, float vWidth );
	/** The width the column is drawn at (the last one stretches) */
	float GetColumnWidth( int nColumn ) const;
	graphics::eAlignmentMode GetColumnAlignment( int nColumn ) const;
	bool IsColumnSortable( int nColumn ) const;
	/** One column's part of a row's rectangle */
	Rect GetCellRect( ItemIndex nIndex, int nColumn ) const;
	/** The column at an x position, or -1 */
	int ColumnAt( float vX ) const;
	void SetHeaderVisible( bool bVisible );
	bool IsHeaderVisible() const;
	float GetHeaderHeight() const;

	/** Show column nColumn as the sort column (-1 for none) and sort:
	 *  on_sort() handlers if there are any, else the model's SortRows().
	 *  Case is ignored and numbers go by value.  A list without columns
	 *  (a grid, plain rows) sorts too: column 0 is the title */
	void SortBy( int nColumn, bool bAscending = true );
	int GetSortColumn() const;
	bool IsSortAscending() const;

	// --- Events -----------------------------------------------------------

	HandlerId on_selection_changed( VoidHandler fnHandler );
	HandlerId on_invoke( IndexHandler fnHandler );
	/** The row under the mouse, -1 when it leaves */
	HandlerId on_hover( IndexHandler fnHandler );
	/** Right-click: add items to the menu; it opens if it has any */
	HandlerId on_context_menu( MenuHandler fnHandler );
	/** A column title was clicked (or SortBy() called): sort the model.
	 *  With a handler here the list doesn't sort a VectorItemModel itself */
	HandlerId on_sort( std::function<void( int nColumn, bool bAscending )> fnHandler );
	/** A tree row was opened or closed (by the user or Expand()/Collapse()) */
	HandlerId on_expanded( std::function<void( ItemIndex nIndex, bool bExpanded )> fnHandler );
	/** A column was resized by dragging its edge */
	HandlerId on_column_resized( IndexHandler fnHandler );
	/** A row's check box was ticked or cleared (a click on it, or Space) */
	HandlerId on_check( std::function<void( ItemIndex nIndex, bool bChecked )> fnHandler );
	/** The selected rows are being dragged (pressed on a selected row and
	 *  moved): start the drag, with BeginDrag(), and return true.  When
	 *  no handler starts one, the drag selects with a rectangle in a
	 *  multi-select list.  cPos is in the list's coordinates */
	HandlerId on_drag( std::function<bool( const Point& cPos )> fnHandler );
	bool remove_handler( HandlerId nId );
	void SetSelectionMessage( Message* pcMessage );

	// --- From View --------------------------------------------------------

	virtual void AttachedToWindow();
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );
	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void MouseDown( const Point& cPosition, uint32 nButton );
	virtual void MouseUp( const Point& cPosition, uint32 nButton, Message* pcData );
	virtual void MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData );
	virtual void WheelMoved( const Point& cDelta );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void Activated( bool bIsActive );
	virtual void WindowActivated( bool bIsActive );
	virtual void HandleMessage( Message* pcMessage );
	/** Select All (in a multiple-selection list) */
	virtual bool DoEditCommand( edit_command eCommand );

private:
	ItemList( const ItemList& );
	ItemList& operator=( const ItemList& );

	friend class ItemListModelLink;
	friend class ItemListHeader;
	void _ModelInserted( ItemIndex nFirst, int nCount );
	void _ModelRemoved( ItemIndex nFirst, int nCount );
	void _ModelChanged( ItemIndex nFirst, int nCount );
	void _ModelReset();
	void _ModelDeleted();

	void _UpdateHeights();
	void _UpdateScrollBar();
	void _SetScroll( float vScroll );
	float _ContentWidth() const;
	bool _IsSelectable( ItemIndex nIndex ) const;
	void _MoveTo( ItemIndex nIndex, bool bExtend );
	void _SelectionChanged( const std::vector<ItemIndex>& cOld );
	void _SetHover( ItemIndex nIndex );
	void _ToggleCheck( ItemIndex nIndex );
	void _UpdateMarquee( const Point& cPos );
	Rect _MarqueeRect() const;
	void _TypeSelect( const char* pzText );
	void _OpenContextMenu( ItemIndex nIndex, const Point& cScreenPos );
	uint32 _RowState( ItemIndex nIndex ) const;
	float _RowsTop() const;
	void _UpdateGrid() const;
	double _Offset( ItemIndex nIndex ) const;
	float _Height( ItemIndex nIndex ) const;
	double _Total() const;
	float _LineHeight() const;
	ItemIndex _FirstAt( float vY ) const;
	int _Column( ItemIndex nIndex ) const;
	float _GridTileWidth() const;
	bool _SetExpanded( ItemIndex nIndex, bool bExpanded );
	bool _AncestorIs( ItemIndex nIndex, ItemIndex nAncestor ) const;
	float _RowsHeight() const;
	void _LayoutChildren();
	void _ColumnsChanged();

	class Private;
	Private* m;
	uint32 __reserved[4];
};

}

#endif	// __F_GUI_ITEMLIST_H__
