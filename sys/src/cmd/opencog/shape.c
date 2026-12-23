/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * The shape of an expression, by Matula number.
 *
 * An expression is a rooted tree: a node is a leaf, and a link is the
 * parent of its parts.  The order of the parts is not counted.  A leaf
 * has number 1, and a tree whose root has subtrees numbered m1 ... mk
 * has p(m1) ... p(mk), the product of the m1'th to the mk'th primes.
 * Each number names exactly one unordered rooted tree, and the trees of
 * n vertices are the terms of order n in the expansion of the solution
 * of an ODE, so the numbers also index its elementary differentials.
 *
 * With its edges undirected the tree is a free tree.  Rooting it at
 * each vertex in turn gives the numbers of its rootings.  Vertices that
 * a symmetry of the free tree exchanges give the same number, so the
 * count of distinct numbers is the count of orbits of its vertices, and
 * the least of them stands for the free tree.
 */

enum {
	Maxvert	= 1000,		/* most vertices an expression may have */
	Maxprime	= 100000,	/* most primes used */
	Sieve	= 1299710,	/* the 100000th prime is 1299709 */
};

#define	Bigmax	((uvlong)0x7FFFFFFFFFFFFFFFULL)

typedef struct Shape Shape;
struct Shape {
	int	n;
	int	par[Maxvert];
	int	kid[Maxvert];	/* first part */
	int	sib[Maxvert];	/* next part of the same parent */
};

static uvlong *primes;

/* the m'th prime, counting from 1, or 0 if it is not kept */
static uvlong
nthprime(uvlong m)
{
	uchar *comp;
	int i, j, n;

	if(primes == nil){
		comp = mallocz(Sieve, 1);
		primes = malloc((Maxprime + 1) * sizeof primes[0]);
		if(comp == nil || primes == nil)
			sysfatal("out of memory");
		n = 0;
		for(i = 2; i < Sieve && n < Maxprime; i++){
			if(comp[i])
				continue;
			primes[++n] = i;
			if(i <= Sieve/i)
				for(j = i*i; j < Sieve; j += i)
					comp[j] = 1;
		}
		free(comp);
	}
	if(m < 1 || m > Maxprime)
		return 0;
	return primes[m];
}

/* x times the m'th prime, or 0 if that is too large to keep */
static uvlong
primetimes(uvlong x, uvlong m)
{
	uvlong p;

	if(x == 0 || m == 0)
		return 0;
	p = nthprime(m);
	if(p == 0 || x > Bigmax / p)
		return 0;
	return x * p;
}

static int
addvert(Shape *sh, Term *t, int parent)
{
	int v, i;

	if(sh->n == Maxvert)
		return -1;
	v = sh->n++;
	sh->par[v] = parent;
	sh->kid[v] = -1;
	sh->sib[v] = -1;
	if(parent >= 0){
		sh->sib[v] = sh->kid[parent];
		sh->kid[parent] = v;
	}
	for(i = 0; i < t->nkid; i++)
		if(addvert(sh, t->kid[i], v) < 0)
			return -1;
	return 0;
}

/*
 * the number of the tree rooted at r, or 0 if it is too large.
 * vertices are taken in breadth-first order from r and then given to
 * their parents in reverse, so each is complete when it is given.
 */
static uvlong
rooted(Shape *sh, int r, int *order, int *rpar, uvlong *val)
{
	int i, h, u, v;

	order[0] = r;
	rpar[r] = -1;
	h = 1;
	for(i = 0; i < h; i++){
		v = order[i];
		for(u = sh->kid[v]; u >= 0; u = sh->sib[u])
			if(u != rpar[v]){
				rpar[u] = v;
				order[h++] = u;
			}
		u = sh->par[v];
		if(u >= 0 && u != rpar[v]){
			rpar[u] = v;
			order[h++] = u;
		}
	}
	for(i = 0; i < sh->n; i++)
		val[i] = 1;
	for(i = sh->n - 1; i > 0; i--){
		v = order[i];
		val[rpar[v]] = primetimes(val[rpar[v]], val[v]);
	}
	return val[r];
}

char*
shapereq(char *s, Buf *out)
{
	Shape *sh;
	Term *t;
	uvlong *val, *m, x;
	int *order, *rpar;
	int i, j, r, nd;
	char *e;

	t = parse(&s);
	if(t == nil || *skipws(s) != 0){
		freeterm(t);
		return Esyntax;
	}
	if(t->type == Tsetvalue){
		freeterm(t);
		return "a SetValue is not an atom";
	}
	sh = mallocz(sizeof *sh, 1);
	val = malloc(Maxvert * sizeof val[0]);
	m = malloc(Maxvert * sizeof m[0]);
	order = malloc(Maxvert * sizeof order[0]);
	rpar = malloc(Maxvert * sizeof rpar[0]);
	if(sh == nil || val == nil || m == nil || order == nil || rpar == nil)
		sysfatal("out of memory");
	e = nil;
	if(addvert(sh, t, -1) < 0)
		e = "too large";
	for(r = 0; e == nil && r < sh->n; r++){
		m[r] = rooted(sh, r, order, rpar, val);
		if(m[r] == 0)
			e = "too large";
	}
	if(e == nil){
		/* the expression's own number, then the rootings sorted */
		bufprint(out, "matula %llud\n", m[0]);
		for(i = 1; i < sh->n; i++){
			x = m[i];
			for(j = i; j > 0 && m[j-1] > x; j--)
				m[j] = m[j-1];
			m[j] = x;
		}
		nd = 1;
		for(i = 1; i < sh->n; i++)
			if(m[i] != m[i-1])
				nd++;
		bufprint(out, "free %llud\nrootings %d\n", m[0], nd);
	}
	freeterm(t);
	free(sh);
	free(val);
	free(m);
	free(order);
	free(rpar);
	return e;
}
