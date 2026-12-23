/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * scroll: a column whose contents may be taller than the space it is
 * given; the wheel, the bar on its right and Tab move through it.
 * Its natural height is small, so give it room with h= or grow=1.
 * value= is where it starts, in pixels from the top.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Minthumb = 24, Step = 48, Natural = 20 };

static int
padx(Kit *k, Knode *n)
{
	return n->padx >= 0 ? n->padx : 0;
	USED(k);
}

static int
pady(Kit *k, Knode *n)
{
	return n->pady >= 0 ? n->pady : 0;
	USED(k);
}

static int
gap(Kit *k, Knode *n)
{
	return n->gap >= 0 ? n->gap : kspace(k, 2);
}

/* the whole contents' height, and how far it can scroll */
static int
contenth(Kit *k, Knode *n)
{
	Knode *c;
	int h, cnt;

	h = cnt = 0;
	for(c=n->child; c!=nil; c=c->next)
		if(!c->hidden){
			h += c->want.y;
			cnt++;
		}
	if(cnt > 1)
		h += gap(k, n)*(cnt-1);
	return h + 2*pady(k, n);
}

static int
maxscroll(Kit *k, Knode *n)
{
	int m;

	m = contenth(k, n) - Dy(n->r);
	return m > 0 ? m : 0;
}

static void
clampscroll(Kit *k, Knode *n)
{
	int m;

	m = maxscroll(k, n);
	if(n->scroll > m)
		n->scroll = m;
	if(n->scroll < 0)
		n->scroll = 0;
}

static int
init(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	v = kattr(n, "bg");
	if(v != nil && kcolorindex(v) < 0){
		kseterror("line %d: bg=%s is not a colour token", n->line, v);
		return -1;
	}
	n->scroll = n->value;
	return 0;
}

static void
measure(Kit *k, Knode *n)
{
	Knode *c;
	int w, h;

	w = 0;
	for(c=n->child; c!=nil; c=c->next)
		if(!c->hidden && c->want.x > w)
			w = c->want.x;
	h = contenth(k, n);
	if(h > kspace(k, Natural))
		h = kspace(k, Natural);
	n->want = Pt(w + 2*padx(k, n) + Gutter, h);
}

static void
arrange(Kit *k, Knode *n)
{
	Knode *c;
	int over, x, y, w, cw;

	clampscroll(k, n);
	over = maxscroll(k, n) > 0;
	x = n->r.min.x + padx(k, n);
	w = Dx(n->r) - 2*padx(k, n) - (over ? Gutter : 0);
	y = n->r.min.y + pady(k, n) - n->scroll;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		cw = (c->class->flags & Kfillx) && c->fixw == 0 ? w : c->want.x;
		if(cw > w)
			cw = w;
		c->r = Rect(x, y, x+cw, y+c->want.y);
		if(c->class->arrange != nil)
			c->class->arrange(k, c);
		y += c->want.y + gap(k, n);
	}
}

/* the bar inside r's right edge, and the part of it that stands for what shows */
Rectangle
kbartrack(Rectangle r)
{
	int x;

	x = r.max.x - Gutter + (Gutter-Bar)/2;
	return Rect(x, r.min.y + 2, x+Bar, r.max.y - 2);
}

Rectangle
kbarthumb(Rectangle r, int content, int scroll)
{
	Rectangle t;
	int th, ty, m;

	t = kbartrack(r);
	m = content - Dy(r);
	th = content > 0 ? Dy(t)*Dy(r)/content : Dy(t);
	if(th < Minthumb)
		th = Minthumb;
	if(th > Dy(t))
		th = Dy(t);
	ty = t.min.y + (m > 0 ? (Dy(t)-th)*scroll/m : 0);
	return Rect(t.min.x, ty, t.max.x, ty+th);
}

static Rectangle
thumb(Kit *k, Knode *n)
{
	return kbarthumb(n->r, contenth(k, n), n->scroll);
}

static void
scrolldraw(Kit *k, Knode *n, Image *dst)
{
	int busy;

	kboxdraw(k, n, dst);
	if(maxscroll(k, n) == 0)
		return;
	busy = k->press == n || k->hover == n;
	kfill(dst, thumb(k, n), Bar/2, k->theme->col[busy ? Cmuted : Cborder]);
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	Rectangle th;
	int old, room;

	old = n->scroll;
	th = thumb(k, n);
	switch(what){
	case Mwheel:
		n->scroll += (m->buttons & 8) ? -Step : Step;
		break;
	case Mdown:
		n->cursor = -1;
		if(maxscroll(k, n) == 0 || m->xy.x < n->r.max.x - Gutter)
			return 0;
		if(ptinrect(m->xy, th))
			n->cursor = m->xy.y - th.min.y;	/* where the thumb was grabbed */
		else
			n->scroll += (m->xy.y < th.min.y ? -1 : 1)*(Dy(n->r) - Step);
		break;
	case Mdrag:
		room = Dy(kbartrack(n->r)) - Dy(th);
		if(n->cursor < 0 || room <= 0)
			return 0;
		n->scroll = (m->xy.y - n->cursor - kbartrack(n->r).min.y)*maxscroll(k, n)/room;
		break;
	case Mup:
		n->cursor = -1;
		return 1;
	default:
		return 0;
	}
	clampscroll(k, n);
	if(n->scroll == old)
		return 0;
	k->relayout = 1;
	return 1;
}

/* move every scroll around n so that n shows */
void
kscrollto(Kit *k, Knode *n)
{
	Knode *s;
	Rectangle r;
	int old, d;

	if(n == nil)
		return;
	r = n->r;
	for(s=n->parent; s!=nil; s=s->parent){
		if(strcmp(s->class->name, "scroll") != 0)
			continue;
		old = s->scroll;
		if(r.min.y < s->r.min.y + pady(k, s) || Dy(r) > Dy(s->r))
			s->scroll -= s->r.min.y + pady(k, s) - r.min.y;
		else if(r.max.y > s->r.max.y - pady(k, s))
			s->scroll += r.max.y - (s->r.max.y - pady(k, s));
		clampscroll(k, s);
		d = s->scroll - old;
		r = rectaddpt(r, Pt(0, -d));
		if(d != 0)
			k->relayout = 1;
	}
}

Kclass kscroll = { "scroll", Kbox|Kfillx|Kfilly|Kwheel, init, measure, arrange, scrolldraw, mouse, nil };
