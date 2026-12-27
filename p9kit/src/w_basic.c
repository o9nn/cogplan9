/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/* label, icon, divider, spacer */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static int
labelfont(Knode *n)
{
	if(kattris(n, "style", "title"))
		return Ftitle;
	if(kattris(n, "style", "bold"))
		return Fbold;
	return Fbody;
}

static int
toneinit(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	v = kattr(n, "tone");
	if(v != nil && kcolorindex(v) < 0){
		kseterror("line %d: tone=%s is not a colour token", n->line, v);
		return -1;
	}
	return 0;
}

static Image*
tone(Kit *k, Knode *n, int def)
{
	int i;

	i = kcolorindex(kattr(n, "tone"));
	return k->theme->col[i >= 0 ? i : def];
}

/*
 * A label with wrap=1 breaks its text to fit the width it is given.
 * n->hot is that width: it is found when the label is arranged, and
 * the layout runs again if the height then turns out different.
 */
enum { Wrapunits = 60 };	/* natural width, when the text is longer */

static int
wraps(Knode *n)
{
	return kattrint(n, "wrap", 0);
}

static int
labelinit(Kit *k, Knode *n)
{
	char *s;

	if(wraps(n)){
		s = kunescape(n->text);
		free(n->text);
		n->text = s;
	}
	return toneinit(k, n);
}

static int
wraph(Kit *k, Knode *n, int w)
{
	return kwrap(k, n, labelfont(n), w)->n*kfontheight(k, labelfont(n)) + 2;
}

static void
labelarrange(Kit *k, Knode *n)
{
	if(!wraps(n) || Dx(n->r) == n->hot)
		return;
	n->hot = Dx(n->r);
	if(n->fixh == 0 && wraph(k, n, n->hot) != n->want.y)
		k->again = k->relayout = 1;
}

static void
labelmeasure(Kit *k, Knode *n)
{
	Kwrap *w;
	int i, x, max;

	if(wraps(n)){
		max = 0;
		w = kwrap(k, n, labelfont(n), 1<<28);
		for(i=0; i<w->n; i++){
			x = kwrapx(k, labelfont(n), n->text, w->line[i].start, w->line[i].end);
			if(x > max)
				max = x;
		}
		if(max > kspace(k, Wrapunits))
			max = kspace(k, Wrapunits);
		n->want = Pt(max, wraph(k, n, n->hot > 0 ? n->hot : n->fixw > 0 ? n->fixw : max));
		return;
	}
	n->want = Pt(ktextwidth(k, labelfont(n), n->text), kfontheight(k, labelfont(n)) + 2);
}

static void
labeldraw(Kit *k, Knode *n, Image *dst)
{
	Kwrap *w;
	Point p;
	char *v;
	int al, i, x, fh;

	v = kattr(n, "align");
	al = 'l';
	if(v != nil && (v[0] == 'c' || v[0] == 'r'))
		al = v[0];
	if(wraps(n)){
		w = kwrap(k, n, labelfont(n), Dx(n->r));
		fh = kfontheight(k, labelfont(n));
		for(i=0; i<w->n; i++){
			x = al == 'l' ? 0 : Dx(n->r) - kwrapx(k, labelfont(n), n->text, w->line[i].start, w->line[i].end);
			p = Pt(n->r.min.x + (al == 'c' ? x/2 : x), n->r.min.y + 1 + i*fh);
			kwrapdraw(k, dst, p, labelfont(n), tone(k, n, Ctext), n->text, w->line[i].start, w->line[i].end);
		}
		return;
	}
	ktext(k, dst, n->r, labelfont(n), tone(k, n, Ctext), n->text, al);
}

static int
iconinit(Kit *k, Knode *n)
{
	if(kattr(n, "icon") == nil){
		kseterror("line %d: an icon element needs icon=<name>", n->line);
		return -1;
	}
	return toneinit(k, n);
}

static void
iconmeasure(Kit *k, Knode *n)
{
	int s;

	USED(k);
	s = kattrint(n, "size", 18);
	n->want = Pt(s, s);
}

static void
icondraw(Kit *k, Knode *n, Image *dst)
{
	kicon(dst, n->r, kattr(n, "icon"), tone(k, n, Ctext));
}

static void
dividermeasure(Kit *k, Knode *n)
{
	USED(k);
	n->want = Pt(1, 1);
}

static void
dividerdraw(Kit *k, Knode *n, Image *dst)
{
	draw(dst, n->r, k->theme->col[Cborder], nil, ZP);
}

static int
spacerinit(Kit *k, Knode *n)
{
	USED(k);
	if(kattr(n, "grow") == nil && n->fixw == 0 && n->fixh == 0)
		n->grow = 1;
	return 0;
}

Kclass klabel = { "label", Kfillx, labelinit, labelmeasure, labelarrange, labeldraw, nil, nil };
Kclass kiconclass = { "icon", 0, iconinit, iconmeasure, nil, icondraw, nil, nil };
Kclass kdivider = { "divider", Kfillx|Kfilly, nil, dividermeasure, nil, dividerdraw, nil, nil };
Kclass kspacer = { "spacer", 0, spacerinit, nil, nil, nil, nil, nil };
