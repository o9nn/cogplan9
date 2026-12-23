/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Cognitive Process Extensions - devcogproc
 * 
 * Per-process cognitive namespace extensions for /proc
 * Exposes cognitive state as files under /proc/pid/cog/
 * 
 * Files exposed:
 *   /proc/<pid>/cog/atoms     - Process's relevant atoms
 *   /proc/<pid>/cog/focus     - Attentional focus
 *   /proc/<pid>/cog/goals     - OpenPsi goals
 *   /proc/<pid>/cog/beliefs   - Belief state
 *   /proc/<pid>/cog/ctl       - Control allocation
 *   /proc/<pid>/cog/stats     - Statistics
 * 
 * This leverages Plan 9's per-process namespace model for cognitive state.
 *
 * The device #Ψ serves these files for the calling process (dot).
 * The state is the process's CogProcExt (Proc->cogext, cogproc.c),
 * the same state the cognitive syscalls update: focus is the
 * cogfocus atom, inferences the coginfer count.
 */

#include	"u.h"
#include	"../port/lib.h"
#include	"mem.h"
#include	"dat.h"
#include	"fns.h"
#include	"../port/error.h"

enum
{
	/* Qid types for /proc/pid/cog/ */
	Qcogdir = 0,
	Qatoms,
	Qfocus,
	Qgoals,
	Qbeliefs,
	Qctl,
	Qstats,
};

static Dirtab cogprocdir[] =
{
	"atoms",	{Qatoms},	0,	0444,
	"focus",	{Qfocus},	0,	0644,
	"goals",	{Qgoals},	0,	0644,
	"beliefs",	{Qbeliefs},	0,	0644,
	"ctl",		{Qctl},		0,	0220,
	"stats",	{Qstats},	0,	0444,
};

/* The calling process's cognitive state */
static CogProcExt*
cogprocstate(Proc *p)
{
	if(p == nil || p->cogext == nil)
		error("no cognitive extension");
	return p->cogext;
}

/*
 * Generate directory listing for /proc/pid/cog/
 */
static int
cogprocgen(Chan *c, char *name, Dirtab *tab, int ntab, int i, Dir *dp)
{
	Qid qid;
	
	USED(name);
	USED(ntab);
	if(i == DEVDOTDOT){
		mkqid(&qid, Qcogdir, 0, QTDIR);
		devdir(c, qid, "#Ψ", 0, eve, 0555, dp);
		return 1;
	}
	
	if(i < 0 || i >= nelem(cogprocdir))
		return -1;
	
	tab = &cogprocdir[i];
	devdir(c, tab->qid, tab->name, tab->length, eve, tab->perm, dp);
	return 1;
}

static Chan*
cogprocattach(char *spec)
{
	return devattach(L'Ψ', spec);
}

/*
 * Walk into /proc/pid/cog/ directory
 */
static Walkqid*
cogprocwalk(Chan *c, Chan *nc, char **name, int nname)
{
	return devwalk(c, nc, name, nname, cogprocdir, nelem(cogprocdir), cogprocgen);
}

/*
 * Stat /proc/pid/cog/ files
 */
static int
cogprocstat(Chan *c, uchar *db, int n)
{
	return devstat(c, db, n, cogprocdir, nelem(cogprocdir), cogprocgen);
}

/*
 * Open /proc/pid/cog/ files
 */
static Chan*
cogprocopen(Chan *c, int omode)
{
	return devopen(c, omode, cogprocdir, nelem(cogprocdir), cogprocgen);
}

/*
 * Close /proc/pid/cog/ files
 */
static void
cogprocclose(Chan *c)
{
	USED(c);
}

/*
 * Read from /proc/pid/cog/ files
 */
