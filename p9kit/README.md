# kit

A themed widget framework for Plan 9's `draw(3)`: design tokens, a
component set, vector icons, flexible layout and app templates, written
in C against `libdraw`. It builds today with plan9port; the one file
that differs on Plan 9 proper is isolated (see *Porting*).

![gallery](shots/gallery-dark.png)

## Quick start

    tools/kit make                       # build o/libkit.a and o/kitview
    tools/kit test                       # logic tests, template builds, picture tests
    tools/kit view examples/gallery.ui   # every element; edits to the file reload live
    tools/kit view examples/menus.ui     # menus, submenus, a context menu and dialogs
    tools/kit view examples/scroll.ui    # a scrolling settings page and tooltips
    tools/kit view examples/text.ui      # multi-line text, selection, wrapped labels
    tools/kit new list-detail myapp      # start an app from a template
    tools/kit run myapp/app.ui           # generate C, compile, start

`tools/kit` finds plan9port by itself: `$PLAN9`, `/usr/local/plan9`, or a
`plan9port` folder beside this one. With plan9port's `bin` on your path
you can also run `mk` and `mk test` directly.

`kit view` has a right-button menu: dark theme, light theme, theme from
the file, generate C, quit. Inside an element with `context=`, button 3
opens that menu instead, as it would in the finished program.

## How it is put together

Each layer only knows the ones above it in this list.

| Layer | Files | What it owns |
|---|---|---|
| Platform | `src/plat_*.c` | Opening and resizing the window, and the clipboard. Nothing else differs between systems. |
| Paint | `src/paint.c` | The effects `libdraw` lacks: smooth rounded shapes, outlines, soft shadows, icons. |
| Theme | `src/theme.c`, `themes/*.theme` | Design tokens: colours, fonts, radius, control height, spacing unit. |
| Tree | `src/kit.c` | Elements, the layout language, writing a layout back out. |
| Layout | `src/layout.c`, `src/w_box.c` | Natural sizes, then rows and columns hand out space. |
| Input | `src/event.c` | Hover, press, keyboard focus, Tab order. |
| Text | `src/edit.c`, `src/wrap.c` | Selection, clipboard and editing keys; breaking text into lines. |
| Widgets | `src/w_*.c` | One file per element (or pair of similar ones). |
| Tools | `tools/` | `kitview` (preview, generator, renderer), `kit` (front end), `mkdata`. |

`include/kit.h` is the whole public interface.

### How the effects are drawn

`draw(3)` has one primitive that makes all of this possible: draw a
colour *through a mask*. The paint layer computes small greyscale masks
whose edge pixels hold the fraction of the pixel covered, keeps them on
the display server, and reuses them:

- **Rounded shapes** (`kfill`): one disc mask per radius; four corner draws plus three rectangles. Pills and discs are the same call with a large radius.
- **Outlines** (`kstroke`): a ring mask per radius and width.
- **Shadows** (`kshadow`): one corner tile and a one-pixel edge profile per (radius, blur, strength); the server replicates the profile along each edge, so a shadow of any size costs nine draws.
- **Icons** (`kicon`): strokes on a 24-unit grid, turned into a mask at whatever pixel size is asked for.

Not there yet: gradients, blur behind a surface, animation.

## The layout language

One element per line. Children are indented one tab further than their
parent. Values with spaces are quoted with single quotes.

    window 480 300 title=App theme=dark

    col gap=0
    	row pad=10,16 bg=surface border=bottom
    		label text=App style=title
    		spacer
    		button id=ok text=OK variant=primary icon=check

Every element takes `id=`, `w=`, `h=`, `grow=`, `disabled=1`, `hidden=1`,
and `tip='text'` for a tooltip.
Space is in pixels; boxes default to a gap of two spacing units.

