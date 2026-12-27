/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Pattern matching.  A pattern is an expression in which variables
 * stand for any atom; (And p1 p2 ...) asks for all of several
 * patterns at once.  Each way of filling the variables so that
 * every pattern is an atom of the space is a solution.  An atom that
 * holds a variable is itself a pattern, as in a rule, and is passed over.
 *
 * (Bind pattern rewrite) adds, for each solution, the atom made by
 * filling the variables of the rewrite.
 */

static int
varindex(Match *m, char *name)
{
	int i;

	for(i = 0; i < m->nvar; i++)
		if(strcmp(m->var[i], name) == 0)
			return i;
	return -1;
}

/* note the variables of t; with add unset, complain of unknown ones */
char*
matchvars(Match *m, Term *t, int add)
{
	char *e;
	int i;

	if(t->type == Tvariable && t->name != nil){
		if(varindex(m, t->name) >= 0)
			return nil;
		if(!add)
			return "unbound variable";
		if(m->nvar == Maxvar)
			return "too many variables";
		m->var[m->nvar++] = t->name;
		return nil;
	}
	for(i = 0; i < t->nkid; i++)
		if((e = matchvars(m, t->kid[i], add)) != nil)
			return e;
	return nil;
}

static int
unify(Match *m, Term *t, Atom *a)
{
	int i;

	if(t->name != nil){
		if(t->type == Tvariable){
			i = varindex(m, t->name);
			if(m->val[i] == nil){
				m->val[i] = a;
				return 1;
			}
			return m->val[i] == a;
		}
		return a->name != nil && a->type == t->type && strcmp(a->name, t->name) == 0;
	}
	if(a->name != nil || a->type != t->type || a->nout != t->nkid)
		return 0;
	for(i = 0; i < t->nkid; i++)
		if(!unify(m, t->kid[i], a->out[i]))
			return 0;
	return 1;
}

/* the atom a term denotes under the current bindings, added if need be */
Atom*
matchinst(Match *m, Term *t)
{
	Atom *a, **out;
	int i;

	if(t->name != nil){
		if(t->type == Tvariable)
			return m->val[varindex(m, t->name)];
		return addnode(m->sp, t->type, t->name);
	}
	out = nil;
	if(t->nkid > 0){
		out = malloc(t->nkid * sizeof out[0]);
		if(out == nil)
			sysfatal("out of memory");
	}
	for(i = 0; i < t->nkid; i++)
		out[i] = matchinst(m, t->kid[i]);
	a = addlink(m->sp, t->type, out, t->nkid);
	free(out);
	return a;
}

static void
solve(Match *m, int c)
{
	Atom *a, *save[Maxvar];
	int i;

	if(c == m->nclause){
		m->each(m);
		return;
	}
	memmove(save, m->val, sizeof save);
	for(i = 0; i < m->natoms; i++){
		a = m->sp->atoms[i];
		if(a->hasvar)
			continue;
		if(unify(m, m->clause[c], a)){
			m->found[c] = a;
			solve(m, c + 1);
		}
		memmove(m->val, save, sizeof save);
	}
}

/* call each for every solution among the atoms now in the space */
void
matchrun(Match *m)
{
	m->natoms = m->sp->natoms;
	m->found = mallocz(m->nclause * sizeof m->found[0], 1);
	if(m->found == nil)
		sysfatal("out of memory");
	solve(m, 0);
	free(m->found);
	m->found = nil;
}

typedef struct Query Query;
struct Query {
	Term	*rewrite;
	Atom	**made;		/* atoms a Bind has produced */
	Atom	**key;		/* and the key each was given a value under */
	int	nmade;
	Buf	*out;
};

static void
solution(Match *m)
{
	Query *q;
	Term *t;
	Atom *a, *k;
	int i;

	q = m->aux;
	if(q->rewrite != nil){
		t = q->rewrite;
		k = nil;
		if(t->type == Tsetvalue){
			a = matchinst(m, t->kid[0]);
			k = matchinst(m, t->kid[1]);
			setvalue(a, k, t->kid[2]->num, t->kid[2]->nnum);
		}else
			a = matchinst(m, t);
		for(i = 0; i < q->nmade; i++)
			if(q->made[i] == a && q->key[i] == k)
				return;
		if(q->nmade % 64 == 0){
			q->made = realloc(q->made, (q->nmade + 64) * sizeof q->made[0]);
			q->key = realloc(q->key, (q->nmade + 64) * sizeof q->key[0]);
			if(q->made == nil || q->key == nil)
				sysfatal("out of memory");
		}
		q->made[q->nmade] = a;
		q->key[q->nmade++] = k;
		return;
	}
	if(m->nvar == 0){
		for(i = 0; i < m->nclause; i++){
			printatom(q->out, m->found[i]);
			bufadd(q->out, "\n", 1);
			printvalues(q->out, m->found[i]);
		}
		return;
	}
	for(i = 0; i < m->nvar; i++){
		if(i > 0)
			bufadd(q->out, " ", 1);
		bufprint(q->out, "%s=", m->var[i]);
		printatom(q->out, m->val[i]);
	}
	bufadd(q->out, "\n", 1);
}

char*
query(Space *sp, Term *t, Buf *out)
{
	Match m;
	Query q;
	Term *pat;
	char *e;
	int i;

	memset(&m, 0, sizeof m);
	memset(&q, 0, sizeof q);
	m.sp = sp;
	m.each = solution;
	m.aux = &q;
	q.out = out;
	pat = t;
	if(t->type == Tbind && t->name == nil){
		if(t->nkid != 2)
			return "Bind needs a pattern and a rewrite";
		pat = t->kid[0];
		q.rewrite = t->kid[1];
	}
	if(pat->type == Tsetvalue)
		return "a pattern cannot set a value";
	if(pat->type == Tand && pat->name == nil){
		m.clause = pat->kid;
		m.nclause = pat->nkid;
	}else{
		m.clause = &pat;
		m.nclause = 1;
	}
	if(m.nclause == 0)
		return "empty pattern";
	for(i = 0; i < m.nclause; i++)
		if((e = matchvars(&m, m.clause[i], 1)) != nil)
			return e;
	if(q.rewrite != nil && (e = matchvars(&m, q.rewrite, 0)) != nil)
		return e;
	matchrun(&m);
	for(i = 0; i < q.nmade; i++){
		if(q.key[i] != nil)
			printset(out, q.made[i], q.key[i]);
		else
			printatom(out, q.made[i]);
		bufadd(out, "\n", 1);
	}
	free(q.made);
	free(q.key);
	return nil;
}