static long
cogprocread(Chan *c, void *va, long n, vlong offset)
{
	Proc *p;
	CogProcExt *cs;
	char *buf, *s;
	int i;
	
	if(c->qid.type & QTDIR)
		return devdirread(c, va, n, cogprocdir, nelem(cogprocdir), cogprocgen);

	/* Get process from channel */
	p = up;  /* For now, only allow reading own process */
	cs = cogprocstate(p);
	
	switch((ulong)c->qid.path){
	case Qatoms:
		/* Return list of relevant atoms for this process */
		buf = smalloc(8192);
		s = buf;
		s += snprint(s, 8192 - (s - buf), "# Relevant atoms for process %lud\n", p->pid);
		
		lock(cs);
		/* Focus atom */
		if(cs->atomid != 0)
			s += snprint(s, 8192 - (s - buf), "focus %lud\n", cs->atomid);
		
		/* Goal atoms */
		for(i = 0; i < cs->ngoals; i++)
			s += snprint(s, 8192 - (s - buf), "goal %lud\n", cs->goals[i]);
		
		/* Belief atoms */
		for(i = 0; i < cs->nbeliefs; i++)
			s += snprint(s, 8192 - (s - buf), "belief %lud\n", cs->beliefs[i]);
		unlock(cs);
		
		n = readstr(offset, va, n, buf);
		free(buf);
		return n;
		
	case Qfocus:
		/* Return current attentional focus */
		buf = smalloc(256);
		lock(cs);
		snprint(buf, 256, "atom %lud sti %d\n", cs->atomid, cs->focussti);
		unlock(cs);
		n = readstr(offset, va, n, buf);
		free(buf);
		return n;
		
	case Qgoals:
		/* Return current goals */
		buf = smalloc(4096);
		s = buf;
		s += snprint(s, 4096 - (s - buf), "# OpenPsi goals for process %lud\n", p->pid);
		
		lock(cs);
		for(i = 0; i < cs->ngoals; i++)
			s += snprint(s, 4096 - (s - buf), "%lud\n", cs->goals[i]);
		unlock(cs);
		
		n = readstr(offset, va, n, buf);
		free(buf);
		return n;
		
	case Qbeliefs:
		/* Return current beliefs */
		buf = smalloc(4096);
		s = buf;
		s += snprint(s, 4096 - (s - buf), "# Beliefs for process %lud\n", p->pid);
		
		lock(cs);
		for(i = 0; i < cs->nbeliefs; i++)
			s += snprint(s, 4096 - (s - buf), "%lud\n", cs->beliefs[i]);
		unlock(cs);
		
		n = readstr(offset, va, n, buf);
		free(buf);
		return n;
		
	case Qstats:
		/* Return cognitive statistics */
		buf = smalloc(1024);
		lock(cs);
		snprint(buf, 1024, 
			"pid %lud\n"
			"inferences %lud\n"
			"focuses %lud\n"
			"goalupdates %lud\n"
			"ngoals %d\n"
			"nbeliefs %d\n"
			"focusatom %lud\n"
			"focussti %d\n",
			p->pid,
			cs->inferences,
			cs->focuses,
			cs->goalupdates,
			cs->ngoals,
			cs->nbeliefs,
			cs->atomid,
			cs->focussti);
		unlock(cs);
		n = readstr(offset, va, n, buf);
		free(buf);
		return n;
		
	default:
		error(Egreg);
	}
	
	return 0;
}

/*
 * Write to /proc/pid/cog/ files
 */
