/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Kernel AtomSpace, TLN inference and ECAN attention - cogatom.c
 *
 * The one kernel AtomSpace: the CogAtom/CogAtomSpace of portdat.h.
 * devcog, the cognitive syscalls, the CogVM and the self-test all
 * reach it through the functions declared in portfns.h.
 *
 *   Atoms	cogcreate, coglink, cogfind, cogfindname, cogdelete, cogquery
 *   TLN	cogtlnjoin, cogtlninfer (rule TlnDeduction)
 *   ECAN	cogecanstimulate, cogecanspread, cogecandecay,
 *		cogecanupdate, cogecanfocus
 *
 * Each atom carries one weight, its entry in the relation tensor of
 * its link type (default 1.0).  Nodes are unique by (type, name),
 * links by (type, outgoing set): creating an existing atom returns it.
 *
 * Atoms are allocated outside the AtomSpace lock and freed after it
 * is released; the lock is a spin lock and is never held across
 * anything that can sleep or raise an error.
 */

#include	"u.h"
#include	"../port/lib.h"
#include	"mem.h"
#include	"dat.h"
#include	"fns.h"
#include	"../port/error.h"

enum
{
	MaxAtoms	= 1000000,	/* 1 million atoms in kernel */
	Nhash		= 16384,	/* id hash buckets */
	Maxfocus	= 64,		/* atoms in the attentional focus */
	Maxsti		= 32767,
	Minsti		= -32768,
};

static CogAtomSpace	kas;

static Lock	tlnlk;
static ulong	tlncount;	/* inferences: calls of cogtlnjoin */

static short
clampsti(long v)
{
	if(v > Maxsti)
		return Maxsti;
	if(v < Minsti)
		return Minsti;
	return v;
}

void
cogatomspaceinit(void)
{
	if(kas.atoms != nil)
		return;
	kas.atoms = malloc(MaxAtoms * sizeof(CogAtom*));
	kas.hash = malloc(Nhash * sizeof(CogAtom*));
	if(kas.atoms == nil || kas.hash == nil)
		panic("cogatomspaceinit: no memory");
	kas.maxatoms = MaxAtoms;
	kas.hashsize = Nhash;
	kas.natoms = 0;
	kas.nextid = 1;
}

CogAtomSpace*
cogatomspace(void)
{
	return &kas;
}

static CogAtom*
atomalloc(int type, char *name, CogAtom **out, int n)
{
	CogAtom *a;

	a = malloc(sizeof(CogAtom));
	if(a == nil)
		return nil;
	if(n > 0){
		a->outgoing = malloc(n * sizeof(CogAtom*));
		if(a->outgoing == nil){
			free(a);
			return nil;
		}
		memmove(a->outgoing, out, n * sizeof(CogAtom*));
	}
	a->noutgoing = n;
	a->type = type;
	if(name != nil)
		strncpy(a->name, name, sizeof(a->name)-1);
	a->name[sizeof(a->name)-1] = 0;
	a->weight = 1.0;
	a->sti = 0;
	a->lti = 0;
	a->vlti = 0;
	a->refcount = 0;
	a->hash = nil;
	return a;
}

static void
atomfree(CogAtom *a)
{
	free(a->outgoing);
	free(a);
}

/* free a chain built by dellocked (linked through ->hash) */
static void
freechain(CogAtom *a)
{
	CogAtom *next;

	for(; a != nil; a = next){
		next = a->hash;
		atomfree(a);
	}
}

/* call with kas locked; returns 0 if the AtomSpace is full */
static int
addlocked(CogAtom *a)
{
	int i, h;

	if(kas.natoms >= kas.maxatoms)
		return 0;
	a->id = kas.nextid++;
	kas.atoms[kas.natoms++] = a;
	h = a->id % kas.hashsize;
	a->hash = kas.hash[h];
	kas.hash[h] = a;
	for(i = 0; i < a->noutgoing; i++)
		a->outgoing[i]->refcount++;
	return 1;
}

static CogAtom*
findidlocked(ulong id)
{
	CogAtom *a;

	if(kas.hash == nil)
		return nil;
	for(a = kas.hash[id % kas.hashsize]; a != nil; a = a->hash)
		if(a->id == id)
			return a;
	return nil;
}

static CogAtom*
findnodelocked(int type, char *name)
{
	ulong i;
	CogAtom *a;

	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->noutgoing == 0 && a->type == type
		&& strncmp(a->name, name, sizeof(a->name)-1) == 0)
			return a;
	}
	return nil;
}

