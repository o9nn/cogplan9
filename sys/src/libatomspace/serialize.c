/*
 * Copyright (C) 2025-2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * AtomSpace serialization for Plan9Cog
 * Supports persistence via any Plan 9 file descriptor
 * (local files, network connections, pipes)
 */

#include <u.h>
#include <libc.h>
#include <bio.h>
#include <plan9cog/atomspace.h>

/*
 * File format, one record per line:
 *   ATOMSPACE <natoms>
 *   NODE <id> <type> <name> <sti> <lti> <vlti>
 *   LINK <id> <type> <noutgoing> <outgoing_ids...> <sti> <lti> <vlti>
 *   VALUE <atomid> <keyid> <n> <float_1> ... <float_n>
 *   END
 *
 * All NODE records come first, then all LINK records, then all
 * VALUE records, so that every id a record mentions has already
 * been read.  A VALUE record says that atom <atomid> carries, under
 * the key atom <keyid>, a Value of <n> floats.  An atom has one
 * VALUE record per key; an atom without values has none.
 */

/* Write the VALUE records of one atom */
static int
exportvalues(Atom *a, int fd)
{
	AtomValue *e;
	int i;

	for(e = a->values; e != nil; e = e->next){
		if(e->key == nil || e->val == nil)
			continue;
		if(fprint(fd, "VALUE %ld %ld %d", a->id, e->key->id, e->val->n) < 0)
			return -1;
		for(i = 0; i < e->val->n; i++)
			if(fprint(fd, " %.17g", e->val->v[i]) < 0)
				return -1;
		if(fprint(fd, "\n") < 0)
			return -1;
	}
	return 0;
}

int
atomspaceexport(AtomSpace *as, int fd)
{
	int i, j;
	Atom *a;
	char buf[8192];
	int n;

	lock(as);

	/* Write header */
	n = snprint(buf, sizeof(buf), "ATOMSPACE %d\n", as->natoms);
	if(write(fd, buf, n) != n){
		unlock(as);
		return -1;
	}

	/* First pass: write all nodes (atoms without outgoing links) */
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a == nil)
			continue;

		if(a->noutgoing == 0 || a->outgoing == nil){
			n = snprint(buf, sizeof(buf), "NODE %ld %d %s %d %d %d\n",
				a->id, a->type,
				a->name ? a->name : "_",
				a->av.sti, a->av.lti, a->av.vlti);

			if(write(fd, buf, n) != n){
				unlock(as);
				return -1;
			}
		}
	}

	/* Second pass: write all links (atoms with outgoing links) */
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a == nil)
			continue;

		if(a->noutgoing > 0 && a->outgoing != nil){
			n = snprint(buf, sizeof(buf), "LINK %ld %d %d",
				a->id, a->type, a->noutgoing);

			/* Write outgoing atom IDs */
			for(j = 0; j < a->noutgoing; j++){
				n += snprint(buf + n, sizeof(buf) - n, " %ld",
					a->outgoing[j] ? a->outgoing[j]->id : 0);
			}

			n += snprint(buf + n, sizeof(buf) - n, " %d %d %d\n",
				a->av.sti, a->av.lti, a->av.vlti);

			if(write(fd, buf, n) != n){
				unlock(as);
				return -1;
			}
		}
	}

	/* Third pass: write the values of every atom */
	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a == nil)
			continue;

		if(exportvalues(a, fd) < 0){
			unlock(as);
			return -1;
		}
	}

	/* Write end marker */
	n = snprint(buf, sizeof(buf), "END\n");
	if(write(fd, buf, n) != n){
		unlock(as);
		return -1;
	}

	unlock(as);
	return 0;
}

/* ID mapping for import - maps old IDs to new atoms */
typedef struct IdMap IdMap;
struct IdMap {
	ulong oldid;
	Atom *atom;
};

static Atom*
findbyoldid(IdMap *map, int nmap, ulong oldid)
{
	int i;
	for(i = 0; i < nmap; i++){
		if(map[i].oldid == oldid)
			return map[i].atom;
	}
	return nil;
}

