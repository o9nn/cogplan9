/*
 * opencog for Plan 9: a small AtomSpace with pattern matching,
 * PLN-style inference and ECAN-style attention, served over 9P.
 *
 * The same files, requests and replies are implemented in Limbo
 * for Inferno (cogfernos: appl/lib/opencog.b, appl/cmd/cogfs.b).
 * See README for the shared protocol.
 */

typedef struct Atom Atom;
typedef struct Buf Buf;
typedef struct Conv Conv;
typedef struct Space Space;
typedef struct Term Term;
typedef struct Tv Tv;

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
	Fpln,
	Fecan,
	Fstats,
	Nfile,
};

struct Tv {
	double	s;	/* strength */
	double	c;	/* confidence; 0 means no evidence */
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
	Tv	tv;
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

/* a parsed expression, not (yet) in any space */
struct Term {
	char	*type;	/* interned */
	char	*name;	/* nil for a link */
	Term	**kid;
	int	nkid;
	int	hastv;
	Tv	tv;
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

extern char *filenames[Nfile];
extern char Tvariable[], Tand[], Tbind[], Tinh[], Timp[];
extern char Esyntax[];

/* atom.c */
char*	intern(char*);
Space*	newspace(void);
void	clearspace(Space*);
Atom*	addnode(Space*, char*, char*);
Atom*	addlink(Space*, char*, Atom**, int);
Atom*	findnode(Space*, char*, char*);
Atom*	findlink(Space*, char*, Atom**, int);
int	isdefault(Tv);

/* sexp.c */
void	bufadd(Buf*, char*, int);
void	bufprint(Buf*, char*, ...);
void	bufreset(Buf*);
Term*	parse(char**);
void	freeterm(Term*);
Atom*	addterm(Space*, Term*);
Atom*	findterm(Space*, Term*);
void	printatom(Buf*, Atom*, int);
char*	skipws(char*);

/* match.c */
char*	query(Space*, Term*, Buf*);

/* pln.c */
Tv	deduction(Tv, Tv, Tv, Tv);
Tv	modusponens(Tv, Tv);
Tv	revision(Tv, Tv);
char*	plnreq(Space*, char*, Buf*);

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
