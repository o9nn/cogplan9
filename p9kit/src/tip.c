/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Tooltips: tip='text' on any element, even a label or a disabled
 * button.  It shows after the pointer rests on the element for a
 * moment (kittick, which the main loop calls a few times a second),
 * and goes away when the pointer leaves, a button is pressed or a key
 * is typed.  Once one shows, moving to another element with a tip
 * shows that one at once.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Delay = 600*1000*1000 };	/* nanoseconds */

static Knode*
tipat(Kit *k, Point p)
{
	Knode *scope, *n;

	if(k->nopen > 0 && strcmp(k->open[k->nopen-1]->class->name, "menu") == 0)
		return nil;
	scope = kdialogscope(k);
	if(scope == nil)
		scope = k->root;
	for(n=kdeepest(scope, p); n!=nil; n=n->parent)
		if(kattr(n, "tip") != nil)
			return n;
	return nil;
}

/* 1 if the tooltip changed */
int
ktipmouse(Kit *k, Mouse *m)
{
	Knode *raw, *t, *was;
	int shown;

	raw = tipat(k, m->xy);
	if(m->buttons & 7)
		k->tipblock = raw;
	else if(raw != k->tipblock)
		k->tipblock = nil;
	t = raw == k->tipblock ? nil : raw;
	was = k->tip;
	shown = k->tipshown;
	if(t != k->tip){
		k->tip = t;
		k->tipsince = nsec();
		k->tipshown = shown && t != nil;
	}
	return shown != k->tipshown || (shown && was != k->tip);
}

int
kittick(Kit *k)
{
	Knode *n;

	if(k->tip != nil && !k->tipshown && nsec() - k->tipsince >= Delay){
		k->tipshown = 1;
		return 1;
	}
	/* a selection being dragged past the edge keeps scrolling while the pointer rests there */
	n = k->press;
	if(kistextarea(n) && n->hot < 0 && !k->chorded && (k->mouse.xy.y < n->r.min.y || k->mouse.xy.y >= n->r.max.y))
		return n->class->mouse(k, n, Mdrag, &k->mouse);
	return 0;
}

/* a key hides it until the pointer moves to something else */
int
ktiphide(Kit *k)
{
	if(!k->tipshown)
		return 0;
	k->tipblock = k->tip;
	k->tip = nil;
	k->tipshown = 0;
	return 1;
}

void
ktipdraw(Kit *k, Image *dst)
{
	Ktheme *t;
	Rectangle r, win, b;
	char *s;
	int w, h, x, y;

	if(!k->tipshown || k->tip == nil || k->tip->hidden || (s = kattr(k->tip, "tip")) == nil)
		return;
	t = k->theme;
	win = k->root->r;
	r = k->tip->r;
	w = ktextwidth(k, Fbody, s) + 2*kspace(k, 2);
	h = kfontheight(k, Fbody) + kspace(k, 2) + 2;
	x = (r.min.x + r.max.x)/2 - w/2;
	y = r.max.y + kspace(k, 1) + 2;
	if(y + h > win.max.y - kspace(k, 1))
		y = r.min.y - kspace(k, 1) - 2 - h;
	if(x + w > win.max.x - kspace(k, 1))
		x = win.max.x - kspace(k, 1) - w;
	if(x < win.min.x + kspace(k, 1))
		x = win.min.x + kspace(k, 1);
	b = Rect(x, y, x+w, y+h);
	kshadow(dst, b, 4, 6, 2, 90);
	kfill(dst, b, 4, t->col[Ctext]);
	ktext(k, dst, b, Fbody, t->col[Cbg], s, 'c');
}
