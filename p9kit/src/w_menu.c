/*
 * Menus and dialogs: overlays shown above the main element.
 *
 * Both are defined at the left margin of the layout, after the main
 * element, and stay hidden until opened: a menu by a button with
 * menu=, by right-clicking inside an element with context=, or by
 * kmenuopen; a dialog by anything with opens=, or by kdialogopen.
 * k->open is the stack of what is showing: dialogs at the bottom,
 * menus and their submenus above them.  While anything is open the
 * input goes here first (kpopupmouse, kpopupkey).
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Isize = 16, Minmenu = 168, Mindialog = 320 };

static Image *scrim;	/* how much a dialog darkens the page behind it */

static int
isa(Knode *n, char *class)
{
	return n != nil && strcmp(n->class->name, class) == 0;
}

static int
childindex(Knode *n)
{
	Knode *c;
	int i;

	for(c=n->parent->child, i=0; c!=nil; c=c->next, i++)
		if(c == n)
			return i;
	return -1;
}

static Knode*
nthchild(Knode *n, int i)
{
	Knode *c;

	if(i < 0)
		return nil;
	for(c=n->child; c!=nil && i>0; c=c->next)
		i--;
	return c;
}

/* can be highlighted and chosen */
static int
choosable(Knode *c)
{
	return (isa(c, "item") || isa(c, "menu")) && !c->hidden && !c->disabled;
}

/*
 * Menu rows: items and submenus
 */

static int
rowh(Kit *k)
{
	return k->theme->control - 2;
}

/* a menu with icons or check items lines all its text up after one column */
static int
leadcol(Knode *menu)
{
	Knode *c;

	for(c=menu->child; c!=nil; c=c->next)
		if(!c->hidden && (kattr(c, "icon") != nil || kattr(c, "check") != nil))
			return 1;
	return 0;
}

static int
iteminit(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	if(n->text[0] == 0){
		kseterror("line %d: an item needs text=", n->line);
		return -1;
	}
	v = kattr(n, "variant");
	if(v != nil && strcmp(v, "danger") != 0){
		kseterror("line %d: an item's variant can only be danger", n->line);
		return -1;
	}
	return 0;
}

static void
rowmeasure(Kit *k, Knode *n)
{
	char *sc;
	int w;

	w = 2*kspace(k, 3) + ktextwidth(k, Fbody, n->text);
	if(n->parent != nil && leadcol(n->parent))
		w += Isize + kspace(k, 2);
	sc = kattr(n, "shortcut");
	if(sc != nil)
		w += kspace(k, 6) + ktextwidth(k, Fbody, sc);
	if(isa(n, "menu"))
		w += Isize + kspace(k, 2);
	n->want = Pt(w, rowh(k));
}

static void
rowdraw(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle r;
	Image *fg, *dim;
	char *icon, *sc;
	int hot, danger, x, right, w, iy;

	t = k->theme;
	r = n->r;
	hot = !n->disabled && n->parent->hot == childindex(n);
	danger = kattris(n, "variant", "danger");
	if(n->disabled)
		fg = dim = t->col[Cmuted];
	else if(hot){
		kfill(dst, r, t->radius > 2 ? t->radius-2 : 0, t->col[danger ? Cdanger : Cprimary]);
		fg = dim = t->col[danger ? Condanger : Conprimary];
	}else{
		fg = t->col[danger ? Cdanger : Ctext];
		dim = t->col[Cmuted];
	}
	iy = r.min.y + (Dy(r) - Isize)/2;
	x = r.min.x + kspace(k, 3);
	if(leadcol(n->parent)){
		icon = kattr(n, "check") != nil ? (n->value ? "check" : nil) : kattr(n, "icon");
		if(icon != nil)
			kicon(dst, Rect(x, iy, x+Isize, iy+Isize), icon, fg);
		x += Isize + kspace(k, 2);
	}
	right = r.max.x - kspace(k, 3);
	if(isa(n, "menu")){
		kicon(dst, Rect(right-Isize, iy, right, iy+Isize), "chevron-right", dim);
		right -= Isize + kspace(k, 2);
	}
	sc = kattr(n, "shortcut");
	if(sc != nil){
		w = ktextwidth(k, Fbody, sc);
		ktext(k, dst, Rect(right-w, r.min.y, right, r.max.y), Fbody, dim, sc, 'l');
		right -= w + kspace(k, 6);
	}
	ktext(k, dst, Rect(x, r.min.y, right, r.max.y), Fbody, fg, n->text, 'l');
}

