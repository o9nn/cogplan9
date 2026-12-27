/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Cognitive Device Driver - devcog
 * 
 * Revolutionary kernel-level cognitive processing device.
 * Makes thinking, reasoning, and intelligence fundamental kernel services.
 * 
 * Inspired by Inferno's Dis VM, this implements a Cognitive Virtual Machine
 * at the kernel level where cognitive operations are first-class OS primitives.
 * 
 * Files exposed:
 *   #Σ/clone     - Allocate new cognitive context
 *   #Σ/atomspace - Kernel AtomSpace operations
 *   #Σ/tln       - Kernel TLN inference
 *   #Σ/ecan      - Kernel attention allocation
 *   #Σ/cogvm     - Cognitive VM state
 *   #Σ/stats     - Cognitive statistics
 *
 * The AtomSpace is the one kernel AtomSpace of cogatom.c
 * (CogAtom/CogAtomSpace in portdat.h), used through portfns.h.
 */

#include	"u.h"
#include	"../port/lib.h"
#include	"mem.h"
#include	"dat.h"
#include	"fns.h"
#include	"../port/error.h"

/* Cognitive Context - Per-process cognitive state */
typedef struct CogContext CogContext;
struct CogContext
{
	int	ref;		/* Reference count */
	int	ctxid;		/* Context ID */
	CogAtomSpace *as;	/* AtomSpace reference */
	short	stitotal;	/* STI budget */
	short	ltitotal;	/* LTI budget */
	Lock;
};

/* Cognitive VM State - Kernel-level cognitive processor */
typedef struct CogVMState CogVMState;
struct CogVMState
{
	int	running;	/* VM running flag */
	ulong	ncycles;		/* Cognitive cycles executed */
	ulong	allocations;	/* Attention allocations */
	Lock;
};

enum
{
	/* Atom types */
	AtomNode = 1,
	ConceptNode,
	PredicateNode,
	InheritanceLink,
	SimilarityLink,
	EvaluationLink,

	/* File QIDs */
	Qdir = 0,
	Qclone,
	Qatomspace,
	Qtln,
	Qecan,
	Qcogvm,
	Qstats,
	Qctl,

	/* Max atoms */
	MaxAtoms = 1000000,	/* 1 million atoms in kernel */
};

static Dirtab cogdir[] =
{
	".",		{Qdir, 0, QTDIR},	0,	DMDIR|0555,
	"clone",	{Qclone},		0,	0666,
	"atomspace",	{Qatomspace},		0,	0666,
	"tln",		{Qtln},			0,	0666,
	"ecan",		{Qecan},		0,	0666,
	"cogvm",	{Qcogvm},		0,	0444,
	"stats",	{Qstats},		0,	0444,
	"ctl",		{Qctl},			0,	0666,
};

/* Global kernel cognitive state */
static struct {
	CogVMState	vmstate;
	CogContext	**contexts;
	int		ncontexts;
	int		maxcontexts;
	QLock;
} cogkernel;

static char Ecogmem[] = "out of cognitive memory";
static char Ebadcmd[] = "bad cognitive command";
static char Enoatom[] = "atom not found";

/* last result written to #Σ/tln, returned by reading it */
static struct {
	Lock;
	char	buf[128];
	char	fw[32];	/* a weight as text, under the same lock */
} tlnresult;

/* Find atom by ID string */
static CogAtom*
atomarg(char *s)
{
	CogAtom *a;

	a = cogfind(strtoul(s, nil, 0));
	if(a == nil)
		error(Enoatom);
	return a;
}

/* Cognitive VM cycle */
static void
cogvmcycle(void)
{
	lock(&cogkernel.vmstate);
	cogkernel.vmstate.ncycles++;
	unlock(&cogkernel.vmstate);
}

static void
coginit(void)
{
	cogatomspaceinit();	/* no-op if main already did it */
	cogkernel.vmstate.running = 1;
	cogkernel.vmstate.ncycles = 0;
	cogkernel.vmstate.allocations = 0;
	cogkernel.maxcontexts = 1024;
	cogkernel.contexts = malloc(cogkernel.maxcontexts * sizeof(CogContext*));
	cogkernel.ncontexts = 0;
}

static Chan*
cogattach(char *spec)
{
	return devattach(L'Σ', spec);
}

static Walkqid*
cogwalk(Chan *c, Chan *nc, char **name, int nname)
{
	return devwalk(c, nc, name, nname, cogdir, nelem(cogdir), devgen);
}

static int
cogstat(Chan *c, uchar *db, int n)
{
	return devstat(c, db, n, cogdir, nelem(cogdir), devgen);
}