| Element | Settings |
|---|---|
| `row`, `col` | `pad=N` or `pad=V,H`, `gap=`, `align=start\|center\|end\|stretch`, `bg=<token>`, `border=top\|bottom\|left\|right\|all` |
| `stack` | shows only the child numbered `value=`; pair with `tabs for=` |
| `card` | a raised surface; `elevation=0..3` |
| `label` | `text=`, `style=title\|bold`, `tone=<token>`, `align=left\|center\|right`, `wrap=1` to break long text to fit (`\n` in `text=` is then a new line) |
| `icon` | `icon=<name>`, `size=`, `tone=<token>` |
| `button` | `text=` and/or `icon=`, `variant=primary\|secondary\|ghost\|danger` |
| `field` | `text=`, `hint=`, `icon=`, `readonly=1` |
| `textarea` | many lines, wrapped to its width: `text=` (`\n` new line, `\t` tab, `\\` backslash) or `text=@file`, `hint=`, `lines=` (natural height, default 5), `readonly=1` |
| `check`, `switch` | `text=`, `on=1` |
| `slider` | `value=0..100` |
| `list` | `items=a\|b\|c` or `items=@file`, `cols=180,0` (tab-separated columns), `value=` selected row |
| `tabs` | `items=a\|b\|c`, `for=<stack id>` |
| `divider`, `spacer` | a hairline; flexible empty space |
| `scroll` | a column that scrolls when its contents are taller than it: `pad=`, `gap=`, `bg=`, `border=`, `value=` (starting offset in pixels). Its natural height is small, so give it `h=` or `grow=1` |

**Scrolling.** The wheel moves the nearest list or `scroll` under the
pointer; a list at its end passes the wheel on to the `scroll` around
it. A bar appears on the right only when the contents overflow: drag
its thumb, or press above or below it to move a page. Tab, and
`kfocus()`, scroll whatever they focus into view. Vertical only.

**Tooltips.** `tip=` works on any element, including labels, icons and
disabled buttons. The tip shows after the pointer rests for 0.6
seconds, below the element (above it at the bottom of the window).
Once one shows, moving to another element with a tip shows that one at
once. A press or a key hides it.

**Editing text.** The same in `field` and `textarea`:

| Action | How |
|---|---|
| Select | drag; double click for a word, triple for a line; Shift and click to extend (plan9port only: Plan 9 does not report Shift) |
| Copy, cut, paste | `^C`, `^X`, `^V`; or button 3 for a menu, which also has Select all; or, holding button 1, press 2 to cut and 3 to paste |
| Delete | Backspace, Delete, `^W` the word before the cursor, `^U` the line (in a textarea, back to its start) |
| Move | arrows, Home or `^A`, End or `^E`; Page Up and Page Down in a textarea |

Enter makes a new line in a `textarea`, even in a dialog, and submits a
`field`. Tab moves to the next element in both; a tab can be pasted.
An element with its own `context=` keeps that menu on button 3.
Text pasted into a `field` becomes one line.

The clipboard is the system's: `/dev/snarf` on Plan 9, the X clipboard
under plan9port, which WSL shares with Windows.

### Menus and dialogs

Menus and dialogs are written at the left margin **after** the main
element, each with an `id=`. They stay hidden until something opens
them, then show above everything else.

    col
    	row
    		button id=file text=File variant=ghost menu=filemenu
    	list id=inbox grow=1 context=msgmenu items=@inbox.txt

    menu id=filemenu
    	item id=new text='New message' icon=edit shortcut=^N
    	menu text='Open recent'
    		item id=recent1 text=paper.tex
    	divider
    	item id=delete text='Delete…' icon=trash variant=danger opens=confirm

    menu id=msgmenu
    	item id=reply text=Reply icon=reply

    dialog id=confirm title='Delete this message?'
    	label text='It can be recovered from Expunged.' tone=muted
    	row
    		spacer
    		button id=cancel text=Cancel close=1
    		button id=ok text=Delete variant=danger close=1 default=1