/* the pointer is handled by kpopupmouse; this only makes rows targets */
static int
rowmouse(Kit *k, Knode *n, int what, Mouse *m)
{
	USED(k); USED(n); USED(what); USED(m);
	return 0;
}

/* a menu at the left margin is a popup; one inside a menu is a submenu row */
static void
menumeasure(Kit *k, Knode *n)
{
	if(n->parent != nil)
		rowmeasure(k, n);
}

/*
 * Popups
 */

static int
popuppad(Kit *k)
{
	return kspace(k, 1);
}

static Point
popupsize(Kit *k, Knode *m)
{
	Knode *c;
	Point s;

	s = Pt(Minmenu, 0);
	for(c=m->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		if(isa(c, "divider"))
			s.y += 1 + 2*kspace(k, 1);
		else if(isa(c, "label")){
			s.y += kfontheight(k, Fbody) + kspace(k, 2);
			if(c->want.x + 2*kspace(k, 3) > s.x)
				s.x = c->want.x + 2*kspace(k, 3);
		}else{
			s.y += rowh(k);
			if(c->want.x > s.x)
				s.x = c->want.x;
		}
	}
	return addpt(s, Pt(2*popuppad(k), 2*popuppad(k)));
}

static void
popuparrange(Kit *k, Knode *m, Point at)
{
	Knode *c;
	int y, x0, x1, h;

	m->pop = Rpt(at, addpt(at, popupsize(k, m)));
	if(m->parent == nil)
		m->r = m->pop;
	x0 = m->pop.min.x + popuppad(k);
	x1 = m->pop.max.x - popuppad(k);
	y = m->pop.min.y + popuppad(k);
	for(c=m->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		if(isa(c, "divider")){
			c->r = Rect(m->pop.min.x+1, y+kspace(k, 1), m->pop.max.x-1, y+kspace(k, 1)+1);
			y += 1 + 2*kspace(k, 1);
			continue;
		}
		h = isa(c, "label") ? kfontheight(k, Fbody) + kspace(k, 2) : rowh(k);
		c->r = Rect(x0, y, x1, y+h);
		if(isa(c, "label"))
			c->r.min.x += kspace(k, 3);
		y += h;
	}
}

static int
clamp(int v, int lo, int hi)
{
	if(v > hi)
		v = hi;
	if(v < lo)
		v = lo;
	return v;
}

/* put open menu i against its anchor, turning to the other side where the window ends */
static void
placemenu(Kit *k, int i)
{
	Knode *m;
	Rectangle win, a;
	Point s, at;

	m = k->open[i];
	win = k->root->r;
	a = k->anchor[i];
	if(k->opener[i] != nil)
		a = k->opener[i]->r;	/* follow the button or row if the window has moved things */
	else if(k->side[i] == Sright)
		a = m->r;
	kmeasure(k, m);
	s = popupsize(k, m);
	switch(k->side[i]){
	case Sbelow:
		at = Pt(a.min.x, a.max.y + 2);
		if(at.y + s.y > win.max.y && a.min.y - 2 - s.y >= win.min.y)
			at.y = a.min.y - 2 - s.y;
		break;
	case Sright:
		at = Pt(a.max.x + popuppad(k), a.min.y - popuppad(k));
		if(at.x + s.x > win.max.x)
			at.x = a.min.x - popuppad(k) - s.x;
		break;
	default:
		at = Pt(a.min.x + 1, a.min.y + 1);
		if(at.x + s.x > win.max.x)
			at.x = a.min.x - 1 - s.x;
		if(at.y + s.y > win.max.y)
			at.y = a.min.y - 1 - s.y;
		break;
	}
	at.x = clamp(at.x, win.min.x, win.max.x - s.x);
	at.y = clamp(at.y, win.min.y, win.max.y - s.y);
	popuparrange(k, m, at);
}

/*
 * Dialogs
 */

static int
dialogpad(Kit *k)
{
	return kspace(k, 6);
}

static int
dialoggap(Kit *k, Knode *n)
{
	return n->gap >= 0 ? n->gap : kspace(k, 3);
}

