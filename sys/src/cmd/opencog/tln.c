/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Inference by tensor logic.
 *
 * Every atom has a weight: the numbers it holds under the key
 * (Predicate "weight") or, if it holds none, 1 for a link and 0 for a
 * node.  A link states something, and holds unless it is given a lesser
 * weight; a node only names something.  An atom that is not in the
 * space weighs 0.  So the links of one type are a tensor, indexed by
 * the atoms they join, and the weights of the atoms are a vector.
 *
 * A weight may be several numbers, its channels.  Weights are
 * multiplied, added and compared channel by channel, and a weight of
 * one number applies to every channel of another.
 *
 * A rule is an atom, (Rule head clause ...), read as a tensor equation:
 *	(Rule (Inheritance $x $z) (Inheritance $x $y) (Inheritance $y $z))
 * is Inheritance[x,z] = Inheritance[x,y] Inheritance[y,z].  For each
 * way of filling the variables so that every clause is an atom, the
 * weights of the clauses are multiplied; the products are summed over
 * the variables that the head leaves out; and the sum, kept between 0
 * and 1, is the weight of the head.  A clause that is just a variable
 * stands for the weight of the atom it is bound to, so
 *	(Rule $y $x (Implication $x $y))
 * is modus ponens: w[y] = w[x] Implication[x,y].
 *
 * (MaxRule head clause ...) takes, in place of the sum, the one product
 * whose last number is greatest.  With weights of a strength and a
 * confidence that is PLN: a conclusion has the product of the strengths
 * and of the confidences of its premises, and the best founded of
 * several conclusions is kept.
 *
 * Weights only rise: a head takes its new weight only if that exceeds
 * what it has, so repeated rounds approach a fixed point from below.
 */

#define	EPS	1e-9

enum {
	Sum,
	Max,
};

typedef struct Changed Changed;
struct Changed {
	Atom	**a;
	int	n;
};

typedef struct Rule Rule;
struct Rule {
	int	mode;
	Term	*head;
	Term	**link;		/* clauses that must be atoms of the space */
	int	nlink;
	Term	**bare;		/* clauses that are just a variable */
	int	nbare;
};

/* what one rule gives each head it derives, in order of first appearance */
typedef struct Pass Pass;
struct Pass {
	Rule	*r;
	Atom	**a;
	double	**w;
	int	*nw;
	int	*isnew;
	int	n;
};

static double one[] = { 1.0 };
static double zero[] = { 0.0 };

/* the weight of an atom; it is the atom's own and must not be changed */
static double*
weight(Space *sp, Atom *a, int *n)
{
	Atom *k;
	Val *v;

	k = findnode(sp, Tpredicate, Weight);
	if(k != nil && (v = getvalue(a, k)) != nil){
		*n = v->n;
		return v->v;
	}
	*n = 1;
	return a->name == nil ? one : zero;
}

static double*
newvec(int n)
{
	double *x;

	x = malloc(n * sizeof x[0]);
	if(x == nil)
		sysfatal("out of memory");
	return x;
}

/*
 * multiply (or, with add set, add) f into *w, channel by channel;
 * one number applies to every channel.  0 if the lengths differ.
 */
static int
combine(double **w, int *n, double *f, int nf, int add)
{
	double *x;
	int i;

	if(nf != 1 && *n == 1){
		x = newvec(nf);
		for(i = 0; i < nf; i++)
			x[i] = (*w)[0];
		free(*w);
		*w = x;
		*n = nf;
	}
	if(nf != 1 && nf != *n)
		return 0;
	for(i = 0; i < *n; i++){
		if(add)
			(*w)[i] += f[nf == 1 ? 0 : i];
		else
			(*w)[i] *= f[nf == 1 ? 0 : i];
	}
	return 1;
}

static void
freerule(Rule *r)
{
	int i;

	freeterm(r->head);
	for(i = 0; i < r->nlink; i++)
		freeterm(r->link[i]);
	for(i = 0; i < r->nbare; i++)
		freeterm(r->bare[i]);
	free(r->link);
	free(r->bare);
}

