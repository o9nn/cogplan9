/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>
#include "cog.h"

/*
 * cogsrv - serve an AtomSpace as files
 *
 *	ctl	write: clear
 *	atoms	read: the space as text; write: atoms to add
 *	query	write a pattern, read its solutions
 *	tln	write: forward [n]; read the rules
 *	ecan	write: stimulate atom n, spread, rent, focus [n]; read the focus
 *	stats	counts
 *
 * A request and its reply use one open file: write the request,
 * then read from offset 0.
 */

/* libthread's default main stack is 8K on Plan 9; runscript alone needs more */
int mainstacksize = 64*1024;

static Space *space;
static QLock spacelk;
static Tree *tree;
static char *laddr;

static void
fsopen(Req *r)
{
	int f;

	f = (int)(uintptr)r->fid->file->aux;
	if(f > 0)
		r->fid->aux = newconv(space, f - 1);
	respond(r, nil);
}

static void
fsread(Req *r)
{
	Conv *c;

	c = r->fid->aux;
	if(c == nil){
		respond(r, "not open");
		return;
	}
	qlock(&spacelk);
	convread(c);
	qunlock(&spacelk);
	readbuf(r, c->reply.s, c->reply.n);
	respond(r, nil);
}

static void
fswrite(Req *r)
{
	Conv *c;
	char *e;

	c = r->fid->aux;
	if(c == nil){
		respond(r, "not open");
		return;
	}
	qlock(&spacelk);
	e = convwrite(c, r->ifcall.data, r->ifcall.count);
	qunlock(&spacelk);
	if(e == nil)
		r->ofcall.count = r->ifcall.count;
	respond(r, e);
}

static void
fsdestroyfid(Fid *fid)
{
	freeconv(fid->aux);
	fid->aux = nil;
}

static void
initsrv(Srv *s)
{
	memset(s, 0, sizeof *s);
	s->tree = tree;
	s->open = fsopen;
	s->read = fsread;
	s->write = fswrite;
	s->destroyfid = fsdestroyfid;
}

static void
connproc(void *v)
{
	Srv *s;
	int fd;

	fd = (int)(uintptr)v;
	s = malloc(sizeof *s);
	if(s == nil)
		sysfatal("out of memory");
	initsrv(s);
	s->infd = fd;
	s->outfd = fd;
	srv(s);
	close(fd);
	threadexits(nil);
}

/* serve 9P to each caller on a network address, for other machines */
static void
listenproc(void *v)
{
	char adir[40], ldir[40];
	int acfd, lcfd, fd;

	USED(v);
	acfd = announce(laddr, adir);
	if(acfd < 0)
		sysfatal("announce %s: %r", laddr);
	for(;;){
		lcfd = listen(adir, ldir);
		if(lcfd < 0)
			sysfatal("listen: %r");
		fd = accept(lcfd, ldir);
		close(lcfd);
		if(fd < 0)
			continue;
		proccreate(connproc, (void*)(uintptr)fd, 32*1024);
	}
}

#ifdef PLAN9PORT
/* plan9port: the listener keeps running after threadmain returns */
int
threadmaybackground(void)
{
	return 1;
}
#endif

static void
usage(void)
{
	fprint(2, "usage: cogsrv [-s srvname] [-m mtpt] [-l addr] [-t script]\n");
	threadexitsall("usage");
}

void
threadmain(int argc, char **argv)
{
	static Srv fs;
	char *srvname, *mtpt, *script, *user;
	int i, fd;

	srvname = nil;
	mtpt = nil;
	script = nil;
	ARGBEGIN{
	case 's':
		srvname = EARGF(usage());
		break;
	case 'm':
		mtpt = EARGF(usage());
		break;
	case 'l':
		laddr = EARGF(usage());
		break;
	case 't':
		script = EARGF(usage());
		break;
	default:
		usage();
	}ARGEND
	if(argc != 0)
		usage();

	space = newspace();
	if(script != nil){
		fd = open(script, OREAD);
		if(fd < 0)
			sysfatal("open %s: %r", script);
		if(runscript(space, fd, 1) < 0)
			sysfatal("%s: %r", script);
		threadexitsall(nil);
	}

	user = getuser();
	tree = alloctree(user, user, DMDIR|0555, nil);
	if(tree == nil)
		sysfatal("alloctree: %r");
	for(i = 0; i < Nfile; i++)
		if(createfile(tree->root, filenames[i], user, i == Fstats ? 0444 : 0666,
				(void*)(uintptr)(i + 1)) == nil)
			sysfatal("createfile %s: %r", filenames[i]);

	if(laddr != nil)
		proccreate(listenproc, nil, 32*1024);
	if(srvname == nil && mtpt == nil && laddr == nil){
#ifdef PLAN9PORT
		srvname = "cog";
#else
		mtpt = "/n/cog";
#endif
	}
	if(srvname != nil || mtpt != nil){
		initsrv(&fs);
		threadpostmountsrv(&fs, srvname, mtpt, MREPL);
	}
	threadexits(nil);
}
