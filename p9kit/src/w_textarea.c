/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * textarea: many lines of editable text, wrapped to its width;
 * hint=, lines=, readonly=1.  text= takes \n for a new line, or
 * @file to start with a file's contents.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Vpad = 6, Newline = 5 };	/* Newline: how wide a selected line end shows */

/* the starting text: nil with kiterror set if its file cannot be read */
char*
ktextinitial(Kit *k, Knode *n)
{
	char *v, *path, *s, *r, *w;

	v = kattr(n, "text");
	if(v == nil)
		return kstrdup("");
	if(v[0] != '@')
		return kunescape(v);
	if(k->dir != nil && v[1] != '/')
		path = smprint("%s/%s", k->dir, v+1);
	else
		path = kstrdup(v+1);
	s = kreadfile(path);
	if(s == nil)
		kseterror("line %d: cannot read %s", n->line, path);
	else{
		for(r=w=s; *r!=0; r++)
			if(*r != '\r')
				*w++ = *r;
		*w = 0;
	}
	free(path);
	return s;
}

static int
init(Kit *k, Knode *n)
{
	char *s;

	if(kattrint(n, "lines", 5) < 1){
		kseterror("line %d: lines must be 1 or more", n->line);
		return -1;
	}
	s = ktextinitial(k, n);
	if(s == nil)
		return -1;
	free(n->text);
	n->text = s;
	n->cursor = n->mark = 0;
	return 0;
}

static void
measure(Kit *k, Knode *n)
{
	n->want = Pt(240, kattrint(n, "lines", 5)*kfontheight(k, Fbody) + 2*Vpad + 2);
}

static Rectangle
textrect(Kit *k, Knode *n)
{
	Rectangle r;

	r = insetrect(n->r, 1);
	return Rect(r.min.x + kspace(k, 2), r.min.y + Vpad, r.max.x - Gutter, r.max.y - Vpad);
}

static Kwrap*
lines(Kit *k, Knode *n)
{
	return kwrap(k, n, Fbody, Dx(textrect(k, n)) - 1);	/* room for the cursor */
}

/* the height the bar stands for: the text and its margins */
static int
contenth(Kit *k, Knode *n)
{
	return lines(k, n)->n*kfontheight(k, Fbody) + 2*Vpad + 2;
}

static void
clampscroll(Kit *k, Knode *n)
{
	int m;

	m = contenth(k, n) - Dy(n->r);
	if(n->scroll > m)
		n->scroll = m;
	if(n->scroll < 0)
		n->scroll = 0;
}

/* scroll so that the cursor shows */
void
ktextreveal(Kit *k, Knode *n)
{
	int y, fh, h;

	h = Dy(textrect(k, n));
	if(h <= 0 || Dx(textrect(k, n)) <= 1)
		return;		/* not laid out yet */
	fh = kfontheight(k, Fbody);
	y = kwrapline(lines(k, n), n->cursor)*fh;
	if(y + fh > n->scroll + h)
		n->scroll = y + fh - h;
	if(y < n->scroll)
		n->scroll = y;
	clampscroll(k, n);
}

/* p may be outside: the nearest line, and the nearest place in it */
int
ktextoff(Kit *k, Knode *n, Point p)
{
	Rectangle in;
	Kwrap *w;
	int i, y;

	in = textrect(k, n);
	w = lines(k, n);
	y = p.y - in.min.y + n->scroll;
	i = y < 0 ? 0 : y/kfontheight(k, Fbody);
	if(i >= w->n)
		i = w->n - 1;
	return kwrapoff(k, Fbody, n->text, &w->line[i], p.x - in.min.x);
}

