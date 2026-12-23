/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include "cog.h"

/*
 * A conversation is the state of one open file.
 * Writing a request computes a reply, which is then read from the
 * start of the file; reading a file that has not been written gives
 * its default contents.
 */

char *filenames[Nfile] = {
	"ctl",
	"atoms",
	"query",
	"tln",
	"ecan",
	"stats",
};

Conv*
newconv(Space *sp, int file)
{
	Conv *c;

	c = mallocz(sizeof *c, 1);
	if(c == nil)
		sysfatal("out of memory");
	c->sp = sp;
	c->file = file;
	return c;
}

void
freeconv(Conv *c)
{
	if(c == nil)
		return;
	bufreset(&c->pend);
	bufreset(&c->reply);
	free(c);
}

/* end of the parenthesised expression at p, or nil if it is not all there */
static char*
complete(char *p)
{
	int depth, instr;

	depth = 0;
	instr = 0;
	for(; *p; p++){
		if(instr){
			if(*p == '\\' && p[1] != 0)
				p++;
			else if(*p == '"')
				instr = 0;
		}else if(*p == '"')
			instr = 1;
		else if(*p == '(')
			depth++;
		else if(*p == ')' && --depth <= 0)
			return p + 1;
	}
	return nil;
}

/*
 * text written to atoms may arrive in pieces that split an expression,
 * as when a dump of one space is copied to another, so the unfinished
 * tail is kept for the next write.
 */
static char*
writeatoms(Conv *c, char *data, int n)
{
	Term *t;
	Atom *a;
	char *p, *e, *rest;

	bufadd(&c->pend, data, n);
	p = c->pend.s;
	for(;;){
		p = skipws(p);
		if(*p == 0){
			bufreset(&c->pend);
			return nil;
		}
		if(*p != '('){
			bufreset(&c->pend);
			return Esyntax;
		}
		e = complete(p);
		if(e == nil)
			break;
		t = parse(&p);
		if(t == nil || p != e){
			freeterm(t);
			bufreset(&c->pend);
			return Esyntax;
		}
		a = addterm(c->sp, t);
		if(t->type == Tsetvalue)
			printset(&c->reply, a, findterm(c->sp, t->kid[1]));
		else
			printatom(&c->reply, a);
		bufadd(&c->reply, "\n", 1);
		freeterm(t);
	}
	rest = strdup(p);
	if(rest == nil)
		sysfatal("out of memory");
	bufreset(&c->pend);
	bufadd(&c->pend, rest, strlen(rest));
	free(rest);
	return nil;
}

char*
convwrite(Conv *c, char *data, int n)
{
	Term *t;
	char *s, *p, *e;

	bufreset(&c->reply);
	c->replied = 1;
	if(c->file == Fatoms)
		return writeatoms(c, data, n);
	if(c->file == Fstats)
		return "read only";

	s = malloc(n + 1);
	if(s == nil)
		sysfatal("out of memory");
	memmove(s, data, n);
	s[n] = 0;
	while(n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t'))
		s[--n] = 0;
	p = skipws(s);
	e = nil;
	switch(c->file){
	case Fctl:
		if(strcmp(p, "clear") == 0)
			clearspace(c->sp);
		else
			e = "unknown request";
		break;
	case Fquery:
		if(strncmp(p, "shape", 5) == 0 && (p[5] == 0 || p[5] == ' ' || p[5] == '\t')){
			e = shapereq(p + 5, &c->reply);
			break;
		}
		t = parse(&p);
		if(t == nil || *skipws(p) != 0)
			e = Esyntax;
		else
			e = query(c->sp, t, &c->reply);
		freeterm(t);
		break;
	case Ftln:
		e = tlnreq(c->sp, p, &c->reply);
		break;
	case Fecan:
		e = ecanreq(c->sp, p, &c->reply);
		break;
	}
	free(s);
	if(e != nil)
		bufreset(&c->reply);
	return e;
}

/*
 * the atoms that no link holds, which imply the rest, and then the
 * values.  written back, they rebuild the space.
 */
static void
dump(Space *sp, Buf *b)
{
	int i;

	for(i = 0; i < sp->natoms; i++)
		if(sp->atoms[i]->nin == 0){
			printatom(b, sp->atoms[i]);
			bufadd(b, "\n", 1);
		}
	for(i = 0; i < sp->natoms; i++)
		printvalues(b, sp->atoms[i]);
}

/* make sure there is a reply to read */
void
convread(Conv *c)
{
	Space *sp;
	int i, nodes;

	if(c->replied)
		return;
	c->replied = 1;
	sp = c->sp;
	switch(c->file){
	case Fctl:
		bufprint(&c->reply, "opencog plan9 2\n");
		break;
	case Fatoms:
		dump(sp, &c->reply);
		break;
	case Ftln:
		rules(sp, &c->reply);
		break;
	case Fecan:
		focus(sp, Focus, &c->reply);
		break;
	case Fstats:
		nodes = 0;
		for(i = 0; i < sp->natoms; i++)
			if(sp->atoms[i]->name != nil)
				nodes++;
		bufprint(&c->reply, "atoms %d\nnodes %d\nlinks %d\nfunds %d\nsti %d\n",
			sp->natoms, nodes, sp->natoms - nodes, sp->funds, totalsti(sp));
		break;
	}
}

/*
 * run a script of requests, one a line:
 *	file [request]
 * and write a transcript: each line after "> ", then its reply.
 * the cog command does the same through the file server.
 */
int
runscript(Space *sp, int in, int out)
{
	Buf src, tr;
	Conv *c;
	char buf[8192], *line, *next, *req, *e;
	int n, f;

	memset(&src, 0, sizeof src);
	memset(&tr, 0, sizeof tr);
	while((n = read(in, buf, sizeof buf)) > 0)
		bufadd(&src, buf, n);
	if(n < 0)
		return -1;
	for(line = src.s; line != nil && *line != 0; line = next){
		next = strchr(line, '\n');
		if(next != nil)
			*next++ = 0;
		n = strlen(line);
		if(n > 0 && line[n-1] == '\r')
			line[n-1] = 0;
		line = skipws(line);
		if(*line == 0 || *line == '#')
			continue;
		bufprint(&tr, "> %s\n", line);
		req = line;
		while(*req != 0 && *req != ' ' && *req != '\t')
			req++;
		if(*req != 0)
			*req++ = 0;
		req = skipws(req);
		for(f = 0; f < Nfile; f++)
			if(strcmp(filenames[f], line) == 0)
				break;
		if(f == Nfile){
			bufprint(&tr, "error: no such file\n");
			continue;
		}
		c = newconv(sp, f);
		e = nil;
		if(*req != 0)
			e = convwrite(c, req, strlen(req));
		if(e != nil)
			bufprint(&tr, "error: %s\n", e);
		else{
			convread(c);
			if(c->reply.n > 0)
				bufadd(&tr, c->reply.s, c->reply.n);
		}
		freeconv(c);
	}
	if(tr.n > 0 && write(out, tr.s, tr.n) != tr.n)
		return -1;
	bufreset(&src);
	bufreset(&tr);
	return 0;
}
