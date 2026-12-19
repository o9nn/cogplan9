#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Pattern matching.  A pattern is an expression in which variables
 * stand for any atom; (And p1 p2 ...) asks for all of several
 * patterns at once.  Each way of filling the variables so that
 * every pattern is an atom of the space is a solution.
 *
 * (Bind pattern rewrite) adds, for each solution, the atom made by
 * filling the variables of the rewrite.
 */

typedef struct Match Match;
struct Match {
	Space	*sp;
	int	natoms;		/* atoms present when the search began */
	Term	**clause;
	int	nclause;
	Atom	**found;	/* atom matched by each clause */
	char	*var[Maxvar];
	Atom	*val[Maxvar];
	int	nvar;
	Term	*rewrite;
	Atom	**made;		/* atoms a Bind has produced */
	int	nmade;
	Buf	*out;
};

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
static char*
vars(Match *m, Term *t, int add)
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
		if((e = vars(m, t->kid[i], add)) != nil)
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

/* the atom a rewrite denotes under the current bindings */
static Atom*
instance(Match *m, Term *t)
{
	Atom *a, **out;
	int i;

	if(t->name != nil){
		if(t->type == Tvariable)
			return m->val[varindex(m, t->name)];
		a = addnode(m->sp, t->type, t->name);
	}else{
		out = nil;
		if(t->nkid > 0){
			out = malloc(t->nkid * sizeof out[0]);
			if(out == nil)
				sysfatal("out of memory");
		}
		for(i = 0; i < t->nkid; i++)
			out[i] = instance(m, t->kid[i]);
		a = addlink(m->sp, t->type, out, t->nkid);
		free(out);
	}
	if(t->hastv)
		a->tv = t->tv;
	return a;
}

static void
solution(Match *m)
{
	Atom *a;
	int i;

	if(m->rewrite != nil){
		a = instance(m, m->rewrite);
		for(i = 0; i < m->nmade; i++)
			if(m->made[i] == a)
				return;
		if(m->nmade % 64 == 0){
			m->made = realloc(m->made, (m->nmade + 64) * sizeof m->made[0]);
			if(m->made == nil)
				sysfatal("out of memory");
		}
		m->made[m->nmade++] = a;
		return;
	}
	if(m->nvar == 0){
		for(i = 0; i < m->nclause; i++){
			printatom(m->out, m->found[i], 1);
			bufadd(m->out, "\n", 1);
		}
		return;
	}
	for(i = 0; i < m->nvar; i++){
		if(i > 0)
			bufadd(m->out, " ", 1);
		bufprint(m->out, "%s=", m->var[i]);
		printatom(m->out, m->val[i], 0);
	}
	bufadd(m->out, "\n", 1);
}

static void
solve(Match *m, int c)
{
	Atom *save[Maxvar];
	int i;

	if(c == m->nclause){
		solution(m);
		return;
	}
	memmove(save, m->val, sizeof save);
	for(i = 0; i < m->natoms; i++){
		if(unify(m, m->clause[c], m->sp->atoms[i])){
			m->found[c] = m->sp->atoms[i];
			solve(m, c + 1);
		}
		memmove(m->val, save, sizeof save);
	}
}

char*
query(Space *sp, Term *t, Buf *out)
{
	Match m;
	Term *pat;
	char *e;
	int i;

	memset(&m, 0, sizeof m);
	m.sp = sp;
	m.natoms = sp->natoms;
	m.out = out;
	pat = t;
	if(t->type == Tbind && t->name == nil){
		if(t->nkid != 2)
			return "Bind needs a pattern and a rewrite";
		pat = t->kid[0];
		m.rewrite = t->kid[1];
	}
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
		if((e = vars(&m, m.clause[i], 1)) != nil)
			return e;
	if(m.rewrite != nil && (e = vars(&m, m.rewrite, 0)) != nil)
		return e;
	m.found = mallocz(m.nclause * sizeof m.found[0], 1);
	if(m.found == nil)
		sysfatal("out of memory");
	solve(&m, 0);
	for(i = 0; i < m.nmade; i++){
		printatom(out, m.made[i], 1);
		bufadd(out, "\n", 1);
	}
	free(m.found);
	free(m.made);
	return nil;
}