static long
cogprocwrite(Chan *c, void *va, long n, vlong offset)
{
	Proc *p;
	CogProcExt *cs;
	char *buf, *fields[8];
	int nfields;
	ulong atomid;
	int i, j;
	
	USED(offset);
	
	/* Get process from channel */
	p = up;  /* For now, only allow writing to own process */
	cs = cogprocstate(p);
	
	/* Copy input */
	buf = smalloc(n + 1);
	memmove(buf, va, n);
	buf[n] = 0;
	
	/* Parse command */
	nfields = tokenize(buf, fields, nelem(fields));
	if(nfields < 1){
		free(buf);
		error(Ebadarg);
	}
	
	switch((ulong)c->qid.path){
	case Qfocus:
		/* Set attentional focus: "atom <id>" or "sti <threshold>" */
		if(nfields >= 2){
			if(strcmp(fields[0], "atom") == 0){
				atomid = strtoul(fields[1], nil, 0);
				lock(cs);
				cs->atomid = atomid;
				cs->focuses++;
				unlock(cs);
			}
			else if(strcmp(fields[0], "sti") == 0){
				lock(cs);
				cs->focussti = atoi(fields[1]);
				unlock(cs);
			}
		}
		break;
		
	case Qgoals:
		/* Add goal: "add <atomid>" or "remove <atomid>" */
		if(nfields >= 2){
			atomid = strtoul(fields[1], nil, 0);
			
			if(strcmp(fields[0], "add") == 0){
				lock(cs);
				if(cs->ngoals < NCOGGOALS){
					cs->goals[cs->ngoals++] = atomid;
					cs->goalupdates++;
				}
				unlock(cs);
			}
			else if(strcmp(fields[0], "remove") == 0 || strcmp(fields[0], "del") == 0){
				lock(cs);
				for(i = 0; i < cs->ngoals; i++){
					if(cs->goals[i] == atomid){
						/* Shift remaining goals */
						for(j = i; j < cs->ngoals - 1; j++)
							cs->goals[j] = cs->goals[j + 1];
						cs->ngoals--;
						cs->goalupdates++;
						break;
					}
				}
				unlock(cs);
			}
		}
		break;
		
	case Qbeliefs:
		/* Add belief: "add <atomid>" or "remove <atomid>" */
		if(nfields >= 2){
			atomid = strtoul(fields[1], nil, 0);
			
			if(strcmp(fields[0], "add") == 0){
				lock(cs);
				if(cs->nbeliefs < NCOGBELIEFS){
					cs->beliefs[cs->nbeliefs++] = atomid;
				}
				unlock(cs);
			}
			else if(strcmp(fields[0], "remove") == 0 || strcmp(fields[0], "del") == 0){
				lock(cs);
				for(i = 0; i < cs->nbeliefs; i++){
					if(cs->beliefs[i] == atomid){
						/* Shift remaining beliefs */
						for(j = i; j < cs->nbeliefs - 1; j++)
							cs->beliefs[j] = cs->beliefs[j + 1];
						cs->nbeliefs--;
						break;
					}
				}
				unlock(cs);
			}
		}
		break;
		
	case Qctl:
		/* Control commands: "inference", "reset", etc. */
		if(strcmp(fields[0], "inference") == 0){
			lock(cs);
			cs->inferences++;
			unlock(cs);
		}
		else if(strcmp(fields[0], "reset") == 0){
			lock(cs);
			cs->inferences = 0;
			cs->focuses = 0;
			cs->goalupdates = 0;
			unlock(cs);
		}
		else if(strcmp(fields[0], "cleargoals") == 0){
			lock(cs);
			cs->ngoals = 0;
			cs->goalupdates++;
			unlock(cs);
		}
		else if(strcmp(fields[0], "clearbeliefs") == 0){
			lock(cs);
			cs->nbeliefs = 0;
			unlock(cs);
		}
		break;
		
	default:
		free(buf);
		error(Eperm);
	}
	
	free(buf);
	return n;
}

/*
 * Device structure for cognitive process extensions (#Ψ).
 * Not yet part of any kernel configuration; bind it on
 * /proc/<pid>/cog to get the layout described above.
 */
Dev cogprocdevtab = {
	L'Ψ',		/* Psi symbol for cognitive process */
	"cogproc",
	
	devreset,
	devinit,
	devshutdown,
	cogprocattach,
	cogprocwalk,
	cogprocstat,
	cogprocopen,
	devcreate,
	cogprocclose,
	cogprocread,
	devbread,
	cogprocwrite,
	devbwrite,
	devremove,
	devwstat,
};