| Element or setting | What it does |
|---|---|
| `menu id=` | a popup menu: holds `item`s, submenus, `divider`s and `label`s (section headings) |
| `menu text=` inside a menu | a submenu; it opens to the side when pointed at |
| `item` | `text=`, `icon=`, `shortcut=` (shown on the right; not bound to a key), `check=1` with `value=1` for a tick that toggles, `variant=danger`, `disabled=1` |
| `button menu=<id>` | opens the menu below the button when pressed, with a chevron. A row of these acts as a menu bar: once one is open, sliding along the row switches menus |
| `context=<id>` on any element | button 3 inside it opens the menu at the pointer |
| `dialog id=` | `title=`, `w=` (default at least 320), `persistent=1` (a click outside or Esc does not close it); children are stacked like a `col` |
| `opens=<dialog id>` | on a button or item: opens the dialog after the click |
| `close=1` | on a button in a dialog: closes it after the click |
| `default=1` | on a button in a dialog: pressed by Enter |
| `autofocus=1` | the element a dialog focuses when it opens; otherwise its first control |

Menus open on press. Releasing over an item chooses it, so press, drag
and release works as well as two clicks. The keyboard works too: Space,
Enter or Down on a focused menu button opens its menu; the arrow keys
move, Right and Left go into and out of submenus, Enter chooses and Esc
closes. While a dialog shows, it keeps the pointer and keyboard: Tab
stays inside it, Esc or a click outside closes it, and closing it gives
the focus back to where it was.

## Themes

A theme is a text file of tokens. Widgets never use literal colours,
so a new theme restyles everything.

    bg surface raised border text muted primary primaryhover onprimary
    danger ondanger hover press field select onselect focus      (RRGGBB)
    font bold title                                               (font paths)
    radius control space                                          (pixels)

`dark` (the default) and `light` are built in. `theme=my.theme` on the
window line loads a file; tokens it leaves out keep their dark values.

## Writing app code

`kit gen app.ui` writes `app.c` (rewritten every time) and
`app_handlers.c` (yours; created once, later only given empty handlers
for new ids). A handler looks like:

    void
    on_save(Kevent *e)
    {
    	Knode *name = kitget(e->kit, "name");

    	if(e->type == Kclick)
    		ksettext(kitget(e->kit, "status"), name->text);
    }

