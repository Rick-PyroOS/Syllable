/*  libos - layouts: os::GroupLayout, os::GridLayout, os::CardLayout
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_LAYOUT_H__
#define __F_GUI_LAYOUT_H__

#include <vector>
#include <gui/guidefines.h>
#include <gui/rect.h>
#include <gui/point.h>

namespace os
{

class View;
class Layout;

/** How an item sits in the space a layout gives it, when that is more
 *  than its maximum size: ALIGN_LEFT, ALIGN_RIGHT or ALIGN_CENTER across,
 *  ALIGN_TOP, ALIGN_BOTTOM or ALIGN_CENTER down.
 * \ingroup gui */
struct LayoutAlignment
{
	LayoutAlignment( alignment eH = ALIGN_LEFT, alignment eV = ALIGN_CENTER ) : eHorizontal( eH ), eVertical( eV ) {}
	alignment eHorizontal;
	alignment eVertical;
	bool operator==( const LayoutAlignment& c ) const { return eHorizontal == c.eHorizontal && eVertical == c.eVertical; }
};

/** An explicit size's x or y that is not set (View::SetExplicitMinSize()...) */
static const float SIZE_UNSET = -1.0f;
/** A maximum without limit */
static const float SIZE_UNLIMITED = COORD_MAX;

/** Something a layout places: a view, a nested layout, or space
 * \ingroup gui
 * \par Description:
 *	Its sizes: the smallest it can be, the largest, and the one it would
 *	like.  A layout never makes an item smaller than its minimum (if the
 *	space is short, items are cut off at the end) and never larger than its
 *	maximum (it is placed in the space by its alignment).
 * \sa os::Layout, View::SetLayout()
 *****************************************************************************/
class LayoutItem
{
public:
	LayoutItem();
	virtual ~LayoutItem();

	virtual Point GetMinSize() = 0;
	virtual Point GetMaxSize() = 0;
	virtual Point GetPreferredSize() = 0;
	virtual LayoutAlignment GetAlignment();
	/** Whether its height depends on its width (wrapping text) */
	virtual bool HasHeightForWidth();
	/** Its heights at vWidth; the default gives its normal heights */
	virtual void GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred );
	/** A hidden item takes no space; the default is visible */
	virtual bool IsVisible();

	/** Where it goes, in the owner view's coordinates */
	virtual void SetFrame( const Rect& cFrame ) = 0;
	virtual Rect GetFrame() const = 0;
	/** The view it is, or NULL */
	virtual View* GetView() const;

	/** Sizes and alignment that win over its own; SIZE_UNSET in x or y
	 *  leaves that one as it is */
	void SetExplicitMinSize( const Point& cSize );
	void SetExplicitMaxSize( const Point& cSize );
	void SetExplicitPreferredSize( const Point& cSize );
	void SetExplicitAlignment( const LayoutAlignment& cAlignment );

	/** Its sizes with the explicit ones, min <= preferred <= max */
	Point GetLayoutMinSize();
	Point GetLayoutMaxSize();
	Point GetLayoutPreferredSize();
	LayoutAlignment GetLayoutAlignment();

	/** The layout it is in */
	Layout* GetParentLayout() const;
	/** Its sizes may have changed: the layouts it is in lay out again */
	virtual void InvalidateLayout();

private:
	friend class Layout;
	LayoutItem( const LayoutItem& );
	LayoutItem& operator=( const LayoutItem& );
	Layout* m_pcParent;
	Point m_cExplicitMin, m_cExplicitMax, m_cExplicitPreferred;
	LayoutAlignment m_cExplicitAlignment;
	bool m_bExplicitAlignment;
};

