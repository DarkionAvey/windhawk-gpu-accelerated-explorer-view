 # Changelog

## 1.2.4
- **ADDED** With "Single-click to open an item", themes can stop a resting mouse from selecting items with `view-single-click-hover-select="false"`. See THEMING.md.

- **IMPROVED** Log verbosity 2 no longer writes two Miller lines on every frame.
- **IMPROVED** Automatic black or white text, such as on the type-to-select box and on themed highlights, is now chosen by how readable each one really is (the APCA contrast method). White is now used on more mid-tone colors where it reads better than black.
- **IMPROVED** The type-to-select box's outline now matches its letters' automatic color instead of the file name's color, so it stays visible on a selected item.

- **FIXED** A theme's `text-color` for `DrawTypeSelect` now shows exactly that color. On a selected item the letters and the box mixed with the selection color, and the file name's color showed through around the letters.
- **FIXED** `border-style="dashed"` and `"dotted"` now work on `DrawTypeSelect`; they drew a solid outline before.
- **FIXED** The type-to-select box no longer shows a light fringe at its outlined corners, and with `border-radius="0"` its corners are square at every display scale.
- **FIXED** On a themed selection checkbox with a thick border, the checkmark no longer runs over the border.
- **FIXED** On a see-through themed checkbox, the checkmark is now black or white depending on the selected item behind it. Before, it followed the folder background, so it could be hard to read.
- **FIXED** A theme's `text-color` for the Details header (`DrawColumnHeader`) now shows exactly that color. Before, it was faded on every column except the sorted one. Without a `text-color`, captions keep their usual soft look.
- **FIXED** A theme's `text-color` for group headings (`PaintGroupHeading`) now shows exactly that color; it was slightly faded. The automatic heading color is now as strong as other automatic text, so it is a little darker on light backgrounds and a little brighter on dark ones.
- **FIXED** A thick themed column divider in the Details header was cut in half at the end of the last column. It now shows at its full width.
- **FIXED** The selection badge of a collapsed group no longer has blurry edges. This was most visible with square corners or a border.
- **FIXED** At large zoom levels, some folder icons stayed small while the others grew. Windows sometimes sends such a folder's picture with a wide empty border, and the mod now uses the folder's own icon instead.
- **FIXED** Pinching with two fingers on a touch screen below or beside a few items, such as the drives in This PC, made the items jump off screen instead of growing smoothly.
- **FIXED** In Miller view, after zooming (pinch or Ctrl+wheel), taps and clicks in columns with groups, such as This PC, now land on the items you see. Before, they followed the item sizes before the zoom, and a selection rectangle could flicker at the old end of the list. Changing the theme, the group heading size or the selection checkboxes had the same problem.
- **FIXED** Zooming (pinch or Ctrl+wheel) while files were added, removed or changed could leave stripes from the old zoom beside the new ones, so a short list such as This PC showed more stripes than items, and rows overlapped or jumped. When you pinch, or zoom in Miller view, rows that were moving now go straight to their places.
- **FIXED** Files added, removed or changed while zooming a list with Ctrl+wheel made the rows on screen jump by a row. The rows now keep their places, and the ones that move glide there.
- **FIXED** When a file renamed or changed by another program moved far in the sort order, rows near it could fly in from the middle of the list instead of sliding from where they were.
- **FIXED** Starting a Ctrl+wheel zoom while rows were still sliding made them jump to their places. In Details they now keep sliding through the zoom.
- **FIXED** While zooming out a list, a row with only its last pixels showing below the header could disappear at once when files changed. It now slides out like the others.
- **FIXED** On a busy PC, a folder or file icon could show slightly small and blurry until the folder was refreshed. It is now sharp from the start.
- **FIXED** When files were removed while a list was smoothly scrolling to its end, the scroll could run past the last item and then snap back.
- **FIXED** A row that was moving out of view could flash into view for a frame when the list was scrolled at the same moment.
- **FIXED** After Undo of a rename, the restored file could lose its selection, most often on a slow or busy PC. It now stays selected, as in Explorer.
- **FIXED** In Miller view, when a column's list refreshed while the column was still sliding in, its rows jumped to their new places instead of moving there smoothly.
- **FIXED** Expanded folder lines no longer show faint dots where one item's row meets the next; lines also end on whole pixels in column view and the drag rectangle's edge.
- **FIXED** A themed tooltip shadow with a spread now has a crisp edge at every display scale; at 150% it was soft.
- **FIXED** The swipe Back/Forward bubble no longer has one jagged edge with a thinner border on one side.

## 1.2.3
- **IMPROVED** Explorer starts a little faster with the mod on: functions that only write log lines are now looked up only when Log verbosity is on.
- **IMPROVED** The README now says that Sort by and Group by chosen in a Miller column stay saved for that folder after the mod is disabled, as in List view.

- **FIXED** When the list changed again during its animation while you scrolled, a row could race across the whole view in a few frames. It now stays within the same limit as other moving rows.
- **FIXED** On a Windows build that the mod does not know yet, opening an item's menu or closing a tab could crash Explorer. The mod now finds its own tabs without assumptions about Explorer's internals.
- **FIXED** When the mod is turned off while a menu is open, it no longer closes menus of other parts of Windows, such as the taskbar.

## 1.2.2
- **ADDED** Turning the mouse wheel over the horizontal scroll bar now scrolls sideways.
- **ADDED** Themes can set how far one wheel notch scrolls sideways with `view-wheel-lines-horizontal`, in steps or in pixels.

- **IMPROVED** Scrolling sideways with Shift+wheel or a tilting wheel is now as smooth as scrolling up and down. One notch follows Windows' horizontal scrolling setting and, by default, moves the same distance as a vertical notch. This is farther than before.
- **IMPROVED** Explorer no longer reads Windows' symbol files again at every start with the mod on. They are read once after a Windows update, then remembered.
- **IMPROVED** **New** in a folder's menu now appears only in tabs that show the mod's view. Before, it was also added in tabs that show Explorer's own view and on the desktop.
- **IMPROVED** Bug reports no longer ask for logs. **Log verbosity** is now described as a setting for developers.
- **IMPROVED** The README now shows Miller columns, expandable folders and right-button drag.
- **IMPROVED** The README now tells what Sort by and Group by in a Miller column save, and where.