/*
 * Read the rest of a VALUE record ("<atomid> <keyid> <n> <floats...>")
 * and store the value on the atom.
 */
static void
importvalue(char *s, IdMap *map, int nmap)
{
	Atom *a, *key;
	Value *val;
	char *e;
	ulong atomid, keyid;
	int i, n;

	atomid = strtoul(s, &e, 10);
	if(e == s)
		return;
	s = e;
	keyid = strtoul(s, &e, 10);
	if(e == s)
		return;
	s = e;
	n = strtol(s, &e, 10);
	if(e == s || n < 0)
		return;
	s = e;

	a = findbyoldid(map, nmap, atomid);
	key = findbyoldid(map, nmap, keyid);
	if(a == nil || key == nil)
		return;

	val = valuenew(nil, n);
	if(val == nil)
		return;
	for(i = 0; i < n; i++){
		val->v[i] = strtod(s, &e);
		if(e == s){
			/* fewer floats than announced: drop the record */
			valuefree(val);
			return;
		}
		s = e;
	}
	atomsetvalue(a, key, val);
	valuefree(val);
}

AtomSpace*
atomspaceimport(int fd)
{
	AtomSpace *as;
	Biobuf *bp;
	char *line;
	char *fields[32];
	int nfields;
	int natoms;
	IdMap *idmap;
	int nidmap, maxidmap;
	Atom *a;
	Atom **outgoing;
	int i, nout;
	ulong oldid;
	AttentionValue av;

	bp = Bfdopen(fd, OREAD);
	if(bp == nil)
		return nil;

	/* Read header */
	line = Brdstr(bp, '\n', 1);
	if(line == nil || strncmp(line, "ATOMSPACE ", 10) != 0){
		free(line);
		Bterm(bp);
		return nil;
	}

	natoms = atoi(line + 10);
	free(line);

	as = atomspacecreate();
	if(as == nil){
		Bterm(bp);
		return nil;
	}

	/* Allocate ID mapping table */
	maxidmap = natoms > 0 ? natoms : 128;
	idmap = mallocz(sizeof(IdMap) * maxidmap, 1);
	if(idmap == nil){
		atomspacefree(as);
		Bterm(bp);
		return nil;
	}
	nidmap = 0;

	/* Read atoms */
	while((line = Brdstr(bp, '\n', 1)) != nil){
		if(strcmp(line, "END") == 0){
			free(line);
			break;
		}

		/* VALUE records carry any number of floats: parse them apart */
		if(strncmp(line, "VALUE ", 6) == 0){
			importvalue(line + 6, idmap, nidmap);
			free(line);
			continue;
		}

		/* Parse line into fields */
		nfields = tokenize(line, fields, nelem(fields));
		if(nfields < 2){
			free(line);
			continue;
		}

		if(strcmp(fields[0], "NODE") == 0 && nfields >= 7){
			/* NODE <id> <type> <name> <sti> <lti> <vlti> */
			oldid = strtoul(fields[1], nil, 10);

			a = atomcreate(as, atoi(fields[2]),
				strcmp(fields[3], "_") == 0 ? nil : fields[3]);

			if(a != nil){
				av.sti = atoi(fields[4]);
				av.lti = atoi(fields[5]);
				av.vlti = atoi(fields[6]);
				atomsetattention(a, av);

				/* Add to ID map */
				if(nidmap >= maxidmap){
					maxidmap *= 2;
					idmap = realloc(idmap, sizeof(IdMap) * maxidmap);
				}
				idmap[nidmap].oldid = oldid;
				idmap[nidmap].atom = a;
				nidmap++;
			}
		}
		else if(strcmp(fields[0], "LINK") == 0 && nfields >= 4){
			/* LINK <id> <type> <noutgoing> <outgoing_ids...> <sti> <lti> <vlti> */
			oldid = strtoul(fields[1], nil, 10);
			nout = atoi(fields[3]);

			if(nout >= 0 && nfields >= 4 + nout + 3){
				/* Resolve outgoing atoms */
				outgoing = mallocz(sizeof(Atom*) * nout, 1);
				if(outgoing != nil){
					for(i = 0; i < nout; i++){
						ulong outid = strtoul(fields[4 + i], nil, 10);
						outgoing[i] = findbyoldid(idmap, nidmap, outid);
					}

					a = linkcreate(as, atoi(fields[2]), outgoing, nout);
					free(outgoing);

					if(a != nil){
						int avbase = 4 + nout;

						av.sti = atoi(fields[avbase]);
						av.lti = atoi(fields[avbase + 1]);
						av.vlti = atoi(fields[avbase + 2]);
						atomsetattention(a, av);

						/* Add to ID map */
						if(nidmap >= maxidmap){
							maxidmap *= 2;
							idmap = realloc(idmap, sizeof(IdMap) * maxidmap);
						}
						idmap[nidmap].oldid = oldid;
						idmap[nidmap].atom = a;
						nidmap++;
					}
				}
			}
		}

		free(line);
	}

	free(idmap);
	Bterm(bp);
	return as;
}