static int
titleh(Kit *k, Knode *n)
{
	return kattr(n, "title") != nil ? kfontheight(k, Ftitle) + 2 : 0;
}

static void
dialogmeasure(Kit *k, Knode *n)
{
	Knode *c;
	char *t;
	int w, h, cnt;

	t = kattr(n, "title");
	w = t != nil ? ktextwidth(k, Ftitle, t) : 0;
	h = titleh(k, n);
	cnt = t != nil;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		if(c->want.x > w)
			w = c->want.x;
		h += c->want.y;
		cnt++;
	}
	if(cnt > 1)
		h += dialoggap(k, n)*(cnt-1);
	n->want = Pt(w + 2*dialogpad(k), h + 2*dialogpad(k));
}

static void
dialogarrange(Kit *k, Knode *n)
{
	Rectangle in;
	Knode *c;
	int y, w, h;

	in = insetrect(n->r, dialogpad(k));
	y = in.min.y;
	if(kattr(n, "title") != nil)
		y += titleh(k, n) + dialoggap(k, n);
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		w = (c->class->flags & Kfillx) && c->fixw == 0 ? Dx(in) : c->want.x;
		if(w > Dx(in))
			w = Dx(in);
		h = c->want.y;
		c->r = Rect(in.min.x, y, in.min.x+w, y+h);
		if(c->class->arrange != nil)
			c->class->arrange(k, c);
		y += h + dialoggap(k, n);
	}
}

static void
dialogdraw(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle in;
	char *title;
	int rad;

	t = k->theme;
	rad = t->radius + 4;
	kshadow(dst, n->r, rad, 24, 8, 150);
	kfill(dst, n->r, rad, t->col[Cborder]);
	kfill(dst, insetrect(n->r, 1), rad-1, t->col[Csurface]);
	title = kattr(n, "title");
	if(title != nil){
		in = insetrect(n->r, dialogpad(k));
		ktext(k, dst, Rect(in.min.x, in.min.y, in.max.x, in.min.y + titleh(k, n)), Ftitle, t->col[Ctext], title, 'l');
	}
}

static void
placedialog(Kit *k, Knode *d)
{
	Rectangle win;
	int w, h;

	win = k->root->r;
	kmeasure(k, d);
	w = d->want.x;
	if(w < Mindialog && d->fixw == 0)
		w = Mindialog;
	if(w > Dx(win) - 2*kspace(k, 4))
		w = Dx(win) - 2*kspace(k, 4);
	h = d->want.y;
	if(h > Dy(win) - 2*kspace(k, 4))
		h = Dy(win) - 2*kspace(k, 4);
	d->r.min = Pt(win.min.x + (Dx(win)-w)/2, win.min.y + (Dy(win)-h)*2/5);
	d->r.max = addpt(d->r.min, Pt(w, h));
	dialogarrange(k, d);
}

static void
gather(Knode *n, Knode **v, int *nv, int max)
{
	Knode *c;

	if(n->hidden)
		return;
	if((n->class->flags & Kfocusable) && !n->disabled && *nv < max)
		v[(*nv)++] = n;
	for(c=n->child; c!=nil; c=c->next)
		gather(c, v, nv, max);
}

/* autofocus=1 if something has it, else the first thing that takes focus */
static Knode*
firstfocus(Knode *d)
{
	Knode *v[64];
	int i, nv;

	nv = 0;
	gather(d, v, &nv, nelem(v));
	for(i=0; i<nv; i++)
		if(kattrint(v[i], "autofocus", 0))
			return v[i];
	return nv > 0 ? v[0] : nil;
}

static Knode*
finddefault(Knode *n)
{
	Knode *c, *f;

	if(n->hidden)
		return nil;
	if(isa(n, "button") && kattrint(n, "default", 0))
		return n;
	for(c=n->child; c!=nil; c=c->next)
		if((f = finddefault(c)) != nil)
			return f;
	return nil;
}

/*
 * The stack of open overlays
 */

static int
push(Kit *k, Knode *n, Knode *opener, Rectangle anchor, int side)
{
	int i;

	if(k->nopen >= Kmaxopen){
		kseterror("too many menus and dialogs open");
		return -1;
	}
	i = k->nopen++;
	k->open[i] = n;
	k->opener[i] = opener;
	k->anchor[i] = anchor;
	k->side[i] = side;
	k->savefocus[i] = k->focus;
	k->press = nil;
	k->relayout = 1;
	return i;
}

