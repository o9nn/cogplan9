#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * Inference over truth values, after OpenCog's PLN.
 * A truth value is a strength and a confidence; an atom with
 * confidence 0 carries no evidence and is not used as a premise.
 *
 * Only three rules are implemented: deduction and modus ponens,
 * applied by the forward chainer, and revision, applied on request.
 */

enum {
	K	= 800,	/* evidence at which confidence is 1/2 */
};

#define	EPS	1e-9

static double
clamp(double x)
{
	if(x < 0)
		return 0;
	if(x > 1)
		return 1;
	return x;
}

/*
 * A->B, B->C gives A->C.  When the strengths of B and C are known
 * the independence formula is used, otherwise the plain product.
 */
Tv
deduction(Tv ab, Tv bc, Tv b, Tv c)
{
	Tv r;

	if(b.c > 0 && c.c > 0 && b.s < 0.9999)
		r.s = clamp(ab.s*bc.s + (1 - ab.s)*(c.s - b.s*bc.s)/(1 - b.s));
	else
		r.s = ab.s*bc.s;
	r.c = ab.c*bc.c;
	return r;
}

/* A, A->B gives B */
Tv
modusponens(Tv a, Tv ab)
{
	Tv r;

	r.s = a.s*ab.s;
	r.c = a.c*ab.c;
	return r;
}

static double
evidence(double c)
{
	if(c > 0.9999)
		c = 0.9999;
	return K*c/(1 - c);
}

/* two independent estimates of one atom, weighted by their evidence */
Tv
revision(Tv a, Tv b)
{
	Tv r;
	double na, nb;

	na = evidence(a.c);
	nb = evidence(b.c);
	if(na + nb == 0)
		return a;
	r.s = (na*a.s + nb*b.s)/(na + nb);
	r.c = (na + nb)/(na + nb + K);
	return r;
}

typedef struct Changed Changed;
struct Changed {
	Atom	**a;
	int	n;
};

/* give a the truth value tv if it is better founded than what a has */
static int
conclude(Changed *ch, Atom *a, Tv tv)
{
	int i;

	if(tv.c <= a->tv.c + EPS)
		return 0;
	a->tv = tv;
	for(i = 0; i < ch->n; i++)
		if(ch->a[i] == a)
			return 1;
	if(ch->n % 64 == 0){
		ch->a = realloc(ch->a, (ch->n + 64) * sizeof ch->a[0]);
		if(ch->a == nil)
			sysfatal("out of memory");
	}
	ch->a[ch->n++] = a;
	return 1;
}

static int
premise(Atom *a)
{
	return a->name == nil && a->nout == 2 && a->tv.c > 0
		&& (a->type == Tinh || a->type == Timp);
}

/* one round over the atoms present when it starts */
static int
step(Space *sp, Changed *ch)
{
	Atom *ab, *bc, *out[2];
	int i, j, n, did;

	n = sp->natoms;
	did = 0;
	for(i = 0; i < n; i++){
		ab = sp->atoms[i];
		if(!premise(ab))
			continue;
		for(j = 0; j < n; j++){
			bc = sp->atoms[j];
			if(!premise(bc) || bc->type != ab->type
			|| bc->out[0] != ab->out[1] || bc->out[1] == ab->out[0])
				continue;
			out[0] = ab->out[0];
			out[1] = bc->out[1];
			did |= conclude(ch, addlink(sp, ab->type, out, 2),
				deduction(ab->tv, bc->tv, ab->out[1]->tv, bc->out[1]->tv));
		}
	}
	for(i = 0; i < n; i++){
		ab = sp->atoms[i];
		if(premise(ab) && ab->type == Timp && ab->out[0]->tv.c > 0)
			did |= conclude(ch, ab->out[1], modusponens(ab->out[0]->tv, ab->tv));
	}
	return did;
}

char*
plnreq(Space *sp, char *cmd, Buf *out)
{
	Changed ch;
	Term *t;
	Atom *a;
	char *p;
	int i, n;

	if(strncmp(cmd, "forward", 7) == 0 && (cmd[7] == 0 || cmd[7] == ' ')){
		p = skipws(cmd + 7);
		n = 1;
		if(*p != 0){
			n = strtol(p, &p, 10);
			if(*skipws(p) != 0 || n < 1)
				return "bad step count";
		}
		memset(&ch, 0, sizeof ch);
		while(n-- > 0 && step(sp, &ch))
			;
		for(i = 0; i < ch.n; i++){
			printatom(out, ch.a[i], 1);
			bufadd(out, "\n", 1);
		}
		free(ch.a);
		return nil;
	}
	if(strncmp(cmd, "revise ", 7) == 0){
		p = cmd + 7;
		t = parse(&p);
		if(t == nil || *skipws(p) != 0){
			freeterm(t);
			return Esyntax;
		}
		if(!t->hastv){
			freeterm(t);
			return "revise needs a truth value";
		}
		a = findterm(sp, t);
		if(a == nil){
			freeterm(t);
			return "no such atom";
		}
		a->tv = revision(a->tv, t->tv);
		freeterm(t);
		printatom(out, a, 1);
		bufadd(out, "\n", 1);
		return nil;
	}
	return "unknown request";
}
