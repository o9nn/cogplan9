/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Atoms are written as in OpenCog's Atomese:
 *	(Concept "cat")
 *	(Inheritance (Concept "cat") (Concept "animal"))
 * A node has a type and a quoted name, a link a type and atoms.
 * $x is short for (Variable "$x").
 *
 * (SetValue atom key (FloatValue n ...)) is not an atom.  Where atoms
 * are added it keeps the numbers on atom under key, and stands for atom.
 */

enum {
	Maxnum	= 1000000000,	/* numbers are at most Maxnum*1e6 in size */
};

char Esyntax[] = "syntax error";


void
bufadd(Buf *b, char *s, int n)
{
	if(b->n + n + 1 > b->max){
		b->max = (b->n + n + 1) * 2;
		b->s = realloc(b->s, b->max);
		if(b->s == nil)
			sysfatal("out of memory");
	}
	memmove(b->s + b->n, s, n);
	b->n += n;
	b->s[b->n] = 0;
}

void
bufprint(Buf *b, char *fmt, ...)
{
	va_list arg;
	char *s;

	va_start(arg, fmt);
	s = vsmprint(fmt, arg);
	va_end(arg);
	if(s == nil)
		sysfatal("out of memory");
	bufadd(b, s, strlen(s));
	free(s);
}

void
bufreset(Buf *b)
{
	free(b->s);
	b->s = nil;
	b->n = 0;
	b->max = 0;
}