- **FIXED** In Miller view, a two-finger swipe on a touch screen that started on or near a column divider resized the column. Two fingers now only scroll.
- **FIXED** A window opened by another program (Show in folder from a browser, a script) showed a command bar with only bare icons and a Filter menu until you clicked in the folder.
- **FIXED** In a grouped list with expanded folders, rows could be drawn on top of each other or leave blank lines after you saved or renamed a file. They could still be clicked where they should have been.
- **FIXED** Grouping by file extension no longer shows the same group several times, or mixes up rows, when a folder has both `.TXT` and `.txt` files.
- **FIXED** After you delete an item inside an expanded folder or a Miller column, Up and Down now continue from where it was, also after Undo. Before, they started again from the folder. In grouped lists they no longer jump to the first heading.
- **FIXED** After a sort, a grouping change or a change on disk, items now slide from where they were. Before, some appeared from nowhere, vanished or jumped. This holds at every window size and zoom, also when the list scrolls to another place by itself, and while you scroll with the mouse wheel. Rows that start and end out of view no longer slide through it, and expanding a large folder no longer slides a stack of its items out of view.
- **FIXED** In icon, tile and content views, a sort or grouping change after folders were expanded in Details could leave the view with no items to draw.
- **FIXED** In Miller columns, deleting an item near the end of a scrolled column no longer makes its rows jump while they move.
- **FIXED** In Miller columns, a column's own Sort by and Group by now move its rows also while the column changes width. Before, the rows jumped to their new places.
- **FIXED** When another program renames a file while the list is being updated, its row no longer jumps.
- **FIXED** When only a file's details change (size, date) while rows are still moving, those rows no longer snap to their places.
- **FIXED** With Miller columns, sorting the first column while another program changed files could leave the view waiting forever for its folders.
- **FIXED** "Show in folder" while another program changed the folder could select the item but not scroll to it.
- **FIXED** "Show in folder" while another program changed the folder could be lost: the earlier item stayed selected.
- **FIXED** When the folder changed during a smooth scroll, the scroll stopped before it got to its place.
- **FIXED** Expanded folders and Miller columns now follow every change on disk: new, renamed, moved and deleted items, also ones sent to the Recycle Bin or changed by another program. Before, a deleted item could stay in the list and give "cannot find the file" errors, or a new one could be missing.
- **FIXED** A selected item inside an expanded folder keeps its selection when another program renames a folder above it.
- **FIXED** The rename box now closes when its item is deleted, and the rename box of a new item opens, whichever program made the change.
- **FIXED** **New** in a folder's right-click menu now always belongs to that folder, in expanded folders and in Miller columns. Before, it was greyed out when you started from This PC, and offered only Folder when you started from a drive such as C:.
- **FIXED** In Miller columns, the small highlight that shows which folder is open no longer runs under the end of the folder's name.
- **FIXED** Paste could put in what you copied earlier when the Copy or Cut just before it did not complete, for example when you clicked another item while files in an expanded folder were still loading. Paste now does nothing until you copy again.
- **FIXED** Paste could run before its Copy, or the Copy could be lost, when the expanded folder was listed again in between.
- **FIXED** Memory used for New in Miller columns grew with each tab, and was freed while Windows could still be using it.
- **FIXED** Closing a tab or disabling the mod now releases the last menu opened in a Miller column.
- **FIXED** Disabling or updating the mod could stay at "Uninitializing..." until Explorer was restarted, after you had right-clicked a folder in a tab that was still open. The new version could then not start. If this happens while you update from an older version, restart Explorer once.
- **FIXED** Disabling or updating the mod could wait until you closed an open menu. The menu now closes by itself.
- **FIXED** With Log verbosity on, disabling the mod just after Explorer started could wait until you closed the missing functions message.
- **FIXED** Disabling the mod now releases everything it loaded for the command bar and for menus in expanded folders.

## 1.1.42
- **ADDED** The theme variables `view-wheel-lines-list` and `view-wheel-lines-grid` also take a distance in pixels, for example `10px` scrolls 10 pixels per mouse wheel notch. A number without a unit is still rows.

- **IMPROVED** The hover highlight keeps following the mouse while a folder opens, instead of freezing and then jumping to the last item.
- **IMPROVED** The letters you type to select a file, and the matching words in search results, now stand out in a solid accent-colored box. When typing, the box briefly pops with each letter. Themes can restyle it with `DrawTypeSelect`.

- **FIXED** Expanding or collapsing a folder in Details view while sizes and dates were still loading could show another file's size or date on a row.
- **FIXED** Dragging over items while an expanded folder finished loading could highlight and drop onto the wrong item.
- **FIXED** A drag that was still getting ready could start later under a different mouse press.
- **FIXED** When a folder listed the same file twice (such as recent files in Home), expanding another folder could make those copies swap places in an animation.
- **FIXED** Pressing Paste right after Copy or Cut on files inside an expanded folder could paste what was on the clipboard before.
- **FIXED** A command, menu, drag or batch rename made on files inside an expanded folder that were still loading was lost if the view was re-sorted meanwhile. A batch rename keeps the numbering order you saw when you typed the name.
- **FIXED** Switching to Explorer's own view right after selecting files inside an expanded folder could lose that selection instead of opening their folder with them selected.
- **FIXED** A selection whose items could not be looked up no longer waits forever, and selecting the same items again retries the lookup (for example once a network share is back).
- **FIXED** Some menu and command requests on files inside expanded folders could fall back to acting on only the top-level items.
- **FIXED** Files shown in Miller columns now update their icons and thumbnails when they change, like files in the open folder.
- **FIXED** When many files changed at once, their size and date could stay out of date until the folder was reopened.
- **FIXED** An expanded folder that could no longer be read (access removed, network share offline) emptied itself instead of keeping the files it showed.
- **FIXED** Hiding a file or making it read-only inside an expanded folder now updates its row even when nothing else about it changed.
- **FIXED** Shortcut thumbnails showed a second shortcut arrow in the corner.
- **FIXED** Renaming a shortcut in a library (or a folder opened through Libraries) failed with "file not found".
- **FIXED** Renaming several shortcuts at once inside an expanded folder could drop their .lnk extension and break them.
- **FIXED** The rename box now starts with the same name Explorer would show, so renaming can no longer remove a file's extension when the extension setting changed.
- **FIXED** New in a Miller column whose folder was moved or went offline created the item in the first column's folder instead.
- **FIXED** A folder's preview could stay out of date after its contents changed while the view showed no previews.
- **FIXED** Type to select: after a search that matched nothing from its first letter, the next letters were ignored until the search timed out.

## 1.1.41
- **ADDED** With "Single-click to open an item (point to select)" on, resting the mouse on an item selects it, as in Explorer. This now works in expanded folders and Miller columns too. In Miller columns the selected folder opens, as with the arrow keys. Holding Ctrl or Shift leaves the selection as it is.
- **ADDED** Themes can set the space between the backgrounds of neighbouring items (selection, hover, zebra stripes) with the `view-item-gap` variable, and in Explorer's Compact view with `view-item-gap-compact`. See THEMING.md.
- **ADDED** Dragging items with the right mouse button, as in Explorer. When you drop them, Windows shows its menu with Copy here, Move here and Create shortcuts here (and any options other apps add). This also works when dropping into the same folder, on the items themselves or on another file there. A right click that does not move still opens the normal right-click menu.
- **ADDED** Themes can set how many rows one mouse wheel notch scrolls, separately for list views (`view-wheel-lines-list`) and icon views (`view-wheel-lines-grid`). See THEMING.md.

- **IMPROVED** In icon views, each mouse wheel notch now scrolls exactly one row of items, whatever the icon size, so you never lose your place. Spinning the wheel faster still adds up. List views keep Windows' lines per notch, as in Explorer.
- **IMPROVED** Ctrl+wheel zoom now changes the size in proportion, so zooming back out from very large icons takes a few notches instead of minutes. Small sizes change as before.
- **IMPROVED** Miller column dividers now use the same color and thickness as the line beside Explorer's navigation pane, in light and dark mode.
- **IMPROVED** The file info tooltip now appears after the same steady delay each time. Small mouse movements no longer keep pushing it back.
- **IMPROVED** Icons no longer reload one by one when you switch back from the normal Explorer view or open a new tab. Icons that are already loaded all appear in the first frame.
- **IMPROVED** When you zoom icon views past Explorer's icon size, the space between each icon and its name stays the same as at the normal size instead of growing with the icon.