/*
 * Export to named file - Plan 9 style
 * Supports network paths like /n/remote/atomspace
 */
int
atomspaceexportfile(AtomSpace *as, char *path)
{
	int fd;
	int ret;

	fd = create(path, OWRITE, 0644);
	if(fd < 0)
		return -1;

	ret = atomspaceexport(as, fd);
	close(fd);
	return ret;
}

/*
 * Import from named file - Plan 9 style
 * Supports network paths like /n/remote/atomspace
 */
AtomSpace*
atomspaceimportfile(char *path)
{
	int fd;
	AtomSpace *as;

	fd = open(path, OREAD);
	if(fd < 0)
		return nil;

	as = atomspaceimport(fd);
	close(fd);
	return as;
}

/* Find a node of dst with the given type and name (dst locked) */
static Atom*
findnode(AtomSpace *as, int type, char *name)
{
	int i;
	Atom *a;

	if(name == nil)
		return nil;

	for(i = 0; i < as->natoms; i++){
		a = as->atoms[i];
		if(a != nil && a->name != nil && a->type == type &&
		   strcmp(a->name, name) == 0)
			return a;
	}
	return nil;
}

/*
 * Merge imported atomspace into existing one
 * Used for distributed cognition - merge remote knowledge
 *
 * Nodes are matched by type and name.  A node missing from dst is
 * created there.  Values are then copied from each src node to its
 * dst counterpart, under the dst counterpart of the key; a key that
 * dst already has on that node keeps its dst value.
 */
int
atomspacemerge(AtomSpace *dst, AtomSpace *src)
{
	int i, n;
	Atom *a, *existing, *key;
	AtomValue *e;

	if(dst == nil || src == nil)
		return -1;

	/* First pass: create the nodes dst lacks */
	n = src->natoms;
	for(i = 0; i < n; i++){
		a = src->atoms[i];
		if(a == nil || a->name == nil || a->noutgoing != 0)
			continue;

		lock(dst);
		existing = findnode(dst, a->type, a->name);
		unlock(dst);

		/* Links would need special handling to resolve references */
		if(existing == nil)
			atomcreate(dst, a->type, a->name);
	}

	/* Second pass: copy values dst does not have yet */
	lock(dst);
	lock(src);
	for(i = 0; i < n; i++){
		a = src->atoms[i];
		if(a == nil || a->name == nil || a->noutgoing != 0)
			continue;

		existing = findnode(dst, a->type, a->name);
		if(existing == nil)
			continue;

		for(e = a->values; e != nil; e = e->next){
			if(e->key == nil)
				continue;
			key = findnode(dst, e->key->type, e->key->name);
			if(key != nil && atomgetvalue(existing, key) == nil)
				atomsetvalue(existing, key, e->val);
		}
	}
	unlock(src);
	unlock(dst);

	return 0;
}
