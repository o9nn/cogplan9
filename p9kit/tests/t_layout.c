/* Tests that need no display: parsing, layout arithmetic, input handling, round trips. */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

static int failed, ran;

static void
check(char *what, int ok)
{
	ran++;
	if(!ok){
		failed++;
		print("FAIL  %s\n", what);
	}
}

static Kit*
must(char *layout)
{
	Kit *k;

	k = kitparse(layout, nil);
	if(k == nil)
		sysfatal("unexpected parse error: %s", kiterror());
	return k;
}

static void
bad(char *what, char *layout, char *expect)
{
	Kit *k;

	k = kitparse(layout, nil);
	check(what, k == nil && strstr(kiterror(), expect) != nil);
	if(k != nil)
		kitfree(k);
	else if(strstr(kiterror(), expect) == nil)
		print("      got: %s\n", kiterror());
}

static int clicks, changes, submits, closes;
static char last[64];

static void
count(Kevent *e)
{
	if(e->node->id != nil)
		snprint(last, sizeof last, "%s", e->node->id);
	if(e->type == Kclose)
		closes++;
	if(e->type == Kclick)
		clicks++;
	if(e->type == Kchange)
		changes++;
	if(e->type == Ksubmit)
		submits++;
}

static void
click(Kit *k, Point p)
{
	Mouse m;

	memset(&m, 0, sizeof m);
	m.xy = p;
	kitmouse(k, m);
	m.buttons = 1;
	kitmouse(k, m);
	m.buttons = 0;
	kitmouse(k, m);
}

static Point mid(Knode*);

static void
mouseto(Kit *k, Point p, int buttons)
{
	Mouse m;

	memset(&m, 0, sizeof m);
	m.xy = p;
	m.buttons = buttons;
	kitmouse(k, m);
}

static void
bindall(Kit *k, Knode *n)
{
	Knode *c;

	if(n->id != nil)
		kitbind(k, n->id, count, nil);
	for(c=n->child; c!=nil; c=c->next)
		bindall(k, c);
}

static char overlays[] =
	"col pad=10\n"
	"\trow id=bar\n"
	"\t\tbutton id=file text=File menu=filemenu variant=ghost\n"
	"\t\tbutton id=edit text=Edit menu=editmenu variant=ghost\n"
	"\tlist id=l grow=1 context=ctx items='a|b'\n"
	"menu id=filemenu\n"
	"\titem id=new text=New shortcut=^N icon=plus\n"
	"\titem id=open text=Open\n"
	"\tdivider\n"
	"\tmenu id=recent text=Recent\n"
	"\t\titem id=r1 text=one.txt\n"
	"\titem id=del text=Delete variant=danger opens=confirm\n"
	"menu id=editmenu\n"
	"\titem id=undo text=Undo\n"
	"\titem id=wrap text='Wrap lines' check=1\n"
	"\titem id=gone text=Gone disabled=1\n"
	"menu id=ctx\n"
	"\titem id=copy text=Copy\n"
	"dialog id=confirm title='Delete it?'\n"
	"\tlabel text='This cannot be undone.'\n"
	"\tfield id=name\n"
	"\trow\n"
	"\t\tspacer\n"
	"\t\tbutton id=cancel text=Cancel close=1\n"
	"\t\tbutton id=ok text=Delete variant=danger close=1 default=1\n";

