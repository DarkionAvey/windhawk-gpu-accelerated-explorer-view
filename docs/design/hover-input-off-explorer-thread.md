# Hover while a navigation holds Explorer's thread

## Problem
The overlay is a window of Explorer's UI thread, so its mouse messages wait
while that thread works. A navigation's commit (`ShellTabWindowClass` 0x700)
holds it for 250-450 ms. Mouse moves then arrived 265-328 ms late (1.1.42 trace,
`message-age`), and the hover jumped from the first item to the last.

## Design
- **Start:** the navigation starts (`optimisticStartedAt` set), and the owner
  sets `laneTracking`. `PublishLanePointerTracking` publishes it to the tab's
  presentation lane with the next model and keeps the lane on the frame clock.
- **Tracking:** at each frame it draws, the lane reads the pointer
  (`TrackLanePointer`). It uses the owner's hit test (`ApplyPointerHit`,
  `ClearPointerHit`, split out of `UpdatePointerHover`/`ClearPointerHover`)
  and keeps its own hover across the owner's models.
  - Everything it reads (`GetCursorPos`, window rectangles, Z order, cloaking,
    `GetGUIThreadInfo`) sends no message, so the busy thread cannot block it.
  - It defers to the owner while a button is held, or while Explorer's thread
    holds the pointer (menu, move/size loop, capture).
  - A hover hidden by typing (Enter) stays hidden until the pointer leaves
    where it was, as on the owner.
- **End:** the owner has caught up. Either the navigation settled with no mouse
  input waiting in its queue (`GetQueueStatus`), or the owner handles its first
  `WM_MOUSEMOVE` after it settled. Its hover is then current, and pointer
  messages decide again.
- **Not while** the owner arbitrates the pointer: a press, drag, marquee,
  rename, touch, scrollbar or header drag, an inactive tab, or Miller columns
  (their columns bind on the owner's thread).
- Nothing listens to input: no input thread, hook or raw-input registration.
  The cost is one cursor read per drawn frame, during a navigation only.

## Not covered
- Explorer stalls other than a navigation. Hover stays on messages there, as
  in 1.1.41.
- The mouse wheel, item tips, point-to-select and keys stay on Explorer's thread.