/** The base of layouts: items placed in a view
 * \ingroup gui
 * \par Description:
 *	A layout belongs to a view (View::SetLayout(), Window::SetLayout()),
 *	or sits in another layout as an item.  The views added to it become
 *	children of that view; their frames are set when the view is sized,
 *	or when an item's size changes (View::InvalidateLayout()).
 *
 *	Most code builds layouts with os::LayoutBuilder.
 * \sa os::GroupLayout, os::GridLayout, os::CardLayout, os::LayoutBuilder
 *****************************************************************************/
class Layout : public LayoutItem
{
public:
	/** Spacing or insets that follow the theme (ControlLook::GetLayoutSpacing(), GetLayoutBorders()) */
	static const float LOOK_SPACING;

	Layout();
	/** Deletes its items; the views stay (they are children of the owner) */
	virtual ~Layout();

	/** The view it lays out (for a nested layout, its parent's) */
	View* GetOwner() const;

	/** Adds a view at the end, with the layout's defaults */
	LayoutItem* AddView( View* pcView );
	/** Takes a view's item out and deletes it; the view stays */
	bool RemoveView( View* pcView );
	/** Takes an item out (the caller deletes it) */
	bool RemoveItem( LayoutItem* pcItem );
	int GetItemCount() const;
	LayoutItem* GetItemAt( int nIndex ) const;
	int IndexOfItem( const LayoutItem* pcItem ) const;
	int IndexOfView( const View* pcView ) const;
	/** The item of pcView, here or in a nested layout */
	LayoutItem* FindView( const View* pcView ) const;

	/** Space round the items: each side, or LOOK_SPACING for the theme's */
	void SetInsets( float vLeft, float vTop, float vRight, float vBottom );
	void SetInsets( float vAll );
	Rect GetInsets() const;

	/** Lays the items out now (in the frame it last had) */
	void Relayout();

	/** Space that soaks up what is left over (weight 1 in a group) */
	static LayoutItem* CreateGlue();
	/** A gap of a set size, both ways */
	static LayoutItem* CreateStrut( float vSize );
	/** Space at least cMin and at most cMax */
	static LayoutItem* CreateSpace( const Point& cMin, const Point& cMax );

	virtual Point GetMinSize();
	virtual Point GetMaxSize();
	virtual Point GetPreferredSize();
	virtual bool HasHeightForWidth();
	virtual void GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred );
	virtual bool IsVisible();
	virtual void SetFrame( const Rect& cFrame );
	virtual Rect GetFrame() const;
	virtual void InvalidateLayout();

	// libos internal: for the item a view is in
	static bool _IsViewShown( View* pcView );
	static void _LayOutView( View* pcView );

protected:
	/** pcItem, at nIndex (-1: the end) */
	LayoutItem* _AddItem( LayoutItem* pcItem, int nIndex = -1 );
	/** A subclass keeps its per-item data in step */
	virtual void ItemAdded( LayoutItem* pcItem, int nIndex );
	virtual void ItemRemoved( LayoutItem* pcItem, int nIndex );
	/** The sizes of what is inside, without the insets */
	virtual void DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred ) = 0;
	/** Places the items in cContent (the frame less the insets) */
	virtual void DoLayout( const Rect& cContent ) = 0;
	/** The content's heights at vWidth (insets taken off); for HasHeightForWidth() */
	virtual void DeriveHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred );
	/** The spacing vSpacing stands for (LOOK_SPACING worked out) */
	float _Spacing( float vSpacing ) const;
	/** An item's frame, made whole and given to it */
	static void _Place( LayoutItem* pcItem, const Rect& cCell );

private:
	friend class View;
	friend class LayoutItem;
	void _SetOwner( View* pcOwner );
	void _Derive();
	void _InvalidateCache();
	class Private;
	Private* m;
};

/** Items in a row (HORIZONTAL) or a column (VERTICAL)
 * \ingroup gui
 * \par Description:
 *	Each item gets its preferred length.  Space over goes to the items
 *	that can grow, by weight, up to their maximum; what is still over is
 *	left at the end (add glue to centre or right-align them).  Space short
 *	comes off the items that can shrink, down to their minimum.  Across,
 *	each item is as wide as the layout (up to its maximum) and placed by
 *	its alignment.
 *****************************************************************************/