static int
openlevel(Kit *k, Knode *n)
{
	int i;

	for(i=0; i<k->nopen; i++)
		if(k->open[i] == n)
			return i;
	return -1;
}

static int
firstmenu(Kit *k)
{
	int i;

	for(i=0; i<k->nopen; i++)
		if(isa(k->open[i], "menu"))
			return i;
	return -1;
}

/* close n and everything above it */
void
kclosenode(Kit *k, Knode *n)
{
	Knode *top;
	int i;

	i = openlevel(k, n);
	if(i < 0)
		return;
	while(k->nopen > i){
		top = k->open[--k->nopen];
		if(isa(top, "dialog")){
			k->focus = k->savefocus[k->nopen];
			kemit(k, top, Kclose);
		}
	}
	k->hover = nil;
	k->press = nil;
	k->relayout = 1;
}

void
kclose(Kit *k)
{
	if(k->nopen > 0)
		kclosenode(k, k->open[k->nopen-1]);
}

void
kcloseall(Kit *k)
{
	if(k->nopen > 0)
		kclosenode(k, k->open[0]);
}

static void
closemenus(Kit *k)
{
	int i;

	i = firstmenu(k);
	if(i >= 0)
		kclosenode(k, k->open[i]);
}

void
kmenuopenat(Kit *k, Knode *m, Rectangle anchor, int side, Knode *opener)
{
	int i;

	i = openlevel(k, m);
	if(i >= 0)
		kclosenode(k, m);
	i = push(k, m, opener, anchor, side);
	if(i < 0)
		return;
	m->hot = -1;
	if(k->root != nil && Dx(k->root->r) > 0)
		placemenu(k, i);
}

/* a button with menu= was pressed, or chosen with the keyboard */
void
kmenubutton(Kit *k, Knode *b)
{
	Knode *m;

	m = koverlay(k, kattr(b, "menu"), "menu");
	if(m == nil)
		return;
	closemenus(k);
	kmenuopenat(k, m, b->r, Sbelow, b);
}

int
kmenuopen(Kit *k, char *id, Point p)
{
	Knode *m;

	m = koverlay(k, id, "menu");
	if(m == nil){
		kseterror("there is no menu '%s'", id);
		return -1;
	}
	closemenus(k);
	kmenuopenat(k, m, Rpt(p, p), Spoint, nil);
	return k->nopen > 0 && k->open[k->nopen-1] == m ? 0 : -1;
}

int
kdialogopen(Kit *k, char *id)
{
	Knode *d;

	d = koverlay(k, id, "dialog");
	if(d == nil){
		kseterror("there is no dialog '%s'", id);
		return -1;
	}
	if(openlevel(k, d) >= 0)
		return 0;
	closemenus(k);
	if(push(k, d, nil, ZR, 0) < 0)
		return -1;
	k->hover = nil;
	if(k->root != nil && Dx(k->root->r) > 0)
		placedialog(k, d);
	k->focus = firstfocus(d);
	return 0;
}

Knode*
kdialogscope(Kit *k)
{
	int i;

	for(i=k->nopen-1; i>=0; i--)
		if(isa(k->open[i], "dialog"))
			return k->open[i];
	return nil;
}

/* the deepest element at p, whether or not it takes the pointer */
static Knode*
deepest(Knode *n, Point p)
{
	Knode *c, *d;

	if(n == nil || n->hidden || !ptinrect(p, n->r))
		return nil;
	if(!(n->class->flags & Kpopup))
		for(c=n->child; c!=nil; c=c->next)
			if((d = deepest(c, p)) != nil)
				return d;
	return n;
}

Knode*
kcontextat(Kit *k, Point p)
{
	Knode *n, *scope;
	char *v;

	scope = kdialogscope(k);
	if(scope == nil)
		scope = k->root;
	for(n=deepest(scope, p); n!=nil; n=n->parent)
		if((v = kattr(n, "context")) != nil && !n->disabled)
			return koverlay(k, v, "menu");
	return nil;
}

