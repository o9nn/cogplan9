/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

char Tvariable[] = "Variable";
char Tand[] = "And";
char Tbind[] = "Bind";
char Tsetvalue[] = "SetValue";
char Tfloatvalue[] = "FloatValue";
char Trule[] = "Rule";
char Tmaxrule[] = "MaxRule";
char Tpredicate[] = "Predicate";

/* the key under which tensor logic keeps the weight of an atom */
char Weight[] = "weight";

typedef struct Sym Sym;
struct Sym {
	char	*s;
	Sym	*next;
};

static Sym *symtab[1024];

static uint
strhash(char *s)
{
	uint h;

	h = 0;
	for(; *s; s++)
		h = h*31 + (uchar)*s;
	return h;
}

/*
 * type names are interned so that they can be compared as pointers.
 * the well-known types above are entered under their own addresses.
 */
char*
intern(char *s)
{
	static char *known[] = {
		Tvariable, Tand, Tbind, Tsetvalue, Tfloatvalue, Trule, Tmaxrule,
		Tpredicate,
	};
	static int inited;
	Sym *y;
	uint h;
	int i;

	if(!inited){
		inited = 1;
		for(i = 0; i < nelem(known); i++){
			h = strhash(known[i]) % nelem(symtab);
			y = malloc(sizeof *y);
			if(y == nil)
				sysfatal("out of memory");
			y->s = known[i];
			y->next = symtab[h];
			symtab[h] = y;
		}
	}
	h = strhash(s) % nelem(symtab);
	for(y = symtab[h]; y != nil; y = y->next)
		if(strcmp(y->s, s) == 0)
			return y->s;
	y = malloc(sizeof *y);
	if(y == nil || (y->s = strdup(s)) == nil)
		sysfatal("out of memory");
	y->next = symtab[h];
	symtab[h] = y;
	return y->s;
}

Space*
newspace(void)
{
	Space *sp;

	sp = mallocz(sizeof *sp, 1);
	if(sp == nil)
		sysfatal("out of memory");
	sp->funds = Funds;
	return sp;
}

void
clearspace(Space *sp)
{
	Atom *a;
	Val *v, *next;
	int i;

	for(i = 0; i < sp->natoms; i++){
		a = sp->atoms[i];
		for(v = a->vals; v != nil; v = next){
			next = v->next;
			free(v->v);
			free(v);
		}
		free(a->name);
		free(a->out);
		free(a->in);
		free(a);
	}
	free(sp->atoms);
	memset(sp, 0, sizeof *sp);
	sp->funds = Funds;
}

Val*
getvalue(Atom *a, Atom *key)
{
	Val *v;

	for(v = a->vals; v != nil; v = v->next)
		if(v->key == key)
			return v;
	return nil;
}

/* keep n numbers under key, in place of any there; none removes the key */
void
setvalue(Atom *a, Atom *key, double *num, int n)
{
	Val *v, **l;

	for(l = &a->vals; (v = *l) != nil; l = &v->next)
		if(v->key == key)
			break;
	if(n == 0){
		if(v != nil){
			*l = v->next;
			free(v->v);
			free(v);
		}
		return;
	}
	if(v == nil){
		v = mallocz(sizeof *v, 1);
		if(v == nil)
			sysfatal("out of memory");
		v->key = key;
		*l = v;
	}
	free(v->v);
	v->v = malloc(n * sizeof num[0]);
	if(v->v == nil)
		sysfatal("out of memory");
	memmove(v->v, num, n * sizeof num[0]);
	v->n = n;
}

static uint
nodehash(char *type, char *name)
{
	return (strhash(type)*131 + strhash(name)) % Nhash;
}

static uint
linkhash(char *type, Atom **out, int n)
{
	uint h;
	int i;

	h = strhash(type);
	for(i = 0; i < n; i++)
		h = h*131 + out[i]->id + 1;
	return h % Nhash;
}

static Atom*
newatom(Space *sp, char *type, uint h)
{
	Atom *a;

	a = mallocz(sizeof *a, 1);
	if(a == nil)
		sysfatal("out of memory");
	if(sp->natoms == sp->maxatoms){
		sp->maxatoms = sp->maxatoms ? sp->maxatoms*2 : 256;
		sp->atoms = realloc(sp->atoms, sp->maxatoms * sizeof sp->atoms[0]);
		if(sp->atoms == nil)
			sysfatal("out of memory");
	}
	a->id = sp->natoms;
	a->type = type;
	a->hash = sp->hash[h];
	sp->hash[h] = a;
	sp->atoms[sp->natoms++] = a;
	return a;
}

Atom*
findnode(Space *sp, char *type, char *name)
{
	Atom *a;

	for(a = sp->hash[nodehash(type, name)]; a != nil; a = a->hash)
		if(a->type == type && a->name != nil && strcmp(a->name, name) == 0)
			return a;
	return nil;
}

Atom*
findlink(Space *sp, char *type, Atom **out, int n)
{
	Atom *a;

	for(a = sp->hash[linkhash(type, out, n)]; a != nil; a = a->hash)
		if(a->type == type && a->name == nil && a->nout == n
		&& (n == 0 || memcmp(a->out, out, n * sizeof out[0]) == 0))
			return a;
	return nil;
}

/* an atom exists once: adding it again returns the one already there */
Atom*
addnode(Space *sp, char *type, char *name)
{
	Atom *a;

	a = findnode(sp, type, name);
	if(a != nil)
		return a;
	a = newatom(sp, type, nodehash(type, name));
	a->name = strdup(name);
	if(a->name == nil)
		sysfatal("out of memory");
	a->hasvar = type == Tvariable;
	return a;
}

Atom*
addlink(Space *sp, char *type, Atom **out, int n)
{
	Atom *a, *o;
	int i;

	a = findlink(sp, type, out, n);
	if(a != nil)
		return a;
	a = newatom(sp, type, linkhash(type, out, n));
	a->nout = n;
	if(n > 0){
		a->out = malloc(n * sizeof out[0]);
		if(a->out == nil)
			sysfatal("out of memory");
		memmove(a->out, out, n * sizeof out[0]);
	}
	for(i = 0; i < n; i++){
		o = out[i];
		if(o->hasvar)
			a->hasvar = 1;
		if(o->nin == o->maxin){
			o->maxin = o->maxin ? o->maxin*2 : 4;
			o->in = realloc(o->in, o->maxin * sizeof o->in[0]);
			if(o->in == nil)
				sysfatal("out of memory");
		}
		o->in[o->nin++] = a;
	}
	return a;
}
