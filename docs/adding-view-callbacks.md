# Adding a lambda callback to View (libos, `cairo` branch)

The first set is in: `on_mouse_down`, `on_mouse_up`, `on_mouse_move`,
`on_wheel`, `on_key_down`, `on_key_up` and `on_focus_changed`. This page is
the recipe for the rest (`on_frame_changed`, `on_paint`, `on_drop` and so on).
The design and the full list are in `lambda-event-handlers.md`.

## How one works, end to end

```
appserver message -> Window::DispatchMessage -> view->_DeliverMouseDown(...)
    -> no handlers? call the virtual MouseDown() and stop (same as before)
    -> else fill a MouseEvent, run every handler in order
    -> view deleted by a handler? stop
    -> nobody called ev.Accept()? call the virtual MouseDown()
         -> base View::MouseDown() bubbles to parent->_DeliverMouseDown()
```

So old code that overrides `MouseDown()` behaves exactly as before, and
handlers on a parent see events its children didn't take.

## The six steps

Take `on_frame_changed` as the example.

1. **Event struct**, in `include/os/gui/viewevents.h`. Derive from
   `ViewEvent`, add the fields, end with `uint32 __res2[4];` so fields can be
   added later without breaking apps. Add the handler typedef.

   ```cpp
   struct FrameEvent : ViewEvent
   {
       Rect cOldFrame;
       Rect cNewFrame;
       uint32 __res2[4];
   };
   typedef std::function<void( const FrameEvent& )> FrameHandler;
   ```

   If an existing struct already fits (a new mouse event uses
   `MouseEvent`), skip this step.

2. **Public method**, in `include/os/gui/view.h`, next to the others:
   `HandlerId on_frame_changed( FrameHandler cHandler );`

3. **Private deliver function**, in `view.h` with the other `_Deliver*`:
   `void _DeliverFrameChanged( const Rect& cOld, const Rect& cNew );`

4. **The list**, in `View::Private` in `view.cpp`:
   `CallbackList<const FrameEvent&> m_cFrameHandlers;`
   Then add it to `remove_handler()` and `remove_all_handlers()`.
   (Forgetting this is the most common slip.)

5. **The two functions** in `view.cpp`, after the existing ones. Copy
   `_DeliverMouseDown()` and change the names:

   ```cpp
   HandlerId View::on_frame_changed( FrameHandler cHandler )
   {
       return ( m->m_cFrameHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
   }

   void View::_DeliverFrameChanged( const Rect& cOld, const Rect& cNew )
   {
       if( m->m_cFrameHandlers.IsEmpty() )
       {
           FrameSized( ... );          // the old virtual, unchanged
           return;
       }
       std::shared_ptr<bool> pbAlive = m->m_pbAlive;
       FrameEvent sEvent = FrameEvent();

       _FillEvent( &sEvent );
       sEvent.cOldFrame = cOld;
       sEvent.cNewFrame = cNew;
       m->m_cFrameHandlers( sEvent );
       if( *pbAlive && !sEvent.bAccepted )
       {
           FrameSized( ... );
       }
   }
   ```

   Keep the `pbAlive` copy: a handler may delete the view, and the check
   stops us touching it afterwards.

6. **Call sites.** Find where the virtual is called today
   (`grep -n "FrameSized(" libraries/libos/gui/*.cpp`) and call
   `_Deliver*()` there instead. Only the calls that come from the system
   need changing. A subclass calling its own base `FrameSized()` stays as is.
   If the base virtual forwards to the parent (like `MouseDown()`), make it
   call `m_pcParent->_Deliver*()` so the parent's handlers run too.

## Rules

- Names are snake_case `on_*` and return a `HandlerId`. Ids are unique per
  view, so `remove_handler( id )` works on any list.
- Handlers run on the window thread with the window locked. Don't lock it
  again, and don't block.
- Adding or removing handlers from inside a handler is safe.
- Don't put `std::string` or STL containers in the event structs; plain
  types, `Point`, `Rect` and pointers only.
- Events that have no virtual today (for example `on_click`) skip the
  virtual: run the handlers and stop.

## Testing

Add a case to `libraries/libos/tests/` (see `view_callbacks_test.cpp`):
make a `Window`, add the view, post the message to the window and check the
handler ran, that `Accept()` stopped the virtual, and that removing the
handler works.