- **FIXED** With "point to select" on, resting the mouse on an item partly outside the view no longer scrolls the view.
- **FIXED** With Windows set to scroll 0 lines per wheel notch, the mouse wheel no longer scrolls list views.
- **FIXED** Holding Ctrl while drawing a second selection box no longer drops the items from the first box when the box starts at the edge of the view, beside the items (the usual place in folders with many files).
- **FIXED** A file that changed while the folder was open (for example a log still being written) kept showing its old size, date and attributes until you pressed F5.
- **FIXED** After dragging something in the normal Explorer view and switching back to the mod, dragging in the mod showed two drag pictures on top of each other.
- **FIXED** Delete, Cut, Copy and dragging no longer act on a previously selected file when you pick a file Explorer has not listed yet (for example a new file on a network or SSHFS drive). They act on the file you see selected.
- **FIXED** A Delete, Cut or Copy pressed while a large selection is still being prepared no longer runs on fewer files when one of them could not be confirmed. It is cancelled, and you can press it again on what is still selected.
- **FIXED** A view could stop following View changes made from the command bar (right-click View still worked), for example in This PC. The view now picks up the change, and the mod keeps trying to connect to Explorer's view events instead of giving up.
- **FIXED** Renaming several files at once, or choosing Rename from the classic right-click menu, no longer renames a different set of files when the selection changed while the box or menu was open. Nothing is renamed and Windows beeps.
- **FIXED** With more than 64 files selected, the list could briefly take an older selection of the same size as Explorer's current one.
- **FIXED** Ctrl+A right after a file was replaced by another (before Explorer caught up) could mark the new file as selected while Explorer selected the old one, so Delete or Cut could act on a file you did not see selected.
- **FIXED** Pressing the menu key (or Shift+F10) after moving with Ctrl+arrow no longer replaces your selection with the focused file. The menu is for the selected files, as in Explorer, or for the folder when nothing is selected.
- **FIXED** In Miller columns, after cancelling a column's classic right-click menu (or its "Show more options" menu), New from the command bar or a later header menu could still target that column instead of the open folder.
- **FIXED** In Miller columns, choosing another folder in the same column slides the next column up or down again (depending on which way you moved), also when the folder takes a while to list. It no longer slides in sideways.
- **FIXED** In Miller columns wider than the window, clicking a folder no longer makes the horizontal scroll jump back and forth.
- **FIXED** Selecting files inside expanded folders (or in a later Miller column) on a slow network share no longer freezes Explorer while the files are looked up. The lookup runs in the background; a right-click menu, a drag, Copy, Cut, Delete or a rename of several files waits for it and then goes ahead (a drag only while the button is still held). A folder that was listed again (for example after a file was replaced) no longer hands out the old file.
- **FIXED** In case-sensitive folders, cutting `Report.txt` no longer dims `REPORT.txt` too.
- **FIXED** In Miller columns with square selection corners (corner rounding 0) and side margins, the highlight behind an open folder's arrow now starts at the arrow and runs to the row's edge, like the selection beside it, instead of floating short of the edge.
- **FIXED** Each Miller column's divider line now belongs to that column: it moves, resizes, appears and disappears together with it. The last column shows its divider only while its width is animating, so it no longer looks like a border at the edge of the view.
- **FIXED** Some folder icons (for example Users, or appcompat in Windows) showed a black square behind them. Windows sometimes keeps a copy of a folder's preview without transparency, at any size; the mod now restores the folder's transparent outline and keeps what the preview shows inside.
- **FIXED** Dragging files over a broken item inside an expanded folder (for example a damaged shortcut) no longer drops them into that folder instead. The drop is refused.
- **FIXED** In case-sensitive folders, where `Report` and `REPORT` can sit side by side, menus, commands and selection checks no longer mix up the two. Selecting files from both folders used to show a menu for the wrong file.
- **FIXED** The divider between Miller columns can now be dragged with touch or a pen. With touch, a sideways drag that starts near the divider (on the scroll bar or just inside the next column) resizes the column; vertical drags and taps there still go to the scroll bar or the list. Double-tap the divider to fit the column, as a double-click does.
- **FIXED** A Miller column can no longer be dragged so narrow that only its icon shows. It stops at half the standard column width, which follows text size and zoom.
- **FIXED** Double-clicking a Miller divider to fit This PC's column now leaves room for the drives' storage bars instead of hiding them. Narrowing the column further by hand still hides the bars.

## 1.1.40
- **ADDED** In Miller columns, you can drag the divider between two columns to resize the column before it, and double-click it to fit that column to its names, with the same animation as in Details. The width lasts while the column stays open and is not saved.
- **ADDED** In Miller columns, when you select an item in a column that also has a folder open in the next column, the open folder's highlight shrinks to a small square around its arrow. This makes the real selection clear. The highlight grows back when you select that folder again.

- **IMPROVED** Clicking an expanded folder's nesting line while browsing far down inside it now collapses the folder and scrolls back to it, so the folder ends up under the pointer.
- **IMPROVED** Returning to a window or tab with many expanded folders in Details no longer freezes it while every folder is listed again. Folders that did not change keep their rows as they are.
- **IMPROVED** In Miller columns, a folder that is slow to open shows a spinner on its arrow, and its column slides in once its files are ready instead of sliding in empty. Columns further right fade out but keep their space, so the view no longer shrinks and grows again. Pressing Right on that folder moves into its column when it opens.
- **IMPROVED** In Details, double-clicking a column divider now fits only the column to its left, as in Explorer. The other columns keep their widths. The fit also counts long names and values that are not on screen, and the indentation of expanded folders.