static CogAtom*
findlinklocked(int type, CogAtom **out, int n)
{
	ulong i;
	int j;
	CogAtom *a;

	if(out[0]->refcount == 0)	/* out[0] is in no link at all */
		return nil;
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->type != type || a->noutgoing != n)
			continue;
		for(j = 0; j < n; j++)
			if(a->outgoing[j] != out[j])
				break;
		if(j == n)
			return a;
	}
	return nil;
}

CogAtom*
cogcreate(int type, char *name)
{
	CogAtom *a, *n;

	if(name == nil)
		name = "";
	n = atomalloc(type, name, nil, 0);
	if(n == nil)
		return nil;
	lock(&kas);
	if(kas.atoms == nil){
		unlock(&kas);
		atomfree(n);
		return nil;
	}
	a = findnodelocked(type, name);
	if(a == nil && addlocked(n)){
		a = n;
		n = nil;
	}
	unlock(&kas);
	if(n != nil)
		atomfree(n);
	return a;
}

/*
 * Find the link (type, out[0..n-1]) or create it with weight w.
 * *created is set to 1 if it was created.
 */
static CogAtom*
linkget(int type, CogAtom **out, int n, float w, int *created)
{
	CogAtom *a, *l;
	int i;

	*created = 0;
	if(out == nil || n <= 0)
		return nil;
	for(i = 0; i < n; i++)
		if(out[i] == nil)
			return nil;
	l = atomalloc(type, nil, out, n);
	if(l == nil)
		return nil;
	l->weight = w;
	lock(&kas);
	if(kas.atoms == nil){
		unlock(&kas);
		atomfree(l);
		return nil;
	}
	a = findlinklocked(type, out, n);
	if(a == nil && addlocked(l)){
		a = l;
		l = nil;
		*created = 1;
	}
	unlock(&kas);
	if(l != nil)
		atomfree(l);
	return a;
}

CogAtom*
coglink(int type, CogAtom **out, int n)
{
	int created;

	return linkget(type, out, n, 1.0, &created);
}

CogAtom*
cogfind(ulong id)
{
	CogAtom *a;

	lock(&kas);
	a = findidlocked(id);
	unlock(&kas);
	return a;
}

/* first node with this name, of any type */
CogAtom*
cogfindname(char *name)
{
	ulong i;
	CogAtom *a, *r;

	if(name == nil)
		return nil;
	r = nil;
	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->noutgoing == 0 && strncmp(a->name, name, sizeof(a->name)-1) == 0){
			r = a;
			break;
		}
	}
	unlock(&kas);
	return r;
}

/*
 * Remove a and every link that holds it (recursively).
 * Call with kas locked; removed atoms are chained on *freel.
 */
static void
dellocked(CogAtom *a, CogAtom **freel)
{
	ulong i;
	int j;
	CogAtom *l, **hp;

	if(findidlocked(a->id) != a)
		return;		/* not (or no longer) in the AtomSpace */

	/* first the links that hold a */
	while(a->refcount > 0){
		l = nil;
		for(i = 0; i < kas.natoms && l == nil; i++){
			for(j = 0; j < kas.atoms[i]->noutgoing; j++)
				if(kas.atoms[i]->outgoing[j] == a){
					l = kas.atoms[i];
					break;
				}
		}
		if(l == nil)
			break;	/* refcount out of step; cannot happen */
		dellocked(l, freel);
	}

	for(i = 0; i < kas.natoms; i++)
		if(kas.atoms[i] == a){
			kas.atoms[i] = kas.atoms[--kas.natoms];
			kas.atoms[kas.natoms] = nil;
			break;
		}
	for(hp = &kas.hash[a->id % kas.hashsize]; *hp != nil; hp = &(*hp)->hash)
		if(*hp == a){
			*hp = a->hash;
			break;
		}
	for(j = 0; j < a->noutgoing; j++)
		a->outgoing[j]->refcount--;
	a->hash = *freel;
	*freel = a;
}

void
cogdelete(CogAtom *a)
{
	CogAtom *freel;

	if(a == nil)
		return;
	freel = nil;
	lock(&kas);
	if(kas.atoms != nil)
		dellocked(a, &freel);
	unlock(&kas);
	freechain(freel);
}

/* empty the AtomSpace and restart ids at 1 */
void
cogatomspacereset(void)
{
	CogAtom *freel, *a;
	ulong i;

	freel = nil;
	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		a->hash = freel;
		freel = a;
		kas.atoms[i] = nil;
	}
	kas.natoms = 0;
	kas.nextid = 1;
	if(kas.hash != nil)
		memset(kas.hash, 0, kas.hashsize * sizeof(CogAtom*));
	unlock(&kas);
	freechain(freel);

	lock(&tlnlk);
	tlncount = 0;
	unlock(&tlnlk);
}