/* prepare the rule an atom states, checking that it can be applied */
static char*
compile(Atom *a, Rule *r)
{
	Match m;
	Term *t;
	char *e;
	int i;

	memset(r, 0, sizeof *r);
	r->mode = a->type == Tmaxrule ? Max : Sum;
	if(a->nout < 2)
		return "a rule needs a head and a body";
	r->link = mallocz(a->nout * sizeof r->link[0], 1);
	r->bare = mallocz(a->nout * sizeof r->bare[0], 1);
	if(r->link == nil || r->bare == nil)
		sysfatal("out of memory");
	r->head = toterm(a->out[0]);
	for(i = 1; i < a->nout; i++){
		t = toterm(a->out[i]);
		if(t->type == Tvariable && t->name != nil)
			r->bare[r->nbare++] = t;
		else
			r->link[r->nlink++] = t;
	}
	if(r->nlink == 0)
		return "a rule needs a clause that is not a variable";
	memset(&m, 0, sizeof m);
	for(i = 0; i < r->nlink; i++)
		if((e = matchvars(&m, r->link[i], 1)) != nil)
			return e;
	for(i = 0; i < r->nbare; i++)
		if((e = matchvars(&m, r->bare[i], 0)) != nil)
			return e;
	return matchvars(&m, r->head, 0);
}

/*
 * one solution of the body: give its product to its head.
 * a solution whose weights differ in length is passed over, and so
 * is one that supports nothing: all zeros or, for a MaxRule, a last
 * number of zero.
 */
static void
derive(Match *m)
{
	Pass *p;
	Atom *a;
	double *w, *f;
	int i, n, nf, natoms, any;

	p = m->aux;
	n = 1;
	w = newvec(1);
	w[0] = 1.0;
	for(i = 0; i < m->nclause; i++){
		f = weight(m->sp, m->found[i], &nf);
		if(!combine(&w, &n, f, nf, 0)){
			free(w);
			return;
		}
	}
	for(i = 0; i < p->r->nbare; i++){
		f = weight(m->sp, matchinst(m, p->r->bare[i]), &nf);
		if(!combine(&w, &n, f, nf, 0)){
			free(w);
			return;
		}
	}
	any = 0;
	for(i = 0; i < n; i++)
		if(w[i] != 0)
			any = 1;
	if(p->r->mode == Max)
		any = w[n-1] != 0;
	if(!any){
		free(w);
		return;
	}
	natoms = m->sp->natoms;
	a = matchinst(m, p->r->head);
	for(i = 0; i < p->n; i++)
		if(p->a[i] == a){
			if(p->r->mode == Sum)
				combine(&p->w[i], &p->nw[i], w, n, 1);
			else if(w[n-1] > p->w[i][p->nw[i]-1]){
				free(p->w[i]);
				p->w[i] = w;
				p->nw[i] = n;
				return;
			}
			free(w);
			return;
		}
	if(p->n % 64 == 0){
		p->a = realloc(p->a, (p->n + 64) * sizeof p->a[0]);
		p->w = realloc(p->w, (p->n + 64) * sizeof p->w[0]);
		p->nw = realloc(p->nw, (p->n + 64) * sizeof p->nw[0]);
		p->isnew = realloc(p->isnew, (p->n + 64) * sizeof p->isnew[0]);
		if(p->a == nil || p->w == nil || p->nw == nil || p->isnew == nil)
			sysfatal("out of memory");
	}
	p->a[p->n] = a;
	p->w[p->n] = w;
	p->nw[p->n] = n;
	p->isnew[p->n++] = m->sp->natoms > natoms;
}

static void
changed(Changed *ch, Atom *a)
{
	int i;

	for(i = 0; i < ch->n; i++)
		if(ch->a[i] == a)
			return;
	if(ch->n % 64 == 0){
		ch->a = realloc(ch->a, (ch->n + 64) * sizeof ch->a[0]);
		if(ch->a == nil)
			sysfatal("out of memory");
	}
	ch->a[ch->n++] = a;
}

/*
 * the weight a head is to have, given what it has (c) and what a rule
 * gives it (w, which is replaced); 0 if it is to keep what it has.
 * a Rule raises each channel that it exceeds; a MaxRule replaces the
 * weight if its last number is exceeded.
 */