/* menus and dialogs move with the window */
void
kpopuplayout(Kit *k)
{
	int i;

	for(i=0; i<k->nopen; i++)
		if(isa(k->open[i], "menu"))
			placemenu(k, i);
		else
			placedialog(k, k->open[i]);
}

void
kpopupdraw(Kit *k, Image *dst)
{
	Ktheme *t;
	Knode *n, *c;
	int i, rad;

	t = k->theme;
	for(i=0; i<k->nopen; i++){
		n = k->open[i];
		if(isa(n, "dialog")){
			if(scrim == nil)
				scrim = allocimage(display, Rect(0, 0, 1, 1), GREY8, 1, 0x6E6E6EFF);
			if(scrim != nil)
				draw(dst, k->root->r, display->black, scrim, ZP);
			kdrawnode(k, n, dst);
			continue;
		}
		rad = t->radius + 2;
		kshadow(dst, n->pop, rad, 12, 4, 120);
		kfill(dst, n->pop, rad, t->col[Cborder]);
		kfill(dst, insetrect(n->pop, 1), rad-1, t->col[Csurface]);
		for(c=n->child; c!=nil; c=c->next)
			kdrawnode(k, c, dst);
	}
}

/*
 * Input while something is open
 */

static Knode*
popuphit(Knode *m, Point p)
{
	Knode *c;

	if(!ptinrect(p, m->pop))
		return nil;
	for(c=m->child; c!=nil; c=c->next)
		if(!c->hidden && c->class->mouse != nil && ptinrect(p, c->r))
			return c;
	return m;
}

/* a button with menu= under p, in whatever takes input below the menus */
static Knode*
menubuttonat(Kit *k, Point p)
{
	Knode *scope, *n;

	scope = kdialogscope(k);
	if(scope == nil)
		scope = k->root;
	n = khit(k, scope, p);
	if(isa(n, "button") && kattr(n, "menu") != nil && !n->disabled)
		return n;
	return nil;
}

static void
choose(Kit *k, Knode *it)
{
	if(kattr(it, "check") != nil)
		it->value = !it->value;
	closemenus(k);
	kemit(k, it, Kclick);
}

static void
opensub(Kit *k, int level, Knode *sub)
{
	if(level+1 < k->nopen && k->open[level+1] == sub)
		return;
	if(level+1 < k->nopen)
		kclosenode(k, k->open[level+1]);
	kmenuopenat(k, sub, sub->r, Sright, nil);
}

int
kpopupmouse(Kit *k, Mouse *mp)
{
	Knode *h, *top, *d, *b;
	Mouse m;
	int base, i, lv, pressed, released, changed;

	m = *mp;
	pressed = (m.buttons & 5) && !(k->buttons & 5);
	released = !(m.buttons & 5) && (k->buttons & 5);
	base = firstmenu(k);
	if(base < 0){
		/* only dialogs: the top one takes the input, and a press outside it dismisses it */
		d = k->open[k->nopen-1];
		if(pressed && !ptinrect(m.xy, d->r)){
			if(!kattrint(d, "persistent", 0))
				kclosenode(k, d);
			k->buttons = m.buttons;
			return 1;
		}
		return kbasemouse(k, d, m);
	}

	h = nil;
	lv = -1;
	for(i=k->nopen-1; i>=base; i--)
		if((h = popuphit(k->open[i], m.xy)) != nil){
			lv = i;
			break;
		}
	changed = 0;
	if(h != nil){
		top = k->open[lv];
		if(h == top || !choosable(h)){
			/* a gap, divider, label or disabled row: nothing highlighted, unless it leads to the open submenu */
			if(lv == k->nopen-1 && top->hot != -1){
				top->hot = -1;
				changed = 1;
			}
		}else{
			i = childindex(h);
			if(top->hot != i){
				top->hot = i;
				changed = 1;
			}
			if(isa(h, "menu"))
				opensub(k, lv, h);
			else if(lv+1 < k->nopen)
				kclosenode(k, k->open[lv+1]);
			if(released && isa(h, "item")){
				k->buttons = m.buttons;
				choose(k, h);
				return 1;
			}
		}
		k->buttons = m.buttons;
		USED(changed);
		return 1;
	}

	b = menubuttonat(k, m.xy);
	if(pressed){
		/* a press outside the menus closes them; on another menu button it opens that one instead */
		if(b != nil && b != k->opener[base])
			kmenubutton(k, b);
		else
			closemenus(k);
		k->buttons = m.buttons;
		return 1;
	}
	/* a row of menu buttons acts as a menu bar: sliding along it switches menus */
	if(b != nil && k->opener[base] != nil && b != k->opener[base] && b->parent == k->opener[base]->parent){
		kmenubutton(k, b);
		changed = 1;
	}
	top = k->open[k->nopen-1];
	if(top->hot != -1 && !(m.buttons & 5)){
		top->hot = -1;
		changed = 1;
	}
	k->buttons = m.buttons;
	return changed;
}