/*
 * Atoms of the given type (any type if type <= 0).
 * Stores at most max of them in res and returns how many were stored;
 * with res == nil, returns how many there are.
 */
int
cogquery(int type, CogAtom **res, int max)
{
	ulong i;
	int n;
	CogAtom *a;

	n = 0;
	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(type > 0 && a->type != type)
			continue;
		if(res != nil){
			if(n >= max)
				break;
			res[n] = a;
		}
		n++;
	}
	unlock(&kas);
	return n;
}

/* decimal string to float ("0.75", "-1", ".5"); the kernel has no atof */
float
cogstrtof(char *s)
{
	float v, scale;
	int neg;

	v = 0.0;
	neg = 0;
	while(*s == ' ' || *s == '\t')
		s++;
	if(*s == '-' || *s == '+')
		neg = *s++ == '-';
	while(*s >= '0' && *s <= '9')
		v = v*10.0 + (*s++ - '0');
	if(*s == '.'){
		s++;
		for(scale = 0.1; *s >= '0' && *s <= '9'; scale /= 10.0)
			v += (*s++ - '0') * scale;
	}
	return neg ? -v : v;
}

/*
 * TLN
 */

void
cogtlninit(void)
{
	lock(&tlnlk);
	tlncount = 0;
	unlock(&tlnlk);
}

/*
 * One term of the join AC[x,z] = sum_y AB[x,y] * BC[y,z]:
 * the product of two link weights.  Counts one inference.
 */
float
cogtlnjoin(CogAtom *ab, CogAtom *bc)
{
	lock(&tlnlk);
	tlncount++;
	unlock(&tlnlk);
	return ab->weight * bc->weight;
}

ulong
cogtlninferences(void)
{
	ulong n;

	lock(&tlnlk);
	n = tlncount;
	unlock(&tlnlk);
	return n;
}

/*
 * Apply rule to the n input links.
 *
 * TlnDeduction is one tensor-logic join step: for each pair of input
 * links ab, bc of the same type with ab->outgoing[1] == bc->outgoing[0],
 * the derived link AC of that type (found, or created) gets weight
 * max(its weight, ab->weight * bc->weight); a newly created AC gets
 * the product.  The distinct derived links are stored in res, which
 * must hold MAXINFERATOMS entries (res may be nil); at most
 * MAXINFERATOMS are stored.  Returns how many were stored, or -1 for
 * an unknown rule.
 */
int
cogtlninfer(int rule, CogAtom **in, int n, CogAtom **res)
{
	CogAtom *ab, *bc, *ac, *out[2], *local[MAXINFERATOMS];
	int i, j, k, nres, created;
	float w;

	if(rule != TlnDeduction)
		return -1;
	if(in == nil || n <= 0)
		return 0;
	if(res == nil)
		res = local;
	nres = 0;
	for(i = 0; i < n; i++){
		for(j = 0; j < n; j++){
			ab = in[i];
			bc = in[j];
			if(ab == nil || bc == nil)
				continue;
			if(ab->noutgoing != 2 || bc->noutgoing != 2 || ab->type != bc->type)
				continue;
			if(ab->outgoing[1] != bc->outgoing[0])
				continue;
			w = cogtlnjoin(ab, bc);
			out[0] = ab->outgoing[0];
			out[1] = bc->outgoing[1];
			ac = linkget(ab->type, out, 2, w, &created);
			if(ac == nil)
				continue;	/* AtomSpace full or out of memory */
			if(!created){
				lock(&kas);
				if(w > ac->weight)
					ac->weight = w;
				unlock(&kas);
			}
			for(k = 0; k < nres; k++)
				if(res[k] == ac)
					break;
			if(k == nres && nres < MAXINFERATOMS)
				res[nres++] = ac;
		}
	}
	return nres;
}

/*
 * ECAN
 */

void
cogecaninit(void)
{
	/* attention lives in the atoms themselves; nothing to allocate */
}

/* one tick of attention decay: every positive STI loses one unit */
void
cogecanupdate(void)
{
	ulong i;
	CogAtom *a;

	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->sti > 0)
			a->sti--;
	}
	unlock(&kas);
}

void
cogecanstimulate(CogAtom *a, short amount)
{
	if(a == nil)
		return;
	lock(&kas);
	a->sti = clampsti((long)a->sti + amount);
	unlock(&kas);
}

/*
 * Move up to amount of a's STI (no more than a has) to its neighbours:
 * the other atoms of every link that holds a, and a's own outgoing
 * atoms if a is a link.  Shares are equal; the remainder goes to the
 * first neighbours.  Returns how many neighbour slots gained STI.
 */
