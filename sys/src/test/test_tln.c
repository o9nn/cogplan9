/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Unit Tests for Tensor Logic Networks
 * Tests the AtomSpace <-> tensor bridge and TLN inference
 */

#include <u.h>
#include <libc.h>
#include <plan9cog/atomspace.h>
#include <plan9cog/tensorlogic.h>

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) void test_##name(void)
#define RUN_TEST(name) do { \
	int failed = tests_failed; \
	tests_run++; \
	print("  Running %s... ", #name); \
	test_##name(); \
	if(tests_failed == failed){ \
		print("PASSED\n"); \
		tests_passed++; \
	} \
} while(0)

#define ASSERT(cond) do { \
	if(!(cond)) { \
		print("FAILED\n"); \
		print("    Assertion failed: %s\n", #cond); \
		print("    at line %d\n", __LINE__); \
		tests_failed++; \
		return; \
	} \
} while(0)

#define ASSERT_EQ(a, b) ASSERT((a) == (b))
#define ASSERT_NULL(a) ASSERT((a) == nil)
#define ASSERT_NOT_NULL(a) ASSERT((a) != nil)
#define FLOAT_EQ(a, b) (((a) - (b)) < 0.0001 && ((b) - (a)) < 0.0001)
#define ASSERT_FLOAT_EQ(a, b) ASSERT(FLOAT_EQ(a, b))

static Atom*
mklink(AtomSpace *as, int type, Atom *x, Atom *y)
{
	Atom *out[2];

	out[0] = x;
	out[1] = y;
	return linkcreate(as, type, out, 2);
}

/* ========== Link Weight Tests ========== */

TEST(weight_default)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);
	Atom *a = atomcreate(as, ConceptNode, "a");

	/* an atom without a Value under the key weighs 1 */
	ASSERT_FLOAT_EQ(atomweight(a, key), 1.0);
	ASSERT_FLOAT_EQ(atomweight(a, nil), 1.0);

	atomspacefree(as);
}

TEST(weight_set_get)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Value *val;

	ASSERT_EQ(atomsetweight(a, key, 0.3), 0);
	ASSERT_FLOAT_EQ(atomweight(a, key), 0.3);

	/* the weight is a one-float Value under the key */
	val = atomgetvalue(a, key);
	ASSERT_NOT_NULL(val);
	ASSERT_EQ(val->n, 1);

	atomspacefree(as);
}

TEST(weight_key_unique)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);

	ASSERT_NOT_NULL(key);
	ASSERT_EQ(key->type, PredicateNode);
	ASSERT_EQ(tlnweightkey(as), key);
	ASSERT_EQ(as->natoms, 1);

	atomspacefree(as);
}

/* ========== Atom Index Tests ========== */

TEST(index_add_find)
{
	AtomSpace *as = atomspacecreate();
	AtomIndex *ix = atomindexcreate();
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");

	ASSERT_NOT_NULL(ix);
	ASSERT_EQ(atomindexfind(ix, a), -1);
	ASSERT_EQ(atomindexadd(ix, a), 0);
	ASSERT_EQ(atomindexadd(ix, b), 1);
	ASSERT_EQ(atomindexadd(ix, a), 0);
	ASSERT_EQ(atomindexfind(ix, b), 1);
	ASSERT_EQ(ix->n, 2);

	atomindexfree(ix);
	atomspacefree(as);
}

TEST(index_build)
{
	AtomSpace *as = atomspacecreate();
	AtomIndex *ix;
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *lonely = atomcreate(as, ConceptNode, "lonely");

	mklink(as, InheritanceLink, a, b);
	ix = atomindexbuild(as);

	/* only the ends of binary links are indexed */
	ASSERT_NOT_NULL(ix);
	ASSERT_EQ(ix->n, 2);
	ASSERT_EQ(atomindexfind(ix, a), 0);
	ASSERT_EQ(atomindexfind(ix, b), 1);
	ASSERT_EQ(atomindexfind(ix, lonely), -1);

	atomindexfree(ix);
	atomspacefree(as);
}