static void
movehot(Knode *m, int dir)
{
	Knode *c;
	int i, n, tries;

	n = 0;
	for(c=m->child; c!=nil; c=c->next)
		n++;
	if(n == 0)
		return;
	i = m->hot;
	if(i < 0)
		i = dir > 0 ? -1 : n;
	for(tries=0; tries<n; tries++){
		i = (i + dir + n) % n;
		if(choosable(nthchild(m, i))){
			m->hot = i;
			return;
		}
	}
}

/* keys while a menu is open: arrows move, Enter chooses, Esc and Left back out */
int
kpopupkey(Kit *k, Rune r)
{
	Knode *top, *h;
	int lv;

	lv = k->nopen-1;
	top = k->open[lv];
	h = nthchild(top, top->hot);
	switch(r){
	case Kdown:
		movehot(top, 1);
		break;
	case Kup:
		movehot(top, -1);
		break;
	case Kright:
	case '\n':
	case ' ':
		if(h != nil && choosable(h) && isa(h, "menu")){
			opensub(k, lv, h);
			movehot(h, 1);
		}else if(h != nil && choosable(h) && r != Kright)
			choose(k, h);
		break;
	case Kleft:
		if(lv > firstmenu(k))
			kclosenode(k, top);
		break;
	case Kesc:
		kclosenode(k, top);
		break;
	}
	return 1;	/* a menu takes every key while it is open */
}

/* Enter in a dialog: the focused element first, then the default= button */
int
kdialogenter(Kit *k, Knode *d)
{
	Knode *f, *b;
	int used;

	f = k->focus;
	if(isa(f, "button"))
		return f->class->key(k, f, '\n');
	used = f != nil && f->class->key != nil && f->class->key(k, f, '\n');
	if(used && !(isa(f, "field") && f->fn == nil))
		return 1;
	b = finddefault(d);
	if(b != nil && !b->disabled)
		kemit(k, b, Kclick);
	return 1;
}

/* a ready-made dialog: a title, a line of text and buttons separated by | */
int
kalert(Kit *k, char *title, char *text, char *buttons, Khandler *fn, void *aux)
{
	Fmt f;
	char *s, *b, *bs[8], id[32];
	int i, nb, r;

	quotefmtinstall();
	if(buttons == nil || buttons[0] == 0)
		buttons = "OK";
	b = kstrdup(buttons);
	nb = getfields(b, bs, nelem(bs), 0, "|");
	fmtstrinit(&f);
	fmtprint(&f, "dialog id=kitalert title=%q\n", title != nil ? title : "");
	if(text != nil && text[0] != 0)
		fmtprint(&f, "\tlabel text=%q tone=muted\n", text);
	fmtprint(&f, "\trow\n\t\tspacer\n");
	for(i=0; i<nb; i++)
		fmtprint(&f, "\t\tbutton id=kitalert%d text=%q close=1%s\n", i, bs[i],
			i == nb-1 ? " variant=primary default=1" : "");
	s = fmtstrflush(&f);
	r = kitaddlayout(k, s);
	free(s);
	free(b);
	if(r < 0)
		return -1;
	for(i=0; i<nb; i++){
		snprint(id, sizeof id, "kitalert%d", i);
		kitbind(k, id, fn, aux);
	}
	return kdialogopen(k, "kitalert");
}

Kclass kitem = { "item", 0, iteminit, rowmeasure, nil, rowdraw, rowmouse, nil };
Kclass kmenu = { "menu", Kbox|Kpopup, nil, menumeasure, nil, rowdraw, rowmouse, nil };
Kclass kdialog = { "dialog", Kbox, nil, dialogmeasure, dialogarrange, dialogdraw, nil, nil };