- **FIXED** Ctrl+wheel past the smallest or largest zoom no longer restarts the bounce with every wheel notch, which made it jitter. Touch and touchpad pinch are unchanged.
- **FIXED** In This PC, storage bars keep their start position while folders expand and while drives scroll in and out of view.
- **FIXED** Children of an expanded folder no longer slide in from the wrong direction when the folder's final order arrives mid-animation.
- **FIXED** Shares on a network server (`\\server`) open on double-click again, and right-clicking one shows its own menu instead of the empty-space menu.
- **FIXED** Typing a name to select a file works again after a confirmation dialog leaves focus on the Explorer window.
- **FIXED** A file that appears on a network or SSHFS drive without Explorer noticing can now be selected right away, without pressing F5 first.
- **FIXED** Collapsing a folder, deleting files or regrouping no longer drops the zebra stripes, tree lines, chevrons and detail columns of the rows that are leaving; they close smoothly as whole rows in every view.
- **FIXED** Zebra stripes stay still like a backdrop while rows expand, collapse or move; only where the striping has to change does a stripe grow in or shrink away, merging with its neighbour.
- **FIXED** After Alt+Tab, rows inside expanded folders no longer shuffle and slide back into place.
- **FIXED** In Details with expanded folders, rows no longer show up blank while you drag the scrollbar quickly through a long list.
- **FIXED** In a case-sensitive folder, an expanded folder deleted next to a folder with the same name in other letter case no longer stays expanded.
- **FIXED** In a case-sensitive folder, renaming an item so it differs from another only by letter case (for example to REPORT next to report) no longer lets Explorer select the wrong one of the two before the folder refreshes.
- **FIXED** In Miller columns inside a case-sensitive folder, New could create the item in a folder that differs from the open one only by letter case (for example in REPORT instead of report).
- **FIXED** In Miller columns, Explorer could briefly read the selection of the wrong column (for example in the status bar or the details pane) while a command was running in another column.
- **FIXED** After switching to always show icons, programs and other items with their own icon no longer ask Windows for their icon again on every frame until it arrives.
- **FIXED** In Miller columns, after a column's right-click menu closed, another classic menu opened in the same window could still act on that column's folder.
- **FIXED** In This PC grouped by Type, mapped network drives now show under "Network locations", as in Explorer, and not under "Devices and drives". (thanks @KirillShchetinnikov, #69)
- **FIXED** Folders whose full path is longer than 260 characters now open as expanded folders and as Miller columns, and their files show their type. Files made, renamed or deleted in such folders now show the change, and live updates work in them.
- **FIXED** At the top of a folder, a new item that sorts first now shows. Before, the view scrolled down by one row and hid it. (thanks @MistaMark, #67)
- **FIXED** In Miller columns, a column that is still sliding in now keeps its slide when you open a folder in it. Before, it jumped to its place while the column before it was still moving.
- **FIXED** In Miller columns, the Right arrow now works in a column that you entered before its files showed: it selects the first item and opens it if it is a folder. Before, Right did nothing there.
- **FIXED** In Miller columns, files in the second column and later now show their tooltip when you rest the pointer on them. Before, only files in the first column showed it.

## 1.1.39
- **ADDED** With "Zoom smoothly", pinching further in when the view is already at its smallest size now gives the same small bounce as pinching past Content. Pinching further out at the largest list size gives the same bounce outward. A pinch that only reaches a limit stops there, as at Content.
- **ADDED** Ctrl+wheel past Content, the smallest size or the largest list size now gives the same bounce, which plays by itself. The wheel step that reaches the limit stops there.

- **IMPROVED** The "Enable logging" option is now "Log verbosity": 0 is off and 1 logs everything, as before. With 0, the mod now writes no log lines at all. Set it again if you used logging.
- **IMPROVED** F5 and Ctrl+R now also draw every column again, as switching back to the window does. A refresh now repairs a view that only Alt+Tab repaired before.
- **IMPROVED** Selecting many items is faster: the extra check for names that differ only in upper and lower case now runs only in folders that have such names.
- **IMPROVED** With expanded folders, renaming files inside folders that are not expanded no longer makes the mod check the disk on its main thread. This helps on slow network folders.
- **IMPROVED** Opening a large folder as a Miller column is smoother: the mod no longer copies all of its items on the main thread. For a folder with about 39,000 items, this removes a pause of about 17 ms, and about 7 ms more when a newer listing replaces an older one.

- **FIXED** In Miller columns, Delete could remove an item selected earlier in a later column instead of the new item you just made in an earlier column. The column of a new item now becomes the column you work in. Delete, Copy and Cut now act on the same items the status bar shows.
- **FIXED** In Miller columns, the column of a folder you deleted (also to the Recycle Bin, or outside Explorer) could stay open. It now closes with the columns after it. A folder that only became hidden keeps its column.
- **FIXED** With expanded folders in Details, a deleted expanded folder stayed remembered as expanded: a new folder made later with the same name could open expanded.
- **FIXED** In Miller columns, the status bar could keep showing the item count of the column you left.
- **FIXED** If Explorer and the mod ever hold different selections, Delete, Copy, Cut and the other item commands now do nothing and Windows plays its default beep. Before, a command could act on the wrong items.
- **FIXED** In Miller columns, "New" in the command bar and in the right-click menu followed the first column's folder: it could be greyed out (This PC) or show only "Folder" (Users). It now follows the column you work in.
- **FIXED** In Miller columns, an item made with "New" from the menu of a column after the first was made in the first column's folder. It is now made in the column you right-clicked.
- **FIXED** In Miller columns, after you closed a column's menu with Escape, a dialog or menu opened next (such as Folder Options or the "..." menu) could still act on that column's folder.
- **FIXED** In Miller columns, "Show more options" in the menu of a column after the first showed the menu of the first column's folder (for example This PC). It now shows the menu of the column you right-clicked.
- **FIXED** In Miller columns, "Show more options" on a file or folder in a column after the first opened nothing. It now opens the classic menu of that item.
- **FIXED** "Show more options" on a folder (in Miller columns and expanded folders too) showed a mixed-up menu: the items of "New" appeared in the main menu, and they did nothing. "New" now stays in its own submenu.
- **FIXED** In Miller columns, the rename box of a new item could close at once when the first column was This PC, a drive or Users.
- **FIXED** In Miller columns, using a later column's right-click menu could make This PC lose its "Devices and drives" group until the menu closed.
- **FIXED** Ctrl+Shift+C (Copy as path) worked only sometimes in the mod's view. It now copies the paths of the items you selected.
- **FIXED** In case-sensitive folders with an expanded folder, renaming "report" could briefly rename its case sibling "REPORT" too, when Windows reported the rename.
- **FIXED** In Miller columns, a slow second click to rename an item could do nothing when you had just made one in another column.
- **FIXED** After turning on "Always show icons, never thumbnails", programs, shortcuts and icon files could keep showing their thumbnail, and turning it off could keep their icon.
- **FIXED** Folder previews could keep showing old contents after many folders changed at once, in views that also show folder sizes (for example Tiles).
- **FIXED** While a file kept changing (for example during a download), icon, preview and file type changes in the same window could wait until the changes stopped. They now show within a moment.
- **FIXED** With "Change the view" for Ctrl+wheel and pinch-to-zoom, fast wheel turns or pinches could skip a view step (for example Details went to Tiles twice instead of to Content). A step while a folder is still opening is now ignored instead of being applied to the wrong view.
- **FIXED** When two tabs changed Sort by or Group by of the same folder at about the same time, the folder could open later with a mix of both choices or with the older one. The last choice is now kept.
- **FIXED** In case-sensitive folders, selecting both "report" and "REPORT" kept only one of them selected in Explorer, so commands acted on one item only.
- **FIXED** In case-sensitive folders, deleting a selected item in a later Miller column could move the selection to its case sibling (for example from "report" to "REPORT").
- **FIXED** In case-sensitive folders, when a folder could not list its items, a command could act on the case sibling of the item you chose. It now fails instead.
- **FIXED** If the mod could not start its background work when you expanded a folder, the folder kept waiting forever. The folder now stays closed and you can click it again; the mod stays on.
- **FIXED** A very large theme margin value could become 0 instead of the largest allowed margin.

## 1.1.38
- **ADDED** Themes can now have a `<variables>` tag to change some internal values without a new option: a separate left and right margin (`view-edge-margin-start`, `view-edge-margin-end`) and the speed of all animations (`global-animation-duration-scale`: 10 is ten times slower, 0 turns animations off). Variables always override the matching option. See the theming guide.

## 1.1.37
- **ADDED** New option "Ctrl+wheel and pinch-to-zoom behavior". "Zoom smoothly" keeps the current behavior. "Change the view (Explorer's default behavior)" makes each Ctrl+wheel step, or a pinch, go to the next view: Content, Tiles, Details, List, then the icon views, which still zoom smoothly. A pinch needs a little more finger movement than in Explorer. Pinching further at Content gives a small bounce to show that it is the last view.

## 1.1.36
- **ADDED** Folders show a preview of their contents (for example their photos), as in Explorer, in views that show thumbnails. Folders with a custom icon or with nothing to preview keep their own icon. The preview updates when the folder's contents change.
- **ADDED** The Explorer option "Always show icons, never thumbnails" now works: files and folders show icons in every view and when dragged.

- **FIXED** Some file icons could stay blank when the large system icon was empty: the mod now uses the icon that Windows gave first.
- **FIXED** A thumbnail or icon with no visible pixels was accepted, so the file stayed blank. The file icon now shows instead.
- **FIXED** With "Show thumbnails in list views" on, a changed file (for example a sync status change) could keep its old small thumbnail.

## 1.1.35
- **FIXED** In Miller columns other than the first, a slow second click on a selected name did not start a rename, as it does in Explorer and in the first column.
- **FIXED** In folders where upper- and lower-case names are different items (case-sensitive folders), two folders such as "Report" and "report" could be mixed up: opening, closing or expanding one could act on the other, a column could reuse the other folder's list, and renaming one could also rename rows of the other. Changing only the case of a name and then changing it back is now kept too. Expanding or collapsing one of them no longer moves the other from the wrong place. Going from one to the other now lists the new folder instead of keeping the old rows, and cached rows, details and expanded folders of one are no longer shown for the other. Opening "report" no longer opens "REPORT", and selecting it no longer moves the selection to "REPORT". Explorer's own commands (Enter, the item menu) now act on the item you selected, not on the other one.  Renaming an expanded folder twice in a row (for example only changing its case and back) no longer renames the other folder too, no longer leaves a folder that never finishes loading, and no longer crashes.

## 1.1.34
- **IMPROVED** Choosing Sort by or Group by in a column's menu closes the menu right away: the choice is saved to the folder in the background, in the order you made it, instead of while the menu waits. Slow or network folders no longer hold the menu open.

- **FIXED** A sort chosen in a column was saved in a form Explorer could not read, and a folder grouped from a column opened flat as a column later (Explorer itself showed the grouping). Columns now open with the folder's saved grouping even when its saved sort is unreadable.
- **FIXED** In a window opened on This PC or on a folder sorted by name, a column sorted or grouped by Type, Size or Date could stay empty.
- **FIXED** After a column re-sorted or regrouped, the hover highlight in that column stopped animating, and the window kept redrawing while idle.

## 1.1.33
- **IMPROVED** Icons in the columns you can see load first: columns scrolled out of view no longer request icons until they scroll or slide back into view.

## 1.1.32
- **IMPROVED** Drawing many columns does less work per frame: the column layout, theme and view settings are sent once per frame instead of once for every column.

- **FIXED** Returning to an Explorer window (for example with Alt+Tab) replayed the grouping animation in grouped columns.

## 1.1.31
- **IMPROVED** Columns of large folders fill in with less delay to typing and clicking: the column's rows and lookup index are prepared in the background, and re-sorting a column no longer copies its rows on Explorer's window thread.

- **FIXED** Deleting a file in a column could play the removal animation twice.
- **FIXED** Renaming a file in a column could briefly show that column's files in the first column.
- **FIXED** With columns started from This PC (or Home, Libraries, Network), a column's empty-space menu was missing View, Sort by, Group by, Refresh, Paste and Undo.

## 1.1.30
- **IMPROVED** Clicking a folder in a column no longer checks every item in that column first.
- **IMPROVED** Icons needed on screen in one column are no longer queued behind the same icons requested ahead of time by another column.

- **FIXED** Icons and details could stop loading while smooth-scrolling in Details and icon views.
- **FIXED** Closing a column while a menu or drag was open could crash Explorer, and the column's slide-out could flicker.
- **FIXED** After renaming a folder that is open as a column, Paste, drops and its menu could still act on the old name, and selections inside it were lost.
- **FIXED** In a column with a saved grouping, the grouping or the sort shown in its menu could be wrong until it was listed again.
- **FIXED** Changing where folders are placed now reorders columns that are already open.
- **FIXED** Files created or removed while a library location or zip folder was being listed could be missed.
- **FIXED** A column whose exit animation was still running could slide out over the next folder after navigating.
- **FIXED** In folders where `Report` and `report` are different folders, choosing one could open or select the other.
- **FIXED** Sorting a mix of regular files and items from virtual locations by a second column could give an inconsistent order.
- **FIXED** A failed save of a column's sort or grouping could leave that folder grouped by a mix of two choices.
- **FIXED** A column's right-click menu that Explorer didn't show could change the next unrelated menu.
- **FIXED** A background tab could keep redrawing while idle after viewing many columns of thumbnails.
- **FIXED** Hardened the column sort menu against Windows versions that ask for a different interface.

## 1.1.29
- **ADDED** Column view in List view (new option, on by default): folders show as columns side by side. Selecting a folder slides its contents in as the next column, and the open folders stay highlighted. Each column scrolls on its own and lists its folder in the order Explorer saved for it.
- **ADDED** With both expandable folders and column view on, switching between Details and List keeps the same folders open: expanded folders become columns, and columns become expanded folders.
- **ADDED** Each column groups its items the way Explorer saved for that folder, with its own collapsible groups.
- **ADDED** In a column, Ctrl+A selects that column's items, Ctrl+V pastes into that column's folder, and right-clicking empty space opens that folder's own menu (New, Paste and the rest).
- **ADDED** When the columns don't fit, a scroll bar along the bottom moves them sideways, and dragging files near the left or right edge scrolls them too. Columns that close slide out.
- **ADDED** Right-click empty space in any column after the first to sort or group that column. The choice is saved for that folder, so Explorer opens it the same way later.
- **ADDED** Drag files from one column and drop them on another column's empty space or on a folder in it.
- **ADDED** Themes can style the thin line between columns with the new `DrawMillerColumnDivider` element. See THEMING.md.
- **ADDED** In column view, when the view gets narrower (for example when you open the Preview or Details pane), the columns scroll so the one with your selection sits right next to it.

- **IMPROVED** Expandable folders are now on by default. You can still turn them off under Columns and sorting.
- **IMPROVED** Scrolling sideways with a touchpad or touch no longer turns into a Back/Forward swipe when it reaches the end. A swipe now has to start as a swipe.
- **IMPROVED** Renaming many selected items at once no longer stalls Explorer after the rename finishes.
- **IMPROVED** A newly created item that never appears in its folder no longer makes Explorer list that folder again every second.
- **IMPROVED** Tabs release decoded icons over their memory budget without waiting for the next mouse move or key press.
- **IMPROVED** In column view, the Right arrow key now moves into the next open column even when a file is selected.
- **IMPROVED** Folder arrows now use the same text color as their item, so they follow selection, hover and your theme.
- **IMPROVED** Zooming with Ctrl+wheel or a pinch keeps its quick, responsive timing instead of the longer transition animation.
- **IMPROVED** Expandable folders now work in This PC in Details view: drives and folders there open in place like anywhere else.
- **IMPROVED** Switching between Details and column view now animates: expanded items fold into their columns (and back), and the folder arrows slide out to the nearest edge.
- **IMPROVED** Switching views keeps your place. Leaving column view scrolls Details to the item you selected in a column. Entering column view moves the selection to its column and scrolls the columns to show it.
- **IMPROVED** A column only makes room for its scroll bar while it can scroll, and the space eases in and out. While you resize the window, this waits until you let go.
- **IMPROVED** Each column's scroll bar reacts to the pointer on its own.
- **IMPROVED** When the file list loses focus, the selection stays visible in your accent color, as faint as Explorer draws its own unfocused selection. This applies to every view.
- **IMPROVED** Animations use a smoother, more natural motion curve. Scrolling and hover keep their own quicker timing, so dragging the scroll bar and moving the pointer stay responsive.
- **IMPROVED** In column view, a new column slides in right behind the column making room for it, instead of the two overlapping.

- **FIXED** Group headings in This PC ("Devices and drives", "Network locations") and the "Unspecified" group now show in your Windows language.
- **FIXED** Renaming a file and pressing Enter right away could open it under its old name ("file not found").
- **FIXED** Deleting or moving a file inside a column or expanded folder opened from This PC, a library or another special location left it on screen.
- **FIXED** Creating a new item in the open folder while a same-named file was selected inside an expanded folder renamed that file instead of the new item.
- **FIXED** An expanded folder sorted by type, size or another property could occasionally stay in name order.
- **FIXED** With "Folder order when sorting" set to Explorer's default, folders now go where Explorer puts them. Sorting from Explorer's Sort by menu keeps folders first, even in descending order.
- **FIXED** Sorting or grouping a column other than the first now animates, as it does in the first column.
- **FIXED** Swiping two fingers on a touch screen to scroll the columns sideways no longer jumps back to the start or shows the Back/Forward swipe.
- **FIXED** Dropping files into a zip file (or another special folder) shown in the list could open the "Copy here / Move here" menu as if you had dragged with the right mouse button.
- **FIXED** Turning hidden items or file name extensions on or off now updates expanded folders too, not only the open folder.
- **FIXED** An expanded zip file kept showing its old contents (or none) after being renamed.
- **FIXED** Commands such as Delete from the command bar could act on fewer items than were selected when part of the selection was inside expanded folders. They now do nothing until every selected item is ready.
- **FIXED** A sync or shortcut badge could disappear when Windows briefly failed to report it.
- **FIXED** Ctrl+A during a tab switch could select items in the wrong tab.
- **FIXED** Choosing a column from the header menu could undo a column change made while the menu was open.
- **FIXED** Typing a character with AltGr (such as @ on some keyboards) now jumps to matching items like other letters.
- **FIXED** Two items whose names differ only in letter case could be confused, selecting or opening the wrong one.
- **FIXED** Sorting a folder that mixes ordinary files with Shell-only items could order the list inconsistently.
- **FIXED** Folder sizes from a folder you just left could replace the sizes of the folder you opened.
- **FIXED** The "(None)" group, the "More..." column menu entry and the size group names now follow your Windows language.
- **FIXED** Folders expanded inside a library (inline or as columns) sometimes missed renames, new files and deletions made in them.
- **FIXED** Miller columns opened in This PC stayed on screen after moving to a List-view folder from the navigation pane.
- **FIXED** A background tab could keep extra graphics memory after its window had been made larger and then smaller again.

## 1.1.28
- **IMPROVED** When a new window or tab opens a folder, the columns now glide to their fitted widths instead of jumping.

- **FIXED** Explorer could freeze and restart when opening a window together with other mods that add content to the Home page (for example "Devices and drives in Explorer Home").
- **FIXED** Opening a folder from Home, or in a new window or tab, no longer flashes Explorer's own file list or a black area before the view appears.

## 1.1.27
- **IMPROVED** Opening a folder by clicking it, or with Enter, shows its contents right away instead of waiting for Explorer to switch folders (about a fifth of a second). It already worked this way when going back.
- **IMPROVED** A folder opened for the first time appears in the order Explorer will use for it (its saved sort and grouping, or the default for its folder type), so items don't rearrange once Explorer catches up.

## 1.1.26
- **ADDED** Anything that opens as a folder can now also be expanded in place: archives such as .zip files, the Recycle Bin, libraries, This PC, Control Panel and other special folders. Their items show, sort and open as they do when you open the folder itself, and the list updates when their contents change.
- **ADDED** Themes can style the lines that connect an expanded folder to its items: width, color, opacity and solid, dashed or dotted lines, separately for resting lines, the line under the pointer and the line of the folder holding the current item. See THEMING.md.

- **FIXED** When the same folder shows in two places (for example a drive in the folder and again inside This PC, or a folder inside a library), expanding one no longer turns the other's arrow, leaves a spinner that never finishes, or moves the view or the selection to the other one.
- **FIXED** Items no longer slide in from the wrong place or jump when a folder they belong to is also shown somewhere else in the list.
- **FIXED** Editing a zip file (adding or deleting items) keeps the view on the folder you were working in, instead of jumping elsewhere in the list.
- **FIXED** A file saved by replacing it (as archivers and many editors do) stays expanded and shows its new contents, instead of collapsing as if it had been deleted.
- **FIXED** Grouping by date now has Explorer's "Last month" group; items from the previous month were shown under "Earlier this year".
- **FIXED** Explorer could crash when an expanded archive or special folder changed on disk while its contents were being refreshed.
- **FIXED** Hovering the lines inside expanded archives and special folders now highlights them and shows their tooltip, as for normal folders.

## 1.1.25
- **IMPROVED** Clicking a folder's arrow (or a branch line) now makes that folder the current item, as in Dolphin, without changing what is selected. The next arrow key, Shift+click and sorting all start from there. The current item also stays put through sorting and refreshes when it isn't selected (for example after Ctrl+arrow keys).

- **IMPROVED** Sorting a list with large expanded folders is about twice as fast: their items are re-ordered in place instead of being read from disk again.

- **FIXED** Group headings now follow the same spacing as the items under them in every view: their arrow lines up with the folders' arrows and moves with zoom, checkboxes and the Name column.
- **FIXED** In grouped folders, expanding or collapsing a folder moves the group headings below it with the items: a heading pushed out of view slides away downwards and one coming into view slides in from where it was, instead of shrinking and fading in place.
- **FIXED** Sorting by clicking a column header now also re-orders the items inside expanded folders instantly; sorting from the context menu or toolbar still animates.
- **FIXED** Row stripes move with their rows when items are added, removed, expanded or collapsed, instead of stretching open and closed like an accordion.
- **FIXED** Sorting after expanding folders shows the folder you were working in, instead of jumping back to an item you had selected earlier.
- **FIXED** Items selected inside a folder are selected again when you collapse and re-expand it, as long as you haven't selected something else in between.

- **REMOVED** The minified copy of the mod is no longer produced.

## 1.1.24
- **IMPROVED** A folder's icon now expands and collapses it too, with the mouse and pen as well as touch, so the small arrow is no longer the only target. With item checkboxes on, the checkbox still selects.

- **FIXED** Expanded folders no longer take minutes to show their items when the list is sorted by type, size or another property; their items appear right away and settle into the sorted order moments later.
- **FIXED** One slow expanded folder no longer holds up the others: the folder you opened last loads first, and closing a folder or moving away stops its work. Before, spinners could keep spinning for the rest of the session.
- **FIXED** Sorting a list with expanded folders brings you back to the selected item once the folders are re-sorted, also when it is inside an expanded folder. With nothing selected, it shows the folder you expanded last, and the first arrow key starts there.
- **FIXED** Items inside expanded folders show their latest size and dates when the folder is refreshed, instead of keeping the values from when it was first opened.

## 1.1.23
- **ADDED** Right-clicking a folder now offers New, which creates the new folder or file inside that folder, also for folders inside expanded folders. The new item opens for renaming in place; a closed folder opens to show it.
- **ADDED** Folders inside expanded folders can be renamed while they are open, and keep their contents shown under the new name.

- **IMPROVED** With auto-fit on, the Name column makes room for the deepest expanded folder level, and dates and sizes are no longer shortened: the horizontal scrollbar appears instead. Once the scrollbar is shown, columns widen to show names, and notices such as "This folder is empty", in full.
- **IMPROVED** A folder that is still loading shows its spinner as soon as its arrow finishes turning, instead of after a second, and its contents appear the moment they're ready instead of waiting for the spinner.
- **IMPROVED** Items inside expanded folders no longer all slide around when a folder's contents change: only the items that really appeared or left animate.
- **IMPROVED** When an expanded folder above the visible part of the list gains or loses items, what you're looking at stays in place, and a Shift selection keeps its starting item.

- **FIXED** Refreshing (F5, Ctrl+R or Explorer's Refresh) also updates expanded folders. Changed items slide in or out; if nothing changed, nothing moves.
- **FIXED** Deeply nested items no longer draw their icon and arrow over the Date modified column; they stay inside the Name column.
- **FIXED** A new item opens for renaming from every New route: the command bar, Ctrl+Shift+N, the background menu (Windows 11 and classic, by mouse or keyboard), a folder's own menu, and Send to > Compressed (zipped) folder, also inside expanded folders.
- **FIXED** Ctrl+A with expanded folders now counts their items in the status bar, the same as drag-selecting everything.
- **FIXED** In grouped folders, expanding a folder moves the group headings smoothly instead of making them blink, and its items unfold from under it instead of sliding in from the bottom.
- **FIXED** A folder renamed in another window or program while expanded stays expanded, without its contents animating out and back in.
- **FIXED** After making the text smaller in the mod's settings, columns that had grown for larger text shrink back.
- **FIXED** A folder opening for the first time no longer briefly switches to Explorer's own list before its first frame is drawn, which could also close a rename that had just started.
- **FIXED** Translucent arrows (for example on hidden items) no longer show a brighter spot at their tip.

## 1.1.22
- **FIXED** Renaming items from several expanded folders at once no longer loses part of the selection when Windows reports the changes late.

## 1.1.21
- **ADDED** Items inside expanded folders can be renamed (F2 or a slow click), and middle-clicking a folder inside an expanded folder opens it in a new tab.
- **ADDED** Alt+Enter shows the properties of a selection that includes items from expanded folders.
- **ADDED** On a touchscreen, tapping a folder's icon opens or closes it, as the arrow is a small target for a finger.
- **ADDED** Several selected items from different expanded folders can be renamed together, each in its own folder, as in Explorer's search results.

- **IMPROVED** Right-clicking items inside expanded folders opens Windows 11's own context menu, the same one as for any other file, also when the selection spans several folders. The classic menu remains only on Windows builds where this isn't available.

- **FIXED** When the selection includes items from expanded folders, Explorer's toolbar (Cut, Copy, Delete, Rename, Properties, Share and others) acts on the whole selection, also when it starts inside an expanded folder, and the status bar shows its real count and size.
- **FIXED** Properties of a selection that includes items from expanded folders opens the same property sheet Explorer shows for those items.
- **FIXED** Error messages when a rename fails now use Windows' own text in your language.
- **FIXED** Context menu commands such as Send to, Compress and app extensions act on the whole selection when it mixes items of the open folder and of expanded folders, not only on the open folder's part.
- **FIXED** Deleting items inside an expanded folder removes their rows right away instead of about a second later.
- **FIXED** Expanded folders now update when Windows reports that a folder was refreshed, for example after a large copy or move into it, instead of waiting for the next single-file change.

## 1.1.20
- **FIXED** Switching from a grid to Details no longer makes folder arrows jump at the end of the animation, and expanded folders always reopen.

## 1.1.19
- **ADDED** Expandable folders in Details view (off by default, under Columns and sorting). Click the arrow before a folder, or press Right and Left, to show or hide its contents below it. The arrow turns and the contents slide in and out like other list changes; a folder that takes more than a second to open shows a spinner instead of the arrow. Branch lines show how deep each item sits; pointing at a line highlights it, and clicking it closes that folder. Items inside expanded folders work like the rest of the list: click, Ctrl and Shift selection, drag selection, Select All, arrow keys, Enter, Delete, Copy and Cut, dragging them elsewhere, and their right-click menu. Renaming them comes in a later update.
- **ADDED** Expanded folders show "This folder is empty", or Windows' own error text such as "Access is denied", after their name when there is nothing to list.
- **ADDED** Pointing at a branch line shows which folder it belongs to, relative to the open folder.
- **ADDED** Going Back, Forward or Up reopens the folders you had expanded and selects the folder you came from.
- **ADDED** Switching to the native view with items selected inside one expanded folder opens that folder and selects them there.

- **IMPROVED** Group heading and folder arrows are as tall as the text beside them and grow with zoom. The space before a row's checkbox, arrow or icon stays the same at any zoom.
- **IMPROVED** With "Ellipsis in the middle of filenames" set to Always on, details columns are shortened in the middle too.

## 1.1.18
- **IMPROVED** Uses less graphics memory with many tabs open, especially on high-resolution screens, without bringing back flicker when panes open or close.

## 1.1.17
- **FIXED** The rename field closes right away when the item being renamed is deleted, recycled or renamed elsewhere (for example with the toolbar Delete button), and the item disappears without waiting for the edit to end.
- **FIXED** The view no longer flickers when you open or close the preview pane, drag its divider, or resize the window, in both list and grid views.
- **FIXED** With the preview pane open, moving between folders no longer pushes the navigation pane aside for a moment.

## 1.1.16
- **IMPROVED** Pinch zoom skips capturing a new animation when the grid keeps its columns. Painting multiple selected items reuses the tab's memory.

- **FIXED** Short, centered grid filenames follow the selection or hover color as the highlight reaches the text.
- **FIXED** Hovering a selected item uses the combined highlight opacity when choosing its text color, including with an empty theme.
- **FIXED** Both scrollbars respond to the thumb shown during a view change.
- **FIXED** Explorer can retry first-paint attachment when a folder becomes ready after the initial check.
- **FIXED** Themed text and marks keep their matching colors while a new palette loads. Tabs share the last accent successfully read from Windows.
- **FIXED** Relative date groups refresh across midnight and system calendar changes. Missing relative labels use the Windows date format.

## 1.1.15
- **ADDED** Selected and hovered file labels automatically choose a contrasting, softly blended text color. Theme XML can override it for each highlight state and for light or dark mode.
- **ADDED** Section headers automatically adjust their text and chevron colors to the highlight. Column headers can opt in with `text-color="auto"`.

## 1.1.14
- **FIXED** Keep the same item anchored during touch pinch zoom, use consistent cached artwork, and keep grid transitions onscreen deep inside large folders.
- **FIXED** Check the first native paint when leaving Home so supported views can attach before the native list appears.

## 1.1.13
- **IMPROVED** Vertical and horizontal scrollbars animate with Explorer view changes.

- **FIXED** Group headings resize smoothly when switching between list and grid views.

## 1.1.12
- **ADDED** Theme XML can set Explorer group heading height, font size, and text color. Height and font size can follow the list as you zoom.

## 1.1.11
- **ADDED** Theme XML can set Details header height, text size and color, and style vertical dividers and the bottom rule independently. Headers and their text can follow the list as you zoom.

- **IMPROVED** Details column headers keep their text size and trim vertical padding as Compact view animates.

## 1.1.9
- **ADDED** Date grouping now shows relative time just like native explorer behavior.

## 1.1.8
- **IMPROVED** The default scrollbar thumbs have distinct idle, hover, and pressed shades in light and dark mode. Pressing or dragging a thumb shows the native Explorer gray.

## 1.1.7
- **IMPROVED** Selection checkboxes match the size and placement of native Explorer checkboxes. They sit beside filenames in Details and Small icons and in the upper corner in larger icon views.

## 1.1.6
- **ADDED** Theme XML can set thumbnail corner radius in pixels or as a percentage of item height. It also controls shadow opacity and the border's width, color, and pattern.
- **ADDED** Percentage corner radii for scrollbars, storage bars, the drag-selection rectangle, file hover tooltips, selection checkboxes, and group selection badges.

## 1.1.5
- **FIXED** Hovering over items in single-click mode no longer changes the selection.

## 1.1.4
- **FIXED** The selection color follows the real Windows accent color, including an Automatic accent picked from the wallpaper. It no longer turns nearly black or uses an outdated title-bar color.

## 1.1.3
- **FIXED** Details, List and Small Icons now show each icon's own pixel-perfect small artwork instead of a shrunken large icon, at every display scaling. The current icon stays on screen until the sharper one is ready.

## 1.1.2
- **IMPROVED** Icon captions follow the Windows text size during zoom. Crossing an icon-size preset updates Explorer’s folder view.

## 1.1.1
- **ADDED** Theme XML setting with shared properties and optional light and dark overrides for each element. Works on a single line; see THEMING.md for instructions.
- **ADDED** Selection and hover backgrounds support solid colors, linear gradients with multiple color stops, and DPI-scaled borders aligned to whole pixels.
- **ADDED** File hover tooltips support themed backgrounds, borders, rounded corners and cached CSS-style shadows. Muted metadata text follows the custom background.
- **ADDED** Both scrollbars share themeable thumbs and tracks, with backgrounds, borders, rounded corners and hover and pressed styles.
- **ADDED** Drag-selection rectangles support themed backgrounds, borders and rounded corners, with light and dark overrides.
- **ADDED** Group selection badges support themed backgrounds, borders and rounded corners, with matching checkmark and count colors calculated from the background.
- **ADDED** Swipe navigation indicators support themed backgrounds and borders, with automatic chevron contrast and their existing animated shape.
- **ADDED** Selection checkboxes support themed backgrounds, borders and rounded corners for unchecked, checked, hovered and pressed states. Checkmarks adapt to the background.
- **ADDED** Theme borders support solid, dashed and dotted patterns, or no border.
- **ADDED** Storage bars support themed fills and tracks, usage-based colors and gradients, and full-track gradients revealed by used space.
- **ADDED** Storage fill and track heights can be themed independently within the item's text-size limit and available space. Both stay vertically centered, and zero hides just that part.
- **ADDED** Dragging files near any edge of the view scrolls toward offscreen destinations, with speed controlled by the pointer's distance into the edge.
- **ADDED** Internal animation duration scale for debugging, set to 1.0 by default.
- **ADDED** Double-click `test-mod.bat` to test a chosen mod source quietly, run tests individually and collect failure logs without publishing a release.
- **ADDED** Support for Explorer's file extension visibility settings, including live updates.
- **ADDED** Batch renaming of multiple selected files and folders, with native numbering and undo support.
- **ADDED** Click-to-rename behavior, matching native Explorer.
- **ADDED** Automatic renaming when creating new files or folders.
- **ADDED** Tiles view in every folder, showing each item's name, type and size.
- **ADDED** Content view, showing each item's name, type, date modified and size. Switching to or from List and Details animates.
- **ADDED** Support for Explorer's Compact view. List and Details rows shrink with an animation, like Ctrl+wheel zoom, and keep their text size.
- **ADDED** Libraries, search results, Applications and Printers now open in the GPU view.
- **ADDED** Search results highlight the parts of names that match your search, like native Explorer.

- **IMPROVED** Drag files directly from their icon or filename without selecting first. Unselected list targets use the full row height; their blank row and grid padding remain available for rectangle selection. Selected items drag from the whole row or cell.
- **IMPROVED** Themed selection and hover gradients use cached dithering for smoother color transitions without an extra drawing pass.
- **IMPROVED** File tooltip text uses system ClearType on opaque backgrounds and grayscale smoothing on translucent backgrounds, respecting the selected text antialiasing mode.
- **IMPROVED** Details column dividers use a subtler transparent theme color to match the native pane divider more closely.
- **IMPROVED** Theme loading keeps readable properties when part of the XML is malformed and merges repeated definitions using the last complete value.
- **IMPROVED** Focus and animation checks use the actual input state and a held animation clock.
- **IMPROVED** Zebra stripes animate between snapshots of the visible bands, respecting group boundaries and empty-row stripes.
- **IMPROVED** Thumbnail overlays now match Explorer's sizes: shortcut arrows and app badges no longer cover large thumbnails. Video frames get film strips in Explorer's proportions, drawn over the image edges with see-through holes.
- **IMPROVED** Item tooltips now look like the modern tooltips in Explorer's Gallery: subtly rounded, no border and a soft centered shadow. Their text follows the view's text size, between the native tooltip size and twice it.
- **IMPROVED** Default text size now matches the Windows 11 right-click menu. The defaults follow that menu's sizes rather than usability testing.
- **IMPROVED** Rename field appearance to match the list's font, scaling, and text rendering.
- **IMPROVED** Build validation reliability with additional retries and diagnostics.
- **IMPROVED** View switch button and tooltip now use Explorer's own status bar button and tooltip styles.
- **IMPROVED** Thumbnails in the drag pile have rounded corners, sized for the pile like grid thumbnails are for the grid.
- **IMPROVED** When logging is enabled, the log records sort, navigation and GPU device details that help diagnose a stuck or blank view.
- **IMPROVED** Sorting by Size orders folders by their size when another mod provides folder sizes.
- **IMPROVED** Folder sizes update when files are added, removed or changed inside them.
- **IMPROVED** Refining a search updates the results in place, animating added and removed items instead of reloading.
- **IMPROVED** This PC in Large icons is now a plain icon grid; its Tiles view keeps the drive usage bars.
- **IMPROVED** File hover tooltips now match Explorer's own tooltips: native colors, font and size, sharper text, and even spacing.
- **IMPROVED** In Tiles view, icons span all three text lines and the lines are evenly spaced.
- **IMPROVED** Cloud sync icon updates (such as OneDrive) no longer reload every file's details, only the status icons that show them.
- **IMPROVED** Activity inside subfolders (builds, installs, downloads) refreshes folder sizes only when sizes are shown or used for sorting.
- **IMPROVED** Leaving a folder stops pending folder-size calculations sooner.
- **IMPROVED** Drawing unthemed checkboxes, group badges and swipe indicators no longer rebuilds theme resources for every item.
- **IMPROVED** Alternating row stripes, search-result highlights and Content view lines no longer allocate memory for every item on every frame while scrolling.
- **IMPROVED** Regression tests run as many tests at once as the computer's processor cores allow, instead of a fixed number.

- **FIXED** Item names show the single-click underline when pressed with touch.
- **FIXED** Sorting by Name in This PC orders drives by drive letter.
- **FIXED** Newly visible file icons stay ahead of offscreen requests after scrolling, including when a busy provider briefly defers queue updates.
- **FIXED** Three-digit theme colors such as `#39f` now expand to the correct color.
- **FIXED** Selection highlights morph from their displayed shape when switching views, including filename-only grid selections and full-row list selections.
- **FIXED** The first item and group heading stay visible when a grouped folder opens in a new Explorer window.
- **FIXED** Cold folder previews begin loading names when the destination is known.
- **FIXED** Filenames move from their displayed text anchors during view changes instead of sliding in from the center of the list. Interrupted transitions retain the current alignment.
- **FIXED** Recycle Bin items show their filenames instead of repeating the original full path, while retaining their Shell identities.
- **FIXED** Gallery keeps its native image view instead of receiving the GPU overlay.
- **FIXED** File hover tooltip shadows now fall below the tooltip with a tighter blur instead of forming a glow around it.
- **FIXED** File hover tooltips now use the list's actual font and weight, including custom fonts, while keeping the existing minimum and maximum text sizes.
- **FIXED** Arrow keys now start from the hovered item in every view when there is no selection or saved keyboard position. Left and Right move between items across groups, and collapse or expand a group only when its heading has keyboard focus. Space toggles the focused heading.
- **FIXED** Rapid repeated clicks on a column header now apply every sort toggle, including Windows' double-click sequence.
- **FIXED** Date sorting stays consistent when Shell column reads fall back to item properties. Changes to cached item dates and sizes are checked using refreshed Shell identities.
- **FIXED** Icons leaving Tiles for Content or Details could animate from the wrong position. View changes and interrupted layout animations now retain the outgoing icon and filename positions.
- **FIXED** OneDrive folder Status columns showed hexadecimal data instead of sync icons. Status icons now follow Windows' property definitions and provider custom states, with text kept when icons cannot be loaded (PR by @dariy-vel).
- **FIXED** Switching from Details to an icon grid could send icons sideways before settling. Icon and filename motion now uses destination cell bounds, and folder updates retain an interrupted view transition's geometry.
- **FIXED** View changes, selection and folder events could stop being observed after navigation. Event subscriptions now follow the current native view and folder generation, including when returning to This PC.
- **FIXED** Collapsing a sticky group now scrolls to that group's own heading, keeping the collapsed group visible instead of skipping ahead.
- **FIXED** Touchscreen pinch zoom in Content and Tiles could resize icons in visible steps. Taking over a wheel or trackpad zoom with touch now uses the current zoom scale instead of estimating it from the row or icon size.
- **FIXED** Deleting a striped row in a grouped list could animate a stripe beneath an unrelated collapsed group.
- **FIXED** A hidden native list could keep an old window size after resizing, leaving a strip where right-click menus did not open and restoring a cropped native view. Native child layout updates are also retained during parent resize and visibility changes.
- **FIXED** Rename field flickering, incorrect caret positioning, and visual artifacts.
- **FIXED** Selection and interaction issues when finishing a rename.
- **FIXED** View switch tooltip flickering and moving while shown.
- **FIXED** The drag item count now sits at the pile's top corner, not over a small first item.
- **FIXED** The drag operation symbol (🚫, 📋, 🔗) is always smoothly antialiased, whatever the text antialiasing option.
- **FIXED** Spacing that did not scale with display scaling: row and item insets, the gap after names, group headings, highlight corners, and the minimum text and icon sizes.
- **FIXED** Opening a drive from This PC could leave the view stuck on This PC or blank, when Explorer had saved that drive without a sort column.
- **FIXED** Double-clicking while a folder was still loading could jump back to the parent folder.
- **FIXED** The view could stay blank after being hidden and shown again while a folder was loading.
- **FIXED** File sizes showed as 0 bytes on USB and other removable drives. Sizes that cannot be read now show "--".
- **FIXED** Library folders that would not open on double-click, sizes shown as raw byte counts, and sorting that redrew the whole list.
- **FIXED** Apps with small icons appeared boxed and tiny in grid views; their icons now fill the icon space.
- **FIXED** The view switch button's tooltip could appear clipped the first time it showed after Explorer started.
- **FIXED** Content view in several Explorer windows at once could crash Explorer. The "Date modified" and "Size" labels are now read once at startup.
- **FIXED** Folders such as Control Panel, Network and devices could open in the GPU view, and opening some folders could pause Explorer while it checked them. Only libraries, search results, Applications and Printers are added.
- **FIXED** Folder names, paths and extra Shell queries were written to the log even with logging turned off.
- **FIXED** Refining a search could carry an open rename, a pending click-to-rename or a drag over to different items in the new results.
- **FIXED** Typing a name with an input method editor (for example Chinese, Japanese or Korean) hid the composition while renaming.
- **FIXED** Automatic renaming of new items could misbehave when Explorer created them from another thread.
- **FIXED** Changing display scaling, theme or colors while renaming could briefly show old pixels where the rename field had been.
- **FIXED** Renaming several selected items could be abandoned when Explorer's editor appeared before receiving keyboard focus.
- **FIXED** With single-click and "underline when I point", a touched item now stays underlined after lifting the finger, like native Explorer.
- **FIXED** The message for a failed rename of several items could crash Explorer on a Windows version whose text differs from the expected one. Unexpected text is now skipped and only logged.
- **FIXED** Turning off or updating the mod while Explorer showed a New-item permission prompt, or while renaming, could crash Explorer.
- **FIXED** A failed multiple-item rename showed an English-only message that could freeze or break the view while open. It now uses Windows' own localized "Cannot rename" message, shown after the rename finishes.

- **REMOVED** The option to disable Explorer's saved folder sorting; the mod now always follows it.
- **REMOVED** The accent-colored background behind a dragged Details column header.