int
cogecanspread(CogAtom *a, short amount)
{
	ulong i;
	int j, k, n, per, rem, nact;
	CogAtom *l;

	if(a == nil || amount <= 0)
		return 0;
	lock(&kas);
	if(a->sti < amount)
		amount = a->sti;
	if(amount <= 0){
		unlock(&kas);
		return 0;
	}

	/* pass 1: count neighbour slots */
	n = 0;
	for(j = 0; j < a->noutgoing; j++)
		if(a->outgoing[j] != a)
			n++;
	if(a->refcount > 0)
		for(i = 0; i < kas.natoms; i++){
			l = kas.atoms[i];
			for(j = 0; j < l->noutgoing; j++)
				if(l->outgoing[j] == a)
					break;
			if(j == l->noutgoing)
				continue;
			for(j = 0; j < l->noutgoing; j++)
				if(l->outgoing[j] != a)
					n++;
		}
	if(n == 0){
		unlock(&kas);
		return 0;
	}

	/* pass 2: hand out the shares in the same order */
	per = amount / n;
	rem = amount % n;
	k = 0;
	nact = 0;
	for(j = 0; j < a->noutgoing; j++)
		if(a->outgoing[j] != a){
			if(per > 0 || k < rem){
				a->outgoing[j]->sti = clampsti((long)a->outgoing[j]->sti + per + (k < rem));
				nact++;
			}
			k++;
		}
	if(a->refcount > 0)
		for(i = 0; i < kas.natoms; i++){
			l = kas.atoms[i];
			for(j = 0; j < l->noutgoing; j++)
				if(l->outgoing[j] == a)
					break;
			if(j == l->noutgoing)
				continue;
			for(j = 0; j < l->noutgoing; j++)
				if(l->outgoing[j] != a){
					if(per > 0 || k < rem){
						l->outgoing[j]->sti = clampsti((long)l->outgoing[j]->sti + per + (k < rem));
						nact++;
					}
					k++;
				}
		}
	a->sti -= amount;
	unlock(&kas);
	return nact;
}

/*
 * Every STI moves toward 0 by rate (0..1) of itself,
 * and by at least one unit while it is not 0.
 */
void
cogecandecay(float rate)
{
	ulong i;
	CogAtom *a;
	int d;

	if(rate <= 0.0)
		return;
	if(rate > 1.0)
		rate = 1.0;
	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->sti == 0)
			continue;
		d = a->sti * rate;
		if(d == 0)
			d = a->sti > 0 ? 1 : -1;
		a->sti -= d;
	}
	unlock(&kas);
}

/*
 * The attentional focus: up to Maxfocus atoms with positive STI,
 * highest first.  Returns a malloc'd array the caller frees
 * (nil when the focus is empty) and its length in *np.
 */
CogAtom**
cogecanfocus(int *np)
{
	CogAtom **f, *a;
	ulong i;
	int n, k;

	*np = 0;
	f = malloc(Maxfocus * sizeof(CogAtom*));
	if(f == nil)
		return nil;
	n = 0;
	lock(&kas);
	for(i = 0; i < kas.natoms; i++){
		a = kas.atoms[i];
		if(a->sti <= 0)
			continue;
		if(n < Maxfocus)
			k = n++;
		else if(a->sti > f[Maxfocus-1]->sti)
			k = Maxfocus-1;
		else
			continue;
		for(; k > 0 && f[k-1]->sti < a->sti; k--)
			f[k] = f[k-1];
		f[k] = a;
	}
	unlock(&kas);
	if(n == 0){
		free(f);
		return nil;
	}
	*np = n;
	return f;
}

/*
 * x to the given number of places, for print, which in the kernel has
 * no %f.  (v % scale) + scale has places+1 digits, the first a 1, so the
 * rest are the fraction with its leading zeros.
 */
char*
cogftoa(char *buf, int n, double x, int places)
{
	char frac[32];
	char *sign;
	vlong scale, v;
	int i;

	scale = 1;
	for(i = 0; i < places && i < 15; i++)
		scale *= 10;
	sign = "";
	if(x < 0){
		sign = "-";
		x = -x;
	}
	v = (vlong)(x * scale + 0.5);
	if(scale == 1){
		snprint(buf, n, "%s%lld", sign, v);
		return buf;
	}
	snprint(frac, sizeof frac, "%lld", v % scale + scale);
	snprint(buf, n, "%s%lld.%s", sign, v / scale, frac + 1);
	return buf;
}
