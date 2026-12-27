/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * AtomSpace <-> tensor bridge
 *
 * A link type is a relation held as a tensor indexed by atoms.
 * Entry [i,j] is the weight of the link (type a_i a_j): the first
 * float of the Value the link carries under a key atom, 1.0 for a
 * link without one, 0 where there is no link.
 */

#include <u.h>
#include <libc.h>
#include <plan9cog/atomspace.h>
#include <plan9cog/tensorlogic.h>

/* ============================================================
 * Atom Index
 * ============================================================ */

AtomIndex*
atomindexcreate(void)
{
	AtomIndex *ix;

	ix = mallocz(sizeof(AtomIndex), 1);
	if(ix == nil)
		return nil;

	ix->max = 64;
	ix->atoms = mallocz(sizeof(Atom*) * ix->max, 1);
	if(ix->atoms == nil){
		free(ix);
		return nil;
	}
	return ix;
}

void
atomindexfree(AtomIndex *ix)
{
	if(ix == nil)
		return;
	free(ix->atoms);
	free(ix);
}

int
atomindexfind(AtomIndex *ix, Atom *a)
{
	int i;

	if(ix == nil || a == nil)
		return -1;

	for(i = 0; i < ix->n; i++)
		if(ix->atoms[i] == a)
			return i;
	return -1;
}

int
atomindexadd(AtomIndex *ix, Atom *a)
{
	Atom **atoms;
	int i;

	if(ix == nil || a == nil)
		return -1;

	i = atomindexfind(ix, a);
	if(i >= 0)
		return i;

	if(ix->n >= ix->max){
		atoms = realloc(ix->atoms, sizeof(Atom*) * ix->max * 2);
		if(atoms == nil)
			return -1;
		ix->atoms = atoms;
		ix->max *= 2;
	}
	ix->atoms[ix->n] = a;
	return ix->n++;
}

/* Index every atom that is an end of some binary link */
AtomIndex*
atomindexbuild(AtomSpace *as)
{
	AtomIndex *ix;
	Atom *a;
	int i;

	if(as == nil)
		return nil;

	ix = atomindexcreate();
	if(ix == nil)
		return nil;

	lock(as);
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a == nil || a->noutgoing != 2 || a->outgoing == nil)
			continue;
		if(atomindexadd(ix, a->outgoing[0]) < 0 ||
		   atomindexadd(ix, a->outgoing[1]) < 0){
			unlock(as);
			atomindexfree(ix);
			return nil;
		}
	}
	unlock(as);

	return ix;
}

/* ============================================================
 * Link Weights
 * ============================================================ */

/* Weight of an atom: first float of its Value under key, else 1.0 */
double
atomweight(Atom *a, Atom *key)
{
	Value *val;

	val = atomgetvalue(a, key);
	if(val == nil || val->n < 1)
		return 1.0;
	return val->v[0];
}

/* Store w on a as a one-float Value under key */
int
atomsetweight(Atom *a, Atom *key, double w)
{
	Value *val;
	int r;

	val = valuenew(&w, 1);
	if(val == nil)
		return -1;
	r = atomsetvalue(a, key, val);
	valuefree(val);
	return r;
}

/* ============================================================
 * Relations
 * ============================================================ */

/* The binary link (linktype x y), or nil */
Atom*
atomrelfindlink(AtomSpace *as, int linktype, Atom *x, Atom *y)
{
	Atom *a;
	int i;

	if(as == nil || x == nil || y == nil)
		return nil;

	lock(as);
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a != nil && a->type == linktype && a->noutgoing == 2 &&
		   a->outgoing != nil && a->outgoing[0] == x && a->outgoing[1] == y){
			unlock(as);
			return a;
		}
	}
	unlock(as);
	return nil;
}

/*
 * Build the relation of one link type: an ix->n by ix->n tensor
 * whose entry [i,j] is the weight of the link (linktype a_i a_j).
 * With a nil key every existing link weighs 1.
 */
TensorRelation*
atomrelbuild(AtomSpace *as, AtomIndex *ix, int linktype, Atom *key)
{
	TensorRelation *rel;
	Atom *a;
	float *data;
	char name[32];
	int sizes[2];
	int i, x, y;

	if(as == nil || ix == nil)
		return nil;

	/* tensors cannot be empty */
	sizes[0] = sizes[1] = ix->n > 0 ? ix->n : 1;

	snprint(name, sizeof(name), "link%d", linktype);
	rel = tensorrelcreate(name, 2, sizes);
	if(rel == nil)
		return nil;

	data = (float*)rel->tensor->data;

	lock(as);
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a == nil || a->type != linktype || a->noutgoing != 2 ||
		   a->outgoing == nil)
			continue;

		x = atomindexfind(ix, a->outgoing[0]);
		y = atomindexfind(ix, a->outgoing[1]);
		if(x < 0 || y < 0)
			continue;

		data[x * sizes[1] + y] = key != nil ? atomweight(a, key) : 1.0;
	}
	unlock(as);

	return rel;
}

