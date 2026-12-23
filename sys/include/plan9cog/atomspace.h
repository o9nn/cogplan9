/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Plan9Cog AtomSpace Integration
 * AtomSpace header for cognitive knowledge representation
 * Based on OpenCog Collection (OCC) integration
 */

#ifndef _ATOMSPACE_H_
#define _ATOMSPACE_H_ 1

#pragma src "/sys/src/libatomspace"
#pragma lib "libatomspace.a"

typedef struct Atom Atom;
typedef struct AtomSpace AtomSpace;
typedef struct Value Value;
typedef struct AtomValue AtomValue;
typedef struct AttentionValue AttentionValue;

/* Atom Types */
enum {
	AtomNode = 1,
	AtomLink,
	ConceptNode,
	PredicateNode,
	EvaluationLink,
	InheritanceLink,
	SimilarityLink,
	ImplicationLink,
	ExecutionLink,
	ListLink,
};

/* Value - a vector of floats, as OpenCog's FloatValue */
struct Value {
	int	n;		/* number of floats */
	double	*v;		/* the floats */
};

/* One (key, Value) entry of an atom's value table */
struct AtomValue {
	Atom		*key;	/* key atom */
	Value		*val;	/* value stored under the key */
	AtomValue	*next;
};

/* Attention Value (ECAN - Economic Attention Network) */
struct AttentionValue {
	short sti;		/* Short-term importance */
	short lti;		/* Long-term importance */
	short vlti;		/* Very long-term importance */
};

/* Atom - fundamental unit of knowledge */
struct Atom {
	ulong id;		/* unique atom identifier */
	int type;		/* atom type */
	char *name;		/* atom name (for nodes) */
	Atom **outgoing;	/* outgoing set (for links) */
	int noutgoing;		/* number of outgoing atoms */
	AtomValue *values;	/* key -> Value table */
	AttentionValue av;	/* attention value */
};

/* AtomSpace - hypergraph knowledge base */
struct AtomSpace {
	Atom **atoms;		/* array of atoms */
	int natoms;		/* number of atoms */
	int maxatoms;		/* maximum atoms */
	Lock;			/* atomspace lock */
};

/* AtomSpace operations */
AtomSpace*	atomspacecreate(void);
void		atomspacefree(AtomSpace *as);
Atom*		atomcreate(AtomSpace *as, int type, char *name);
Atom*		linkcreate(AtomSpace *as, int type, Atom **outgoing, int n);
Atom*		atomfind(AtomSpace *as, ulong id);
int		atomdelete(AtomSpace *as, ulong id);
AttentionValue	atomgetattention(Atom *a);
void		atomsetattention(Atom *a, AttentionValue av);

/* Values: each atom carries a table of key atom -> Value */
Value*		valuenew(double *v, int n);		/* copies v */
void		valuefree(Value *val);
int		atomsetvalue(Atom *a, Atom *key, Value *val);	/* copies val; nil removes the key */
Value*		atomgetvalue(Atom *a, Atom *key);		/* nil if none; owned by the atom */

/* Query operations */
typedef int (*AtomPredicate)(Atom *a, void *arg);
Atom**		atomquery(AtomSpace *as, AtomPredicate pred, void *arg, int *n);
Atom**		atomgetincoming(AtomSpace *as, Atom *a, int *n);

/* Pattern matching */
typedef struct Pattern Pattern;
struct Pattern {
	int type;
	char *name;
	Pattern **outgoing;
	int noutgoing;
	int wildcard;
};

Atom**		atommatch(AtomSpace *as, Pattern *pat, int *n);

/* Serialization */
int		atomspaceexport(AtomSpace *as, int fd);
AtomSpace*	atomspaceimport(int fd);
int		atomspaceexportfile(AtomSpace *as, char *path);
AtomSpace*	atomspaceimportfile(char *path);
int		atomspacemerge(AtomSpace *dst, AtomSpace *src);

/* AtomSpace IPC - for distributed cognitive processing */
enum {
	CogAtomCreate = 1,
	CogAtomDelete,
	CogAtomUpdate,
	CogAtomQuery,
	CogAtomSync,
	CogTlnReason,
	CogEcanAlloc,
};

typedef struct CogMsg CogMsg;
struct CogMsg {
	int type;		/* message type */
	ulong atomid;		/* atom identifier */
	int atomtype;		/* atom type */
	char data[8192];	/* message data */
	int ndata;		/* data length */
};

int	cogsend(int fd, CogMsg *msg);
int	cogrecv(int fd, CogMsg *msg);

#endif /* _ATOMSPACE_H_ */