class GroupLayout : public Layout
{
public:
	GroupLayout( orientation eOrientation = VERTICAL, float vSpacing = LOOK_SPACING );
	virtual ~GroupLayout();

	LayoutItem* AddView( View* pcView, float vWeight = 1.0f );
	LayoutItem* AddView( int nIndex, View* pcView, float vWeight = 1.0f );
	/** pcItem (owned): a nested layout, glue, a strut */
	LayoutItem* AddItem( LayoutItem* pcItem, float vWeight = 1.0f );
	LayoutItem* AddItem( int nIndex, LayoutItem* pcItem, float vWeight = 1.0f );

	void SetItemWeight( int nIndex, float vWeight );
	float GetItemWeight( int nIndex ) const;
	void SetSpacing( float vSpacing );
	float GetSpacing() const;
	void SetOrientation( orientation eOrientation );
	orientation GetOrientation() const;

protected:
	virtual void ItemAdded( LayoutItem* pcItem, int nIndex );
	virtual void ItemRemoved( LayoutItem* pcItem, int nIndex );
	virtual void DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred );
	virtual void DoLayout( const Rect& cContent );
	virtual void DeriveHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred );

private:
	class Private;
	Private* m;
};

/** Items in rows and columns, an item spanning several if it likes
 * \ingroup gui
 * \par Description:
 *	A column is as wide as its widest item wants (rows likewise).  Space
 *	over goes to the columns that can grow (one with an item that can),
 *	by weight.  The usual form: labels in column 0, which don't grow, and
 *	fields in column 1, which take the rest.
 *****************************************************************************/
class GridLayout : public Layout
{
public:
	GridLayout( float vHSpacing = LOOK_SPACING, float vVSpacing = LOOK_SPACING );
	virtual ~GridLayout();

	LayoutItem* AddView( View* pcView, int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1 );
	LayoutItem* AddItem( LayoutItem* pcItem, int nColumn, int nRow, int nColumnSpan = 1, int nRowSpan = 1 );

	int GetColumnCount() const;
	int GetRowCount() const;
	/** A column's share of space over (1 by default; 0 never grows) */
	void SetColumnWeight( int nColumn, float vWeight );
	void SetRowWeight( int nRow, float vWeight );
	void SetMinColumnWidth( int nColumn, float vWidth );
	void SetMaxColumnWidth( int nColumn, float vWidth );
	void SetMinRowHeight( int nRow, float vHeight );
	void SetMaxRowHeight( int nRow, float vHeight );
	void SetSpacing( float vHSpacing, float vVSpacing );

protected:
	virtual void ItemAdded( LayoutItem* pcItem, int nIndex );
	virtual void ItemRemoved( LayoutItem* pcItem, int nIndex );
	virtual void DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred );
	virtual void DoLayout( const Rect& cContent );

private:
	class Private;
	Private* m;
};

/** One item at a time, all in the same place (pages, cards)
 * \ingroup gui
 * \par Description:
 *	As big as its biggest item needs.  The items not shown are hidden.
 *****************************************************************************/
class CardLayout : public Layout
{
public:
	CardLayout();
	virtual ~CardLayout();

	LayoutItem* AddView( View* pcView );
	LayoutItem* AddItem( LayoutItem* pcItem );
	/** Shows item nIndex (the first one added is shown) */
	void SetVisibleItem( int nIndex );
	int GetVisibleIndex() const;

protected:
	virtual void ItemAdded( LayoutItem* pcItem, int nIndex );
	virtual void ItemRemoved( LayoutItem* pcItem, int nIndex );
	virtual void DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred );
	virtual void DoLayout( const Rect& cContent );

private:
	void _ShowItems();
	class Private;
	Private* m;
};

}

#endif	// __F_GUI_LAYOUT_H__