static void
testoverlays(void)
{
	Kit *k, *k2;
	Knode *file, *edit, *fm, *em, *rec, *sub, *d, *l, *ctx;
	Point p;
	char *t1, *t2;
	int n;

	k = must(overlays);
	bindall(k, k->root);
	for(d=k->overlay; d!=nil; d=d->next)
		bindall(k, d);
	kitlayout(k, Rect(0, 0, 600, 400));
	file = kitget(k, "file");
	edit = kitget(k, "edit");
	fm = kitget(k, "filemenu");
	em = kitget(k, "editmenu");
	rec = kitget(k, "recent");
	d = kitget(k, "confirm");
	l = kitget(k, "l");
	ctx = kitget(k, "ctx");
	check("overlay: menus and dialogs parse and are found by id", fm != nil && d != nil && kitget(k, "ok") != nil && k->nopen == 0);
	check("overlay: a menu button is wider for its chevron", Dx(file->r) == 4*7 + 32 + 16);

	clicks = 0;
	mouseto(k, mid(file), 1);
	check("menu: pressing a menu button opens its menu", k->nopen == 1 && k->open[0] == fm);
	check("menu: it opens just below the button", fm->r.min.x == file->r.min.x && fm->r.min.y == file->r.max.y + 2);
	mouseto(k, mid(file), 0);
	check("menu: releasing on the button leaves it open", k->nopen == 1);
	mouseto(k, mid(kitget(k, "new")), 0);
	check("menu: the row under the pointer is highlighted", fm->hot == 0);
	click(k, mid(kitget(k, "new")));
	check("menu: clicking an item chooses it and closes the menu", clicks == 1 && strcmp(last, "new") == 0 && k->nopen == 0);

	mouseto(k, mid(file), 1);
	mouseto(k, mid(rec), 1);
	sub = k->nopen == 2 ? k->open[1] : nil;
	check("menu: pointing at a submenu row opens it to the right", sub == rec && rec->pop.min.x >= fm->r.max.x);
	check("menu: the submenu row stays where it was in its menu", ptinrect(mid(rec), fm->r) && rec->pop.min.y < rec->r.min.y);
	mouseto(k, mid(kitget(k, "r1")), 1);
	mouseto(k, mid(kitget(k, "r1")), 0);
	check("menu: press, drag and release on an item chooses it", strcmp(last, "r1") == 0 && k->nopen == 0);

	click(k, mid(file));
	mouseto(k, mid(edit), 0);
	check("menu: sliding along a row of menu buttons switches menus", k->nopen == 1 && k->open[0] == em);
	click(k, mid(kitget(k, "wrap")));
	check("menu: a check item toggles", kitget(k, "wrap")->value == 1 && k->nopen == 0);
	click(k, mid(edit));
	n = clicks;
	click(k, mid(kitget(k, "gone")));
	check("menu: a disabled item does nothing", clicks == n && k->nopen == 1);
	click(k, Pt(590, 390));
	check("menu: a click outside closes it and goes no further", k->nopen == 0 && clicks == n);

	k->focus = file;
	kitkey(k, ' ');
	check("menu keys: Space on a menu button opens it at the first row", k->nopen == 1 && fm->hot == 0);
	kitkey(k, Kdown);
	kitkey(k, Kdown);
	check("menu keys: Down skips dividers", fm->hot == 3);
	kitkey(k, Kright);
	check("menu keys: Right opens a submenu at its first row", k->nopen == 2 && rec->hot == 0);
	kitkey(k, Kleft);
	check("menu keys: Left goes back", k->nopen == 1);
	kitkey(k, Kup);
	kitkey(k, '\n');
	check("menu keys: Enter chooses", strcmp(last, "open") == 0 && k->nopen == 0);
	kitkey(k, ' ');
	kitkey(k, Kesc);
	check("menu keys: Esc closes", k->nopen == 0 && k->focus == file);

	p = mid(l);
	mouseto(k, p, 4);
	check("context menu: button 3 opens it at the pointer", k->nopen == 1 && k->open[0] == ctx && eqpt(ctx->r.min, addpt(p, Pt(1, 1))));
	mouseto(k, p, 0);
	check("context menu: releasing without moving leaves it open", k->nopen == 1);
	click(k, mid(kitget(k, "copy")));
	check("context menu: an item is chosen with button 1", strcmp(last, "copy") == 0 && k->nopen == 0);
	mouseto(k, mid(kitget(k, "file")), 4);
	check("context menu: only inside the element with context=", k->nopen == 0);
	mouseto(k, mid(kitget(k, "file")), 0);

	click(k, mid(file));
	click(k, mid(kitget(k, "del")));
	check("dialog: opens= opens it, after the menu closes", k->nopen == 1 && k->open[0] == d);
	check("dialog: it is centred across the window", d->r.min.x + d->r.max.x == 600);
	check("dialog: the first field gets the focus", k->focus == kitget(k, "name"));
	kitkey(k, '\t');
	kitkey(k, '\t');
	kitkey(k, '\t');
	check("dialog: Tab stays inside the dialog", k->focus == kitget(k, "name"));
	n = clicks;
	click(k, mid(file));
	check("dialog: a click outside closes it and reports the close", k->nopen == 0 && closes == 1 && clicks == n);
	k->focus = edit;
	kitget(k, "name")->fn = nil;
	kdialogopen(k, "confirm");
	kitkey(k, '\n');
	check("dialog: Enter in a field without a handler presses the default button", strcmp(last, "confirm") == 0 && clicks == n+1 && k->nopen == 0);
	check("dialog: closing gives the focus back", k->focus == edit);
	kdialogopen(k, "confirm");
	kitkey(k, Kesc);
	check("dialog: Esc closes it", k->nopen == 0 && closes == 3);
	kdialogopen(k, "confirm");
	check("dialog: cannot be replaced while it shows", kitaddlayout(k, "dialog id=confirm\n\tlabel text=x\n") < 0);
	check("dialog: and the old one is still there", kitget(k, "ok") != nil);
	click(k, mid(kitget(k, "cancel")));
	check("dialog: close=1 closes it", k->nopen == 0 && strcmp(last, "confirm") == 0);

	check("alert: kalert opens a ready-made dialog", kalert(k, "Saved", "All done", "Later|Open", count, nil) == 0 && k->nopen == 1);
	click(k, mid(kitget(k, "kitalert1")));
	check("alert: its buttons call the handler and close it", k->nopen == 0 && clicks == n+3 && strcmp(last, "kitalert1") == 0);
	check("alert: a second alert replaces the first", kalert(k, "Again", nil, nil, count, nil) == 0 && kitget(k, "kitalert1") == nil);
	kcloseall(k);

	t1 = kitfmt(k, 0);
	k2 = must(t1);
	t2 = kitfmt(k2, 0);
	check("format: menus and dialogs are written back out", strcmp(t1, t2) == 0 && strstr(t1, "\ndialog id=confirm") != nil);
	free(t1);
	free(t2);
	kitfree(k2);
	kitfree(k);
}

