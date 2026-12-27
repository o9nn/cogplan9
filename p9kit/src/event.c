/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/* input: which element the pointer is on, presses, keyboard focus */
#include <u.h>
#include <libc.h>
#include <ctype.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

Knode*
khit(Kit *k, Knode *n, Point p)
{
	Knode *c, *h, *best;

	if(n == nil || n->hidden || !ptinrect(p, n->r))
		return nil;
	best = nil;
	for(c=n->child; c!=nil; c=c->next)
		if((h = khit(k, c, p)) != nil)
			best = h;
	if(best != nil)
		return best;
	if(n->class->mouse != nil && !n->disabled)
		return n;
	return nil;
}

/* the pointer, for the elements under scope: the main element, or the dialog on top */
int
kbasemouse(Kit *k, Knode *scope, Mouse m)
{
	Knode *h, *p, *menu, *w;
	int changed, new;

	/* Plan 9's chords: with button 1 held in text, 2 cuts and 3 pastes */
	if(!(m.buttons & 1))
		k->chorded = 0;
	else if((k->buttons & 1) && keditable(k->press)){
		new = m.buttons & ~k->buttons & 6;
		if(new != 0){
			k->chorded = 1;
			k->buttons = m.buttons;
			if(new & 2)
				kcut(k, k->press);
			else
				kpaste(k, k->press);
			return 1;
		}
		if(k->chorded){
			k->buttons = m.buttons;
			return 0;
		}
	}
	if((m.buttons & 4) && !(k->buttons & 4) && (menu = kcontextat(k, m.xy)) != nil){
		if(menu == k->editmenu)
			keditmenuprep(k, kdeepest(scope, m.xy), m.xy);
		kmenuopenat(k, menu, Rpt(m.xy, m.xy), Spoint, nil);
		k->buttons = m.buttons;
		return 1;
	}
	changed = 0;
	h = khit(k, scope, m.xy);
	if(h != k->hover){
		if(k->hover != nil)
			k->hover->class->mouse(k, k->hover, Mleave, &m);
		k->hover = h;
		changed = 1;
	}
	if(m.buttons & (8|16)){
		/* the wheel goes to the nearest list or scroll that can still move */
		for(w=kdeepest(scope, m.xy); w!=nil; w=w->parent)
			if((w->class->flags & Kwheel) && !w->disabled && w->class->mouse(k, w, Mwheel, &m)){
				changed = 1;
				break;
			}
	}else if(h != nil && k->press == nil)
		changed |= h->class->mouse(k, h, Mmove, &m);
	if((m.buttons & 1) && !(k->buttons & 1)){
		k->press = h;
		k->focusring = 0;
		k->focus = h != nil && (h->class->flags & Kfocusable) ? h : nil;
		if(h != nil)
			h->class->mouse(k, h, Mdown, &m);
		changed = 1;
	}else if((m.buttons & 1) && k->press != nil)
		changed |= k->press->class->mouse(k, k->press, Mdrag, &m);
	else if(!(m.buttons & 1) && (k->buttons & 1)){
		p = k->press;
		k->press = nil;
		if(p != nil)
			p->class->mouse(k, p, Mup, &m);
		changed = 1;
	}
	k->buttons = m.buttons;
	return changed;
}

/* the deepest element at p, whether or not it takes the pointer */
Knode*
kdeepest(Knode *n, Point p)
{
	Knode *c, *d, *best;

	if(n == nil || n->hidden || !ptinrect(p, n->r))
		return nil;
	best = nil;
	if(!(n->class->flags & Kpopup))
		for(c=n->child; c!=nil; c=c->next)
			if((d = kdeepest(c, p)) != nil)
				best = d;
	return best != nil ? best : n;
}

int
kitmouse(Kit *k, Mouse m)
{
	int tip;

	/* plan9port reports a press with Shift held as button 1 moved up five places */
	if(m.buttons & (1<<5)){
		m.buttons = (m.buttons & ~(1<<5)) | 1;
		k->extend = 1;
	}else if(!(m.buttons & 1))
		k->extend = 0;
	k->mouse = m;
	tip = ktipmouse(k, &m);
	if(k->nopen > 0)
		return kpopupmouse(k, &m) | tip;
	return kbasemouse(k, k->root, m) | tip;
}

static void
collect(Knode *n, Knode **v, int *nv, int max)
{
	Knode *c;

	if(n->hidden)
		return;
	if((n->class->flags & Kfocusable) && !n->disabled && *nv < max)
		v[(*nv)++] = n;
	for(c=n->child; c!=nil; c=c->next)
		collect(c, v, nv, max);
}

static int keyin(Kit*, Rune);

int
kitkey(Kit *k, Rune r)
{
	int hid, used;

	hid = ktiphide(k);
	used = keyin(k, r);
	return used | hid;
}

static int
keyin(Kit *k, Rune r)
{
	Knode *v[256], *scope, *top;
	int i, nv;

	scope = k->root;
	if(k->nopen > 0){
		top = k->open[k->nopen-1];
		if(strcmp(top->class->name, "menu") == 0)
			return kpopupkey(k, r);
		/* a dialog keeps the keyboard to itself */
		scope = top;
		if(r == Kesc){
			if(!kattrint(top, "persistent", 0))
				kclosenode(k, top);
			return 1;
		}
		if(r == '\n')
			return kdialogenter(k, top);
	}
	if(r == '\t'){
		nv = 0;
		collect(scope, v, &nv, nelem(v));
		if(nv == 0)
			return 0;
		for(i=0; i<nv; i++)
			if(v[i] == k->focus)
				break;
		k->focus = v[(i+1) % nv];
		if(i == nv)
			k->focus = v[0];
		k->focusring = 1;
		kscrollto(k, k->focus);
		return 1;
	}
	if(k->focus == nil || k->focus->class->key == nil)
		return 0;
	if(r == Kesc){
		k->focus = nil;
		return 1;
	}
	return k->focus->class->key(k, k->focus, r);
}

/* the colour for an element that reacts to the pointer */
Image*
kstatecol(Kit *k, Knode *n, int idle, int hover, int press)
{
	if(k->press == n && k->hover == n)
		return k->theme->col[press];
	if(k->hover == n && k->press == nil)
		return k->theme->col[hover];
	return k->theme->col[idle];
}