/*
 * Write a relation back: every entry above threshold that has no
 * link yet becomes a link (linktype a_i a_j) weighing that entry.
 * Links that already exist keep their weight.  Returns the number
 * of links created, or -1 on error.
 */
int
atomrelstore(TensorRelation *rel, AtomSpace *as, AtomIndex *ix,
	int linktype, Atom *key, double threshold)
{
	Atom *outgoing[2];
	Atom *link;
	float *data;
	int i, j, n, ncreated;

	if(rel == nil || rel->tensor == nil || as == nil || ix == nil ||
	   rel->arity != 2)
		return -1;

	n = ix->n;
	if(rel->domainsizes[0] < n || rel->domainsizes[1] < n)
		return -1;

	data = (float*)rel->tensor->data;
	ncreated = 0;

	for(i = 0; i < n; i++){
		for(j = 0; j < n; j++){
			float w = data[i * rel->domainsizes[1] + j];

			if(w <= threshold)
				continue;
			/* weights only rise: an existing link takes w if it is more */
			link = atomrelfindlink(as, linktype, ix->atoms[i], ix->atoms[j]);
			if(link != nil){
				if(key != nil && w > atomweight(link, key) + 1e-6){
					if(atomsetweight(link, key, w) < 0)
						return -1;
					ncreated++;
				}
				continue;
			}

			outgoing[0] = ix->atoms[i];
			outgoing[1] = ix->atoms[j];
			link = linkcreate(as, linktype, outgoing, 2);
			if(link == nil)
				return -1;
			if(key != nil && atomsetweight(link, key, w) < 0)
				return -1;
			ncreated++;
		}
	}

	return ncreated;
}

/* ============================================================
 * Embedding Integration with AtomSpace
 * ============================================================ */

/* Create embeddings for AtomSpace entities: row i is as->atoms[i] */
TensorEmbedding*
atomspaceembed(AtomSpace *as, int dims)
{
	TensorEmbedding *emb;
	int i;
	int shape[1];
	Tensor *vec;

	if(as == nil)
		return nil;

	emb = tensorembcreate(as->natoms, dims);
	if(emb == nil)
		return nil;

	/* Initialize embeddings for each atom */
	shape[0] = dims;
	for(i = 0; i < as->natoms; i++){
		Atom *a = as->atoms[i];
		if(a != nil && a->name != nil){
			tensorembsetname(emb, i, a->name);

			/* Initialize with random embedding */
			vec = tensorrand(1, shape);
			if(vec != nil){
				tensorembset(emb, i, vec);
				tensorfree(vec);
			}
		}
	}

	return emb;
}

/*
 * Convert embeddings made by atomspaceembed back to similarities:
 * named atoms whose rows are closer than 1.0 get a SimilarityLink
 * weighing 1/(1+distance), stored under key.  Returns the number of
 * links created, or -1 on error.
 */
int
embedtoatomspace(TensorEmbedding *emb, AtomSpace *as, Atom *key)
{
	Atom *outgoing[2];
	Atom *link;
	int i, j, n, ncreated;
	float dist;

	if(emb == nil || as == nil)
		return -1;

	/* links made here are appended to as->atoms: stop at the old end */
	n = emb->nobjects < as->natoms ? emb->nobjects : as->natoms;
	ncreated = 0;

	for(i = 0; i < n; i++){
		if(as->atoms[i] == nil || as->atoms[i]->name == nil)
			continue;

		for(j = i + 1; j < n; j++){
			if(as->atoms[j] == nil || as->atoms[j]->name == nil)
				continue;

			dist = tensorembdist(emb, i, j);
			if(dist >= 1.0)
				continue;

			outgoing[0] = as->atoms[i];
			outgoing[1] = as->atoms[j];
			if(atomrelfindlink(as, SimilarityLink, outgoing[0], outgoing[1]) != nil)
				continue;

			link = linkcreate(as, SimilarityLink, outgoing, 2);
			if(link == nil)
				return -1;
			if(key != nil && atomsetweight(link, key, 1.0 / (1.0 + dist)) < 0)
				return -1;
			ncreated++;
		}
	}

	return ncreated;
}