static void
wheelat(Kit *k, Point p, int down, Rectangle r)
{
	mouseto(k, p, down ? 16 : 8);
	mouseto(k, p, 0);
	kitlayout(k, r);
}

static void
testscroll(void)
{
	Kit *k;
	Knode *sc, *f, *b1, *b9, *l;
	Rectangle win;
	Point g;
	int i;

	win = Rect(0, 0, 300, 400);
	k = must("col pad=10\n\tscroll id=sc h=200\n\t\tfield id=f\n"
		"\t\tbutton id=b1 text=B1\n\t\tbutton id=b2 text=B2\n\t\tbutton id=b3 text=B3\n"
		"\t\tbutton id=b4 text=B4\n\t\tbutton id=b5 text=B5\n\t\tbutton id=b6 text=B6\n"
		"\t\tbutton id=b7 text=B7\n\t\tbutton id=b8 text=B8\n\t\tbutton id=b9 text=B9\n"
		"\tbutton id=after text=After\n");
	kitbind(k, "b9", count, nil);
	kitlayout(k, win);
	sc = kitget(k, "sc");
	f = kitget(k, "f");
	b1 = kitget(k, "b1");
	b9 = kitget(k, "b9");
	check("scroll: it takes the height it is given", Dy(sc->r) == 200 && kitget(k, "after")->r.min.y == 218);
	check("scroll: contents start at the top", f->r.min.y == 10 && sc->scroll == 0);
	check("scroll: a bar's width is kept clear when it overflows", Dx(f->r) == 280 - 12);
	wheelat(k, mid(b1), 1, win);
	check("scroll: the wheel moves the contents", sc->scroll == 48 && f->r.min.y == 10 - 48);
	for(i=0; i<10; i++)
		wheelat(k, mid(sc), 1, win);
	check("scroll: it stops at the end", sc->scroll == 372 - 200 && b9->r.max.y == 210);
	wheelat(k, mid(sc), 0, win);
	check("scroll: and goes back up", sc->scroll == 372 - 200 - 48);
	sc->scroll = 0;
	kitlayout(k, win);
	mouseto(k, Pt(284, 205), 1);
	mouseto(k, Pt(284, 205), 0);
	kitlayout(k, win);
	check("scroll: a press on the bar below the thumb pages down", sc->scroll == 200 - 48);
	g = Pt(284, 150);	/* on the thumb now */
	mouseto(k, g, 1);
	mouseto(k, Pt(284, 400), 1);
	kitlayout(k, win);
	check("scroll: dragging the thumb to the bottom reaches the end", sc->scroll == 172);
	mouseto(k, Pt(284, 0), 1);
	mouseto(k, Pt(284, 0), 0);
	kitlayout(k, win);
	check("scroll: and back to the top", sc->scroll == 0);
	k->focus = kitget(k, "b8");
	kitkey(k, '\t');
	kitlayout(k, win);
	check("scroll: Tab scrolls the focused control into view", k->focus == b9 && b9->r.min.y >= 10 && b9->r.max.y <= 210);
	clicks = 0;
	click(k, mid(b9));
	check("scroll: a scrolled control still takes clicks", clicks == 1);
	kitkey(k, '\t');
	kitlayout(k, win);
	check("scroll: Tab to a control outside it leaves it alone", k->focus == kitget(k, "after") && sc->scroll > 0);
	kitfree(k);

	k = must("col pad=10\n\tscroll id=sc h=200\n\t\tfield id=f\n\t\tbutton id=b text=B\n");
	kitlayout(k, win);
	sc = kitget(k, "sc");
	wheelat(k, mid(kitget(k, "b")), 1, win);
	check("scroll: contents that fit do not move and get the full width", sc->scroll == 0 && Dx(kitget(k, "f")->r) == 280);
	kitfree(k);

	k = must("col\n\tscroll id=sc\n\t\tbutton text=1\n\t\tbutton text=2\n\t\tbutton text=3\n\t\tbutton text=4\n");
	kitlayout(k, win);
	check("scroll: without h= or grow= its natural height is small", Dy(kitget(k, "sc")->r) == 80);
	kitfree(k);

	k = must("col pad=10\n\tscroll id=sc h=150\n\t\tlist id=l h=100 items='1|2|3|4|5|6|7|8|9|10|11|12'\n\t\tbutton text=A\n\t\tbutton text=B\n\t\tbutton text=C\n");
	kitlayout(k, win);
	sc = kitget(k, "sc");
	l = kitget(k, "l");
	wheelat(k, mid(l), 1, win);
	check("scroll: the wheel over a list inside moves the list first", l->scroll == 3 && sc->scroll == 0);
	for(i=0; i<6; i++)
		wheelat(k, Pt(mid(l).x, l->r.min.y + 5 > 10 ? l->r.min.y + 5 : 15), 1, win);
	check("scroll: once the list is at its end the wheel moves the scroll", l->scroll > 3 && sc->scroll > 0);
	kitfree(k);
}

