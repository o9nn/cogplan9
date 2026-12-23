/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Attention allocation, after OpenCog's ECAN.
 * Attention is a currency: a fixed amount (Funds) is shared between
 * a central fund and the short-term importance (sti) of the atoms.
 * Stimulating an atom pays it from the fund, importance spreads
 * between an atom and its neighbours, and rent returns it to the fund.
 * The atoms with most importance are the attentional focus.
 */

int
totalsti(Space *sp)
{
	int i, n;

	n = 0;
	for(i = 0; i < sp->natoms; i++)
		n += sp->atoms[i]->sti;
	return n;
}

/*
 * every atom passes a fifth of its importance to its neighbours
 * (the atoms it links and the links that hold it), in equal whole
 * shares; all amounts are taken from the state before the round.
 */
static void
spread(Space *sp)
{
	Atom *a;
	int *delta, i, j, k, share;

	if(sp->natoms == 0)
		return;
	delta = mallocz(sp->natoms * sizeof delta[0], 1);
	if(delta == nil)
		sysfatal("out of memory");
	for(i = 0; i < sp->natoms; i++){
		a = sp->atoms[i];
		k = a->nout + a->nin;
		if(a->sti <= 0 || k == 0)
			continue;
		share = a->sti/5/k;
		if(share == 0)
			continue;
		for(j = 0; j < a->nout; j++)
			delta[a->out[j]->id] += share;
		for(j = 0; j < a->nin; j++)
			delta[a->in[j]->id] += share;
		delta[i] -= share*k;
	}
	for(i = 0; i < sp->natoms; i++)
		sp->atoms[i]->sti += delta[i];
	free(delta);
}

/* every atom with importance pays a tenth of it, at least 1, to the fund */
static void
rent(Space *sp)
{
	Atom *a;
	int i, r;

	for(i = 0; i < sp->natoms; i++){
		a = sp->atoms[i];
		if(a->sti <= 0)
			continue;
		r = a->sti/10;
		if(r == 0)
			r = 1;
		a->sti -= r;
		sp->funds += r;
	}
}

/* more important first; atoms of equal importance in order of creation */
static int
before(Atom *a, Atom *b)
{
	if(a->sti != b->sti)
		return a->sti > b->sti;
	return a->id < b->id;
}

static void
sort(Atom **v, int n)
{
	Atom *a;
	int gap, i, j;

	for(gap = n/2; gap > 0; gap /= 2)
		for(i = gap; i < n; i++){
			a = v[i];
			for(j = i; j >= gap && before(a, v[j-gap]); j -= gap)
				v[j] = v[j-gap];
			v[j] = a;
		}
}

/* the n most important atoms, most important first */
void
focus(Space *sp, int n, Buf *out)
{
	Atom **v;
	int i, nv;

	if(sp->natoms == 0)
		return;
	v = malloc(sp->natoms * sizeof v[0]);
	if(v == nil)
		sysfatal("out of memory");
	nv = 0;
	for(i = 0; i < sp->natoms; i++)
		if(sp->atoms[i]->sti > 0)
			v[nv++] = sp->atoms[i];
	sort(v, nv);
	for(i = 0; i < nv && i < n; i++){
		bufprint(out, "%d ", v[i]->sti);
		printatom(out, v[i]);
		bufadd(out, "\n", 1);
	}
	free(v);
}

char*
ecanreq(Space *sp, char *cmd, Buf *out)
{
	Term *t;
	Atom *a;
	char *p;
	int n;

	if(strncmp(cmd, "stimulate ", 10) == 0){
		p = cmd + 10;
		t = parse(&p);
		if(t == nil)
			return Esyntax;
		a = findterm(sp, t);
		freeterm(t);
		p = skipws(p);
		if(*p == 0)
			return "stimulate needs an amount";
		n = strtol(p, &p, 10);
		if(*skipws(p) != 0 || n < 1)
			return "bad amount";
		if(a == nil)
			return "no such atom";
		if(n > sp->funds)
			return "insufficient funds";
		sp->funds -= n;
		a->sti += n;
		bufprint(out, "%d ", a->sti);
		printatom(out, a);
		bufadd(out, "\n", 1);
		return nil;
	}
	if(strcmp(cmd, "spread") == 0){
		spread(sp);
		bufprint(out, "funds %d\n", sp->funds);
		return nil;
	}
	if(strcmp(cmd, "rent") == 0){
		rent(sp);
		bufprint(out, "funds %d\n", sp->funds);
		return nil;
	}
	if(strncmp(cmd, "focus", 5) == 0 && (cmd[5] == 0 || cmd[5] == ' ')){
		p = skipws(cmd + 5);
		n = Focus;
		if(*p != 0){
			n = strtol(p, &p, 10);
			if(*skipws(p) != 0 || n < 1)
				return "bad count";
		}
		focus(sp, n, out);
		return nil;
	}
	return "unknown request";
}