Event types: `Kclick` (button or menu item), `Kchange` (field edit,
check, switch, slider, tabs), `Ksubmit` (Enter in a field or list),
`Kselect` (list row), `Kclose` (a dialog closed, by any means; bind the
dialog's id to get it). State is in the node: `text`, `value`,
`item[]`, `disabled`, `hidden`.

`kitrun` drives tooltips, and scrolling while a selection is dragged
outside a textarea, with a timer. A program with its own main loop calls
`kittick(k)` a few times a second and redraws when it returns 1.

Text from code: `ksettext(n, s)` replaces it all; `kinsert(k, n, s)`
replaces the selection; `ksetsel(k, n, from, to)` selects by byte offset
and scrolls there; `kgetsel(n)` copies the selection. `kcut`, `kcopy` and
`kpaste` act on an element; `ksnarfput` and `ksnarfget` use the clipboard
directly.

Menus and dialogs from code:

    kdialogopen(k, "confirm");           /* and kclose(k), kcloseall(k) */
    kmenuopen(k, "msgmenu", Pt(x, y));
    kalert(k, "Saved", "All messages are stored.", "Undo|OK", on_alert, nil);
    kitaddlayout(k, "dialog id=ask title='Name?'\n\tfield id=askname\n");

`kalert` builds and opens a small dialog; the last button is the
default, and the handler gets each button (`e->node->text` is its
label). `kitaddlayout` adds menus and dialogs in the layout language to
a running UI, replacing one with the same id unless it is showing.

## Extending it

**A widget.** Copy the closest `src/w_*.c`. Fill in a `Kclass`: `init`
(check attributes), `measure` (set `n->want`), `draw`, and `mouse`/`key`
if it reacts. Draw only with theme tokens and the paint calls. Add the
class to `src/classes.c` and the file to `SRC` in `mkfile`. Add it to
`examples/gallery.ui`, add a check to `tests/t_layout.c`, then
`tests/run -u` to record the new reference pictures. Applications can
also add their own without touching the library: `kregister(&myclass)`.

**An icon.** Add `icons/<name>.icon` (format in `icons/README`), run
`mk data`.

**A built-in theme.** Add `themes/<name>.theme`, run `mk data`.

**A template.** Add `templates/<name>/app.ui` and `app_handlers.c`.
`mk test` builds every template.

## Tests

`mk test` runs three groups:

1. `tests/t_layout.c`: parsing, error messages, layout arithmetic, clicks, keyboard focus, text editing, slider dragging, menus, submenus, context menus, dialogs, alerts, scrolling, tooltips, selection, clipboard, textareas, wrapped labels, format round trip. Needs no display.
2. Every template is generated and compiled.
3. The gallery, `examples/menus.ui` with menus and dialogs open, `examples/scroll.ui` plain, scrolled and with a tooltip, and `examples/text.ui` plain, with text selected and with a dialog, are rendered and compared byte for byte with `tests/golden/`. Needs a display. After an intended visual change, `tests/run -u`. `kitview -o <id> -s out.bit` renders any layout with a menu or dialog open; `-p x,y` rests the pointer there (showing any tooltip) and `-w N` turns the wheel N notches; `-e id,from,to` focuses a text element with that range selected.

## Porting

- **plan9port**: what `mkfile` builds. Fonts come from `fontsrv` (`/mnt/font/...` paths in the themes).
- **Plan 9 proper** (4th edition, 9front, cogplan9): `src/plat_plan9.c` and `src/mkfile.plan9` are written but have **not been compiled or run** there. Besides the platform file, the themes need font paths that exist on that system (for example `/lib/font/bit/lucidasans/unicode.8.font`), or TrueType fonts converted to subfonts for the same look.
- **Inferno**: applications there are written in Limbo, so the C does not carry over. The design does: the Draw module has the same draw-through-a-mask operation, so the paint layer, tokens and layout language could be reimplemented as a Limbo module.

## Known gaps

No undo in text. No horizontal scrolling, and a textarea always wraps.
Selecting with Shift and the arrow keys is not possible, because Plan 9
keyboards do not report Shift. Text in labels and lists cannot be
selected (use a readonly textarea). Under plan9port, very large
clipboard contents that the owner sends in pieces are not read.
Tooltips are one line.
Menu shortcuts are labels only. Menus do not scroll, so a very long one
is cut off by the window. Shift-Tab does not go backwards. No
accessibility interface. Window contents are redrawn whole on each
change, which is fine at this size and would need damage tracking for
very large trees.

## Where kit lives

This repository (the local hub `C:\9dev\p9kit.git`) is the one source of
kit's history. The `p9kit/` folders in cogfernos and cogplan9 are git
subtrees of it, so each change is made once here and pulled into them.

From a cogfernos or cogplan9 checkout, once:

    git remote add kit /mnt/c/9dev/p9kit.git

To bring kit changes into the repository:

    git subtree pull --prefix=p9kit kit main

To send a change made inside `p9kit/` back to kit:

    git subtree push --prefix=p9kit kit main

## License

Copyright (C) 2026 by OpenCog Foundation. Everything in this folder is
free software under the GNU Affero General Public License, version 3 or
(at your option) any later version: `AGPL-3.0-or-later`. The text is in
[LICENSE](LICENSE). It comes with no warranty.

A program linked with `libkit.a` is a combined work, so when it is
distributed, or used by others over a network, the whole program has to
be offered under terms the AGPL allows, with its source.