static void
testtips(void)
{
	Kit *k;
	Knode *a, *b, *c, *d;

	k = must("col\n\trow pad=10 gap=10\n\t\tbutton id=a text=A tip='Save the file' opens=dlg\n"
		"\t\tbutton id=b text=B tip=Open disabled=1\n\t\tlabel id=c text=Plain\n"
		"\t\ticon id=d icon=star tip=Starred\n"
		"dialog id=dlg title=T\n\tbutton id=x text=X tip=Inside close=1\n");
	kitlayout(k, Rect(0, 0, 400, 300));
	a = kitget(k, "a");
	b = kitget(k, "b");
	c = kitget(k, "c");
	d = kitget(k, "d");
	mouseto(k, mid(a), 0);
	check("tooltip: resting on an element with tip= starts the wait", k->tip == a && !k->tipshown && kittick(k) == 0);
	k->tipsince -= 1000*1000*1000LL;
	check("tooltip: after the wait it shows", kittick(k) == 1 && k->tipshown);
	mouseto(k, mid(d), 0);
	check("tooltip: moving to another tip shows it at once, even on an icon", k->tip == d && k->tipshown);
	mouseto(k, mid(c), 0);
	check("tooltip: an element without one hides it", k->tip == nil && !k->tipshown);
	mouseto(k, mid(b), 0);
	k->tipsince -= 1000*1000*1000LL;
	check("tooltip: a disabled button can have one", kittick(k) == 1 && k->tip == b);
	mouseto(k, mid(a), 0);
	mouseto(k, mid(a), 1);
	check("tooltip: a press hides it", !k->tipshown);
	mouseto(k, mid(a), 0);
	k->tipsince -= 1000*1000*1000LL;
	kittick(k);
	check("tooltip: and it stays hidden until the pointer leaves", !k->tipshown && k->nopen == 1);
	mouseto(k, mid(kitget(k, "x")), 0);
	k->tipsince -= 1000*1000*1000LL;
	check("tooltip: inside a dialog", kittick(k) == 1 && k->tip == kitget(k, "x"));
	kitkey(k, 'q');
	check("tooltip: a key hides it", !k->tipshown);
	kcloseall(k);
	mouseto(k, mid(d), 0);
	k->tipsince -= 1000*1000*1000LL;
	kittick(k);
	kdialogopen(k, "dlg");
	mouseto(k, mid(d), 0);
	check("tooltip: none for the page behind an open dialog", !k->tipshown && k->tip == nil);
	kitfree(k);
}