static Chan*
cogopen(Chan *c, int omode)
{
	return devopen(c, omode, cogdir, nelem(cogdir), devgen);
}

static void
cogclose(Chan*)
{
}

static long
cogread(Chan *c, void *va, long n, vlong off)
{
	char *buf, *p, *e;
	CogAtomSpace *as;
	CogAtom **focus;
	ulong i;
	int nfocus;
	char tln[sizeof tlnresult.buf];

	switch((ulong)c->qid.path) {
	case Qdir:
		return devdirread(c, va, n, cogdir, nelem(cogdir), devgen);

	case Qatomspace:
		buf = malloc(8192);
		if(buf == nil)
			error(Ecogmem);
		p = buf;
		e = buf + 8192;
		
		as = cogatomspace();
		lock(as);
		p = seprint(p, e, "atoms: %lud/%lud\n", as->natoms, as->maxatoms);
		for(i = 0; i < as->natoms && i < 100; i++) {
			CogAtom *a = as->atoms[i];
			char fw[32];

			p = seprint(p, e, "atom %lud: type=%d name=%s weight=%s av=(%d,%d)\n",
				a->id, a->type, a->name, cogftoa(fw, sizeof fw, a->weight, 2), a->sti, a->lti);
		}
		unlock(as);
		
		n = readstr(off, va, n, buf);
		free(buf);
		return n;

	case Qtln:
		/* copy out first: readstr may fault on user memory */
		lock(&tlnresult);
		memmove(tln, tlnresult.buf, sizeof tln);
		unlock(&tlnresult);
		return readstr(off, va, n, tln);

	case Qecan:
		buf = malloc(8192);
		if(buf == nil)
			error(Ecogmem);
		p = buf;
		e = buf + 8192;
		focus = cogecanfocus(&nfocus);
		p = seprint(p, e, "focus: %d\n", nfocus);
		for(i = 0; i < nfocus; i++)
			p = seprint(p, e, "atom %lud: sti=%d\n", focus[i]->id, focus[i]->sti);
		free(focus);
		n = readstr(off, va, n, buf);
		free(buf);
		return n;

	case Qcogvm:
		buf = malloc(1024);
		if(buf == nil)
			error(Ecogmem);
		lock(&cogkernel.vmstate);
		seprint(buf, buf+1024, "running: %d\ncycles: %lud\ninferences: %lud\nallocations: %lud\n",
			cogkernel.vmstate.running, cogkernel.vmstate.ncycles,
			cogtlninferences(), cogkernel.vmstate.allocations);
		unlock(&cogkernel.vmstate);
		n = readstr(off, va, n, buf);
		free(buf);
		return n;

	case Qstats:
		buf = malloc(2048);
		if(buf == nil)
			error(Ecogmem);
		as = cogatomspace();
		lock(as);
		i = as->natoms;
		unlock(as);
		seprint(buf, buf+2048, 
			"Kernel Cognitive Statistics\n"
			"===========================\n"
			"AtomSpace:\n"
			"  Total atoms: %lud\n"
			"  Max atoms: %lud\n"
			"  Memory: %lud KB\n"
			"Cognitive VM:\n"
			"  Cycles: %lud\n"
			"  Inferences: %lud\n"
			"  Attention updates: %lud\n"
			"Contexts: %d\n",
			i, as->maxatoms, (i * sizeof(CogAtom)) / 1024,
			cogkernel.vmstate.ncycles, cogtlninferences(),
			cogkernel.vmstate.allocations, cogkernel.ncontexts);
		n = readstr(off, va, n, buf);
		free(buf);
		return n;
	}

	error(Egreg);
	return 0;
}