char*
skipws(char *p)
{
	while(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
		p++;
	return p;
}

static int
isdelim(int c)
{
	return c == 0 || c == ' ' || c == '\t' || c == '\n' || c == '\r'
		|| c == '(' || c == ')' || c == '"';
}

/* copy of the word at p; *pp is left after it */
static char*
word(char **pp)
{
	char *p, *s;
	int n;

	p = *pp;
	for(n = 0; !isdelim(p[n]); n++)
		;
	if(n == 0)
		return nil;
	s = malloc(n+1);
	if(s == nil)
		sysfatal("out of memory");
	memmove(s, p, n);
	s[n] = 0;
	*pp = p + n;
	return s;
}

static Term*
newterm(char *type, char *name)
{
	Term *t;

	t = mallocz(sizeof *t, 1);
	if(t == nil)
		sysfatal("out of memory");
	t->type = type;
	t->name = name;
	return t;
}

void
freeterm(Term *t)
{
	int i;

	if(t == nil)
		return;
	for(i = 0; i < t->nkid; i++)
		freeterm(t->kid[i]);
	free(t->kid);
	free(t->num);
	free(t->name);
	free(t);
}

/* "..." with \" and \\ */
static char*
quoted(char **pp)
{
	char *p, *s;
	int n;

	p = *pp + 1;
	s = malloc(strlen(p) + 1);
	if(s == nil)
		sysfatal("out of memory");
	for(n = 0; *p != '"'; p++){
		if(*p == 0){
			free(s);
			return nil;
		}
		if(*p == '\\' && (p[1] == '"' || p[1] == '\\'))
			p++;
		s[n++] = *p;
	}
	s[n] = 0;
	*pp = p + 1;
	return s;
}

/* a number: digits with an optional sign, point and exponent */
static int
getnum(char **pp, double *x)
{
	char *w, *p, *e;
	int ok;

	w = word(pp);
	if(w == nil)
		return -1;
	ok = 1;
	for(p = w; *p; p++)
		if(strchr("0123456789+-.eE", *p) == nil)
			ok = 0;
	*x = strtod(w, &e);
	if(e == w || *e != 0 || isNaN(*x)
	|| *x > Maxnum*1e6 || *x < -Maxnum*1e6)
		ok = 0;
	free(w);
	return ok ? 0 : -1;
}

/* the numbers of (FloatValue n ...) and its closing parenthesis */
static int
getnums(char **pp, Term *t)
{
	char *p;
	double x;

	p = *pp;
	for(;;){
		p = skipws(p);
		if(*p == ')')
			break;
		if(getnum(&p, &x) < 0)
			return -1;
		if(t->nnum % 8 == 0){
			t->num = realloc(t->num, (t->nnum + 8) * sizeof t->num[0]);
			if(t->num == nil)
				sysfatal("out of memory");
		}
		t->num[t->nnum++] = x;
	}
	*pp = p + 1;
	return 0;
}

/*
 * a value may appear only as the last part of a SetValue, and a
 * SetValue only by itself or as the rewrite of an outermost Bind.
 */
static int
wellformed(Term *t, int depth)
{
	Term *k;
	int i;

	for(i = 0; i < t->nkid; i++){
		k = t->kid[i];
		if(k->isval && !(t->type == Tsetvalue && i == 2))
			return 0;
		if(k->type == Tsetvalue && !(t->type == Tbind && i == 1 && depth == 0))
			return 0;
	}
	if(t->type == Tsetvalue)
		return t->nkid == 3 && t->kid[2]->isval
			&& !t->kid[0]->isval && !t->kid[1]->isval;
	return 1;
}

static Term*
parse1(char **pp, int depth)
{
	Term *t, *k;
	char *p, *w;

	p = skipws(*pp);
	if(*p == '$'){
		w = word(&p);
		if(w == nil)
			return nil;
		*pp = p;
		return newterm(Tvariable, w);
	}
	if(*p != '(')
		return nil;
	p = skipws(p + 1);
	w = word(&p);
	if(w == nil)
		return nil;
	t = newterm(intern(w), nil);
	free(w);
	p = skipws(p);
	if(t->type == Tfloatvalue){
		t->isval = 1;
		if(getnums(&p, t) < 0){
			freeterm(t);
			return nil;
		}
		*pp = p;
		return t;
	}
	if(*p == '"'){
		t->name = quoted(&p);
		if(t->name == nil || t->type == Tsetvalue || *(p = skipws(p)) != ')'){
			freeterm(t);
			return nil;
		}
		*pp = p + 1;
		return t;
	}
	for(;;){
		p = skipws(p);
		if(*p == ')')
			break;
		k = parse1(&p, depth + 1);
		if(k == nil){
			freeterm(t);
			return nil;
		}
		if(t->nkid % 8 == 0){
			t->kid = realloc(t->kid, (t->nkid + 8) * sizeof t->kid[0]);
			if(t->kid == nil)
				sysfatal("out of memory");
		}
		t->kid[t->nkid++] = k;
	}
	if(!wellformed(t, depth)){
		freeterm(t);
		return nil;
	}
	*pp = p + 1;
	return t;
}

/*
 * parse one expression at *pp, leaving *pp after it.
 * returns nil if it is malformed (or incomplete).
 */
Term*
parse(char **pp)
{
	Term *t;
	char *p;

	p = *pp;
	t = parse1(&p, 0);
	if(t == nil || t->isval){
		freeterm(t);
		return nil;
	}
	*pp = p;
	return t;
}

/* an atom as an expression, so that it can serve as a pattern */
Term*
toterm(Atom *a)
{
	Term *t;
	int i;

	t = newterm(a->type, nil);
	if(a->name != nil){
		t->name = strdup(a->name);
		if(t->name == nil)
			sysfatal("out of memory");
		return t;
	}
	if(a->nout > 0){
		t->kid = malloc(a->nout * sizeof t->kid[0]);
		if(t->kid == nil)
			sysfatal("out of memory");
	}
	for(i = 0; i < a->nout; i++)
		t->kid[i] = toterm(a->out[i]);
	t->nkid = a->nout;
	return t;
}

/* enter a term in the space; a SetValue sets its value */
Atom*
addterm(Space *sp, Term *t)
{
	Atom *a, **out;
	int i;

	if(t->name != nil)
		return addnode(sp, t->type, t->name);
	if(t->type == Tsetvalue){
		a = addterm(sp, t->kid[0]);
		setvalue(a, addterm(sp, t->kid[1]), t->kid[2]->num, t->kid[2]->nnum);
		return a;
	}
	out = nil;
	if(t->nkid > 0){
		out = malloc(t->nkid * sizeof out[0]);
		if(out == nil)
			sysfatal("out of memory");
	}
	for(i = 0; i < t->nkid; i++)
		out[i] = addterm(sp, t->kid[i]);
	a = addlink(sp, t->type, out, t->nkid);
	free(out);
	return a;
}

/* the atom a term denotes, if it is in the space */
Atom*
findterm(Space *sp, Term *t)
{
	Atom *a, **out;
	int i;

	if(t->name != nil)
		return findnode(sp, t->type, t->name);
	if(t->isval || t->type == Tsetvalue)
		return nil;
	out = nil;
	if(t->nkid > 0){
		out = malloc(t->nkid * sizeof out[0]);
		if(out == nil)
			sysfatal("out of memory");
	}
	for(i = 0; i < t->nkid; i++){
		out[i] = findterm(sp, t->kid[i]);
		if(out[i] == nil){
			free(out);
			return nil;
		}
	}
	a = findlink(sp, t->type, out, t->nkid);
	free(out);
	return a;
}

void
printatom(Buf *b, Atom *a)
{
	char *p;
	int i;

	bufprint(b, "(%s", a->type);
	if(a->name != nil){
		bufadd(b, " \"", 2);
		for(p = a->name; *p; p++){
			if(*p == '"' || *p == '\\')
				bufadd(b, "\\", 1);
			bufadd(b, p, 1);
		}
		bufadd(b, "\"", 1);
	}else
		for(i = 0; i < a->nout; i++){
			bufadd(b, " ", 1);
			printatom(b, a->out[i]);
		}
	bufadd(b, ")", 1);
}

/* a number to six places, without trailing zeros */
static void
printnum(Buf *b, double x)
{
	char s[64];
	int n;

	snprint(s, sizeof s, "%.6f", x);
	n = strlen(s);
	while(n > 0 && s[n-1] == '0')
		n--;
	if(n > 0 && s[n-1] == '.')
		n--;
	s[n] = 0;
	if(strcmp(s, "-0") == 0)
		strcpy(s, "0");
	bufadd(b, s, strlen(s));
}

/* the SetValue that gives a what it now has under key */
void
printset(Buf *b, Atom *a, Atom *key)
{
	Val *v;
	int i;

	bufprint(b, "(%s ", Tsetvalue);
	printatom(b, a);
	bufadd(b, " ", 1);
	printatom(b, key);
	bufprint(b, " (%s", Tfloatvalue);
	v = getvalue(a, key);
	if(v != nil)
		for(i = 0; i < v->n; i++){
			bufadd(b, " ", 1);
			printnum(b, v->v[i]);
		}
	bufadd(b, "))", 2);
}

/* every value of a, one SetValue a line */
void
printvalues(Buf *b, Atom *a)
{
	Val *v;

	for(v = a->vals; v != nil; v = v->next){
		printset(b, a, v->key);
		bufadd(b, "\n", 1);
	}
}