/* ========== Relation Tests ========== */

TEST(rel_build)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *c = atomcreate(as, ConceptNode, "c");
	AtomIndex *ix;
	TensorRelation *rel;
	float *d;

	atomsetweight(mklink(as, InheritanceLink, a, b), key, 0.4);
	mklink(as, InheritanceLink, b, c);		/* no Value: weighs 1 */
	mklink(as, SimilarityLink, a, c);		/* another relation */

	ix = atomindexbuild(as);
	rel = atomrelbuild(as, ix, InheritanceLink, key);
	ASSERT_NOT_NULL(rel);
	ASSERT_EQ(rel->arity, 2);
	ASSERT_EQ(rel->domainsizes[0], 3);

	d = (float*)rel->tensor->data;
	ASSERT_FLOAT_EQ(d[0*3 + 1], 0.4);	/* a -> b */
	ASSERT_FLOAT_EQ(d[1*3 + 2], 1.0);	/* b -> c */
	ASSERT_FLOAT_EQ(d[0*3 + 2], 0.0);	/* a -> c is absent here */
	ASSERT_FLOAT_EQ(d[1*3 + 0], 0.0);	/* direction matters */

	tensorrelfree(rel);
	atomindexfree(ix);
	atomspacefree(as);
}

TEST(rel_build_nokey)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	AtomIndex *ix;
	TensorRelation *rel;
	float *d;

	atomsetweight(mklink(as, InheritanceLink, a, b), key, 0.4);

	/* with a nil key the relation is Boolean */
	ix = atomindexbuild(as);
	rel = atomrelbuild(as, ix, InheritanceLink, nil);
	ASSERT_NOT_NULL(rel);
	d = (float*)rel->tensor->data;
	ASSERT_FLOAT_EQ(d[0*2 + 1], 1.0);

	tensorrelfree(rel);
	atomindexfree(ix);
	atomspacefree(as);
}

TEST(rel_store)
{
	AtomSpace *as = atomspacecreate();
	Atom *key = tlnweightkey(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *ab, *ba;
	AtomIndex *ix;
	TensorRelation *rel;
	float *d;
	int natoms;

	ab = mklink(as, InheritanceLink, a, b);
	atomsetweight(ab, key, 0.4);

	ix = atomindexbuild(as);
	rel = atomrelbuild(as, ix, InheritanceLink, key);
	d = (float*)rel->tensor->data;
	d[0*2 + 1] = 0.9;	/* a -> b: the link exists already */
	d[1*2 + 0] = 0.6;	/* b -> a: new */
	d[1*2 + 1] = 0.05;	/* b -> b: below threshold */

	natoms = as->natoms;
	ASSERT_EQ(atomrelstore(rel, as, ix, InheritanceLink, key, 0.1), 2);
	ASSERT_EQ(as->natoms, natoms + 1);

	/* an existing link rises to a greater weight */
	ASSERT_FLOAT_EQ(atomweight(ab, key), 0.9);

	ba = atomrelfindlink(as, InheritanceLink, b, a);
	ASSERT_NOT_NULL(ba);
	ASSERT_FLOAT_EQ(atomweight(ba, key), 0.6);
	ASSERT_NULL(atomrelfindlink(as, InheritanceLink, b, b));

	/* storing again changes nothing */
	ASSERT_EQ(atomrelstore(rel, as, ix, InheritanceLink, key, 0.1), 0);

	tensorrelfree(rel);
	atomindexfree(ix);
	atomspacefree(as);
}

/* ========== Inference Tests ========== */

TEST(tln_init)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);

	ASSERT_NOT_NULL(tln);
	ASSERT_EQ(tln->as, as);
	ASSERT_EQ(as->natoms, 0);	/* the atomspace is left alone */
	ASSERT_EQ(tln->nrules, 2);	/* the transitivity rules */
	ASSERT_NULL(tlninit(nil));

	tlnfree(tln);
	tlnfree(nil);
	atomspacefree(as);
}