static long
cogwrite(Chan *c, void *va, long n, vlong)
{
	char *cmd;
	Cmdbuf *cb;
	CogAtom *atom, *ab, *bc, *in[2], *res[MAXINFERATOMS];
	int type, nres;
	float w;

	switch((ulong)c->qid.path) {
	case Qatomspace:
		cb = parsecmd(va, n);
		if(waserror()) {
			free(cb);
			nexterror();
		}
		if(cb->nf < 1)
			error(Ebadcmd);
		cmd = cb->f[0];
		
		if(strcmp(cmd, "create") == 0) {
			if(cb->nf < 3)
				error(Ebadcmd);
			type = atoi(cb->f[1]);
			atom = cogcreate(type, cb->f[2]);
			if(atom == nil)
				error(Ecogmem);
			cogvmcycle();
		}
		else if(strcmp(cmd, "link") == 0) {
			/* link type id0 id1: a binary link, the shape TLN joins */
			if(cb->nf < 4)
				error(Ebadcmd);
			type = atoi(cb->f[1]);
			in[0] = atomarg(cb->f[2]);
			in[1] = atomarg(cb->f[3]);
			atom = coglink(type, in, 2);
			if(atom == nil)
				error(Ecogmem);
			cogvmcycle();
		}
		else if(strcmp(cmd, "setweight") == 0) {
			if(cb->nf < 3)
				error(Ebadcmd);
			atom = atomarg(cb->f[1]);
			atom->weight = cogstrtof(cb->f[2]);
		}
		else if(strcmp(cmd, "delete") == 0) {
			if(cb->nf < 2)
				error(Ebadcmd);
			cogdelete(atomarg(cb->f[1]));
		}
		else
			error(Ebadcmd);
		
		poperror();
		free(cb);
		break;

	case Qtln:
		cb = parsecmd(va, n);
		if(waserror()) {
			free(cb);
			nexterror();
		}
		if(cb->nf < 1)
			error(Ebadcmd);
		cmd = cb->f[0];
		
		if(strcmp(cmd, "deduction") == 0) {
			if(cb->nf < 3)
				error(Ebadcmd);
			ab = atomarg(cb->f[1]);
			bc = atomarg(cb->f[2]);
			in[0] = ab;
			in[1] = bc;
			nres = cogtlninfer(TlnDeduction, in, 2, res);
			lock(&tlnresult);
			if(nres > 0)
				snprint(tlnresult.buf, sizeof tlnresult.buf, "deduction %lud %lud -> %lud weight %s\n",
					ab->id, bc->id, res[0]->id,
					cogftoa(tlnresult.fw, sizeof tlnresult.fw, res[0]->weight, 4));
			else{
				/* not a chain AB, BC: just the product, one term of the join */
				w = cogtlnjoin(ab, bc);
				snprint(tlnresult.buf, sizeof tlnresult.buf, "join %lud %lud = %s\n",
					ab->id, bc->id, cogftoa(tlnresult.fw, sizeof tlnresult.fw, w, 4));
			}
			unlock(&tlnresult);
			cogvmcycle();
		}
		else
			error(Ebadcmd);
		
		poperror();
		free(cb);
		break;

	case Qecan:
		cb = parsecmd(va, n);
		if(waserror()) {
			free(cb);
			nexterror();
		}
		if(cb->nf < 1)
			error(Ebadcmd);
		cmd = cb->f[0];
		
		if(strcmp(cmd, "update") == 0) {
			cogecanupdate();
			lock(&cogkernel.vmstate);
			cogkernel.vmstate.allocations++;
			unlock(&cogkernel.vmstate);
			cogvmcycle();
		}
		else if(strcmp(cmd, "allocate") == 0) {
			if(cb->nf < 3)
				error(Ebadcmd);
			atom = atomarg(cb->f[1]);
			cogecanstimulate(atom, atoi(cb->f[2]));
			lock(&cogkernel.vmstate);
			cogkernel.vmstate.allocations++;
			unlock(&cogkernel.vmstate);
			cogvmcycle();
		}
		else
			error(Ebadcmd);
		
		poperror();
		free(cb);
		break;

	case Qctl:
		cb = parsecmd(va, n);
		if(waserror()) {
			free(cb);
			nexterror();
		}
		if(cb->nf < 1)
			error(Ebadcmd);
		cmd = cb->f[0];
		
		if(strcmp(cmd, "start") == 0) {
			lock(&cogkernel.vmstate);
			cogkernel.vmstate.running = 1;
			unlock(&cogkernel.vmstate);
		}
		else if(strcmp(cmd, "stop") == 0) {
			lock(&cogkernel.vmstate);
			cogkernel.vmstate.running = 0;
			unlock(&cogkernel.vmstate);
		}
		else if(strcmp(cmd, "reset") == 0) {
			/* Free all atoms; also zeroes the inference count */
			cogatomspacereset();
			lock(&cogkernel.vmstate);
			cogkernel.vmstate.ncycles = 0;
			cogkernel.vmstate.allocations = 0;
			unlock(&cogkernel.vmstate);
		}
		else
			error(Ebadcmd);
		
		poperror();
		free(cb);
		break;

	default:
		error(Egreg);
	}

	return n;
}

Dev cogdevtab = {
	L'Σ',
	"cog",

	devreset,
	coginit,
	devshutdown,
	cogattach,
	cogwalk,
	cogstat,
	cogopen,
	devcreate,
	cogclose,
	cogread,
	devbread,
	cogwrite,
	devbwrite,
	devremove,
	devwstat,
};
