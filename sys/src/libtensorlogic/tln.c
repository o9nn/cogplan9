/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Tensor Logic Networks
 *
 * Inference over an AtomSpace by tensor equations.  Each link type
 * is a relation tensor indexed by atoms (see atomrel.c); a rule
 *
 *	Head[x,z] = f(sum_y Body0[x,y] * Body1[y,z])
 *
 * is an einsum join of two relations, a projection over y, and a
 * nonlinearity.  A link has one weight and nothing else.
 */

#include <u.h>
#include <libc.h>
#include <plan9cog/atomspace.h>
#include <plan9cog/tensorlogic.h>

/* Find the default weight key of an atomspace; nil if it has none yet */
static Atom*
findweightkey(AtomSpace *as)
{
	Atom *a;
	int i;

	lock(as);
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a != nil && a->type == PredicateNode && a->name != nil &&
		   strcmp(a->name, TLNWEIGHTKEY) == 0){
			unlock(as);
			return a;
		}
	}
	unlock(as);
	return nil;
}

/* Find the default weight key of an atomspace, creating it if needed */
Atom*
tlnweightkey(AtomSpace *as)
{
	Atom *key;

	if(as == nil)
		return nil;

	key = findweightkey(as);
	if(key == nil)
		key = atomcreate(as, PredicateNode, TLNWEIGHTKEY);
	return key;
}

/*
 * Create an inference engine over as.  It starts with the
 * transitivity rules of inheritance and implication, as Boolean
 * (step) equations.  The atomspace is left as it is: the weight
 * key is only created once there is a weight to store.
 */
TlnInference*
tlninit(AtomSpace *as)
{
	TlnInference *tln;

	if(as == nil)
		return nil;

	tln = mallocz(sizeof(TlnInference), 1);
	if(tln == nil)
		return nil;

	tln->as = as;
	tln->key = findweightkey(as);
	tln->maxsteps = 100;
	tln->threshold = 0.0;

	/*
	 * As (Rule (X $x $z) (X $x $y) (X $y $z)) in the cogfs tln: the
	 * sum over y of the products of the weights, kept between 0 and 1.
	 */
	tlnaddrule(tln, "inheritance-transitivity",
		InheritanceLink, InheritanceLink, InheritanceLink, TensorClamp);
	tlnaddrule(tln, "implication-transitivity",
		ImplicationLink, ImplicationLink, ImplicationLink, TensorClamp);

	return tln;
}

void
tlnfree(TlnInference *tln)
{
	int i;

	if(tln == nil)
		return;

	for(i = 0; i < tln->nrules; i++){
		free(tln->rules[i]->name);
		free(tln->rules[i]);
	}
	free(tln->rules);
	free(tln);
}

/* Add the rule head[x,z] = nonlin(sum_y body0[x,y] * body1[y,z]) */
TlnRule*
tlnaddrule(TlnInference *tln, char *name, int head, int body0, int body1, int nonlin)
{
	TlnRule *rule;
	TlnRule **rules;

	if(tln == nil)
		return nil;

	rule = mallocz(sizeof(TlnRule), 1);
	if(rule == nil)
		return nil;

	rule->name = strdup(name != nil ? name : "rule");
	rule->head = head;
	rule->body[0] = body0;
	rule->body[1] = body1;
	rule->nonlin = nonlin;

	lock(tln);
	rules = realloc(tln->rules, sizeof(TlnRule*) * (tln->nrules + 1));
	if(rules == nil){
		unlock(tln);
		free(rule->name);
		free(rule);
		return nil;
	}
	tln->rules = rules;
	tln->rules[tln->nrules++] = rule;
	unlock(tln);

	return rule;
}

/*
 * Evaluate one rule over the current links and write the new
 * entries back.  Returns the number of links made or raised, -1 on
 * error.
 */
static int
tlnapply(TlnInference *tln, TlnRule *rule, AtomIndex *ix)
{
	TensorRelation *body0, *body1, *head;
	Tensor *join, *out;
	float *jd, *od, *hd;
	ulong k;
	int n;

	n = -1;
	join = nil;
	out = nil;
	head = nil;
	body0 = atomrelbuild(tln->as, ix, rule->body[0], tln->key);
	body1 = atomrelbuild(tln->as, ix, rule->body[1], tln->key);
	if(body0 == nil || body1 == nil)
		goto done;

	/* join on y and project it away */
	join = tensoreinsum("ij,jk->ik", body0->tensor, body1->tensor);
	if(join == nil)
		goto done;

	out = tensorapply(join, rule->nonlin);
	if(out == nil)
		goto done;

	/*
	 * Only entries the join supports are conclusions: a sigmoid
	 * maps an unsupported 0 to 0.5, which is not a derived fact.
	 */
	head = tensorrelcreate("head", 2, body0->domainsizes);
	if(head == nil)
		goto done;

	jd = (float*)join->data;
	od = (float*)out->data;
	hd = (float*)head->tensor->data;
	for(k = 0; k < head->tensor->nelems && k < out->nelems; k++)
		hd[k] = jd[k] > 0.0 ? od[k] : 0.0;

	n = atomrelstore(head, tln->as, ix, rule->head, tln->key, tln->threshold);

done:
	tensorrelfree(head);
	tensorfree(out);
	tensorfree(join);
	tensorrelfree(body0);
	tensorrelfree(body1);
	return n;
}

/*
 * Forward chaining: apply every rule until nothing new is derived
 * or maxsteps steps have run (maxsteps <= 0 means tln->maxsteps).
 * Returns the number of links derived, -1 on error.
 */
int
tlnforward(TlnInference *tln, int maxsteps)
{
	AtomIndex *ix;
	int step, i, n, nstep, total;

	if(tln == nil || tln->as == nil)
		return -1;

	if(maxsteps <= 0)
		maxsteps = tln->maxsteps;

	lock(tln);
	total = 0;
	for(step = 0; step < maxsteps; step++){
		/* derived links may themselves be ends of links: renumber */
		ix = atomindexbuild(tln->as);
		if(ix == nil){
			unlock(tln);
			return -1;
		}

		/* no binary links: nothing to join, and no key to create */
		if(ix->n == 0){
			atomindexfree(ix);
			break;
		}
		if(tln->key == nil)
			tln->key = tlnweightkey(tln->as);
		if(tln->key == nil){
			atomindexfree(ix);
			unlock(tln);
			return -1;
		}

		nstep = 0;
		for(i = 0; i < tln->nrules; i++){
			n = tlnapply(tln, tln->rules[i], ix);
			tln->njoins++;
			if(n < 0){
				atomindexfree(ix);
				unlock(tln);
				return -1;
			}
			nstep += n;
		}
		atomindexfree(ix);

		tln->nsteps++;
		total += nstep;
		if(nstep == 0)
			break;	/* fixpoint */
	}
	tln->nderived += total;
	unlock(tln);

	return total;
}

/* Weight of the link (linktype x y), 0 if there is no such link */
double
tlnquery(TlnInference *tln, int linktype, Atom *x, Atom *y)
{
	Atom *link;

	if(tln == nil)
		return 0.0;

	link = atomrelfindlink(tln->as, linktype, x, y);
	if(link == nil)
		return 0.0;
	if(tln->key == nil)
		tln->key = findweightkey(tln->as);
	return atomweight(link, tln->key);
}