TEST(tln_forward_empty)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);

	ASSERT_EQ(tlnforward(tln, 0), 0);
	ASSERT_EQ(as->natoms, 0);
	ASSERT_EQ(tlnforward(nil, 0), -1);

	tlnfree(tln);
	atomspacefree(as);
}

TEST(tln_forward_transitive)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *c = atomcreate(as, ConceptNode, "c");
	Atom *d = atomcreate(as, ConceptNode, "d");

	atomsetweight(mklink(as, InheritanceLink, a, b), tlnweightkey(as), 0.9);
	atomsetweight(mklink(as, InheritanceLink, b, c), tlnweightkey(as), 0.8);
	atomsetweight(mklink(as, InheritanceLink, c, d), tlnweightkey(as), 0.7);

	/* the closure of a chain of 4 adds a->c, b->d, a->d */
	ASSERT_EQ(tlnforward(tln, 0), 3);

	/*
	 * the default rules sum products of weights, kept to 1:
	 * a->d has two paths of 0.9*0.56 and 0.72*0.7, 1.008 in all
	 */
	ASSERT_FLOAT_EQ(tlnquery(tln, InheritanceLink, a, c), 0.72);
	ASSERT_FLOAT_EQ(tlnquery(tln, InheritanceLink, b, d), 0.56);
	ASSERT_FLOAT_EQ(tlnquery(tln, InheritanceLink, a, d), 1.0);

	/* premises keep their weights, and nothing runs backwards */
	ASSERT_FLOAT_EQ(tlnquery(tln, InheritanceLink, a, b), 0.9);
	ASSERT_FLOAT_EQ(tlnquery(tln, InheritanceLink, d, a), 0.0);

	/* a fixpoint: nothing more to derive */
	ASSERT_EQ(tlnforward(tln, 0), 0);
	ASSERT_EQ(tln->nderived, 3);

	tlnfree(tln);
	atomspacefree(as);
}

TEST(tln_forward_maxsteps)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *c = atomcreate(as, ConceptNode, "c");
	Atom *d = atomcreate(as, ConceptNode, "d");
	Atom *e = atomcreate(as, ConceptNode, "e");

	mklink(as, ImplicationLink, a, b);
	mklink(as, ImplicationLink, b, c);
	mklink(as, ImplicationLink, c, d);
	mklink(as, ImplicationLink, d, e);

	/* one step joins paths of length 2 only */
	ASSERT_EQ(tlnforward(tln, 1), 3);
	ASSERT_FLOAT_EQ(tlnquery(tln, ImplicationLink, a, c), 1.0);
	ASSERT_FLOAT_EQ(tlnquery(tln, ImplicationLink, a, e), 0.0);

	/* the rest of the closure follows */
	ASSERT_EQ(tlnforward(tln, 0), 3);
	ASSERT_FLOAT_EQ(tlnquery(tln, ImplicationLink, a, e), 1.0);

	tlnfree(tln);
	atomspacefree(as);
}

TEST(tln_rule_product)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b1 = atomcreate(as, ConceptNode, "b1");
	Atom *b2 = atomcreate(as, ConceptNode, "b2");
	Atom *c = atomcreate(as, ConceptNode, "c");

	/* two paths from a to c */
	atomsetweight(mklink(as, EvaluationLink, a, b1), tlnweightkey(as), 0.5);
	atomsetweight(mklink(as, EvaluationLink, b1, c), tlnweightkey(as), 0.4);
	atomsetweight(mklink(as, EvaluationLink, a, b2), tlnweightkey(as), 0.2);
	atomsetweight(mklink(as, EvaluationLink, b2, c), tlnweightkey(as), 0.5);

	/* Sim[x,z] = sum_y Eval[x,y] * Eval[y,z] */
	ASSERT_NOT_NULL(tlnaddrule(tln, "paths",
		SimilarityLink, EvaluationLink, EvaluationLink, TensorNoOp));
	ASSERT_EQ(tln->nrules, 3);

	ASSERT_EQ(tlnforward(tln, 0), 1);
	ASSERT_FLOAT_EQ(tlnquery(tln, SimilarityLink, a, c), 0.5*0.4 + 0.2*0.5);

	tlnfree(tln);
	atomspacefree(as);
}