static int
lift(int mode, double **w, int *n, double *c, int nc)
{
	double *x, wj, cj;
	int j, m, set;

	if(mode == Max)
		return (*w)[*n-1] > c[nc-1] + EPS;
	if(*n != 1 && nc != 1 && *n != nc)
		return 0;
	m = *n > nc ? *n : nc;
	x = newvec(m);
	set = 0;
	for(j = 0; j < m; j++){
		wj = (*w)[*n == 1 ? 0 : j];
		cj = c[nc == 1 ? 0 : j];
		if(wj > cj + EPS){
			x[j] = wj;
			set = 1;
		}else
			x[j] = cj;
	}
	free(*w);
	*w = x;
	*n = m;
	return set;
}

/* apply one rule to the atoms present; say whether a weight rose */
static int
apply(Space *sp, Rule *r, Changed *ch)
{
	Match m;
	Pass p;
	double *c;
	int i, j, nc, did;

	memset(&m, 0, sizeof m);
	memset(&p, 0, sizeof p);
	p.r = r;
	m.sp = sp;
	m.clause = r->link;
	m.nclause = r->nlink;
	m.each = derive;
	m.aux = &p;
	for(i = 0; i < r->nlink; i++)
		matchvars(&m, r->link[i], 1);
	matchrun(&m);
	did = 0;
	for(i = 0; i < p.n; i++){
		for(j = 0; j < p.nw[i]; j++){
			if(p.w[i][j] > 1)
				p.w[i][j] = 1;
			if(p.w[i][j] < 0)
				p.w[i][j] = 0;
		}
		c = weight(sp, p.a[i], &nc);
		/* a link just made would otherwise weigh 1 */
		if(p.isnew[i] || lift(r->mode, &p.w[i], &p.nw[i], c, nc)){
			setvalue(p.a[i], addnode(sp, Tpredicate, Weight), p.w[i], p.nw[i]);
			changed(ch, p.a[i]);
			did = 1;
		}
		free(p.w[i]);
	}
	free(p.a);
	free(p.w);
	free(p.nw);
	free(p.isnew);
	return did;
}

static int
isrule(Atom *a)
{
	return (a->type == Trule || a->type == Tmaxrule) && a->name == nil;
}

/* the rules, one a line */
void
rules(Space *sp, Buf *b)
{
	int i;

	for(i = 0; i < sp->natoms; i++)
		if(isrule(sp->atoms[i])){
			printatom(b, sp->atoms[i]);
			bufadd(b, "\n", 1);
		}
}

/* up to n rounds of every rule, stopping when a round changes nothing */
static char*
forward(Space *sp, int n, Buf *out)
{
	Changed ch;
	Rule *r;
	char *e;
	int i, nr, did;

	nr = 0;
	for(i = 0; i < sp->natoms; i++)
		if(isrule(sp->atoms[i]))
			nr++;
	r = mallocz((nr + 1) * sizeof r[0], 1);
	if(r == nil)
		sysfatal("out of memory");
	e = nil;
	nr = 0;
	for(i = 0; i < sp->natoms && e == nil; i++)
		if(isrule(sp->atoms[i]))
			e = compile(sp->atoms[i], &r[nr++]);
	memset(&ch, 0, sizeof ch);
	if(e == nil)
		while(n-- > 0){
			did = 0;
			for(i = 0; i < nr; i++)
				did |= apply(sp, &r[i], &ch);
			if(!did)
				break;
		}
	for(i = 0; i < ch.n; i++){
		printset(out, ch.a[i], findnode(sp, Tpredicate, Weight));
		bufadd(out, "\n", 1);
	}
	for(i = 0; i < nr; i++)
		freerule(&r[i]);
	free(r);
	free(ch.a);
	return e;
}

char*
tlnreq(Space *sp, char *cmd, Buf *out)
{
	char *p;
	int n;

	if(strncmp(cmd, "forward", 7) == 0 && (cmd[7] == 0 || cmd[7] == ' ')){
		p = skipws(cmd + 7);
		n = 1;
		if(*p != 0){
			n = strtol(p, &p, 10);
			if(*skipws(p) != 0 || n < 1)
				return "bad step count";
		}
		return forward(sp, n, out);
	}
	return "unknown request";
}