static void
textdraw(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle in, clip, old, s;
	Kwrap *w;
	Kline *l;
	Point p;
	Image *fg;
	char *hint;
	int i, rad, fh, from, to, x0, x1, focus, b;

	t = k->theme;
	rad = t->radius;
	focus = k->focus == n;
	b = focus ? 2 : 1;
	kfill(dst, n->r, rad, t->col[focus ? Cprimary : Cborder]);
	kfill(dst, insetrect(n->r, b), rad-b, t->col[n->disabled ? Csurface : Cfield]);
	in = textrect(k, n);
	fh = kfontheight(k, Fbody);
	if(n->text[0] == 0 && !focus){
		hint = kattr(n, "hint");
		if(hint != nil)
			ktext(k, dst, Rect(in.min.x, in.min.y, in.max.x, in.min.y+fh), Fbody, t->col[Cmuted], hint, 'l');
		return;
	}
	clampscroll(k, n);
	w = lines(k, n);
	kselrange(n, &from, &to);
	if(!focus)
		from = to = 0;
	fg = t->col[n->disabled ? Cmuted : Ctext];
	old = dst->clipr;
	clip = insetrect(n->r, b);
	clip.min.y += 1;
	clip.max.y -= 1;
	clip.max.x = in.max.x;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	for(i=n->scroll/fh; i<w->n; i++){
		p = Pt(in.min.x, in.min.y + i*fh - n->scroll);
		if(p.y >= clip.max.y)
			break;
		l = &w->line[i];
		kwrapdraw(k, dst, p, Fbody, fg, n->text, l->start, l->end);
		if(from < to && from <= l->end && to > l->start && !(l->soft && from == l->end)){
			x0 = kwrapx(k, Fbody, n->text, l->start, from > l->start ? from : l->start);
			x1 = kwrapx(k, Fbody, n->text, l->start, to < l->end ? to : l->end);
			if(to > l->end && !l->soft)
				x1 += Newline;
			s = Rect(p.x+x0, p.y, p.x+x1, p.y+fh);
			if(rectclip(&s, clip)){
				draw(dst, s, t->col[Cselect], nil, ZP);
				replclipr(dst, 0, s);
				kwrapdraw(k, dst, p, Fbody, t->col[Conselect], n->text, l->start, l->end);
				replclipr(dst, 0, clip);
			}
		}
	}
	if(focus){
		i = kwrapline(w, n->cursor);
		x0 = kwrapx(k, Fbody, n->text, w->line[i].start, n->cursor);
		if(x0 > Dx(in)-1)
			x0 = Dx(in)-1;	/* after spaces that hang over the edge */
		p = Pt(in.min.x+x0, in.min.y + i*fh - n->scroll);
		draw(dst, Rect(p.x, p.y, p.x+1, p.y+fh), t->col[Ctext], nil, ZP);
	}
	replclipr(dst, 0, old);
	if(contenth(k, n) > Dy(n->r))
		kfill(dst, kbarthumb(n->r, contenth(k, n), n->scroll), Bar/2,
			t->col[k->press == n && n->hot >= 0 ? Cmuted : Cborder]);
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	Rectangle th;
	int old, over, room, r;

	old = n->scroll;
	over = contenth(k, n) - Dy(n->r);
	th = kbarthumb(n->r, contenth(k, n), n->scroll);
	switch(what){
	case Mwheel:
		n->scroll += (m->buttons & 8 ? -3 : 3)*kfontheight(k, Fbody);
		break;
	case Mdown:
		n->hot = -1;
		if(over > 0 && m->xy.x >= n->r.max.x - Gutter){
			if(ptinrect(m->xy, Rect(n->r.max.x-Gutter, th.min.y, n->r.max.x, th.max.y))){
				n->hot = m->xy.y - th.min.y;	/* where the thumb was grabbed */
				return 1;
			}
			n->hot = 0;
			n->scroll += (m->xy.y < th.min.y ? -1 : 1)*(Dy(n->r) - 2*kfontheight(k, Fbody));
			clampscroll(k, n);
			n->hot = m->xy.y - kbarthumb(n->r, contenth(k, n), n->scroll).min.y;
			return 1;
		}
		return keditmouse(k, n, Mdown, m, ktextoff(k, n, m->xy));
	case Mdrag:
		if(n->hot < 0){
			r = keditmouse(k, n, Mdrag, m, ktextoff(k, n, m->xy));
			if(r)
				ktextreveal(k, n);
			return r;
		}
		room = Dy(kbartrack(n->r)) - Dy(th);
		if(room <= 0 || over <= 0)
			return 0;
		n->scroll = (m->xy.y - n->hot - kbartrack(n->r).min.y)*over/room;
		break;
	case Mup:
		n->hot = -1;
		return 1;
	default:
		return 0;
	}
	clampscroll(k, n);
	return n->scroll != old;
}

/* up or down by whole lines, keeping to the same column */
static void
moveline(Kit *k, Knode *n, int d)
{
	Kwrap *w;
	int i, x;

	w = lines(k, n);
	i = kwrapline(w, n->cursor);
	x = n->goal >= 0 ? n->goal : kwrapx(k, Fbody, n->text, w->line[i].start, n->cursor);
	i += d;
	if(i < 0)
		ksetsel(k, n, 0, 0);
	else if(i >= w->n)
		ksetsel(k, n, w->line[w->n-1].end, w->line[w->n-1].end);
	else{
		i = kwrapoff(k, Fbody, n->text, &w->line[i], x);
		ksetsel(k, n, i, i);
	}
	n->goal = x;
}

static int
key(Kit *k, Knode *n, Rune r)
{
	Kwrap *w;
	Kline *l;
	int i, page;

	w = lines(k, n);
	l = &w->line[kwrapline(w, n->cursor)];
	page = Dy(textrect(k, n))/kfontheight(k, Fbody) - 1;
	if(page < 1)
		page = 1;
	switch(r){
	case '\n':
		if(n->disabled || kattrint(n, "readonly", 0))
			return 0;
		return kinsert(k, n, "\n");
	case Kup:
		moveline(k, n, -1);
		return 1;
	case Kdown:
		moveline(k, n, 1);
		return 1;
	case Kpgup:
		moveline(k, n, -page);
		return 1;
	case Kpgdown:
		moveline(k, n, page);
		return 1;
	case Khome:
	case 0x01:	/* ^A */
		ksetsel(k, n, l->start, l->start);
		return 1;
	case Kend:
	case 0x05:	/* ^E */
		i = l->soft && l->end > l->start ? kprevrune(n->text, l->end) : l->end;
		ksetsel(k, n, i, i);
		return 1;
	case 0x15:	/* ^U: back to the start of the line */
		if(n->disabled || kattrint(n, "readonly", 0) || n->cursor == l->start)
			return 0;
		n->mark = l->start;
		return kinsert(k, n, "");
	}
	i = keditkey(k, n, r);
	return i > 0;
}

Kclass ktextarea = { "textarea", Kfocusable|Kfillx|Kfilly|Kwheel, init, measure, nil, textdraw, mouse, key };
