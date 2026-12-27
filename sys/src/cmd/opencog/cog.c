/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <u.h>
#include <libc.h>

/*
 * cog - talk to a mounted cogsrv
 *
 *	cog [-m mtpt] file [request]
 *	cog [-m mtpt] -f script
 *
 * The first form writes the request, if any, to the file and prints
 * the reply.  The second does so for each line of a script and
 * prints a transcript.
 */

char *mtpt = "/n/cog";

/* returns -1 with errstr set if the request was refused */
static int
request(char *file, char *req)
{
	char buf[8192], *path;
	int fd, n;
	vlong off;

	path = smprint("%s/%s", mtpt, file);
	if(path == nil)
		sysfatal("out of memory");
	fd = open(path, req != nil ? ORDWR : OREAD);
	free(path);
	if(fd < 0)
		return -1;
	if(req != nil && write(fd, req, strlen(req)) < 0){
		close(fd);
		return -1;
	}
	off = 0;
	while((n = pread(fd, buf, sizeof buf, off)) > 0){
		if(write(1, buf, n) != n)
			sysfatal("write: %r");
		off += n;
	}
	close(fd);
	return n;
}

static void
script(char *name)
{
	char *src, *line, *next, *req;
	int fd, n, max, len;

	fd = open(name, OREAD);
	if(fd < 0)
		sysfatal("open %s: %r", name);
	src = nil;
	len = 0;
	max = 0;
	for(;;){
		if(len + 8192 + 1 > max){
			max = (len + 8192 + 1) * 2;
			src = realloc(src, max);
			if(src == nil)
				sysfatal("out of memory");
		}
		n = read(fd, src + len, 8192);
		if(n <= 0)
			break;
		len += n;
	}
	close(fd);
	if(src == nil)
		return;
	src[len] = 0;
	for(line = src; line != nil && *line != 0; line = next){
		next = strchr(line, '\n');
		if(next != nil)
			*next++ = 0;
		n = strlen(line);
		if(n > 0 && line[n-1] == '\r')
			line[n-1] = 0;
		while(*line == ' ' || *line == '\t')
			line++;
		if(*line == 0 || *line == '#')
			continue;
		print("> %s\n", line);
		req = line;
		while(*req != 0 && *req != ' ' && *req != '\t')
			req++;
		if(*req != 0)
			*req++ = 0;
		while(*req == ' ' || *req == '\t')
			req++;
		if(*req == 0)
			req = nil;
		if(request(line, req) < 0)
			print("error: %r\n");
	}
	free(src);
}

static void
usage(void)
{
	fprint(2, "usage: cog [-m mtpt] file [request]\n       cog [-m mtpt] -f script\n");
	exits("usage");
}

void
main(int argc, char **argv)
{
	char *f;

	f = nil;
	ARGBEGIN{
	case 'm':
		mtpt = EARGF(usage());
		break;
	case 'f':
		f = EARGF(usage());
		break;
	default:
		usage();
	}ARGEND
	if(f != nil){
		if(argc != 0)
			usage();
		script(f);
		exits(nil);
	}
	if(argc < 1 || argc > 2)
		usage();
	if(request(argv[0], argc == 2 ? argv[1] : nil) < 0)
		sysfatal("%s: %r", argv[0]);
	exits(nil);
}