TEST(tln_rule_sigmoid)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *c = atomcreate(as, ConceptNode, "c");
	double w;

	atomsetweight(mklink(as, EvaluationLink, a, b), tlnweightkey(as), 2.0);
	atomsetweight(mklink(as, EvaluationLink, b, c), tlnweightkey(as), 1.0);

	tlnaddrule(tln, "soft", SimilarityLink, EvaluationLink, EvaluationLink, TensorSigmoid);

	/* only the supported entry becomes a link: sigmoid(0) = 0.5 does not */
	ASSERT_EQ(tlnforward(tln, 0), 1);
	w = tlnquery(tln, SimilarityLink, a, c);
	ASSERT_FLOAT_EQ(w, 1.0 / (1.0 + exp(-2.0)));
	ASSERT_FLOAT_EQ(tlnquery(tln, SimilarityLink, a, b), 0.0);
	ASSERT_NULL(atomrelfindlink(as, SimilarityLink, c, a));

	tlnfree(tln);
	atomspacefree(as);
}

TEST(tln_threshold)
{
	AtomSpace *as = atomspacecreate();
	TlnInference *tln = tlninit(as);
	Atom *a = atomcreate(as, ConceptNode, "a");
	Atom *b = atomcreate(as, ConceptNode, "b");
	Atom *c = atomcreate(as, ConceptNode, "c");

	atomsetweight(mklink(as, EvaluationLink, a, b), tlnweightkey(as), 0.3);
	atomsetweight(mklink(as, EvaluationLink, b, c), tlnweightkey(as), 0.3);

	tlnaddrule(tln, "weak", SimilarityLink, EvaluationLink, EvaluationLink, TensorNoOp);

	/* 0.09 is under the threshold: no link */
	tln->threshold = 0.5;
	ASSERT_EQ(tlnforward(tln, 0), 0);
	ASSERT_NULL(atomrelfindlink(as, SimilarityLink, a, c));

	tln->threshold = 0.0;
	ASSERT_EQ(tlnforward(tln, 0), 1);
	ASSERT_FLOAT_EQ(tlnquery(tln, SimilarityLink, a, c), 0.09);

	tlnfree(tln);
	atomspacefree(as);
}

/* ========== Main Test Runner ========== */

void
main(int argc, char *argv[])
{
	USED(argc);
	USED(argv);

	print("=== Tensor Logic Network Unit Tests ===\n\n");

	print("Link Weight Tests:\n");
	RUN_TEST(weight_default);
	RUN_TEST(weight_set_get);
	RUN_TEST(weight_key_unique);

	print("\nAtom Index Tests:\n");
	RUN_TEST(index_add_find);
	RUN_TEST(index_build);

	print("\nRelation Tests:\n");
	RUN_TEST(rel_build);
	RUN_TEST(rel_build_nokey);
	RUN_TEST(rel_store);

	print("\nInference Tests:\n");
	RUN_TEST(tln_init);
	RUN_TEST(tln_forward_empty);
	RUN_TEST(tln_forward_transitive);
	RUN_TEST(tln_forward_maxsteps);
	RUN_TEST(tln_rule_product);
	RUN_TEST(tln_rule_sigmoid);
	RUN_TEST(tln_threshold);

	print("\n=== Test Summary ===\n");
	print("Tests run: %d\n", tests_run);
	print("Tests passed: %d\n", tests_passed);
	print("Tests failed: %d\n", tests_failed);

	exits(tests_failed > 0 ? "FAIL" : nil);
}