static Point
mid(Knode *n)
{
	return Pt((n->r.min.x+n->r.max.x)/2, (n->r.min.y+n->r.max.y)/2);
}

void
threadmain(int argc, char **argv)
{
	Kit *k, *k2;
	Knode *a, *b, *f, *s;
	Mouse m;
	char *t1, *t2;

	USED(argc);
	USED(argv);
	quotefmtinstall();

	/* without a display text is 7 pixels a character and controls are 30 high */
	k = must("row pad=10 gap=5\n\tbutton id=a text=A\n\tspacer\n\tbutton id=b text=B\n");
	kitlayout(k, Rect(0, 0, 400, 100));
	a = kitget(k, "a");
	b = kitget(k, "b");
	check("row: first child starts after the padding", a->r.min.x == 10);
	check("row: button keeps its natural width", Dx(a->r) == 7 + 32);
	check("row: button is centred vertically", a->r.min.y == 35 && a->r.max.y == 65);
	check("row: spacer pushes the last child to the far edge", b->r.max.x == 390);
	kitfree(k);

	k = must("col pad=10\n\tfield id=f\n\tbutton id=b text=OK\n\tlist id=l grow=1\n");
	kitlayout(k, Rect(0, 0, 300, 400));
	check("col: a field stretches across", Dx(kitget(k, "f")->r) == 280);
	check("col: a button does not", Dx(kitget(k, "b")->r) == 14 + 32);
	check("col: grow takes the remaining height", kitget(k, "l")->r.max.y == 390);
	check("col: default gap is two spacing units", kitget(k, "b")->r.min.y == kitget(k, "f")->r.max.y + 8);
	kitfree(k);

	k = must("row\n\tbutton id=a text=A grow=1\n\tbutton id=b text=B grow=3\n");
	kitlayout(k, Rect(0, 0, 486, 40));
	check("grow shares extra space in proportion", Dx(kitget(k, "a")->r) == 39+100 && Dx(kitget(k, "b")->r) == 39+300);
	kitfree(k);

	k = must("col\n\ttabs id=t items='One|Two|Three' for=p\n\tstack id=p grow=1\n\t\tlabel id=x text=1\n\t\tlabel id=y text=2\n\t\tlabel id=z text=3\n");
	kitlayout(k, Rect(0, 0, 400, 300));
	check("stack: only the first page shows at first", !kitget(k, "x")->hidden && kitget(k, "y")->hidden);
	a = kitget(k, "t");
	click(k, Pt(a->r.min.x + (21+32) + 10, a->r.min.y + 10));
	kitlayout(k, Rect(0, 0, 400, 300));
	check("tabs: clicking the second tab selects it", a->value == 1);
	check("tabs: for= switches the stack's page", kitget(k, "x")->hidden && !kitget(k, "y")->hidden);
	kitfree(k);

	k = must("row pad=10\n\tbutton id=a text=Go\n\tcheck id=c text=Tick\n\tbutton id=d text=No disabled=1\n");
	kitbind(k, "a", count, nil);
	kitbind(k, "c", count, nil);
	kitbind(k, "d", count, nil);
	kitlayout(k, Rect(0, 0, 400, 60));
	click(k, mid(kitget(k, "a")));
	check("button: a click calls the handler once", clicks == 1);
	click(k, mid(kitget(k, "d")));
	check("button: a disabled button ignores clicks", clicks == 1);
	click(k, mid(kitget(k, "c")));
	check("check: a click toggles and reports a change", kitget(k, "c")->value == 1 && changes == 1);
	memset(&m, 0, sizeof m);
	m.xy = mid(kitget(k, "a"));
	m.buttons = 1;
	kitmouse(k, m);
	m.xy = Pt(390, 5);
	m.buttons = 0;
	kitmouse(k, m);
	check("button: releasing outside does not click", clicks == 1);
	k->focus = nil;
	kitkey(k, '\t');
	check("keyboard: Tab focuses the first control and shows the ring", k->focus == kitget(k, "a") && k->focusring);
	kitkey(k, ' ');
	check("keyboard: Space presses the focused button", clicks == 2);
	kitkey(k, '\t');
	kitkey(k, '\t');
	check("keyboard: Tab skips disabled controls and wraps", k->focus == kitget(k, "a"));
	kitfree(k);

	k = must("col pad=10\n\tfield id=f\n\tslider id=s value=50 w=216\n");
	kitbind(k, "f", count, nil);
	kitlayout(k, Rect(0, 0, 300, 200));
	f = kitget(k, "f");
	click(k, mid(f));
	changes = 0;
	kitkey(k, 'a');
	kitkey(k, 'b');
	kitkey(k, Kleft);
	kitkey(k, L'é');
	check("field: typing inserts at the cursor", strcmp(f->text, "aéb") == 0);
	kitkey(k, Kbs);
	check("field: backspace removes a whole character", strcmp(f->text, "ab") == 0);
	kitkey(k, Kdel);
	check("field: delete removes the character after the cursor", strcmp(f->text, "a") == 0);
	check("field: each edit reports a change", changes == 5);
	kitkey(k, '\n');
	check("field: Enter submits", submits == 1);
	s = kitget(k, "s");
	memset(&m, 0, sizeof m);
	m.buttons = 1;
	m.xy = Pt(s->r.min.x + 8 + 150, mid(s).y);	/* the track is 200 wide after the knob's margins */
	kitmouse(k, m);
	check("slider: pressing three quarters along sets 75", s->value == 75);
	m.xy.x = s->r.max.x + 500;
	kitmouse(k, m);
	check("slider: dragging past the end stops at 100", s->value == 100);
	m.buttons = 0;
	kitmouse(k, m);
	kitfree(k);

	k = must("window 300 200 title='Round trip' theme=light\ncol pad=4,8\n\tlabel text='it''s quoted'\n\tlist id=l items='a|b c|d' cols=10,0\n");
	t1 = kitfmt(k, 0);
	k2 = must(t1);
	t2 = kitfmt(k2, 0);
	check("format: writing and re-reading a layout is stable", strcmp(t1, t2) == 0);
	check("format: quoted values survive", strcmp(kitget(k2, "l")->item[1], "b c") == 0);
	check("window: size, title and built-in theme are read", k2->winw == 300 && strcmp(k2->title, "Round trip") == 0 && strcmp(k2->theme->name, "light") == 0);
	kitfree(k);
	kitfree(k2);

	bad("error: unknown element", "col\n\tgizmo\n", "unknown element 'gizmo'");
	bad("error: indented too far", "col\n\t\tlabel text=x\n", "indented too far");
	bad("error: spaces for indentation", "col\n    label text=x\n", "indent with tabs");
	bad("error: child of something that is not a box", "button text=x\n\tlabel text=y\n", "cannot contain");
	bad("error: two top-level elements", "col\ncol\n", "only one element");
	bad("error: duplicate id", "col\n\tlabel id=a\n\tlabel id=a\n", "used twice");
	bad("error: unknown icon", "col\n\tbutton icon=nosuch\n", "no icon named");
	bad("error: bad variant", "col\n\tbutton text=x variant=loud\n", "variant must be");
	bad("error: bad colour token", "col bg=pink\n", "not a colour token");
	bad("error: empty layout", "# nothing\n", "no elements");
	bad("error: unknown theme", "window 300 200 theme=nosuch\ncol\n", "cannot be read");
	bad("error: line numbers are reported", "col\n\tlabel text=ok\n\tgizmo\n", "line 3");
	bad("error: menu= names a missing menu", "col\n\tbutton text=x menu=nope\n", "names no menu");
	bad("error: opens= names a missing dialog", "col\n\tbutton text=x opens=nope\n", "names no dialog");
	bad("error: an item outside a menu", "col\n\titem text=x\n", "goes inside a menu");
	bad("error: a menu at the margin needs an id", "col\nmenu\n\titem text=x\n", "needs an id");
	bad("error: a button inside a menu", "col\nmenu id=m\n\tbutton text=x\n", "holds items");
	bad("error: a submenu needs text", "col\nmenu id=m\n\tmenu\n", "needs text");
	bad("error: a dialog inside an element", "col\n\tdialog id=d\n", "left margin");
	bad("error: only menus and dialogs", "menu id=m\n\titem text=x\n", "no main element");
	testoverlays();
	testscroll();
	testtips();

	print("%d checks, %d failed\n", ran, failed);
	threadexitsall(failed ? "fail" : nil);
}
