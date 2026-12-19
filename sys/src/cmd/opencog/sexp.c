#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Atoms are written as in OpenCog's Atomese:
 *	(Concept "cat")
 *	(Inheritance (Concept "cat") (Concept "animal") (stv 0.9 0.8))
 * A node has a type and a quoted name, a link a type and atoms.
 * Either may end with a truth value (stv strength confidence).
 * $x is short for (Variable "$x").
 */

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
	t->tv.s = 1.0;
	t->tv.c = 0.0;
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

/* the numbers of (stv s c), with p just after "stv" */
static int
gettv(char **pp, Tv *tv)
{
	char *p, *e;

	p = skipws(*pp);
	tv->s = strtod(p, &e);
	if(e == p)
		return -1;
	p = skipws(e);
	tv->c = strtod(p, &e);
	if(e == p)
		return -1;
	p = skipws(e);
	if(*p != ')')
		return -1;
	if(tv->s < 0 || tv->s > 1 || tv->c < 0 || tv->c > 1)
		return -1;
	*pp = p + 1;
	return 0;
}

/* an optional truth value and the closing parenthesis */
static int
tail(char **pp, Term *t)
{
	char *p;

	p = skipws(*pp);
	if(strncmp(p, "(stv", 4) == 0 && isdelim(p[4])){
		p += 4;
		if(gettv(&p, &t->tv) < 0)
			return -1;
		t->hastv = 1;
		p = skipws(p);
	}
	if(*p != ')')
		return -1;
	*pp = p + 1;
	return 0;
}

/*
 * parse one expression at *pp, leaving *pp after it.
 * returns nil if it is malformed (or incomplete).
 */
Term*
parse(char **pp)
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
	if(*p == '"'){
		t->name = quoted(&p);
		if(t->name == nil || tail(&p, t) < 0){
			freeterm(t);
			return nil;
		}
		*pp = p;
		return t;
	}
	for(;;){
		p = skipws(p);
		if(*p == ')' || (strncmp(p, "(stv", 4) == 0 && isdelim(p[4])))
			break;
		k = parse(&p);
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
	if(tail(&p, t) < 0){
		freeterm(t);
		return nil;
	}
	*pp = p;
	return t;
}

/* enter a term in the space; truth values given in the text are set */
Atom*
addterm(Space *sp, Term *t)
{
	Atom *a, **out;
	int i;

	if(t->name != nil)
		a = addnode(sp, t->type, t->name);
	else{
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
	}
	if(t->hastv)
		a->tv = t->tv;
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
printatom(Buf *b, Atom *a, int withtv)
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
			printatom(b, a->out[i], 0);
		}
	if(withtv && !isdefault(a->tv))
		bufprint(b, " (stv %.4f %.4f)", a->tv.s, a->tv.c);
	bufadd(b, ")", 1);
}
