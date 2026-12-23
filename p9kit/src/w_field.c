/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/* field: one line of editable text; hint=, icon=, readonly=1 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Isize = 16 };

static void
measure(Kit *k, Knode *n)
{
	n->want = Pt(180, k->theme->control);
}

static Rectangle
textrect(Kit *k, Knode *n)
{
	Rectangle in;

	in = insetrect(n->r, 1);
	in.min.x += kspace(k, 2);
	in.max.x -= kspace(k, 2);
	if(kattr(n, "icon") != nil)
		in.min.x += Isize + kspace(k, 2);
	return in;
}

static void
drawfield(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle in, old, clip, s;
	char *hint, *icon;
	int rad, cx, fh, y, from, to;

	t = k->theme;
	rad = t->radius;
	kfill(dst, n->r, rad, t->col[k->focus == n ? Cprimary : Cborder]);
	kfill(dst, insetrect(n->r, k->focus == n ? 2 : 1), rad - (k->focus == n ? 2 : 1), t->col[n->disabled ? Csurface : Cfield]);
	icon = kattr(n, "icon");
	if(icon != nil)
		kicon(dst, Rect(n->r.min.x + kspace(k, 2) + 1, n->r.min.y + (Dy(n->r)-Isize)/2,
			n->r.min.x + kspace(k, 2) + 1 + Isize, n->r.min.y + (Dy(n->r)-Isize)/2 + Isize), icon, t->col[Cmuted]);
	in = textrect(k, n);
	if(n->text[0] == 0 && k->focus != n){
		hint = kattr(n, "hint");
		if(hint != nil)
			ktext(k, dst, in, Fbody, t->col[Cmuted], hint, 'l');
		return;
	}
	/* keep the cursor in view */
	cx = ktextnwidth(k, Fbody, n->text, n->cursor);
	if(cx - n->scroll > Dx(in) - 2)
		n->scroll = cx - (Dx(in) - 2);
	if(cx - n->scroll < 0)
		n->scroll = cx;
	if(n->scroll < 0)
		n->scroll = 0;
	fh = kfontheight(k, Fbody);
	y = in.min.y + (Dy(in) - fh)/2;
	old = dst->clipr;
	clip = in;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	string(dst, Pt(in.min.x - n->scroll, y), t->col[n->disabled ? Cmuted : Ctext], ZP, t->font[Fbody], n->text);
	kselrange(n, &from, &to);
	if(k->focus == n && from < to){
		s = Rect(in.min.x - n->scroll + ktextnwidth(k, Fbody, n->text, from), y,
			in.min.x - n->scroll + ktextnwidth(k, Fbody, n->text, to), y + fh);
		if(rectclip(&s, clip)){
			draw(dst, s, t->col[Cselect], nil, ZP);
			replclipr(dst, 0, s);
			string(dst, Pt(in.min.x - n->scroll, y), t->col[Conselect], ZP, t->font[Fbody], n->text);
			replclipr(dst, 0, clip);
		}
	}
	if(k->focus == n)
		draw(dst, Rect(in.min.x + cx - n->scroll, y, in.min.x + cx - n->scroll + 1, y + fh), t->col[Ctext], nil, ZP);
	replclipr(dst, 0, old);
}

int
kfieldoff(Kit *k, Knode *n, Point p)
{
	int i, x, w, pw;

	x = p.x - textrect(k, n).min.x + n->scroll;
	pw = 0;
	for(i=0; n->text[i] != 0; i = knextrune(n->text, i)){
		w = ktextnwidth(k, Fbody, n->text, knextrune(n->text, i));
		if(x < (pw + w)/2)
			break;
		pw = w;
	}
	return i;
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	if(what != Mdown && what != Mdrag)
		return 0;
	return keditmouse(k, n, what, m, kfieldoff(k, n, m->xy));
}

static int
key(Kit *k, Knode *n, Rune r)
{
	int len;

	len = strlen(n->text);
	switch(r){
	case '\n':
		kemit(k, n, Ksubmit);
		return 1;
	case Khome:
	case 0x01:	/* ^A */
		ksetsel(k, n, 0, 0);
		return 1;
	case Kend:
	case 0x05:	/* ^E */
		ksetsel(k, n, len, len);
		return 1;
	case 0x15:	/* ^U */
		if(len == 0 || kattrint(n, "readonly", 0))
			return 0;
		ksetsel(k, n, 0, len);
		return kinsert(k, n, "");
	}
	return keditkey(k, n, r) > 0;
}

Kclass kfield = { "field", Kfocusable|Kfillx, nil, measure, nil, drawfield, mouse, key };
