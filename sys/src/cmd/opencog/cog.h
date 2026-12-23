/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * opencog for Plan 9: a small AtomSpace with pattern matching,
 * tensor-logic inference and ECAN-style attention, served over 9P.
 *
 * The same files, requests and replies are implemented in Limbo
 * for Inferno (cogfernos: appl/lib/opencog.b, appl/cmd/cogfs.b).
 * See README for the shared protocol.
 */

typedef struct Atom Atom;
typedef struct Buf Buf;
typedef struct Conv Conv;
typedef struct Match Match;
typedef struct Space Space;
typedef struct Term Term;
typedef struct Val Val;

enum {
	Nhash	= 1<<14,
	Maxvar	= 32,
	Funds	= 10000,	/* total attention in circulation */
	Focus	= 10,		/* default size of attentional focus */
};

/* files served; also the kinds of conversation */
enum {
	Fctl,
	Fatoms,
	Fquery,
	Ftln,
	Fecan,
	Fstats,
	Nfile,
};

/* a value of an atom: numbers kept under a key, which is an atom */
struct Val {
	Atom	*key;
	double	*v;
	int	n;
	Val	*next;
};

struct Atom {
	int	id;
	char	*type;	/* interned */
	char	*name;	/* nil for a link */
	Atom	**out;
	int	nout;
	Atom	**in;	/* links that hold this atom */
	int	nin;
	int	maxin;
	int	hasvar;	/* is or holds a Variable: a pattern, not a fact */
	Val	*vals;	/* in the order their keys were first set */
	int	sti;
	Atom	*hash;
};

struct Space {
	Atom	**atoms;	/* in order of creation; id is the index */
	int	natoms;
	int	maxatoms;
	Atom	*hash[Nhash];
	int	funds;
};

/*
 * a parsed expression, not (yet) in any space.
 * (FloatValue n ...) is not an atom: it has numbers and isval set.
 */
struct Term {
	char	*type;	/* interned */
	char	*name;	/* nil for a link */
	Term	**kid;
	int	nkid;
	int	isval;
	double	*num;
	int	nnum;
};

struct Buf {
	char	*s;
	int	n;
	int	max;
};

/* state of one open file */
struct Conv {
	Space	*sp;
	int	file;
	int	replied;	/* reply is valid */
	Buf	pend;		/* unparsed tail of what was written to atoms */
	Buf	reply;
};

/*
 * a search for the ways some clauses are all atoms of the space.
 * atoms that hold variables are patterns, and are never matched.
 */
struct Match {
	Space	*sp;
	int	natoms;		/* atoms present when the search began */
	Term	**clause;
	int	nclause;
	Atom	**found;	/* atom matched by each clause */
	char	*var[Maxvar];
	Atom	*val[Maxvar];
	int	nvar;
	void	(*each)(Match*);	/* called for each solution */
	void	*aux;
};

extern char *filenames[Nfile];
extern char Tvariable[], Tand[], Tbind[], Tsetvalue[], Tfloatvalue[];
extern char Trule[], Tmaxrule[], Tpredicate[];
extern char Weight[];
extern char Esyntax[];

/* atom.c */
char*	intern(char*);
Space*	newspace(void);
void	clearspace(Space*);
Atom*	addnode(Space*, char*, char*);
Atom*	addlink(Space*, char*, Atom**, int);
Atom*	findnode(Space*, char*, char*);
Atom*	findlink(Space*, char*, Atom**, int);
Val*	getvalue(Atom*, Atom*);
void	setvalue(Atom*, Atom*, double*, int);

/* sexp.c */
void	bufadd(Buf*, char*, int);
void	bufprint(Buf*, char*, ...);
void	bufreset(Buf*);
Term*	parse(char**);
Term*	toterm(Atom*);
void	freeterm(Term*);
Atom*	addterm(Space*, Term*);
Atom*	findterm(Space*, Term*);
void	printatom(Buf*, Atom*);
void	printset(Buf*, Atom*, Atom*);
void	printvalues(Buf*, Atom*);
char*	skipws(char*);

/* match.c */
char*	matchvars(Match*, Term*, int);
void	matchrun(Match*);
Atom*	matchinst(Match*, Term*);
char*	query(Space*, Term*, Buf*);

/* tln.c */
void	rules(Space*, Buf*);
char*	tlnreq(Space*, char*, Buf*);

/* shape.c */
char*	shapereq(char*, Buf*);

/* ecan.c */
char*	ecanreq(Space*, char*, Buf*);
void	focus(Space*, int, Buf*);
int	totalsti(Space*);

/* conv.c */
Conv*	newconv(Space*, int);
void	freeconv(Conv*);
char*	convwrite(Conv*, char*, int);
void	convread(Conv*);
int	runscript(Space*, int, int);
